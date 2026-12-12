// ndsp_aaudio.c -- the slice of ndsp audio_out.c uses, played by AAudio.
//
// One stereo PCM16 channel. audio_out.c queues wave buffers from its own
// thread (ndspChnWaveBufAdd); AAudio's callback plays them in order,
// marking each PLAYING then DONE, and fires the ndsp callback each time it
// runs, as the DSP fires it every frame. So audio_out.c keeps its design:
// the callback only signals, our thread refills.
//
// Latency: audio_out.c refills every buffer it gets back, so what decides
// how much sound waits in the queue is how many buffers we give back. A
// played buffer is held (VM_WBUF_HELD) until the queue drops below the
// target, a little more than the two bursts AAudio itself buffers; then it
// goes back DONE and audio_out.c fills it with the newest sound. With
// one-block (128-frame) buffers that is about 8-15 ms on a phone.
//
// The queue is single-producer (the audio thread) single-consumer (AAudio's
// callback), lock-free. If the device goes away (headphones unplugged,
// Bluetooth), AAudio reports an error on its own thread; the stream is
// reopened from the main loop (ndsp_android_service). Not every loss is
// reported (a paused stream can be taken away silently), so the app closes
// its stream in the background and opens a new one when it's back, and a
// stream whose callback has gone quiet for a second is reopened too.

#include <3ds.h>

#include <aaudio/AAudio.h>
#include <android/log.h>
#include <string.h>

#define LOG(...) __android_log_print(ANDROID_LOG_INFO, "VibeMachine", __VA_ARGS__)

#define QUEUE 64  // a power of two, more than audio_out.c's buffers (NUM_WAVEBUFS)
#define VM_WBUF_HELD 4  // played, not yet handed back (not an ndsp status)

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
static bool s_wanted;        // between ndspInit and ndspExit (main thread, as the rest here)
static bool s_background;
static u32 s_calls;          // callbacks so far (atomic): the stream is alive
static u32 s_calls_seen;
static u64 s_alive_at, s_tried_at;  // ticks: the last sign of life, the last try to open
static int32_t s_xruns;

static ndspWaveBuf *s_held[QUEUE];  // played buffers waiting to go back (the callback's own)
static u32 s_held_n;
static u32 s_released;              // handed back, not yet queued again (both threads: atomic)
static u32 s_buf_frames = 128;
static u32 s_target = 384;          // frames to keep queued (set from the stream's burst)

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
            __atomic_store_n(&s_playing->status, VM_WBUF_HELD, __ATOMIC_RELEASE);
            if (s_held_n < QUEUE) s_held[s_held_n++] = s_playing;
            s_playing = NULL;
            s_pos = 0;
        }
    }
    if (frames > 0) memset(out, 0, (size_t)frames * 2 * sizeof(int16_t));
    // Hand back as many played buffers as the queue needs to reach the target.
    {
        const u32 queued = (__atomic_load_n(&s_head, __ATOMIC_ACQUIRE) - s_tail) * s_buf_frames +
                           (s_playing ? s_playing->nsamples - s_pos : 0);
        while (s_held_n > 0 && queued + __atomic_load_n(&s_released, __ATOMIC_ACQUIRE) * s_buf_frames < s_target) {
            ndspWaveBuf *b = s_held[--s_held_n];
            __atomic_add_fetch(&s_released, 1, __ATOMIC_ACQ_REL);
            __atomic_store_n(&b->status, NDSP_WBUF_DONE, __ATOMIC_RELEASE);
        }
    }
    s_pos_pub = s_pos;
    __atomic_add_fetch(&s_calls, 1, __ATOMIC_RELAXED);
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
    s_tried_at = s_alive_at = svcGetSystemTick();
    s_xruns = 0;
    s_lost = false;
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
    // Our own queue: what one callback takes, and a block to spare.
    s_target = (u32)(burst > 0 ? burst : 192) + 2 * 128;
    if (s_target < 384) s_target = 384;
    LOG("queue target %u frames", (unsigned)s_target);
    LOG("AAudio: %d Hz, burst %d, buffer %d, mode %d", AAudioStream_getSampleRate(s_stream), burst,
        AAudioStream_getBufferSizeInFrames(s_stream), AAudioStream_getPerformanceMode(s_stream));
    if (AAudioStream_requestStart(s_stream) != AAUDIO_OK) {
        AAudioStream_close(s_stream);
        s_stream = NULL;
        return false;
    }
    return true;
}

// Main thread only. What was queued stays queued, for the next stream. A
// buffer cut off mid-play counts as played.
static void close_stream(void) {
    if (!s_stream) return;
    AAudioStream_requestStop(s_stream);
    AAudioStream_close(s_stream);  // (its callback has finished)
    s_stream = NULL;
    if (s_playing) {
        s_playing->status = VM_WBUF_HELD;
        if (s_held_n < QUEUE) s_held[s_held_n++] = s_playing;
        s_playing = NULL;
        s_pos = 0;
    }
}

Result ndspInit(void) {
    s_head = s_tail = 0;
    s_held_n = 0;
    s_released = 0;
    s_playing = NULL;
    s_background = false;
    s_wanted = open_stream();
    return s_wanted ? 0 : -1;
}

void ndspExit(void) {
    s_wanted = false;
    close_stream();
    s_cb = NULL;
}

// Main loop, once a frame: see that the sound is still running.
void ndsp_android_service(void) {
    if (!s_wanted || s_background) return;
    const u64 now = svcGetSystemTick();
    if (s_stream) {
        const int32_t x = AAudioStream_getXRunCount(s_stream);
        if (x > s_xruns) LOG("audio underruns: %d", (int)x);  // (adb logcat -s VibeMachine)
        s_xruns = x;
        const u32 calls = __atomic_load_n(&s_calls, __ATOMIC_RELAXED);
        if (calls != s_calls_seen) {
            s_calls_seen = calls;
            s_alive_at = now;
        } else if (now - s_alive_at > SYSCLOCK_ARM11) {
            LOG("audio stream silent for a second (state %d): reopening", (int)AAudioStream_getState(s_stream));
            s_lost = true;
        }
        if (!s_lost) return;
        close_stream();
        open_stream();
    } else if (now - s_tried_at > SYSCLOCK_ARM11 / 2) {  // it wouldn't open: keep trying
        open_stream();
    }
}

// The app goes to the background: no sound while it can't be seen, as on a
// 3DS with its lid shut. Back: a new stream (the old one may be dead by now,
// or the sound may go somewhere else).
void ndsp_android_pause(bool paused) {
    if (paused == s_background) return;
    s_background = paused;
    if (!s_wanted) return;
    if (paused) close_stream();
    else if (!s_stream) open_stream();  // (if it fails, ndsp_android_service tries again)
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
        close_stream();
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
    // One of ours coming back (not a fresh buffer): no longer outstanding.
    u32 r = __atomic_load_n(&s_released, __ATOMIC_ACQUIRE);
    while (r > 0 && !__atomic_compare_exchange_n(&s_released, &r, r - 1, false, __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE)) {
    }
    s_buf_frames = buf->nsamples;
    buf->status = NDSP_WBUF_QUEUED;
    s_queue[head % QUEUE] = buf;
    __atomic_store_n(&s_head, head + 1, __ATOMIC_RELEASE);
}

u32 ndspChnGetSamplePos(int id) {
    (void)id;
    return s_pos_pub;
}
