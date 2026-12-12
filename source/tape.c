// tape.c -- see tape.h.

#include "tape.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

static int16_t *s_track[TAPE_TRACKS];
static uint8_t s_peaks[TAPE_TRACKS][TAPE_PEAKS];  // 0..255 per overview block
static volatile bool s_used[TAPE_TRACKS];
// Dirty = changed since it was last saved or loaded: its generation has
// moved on from the one saved (or a save was asked for). Generations, not a
// flag, so a save on another thread can say which version it wrote without
// racing the audio thread recording a newer one.
static volatile uint32_t s_saved_gen[TAPE_TRACKS];
static volatile bool s_force_dirty[TAPE_TRACKS];
static volatile int32_t s_len[TAPE_TRACKS];  // furthest frame written + 1
static volatile uint32_t s_gen;
static volatile uint32_t s_track_gen[TAPE_TRACKS];

uint32_t tape_generation(void) { return s_gen; }
uint32_t tape_track_generation(int track) { return track >= 0 && track < TAPE_TRACKS ? s_track_gen[track] : 0; }

static volatile bool s_playing, s_rec_armed, s_scrubbing;
static volatile int s_armed_track;
static volatile float s_speed = 1.0f, s_scrub_speed;
static volatile bool s_muted[TAPE_TRACKS];
static volatile int s_source[TAPE_TRACKS] = {TAPE_SRC_ALL, TAPE_SRC_ALL, TAPE_SRC_ALL, TAPE_SRC_ALL};
static volatile bool s_rewind;
static volatile uint32_t s_ends;  // bumps when a recording reaches the end of the tape

static double s_head;          // tape position in tape frames
static float s_cur_speed;      // slewed speed actually applied
static float s_level[TAPE_TRACKS];
static float s_rec_acc;        // decimation: sum of input frames for one tape frame
static int s_rec_n;
static int32_t s_rec_w;        // the tape frame being averaged into
static bool s_ok;

static volatile bool s_follow;
static volatile int s_bpm0 = 120;            // the tempo it was recorded at
static volatile int s_bpm = 120;             // the sequencer's, now
static volatile int s_pat_bars = 1;          // the pattern's length
static volatile int s_loop[TAPE_TRACKS];     // bars, 0 = the whole tape
static volatile uint32_t s_takes;
static volatile int s_bounce;                // 0, TAPE_BOUNCE_*
static int s_bounce_track, s_bounce_bars, s_bounce_skip;
static bool s_bounce_alone;
static bool s_astray = true;  // moved by hand since it was last on a bar line
static int32_t s_take_n;      // frames this loop take has recorded
#define SEAM 64               // frames (3 ms) a loop's end and start are blended over
#define JUMP 128              // output frames to blend over when the head jumps
static int s_jump_n, s_jump_d;  // blending: frames left, and how far back the old head is

static double bar_frames(void) { return TAPE_RATE * 240.0 / s_bpm0; }
// The frames a track loops (0: it doesn't).
static double loop_frames(int t) {
    const double l = s_loop[t] * bar_frames();
    return l > 0.0 && l <= TAPE_FRAMES ? l : 0.0;
}
// Where the tape starts again. Following the sequencer that's on a bar line,
// after a whole number of every loop and of the pattern.
static double tape_length(void) {
    if (!s_follow) return TAPE_FRAMES;
    int bars = s_pat_bars;
    for (int t = 0; t < TAPE_TRACKS; t++)
        if (s_used[t] && s_loop[t] > bars && loop_frames(t) > 0.0) bars = s_loop[t];
    const double bar = bar_frames();
    while (bars > 1 && bars * bar > TAPE_FRAMES) bars /= 2;
    const double unit = bars * bar;
    return unit > TAPE_FRAMES ? TAPE_FRAMES : floor(TAPE_FRAMES / unit) * unit;
}

bool tape_init(void) {
    for (int t = 0; t < TAPE_TRACKS; t++) {
        s_track[t] = calloc(TAPE_FRAMES, sizeof(int16_t));
        if (!s_track[t]) {
            tape_exit();
            return false;
        }
    }
    memset(s_peaks, 0, sizeof(s_peaks));
    s_head = 0.0;
    s_ok = true;
    return true;
}

