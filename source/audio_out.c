// audio_out.c -- see audio_out.h.
//
// Design: one ndsp channel plays stereo PCM16 from a ring of wave buffers.
// ndsp calls our callback once per DSP frame (~5 ms); the callback only
// signals an event, and a dedicated high-priority thread does the refill so
// AMY never runs inside ndsp's own thread.

#include "audio_out.h"

#include <3ds.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "radio.h"
#include "click.h"
#include "engine.h"
#ifdef VM_PERF2
#include "perf_timing.h"
#endif
#include "fx.h"
#include "mixer.h"
#include "mixes.h"
#include "punch.h"
#include "seq.h"
#include "tape.h"

#define CHANNEL 0
// The 3DS: 4 buffers of 4 blocks (3 for the lower-rate trial). Android
// (android/app/CMakeLists.txt) uses many one-block buffers instead, and its
// ndsp (android/shim/ndsp_aaudio.c) hands back only as many as the phone's
// audio needs queued: a short queue, so a key sounds soon after the touch.
#ifndef NUM_WAVEBUFS
#define NUM_WAVEBUFS 4
#endif
#ifndef BLOCKS_PER_WAVEBUF
#define BLOCKS_PER_WAVEBUF 4
#endif
#define AUDIO_STACK_SIZE (128 * 1024)

static ndspWaveBuf s_wavebufs[NUM_WAVEBUFS];
#ifndef __ANDROID__
#include "audio_queue.h"
static AudioQueueMeter s_queue_meter;
#endif
#ifdef VM_GAP_LOG
#include "../tests/gap_log.h"
#endif
static int16_t *s_audio_mem;
static int s_frames_per_wavebuf;

static Thread s_thread;
static LightEvent s_event;
static volatile bool s_quit;
static bool s_running;

static LightLock s_stats_lock;
static AudioStats s_stats;
static int16_t s_scope[SCOPE_POINTS];
static uint64_t s_peak_window_start;

// Mixdown capture ring: the audio thread writes, the main thread reads.
#define CAP_FRAMES (44100 * 3)
static int16_t *s_cap;
static uint32_t s_cap_w, s_cap_r;  // frames written / read, ever (wrap is fine: unsigned)
static volatile bool s_capturing;
static volatile uint32_t s_cap_dropped;

void audio_out_capture(bool on) {
    if (on && !s_cap) s_cap = (int16_t *)malloc(CAP_FRAMES * 2 * sizeof(int16_t));
    if (on && !s_cap) return;
    if (on && !s_capturing) {  // starting: from now on (already on: carry on)
        __atomic_store_n(&s_cap_r, __atomic_load_n(&s_cap_w, __ATOMIC_ACQUIRE), __ATOMIC_RELEASE);
        s_cap_dropped = 0;
    }
    s_capturing = on;
}

static void capture_block(const int16_t *block, int frames) {
    if (!s_capturing || !s_cap) return;
    const uint32_t w = __atomic_load_n(&s_cap_w, __ATOMIC_RELAXED), r = __atomic_load_n(&s_cap_r, __ATOMIC_ACQUIRE);
    if (CAP_FRAMES - (w - r) < (uint32_t)frames) {
        s_cap_dropped += (uint32_t)frames;
        return;
    }
    uint32_t k = w % CAP_FRAMES;  // one divide a block, not one a frame
    for (int i = 0; i < frames; i++) {
        s_cap[2 * k] = block[2 * i];
        s_cap[2 * k + 1] = block[2 * i + 1];
        if (++k == CAP_FRAMES) k = 0;
    }
    __atomic_store_n(&s_cap_w, w + (uint32_t)frames, __ATOMIC_RELEASE);
}

int audio_out_capture_read(int16_t *out, int max_frames) {
    if (!s_cap) return 0;
    const uint32_t r = __atomic_load_n(&s_cap_r, __ATOMIC_RELAXED), w = __atomic_load_n(&s_cap_w, __ATOMIC_ACQUIRE);
    uint32_t n = w - r;
    if (n > (uint32_t)max_frames) n = (uint32_t)max_frames;
    uint32_t k = r % CAP_FRAMES;
    for (uint32_t i = 0; i < n; i++) {
        out[2 * i] = s_cap[2 * k];
        out[2 * i + 1] = s_cap[2 * k + 1];
        if (++k == CAP_FRAMES) k = 0;
    }
    __atomic_store_n(&s_cap_r, r + n, __ATOMIC_RELEASE);
    return (int)n;
}

