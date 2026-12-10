// ndsp_aaudio.c -- the slice of ndsp audio_out.c uses, played by AAudio.
//
// One stereo PCM16 channel. audio_out.c queues wave buffers from its own
// thread (ndspChnWaveBufAdd); AAudio's callback plays them in order,
// marking each PLAYING then DONE, and fires the ndsp callback each time it
// runs, as the DSP fires it every frame. So audio_out.c keeps its design:
// the callback only signals, our thread refills.
//
// The queue is single-producer (the audio thread) single-consumer (AAudio's
// callback), lock-free. If the device goes away (headphones unplugged,
// Bluetooth), AAudio reports an error on its own thread; the stream is
// reopened from the main loop (ndsp_android_service).

#include <3ds.h>

#include <aaudio/AAudio.h>
#include <android/log.h>
#include <string.h>

#define LOG(...) __android_log_print(ANDROID_LOG_INFO, "VibeMachine", __VA_ARGS__)

#define QUEUE 16  // a power of two, more than audio_out.c ever queues

static AAudioStream *s_stream;
static float s_rate = 48000.0f;
static ndspCallback s_cb;
static void *s_cb_data;

static ndspWaveBuf *s_queue[QUEUE];
static u32 s_head, s_tail;  // written by the producer / the consumer (ever-growing)
static ndspWaveBuf *s_playing;
static u32 s_pos;            // frames of s_playing already played
static volatile u32 s_pos_pub;  // s_pos for ndspChnGetSamplePos
static volatile bool s_lost;

static aaudio_data_callback_result_t data_cb(AAudioStream *st, void *user, void *audio, int32_t frames) {
    (void)st;
    (void)user;
    int16_t *out = audio;
    while (frames > 0) {
        if (!s_playing) {
            const u32 tail = s_tail;
            if (tail == __atomic_load_n(&s_head, __ATOMIC_ACQUIRE)) break;  // ran dry
            s_playing = s_queue[tail % QUEUE];
            __atomic_store_n(&s_tail, tail + 1, __ATOMIC_RELEASE);
            s_pos = 0;
            s_playing->status = NDSP_WBUF_PLAYING;
        }
        u32 n = s_playing->nsamples - s_pos;
        if (n > (u32)frames) n = (u32)frames;
        memcpy(out, s_playing->data_pcm16 + 2 * s_pos, n * 2 * sizeof(int16_t));
        out += 2 * n;
        frames -= (int32_t)n;
        s_pos += n;
        if (s_pos >= s_playing->nsamples) {
            __atomic_store_n(&s_playing->status, NDSP_WBUF_DONE, __ATOMIC_RELEASE);
            s_playing = NULL;
            s_pos = 0;
        }
    }
    if (frames > 0) memset(out, 0, (size_t)frames * 2 * sizeof(int16_t));
    s_pos_pub = s_pos;
    if (s_cb) s_cb(s_cb_data);
    return AAUDIO_CALLBACK_RESULT_CONTINUE;
}

static void error_cb(AAudioStream *st, void *user, aaudio_result_t err) {
    (void)st;
    (void)user;
    LOG("audio stream error %d: will reopen", (int)err);
    s_lost = true;  // (never close a stream from its own callback)
}