void tape_exit(void) {
    s_ok = false;
    for (int t = 0; t < TAPE_TRACKS; t++) {
        free(s_track[t]);
        s_track[t] = NULL;
    }
}

void tape_play(bool on) { s_playing = on; }
void tape_record(bool on) { s_rec_armed = on; }
void tape_select(int track) {
    if (track >= 0 && track < TAPE_TRACKS && s_bounce != TAPE_BOUNCE_REC) s_armed_track = track;
}
void tape_rewind(void) { s_rewind = true; }
void tape_set_speed(float speed) { s_speed = speed < -2.0f ? -2.0f : speed > 2.0f ? 2.0f : speed; }
void tape_scrub(bool active, float speed) {
    s_scrub_speed = speed < -8.0f ? -8.0f : speed > 8.0f ? 8.0f : speed;
    s_scrubbing = active;
}
void tape_mute(int track, bool muted) {
    if (track >= 0 && track < TAPE_TRACKS) s_muted[track] = muted;
}

void tape_set_source(int track, int source) {
    if (track < 0 || track >= TAPE_TRACKS) return;
    s_source[track] = source >= 0 && source < TAPE_SOURCES ? source : TAPE_SRC_ALL;
}

void tape_clear(int track) {
    if (!s_ok || track < 0 || track >= TAPE_TRACKS) return;
    memset(s_track[track], 0, TAPE_FRAMES * sizeof(int16_t));
    memset(s_peaks[track], 0, TAPE_PEAKS);
    s_used[track] = false;
    s_len[track] = 0;
    s_loop[track] = 0;
    s_gen++;
    s_track_gen[track]++;
}

void tape_follow(bool on) { s_follow = on; }
void tape_set_bpm(int bpm) {
    if (bpm > 0) s_bpm0 = bpm;
}
void tape_set_loop(int track, int bars) {
    if (track < 0 || track >= TAPE_TRACKS) return;
    int b = 0;
    if (bars > 0)
        for (b = 1; b * 2 <= bars && b < TAPE_LOOP_MAX; b *= 2) {}
    s_loop[track] = b;
}

void tape_bounce(int track, int bars, int skip, bool alone) {
    if (!s_ok || track < 0 || track >= TAPE_TRACKS) return;
    s_bounce = 0;
    s_bounce_track = track;
    s_bounce_bars = bars;
    s_bounce_skip = skip;
    s_bounce_alone = alone;
    __atomic_store_n(&s_bounce, TAPE_BOUNCE_WAIT, __ATOMIC_RELEASE);
}
void tape_bounce_cancel(void) {
    if (s_bounce == TAPE_BOUNCE_REC) s_rec_armed = false;
    s_bounce = 0;
}

bool tape_dirty(int track) {
    return track >= 0 && track < TAPE_TRACKS && (s_force_dirty[track] || s_track_gen[track] != s_saved_gen[track]);
}

const int16_t *tape_track_data(int track, int *frames) {
    if (!s_ok || track < 0 || track >= TAPE_TRACKS) return NULL;
    *frames = s_len[track];
    return s_track[track];
}

void tape_set_dirty(int track) {
    if (track >= 0 && track < TAPE_TRACKS) s_force_dirty[track] = true;
}

void tape_mark_saved(int track) { tape_mark_saved_at(track, tape_track_generation(track)); }

void tape_mark_saved_at(int track, uint32_t generation) {
    if (track < 0 || track >= TAPE_TRACKS) return;
    s_force_dirty[track] = false;
    s_saved_gen[track] = generation;
}

void tape_load_track(int track, const int16_t *data, int frames) {
    if (!s_ok || track < 0 || track >= TAPE_TRACKS) return;
    if (frames > TAPE_FRAMES) frames = TAPE_FRAMES;
    memset(s_track[track], 0, TAPE_FRAMES * sizeof(int16_t));
    memcpy(s_track[track], data, (size_t)frames * sizeof(int16_t));
    memset(s_peaks[track], 0, TAPE_PEAKS);
    for (int i = 0; i < frames; i++) {
        float a = sqrtf(fabsf(data[i] / 32768.0f));
        uint8_t pk = (uint8_t)fminf(255.0f, a * 255.0f);
        int b = i / TAPE_PEAK_BLOCK;
        if (pk > s_peaks[track][b]) s_peaks[track][b] = pk;
    }
    s_len[track] = frames;
    s_used[track] = frames > 0;
    s_gen++;
    s_track_gen[track]++;
    tape_mark_saved(track);  // what's on the card
}