uint32_t audio_out_capture_dropped(void) { return s_cap_dropped; }

// Diagnostics (for the perf log): the audio thread's own schedule.
static AudioDiag s_diag;
static uint64_t s_last_cb, s_last_wake;
static uint32_t us_since(uint64_t *last) {
    const uint64_t now = svcGetSystemTick();
    const uint32_t us = *last ? (uint32_t)((now - *last) * 1000000ULL / SYSCLOCK_ARM11) : 0;
    *last = now;
    return us;
}
AudioDiag audio_out_diag(void) {
    AudioDiag d = s_diag;  // (unlocked: counters for a log, a torn read doesn't matter)
    memset(&s_diag, 0, sizeof(s_diag));
    return d;
}

static void ndsp_callback(void *arg) {
#ifndef __ANDROID__
    if (!s_quit) {
        audio_queue_sample(&s_queue_meter, s_wavebufs, NUM_WAVEBUFS);
#ifdef VM_GAP_LOG
        gap_callback(!s_queue_meter.ready);
#elif defined(VM_PERF2)
        if (!s_queue_meter.ready) __atomic_fetch_add(&perf_dry_frames, 1, __ATOMIC_RELAXED);
#endif
    }
#endif
    {
        const uint32_t us = us_since(&s_last_cb);
        s_diag.callbacks++;
        if (us > s_diag.callback_gap_us) s_diag.callback_gap_us = us;
    }
    (void)arg;
    LightEvent_Signal(&s_event);
}

static void record_block(const int16_t *block, int frames, uint64_t ticks) {
    const double block_ticks = (double)frames / engine_sample_rate() * SYSCLOCK_ARM11;
    float load = (float)(ticks / block_ticks);

    int peak = 0;
    for (int i = 0; i < frames * 2; i++) {
        int v = block[i] < 0 ? -block[i] : block[i];
        if (v > peak) peak = v;
    }

    LightLock_Lock(&s_stats_lock);
    s_stats.load = s_stats.load * 0.95f + load * 0.05f;
    uint64_t now = svcGetSystemTick();
    if (now - s_peak_window_start > SYSCLOCK_ARM11) {
        s_peak_window_start = now;
        s_stats.load_peak = load;
    } else if (load > s_stats.load_peak) {
        s_stats.load_peak = load;
    }
    float level = peak / 32768.0f;
    s_stats.level = level > s_stats.level ? level : s_stats.level * 0.92f;
    s_stats.blocks++;
    // Rolling window of the newest SCOPE_POINTS frames (mono mix).
    int n = frames < SCOPE_POINTS ? frames : SCOPE_POINTS;
    memmove(s_scope, s_scope + n, (SCOPE_POINTS - n) * sizeof(int16_t));
    for (int i = 0; i < n; i++) {
        const int16_t *f = block + 2 * (frames - n + i);
        s_scope[SCOPE_POINTS - n + i] = (int16_t)((f[0] + f[1]) / 2);
    }
    LightLock_Unlock(&s_stats_lock);
#ifdef VM_GAP_LOG
    gap_block(peak);
#endif
}

// The sequencer's clock, on the sample clock: steps that fall due send
// their notes to the engine, which renders them into the next block it
// hands back (it runs one block ahead: see engine_render_block).
static SeqClock s_clk, s_clk_next;
static void block_safe_point(void) {
    seq_advance(engine_block_frames(), engine_sample_rate());
    s_clk_next = seq_clock();
    if (s_clk_next.bpm != s_clk.bpm) engine_set_tempo((float)s_clk_next.bpm);
}