static bool open_stream(void) {
    AAudioStreamBuilder *b;
    if (AAudio_createStreamBuilder(&b) != AAUDIO_OK) return false;
    AAudioStreamBuilder_setDirection(b, AAUDIO_DIRECTION_OUTPUT);
    AAudioStreamBuilder_setFormat(b, AAUDIO_FORMAT_PCM_I16);
    AAudioStreamBuilder_setChannelCount(b, 2);
    AAudioStreamBuilder_setSampleRate(b, (int32_t)s_rate);  // AMY's rate: AAudio resamples if the device differs
    AAudioStreamBuilder_setPerformanceMode(b, AAUDIO_PERFORMANCE_MODE_LOW_LATENCY);
    AAudioStreamBuilder_setSharingMode(b, AAUDIO_SHARING_MODE_SHARED);
    AAudioStreamBuilder_setDataCallback(b, data_cb, NULL);
    AAudioStreamBuilder_setErrorCallback(b, error_cb, NULL);
    aaudio_result_t rc = AAudioStreamBuilder_openStream(b, &s_stream);
    AAudioStreamBuilder_delete(b);
    if (rc != AAUDIO_OK) {
        LOG("AAudio open failed: %s", AAudio_convertResultToText(rc));
        s_stream = NULL;
        return false;
    }
    // Two bursts of buffering: low latency, and a little room.
    const int32_t burst = AAudioStream_getFramesPerBurst(s_stream);
    AAudioStream_setBufferSizeInFrames(s_stream, burst * 2);
    LOG("AAudio: %d Hz, burst %d, buffer %d, mode %d", AAudioStream_getSampleRate(s_stream), burst,
        AAudioStream_getBufferSizeInFrames(s_stream), AAudioStream_getPerformanceMode(s_stream));
    if (AAudioStream_requestStart(s_stream) != AAUDIO_OK) {
        AAudioStream_close(s_stream);
        s_stream = NULL;
        return false;
    }
    return true;
}

Result ndspInit(void) {
    s_head = s_tail = 0;
    s_playing = NULL;
    s_lost = false;
    return open_stream() ? 0 : -1;
}

void ndspExit(void) {
    if (s_stream) {
        AAudioStream_requestStop(s_stream);
        AAudioStream_close(s_stream);
        s_stream = NULL;
    }
    s_cb = NULL;
}

// Main loop, once a frame: reopen a stream the system took away.
void ndsp_android_service(void) {
    if (!s_lost || !s_stream) return;
    s_lost = false;
    AAudioStream_close(s_stream);  // (its callback has stopped)
    s_stream = NULL;
    // What was queued is still queued (the new stream plays it). A buffer
    // cut off mid-play is finished, so audio_out.c refills it.
    if (s_playing) {
        s_playing->status = NDSP_WBUF_DONE;
        s_playing = NULL;
    }
    open_stream();
}

// Background: stop and start the stream with the app (no sound while it
// can't be seen, as on a 3DS with its lid shut).
void ndsp_android_pause(bool paused) {
    if (!s_stream) return;
    if (paused) AAudioStream_requestPause(s_stream);
    else AAudioStream_requestStart(s_stream);
}

void ndspSetOutputMode(ndspOutputMode mode) { (void)mode; }
void ndspSetCallback(ndspCallback cb, void *data) {
    s_cb_data = data;
    s_cb = cb;
}
void ndspChnReset(int id) { (void)id; }
void ndspChnSetInterp(int id, ndspInterpType type) {
    (void)id;
    (void)type;
}
void ndspChnSetRate(int id, float rate) {
    (void)id;
    if (rate == s_rate) return;
    s_rate = rate;  // (set before any buffer is queued: reopen at this rate)
    if (s_stream) {
        AAudioStream_requestStop(s_stream);
        AAudioStream_close(s_stream);
        s_stream = NULL;
        open_stream();
    }
}
void ndspChnSetFormat(int id, u16 format) {
    (void)id;
    (void)format;
}
void ndspChnSetMix(int id, float mix[12]) {
    (void)id;
    (void)mix;
}

void ndspChnWaveBufAdd(int id, ndspWaveBuf *buf) {
    (void)id;
    const u32 head = s_head;
    if (head - __atomic_load_n(&s_tail, __ATOMIC_ACQUIRE) >= QUEUE) return;  // (can't happen: 4 buffers)
    buf->status = NDSP_WBUF_QUEUED;
    s_queue[head % QUEUE] = buf;
    __atomic_store_n(&s_head, head + 1, __ATOMIC_RELEASE);
}

u32 ndspChnGetSamplePos(int id) {
    (void)id;
    return s_pos_pub;
}