TapeStatus tape_status(void) {
    TapeStatus st;
    memset(&st, 0, sizeof(st));
    st.ok = s_ok;
    st.playing = s_playing;
    st.recording = s_playing && s_rec_armed;
    st.scrubbing = s_scrubbing;
    st.track = s_armed_track;
    st.seconds = (float)(s_head / TAPE_RATE);
    st.speed = s_cur_speed;
    for (int t = 0; t < TAPE_TRACKS; t++) {
        st.muted[t] = s_muted[t];
        st.level[t] = s_level[t];
        st.used[t] = s_used[t];
        st.source[t] = s_source[t];
    }
    st.ends = s_ends;
    st.bpm = s_bpm0;
    st.bar = (float)(bar_frames() / TAPE_RATE);
    st.length = (float)(tape_length() / TAPE_RATE);
    for (int t = 0; t < TAPE_TRACKS; t++) st.loop[t] = s_loop[t];
    st.takes = s_takes;
    st.bounce = s_bounce;
    return st;
}

float tape_peak(int track, int block) {
    if (track < 0 || track >= TAPE_TRACKS) return 0.0f;
    block %= TAPE_PEAKS;
    if (block < 0) block += TAPE_PEAKS;
    const double l = loop_frames(track);
    if (l > 0.0) block = (int)(fmod(block * (double)TAPE_PEAK_BLOCK, l) / TAPE_PEAK_BLOCK);
    return s_peaks[track][block] / 255.0f;
}

int tape_track_frame(int track, float seconds) {
    double f = seconds * (double)TAPE_RATE;
    const double l = track >= 0 && track < TAPE_TRACKS ? loop_frames(track) : 0.0;
    if (l > 0.0) f = fmod(f, l);
    return f < 0.0 ? 0 : f >= TAPE_FRAMES ? TAPE_FRAMES - 1 : (int)f;
}

// Linear up to 0.8, then a smooth knee into 1.0, so four full tracks plus
// live play never wrap around.
static float soft(float v) {
    float a = fabsf(v);
    if (a <= 0.8f) return v;
    float k = 0.8f + 0.2f * tanhf((a - 0.8f) / 0.2f);
    return v < 0 ? -k : k;
}

// Where each track reads from: the head's frame less `off`, for the round of
// its loop the head is in. Whole frames, so the tracks share the head's
// fraction and a block needs no divide or modulo per sample.
typedef struct {
    double len;         // of a loop, 0 = none
    int32_t n;          // the same in whole frames
    int32_t round, off, next;  // this round of it starts at `off`, the next at `next`
    bool seam;          // there's something past its end to blend into its start
} Fold;
static Fold s_fold[TAPE_TRACKS];

static void fold_round(Fold *f, int round) {
    f->round = round;
    f->off = (int32_t)(round * f->len + 0.5);
    f->next = (int32_t)((round + 1) * f->len + 0.5);
}
static void fold_at(int t, int32_t i) {
    Fold *f = &s_fold[t];
    f->len = loop_frames(t);
    f->n = (int32_t)(f->len + 0.5);
    f->seam = f->len > 0.0 && f->n + SEAM < TAPE_FRAMES && s_len[t] >= f->n + SEAM;
    if (f->len <= 0.0) {
        f->round = f->off = 0;
        f->next = INT32_MAX;
        return;
    }
    fold_round(f, (int)(i / f->len));
    if (i < f->off) fold_round(f, f->round - 1);
    else if (i >= f->next) fold_round(f, f->round + 1);
}
static inline int32_t fold(Fold *f, int32_t i) {
    if (i >= f->next) fold_round(f, f->round + 1);
    else if (i < f->off) fold_round(f, f->round - 1);
    return i - f->off;
}

