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
static volatile int s_tail[TAPE_TRACKS];     // what follows its first `s_tail` bars is their tail
static double s_org[TAPE_TRACKS];  // where on the tape its loop last started from the top
static int s_last[TAPE_TRACKS];    // the round of it last heard
static volatile uint8_t s_row_off;  // tracks silent in this row of the song
static bool s_over;                // the song has ended: just the take, until it's quiet
static int32_t s_over_n;
static volatile uint32_t s_overs;
static volatile int32_t s_quiet;   // frames since anything live was heard
static bool s_astray = true;  // moved by hand since it was last on a bar line
static int32_t s_take_n;      // frames this loop take has recorded
#define SEAM 64               // frames (3 ms) a loop's end and start are blended over
#define JUMP 128              // output frames to blend over when the head jumps
static int s_jump_n, s_jump_d;  // blending: frames left, and how far back the old head is
#define NEAR 1000             // tape frames (45 ms): on a loop's end, give or take a few blocks
#define MAX_BLOCK 1024

// Sounds that outlast the track playing them: a loop's tail, over its next
// round or after its last; or a few milliseconds' fade out.
#define RINGS 8
typedef struct {
    volatile bool on;
    bool fade;
    int t;
    double pos;
    int32_t end;
} Ring;
static Ring s_ring[RINGS];
static int s_ring_next;
static bool s_ringing;        // some are

// The bounce: one pass of a pattern and its tail, not on the tape yet.
#define TAKE_FRAMES (TAPE_RATE * TAPE_BOUNCE_SECONDS)
#define TAIL_QUIET 0.0015f    // about -56 dB
static int16_t *s_take;
static struct {
    volatile int state;       // 0, TAPE_BOUNCE_*
    bool mix;
    int bars, bpm;
    double pos;               // where it is, in tape frames
    int32_t body, len;        // the pass; and that with its tail
    int32_t loud;             // the last frame of it you could hear
    int32_t w;                // the frame being averaged into
    float acc;
    int n;
} s_cap;

static void drop_rings(int t) {
    for (int i = 0; i < RINGS; i++)
        if (s_ring[i].t == t) s_ring[i].on = false;
}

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
    s_take = malloc(TAKE_FRAMES * sizeof(int16_t));
    if (!s_take) {
        tape_exit();
        return false;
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
    free(s_take);
    s_take = NULL;
}

