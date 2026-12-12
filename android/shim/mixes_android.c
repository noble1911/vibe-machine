// mixes_android.c -- MIXDOWN's songs, copied where the phone can find them.
//
// main.c writes a mix in vibe-machine/mixes, in the app's own folder. Phones
// hide that folder (Android 11+ blocks Android/data even in file managers)
// and delete it with the app. So every mix is also copied to the shared
// Music/Vibe Machine, through MediaStore: no permission needed, but only on
// Android 10 and later.
//
// vm_android_share_mixes() copies whatever in mixes/ hasn't been yet: after
// a mixdown, and once at launch (mixes made before this existed, or a copy
// cut short). mixes/.in-music remembers what has, by size and time. A copy
// never replaces an earlier one: Android numbers the new one ("SONG (1).wav").
//
// The copying is on a thread of its own: a long song is tens of MB.

#include <3ds.h>

#include <android/log.h>
#include <android/native_activity.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <jni.h>
#include <pthread.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <sys/system_properties.h>
#include <unistd.h>

#include "vm_android.h"

#define LOG(...) __android_log_print(ANDROID_LOG_INFO, "VibeMachine", __VA_ARGS__)

#define MIXES "vibe-machine/mixes"
#define DONE_FILE MIXES "/.in-music"
#define MUSIC_DIR "Music/Vibe Machine/"

static ANativeActivity *s_act;

static pthread_mutex_t s_mu = PTHREAD_MUTEX_INITIALIZER;  // the four below
static bool s_running, s_again;
static bool s_have_msg;
static char s_msg[40];

static bool exc(JNIEnv *env) {
    if (!(*env)->ExceptionCheck(env)) return false;
    (*env)->ExceptionDescribe(env);  // (to the log)
    (*env)->ExceptionClear(env);
    return true;
}

static void put_string(JNIEnv *env, jobject cv, jmethodID put, const char *k, const char *v) {
    (*env)->CallVoidMethod(env, cv, put, (*env)->NewStringUTF(env, k), (*env)->NewStringUTF(env, v));
}

static jobject pending_values(JNIEnv *env, jclass cvc, int pending) {
    jobject cv = (*env)->NewObject(env, cvc, (*env)->GetMethodID(env, cvc, "<init>", "()V"));
    jclass ic = (*env)->FindClass(env, "java/lang/Integer");
    jobject n = (*env)->CallStaticObjectMethod(env, ic, (*env)->GetStaticMethodID(env, ic, "valueOf", "(I)Ljava/lang/Integer;"),
                                               (jint)pending);
    (*env)->CallVoidMethod(env, cv, (*env)->GetMethodID(env, cvc, "put", "(Ljava/lang/String;Ljava/lang/Integer;)V"),
                           (*env)->NewStringUTF(env, "is_pending"), n);
    return cv;
}

// All of `path` into `out`; false if it couldn't be, or if the file changed
// meanwhile (a mixdown of the same song started).
static bool copy_bytes(const char *path, const struct stat *was, int out) {
    const int in = open(path, O_RDONLY | O_CLOEXEC);
    if (in < 0) return false;
    char *buf = malloc(1 << 18);
    bool ok = buf != NULL;
    off_t total = 0;
    while (ok) {
        const ssize_t n = read(in, buf, 1 << 18);
        if (n < 0 && errno == EINTR) continue;
        if (n < 0) ok = false;
        if (n <= 0) break;
        for (ssize_t done = 0; ok && done < n;) {
            const ssize_t w = write(out, buf + done, (size_t)(n - done));
            if (w < 0 && errno == EINTR) continue;
            if (w <= 0) ok = false;
            else done += w;
        }
        total += n;
    }
    free(buf);
    close(in);
    struct stat now;
    return ok && total == was->st_size && stat(path, &now) == 0 && now.st_size == was->st_size && now.st_mtime == was->st_mtime;
}

static bool copy_to_music(JNIEnv *env, const char *path, const char *name, const struct stat *st) {
    bool ok = false;
    jclass ctx = (*env)->FindClass(env, "android/content/Context");
    jobject cr = (*env)->CallObjectMethod(
        env, s_act->clazz, (*env)->GetMethodID(env, ctx, "getContentResolver", "()Landroid/content/ContentResolver;"));
    jclass crc = (*env)->FindClass(env, "android/content/ContentResolver");
    jclass cvc = (*env)->FindClass(env, "android/content/ContentValues");
    jclass media = (*env)->FindClass(env, "android/provider/MediaStore$Audio$Media");
    if (exc(env)) return false;
    jobject table = (*env)->CallStaticObjectMethod(
        env, media, (*env)->GetStaticMethodID(env, media, "getContentUri", "(Ljava/lang/String;)Landroid/net/Uri;"),
        (*env)->NewStringUTF(env, "external_primary"));
    if (exc(env)) return false;

    // Pending: nothing else sees it until it's whole.
    jobject cv = pending_values(env, cvc, 1);
    jmethodID put = (*env)->GetMethodID(env, cvc, "put", "(Ljava/lang/String;Ljava/lang/String;)V");
    put_string(env, cv, put, "_display_name", name);
    put_string(env, cv, put, "mime_type", "audio/x-wav");
    put_string(env, cv, put, "relative_path", MUSIC_DIR);
    jobject uri = (*env)->CallObjectMethod(
        env, cr,
        (*env)->GetMethodID(env, crc, "insert", "(Landroid/net/Uri;Landroid/content/ContentValues;)Landroid/net/Uri;"), table, cv);
    if (exc(env) || !uri) return false;

    jobject pfd = (*env)->CallObjectMethod(
        env, cr,
        (*env)->GetMethodID(env, crc, "openFileDescriptor",
                            "(Landroid/net/Uri;Ljava/lang/String;)Landroid/os/ParcelFileDescriptor;"),
        uri, (*env)->NewStringUTF(env, "w"));
    if (!exc(env) && pfd) {
        jclass pc = (*env)->FindClass(env, "android/os/ParcelFileDescriptor");
        const int fd = (*env)->CallIntMethod(env, pfd, (*env)->GetMethodID(env, pc, "detachFd", "()I"));
        if (!exc(env) && fd >= 0) {
            ok = copy_bytes(path, st, fd);
            if (close(fd) != 0) ok = false;
        }
    }
    if (ok) {
        const jint n = (*env)->CallIntMethod(
            env, cr,
            (*env)->GetMethodID(env, crc, "update",
                                "(Landroid/net/Uri;Landroid/content/ContentValues;Ljava/lang/String;[Ljava/lang/String;)I"),
            uri, pending_values(env, cvc, 0), NULL, NULL);
        ok = !exc(env) && n == 1;
    }
    if (!ok) {  // take the part copy away
        (*env)->CallIntMethod(env, cr,
                              (*env)->GetMethodID(env, crc, "delete", "(Landroid/net/Uri;Ljava/lang/String;[Ljava/lang/String;)I"),
                              uri, NULL, NULL);
        exc(env);
    }
    return ok;
}