static inline float frame_at(const int16_t *d, int32_t i, float frac) {
    if (i >= TAPE_FRAMES - 1) return d[TAPE_FRAMES - 1] * (1.0f / 32768.0f);
    return (d[i] * (1.0f - frac) + d[i + 1] * frac) * (1.0f / 32768.0f);
}
static float read_track(int t, int32_t i, float frac) {
    Fold *f = &s_fold[t];
    const int32_t p = fold(f, i);
    const float v = frame_at(s_track[t], p, frac);
    if (p >= SEAM || !f->seam || f->round == 0) return v;
    const float a = (p + frac) * (1.0f / SEAM);  // just round the loop: out of what came after its end
    return v * a + frame_at(s_track[t], p + f->n, frac) * (1.0f - a);
}

// The head goes somewhere else while the tape plays: blend across.
static void jump_to(double head) {
    s_jump_d = (int)(s_head - head);
    s_jump_n = s_jump_d ? JUMP : 0;
    s_head = head;
}

void tape_clock(int bpm, bool playing, bool fired, int step, int bars) {
    if (!s_ok) return;
    s_bpm = bpm > 0 ? bpm : 120;
    s_pat_bars = bars > 0 ? bars : 1;
    if (!s_used[0] && !s_used[1] && !s_used[2] && !s_used[3] && !(s_playing && s_rec_armed)) s_bpm0 = s_bpm;
    const bool on_beat = s_follow && s_playing && playing && !s_scrubbing && s_speed == 1.0f;
    if (s_rewind) {  // (so a tape started together with the sequencer is at its start now)
        s_rewind = false;
        s_head = 0.0;
        s_jump_n = 0;
    }
    if (!on_beat) s_astray = true;
    if (!on_beat || !fired || step % 16) return;
    const double bar = bar_frames();
    if (step == 0 && __atomic_load_n(&s_bounce, __ATOMIC_ACQUIRE) == TAPE_BOUNCE_WAIT) {
        if (s_bounce_skip > 0) {
            s_bounce_skip--;
        } else {
            // The top of the pattern: the head goes to the start of a round
            // of the new loop (it's there already, give or take a block).
            const int t = s_bounce_track;
            tape_set_loop(t, s_bounce_bars);
            const double l = s_bounce_bars * bar;
            double head = floor(s_head / l + 0.5) * l;
            if (head >= tape_length() - 1.0) head = 0.0;
            jump_to(head);
            s_armed_track = t;
            s_take_n = 0;
            s_rec_n = 0;
            s_rec_armed = true;
            s_astray = false;
            s_bounce = TAPE_BOUNCE_REC;
            return;
        }
    }
    if (s_rec_armed) return;  // a take is never cut
    // A bar line: the tape should be on one too. Moved by hand, it also goes
    // back to the same bar of the pattern, so loops line up with it.
    int k = (int)floor(s_head / bar + 0.5);
    if (s_astray) {
        int d = (step / 16 - k) % s_pat_bars;
        if (d < 0) d += s_pat_bars;
        if (d > s_pat_bars / 2) d -= s_pat_bars;
        k += d;
        if (k < 0) k += s_pat_bars;
    }
    s_astray = false;
    double to = k * bar, err = s_head - to;
    if (to >= tape_length() - 1.0) to = 0.0;
    // (a block or so out is only when in the block each of them started)
    if (fabs(err) > 160.0 * (s_bpm > s_bpm0 ? (double)s_bpm / s_bpm0 : 1.0)) jump_to(to);
}

// Per block: what the playback half decided, for the recording half.
#define MAX_BLOCK 1024
static int32_t s_wpos[MAX_BLOCK];  // tape frame each output frame lands on (recording)
static bool s_block_rec;
static int s_block_rt, s_block_frames;
static int32_t s_block_loop;  // the recording track's loop in frames, or 0