void tape_play(bool on) { s_playing = on; }
void tape_record(bool on) { s_rec_armed = on; }
void tape_select(int track) {
    if (track >= 0 && track < TAPE_TRACKS) s_armed_track = track;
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

void tape_clear(int track) {
    if (!s_ok || track < 0 || track >= TAPE_TRACKS) return;
    drop_rings(track);
    memset(s_track[track], 0, TAPE_FRAMES * sizeof(int16_t));
    memset(s_peaks[track], 0, TAPE_PEAKS);
    s_used[track] = false;
    s_len[track] = 0;
    s_loop[track] = s_tail[track] = 0;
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
void tape_set_tail(int track, int bars) {
    if (track >= 0 && track < TAPE_TRACKS) s_tail[track] = bars > 0 && bars <= TAPE_LOOP_MAX ? bars : 0;
}

void tape_bounce(int bars, bool mix, int bpm) {
    if (!s_ok) return;
    s_cap.state = 0;
    s_cap.bars = bars > 0 ? bars : 1;
    s_cap.mix = mix;
    s_cap.bpm = bpm > 0 ? bpm : 120;
    s_cap.body = (int32_t)(s_cap.bars * TAPE_RATE * 240.0 / s_cap.bpm + 0.5);
    if (s_cap.body > TAKE_FRAMES - SEAM) return;
    __atomic_store_n(&s_cap.state, TAPE_BOUNCE_WAIT, __ATOMIC_RELEASE);
}
void tape_bounce_cancel(void) { s_cap.state = 0; }

static float soft(float v);
static uint8_t peak_of(float v) { return (uint8_t)fminf(255.0f, sqrtf(fabsf(v)) * 255.0f); }  // (so quiet takes still read on screen)
static void redo_peaks(int t) {
    memset(s_peaks[t], 0, TAPE_PEAKS);
    for (int32_t i = 0; i < s_len[t];) {
        int m = 0;
        const int b = i / TAPE_PEAK_BLOCK;
        for (const int32_t end = (b + 1) * TAPE_PEAK_BLOCK; i < end && i < s_len[t]; i++) {
            const int a = abs(s_track[t][i]);
            if (a > m) m = a;
        }
        if (b < TAPE_PEAKS) s_peaks[t][b] = peak_of(m / 32768.0f);
    }
}
// `n` frames of `src` every `round` frames along `dst`, up to `len` of them:
// what hangs over a round (its tail) sounds over the next one.
static void lay(int16_t *dst, int32_t len, int32_t max, const int16_t *src, int32_t n, double round) {
    for (int k = 0; (int32_t)(k * round + 0.5) < len - SEAM; k++) {
        const int32_t at = (int32_t)(k * round + 0.5);
        for (int32_t i = 0; i < n && at + i < max; i++)
            dst[at + i] = (int16_t)(soft((dst[at + i] + src[i]) * (1.0f / 32768.0f)) * 32767.0f);
    }
}

bool tape_bounce_keep(int track, bool merge) {
    if (!s_ok || track < 0 || track >= TAPE_TRACKS || __atomic_load_n(&s_cap.state, __ATOMIC_ACQUIRE) != TAPE_BOUNCE_DONE) return false;
    merge = merge && s_used[track];
    bool others = false;
    for (int t = 0; t < TAPE_TRACKS; t++) others |= t != track && s_used[t];
    int16_t *d = s_track[track];
    if (!merge) {
        s_used[track] = false;
        drop_rings(track);
        if (!others) s_bpm0 = s_cap.bpm;
        memset(d, 0, TAPE_FRAMES * sizeof(int16_t));
        memcpy(d, s_take, (size_t)s_cap.len * sizeof(int16_t));
        s_len[track] = s_cap.len;
        s_loop[track] = s_tail[track] = s_cap.bars;
    } else {
        const double bar = bar_frames();
        const int was = loop_frames(track) > 0.0 ? s_loop[track] : 0;
        if (!was) {  // along the whole tape
            drop_rings(track);
            lay(d, TAPE_FRAMES, TAPE_FRAMES, s_take, s_cap.len, s_cap.bars * bar);
            s_len[track] = TAPE_FRAMES;
        } else {
            int bars = was > s_cap.bars ? was : s_cap.bars;
            if (bars * bar > TAPE_FRAMES) bars = was;  // (can't be: a pass fits the tape)
            const double loop = bars * bar;
            const int32_t body = (int32_t)(was * bar + 0.5);
            int32_t n = s_tail[track] == was ? s_len[track] : s_len[track] < body ? s_len[track] : body;  // with its tail
            if (n > TAPE_FRAMES) n = TAPE_FRAMES;
            int16_t *old = malloc((size_t)(n > 0 ? n : 1) * sizeof(int16_t));
            if (!old) return false;
            s_used[track] = false;
            drop_rings(track);
            memcpy(old, d, (size_t)n * sizeof(int16_t));
            memset(d, 0, TAPE_FRAMES * sizeof(int16_t));
            lay(d, (int32_t)(loop + 0.5), TAPE_FRAMES, old, n, was * bar);
            lay(d, (int32_t)(loop + 0.5), TAPE_FRAMES, s_take, s_cap.len, s_cap.bars * bar);
            free(old);
            int32_t len = (int32_t)(loop + 0.5);
            const int32_t a = (int32_t)((bars - was) * bar + 0.5) + n, b = (int32_t)((bars - s_cap.bars) * bar + 0.5) + s_cap.len;
            len = a > len ? a : len;
            len = b > len ? b : len;
            s_len[track] = len < TAPE_FRAMES ? len : TAPE_FRAMES;
            s_loop[track] = s_tail[track] = bars;
        }
    }
    redo_peaks(track);
    s_used[track] = true;
    s_gen++;
    s_track_gen[track]++;
    s_cap.state = 0;
    return true;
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
    drop_rings(track);
    memset(s_track[track], 0, TAPE_FRAMES * sizeof(int16_t));
    memcpy(s_track[track], data, (size_t)frames * sizeof(int16_t));
    s_len[track] = frames;
    s_tail[track] = 0;
    redo_peaks(track);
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
    }
    st.ends = s_ends;
    st.bpm = s_bpm0;
    st.bar = (float)(bar_frames() / TAPE_RATE);
    st.length = (float)(tape_length() / TAPE_RATE);
    for (int t = 0; t < TAPE_TRACKS; t++) st.loop[t] = s_loop[t], st.tail[t] = s_tail[t];
    st.takes = s_takes;
    st.overs = s_overs;
    st.bounce = s_cap.state;
    if (st.bounce >= TAPE_BOUNCE_REC) st.bounce_at = fminf((float)(s_cap.pos / s_cap.body), 1.0f);
    st.quiet = s_quiet > TAPE_RATE / 5;
    return st;
}

float tape_peak(int track, int block) {
    if (track < 0 || track >= TAPE_TRACKS) return 0.0f;
    block %= TAPE_PEAKS;
    if (block < 0) block += TAPE_PEAKS;
    const double l = loop_frames(track);
    if (l > 0.0) {
        double f = fmod(block * (double)TAPE_PEAK_BLOCK - s_org[track], l);
        if (f < 0.0) f += l;
        block = (int)(f / TAPE_PEAK_BLOCK);
    }
    return s_peaks[track][block] / 255.0f;
}

int tape_track_frame(int track, float seconds) {
    double f = seconds * (double)TAPE_RATE;
    const double l = track >= 0 && track < TAPE_TRACKS ? loop_frames(track) : 0.0;
    if (l > 0.0) {
        f = fmod(f - s_org[track], l);
        if (f < 0.0) f += l;
    }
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
    double org;         // where round 0 starts
    int32_t round, off, next;  // this round of it starts at `off`, the next at `next`
    bool seam;          // there's something past its end to blend into its start
} Fold;
static Fold s_fold[TAPE_TRACKS];

static void fold_round(Fold *f, int round) {
    f->round = round;
    f->off = (int32_t)floor(f->org + round * f->len + 0.5);
    f->next = (int32_t)floor(f->org + (round + 1) * f->len + 0.5);
}
static void fold_at(int t, int32_t i) {
    Fold *f = &s_fold[t];
    f->len = loop_frames(t);
    f->n = (int32_t)(f->len + 0.5);
    f->org = s_org[t];
    f->seam = f->len > 0.0 && s_tail[t] != s_loop[t] && f->n + SEAM < TAPE_FRAMES && s_len[t] >= f->n + SEAM;
    if (f->len <= 0.0) {
        f->round = f->off = 0;
        f->next = INT32_MAX;
        return;
    }
    fold_round(f, (int)floor((i - f->org) / f->len));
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

static void ring(int t, double from, int32_t end, bool fade) {
    if (end > TAPE_FRAMES - 1) end = TAPE_FRAMES - 1;
    if (from < 0.0 || from >= end) return;
    Ring *r = &s_ring[s_ring_next];  // (the oldest: it has rung the longest)
    s_ring_next = (s_ring_next + 1) % RINGS;
    r->t = t;
    r->pos = from;
    r->end = end;
    r->fade = fade;
    r->on = s_ringing = true;
}
static float ring_mix(double step, float *lvl) {
    float mix = 0.0f;
    for (int i = 0; i < RINGS; i++) {
        Ring *r = &s_ring[i];
        if (!r->on) continue;
        const int32_t p = (int32_t)r->pos;
        if (p >= r->end) {
            r->on = false;
            continue;
        }
        float v = frame_at(s_track[r->t], p, (float)(r->pos - p));
        if (r->fade) v *= (float)((r->end - r->pos) * (1.0 / JUMP));
        if (s_muted[r->t]) v = 0.0f;
        const float a = fabsf(v);
        if (a > lvl[r->t]) lvl[r->t] = a;
        mix += v * 0.8f;
        r->pos += step;
    }
    return mix;
}
static void ring_tail(int t, double late) {  // the loop has come to its end, `late` frames ago
    const int32_t n = (int32_t)(loop_frames(t) + 0.5);
    if (s_tail[t] == s_loop[t] && s_len[t] > n) ring(t, n + late, s_len[t], false);
}
// The round of its loop that track t is in has changed.
static void new_round(int t, int32_t i) {
    const Fold *f = &s_fold[t];
    if (f->round == s_last[t] + 1 && s_cur_speed > 0.0f) ring_tail(t, i - f->off);
    if (f->round > s_last[t] || f->round < s_last[t] - 1) s_last[t] = f->round;  // (put back a little: it has rung)
}
static bool heard(int t) { return s_used[t] && !s_muted[t] && !((s_row_off >> t) & 1u) && !s_over; }
// Track t stops where the head is: its tail rings out, or there's a quick fade.
static void ring_out(int t) {
    const double l = loop_frames(t);
    if (l <= 0.0) {  // the end of a take may have been left to ring: let it
        const bool end = s_len[t] - s_head < (TAPE_TAIL_SECONDS + 2) * TAPE_RATE;
        ring(t, s_head, end ? s_len[t] : (int32_t)s_head + JUMP, !end);
        return;
    }
    const double rel = s_head - s_org[t], round = floor(rel / l), into = rel - round * l;
    if (rel > NEAR && l - into < NEAR) ring_tail(t, 0.0);  // not quite round yet
    else if (rel > NEAR && into < NEAR) {
        if ((int)round > s_last[t]) ring_tail(t, into);  // (else it's ringing already)
    } else if (rel > 0.0) ring(t, into, (int32_t)into + JUMP, true);
}
static void from_the_top(double head) {
    s_head = head;
    s_jump_n = 0;
    for (int t = 0; t < TAPE_TRACKS; t++) s_org[t] = head, s_last[t] = 0;
}

void tape_row(uint8_t silent, int start) {
    if (!s_ok) return;
    if (start && s_follow && s_playing && !s_scrubbing && s_head >= 0.0) {
        const bool top = start == TAPE_ROW_TOP && !s_rec_armed;  // (a take is never cut)
        for (int t = 0; t < TAPE_TRACKS; t++)
            if (heard(t) && s_head > 0.0 && (top || s_loop[t] || ((silent >> t) & 1u))) ring_out(t);
        from_the_top(top ? 0.0 : s_head);
    }
    s_row_off = silent;
}

static void tape_halt(void) {
    s_playing = false;
    s_cur_speed = 0.0f;
    s_over = false;
    s_astray = true;
    from_the_top(0.0);
}
void tape_song_over(void) {
    if (!s_ok || !s_follow || !s_playing || s_scrubbing) return;
    for (int t = 0; t < TAPE_TRACKS; t++)
        if (heard(t) && (!s_rec_armed || t != s_armed_track)) ring_out(t);
    if (!s_rec_armed) {
        tape_halt();
        return;
    }
    s_over = true;
    s_over_n = 0;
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
        from_the_top(0.0);
    }
    const int cap = __atomic_load_n(&s_cap.state, __ATOMIC_ACQUIRE);
    if (cap == TAPE_BOUNCE_WAIT && playing && fired && step == 0) {
        s_cap.pos = 0.0;
        s_cap.len = s_cap.loud = s_cap.w = 0;
        s_cap.n = 0;
        s_cap.state = TAPE_BOUNCE_REC;
    } else if (cap == TAPE_BOUNCE_REC && !playing) {  // the pattern is over (give or take a block), or you stopped it
        s_cap.state = s_cap.pos > s_cap.body - NEAR ? TAPE_BOUNCE_TAIL : 0;
    }
    if (!on_beat) s_astray = true;
    if (!on_beat || !fired || step % 16) return;
    const double bar = bar_frames();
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
static float s_live[MAX_BLOCK];    // the live sound, before the tape is added
static double s_step_out;          // tape frames per output frame, at the sequencer's tempo over 1
static int32_t s_wpos[MAX_BLOCK];  // tape frame each output frame lands on (recording)
static bool s_block_rec;
static int s_block_rt, s_block_frames;
static int32_t s_block_loop;  // the recording track's loop in frames, or 0

// The bounce gets a block of what it's recording.
static void cap_put(int32_t w, float v) {
    if (w < 0 || w >= TAKE_FRAMES) return;
    if (w >= TAKE_FRAMES - SEAM) v *= (TAKE_FRAMES - w) * (1.0f / SEAM);
    s_take[w] = (int16_t)(soft(v) * 32767.0f);
    if (fabsf(v) > TAIL_QUIET) s_cap.loud = w;
    s_cap.len = w + 1;
}
static void cap_block(const float *in, const int16_t *io, int frames) {
    const double step = s_step_out * s_bpm / s_cap.bpm;
    for (int n = 0; n < frames; n++) {
        const int32_t w = (int32_t)s_cap.pos;
        if (s_cap.n > 0 && w != s_cap.w) {  // (as tape_record_block does)
            const float v = s_cap.acc / s_cap.n;
            for (int32_t k = s_cap.w; k < w; k++) cap_put(k, v);
            s_cap.acc = 0.0f;
            s_cap.n = 0;
        }
        s_cap.w = w;
        // Tracks play back at 0.8: a part comes back as loud as it went.
        s_cap.acc += in ? in[n] * 1.25f : (io[2 * n] + io[2 * n + 1]) * 0.5f / 32768.0f;
        s_cap.n++;
        s_cap.pos += step;
    }
    const int32_t w = s_cap.w, end = s_cap.body + TAPE_TAIL_SECONDS * TAPE_RATE;
    if (w < s_cap.body) return;
    const int32_t most = end < TAKE_FRAMES ? end : TAKE_FRAMES;
    if (w < most && w - (s_cap.loud > s_cap.body ? s_cap.loud : s_cap.body) < TAPE_RATE / 3) return;
    // It has died away (or that's long enough: it fades).
    int32_t len = s_cap.loud < s_cap.body ? s_cap.body : s_cap.loud + SEAM;
    if (len > s_cap.len) len = s_cap.len;
    const int32_t fade = w >= most ? TAPE_RATE / 4 : SEAM;
    for (int32_t i = 0; i < fade && len - 1 - i >= s_cap.body; i++) s_take[len - 1 - i] = (int16_t)(s_take[len - 1 - i] * ((float)i / fade));
    s_cap.len = len;
    __atomic_store_n(&s_cap.state, TAPE_BOUNCE_DONE, __ATOMIC_RELEASE);
}
static bool capturing(void) { return s_cap.state == TAPE_BOUNCE_REC || s_cap.state == TAPE_BOUNCE_TAIL; }

void tape_play_block(int16_t *io, int frames, int rate) {
    s_block_rec = false;
    // Not recording: a take's last half-averaged frame mustn't leak into the next one.
    if (!(s_playing && s_rec_armed && !s_scrubbing)) s_rec_n = 0, s_take_n = 0;
    if (!s_ok || frames > MAX_BLOCK) return;
    if (s_rewind) {
        s_rewind = false;
        from_the_top(0.0);
    }
    s_step_out = (double)TAPE_RATE / rate;
    int loud = 0;
    for (int n = 0; n < frames; n++) {
        const int v = io[2 * n] + io[2 * n + 1], a = v < 0 ? -v : v;
        s_live[n] = v * (0.5f / 32768.0f);
        if (a > loud) loud = a;
    }
    s_ringing = false;
    for (int r = 0; r < RINGS; r++) s_ringing |= s_ring[r].on;
    if (loud > 160 || s_ringing) s_quiet = 0;
    else if (s_quiet < TAPE_RATE) s_quiet += (int32_t)(frames * s_step_out) + 1;
    if (capturing() && !s_cap.mix) cap_block(s_live, NULL, frames);
    if (s_over) {  // only a take is left, until what it's recording has died away
        s_over_n += frames;
        if (!s_playing || !s_rec_armed || s_quiet > TAPE_RATE / 3 || s_over_n > (TAPE_TAIL_SECONDS + 2) * rate) {
            if (s_rec_armed) s_overs++;
            s_rec_armed = false;
            tape_halt();
        }
    }
    // Idle tape: the live sound passes through untouched.
    if (!s_playing && !s_scrubbing && !s_ringing && fabsf(s_cur_speed) < 0.001f) {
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
    double step = s_step_out;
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
        hear[t] = heard(t) && (!recording || t != rt || (loop_take && s_take_n >= s_fold[rt].n));
    for (int t = 0; t < TAPE_TRACKS; t++)  // (no tail for a round you didn't hear)
        if (s_fold[t].n && !hear[t]) s_last[t] = s_fold[t].round;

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
                if (s_fold[t].n && s_fold[t].round != s_last[t]) new_round(t, i);
                if (s_jump_n > 0) {
                    const int32_t l = s_fold[t].n;
                    int32_t was = i + s_jump_d;
                    if (l) {
                        was = (was - (int32_t)s_org[t]) % l;
                        if (was < 0) was += l;
                    }
                    const float a = (float)s_jump_n * (1.0f / JUMP);
                    if (was >= 0 && was < TAPE_FRAMES) v = v * (1.0f - a) + frame_at(s_track[t], was, frac) * a;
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
        if (s_ringing) mix += ring_mix(step, lvl);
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
                const double back = s_head - length >= length ? s_head : length;  // (it was past where it starts again now)
                s_head -= back;
                for (int t = 0; t < TAPE_TRACKS; t++) s_org[t] -= back;  // (its loop carries on)
                for (int t = 0; t < TAPE_TRACKS; t++) fold_at(t, (int32_t)s_head);
            }
        }
        if (s_head < 0.0) {
            s_head += length;
            for (int t = 0; t < TAPE_TRACKS; t++) s_org[t] += length;
            for (int t = 0; t < TAPE_TRACKS; t++) fold_at(t, (int32_t)s_head);
        }
    }
    for (int t = 0; t < TAPE_TRACKS; t++) s_level[t] = lvl[t] > s_level[t] ? lvl[t] : s_level[t] * 0.9f;
}

static void put_frame(int t, int32_t w, float v) {
    s_track[t][w] = (int16_t)(soft(v) * 32767.0f);
    const uint32_t uw = (uint32_t)w, b = uw / TAPE_PEAK_BLOCK;  // (a power of two: a shift)
    const uint8_t pk = peak_of(v);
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
    s_takes++;
    return true;
}

void tape_record_block(const int16_t *io, int frames) {
    if (s_ok && frames <= MAX_BLOCK && capturing() && s_cap.mix) cap_block(NULL, io, frames);
    if (!s_block_rec || frames != s_block_frames) return;
    const int rt = s_block_rt;
    const int32_t loop = s_block_loop;
    s_tail[rt] = 0;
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
        s_rec_acc += s_live[n];
        s_rec_n++;
    }
    s_gen++;
    s_track_gen[rt]++;
}

void tape_process(int16_t *io, int frames, int rate) {
    tape_play_block(io, frames, rate);
    tape_record_block(io, frames);
}
