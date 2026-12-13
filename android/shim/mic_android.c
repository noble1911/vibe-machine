// mic_android.c -- mic.h on Android: an AAudio input stream, brought down
// to the sampler's rate. The first time, Android asks whether the app may
// listen; until you've said yes nothing records (and REC can be tapped
// again).

#include "mic.h"

#include <aaudio/AAudio.h>
#include <android/log.h>
#include <jni.h>
#include <stdlib.h>

#include "sampler.h"
#include "vm_android.h"

static AAudioStream *s_in;
static int s_rate, s_channels;
static int16_t s_take[MIC_MAX_FRAMES];
static int s_frames, s_max;
static float s_level;
static float s_sum;  // the output sample being averaged...
static int s_n;      // ...from this many input ones
static float s_phase;

// Whether we may; asks if not.
static bool allowed(void) {
    ANativeActivity *act = platform_activity();
    JNIEnv *env = NULL;
    if (!act || (*act->vm)->AttachCurrentThread(act->vm, &env, NULL) != JNI_OK) return false;
    bool ok = false;
    if ((*env)->PushLocalFrame(env, 8) == 0) {
        jclass cls = (*env)->GetObjectClass(env, act->clazz);
        jmethodID check = (*env)->GetMethodID(env, cls, "checkSelfPermission", "(Ljava/lang/String;)I");
        jmethodID request = (*env)->GetMethodID(env, cls, "requestPermissions", "([Ljava/lang/String;I)V");
        jstring name = (*env)->NewStringUTF(env, "android.permission.RECORD_AUDIO");
        if (check && request && name) {
            ok = (*env)->CallIntMethod(env, act->clazz, check, name) == 0;
            if (!ok) {
                jobjectArray list = (*env)->NewObjectArray(env, 1, (*env)->FindClass(env, "java/lang/String"), name);
                if (list) (*env)->CallVoidMethod(env, act->clazz, request, list, 1);
            }
        }
        if ((*env)->ExceptionCheck(env)) {
            (*env)->ExceptionDescribe(env);
            (*env)->ExceptionClear(env);
            ok = false;
        }
        (*env)->PopLocalFrame(env, NULL);
    }
    (*act->vm)->DetachCurrentThread(act->vm);
    return ok;
}

static void shut(void) {
    if (!s_in) return;
    AAudioStream_requestStop(s_in);
    AAudioStream_close(s_in);
    s_in = NULL;
}

bool mic_init(void) { return true; }
void mic_exit(void) { shut(); }

void mic_start(int max_frames) {
    if (s_in || !allowed()) return;
    s_max = max_frames < MIC_MAX_FRAMES ? max_frames : MIC_MAX_FRAMES;
    s_frames = 0;
    s_level = s_sum = s_phase = 0.0f;
    s_n = 0;
    AAudioStreamBuilder *b = NULL;
    if (AAudio_createStreamBuilder(&b) != AAUDIO_OK) return;
    AAudioStreamBuilder_setDirection(b, AAUDIO_DIRECTION_INPUT);
    AAudioStreamBuilder_setFormat(b, AAUDIO_FORMAT_PCM_I16);
    AAudioStreamBuilder_setChannelCount(b, 1);
    const aaudio_result_t r = AAudioStreamBuilder_openStream(b, &s_in);
    AAudioStreamBuilder_delete(b);
    if (r != AAUDIO_OK) {
        s_in = NULL;
    } else if (AAudioStream_getFormat(s_in) != AAUDIO_FORMAT_PCM_I16 || AAudioStream_requestStart(s_in) != AAUDIO_OK) {
        AAudioStream_close(s_in);
        s_in = NULL;
    }
    if (!s_in) {
        __android_log_print(ANDROID_LOG_WARN, "VibeMachine", "mic: can't open an input (%s)", AAudio_convertResultToText(r));
        return;
    }
    s_rate = AAudioStream_getSampleRate(s_in);
    s_channels = AAudioStream_getChannelCount(s_in);
}

bool mic_poll(void) {
    if (!s_in) return false;
    int16_t buf[2048];
    int peak = 0, got;
    const float step = (float)SAMPLER_RATE / s_rate;
    while (s_frames < s_max && (got = AAudioStream_read(s_in, buf, 2048 / s_channels, 0)) > 0) {
        for (int i = 0; i < got && s_frames < s_max; i++) {
            const int16_t v = buf[i * s_channels];
            if (abs(v) > peak) peak = abs(v);
            s_sum += v;
            s_n++;
            s_phase += step;
            while (s_phase >= 1.0f && s_frames < s_max) {  // the average of what went by since the last
                s_take[s_frames++] = (int16_t)(s_sum / s_n);
                s_phase -= 1.0f;
                if (s_phase < 1.0f) s_sum = 0.0f, s_n = 0;
            }
        }
    }
    const float lvl = peak / 32768.0f;
    s_level = lvl > s_level ? lvl : s_level * 0.85f;
    // (Full, or the stream's gone: the app was away, or something took the mic.)
    return s_frames < s_max && AAudioStream_getState(s_in) != AAUDIO_STREAM_STATE_DISCONNECTED;
}

int16_t *mic_stop(int *frames) {
    if (s_in) mic_poll();
    shut();
    *frames = s_frames;
    return s_take;
}

bool mic_recording(void) { return s_in != NULL; }
float mic_level(void) { return s_level; }
int mic_frames(void) { return s_frames; }
