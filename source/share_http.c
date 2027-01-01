#ifdef VM_SHARE
#include "share.h"
#include <stdio.h>
#include <stdlib.h>
#include <sys/stat.h>

#ifdef __3DS__
#include <3ds.h>
#include <curl/curl.h>
#include <malloc.h>

typedef struct { FILE *file; size_t remaining; } Sink;
static size_t receive(char *buf, size_t size, size_t nmemb, void *arg) {
    Sink *out = arg;
    size_t n = size * nmemb;
    if (n > out->remaining) return 0;
    out->remaining -= n;
    return fwrite(buf, 1, n, out->file);
}

int share_http(const char *url, const char *upload, const char *dest, int limit) {
    const size_t pool_size = 1024 * 1024;
    void *pool = memalign(4096, pool_size);
    if (!pool || R_FAILED(socInit(pool, pool_size))) {
        free(pool);
        return 0;
    }
    long status = 0;
    FILE *input = upload ? fopen(upload, "rb") : NULL;
    Sink sink = {fopen(dest, "wb"), (size_t)limit};
    struct stat st;
    struct curl_slist *headers = NULL;
    CURL *c = curl_global_init(CURL_GLOBAL_DEFAULT) == CURLE_OK ? curl_easy_init() : NULL;
    if (c && sink.file && (!upload || (input && !stat(upload, &st)))) {
        curl_easy_setopt(c, CURLOPT_URL, url);
        curl_easy_setopt(c, CURLOPT_CAINFO, "romfs:/share-ca.pem");
        curl_easy_setopt(c, CURLOPT_CONNECTTIMEOUT, 10L);
        curl_easy_setopt(c, CURLOPT_TIMEOUT, upload || limit > 512 ? 120L : 18L);
        curl_easy_setopt(c, CURLOPT_LOW_SPEED_LIMIT, 64L);
        curl_easy_setopt(c, CURLOPT_LOW_SPEED_TIME, 15L);
        curl_easy_setopt(c, CURLOPT_WRITEFUNCTION, receive);
        curl_easy_setopt(c, CURLOPT_WRITEDATA, &sink);
        curl_easy_setopt(c, CURLOPT_USERAGENT, "VibeMachine/1");
        if (upload) {
            headers = curl_slist_append(headers, "Content-Type: application/octet-stream");
            headers = curl_slist_append(headers, "Expect:");
            curl_easy_setopt(c, CURLOPT_HTTPHEADER, headers);
            curl_easy_setopt(c, CURLOPT_POST, 1L);
            curl_easy_setopt(c, CURLOPT_READDATA, input);
            curl_easy_setopt(c, CURLOPT_POSTFIELDSIZE, (long)st.st_size);
        }
        CURLcode rc = curl_easy_perform(c);
        if (rc == CURLE_OK) curl_easy_getinfo(c, CURLINFO_RESPONSE_CODE, &status);
        else if (rc == CURLE_PEER_FAILED_VERIFICATION || rc == CURLE_SSL_CACERT_BADFILE) status = -2;
        else status = -(100 + (int)rc);
    }
    if (input) fclose(input);
    if (sink.file && fclose(sink.file)) status = -1;
    if (c) curl_easy_cleanup(c);
    curl_slist_free_all(headers);
    curl_global_cleanup();
    socExit();
    free(pool);
    return (int)status;
}
#elif defined(__ANDROID__)
#include <jni.h>
#include <unistd.h>
#include "vm_android.h"

int share_http(const char *url, const char *upload, const char *dest, int limit) {
    ANativeActivity *act = platform_activity();
    char cwd[512], src[768], dst[768];
    if (!getcwd(cwd, sizeof(cwd))) return -1;
    snprintf(dst, sizeof(dst), "%s/%s", cwd, dest);
    if (upload) snprintf(src, sizeof(src), "%s/%s", cwd, upload);
    JNIEnv *e = NULL;
    if (!act || (*act->vm)->AttachCurrentThread(act->vm, &e, NULL) != JNI_OK) return 0;
    int status = 0;
    // A native worker's default FindClass loader cannot see the application's classes.
    jclass cls = (*e)->GetObjectClass(e, act->clazz);
    jmethodID get = (*e)->GetMethodID(e, cls, "getClassLoader", "()Ljava/lang/ClassLoader;");
    jobject loader = get ? (*e)->CallObjectMethod(e, act->clazz, get) : NULL;
    if ((*e)->ExceptionCheck(e) || !loader) goto done;
    jclass lc = (*e)->GetObjectClass(e, loader);
    jmethodID load = (*e)->GetMethodID(e, lc, "loadClass", "(Ljava/lang/String;)Ljava/lang/Class;");
    if (!load) goto done;
    jstring name = (*e)->NewStringUTF(e, "io.github.noble1911.vibemachine.ShareHttp");
    jclass http = (jclass)(*e)->CallObjectMethod(e, loader, load, name);
    if ((*e)->ExceptionCheck(e) || !http) goto done;
    jmethodID method = (*e)->GetStaticMethodID(e, http, "transfer",
        "(Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;I)I");
    if (method) {
        jstring address = (*e)->NewStringUTF(e, url);
        jstring in = upload ? (*e)->NewStringUTF(e, src) : NULL;
        jstring out = (*e)->NewStringUTF(e, dst);
        status = (*e)->CallStaticIntMethod(e, http, method, address, in, out, limit);
    }
done:
    if ((*e)->ExceptionCheck(e)) { (*e)->ExceptionClear(e); status = 0; }
    (*act->vm)->DetachCurrentThread(act->vm);
    return status;
}
#endif
#endif