static void render_studio(int16_t *dst) {
    const int frames = engine_block_frames();
    for (int b = 0; b < BLOCKS_PER_WAVEBUF; b++) {
        // The CPU meter times all of the block's work, not just the synth.
#ifdef VM_GAP_LOG
        gap_begin(&s_clk);
#endif
        const uint64_t t0 = svcGetSystemTick();
        // The sequencer's clock runs inside the engine's block, at its safe
        // point (block_safe_point, below).
        const int16_t *block = engine_render_block(block_safe_point);
#ifdef VM_GAP_LOG
        gap_master(block, frames);
#endif
#ifdef VM_PERF2
        uint64_t stage = svcGetSystemTick();
#endif
        // PUNCH and the FX pad's recorded moves follow the step whose notes
        // are in THIS block: the one the sequencer fired a block ago.
        punch_clock(s_clk.fired, s_clk.step, s_clk.playing, s_clk.punch, (float)s_clk.bpm);
        if (s_clk.fired)  // on their step, to the sample
            fx_auto_step(s_clk.fx, s_clk.fx_x / 255.0f, s_clk.fx_y / 255.0f, true);
        else if (!s_clk.playing)
            fx_auto_step(0, 0.0f, 0.0f, false);
        const SeqClock heard = s_clk;  // (the beat that's in this block: for the metronome)
        s_clk = s_clk_next;
        // The tape goes by the step itself, not by when its notes come out (a
        // block later): so a take, which hears them a block late, plays back
        // in time with them.
        const bool counting = s_clk.count > 0;  // (the tape starts when the sequencer does)
        if (!counting) {
            tape_clock(s_clk.bpm, s_clk.playing, s_clk.fired, s_clk.step, s_clk.bars);
            if (s_clk.over) tape_song_over();
            tape_row(s_clk.tapes_off, s_clk.top ? TAPE_ROW_TOP : s_clk.row ? TAPE_ROW_START : TAPE_ROW_SAME);
        }
        memcpy(dst, block, (size_t)frames * 2 * sizeof(int16_t));
        if (!counting) tape_play_block(dst, frames, engine_sample_rate());  // the tape plays along...
#ifdef VM_PERF2
        { uint64_t now = svcGetSystemTick(); perf_timing.tape += now - stage; stage = now; }
#endif
        punch_process(dst, frames);                          // ...PUNCH-ins and the performance FX go
#ifdef VM_PERF2
        { uint64_t now = svcGetSystemTick(); perf_timing.punch += now - stage; stage = now; }
#endif
        fx_process(dst, frames);                             // over everything...
#ifdef VM_PERF2
        { uint64_t now = svcGetSystemTick(); perf_timing.fx += now - stage; stage = now; }
#endif
        if (!counting) tape_record_block(dst, frames);       // ...(the armed track, and a bounce, record)
        capture_block(dst, frames);                          // the mixdown, if one is running
        mix_play_block(dst, frames, engine_sample_rate());   // a finished mix, played back
        click_block(dst, frames, engine_sample_rate(), &heard);  // the metronome: for your ears only
#ifdef VM_PERF2
        { uint64_t now = svcGetSystemTick(); perf_timing.tail += now - stage; stage = now; }
#endif
        const uint64_t block_ticks = svcGetSystemTick() - t0;
        engine_block_done((uint32_t)block_ticks);
#ifdef VM_PERF2
        const uint64_t stats_start = svcGetSystemTick();
#endif
        record_block(dst, frames, block_ticks);
#ifdef VM_PERF2
        perf_timing.stats += svcGetSystemTick() - stats_start;
#endif
#ifdef VM_DEMO
        memset(dst, 0, (size_t)frames * 2 * sizeof(int16_t));  // attract mode: scope moves, speakers stay quiet
#endif
        dst += frames * 2;
    }
}

