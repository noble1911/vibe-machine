// anr_report.c -- after Android closed the app as "not responding", show
// what its threads were doing.
//
// Android 11+ keeps, for an app's last exits, the reason and (for an ANR)
// the system's dump of every thread: ApplicationExitInfo. On the launch
// after one, this reads it (through JNI: there is no NDK API), saves the
// whole dump as vibe-machine/anr-<time>.txt, and keeps a summary for the
// screen: the reason, and the top frames of Android's main thread and of
// ours (named vm-*). Each report is shown once; a tap dismisses it.

#include <android/log.h>
#include <android_native_app_glue.h>
#include <jni.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/system_properties.h>

#include "vm_android.h"

#define LOG(...) __android_log_print(ANDROID_LOG_INFO, "VibeMachine", __VA_ARGS__)

#define REASON_ANR 6
#define SEEN_FILE "vibe-machine/anr-seen"

static char s_lines[VM_REPORT_LINES][VM_REPORT_COLS];
static int s_nlines;

int anr_report_lines(const char *const **lines) {
    static const char *ptrs[VM_REPORT_LINES];
    for (int i = 0; i < s_nlines; i++) ptrs[i] = s_lines[i];
    *lines = ptrs;
    return s_nlines;
}

void anr_report_dismiss(void) { s_nlines = 0; }

static void add_line(const char *s) {
    if (s_nlines >= VM_REPORT_LINES) return;
    snprintf(s_lines[s_nlines++], VM_REPORT_COLS, "%s", s);
}

// "  native: #03 pc 000000000004f2a8  /data/app/~~x/lib/arm64/libvibemachine.so (engine_render_block+88) (BuildId: ..)"
// -> "#03 libvibemachine.so (engine_render_block+88)"; "  at android.os.X.y(X.java:12)" -> "at android.os.X.y(X.java:12)"
static void frame_line(const char *l, char *out, size_t n) {
    while (*l == ' ') l++;
    if (strncmp(l, "native: ", 8) == 0) {
        const char *num = l + 8;
        const char *lib = strstr(l, "  /");
        const char *base = lib ? strrchr(lib, '/') : NULL;
        char tmp[200];
        if (base) snprintf(tmp, sizeof(tmp), "%.3s %s", num, base + 1);
        else snprintf(tmp, sizeof(tmp), "%s", num);
        char *b = strstr(tmp, " (BuildId");
        if (b) *b = 0;
        snprintf(out, n, "%s", tmp);
    } else {
        snprintf(out, n, "%s", l);
    }
}

// The interesting threads' top frames, from the saved dump.
static void summarise(const char *path) {
    FILE *f = fopen(path, "r");
    if (!f) return;
    char line[1024];
    int frames = -1;  // frames shown of the current thread (-1: not one we show)
    while (fgets(line, sizeof(line), f) && s_nlines < VM_REPORT_LINES) {
        line[strcspn(line, "\r\n")] = 0;
        if (line[0] == '"') {  // a thread's header: "name" prio=5 tid=1 Native
            const bool want = strncmp(line, "\"main\"", 6) == 0 || strncmp(line, "\"vm-", 4) == 0;
            frames = want ? 0 : -1;
            if (want) {
                char h[VM_REPORT_COLS];
                snprintf(h, sizeof(h), "%.60s", line);
                add_line(h);
            }
            continue;
        }
        if (frames < 0 || frames >= 8) continue;
        const char *t = line;
        while (*t == ' ') t++;
        if (strncmp(t, "native: #", 9) == 0 || strncmp(t, "at ", 3) == 0) {
            char fl[VM_REPORT_COLS];
            frame_line(line, fl, sizeof(fl));
            char shown[VM_REPORT_COLS];
            snprintf(shown, sizeof(shown), "  %s", fl);
            add_line(shown);
            frames++;
        }
    }
    fclose(f);
}

static jobject call_obj(JNIEnv *env, jobject o, const char *cls, const char *name, const char *sig, ...) {
    jclass c = (*env)->FindClass(env, cls);
    if (!c) return NULL;
    jmethodID m = (*env)->GetMethodID(env, c, name, sig);
    if (!m) return NULL;
    va_list ap;
    va_start(ap, sig);
    jobject r = (*env)->CallObjectMethodV(env, o, m, ap);
    va_end(ap);
    return r;
}

static bool exc(JNIEnv *env) {
    if (!(*env)->ExceptionCheck(env)) return false;
    (*env)->ExceptionClear(env);
    return true;
}