void tape_play_block(int16_t *io, int frames, int rate) {
    s_block_rec = false;
    // Not recording: a take's last half-averaged frame mustn't leak into the next one.
    if (!(s_playing && s_rec_armed && !s_scrubbing)) s_rec_n = 0, s_take_n = 0;
    if (!s_ok || frames > MAX_BLOCK) return;
    if (s_rewind) {
        s_rewind = false;
        s_head = 0.0;
        s_jump_n = 0;
    }
    // Idle tape: the live sound passes through untouched.
    if (!s_playing && !s_scrubbing && fabsf(s_cur_speed) < 0.001f) {
        s_cur_speed = 0.0f;
        for (int t = 0; t < TAPE_TRACKS; t++) s_level[t] *= 0.9f;
        return;
    }
    bool recording = s_playing && s_rec_armed && !s_scrubbing;
    const int rt = s_armed_track;
    float target = s_scrubbing ? s_scrub_speed : !s_playing ? 0.0f : recording ? 1.0f : s_speed;
    // Following the sequencer from the top: on the beat at once, no run-up.
    if (s_playing && !s_scrubbing && s_follow && s_cur_speed == 0.0f && s_head < 1.0) s_cur_speed = target;
    // Tape frames per output frame at speed 1: faster or slower with the tempo.
    double step = (double)TAPE_RATE / rate;
    if (s_follow && !s_scrubbing && s_bpm != s_bpm0) {
        const double r = (double)s_bpm / s_bpm0;
        step *= r < 0.25 ? 0.25 : r > 4.0 ? 4.0 : r;
    }
    float lvl[TAPE_TRACKS] = {0};
    for (int t = 0; t < TAPE_TRACKS; t++) fold_at(t, (int32_t)s_head);
    const bool loop_take = recording && s_fold[rt].n > 0;
    const double length = recording && !loop_take ? TAPE_FRAMES : tape_length();
    s_block_rec = recording;
    s_block_rt = rt;
    s_block_frames = frames;
    s_block_loop = loop_take ? s_fold[rt].n : 0;
    bool hear[TAPE_TRACKS];  // (a loop that has been once round plays as its seam is made)
    for (int t = 0; t < TAPE_TRACKS; t++)
        hear[t] = !s_muted[t] && s_used[t] && (!recording || t != rt || (loop_take && s_take_n >= s_fold[rt].n));

    for (int n = 0; n < frames; n++) {
        // Speed eases towards its target: starts and stops sound like a
        // motor spinning up rather than a click.
        s_cur_speed += (target - s_cur_speed) * (s_scrubbing ? 0.02f : 0.004f);
        if (fabsf(target - s_cur_speed) < 1e-4f) s_cur_speed = target;
        const int32_t i = (int32_t)s_head;  // (never negative)
        s_wpos[n] = !recording ? -1 : loop_take ? fold(&s_fold[rt], i) : i;

        float mix = 0.0f;
        if (fabsf(s_cur_speed) > 0.001f) {
            const float frac = (float)(s_head - i);
            for (int t = 0; t < TAPE_TRACKS; t++) {
                if (!hear[t]) continue;
                float v = read_track(t, i, frac);
                if (s_jump_n > 0) {
                    const int32_t was = i + s_jump_d, l = s_fold[t].n;
                    const float a = (float)s_jump_n * (1.0f / JUMP);
                    if (was >= 0 && was < TAPE_FRAMES) v = v * (1.0f - a) + frame_at(s_track[t], l ? was % l : was, frac) * a;
                }
                mix += v * 0.8f;
                float a = fabsf(v);
                if (a > lvl[t]) lvl[t] = a;
            }
            // The tape's level drops as it slows to a halt.
            float sp = fabsf(s_cur_speed);
            if (sp < 0.25f) mix *= sp / 0.25f;
        }
        if (s_jump_n > 0) s_jump_n--;
        for (int c = 0; c < 2; c++) {
            float v = io[2 * n + c] / 32768.0f + mix;
            io[2 * n + c] = (int16_t)(soft(v) * 32767.0f);
        }

        s_head += s_cur_speed * step;
        if (s_head >= length) {
            if (recording && !loop_take) {  // a take never wraps over its own start: the tape stops
                s_head = TAPE_FRAMES - 1;
                s_playing = false;
                s_rec_armed = false;
                s_cur_speed = 0.0f;
                target = 0.0f;
                recording = false;
                s_ends++;
            } else {
                s_head -= length;
                if (s_head >= length) s_head = 0.0;  // (it was past where it starts again now)
                for (int t = 0; t < TAPE_TRACKS; t++) fold_at(t, (int32_t)s_head);
            }
        }
        if (s_head < 0.0) {
            s_head += length;
            for (int t = 0; t < TAPE_TRACKS; t++) fold_at(t, (int32_t)s_head);
        }
    }
    for (int t = 0; t < TAPE_TRACKS; t++) s_level[t] = lvl[t] > s_level[t] ? lvl[t] : s_level[t] * 0.9f;
}