// The line DONE_FILE has for a mix that's been copied.
static void done_line(char *out, size_t n, const char *name, const struct stat *st) {
    snprintf(out, n, "%lld %lld %s", (long long)st->st_size, (long long)st->st_mtime, name);
}

static bool already_done(const char *want) {
    FILE *f = fopen(DONE_FILE, "r");
    if (!f) return false;
    char line[400];
    bool found = false;
    while (!found && fgets(line, sizeof(line), f)) {
        line[strcspn(line, "\r\n")] = 0;
        found = strcmp(line, want) == 0;
    }
    fclose(f);
    return found;
}

static void copy_new_mixes(JNIEnv *env, int *copied, int *failed) {
    DIR *d = opendir(MIXES);
    if (!d) return;  // (no mixdown yet)
    struct dirent *e;
    while ((e = readdir(d)) != NULL) {
        const size_t len = strlen(e->d_name);
        if (e->d_name[0] == '.' || len < 5 || strcasecmp(e->d_name + len - 4, ".wav") != 0) continue;
        char path[320], line[400];
        struct stat st;
        snprintf(path, sizeof(path), MIXES "/%s", e->d_name);
        if (stat(path, &st) != 0 || !S_ISREG(st.st_mode)) continue;
        done_line(line, sizeof(line), e->d_name, &st);
        if (already_done(line)) continue;
        if ((*env)->PushLocalFrame(env, 64) != 0) break;
        const bool ok = copy_to_music(env, path, e->d_name, &st);
        (*env)->PopLocalFrame(env, NULL);
        LOG("mix %s: %s", e->d_name, ok ? "copied to " MUSIC_DIR : "not copied");
        if (!ok) {
            (*failed)++;
            continue;
        }
        (*copied)++;
        FILE *f = fopen(DONE_FILE, "a");
        if (f) {
            fprintf(f, "%s\n", line);
            fclose(f);
        }
    }
    closedir(d);
}

static void *share_thread(void *arg) {
    (void)arg;
    pthread_setname_np(pthread_self(), "vm-mixes");
    JNIEnv *env = NULL;
    JavaVMAttachArgs args = {JNI_VERSION_1_6, "vm-mixes", NULL};
    const bool attached = (*s_act->vm)->AttachCurrentThread(s_act->vm, &env, &args) == JNI_OK;
    for (;;) {
        int copied = 0, failed = 0;
        if (attached) copy_new_mixes(env, &copied, &failed);
        else failed = 1;
        pthread_mutex_lock(&s_mu);
        const bool again = attached && s_again;
        s_again = false;
        if (!again) s_running = false;
        if (failed) snprintf(s_msg, sizeof(s_msg), "COULDN'T COPY THE MIX TO MUSIC");
        else if (copied == 1) snprintf(s_msg, sizeof(s_msg), "MIX IS IN MUSIC/VIBE MACHINE");
        else if (copied > 1) snprintf(s_msg, sizeof(s_msg), "%d MIXES IN MUSIC/VIBE MACHINE", copied);
        if (failed || copied) s_have_msg = true;
        pthread_mutex_unlock(&s_mu);
        if (!again) break;
    }
    if (attached) (*s_act->vm)->DetachCurrentThread(s_act->vm);
    return NULL;
}

void mixes_android_init(ANativeActivity *act) {
    s_act = act;
    vm_android_share_mixes();
}

void vm_android_share_mixes(void) {
    char sdk[PROP_VALUE_MAX] = "";
    __system_property_get("ro.build.version.sdk", sdk);
    if (atoi(sdk) < 29) return;  // (before Android 10: a storage permission)
    pthread_mutex_lock(&s_mu);
    if (s_running) {
        s_again = true;  // look once more when this round is over
    } else {
        pthread_t t;
        if (pthread_create(&t, NULL, share_thread, NULL) == 0) {
            pthread_detach(t);
            s_running = true;
        }
    }
    pthread_mutex_unlock(&s_mu);
}

bool vm_android_mixes_message(char *out, size_t n) {
    pthread_mutex_lock(&s_mu);
    const bool have = s_have_msg;
    if (have) snprintf(out, n, "%s", s_msg);
    s_have_msg = false;
    pthread_mutex_unlock(&s_mu);
    return have;
}