void anr_report_check(ANativeActivity *act) {
    char sdk[PROP_VALUE_MAX] = "";
    __system_property_get("ro.build.version.sdk", sdk);
    if (atoi(sdk) < 30) return;  // (ApplicationExitInfo: Android 11)
    mkdir("vibe-machine", 0777);  // (cwd: the app's files folder)

    JNIEnv *env;
    if ((*act->vm)->AttachCurrentThread(act->vm, &env, NULL) != JNI_OK) return;
    (*env)->PushLocalFrame(env, 64);

    jobject am = call_obj(env, act->clazz, "android/content/Context", "getSystemService",
                          "(Ljava/lang/String;)Ljava/lang/Object;", (*env)->NewStringUTF(env, "activity"));
    jobject list = NULL;
    if (!exc(env) && am)
        list = call_obj(env, am, "android/app/ActivityManager", "getHistoricalProcessExitReasons",
                        "(Ljava/lang/String;II)Ljava/util/List;", (*env)->NewStringUTF(env, "io.github.noble1911.vibemachine"),
                        (jint)0, (jint)8);
    if (exc(env) || !list) goto done;
    {
        jclass lc = (*env)->FindClass(env, "java/util/List");
        // The newest ANR among the last few exits (newest first): it may be
        // followed by ordinary ones, if "Wait" was chosen.
        const jint count = (*env)->CallIntMethod(env, list, (*env)->GetMethodID(env, lc, "size", "()I"));
        jmethodID get = (*env)->GetMethodID(env, lc, "get", "(I)Ljava/lang/Object;");
        jclass ic = (*env)->FindClass(env, "android/app/ApplicationExitInfo");
        jmethodID get_reason = (*env)->GetMethodID(env, ic, "getReason", "()I");
        jobject info = NULL;
        for (jint i = 0; i < count && !info; i++) {
            jobject e = (*env)->CallObjectMethod(env, list, get, i);
            if (exc(env)) goto done;
            if ((*env)->CallIntMethod(env, e, get_reason) == REASON_ANR) info = e;
        }
        if (exc(env) || !info) goto done;
        const jlong when = (*env)->CallLongMethod(env, info, (*env)->GetMethodID(env, ic, "getTimestamp", "()J"));
        if (exc(env)) goto done;

        // Once per report.
        long long seen = 0;
        FILE *sf = fopen(SEEN_FILE, "r");
        if (sf) {
            if (fscanf(sf, "%lld", &seen) != 1) seen = 0;
            fclose(sf);
        }
        if ((long long)when == seen) goto done;
        sf = fopen(SEEN_FILE, "w");
        if (sf) {
            fprintf(sf, "%lld\n", (long long)when);
            fclose(sf);
        }

        char path[96];
        snprintf(path, sizeof(path), "vibe-machine/anr-%lld.txt", (long long)when);
        FILE *out = fopen(path, "w");
        jstring desc = (jstring)(*env)->CallObjectMethod(env, info,
                                                         (*env)->GetMethodID(env, ic, "getDescription", "()Ljava/lang/String;"));
        const char *d = (!exc(env) && desc) ? (*env)->GetStringUTFChars(env, desc, NULL) : NULL;
        add_line("LAST TIME ANDROID SAID \"NOT RESPONDING\": (tap to hide)");
        {  // the reason, wrapped (what Android waited for is at the end)
            const char *r = d ? d : "(no reason given)";
            for (int i = 0; i < 5 && *r; i++) {
                char l[VM_REPORT_COLS];
                snprintf(l, sizeof(l), "%s%.88s", i ? "  " : "", r);
                add_line(l);
                r += strlen(r) < 88 ? strlen(r) : 88;
            }
        }
        if (out) fprintf(out, "%s\n\n", d ? d : "");
        if (d) (*env)->ReleaseStringUTFChars(env, desc, d);

        jobject in = (*env)->CallObjectMethod(env, info,
                                              (*env)->GetMethodID(env, ic, "getTraceInputStream", "()Ljava/io/InputStream;"));
        if (!exc(env) && in && out) {
            jclass isc = (*env)->FindClass(env, "java/io/InputStream");
            jmethodID rd = (*env)->GetMethodID(env, isc, "read", "([B)I");
            jbyteArray buf = (*env)->NewByteArray(env, 65536);
            for (;;) {
                const jint n = (*env)->CallIntMethod(env, in, rd, buf);
                if (exc(env) || n <= 0) break;
                jbyte *p = (*env)->GetByteArrayElements(env, buf, NULL);
                fwrite(p, 1, (size_t)n, out);
                (*env)->ReleaseByteArrayElements(env, buf, p, JNI_ABORT);
            }
            (*env)->CallVoidMethod(env, in, (*env)->GetMethodID(env, isc, "close", "()V"));
            exc(env);
        }
        if (out) {
            fclose(out);
            summarise(path);
            char l[VM_REPORT_COLS];
            snprintf(l, sizeof(l), "Saved: Android/data/.../files/%s", path);
            add_line(l);
        }
        LOG("ANR report: %s (%d lines)", path, s_nlines);
    }
done:
    exc(env);
    (*env)->PopLocalFrame(env, NULL);
    (*act->vm)->DetachCurrentThread(act->vm);
}