static void fill_wavebuf(ndspWaveBuf *wb) {
#if (defined(__3DS__) || defined(__ANDROID__)) && !defined(VM_PERF)
    // Radio owns this entire wave buffer. No synth, transport, FX or tape.
    if (!radio_audio(wb->data_pcm16, s_frames_per_wavebuf))
#endif
        render_studio(wb->data_pcm16);
    const uint64_t tq = svcGetSystemTick();
    DSP_FlushDataCache(wb->data_pcm16, (u32)s_frames_per_wavebuf * 2 * sizeof(int16_t));
#ifdef VM_PERF2
    const uint64_t flushed = svcGetSystemTick();
#endif
    ndspChnWaveBufAdd(CHANNEL, wb);
#ifdef VM_PERF2
    perf_timing.submit += svcGetSystemTick() - tq;
    perf_timing.flush += flushed - tq;
    perf_timing.submissions++;
#endif
    {
        const uint32_t us = (uint32_t)((svcGetSystemTick() - tq) * 1000000ULL / SYSCLOCK_ARM11);
        if (us > s_diag.queue_us) s_diag.queue_us = us;
    }
}

static void audio_thread(void *arg) {
    (void)arg;
    while (!s_quit) {
        {
            const uint32_t us = us_since(&s_last_wake);
            s_diag.wakes++;
            if (us > s_diag.wake_gap_us) s_diag.wake_gap_us = us;
        }
        int filled = 0;
        const uint64_t tfill = svcGetSystemTick();
#if defined(VM_PERF2) || defined(VM_GAP_LOG)
        unsigned ready = 0;
        for (int i = 0; i < NUM_WAVEBUFS; ++i) {
            u8 st = s_wavebufs[i].status;
            ready += st == NDSP_WBUF_PLAYING || st == NDSP_WBUF_QUEUED;
        }
#ifdef VM_GAP_LOG
        gap_ready(ready);
#else
        if (!perf_timing.pre_checks || ready < perf_timing.pre_min) perf_timing.pre_min = ready;
        ++perf_timing.pre_checks;
        if (!ready) ++perf_timing.pre_empty;
#endif
#endif
        for (int i = 0; i < NUM_WAVEBUFS; i++) {
            u8 st = s_wavebufs[i].status;
            if (st == NDSP_WBUF_FREE || st == NDSP_WBUF_DONE) {
                fill_wavebuf(&s_wavebufs[i]);
                filled++;
            }
        }
        s_diag.filled[filled < 4 ? filled : 4]++;
        {
            const uint32_t us = (uint32_t)((svcGetSystemTick() - tfill) * 1000000ULL / SYSCLOCK_ARM11);
            if (us > s_diag.fill_us) s_diag.fill_us = us;
        }
        // What's queued is how far the speaker is behind the sequencer's
        // clock: live recording takes it off (seq.c). (Read every DSP frame,
        // so it follows the queue as it drains.)
        u32 ahead = 0;
        for (int i = 0; i < NUM_WAVEBUFS; i++) {
            const u8 st = s_wavebufs[i].status;
            if (st == NDSP_WBUF_QUEUED || st == NDSP_WBUF_PLAYING) ahead += s_wavebufs[i].nsamples;
        }
        u32 played = ndspChnGetSamplePos(CHANNEL);  // of the buffer playing now
        if (played > (u32)s_frames_per_wavebuf) played = (u32)s_frames_per_wavebuf / 2;
        // (+ a block: the engine renders one ahead of what it hands back)
        seq_set_latency((ahead > played ? (int)(ahead - played) : 0) + engine_block_frames());
        // The four refills can span multiple DSP frames. Keep the old
        // heuristic for comparison only on 3DS. Android uses a different
        // buffer lifecycle, including held buffers in the AAudio shim.
#if defined(__ANDROID__) || defined(VM_GAP_LOG)
        if (filled == NUM_WAVEBUFS && s_stats.blocks > NUM_WAVEBUFS * BLOCKS_PER_WAVEBUF) {
#ifdef VM_GAP_LOG
            ++gap_current.legacy;
#else
            LightLock_Lock(&s_stats_lock);
            s_stats.late++;
            LightLock_Unlock(&s_stats_lock);
#endif
        }
#endif
        LightEvent_Wait(&s_event);
    }
#ifdef VM_GAP_LOG
    gap_finish();  // Take the last snapshot before ndspChnReset empties the queue.
#endif
}

static char s_audio_error[48];

const char *audio_out_error(void) { return s_audio_error; }