unsigned tape_strip_sources(void) {
    unsigned mask = 0;
    for (int t = 0; t < TAPE_TRACKS; t++) {
        const int src = s_source[t];
        if (src >= 0 && src < TAPE_SOURCES) mask |= 1u << src;
    }
    return mask;
}

static void put_frame(int t, int32_t w, float v) {
    s_track[t][w] = (int16_t)(soft(v) * 32767.0f);
    const uint32_t uw = (uint32_t)w, b = uw / TAPE_PEAK_BLOCK;  // (a power of two: a shift)
    // Square-root scale, so quiet takes still read on screen.
    uint8_t pk = (uint8_t)fminf(255.0f, sqrtf(fabsf(v)) * 255.0f);
    if (b < TAPE_PEAKS) {
        if (uw % TAPE_PEAK_BLOCK == 0) s_peaks[t][b] = pk;  // first write of a block resets it
        else if (pk > s_peaks[t][b]) s_peaks[t][b] = pk;
    }
    s_used[t] = true;
    if (w + 1 > s_len[t]) s_len[t] = w + 1;
}

// A loop take has been round, and a little more: blend that into its start
// (it carries straight on from its end), then it's done and plays.
static bool loop_frame(int t, int32_t w, float v, int32_t loop) {
    if (s_take_n < loop) {
        put_frame(t, w, v);
    } else {
        const float a = (s_take_n - loop + 1) * (1.0f / (SEAM + 1));
        put_frame(t, w, s_track[t][w] * (1.0f / 32768.0f) * a + v * (1.0f - a));
    }
    if (++s_take_n < loop + SEAM) return false;
    // What follows the loop on the tape is its start again, so playing it
    // round (read_track) blends like with like.
    if (loop + SEAM < TAPE_FRAMES) {
        memcpy(s_track[t] + loop, s_track[t], SEAM * sizeof(int16_t));
        if (s_len[t] < loop + SEAM) s_len[t] = loop + SEAM;
    }
    s_rec_armed = false;
    if (s_bounce == TAPE_BOUNCE_REC) {
        for (int o = 0; s_bounce_alone && o < TAPE_TRACKS; o++)
            if (o != t) s_muted[o] = true;
        s_bounce = 0;
    }
    s_takes++;
    return true;
}

void tape_record_block(const int16_t *io, const float *const *strips, int frames) {
    if (!s_block_rec || frames != s_block_frames) return;
    const int rt = s_block_rt, src = s_source[rt];
    const int32_t loop = s_block_loop;
    const float *strip = src >= 0 && strips ? strips[src] : NULL;  // NULL: record everything
    for (int n = 0; n < frames; n++) {
        const int32_t w0 = s_wpos[n];
        if (w0 < 0 || w0 >= TAPE_FRAMES) continue;
        // Every output frame that lands on the same tape frame is averaged
        // into it (whatever the output rate: 44.1 kHz is 2 a frame, 32.7 kHz
        // 1 or 2), and written once the head moves on. A tape running fast
        // can skip frames: they get the same.
        if (s_rec_n > 0 && w0 != s_rec_w) {
            const float v = s_rec_acc / s_rec_n;
            int32_t end = w0 > s_rec_w && w0 - s_rec_w < 16 ? w0 : s_rec_w + 1;
            bool done = false;
            for (int32_t w = s_rec_w; w < end && !done; w++) {
                if (loop) done = loop_frame(rt, w, v, loop);
                else put_frame(rt, w, v);
            }
            s_rec_acc = 0.0f;
            s_rec_n = 0;
            if (done) break;
        }
        s_rec_w = w0;
        s_rec_acc += strip ? strip[n] : (io[2 * n] + io[2 * n + 1]) * 0.5f / 32768.0f;
        s_rec_n++;
    }
    s_gen++;
    s_track_gen[rt]++;
}

void tape_process(int16_t *io, const float *const *strips, int frames, int rate) {
    tape_play_block(io, frames, rate);
    tape_record_block(io, strips, frames);
}