bool audio_out_init(void) {
    s_audio_error[0] = 0;
    mixer_keep_strips(0);  // (nothing records a strip on its own)
    LightLock_Init(&s_stats_lock);
    LightEvent_Init(&s_event, RESET_ONESHOT);
    s_peak_window_start = svcGetSystemTick();

    fx_init(engine_sample_rate());
    punch_init(engine_sample_rate());
    Result rc = ndspInit();
    if (R_FAILED(rc)) {
        snprintf(s_audio_error, sizeof(s_audio_error), "Audio init failed (0x%08lX)", (unsigned long)(uint32_t)rc);
#ifdef __3DS__
        FILE *firmware = fopen("sdmc:/3ds/dspfirm.cdc", "rb");
        if (firmware) fclose(firmware);
        else if (errno == ENOENT) strcpy(s_audio_error, "Missing sdmc:/3ds/dspfirm.cdc");
#endif
        return false;
    }

    ndspSetOutputMode(NDSP_OUTPUT_STEREO);
    ndspChnReset(CHANNEL);
    ndspChnSetInterp(CHANNEL, NDSP_INTERP_LINEAR);
    // The DSP resamples when the engine runs below its native rate.
    ndspChnSetRate(CHANNEL, (float)engine_sample_rate());
    ndspChnSetFormat(CHANNEL, NDSP_FORMAT_STEREO_PCM16);
    float mix[12] = {0};
    mix[0] = mix[1] = 1.0f;
    ndspChnSetMix(CHANNEL, mix);

    s_frames_per_wavebuf = engine_block_frames() * BLOCKS_PER_WAVEBUF;
    size_t bytes = (size_t)s_frames_per_wavebuf * 2 * sizeof(int16_t) * NUM_WAVEBUFS;
    s_audio_mem = (int16_t *)linearAlloc(bytes);
    if (!s_audio_mem) {
        strcpy(s_audio_error, "Out of audio buffer memory");
        ndspExit();
        return false;
    }
    memset(s_audio_mem, 0, bytes);
    memset(s_wavebufs, 0, sizeof(s_wavebufs));
    for (int i = 0; i < NUM_WAVEBUFS; i++) {
        s_wavebufs[i].data_pcm16 = s_audio_mem + i * s_frames_per_wavebuf * 2;
        s_wavebufs[i].nsamples = (u32)s_frames_per_wavebuf;
    }

    s_quit = false;
#ifndef __ANDROID__
    s_queue_meter = (AudioQueueMeter){0};
#endif
    ndspSetCallback(ndsp_callback, NULL);

    // Audio outranks the UI on the app core (lower number = higher priority),
    // so drawing can never starve the synth.
    s32 prio = 0x30;
    svcGetThreadPriority(&prio, CUR_THREAD_HANDLE);
    s_thread = threadCreate(audio_thread, NULL, AUDIO_STACK_SIZE, prio - 1, -2, false);
    if (!s_thread) {
        strcpy(s_audio_error, "Audio thread failed to start");
        ndspExit();
        linearFree(s_audio_mem);
        s_audio_mem = NULL;
        return false;
    }
    s_running = true;
    return true;
}

void audio_out_exit(void) {
    if (!s_running) return;
    s_quit = true;
    LightEvent_Signal(&s_event);
    threadJoin(s_thread, U64_MAX);
    threadFree(s_thread);
    ndspChnReset(CHANNEL);
    ndspExit();
#ifdef VM_GAP_LOG
    gap_save();
#endif
    linearFree(s_audio_mem);
    s_audio_mem = NULL;
    s_running = false;
}

AudioStats audio_out_stats(void) {
    LightLock_Lock(&s_stats_lock);
    AudioStats s = s_stats;
    LightLock_Unlock(&s_stats_lock);
#ifndef __ANDROID__
    s.late = audio_queue_gaps(&s_queue_meter);
#ifdef VM_GAP_LOG
    s.fps = __atomic_load_n(&gap_fps, __ATOMIC_RELAXED);
#endif
#endif
    return s;
}

void audio_out_scope(int16_t out[SCOPE_POINTS]) {
    LightLock_Lock(&s_stats_lock);
    memcpy(out, s_scope, sizeof(s_scope));
    LightLock_Unlock(&s_stats_lock);
}
