// seq.c -- see seq.h.

#include "seq.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "engine.h"  // SYNTH_LEAD / SYNTH_DRUMS / SYNTH_SHOTS (constants only)
#include "shots.h"   // SHOT_PADS (the same)

#ifdef __3DS__
#include <3ds.h>
typedef LightLock SeqLock;
#define LOCK_INIT(l) LightLock_Init(l)
#define LOCK(l) LightLock_Lock(l)
#define UNLOCK(l) LightLock_Unlock(l)
#else
#include <pthread.h>
typedef pthread_mutex_t SeqLock;
#define LOCK_INIT(l) pthread_mutex_init(l, NULL)
#define LOCK(l) pthread_mutex_lock(l)
#define UNLOCK(l) pthread_mutex_unlock(l)
#endif

#define MAX_EVENTS 256  // events one seq_advance() can send (a step full of notes fits)
#define MAX_ACTIVE 32  // synth notes the sequencer is holding at once
#define MAX_SKIPS 16
#define MAX_REC_HELD 12

typedef struct {
    int synth, note;
    float vel;  // 0 = off
} Event;

// A synth note the sequencer started and will release at `off`, measured
// in steps since play started (fractional).
typedef struct {
    uint8_t pitch, part;
    double off;
} Active;

static SeqLock s_lock;
static SeqNoteFn s_out;
static SeqPattern s_pats[SEQ_SLOTS];
static int s_cur, s_queued = -1;
static bool s_song;
static SeqArrangement s_arr;
static int s_arr_row = -1, s_arr_rep;
static uint32_t s_ends;
static bool s_end_pending;  // the arrangement is over: stop at this bar line
static float s_swing;
static uint8_t s_muted;  // bit n = part n muted; bit PARTS = the drums
static SeqTaped s_taped;  // ...and what's on the tape is muted too, unless a song's rows say who plays
static int s_once;       // playing the slot this many more times, only...
static uint8_t s_once_parts;  // ...these parts of it

// Hits recorded slightly early (into the coming step) already sounded live;
// skip them once when that step fires so they are not heard twice.
static uint8_t s_skip_drums[SEQ_STEPS_MAX];
static uint8_t s_skip_shots[SEQ_STEPS_MAX];
static bool s_shots_on;  // one has been started since play was pressed
static uint32_t s_skip_drums_at[SEQ_STEPS_MAX];  // ...which of them: how late (as SeqPattern.late)
typedef struct {
    uint8_t step, pitch, part, late;
} Skip;
static Skip s_skip_notes[MAX_SKIPS];
static int s_nskip;

// Notes being recorded live, so their length can be set on release.
typedef struct {
    int index;
    uint8_t pitch, part;
    double start;
    uint8_t slot;  // the pattern it was recorded into (the slot may change before release)
} RecHeld;
static RecHeld s_rec_held[MAX_REC_HELD];
static int s_nrec;

static bool s_playing, s_recording, s_start_pending;
static bool s_count_in, s_counting;  // a bar before a recording; counting it now
static double s_count_pos;           // samples into it
static int s_bpm = 112;
static int s_step;
static double s_pos;     // samples since the current step fired
static uint32_t s_ticks;  // steps fired since play started (the current step's number)
static int s_rate = 44100;
// Frames the speaker is behind this clock: what the audio thread last
// measured (seq_set_latency), plus what the clock has run on since.
static int s_out_latency, s_since_latency;
static bool s_latency_known;
static int s_in_delay;              // frames: how late a press reaches us (seq_set_input_delay)
static uint32_t s_fired;
static SeqClock s_clock;  // audio thread: what the last seq_advance() did
static Active s_active[MAX_ACTIVE];
static int s_nactive;

// The arpeggiator (see seq.h).
#define ARP_MAX 16
static SeqArp s_arp = {false, ARP_UP, ARP_16TH, 1};
static uint8_t s_arp_notes[ARP_MAX];  // held, sorted
static int s_arp_n, s_arp_part;
static int s_arp_idx = -1, s_arp_dir = 1;
static int s_arp_cur = -1, s_arp_cur_part;  // sounding, or -1
static double s_arp_clock;  // samples to the next free-running tick
static double s_arp_off;    // samples until the sounding note stops
static uint32_t s_arp_rng = 0x9E3779B9u;
static bool s_arp_mid_done;  // 1/32 while playing: the mid-step tick has fired

// What the current step has later in it: SEQ_NOTE_HALF notes, waiting for
// the middle of the step, and late notes and drums.
#define MAX_LATER 56
#define LATER_DRUM 0xFF  // (as the part)
#define LATER_SHOT 0xFE
typedef struct {
    uint8_t pitch, part, len, flags;
    uint8_t at;  // sixteenths of the step
    float vel;
} Later;
static Later s_later[MAX_LATER];
static int s_nlater;
static int s_quant = SEQ_Q_16TH;

static bool slot_used(int slot) {
    const SeqPattern *p = &s_pats[slot];
    if (p->count) return true;
    for (int s = 0; s < SEQ_STEPS_MAX; s++)
        if (p->drums[s] || p->shots[s]) return true;
    return false;
}

// Length of the gap after step `step`: swing stretches the even steps and
// squeezes the odd ones, so each pair still adds up to two straight steps.
static double step_len_after(int step) {
    double straight = s_rate * 60.0 / s_bpm / 4.0;
    return straight * ((step & 1) == 0 ? 1.0 + s_swing : 1.0 - s_swing);
}

// Where the playhead is, in steps since play started.
static double now_steps(void) { return s_ticks + s_pos / step_len_after(s_step); }

static int drum_note(int lane) {
    int notes[MUSIC_MAX_NOTES];
    music_key_notes(lane, PLAY_DRUM, 0, notes);
    return notes[0];
}

// Note-offs are never dropped (a dropped one is a stuck note): note-ons only
// go out while there is still room for the off of every note sounding, so
//   n + s_nactive + (an arp note sounding) <= MAX_EVENTS
// always holds. An off moves one from the right to the left; an on that
// will need an off costs two. If a block really is that crowded, the extra
// note-ons are what's dropped.
static int owed_offs(void) { return s_nactive + (s_arp_cur >= 0); }
static bool room_for_on(int n, int cost) { return n + owed_offs() + cost <= MAX_EVENTS; }

static int release_active(int i, Event *ev, int n) {
    if (n < MAX_EVENTS) ev[n++] = (Event){part_synth(s_active[i].part), s_active[i].pitch, 0.0f};
    s_active[i] = s_active[--s_nactive];
    return n;
}

static int release_due(double now, Event *ev, int n) {
    for (int i = 0; i < s_nactive;)
        if (s_active[i].off <= now) n = release_active(i, ev, n);
        else i++;
    return n;
}

static int release_all(Event *ev, int n) {
    while (s_nactive > 0) n = release_active(s_nactive - 1, ev, n);
    return n;
}

static bool take_skip(int step, int pitch, int part, int late) {
    for (int i = 0; i < s_nskip; i++)
        if (s_skip_notes[i].step == step && s_skip_notes[i].pitch == pitch && s_skip_notes[i].part == part && s_skip_notes[i].late == late) {
            s_skip_notes[i] = s_skip_notes[--s_nskip];
            return true;
        }
    return false;
}

static bool arranging(void) { return s_song && s_arr.count > 0 && !s_once; }
static uint8_t taped(void) { return arranging() ? 0 : s_taped.parts[s_cur]; }
static uint8_t all_muted(void) { return s_muted | taped(); }

static void arr_enter(int row) {
    s_arr_row = row;
    s_arr_rep = 0;
    s_cur = s_arr.rows[row].slot;
    s_clock.row = true;
    s_clock.top = row == 0;
}

// --- arpeggiator -----------------------------------------------------------

static int add_locked(SeqPattern *p, int part, int step, int pitch, int len, int vel, int flags);

static double arp_interval(void) {  // samples between ticks
    const double step = s_rate * 60.0 / s_bpm / 4.0;
    return s_arp.rate == ARP_8TH ? step * 2 : s_arp.rate == ARP_32ND ? step / 2 : step;
}

static int arp_off_event(Event *ev, int n) {
    if (s_arp_cur >= 0 && n < MAX_EVENTS) ev[n++] = (Event){part_synth(s_arp_cur_part), s_arp_cur, 0.0f};
    s_arp_cur = -1;
    return n;
}

// The next note: the held notes (over 1 or 2 octaves) walked in the mode.
static int arp_next(void) {
    const int len = s_arp_n * (s_arp.octaves >= 2 ? 2 : 1);
    if (len <= 0) return -1;
    switch (s_arp.mode) {
        case ARP_DOWN: s_arp_idx = s_arp_idx <= 0 ? len - 1 : s_arp_idx - 1; break;
        case ARP_UPDOWN:
            if (len == 1) {
                s_arp_idx = 0;
                break;
            }
            if (s_arp_idx < 0) {
                s_arp_idx = 0;
                s_arp_dir = 1;
                break;
            }
            if (s_arp_idx + s_arp_dir >= len || s_arp_idx + s_arp_dir < 0) s_arp_dir = -s_arp_dir;
            s_arp_idx += s_arp_dir;
            break;
        case ARP_RANDOM:
            s_arp_rng = s_arp_rng * 1664525u + 1013904223u;
            s_arp_idx = (int)((s_arp_rng >> 8) % (uint32_t)len);
            break;
        case ARP_UP:
        default: s_arp_idx = s_arp_idx + 1 >= len ? 0 : s_arp_idx + 1; break;
    }
    if (s_arp_idx >= len) s_arp_idx = 0;
    return s_arp_notes[s_arp_idx % s_arp_n] + 12 * (s_arp_idx / s_arp_n);
}

// One arpeggiator step. `step` is the pattern step it lands on (recorded
// there while recording), or -1 off the grid (free-running). `half`: a 1/32
// in the middle of that step, recorded as a SEQ_NOTE_HALF note.
static int arp_tick(int step, bool half, Event *ev, int n) {
    n = arp_off_event(ev, n);
    const int pitch = arp_next();
    if (pitch < 0 || pitch > 127) return n;
    const float vel = 0.75f;
    if (!room_for_on(n, 2)) return n;
    ev[n++] = (Event){part_synth(s_arp_part), pitch, vel};
    s_arp_cur = pitch;
    s_arp_cur_part = s_arp_part;
    s_arp_off = arp_interval() * 0.6;  // a little gap between notes
    if (step >= 0 && s_playing && s_recording && !((all_muted() >> s_arp_part) & 1u)) {
        SeqPattern *p = &s_pats[s_cur];
        add_locked(p, s_arp_part, step, pitch, s_arp.rate == ARP_8TH ? 2 : 1, (int)(vel * 255), half ? SEQ_NOTE_HALF : 0);
    }
    return n;
}

static bool arp_active(void) { return s_arp.on && s_arp_n > 0; }

// The bar is over: switch to the queued slot, or the next one in a song.
static void bar_end(void) {
    if (s_once) {
        if (!--s_once) s_end_pending = true;
        return;
    }
    if (arranging()) {
        if (s_arr_row < 0 || s_arr_row >= s_arr.count) {
            arr_enter(0);
        } else if (++s_arr_rep >= s_arr.rows[s_arr_row].reps) {
            if (s_arr_row + 1 < s_arr.count)
                arr_enter(s_arr_row + 1);
            else if (s_arr.loop)
                arr_enter(0);
            else
                s_end_pending = true;
        }
        s_queued = -1;
        return;
    }
    const int was = s_cur;
    if (s_queued >= 0) {
        s_cur = s_queued;
        s_queued = -1;
    } else if (s_song) {
        for (int i = 1; i <= SEQ_SLOTS; i++) {
            int c = (s_cur + i) % SEQ_SLOTS;
            if (slot_used(c)) {
                s_cur = c;
                break;
            }
        }
    }
    if (s_cur != was) s_clock.row = true;
}

static int start_note(int part, int pitch, float vel, double off, Event *ev, int n) {
    // Retriggering a held pitch on the same part: let the old one go first,
    // so its release can't cut the new note short.
    for (int i = 0; i < s_nactive; i++)
        if (s_active[i].pitch == pitch && s_active[i].part == part) {
            n = release_active(i, ev, n);
            break;
        }
    if (s_nactive == MAX_ACTIVE) n = release_active(0, ev, n);  // full: drop the oldest
    if (!room_for_on(n, 2)) return n;  // (its off is owed from now on)
    s_active[s_nactive++] = (Active){(uint8_t)pitch, (uint8_t)part, off};
    ev[n++] = (Event){part_synth(part), pitch, vel};
    return n;
}

static int fire_shot(int pad, float vel, Event *ev, int n) {
    if (!room_for_on(n, 1)) return n;  // (one-shots, like the drums)
    ev[n++] = (Event){SYNTH_SHOTS, pad, vel};
    s_shots_on = true;
    return n;
}

static int fire_step(int step, Event *ev, int n) {
    const SeqPattern *p = &s_pats[s_cur];
    const bool accent = (p->accents >> step) & 1ull;
    uint8_t hits = p->drums[step];
    const uint8_t skip = s_skip_drums[step];
    const uint32_t skip_at = s_skip_drums_at[step];
    s_skip_drums[step] = 0;
    // An arrangement row can drop parts out on top of the mixer's mutes.
    const uint16_t muted = s_once ? (uint16_t)~s_once_parts : all_muted() | (arranging() && s_arr_row >= 0 ? s_arr.rows[s_arr_row].mutes : 0);
    if ((muted >> PARTS) & 1u) hits = 0;
    s_nlater = 0;
    for (int lane = 0; lane < SEQ_LANES; lane++) {
        if (!((hits >> lane) & 1u)) continue;
        const float vel = (p->ghost[step] >> lane) & 1u ? 0.38f :
                          accent ? SEQ_VEL_DRUM_ACCENT : SEQ_VEL_DRUM;
        int at[2];
        const int count = seq_drum_hits(p, step, lane, at);
        for (int k = 0; k < count; k++) {
            if (((skip >> lane) & 1u) && (int)((skip_at >> (4 * lane)) & 15u) == at[k]) continue;
            if (at[k] && s_nlater < MAX_LATER) s_later[s_nlater++] = (Later){(uint8_t)drum_note(lane), LATER_DRUM, 1, 0, (uint8_t)at[k], vel};
            else if (room_for_on(n, 1)) ev[n++] = (Event){SYNTH_DRUMS, drum_note(lane), vel};  // (drums are one-shots: no off)
        }
    }
    const uint8_t shots = (muted >> (PARTS + 1)) & 1u ? 0 : (uint8_t)(p->shots[step] & ~s_skip_shots[step]);
    s_skip_shots[step] = 0;
    for (int pad = 0; pad < SHOT_PADS; pad++) {
        if (!((shots >> pad) & 1u)) continue;
        const uint8_t at = (uint8_t)((p->shot_late[step] >> (4 * pad)) & 15u);
        if (!at) n = fire_shot(pad, 1.0f, ev, n);
        else if (s_nlater < MAX_LATER) s_later[s_nlater++] = (Later){(uint8_t)pad, LATER_SHOT, 1, 0, at, 1.0f};
    }

    for (int i = 0; i < p->count; i++) {
        const SeqRollNote *rn = &p->notes[i];
        if (rn->step != step || take_skip(step, rn->pitch, rn->part, seq_note_late(rn->flags))) continue;
        if ((muted >> rn->part) & 1u) continue;
        float vel = rn->vel / 255.0f;
        if (accent && vel < SEQ_VEL_SYNTH_ACCENT) vel = SEQ_VEL_SYNTH_ACCENT;
        if (seq_note_late(rn->flags)) {  // not yet
            if (s_nlater < MAX_LATER)
                s_later[s_nlater++] = (Later){rn->pitch, rn->part, rn->len, rn->flags, (uint8_t)seq_note_late(rn->flags), vel};
            continue;
        }
        // A slide holds on past the start of the next step, so the next note
        // arrives while this one still sounds (legato).
        const double gate = (rn->flags & SEQ_NOTE_SLIDE) ? 1.15 : SEQ_GATE;
        n = start_note(rn->part, rn->pitch, vel, s_ticks + (rn->len - 1) + gate, ev, n);
    }
    s_step = step;
    s_fired++;
    s_clock.fired = true;
    s_clock.step = step;
    s_clock.punch = p->punch[step];
    s_clock.fx = p->fx[step];
    s_clock.fx_x = p->fx_x[step];
    s_clock.fx_y = p->fx_y[step];
    return n;
}

// The playhead is `into` (0..1) the step: what's due by then starts. An
// off-beat 1/32 (SEQ_NOTE_HALF) cuts its part's notes that were due to end
// within this step.
static int fire_later(double into, Event *ev, int n) {
    for (int h = 0; h < s_nlater;) {
        const Later l = s_later[h];
        if (l.at > into * 16.0) {
            h++;
            continue;
        }
        s_later[h] = s_later[--s_nlater];
        if (l.part == LATER_SHOT) {
            n = fire_shot(l.pitch, l.vel, ev, n);
            continue;
        }
        if (l.part == LATER_DRUM) {
            if (room_for_on(n, 1)) ev[n++] = (Event){SYNTH_DRUMS, l.pitch, l.vel};
            continue;
        }
        double gate = (l.flags & SEQ_NOTE_SLIDE) ? 1.15 : SEQ_GATE;
        if (l.flags & SEQ_NOTE_HALF) {
            for (int i = 0; i < s_nactive;)
                if (s_active[i].part == l.part && s_active[i].off <= s_ticks + 1.0) n = release_active(i, ev, n);
                else i++;
            if (l.len <= 1) gate = 0.3;  // a 32nd, as the arpeggiator plays it
        }
        n = start_note(l.part, l.pitch, l.vel, s_ticks + l.at / 16.0 + (l.len - 1) + gate, ev, n);
    }
    return n;
}

static void starter_locked(void) {
    memset(s_pats, 0, sizeof(s_pats));
    // A starter groove in slot A so START makes music straight away:
    // kick on the beat, snare on 2 and 4, closed hats on the off-beats.
    SeqPattern *p = &s_pats[0];
    for (int s = 0; s < SEQ_STEPS; s += 4) p->drums[s] |= 1u << 0;
    p->drums[4] |= 1u << 1;
    p->drums[12] |= 1u << 1;
    for (int s = 2; s < SEQ_STEPS; s += 4) p->drums[s] |= 1u << 2;
    p->drums[14] |= 1u << 3;
    p->accents = 1ull << 0 | 1ull << 8;
    for (int i = 0; i < SEQ_SLOTS; i++) s_pats[i].len = SEQ_STEPS;
    s_cur = 0;
    s_once = 0;
    memset(&s_taped, 0, sizeof(s_taped));
    s_queued = -1;
    s_song = false;
    s_swing = 0.0f;
    memset(&s_arr, 0, sizeof(s_arr));
    s_arr_row = -1;
}

void seq_init(SeqNoteFn out) {
    LOCK_INIT(&s_lock);
    s_out = out;
    starter_locked();
}

void seq_reset(void) {
    LOCK(&s_lock);
    starter_locked();
    UNLOCK(&s_lock);
}

void seq_advance(int frames, int rate) {
    Event ev[MAX_EVENTS];
    int n = 0;

    LOCK(&s_lock);
    s_rate = rate;
    if (s_latency_known) s_since_latency += frames;  // rendering ahead of the last measurement
    s_clock.fired = s_clock.counted = s_clock.row = s_clock.top = s_clock.over = false;
    double over = 0.0;
    if (s_counting) {
        const double beat = s_rate * 60.0 / s_bpm;
        const int was = s_count_pos < 0 ? -1 : (int)(s_count_pos / beat);
        s_count_pos = s_count_pos < 0 ? 0 : s_count_pos + frames;
        const int now = (int)(s_count_pos / beat);
        s_clock.counted = now != was && now < 4;
        s_clock.count = now < 4 ? 4 - now : 0;
        if (now >= 4) {  // and here we go
            s_counting = false;
            over = s_count_pos - 4 * beat;
        }
    }
    if (s_playing && !s_counting) {
        if (s_start_pending) {
            s_start_pending = false;
            s_pos = over;
            s_ticks = 0;
            if (arranging()) arr_enter(0);  // a song plays from its first row
            n = fire_step(0, ev, n);
            s_arp_mid_done = false;
            if (arp_active()) n = arp_tick(0, false, ev, n);
        } else {
            s_pos += frames;
            double len;
            while (s_pos >= (len = step_len_after(s_step))) {
                s_pos -= len;
                s_ticks++;
                if (s_nlater) n = fire_later(1.0, ev, n);  // (a block longer than what was left: late, not lost)
                n = release_due(s_ticks, ev, n);  // notes ending on this boundary go first
                int next = (s_step + 1) % seq_len(&s_pats[s_cur]);
                if (next == 0) bar_end();
                if (s_end_pending) {  // the arrangement played to its end
                    s_end_pending = false;
                    s_playing = false;
                    s_clock.over = true;
                    s_ends++;
                    s_nlater = 0;
                    s_shots_on = false;  // (the last one rings out)
                    n = release_all(ev, n);
                    break;
                }
                n = fire_step(next, ev, n);
                s_arp_mid_done = false;
                // The arpeggiator, locked to the steps: every 2nd for 1/8.
                if (arp_active() && (s_arp.rate != ARP_8TH || (s_ticks & 1) == 0)) n = arp_tick(next, false, ev, n);
            }
            const bool mid = s_playing && s_pos >= step_len_after(s_step) / 2.0;
            if (s_nlater && s_playing) n = fire_later(s_pos / step_len_after(s_step), ev, n);
            if (mid && arp_active() && s_arp.rate == ARP_32ND && !s_arp_mid_done) {
                s_arp_mid_done = true;  // 1/32: one more between the steps (recorded half a step late)
                n = arp_tick(s_step, true, ev, n);
            }
            n = release_due(now_steps(), ev, n);
        }
    } else {
        s_nlater = 0;
        n = release_all(ev, n);  // stopped (or counting in): let go of anything still held
        if (s_shots_on && n < MAX_EVENTS) {  // (a shot can be seconds long)
            ev[n++] = (Event){SYNTH_SHOTS, SHOTS_ALL, 0.0f};
            s_shots_on = false;
        }
        if (arp_active()) {  // free-running at the tempo
            s_arp_clock -= frames;
            if (s_arp_clock <= 0) {
                n = arp_tick(-1, false, ev, n);
                s_arp_clock += arp_interval();
                if (s_arp_clock < 0) s_arp_clock = arp_interval();
            }
        }
    }
    // The sounding arp note ends after its gate.
    if (s_arp_cur >= 0) {
        s_arp_off -= frames;
        if (s_arp_off <= 0) n = arp_off_event(ev, n);
    }
    s_clock.playing = s_playing && !s_counting;
    s_clock.recording = s_recording;
    s_clock.bpm = s_bpm;
    s_clock.bars = seq_bars(&s_pats[s_cur]);
    if (!s_clock.playing) s_clock.punch = 0;
    s_clock.tapes_off = s_playing && arranging() && s_arr_row >= 0 ? s_arr.rows[s_arr_row].mutes >> SEQ_ARR_TAPE : s_taped.off[s_cur];
    UNLOCK(&s_lock);

    // Talk to the engine outside our lock.
    if (s_out)
        for (int i = 0; i < n; i++) s_out(ev[i].synth, ev[i].note, ev[i].vel);
}

SeqClock seq_clock(void) { return s_clock; }

void seq_toggle_play(void) {
    LOCK(&s_lock);
    s_playing = !s_playing;
    s_once = 0;
    s_end_pending = false;
    if (s_playing) s_start_pending = true;
    s_counting = s_playing && s_count_in && s_recording;
    s_count_pos = -1;
    s_clock.count = 0;
    s_queued = -1;
    memset(s_skip_drums, 0, sizeof(s_skip_drums));
    memset(s_skip_shots, 0, sizeof(s_skip_shots));
    s_nskip = 0;
    s_nrec = 0;
    UNLOCK(&s_lock);
}

void seq_set_count_in(bool on) {
    LOCK(&s_lock);
    s_count_in = on;
    UNLOCK(&s_lock);
}

void seq_set_recording(bool on) {
    LOCK(&s_lock);
    s_recording = on;
    UNLOCK(&s_lock);
}

void seq_set_bpm(int bpm) {
    if (bpm < SEQ_BPM_MIN) bpm = SEQ_BPM_MIN;
    if (bpm > SEQ_BPM_MAX) bpm = SEQ_BPM_MAX;
    LOCK(&s_lock);
    s_bpm = bpm;
    UNLOCK(&s_lock);
}

void seq_set_swing(float swing) {
    LOCK(&s_lock);
    s_swing = swing < 0.0f ? 0.0f : swing > SEQ_SWING_MAX ? SEQ_SWING_MAX : swing;
    UNLOCK(&s_lock);
}

void seq_set_song(bool on) {
    LOCK(&s_lock);
    s_song = on;
    s_arr_row = -1;
    UNLOCK(&s_lock);
}

void seq_set_arrangement(const SeqArrangement *a) {
    LOCK(&s_lock);
    s_arr = *a;
    if (s_arr.count > SEQ_ARR_ROWS) s_arr.count = SEQ_ARR_ROWS;
    for (int i = 0; i < s_arr.count; i++) {
        SeqArrRow *r = &s_arr.rows[i];
        if (r->slot >= SEQ_SLOTS) r->slot = 0;
        if (r->reps < 1) r->reps = 1;
        if (r->reps > SEQ_ARR_REPS_MAX) r->reps = SEQ_ARR_REPS_MAX;
    }
    if (s_arr_row >= s_arr.count) s_arr_row = s_arr.count - 1;  // edited under the playhead
    UNLOCK(&s_lock);
}

void seq_get_arrangement(SeqArrangement *out) {
    LOCK(&s_lock);
    *out = s_arr;
    UNLOCK(&s_lock);
}

void seq_set_part_mute(int part, bool muted) {
    if (part < 0 || part > PARTS + 1) return;  // PARTS = the drums, then the shots
    LOCK(&s_lock);
    if (muted)
        s_muted |= (uint8_t)(1u << part);
    else
        s_muted &= (uint8_t)~(1u << part);
    UNLOCK(&s_lock);
}

void seq_set_taped(const SeqTaped *t) {
    LOCK(&s_lock);
    s_taped = *t;
    UNLOCK(&s_lock);
}

void seq_play_once(uint8_t parts, int times) {
    seq_toggle_play();
    LOCK(&s_lock);
    s_playing = s_start_pending = true;
    s_counting = false;
    s_once = times > 0 ? times : 1;
    s_once_parts = parts;
    UNLOCK(&s_lock);
}

// A pattern's length is always explicit in here (16, 32 or 64).
static void normalise_len(SeqPattern *p) {
    if (p->len != 32 && p->len != 64) p->len = SEQ_STEPS;
}

void seq_clear(void) {  // everything but the length
    LOCK(&s_lock);
    const uint8_t len = s_pats[s_cur].len;
    memset(&s_pats[s_cur], 0, sizeof(SeqPattern));
    s_pats[s_cur].len = len;
    normalise_len(&s_pats[s_cur]);
    s_nrec = 0;
    UNLOCK(&s_lock);
}

void seq_set_arp(const SeqArp *a) {
    LOCK(&s_lock);
    s_arp = *a;
    if (s_arp.mode >= ARP_MODES) s_arp.mode = ARP_UP;
    if (s_arp.rate >= ARP_RATES) s_arp.rate = ARP_16TH;
    if (s_arp.octaves < 1 || s_arp.octaves > 2) s_arp.octaves = 1;
    UNLOCK(&s_lock);
}

void seq_arp_hold(int part, const int *pitches, int n) {
    if (n > ARP_MAX) n = ARP_MAX;
    LOCK(&s_lock);
    const bool was = s_arp_n > 0;
    // Sorted, no repeats.
    int c = 0;
    for (int i = 0; i < n; i++) {
        if (pitches[i] < 0 || pitches[i] > 127) continue;
        int j = c;
        bool dup = false;
        for (int k = 0; k < c; k++) dup |= s_arp_notes[k] == pitches[i];
        if (dup) continue;
        while (j > 0 && s_arp_notes[j - 1] > pitches[i]) {
            s_arp_notes[j] = s_arp_notes[j - 1];
            j--;
        }
        s_arp_notes[j] = (uint8_t)pitches[i];
        c++;
    }
    s_arp_n = c;
    s_arp_part = part;
    if (c == 0) {
        s_arp_idx = -1;  // the next hold starts from the beginning
        s_arp_dir = 1;
    } else if (!was) {
        s_arp_clock = 0;  // stopped: the first note comes straight away
    }
    UNLOCK(&s_lock);
}

void seq_set_pattern(const SeqPattern *p) {
    LOCK(&s_lock);
    s_pats[s_cur] = *p;
    normalise_len(&s_pats[s_cur]);
    s_nrec = 0;
    UNLOCK(&s_lock);
}

static void select_locked(int slot) {
    if (slot < 0 || slot >= SEQ_SLOTS) return;
    if (s_playing && !s_start_pending)
        s_queued = slot == s_cur ? -1 : slot;
    else
        s_cur = slot;
}

void seq_select_slot(int slot) {
    LOCK(&s_lock);
    select_locked(slot);
    UNLOCK(&s_lock);
}

void seq_copy_to_slot(int slot) {
    if (slot < 0 || slot >= SEQ_SLOTS) return;
    LOCK(&s_lock);
    s_pats[slot] = s_pats[s_cur];
    select_locked(slot);
    UNLOCK(&s_lock);
}

// --- drum hits (callers hold the lock) --------------------------------------
static void drum_write(SeqPattern *p, int step, int lane, const int at[2], int count) {
    const uint32_t keep = ~(15u << (4 * lane));
    if (!count) p->ghost[step] &= ~(1u << lane);
    p->drums[step] = (uint8_t)((p->drums[step] & ~(1u << lane)) | (count ? 1u : 0u) << lane);
    p->late[step] = (p->late[step] & keep) | (uint32_t)(count ? at[0] : 0) << (4 * lane);
    p->again[step] = (p->again[step] & keep) | (uint32_t)(count > 1 ? at[1] : 0) << (4 * lane);
}
static void drum_put(SeqPattern *p, int step, int lane, int late) {
    int at[2] = {0, 0};
    int count = seq_drum_hits(p, step, lane, at);
    for (int k = 0; k < count; k++)
        if (at[k] == late) return;
    if (count == 2) at[abs(at[0] - late) <= abs(at[1] - late) ? 0 : 1] = late;  // full: the nearer one moves
    else at[count++] = late;
    if (count == 2 && at[0] > at[1]) {
        const int t = at[0];
        at[0] = at[1];
        at[1] = t;
    }
    drum_write(p, step, lane, at, count);
}

void seq_put_drum(int pos, int lane) {
    if (pos < 0 || pos >= SEQ_STEPS_MAX * SEQ_SUB || lane < 0 || lane >= SEQ_LANES) return;
    LOCK(&s_lock);
    drum_put(&s_pats[s_cur], pos / SEQ_SUB, lane, pos % SEQ_SUB);
    UNLOCK(&s_lock);
}

void seq_take_drums(int from, int to, int lane) {
    if (lane < 0 || lane >= SEQ_LANES) return;
    if (from < 0) from = 0;
    if (to > SEQ_STEPS_MAX * SEQ_SUB) to = SEQ_STEPS_MAX * SEQ_SUB;
    LOCK(&s_lock);
    SeqPattern *p = &s_pats[s_cur];
    for (int step = from / SEQ_SUB; step * SEQ_SUB < to; step++) {
        int at[2], keep[2] = {0, 0}, left = 0;
        const int count = seq_drum_hits(p, step, lane, at);
        for (int k = 0; k < count; k++)
            if (step * SEQ_SUB + at[k] < from || step * SEQ_SUB + at[k] >= to) keep[left++] = at[k];
        if (left != count) drum_write(p, step, lane, keep, left);
    }
    UNLOCK(&s_lock);
}

static void shot_put(SeqPattern *p, int step, int pad, int late) {
    p->shots[step] |= (uint8_t)(1u << pad);
    p->shot_late[step] = (p->shot_late[step] & ~(15u << (4 * pad))) | (uint32_t)late << (4 * pad);
}

void seq_put_shot(int pos, int pad) {
    if (pos < 0 || pos >= SEQ_STEPS_MAX * SEQ_SUB || pad < 0 || pad >= SHOT_PADS) return;
    LOCK(&s_lock);
    shot_put(&s_pats[s_cur], pos / SEQ_SUB, pad, pos % SEQ_SUB);
    UNLOCK(&s_lock);
}

void seq_take_shots(int from, int to, int pad) {
    if (pad < 0 || pad >= SHOT_PADS) return;
    if (from < 0) from = 0;
    if (to > SEQ_STEPS_MAX * SEQ_SUB) to = SEQ_STEPS_MAX * SEQ_SUB;
    LOCK(&s_lock);
    SeqPattern *p = &s_pats[s_cur];
    for (int step = from / SEQ_SUB; step * SEQ_SUB < to; step++) {
        const int pos = step * SEQ_SUB + (int)((p->shot_late[step] >> (4 * pad)) & 15u);
        if (pos < from || pos >= to) continue;
        p->shots[step] &= (uint8_t)~(1u << pad);
        p->shot_late[step] &= ~(15u << (4 * pad));
    }
    UNLOCK(&s_lock);
}

void seq_set_drum(int step, int lane, bool on) {
    if (step < 0 || step >= SEQ_STEPS_MAX || lane < 0 || lane >= SEQ_LANES) return;
    LOCK(&s_lock);
    drum_write(&s_pats[s_cur], step, lane, (int[2]){0, 0}, on);  // on the beat
    UNLOCK(&s_lock);
}

void seq_set_accent(int step, bool on) {
    if (step < 0 || step >= SEQ_STEPS_MAX) return;
    LOCK(&s_lock);
    if (on)
        s_pats[s_cur].accents |= 1ull << step;
    else
        s_pats[s_cur].accents &= ~(1ull << step);
    UNLOCK(&s_lock);
}

// --- piano roll (callers hold the lock) ------------------------------------

static void remove_locked(SeqPattern *p, int index) {
    if (index < 0 || index >= p->count) return;
    p->notes[index] = p->notes[--p->count];
    s_nrec = 0;  // indices moved: stop tracking held recordings
}

// Every copy of a note goes through here with its flags (SLIDE...), so
// growing a pattern or replacing a part's notes keeps them.
static int add_locked(SeqPattern *p, int part, int step, int pitch, int len, int vel, int flags) {
    if (p->count >= SEQ_NOTES || step < 0 || step >= SEQ_STEPS_MAX || part < 0 || part >= PARTS) return -1;
    if (pitch < 0) pitch = 0;
    if (pitch > 127) pitch = 127;
    len = len < 1 ? 1 : len > SEQ_STEPS_MAX ? SEQ_STEPS_MAX : len;
    vel = vel < 1 ? 1 : vel > 255 ? 255 : vel;
    // One note per (part, pitch, place): adding again replaces it.
    for (int i = 0; i < p->count; i++)
        if (p->notes[i].step == step && p->notes[i].pitch == pitch && p->notes[i].part == part &&
            seq_note_late(p->notes[i].flags) == seq_note_late(flags)) {
            p->notes[i].len = (uint8_t)len;
            p->notes[i].vel = (uint8_t)vel;
            p->notes[i].flags = (uint8_t)flags;
            return i;
        }
    p->notes[p->count] = (SeqRollNote){(uint8_t)step, (uint8_t)pitch, (uint8_t)len, (uint8_t)vel, (uint8_t)part, (uint8_t)flags};
    return p->count++;
}

void seq_pattern_bars(SeqPattern *p, int bars) {
    const int len = (bars >= 4 ? 4 : bars >= 2 ? 2 : 1) * SEQ_STEPS;
    const int old = seq_len(p);
    if (len > old) {  // the new bars start as copies of what's there
        for (int s = old; s < len; s++) {
            p->drums[s] = p->drums[s % old];
            p->ghost[s] = p->ghost[s % old];
            p->late[s] = p->late[s % old];
            p->again[s] = p->again[s % old];
            p->shots[s] = p->shots[s % old];
            p->shot_late[s] = p->shot_late[s % old];
            p->fx[s] = p->fx[s % old];
            p->fx_x[s] = p->fx_x[s % old];
            p->fx_y[s] = p->fx_y[s % old];
            p->punch[s] = p->punch[s % old];
            if ((p->accents >> (s % old)) & 1ull) p->accents |= 1ull << s;
            else p->accents &= ~(1ull << s);
        }
        // Notes already living in the new bars (from before a shrink) go,
        // then the copies come in.
        for (int i = 0; i < p->count;)
            if (p->notes[i].step >= old) p->notes[i] = p->notes[--p->count];
            else i++;
        const int n = p->count;
        for (int start = old; start < len; start += old)
            for (int i = 0; i < n; i++) {
                const SeqRollNote *rn = &p->notes[i];
                add_locked(p, rn->part, rn->step + start, rn->pitch, rn->len, rn->vel, rn->flags);
            }
    }
    p->len = (uint8_t)len;
}

void seq_set_bars(int bars) {
    LOCK(&s_lock);
    SeqPattern *p = &s_pats[s_cur];
    const int old = seq_len(p);
    seq_pattern_bars(p, bars);
    const int len = seq_len(p);
    if (len > old) s_nrec = 0;  // indices may have moved
    if (s_step >= len) s_step = len - 1;
    UNLOCK(&s_lock);
}

static void clear_step_locked(SeqPattern *p, int part, int step) {
    for (int i = 0; i < p->count;)
        if (p->notes[i].step == step && p->notes[i].part == part) remove_locked(p, i);
        else i++;
}

void seq_set_synth(int part, int step, const SeqNote *note) {
    if (step < 0 || step >= SEQ_STEPS_MAX) return;
    LOCK(&s_lock);
    SeqPattern *p = &s_pats[s_cur];
    clear_step_locked(p, part, step);
    if (note)
        for (int i = 0; i < note->count; i++) add_locked(p, part, step, note->notes[i], 1, (int)(SEQ_VEL_SYNTH * 255), 0);
    UNLOCK(&s_lock);
}

// The flags of a note that far into its step. (Half way is the arpeggiator's
// kind of 1/32: it cuts short what was there.)
static int at_flags(int late) { return late == SEQ_SUB / 2 ? SEQ_NOTE_HALF : late << SEQ_NOTE_LATE_SHIFT; }

int seq_roll_add_at(int part, int pos, int pitch, int len, int vel) {
    if (pos < 0) return -1;
    LOCK(&s_lock);
    const int i = add_locked(&s_pats[s_cur], part, pos / SEQ_SUB, pitch, len, vel, at_flags(pos % SEQ_SUB));
    UNLOCK(&s_lock);
    return i;
}

void seq_roll_set_at(int index, int pos, int pitch, int len) {
    LOCK(&s_lock);
    SeqPattern *p = &s_pats[s_cur];
    if (index >= 0 && index < p->count) {
        SeqRollNote *rn = &p->notes[index];
        const int last = seq_len(p) * SEQ_SUB - 1;
        pos = pos < 0 ? 0 : pos > last ? last : pos;
        rn->step = (uint8_t)(pos / SEQ_SUB);
        rn->flags = (uint8_t)((rn->flags & SEQ_NOTE_SLIDE) | at_flags(pos % SEQ_SUB));
        rn->pitch = (uint8_t)(pitch < 0 ? 0 : pitch > 127 ? 127 : pitch);
        rn->len = (uint8_t)(len < 1 ? 1 : len > SEQ_STEPS_MAX ? SEQ_STEPS_MAX : len);
    }
    UNLOCK(&s_lock);
}

int seq_roll_add(int part, int step, int pitch, int len, int vel) {
    LOCK(&s_lock);
    int i = add_locked(&s_pats[s_cur], part, step, pitch, len, vel, 0);
    UNLOCK(&s_lock);
    return i;
}

void seq_set_part_pattern(int part, const SeqPattern *src) {
    LOCK(&s_lock);
    SeqPattern *p = &s_pats[s_cur];
    for (int i = 0; i < p->count;)
        if (p->notes[i].part == part) remove_locked(p, i);
        else i++;
    for (int i = 0; i < src->count; i++) {
        const SeqRollNote *n = &src->notes[i];
        add_locked(p, part, n->step, n->pitch, n->len, n->vel, n->flags);
    }
    memcpy(p->drums, src->drums, sizeof(p->drums));
    memcpy(p->late, src->late, sizeof(p->late));
    memcpy(p->again, src->again, sizeof(p->again));
    memcpy(p->ghost, src->ghost, sizeof(p->ghost));
    p->accents = src->accents;
    UNLOCK(&s_lock);
}

void seq_map_pitches(uint8_t parts, int (*map)(int pitch, void *ctx), void *ctx) {
    LOCK(&s_lock);
    for (int k = 0; k < SEQ_SLOTS; k++) {
        SeqPattern *p = &s_pats[k];
        for (int i = 0; i < p->count; i++)
            if ((parts >> p->notes[i].part) & 1u) {
                const int to = map(p->notes[i].pitch, ctx);
                p->notes[i].pitch = (uint8_t)(to < 0 ? 0 : to > 127 ? 127 : to);
            }
        // Two notes that landed on the same spot are one.
        for (int i = 0; i < p->count; i++)
            for (int j = i + 1; j < p->count;) {
                const SeqRollNote *a = &p->notes[i], *b = &p->notes[j];
                if (a->part == b->part && a->step == b->step && a->pitch == b->pitch &&
                    seq_note_late(a->flags) == seq_note_late(b->flags))
                    remove_locked(p, j);
                else
                    j++;
            }
    }
    s_nrec = 0;
    UNLOCK(&s_lock);
}

void seq_roll_set(int index, int step, int pitch, int len) {
    LOCK(&s_lock);
    SeqPattern *p = &s_pats[s_cur];
    if (index >= 0 && index < p->count) {
        SeqRollNote *rn = &p->notes[index];
        const int last = seq_len(p) - 1;
        rn->step = (uint8_t)(step < 0 ? 0 : step > last ? last : step);
        rn->pitch = (uint8_t)(pitch < 0 ? 0 : pitch > 127 ? 127 : pitch);
        rn->len = (uint8_t)(len < 1 ? 1 : len > SEQ_STEPS_MAX ? SEQ_STEPS_MAX : len);
    }
    UNLOCK(&s_lock);
}

void seq_set_fx(int step, int kind1, float x, float y) {
    if (step < 0 || step >= SEQ_STEPS_MAX) return;
    LOCK(&s_lock);
    SeqPattern *p = &s_pats[s_cur];
    p->fx[step] = (uint8_t)(kind1 < 0 ? 0 : kind1);
    p->fx_x[step] = (uint8_t)(x <= 0.0f ? 0 : x >= 1.0f ? 255 : x * 255.0f + 0.5f);
    p->fx_y[step] = (uint8_t)(y <= 0.0f ? 0 : y >= 1.0f ? 255 : y * 255.0f + 0.5f);
    UNLOCK(&s_lock);
}

void seq_set_punch(int step, uint16_t mask) {
    if (step < 0 || step >= SEQ_STEPS_MAX) return;
    LOCK(&s_lock);
    s_pats[s_cur].punch[step] = mask;
    UNLOCK(&s_lock);
}

void seq_roll_set_flags(int index, int flags) {
    LOCK(&s_lock);
    SeqPattern *p = &s_pats[s_cur];
    if (index >= 0 && index < p->count) p->notes[index].flags = (uint8_t)flags;
    UNLOCK(&s_lock);
}

void seq_roll_set_vel(int index, int vel) {
    LOCK(&s_lock);
    SeqPattern *p = &s_pats[s_cur];
    if (index >= 0 && index < p->count) p->notes[index].vel = (uint8_t)(vel < 1 ? 1 : vel > 255 ? 255 : vel);
    UNLOCK(&s_lock);
}

void seq_roll_remove(int index) {
    LOCK(&s_lock);
    remove_locked(&s_pats[s_cur], index);
    UNLOCK(&s_lock);
}

int seq_roll_find(int part, int step, int pitch) {
    LOCK(&s_lock);
    const SeqPattern *p = &s_pats[s_cur];
    int found = -1;
    for (int i = 0; i < p->count && found < 0; i++) {
        const SeqRollNote *rn = &p->notes[i];
        if (rn->part == part && rn->pitch == pitch && step >= rn->step && step < rn->step + rn->len) found = i;
    }
    UNLOCK(&s_lock);
    return found;
}

int seq_notes_at(const SeqPattern *p, int part, int step, int *pitches, int max) {
    int n = 0;
    for (int i = 0; i < p->count; i++)
        if (p->notes[i].step == step && (part < 0 || p->notes[i].part == part)) {
            if (n < max) pitches[n] = p->notes[i].pitch;
            n++;
        }
    return n;
}

// --- live recording --------------------------------------------------------

// Where the player is in the music, in steps since play started: the clock
// here runs ahead of the speaker by the output queue, and a press reaches
// us a little late, so step back by both (across steps of different
// lengths, for swing). Before the first step: negative.
static double heard_steps(void) {
    double lat = (double)s_out_latency + s_since_latency + s_in_delay, pos = s_pos, t = s_ticks;
    if (s_counting) return (s_count_pos - lat) / (s_rate * 15.0 / s_bpm) - SEQ_STEPS;
    if (lat <= pos) return t + (pos - lat) / step_len_after(s_step);
    lat -= pos;
    const int len = seq_len(&s_pats[s_cur]);
    int step = s_step;
    for (int i = 0; i < SEQ_STEPS_MAX; i++) {
        step = step > 0 ? step - 1 : len - 1;
        t -= 1.0;
        const double sl = step_len_after(step);
        if (lat <= sl) return t + (sl - lat) / sl;
        lat -= sl;
    }
    return t;
}

// Whether a press goes into the pattern: while it plays, and as the count
// ends, for one just ahead of the first beat.
static bool taking(void) { return s_playing && s_recording && (!s_start_pending || (s_counting && heard_steps() > -0.75)); }

// The grid each SeqQuantize is, in steps.
static double grid_of(int q) {
    static const double kGrid[SEQ_Q_COUNT] = {1.0 / 16, 0.5, 2.0 / 3, 1.0, 4.0 / 3, 2.0, 4.0};
    return kGrid[q];
}
// The place on it nearest to `at` (in steps): a step, and sixteenths into it.
static long snap_to(double at, int q, int *late) {
    const double g = grid_of(q);
    double t = floor(at / g + 0.5) * g;
    if (t < 0.0) t = 0.0;
    const long sixteenths = (long)(t * 16.0 + 0.5);
    *late = (int)(sixteenths & 15);
    return sixteenths >> 4;
}
// The flags that put a note there.
static int late_flags(int late, int q) {
    return q == SEQ_Q_32ND && late ? SEQ_NOTE_HALF : late << SEQ_NOTE_LATE_SHIFT;  // (a 1/32 the arpeggiator's way)
}

// Where on the grid the player's press goes: *tick is the step's number
// (steps since play started), *late how far into it, and *ahead is set when
// the clock hasn't fired that step yet (it will, so what was just played must
// be skipped once). Returns its index in the pattern.
static int nearest_step(bool *ahead, uint32_t *tick, int *late) {
    const long t = snap_to(heard_steps(), s_quant, late);
    *tick = (uint32_t)t;
    if (s_counting) {  // (the clock's still where it was when it last stopped)
        *ahead = true;
        return (int)t;
    }
    *ahead = t > (long)s_ticks;
    const int len = seq_len(&s_pats[s_cur]), d = (int)(t - (long)s_ticks);
    return ((s_step + d) % len + len) % len;
}

void seq_set_quantize(int q) {
    LOCK(&s_lock);
    s_quant = q >= 0 && q < SEQ_Q_COUNT ? q : SEQ_Q_16TH;
    UNLOCK(&s_lock);
}
int seq_quantize(void) { return s_quant; }

void seq_quantize_part(int part, int q) {
    if (q <= SEQ_Q_OFF || q >= SEQ_Q_COUNT) return;
    LOCK(&s_lock);
    SeqPattern *p = &s_pats[s_cur];
    const int len = seq_len(p);
    if (part > PARTS) {
        uint8_t shots[SEQ_STEPS_MAX];
        uint32_t at[SEQ_STEPS_MAX];
        memcpy(shots, p->shots, sizeof(shots));
        memcpy(at, p->shot_late, sizeof(at));
        for (int s = 0; s < len; s++) p->shots[s] = 0, p->shot_late[s] = 0;
        for (int s = 0; s < len; s++)
            for (int pad = 0; pad < SHOT_PADS; pad++)
                if ((shots[s] >> pad) & 1u) {
                    int late;
                    const int to = (int)(snap_to(s + ((at[s] >> (4 * pad)) & 15u) / 16.0, q, &late) % len);
                    shot_put(p, to, pad, late);
                }
    } else if (part == PARTS) {
        static SeqPattern was;  // (big: not on the stack; we hold the lock)
        was = *p;
        for (int s = 0; s < len; s++) p->drums[s] = p->ghost[s] = 0, p->late[s] = p->again[s] = 0;  // (the bars past the end stay as they are)
        for (int s = 0; s < len; s++)
            for (int lane = 0; lane < SEQ_LANES; lane++) {
                int at[2], late;
                const int count = seq_drum_hits(&was, s, lane, at);
                for (int k = 0; k < count; k++) {
                    const int to = (int)(snap_to(s + at[k] / 16.0, q, &late) % len);
                    const unsigned bit = 1u << lane;
                    if (!(was.ghost[s] & bit)) p->ghost[to] &= ~bit;
                    else if (!(p->drums[to] & bit)) p->ghost[to] |= bit;
                    drum_put(p, to, lane, late);
                }
            }
    } else {
        for (int i = 0; i < p->count; i++) {
            SeqRollNote *rn = &p->notes[i];
            if (rn->part != part || rn->step >= len) continue;
            int late;
            rn->step = (uint8_t)(snap_to(rn->step + seq_note_late(rn->flags) / 16.0, q, &late) % len);
            rn->flags = (uint8_t)((rn->flags & SEQ_NOTE_SLIDE) | late_flags(late, q));
        }
        for (int i = 0; i < p->count; i++)  // two that landed on the same spot are one
            for (int j = i + 1; j < p->count;) {
                const SeqRollNote *a = &p->notes[i], *b = &p->notes[j];
                if (a->part == part && b->part == part && a->step == b->step && a->pitch == b->pitch &&
                    seq_note_late(a->flags) == seq_note_late(b->flags))
                    remove_locked(p, j);
                else
                    j++;
            }
    }
    s_nrec = 0;
    UNLOCK(&s_lock);
}

void seq_set_latency(int frames) {
    LOCK(&s_lock);
    s_out_latency = frames > 0 ? frames : 0;
    s_since_latency = 0;
    s_latency_known = true;
    UNLOCK(&s_lock);
}

void seq_set_input_delay(int frames) {
    LOCK(&s_lock);
    s_in_delay = frames > 0 ? frames : 0;
    UNLOCK(&s_lock);
}

void seq_record_drum(int lane) {
    if (lane < 0 || lane >= SEQ_LANES) return;
    LOCK(&s_lock);
    if (taking()) {
        bool ahead;
        uint32_t tick;
        int late, step = nearest_step(&ahead, &tick, &late);
        SeqPattern *p = &s_pats[s_cur];
        drum_put(p, step, lane, late);
        if (ahead) {
            s_skip_drums[step] |= (uint8_t)(1u << lane);
            s_skip_drums_at[step] = (s_skip_drums_at[step] & ~(15u << (4 * lane))) | (uint32_t)late << (4 * lane);
        }
    }
    UNLOCK(&s_lock);
}

void seq_record_shot(int pad) {
    if (pad < 0 || pad >= SHOT_PADS) return;
    LOCK(&s_lock);
    if (taking()) {
        bool ahead;
        uint32_t tick;
        int late, step = nearest_step(&ahead, &tick, &late);
        shot_put(&s_pats[s_cur], step, pad, late);
        if (ahead) s_skip_shots[step] |= (uint8_t)(1u << pad);
        s_shots_on = true;  // (it's yours, but stops with the music too)
    }
    UNLOCK(&s_lock);
}

void seq_record_synth(int part, const SeqNote *note) {
    if (!note || !note->count) return;
    LOCK(&s_lock);
    if (taking()) {
        bool ahead;
        uint32_t tick;
        int late, step = nearest_step(&ahead, &tick, &late);
        SeqPattern *p = &s_pats[s_cur];
        for (int i = 0; i < note->count; i++) {
            int idx = add_locked(p, part, step, note->notes[i], 1, (int)(SEQ_VEL_SYNTH * 255), late_flags(late, s_quant));
            if (idx < 0) continue;
            if (ahead && s_nskip < MAX_SKIPS) s_skip_notes[s_nskip++] = (Skip){(uint8_t)step, note->notes[i], (uint8_t)part, (uint8_t)late};
            if (s_nrec < MAX_REC_HELD)  // remember when it started, to set its length on release
                s_rec_held[s_nrec++] = (RecHeld){idx, note->notes[i], (uint8_t)part, tick + late / 16.0, (uint8_t)s_cur};
        }
    }
    UNLOCK(&s_lock);
}

void seq_record_release(int part, const SeqNote *note) {
    if (!note || !note->count) return;
    LOCK(&s_lock);
    const double now = heard_steps();  // (as the press was: what was heard)
    for (int k = 0; k < note->count; k++)
        for (int i = 0; i < s_nrec; i++) {
            if (s_rec_held[i].pitch != note->notes[k] || s_rec_held[i].part != part) continue;
            SeqPattern *p = &s_pats[s_rec_held[i].slot];
            int idx = s_rec_held[i].index;
            if (idx < p->count && p->notes[idx].pitch == s_rec_held[i].pitch) {
                int len = (int)(now - s_rec_held[i].start + 0.5);
                p->notes[idx].len = (uint8_t)(len < 1 ? 1 : len > SEQ_STEPS_MAX ? SEQ_STEPS_MAX : len);
            }
            s_rec_held[i] = s_rec_held[--s_nrec];
            break;
        }
    UNLOCK(&s_lock);
}

SeqStatus seq_status(void) {
    LOCK(&s_lock);
    SeqStatus st = {s_playing, s_recording, s_bpm, s_step, s_fired, s_cur, s_queued, s_song, s_swing, 0, all_muted(), s_muted, taped(),
                    arranging() && s_playing ? s_arr_row : -1, s_arr_rep, s_ends, {0}, 0};
    if (s_counting) st.count = s_clock.count ? s_clock.count : 4;
    for (int i = 0; i < SEQ_SLOTS; i++) {
        if (slot_used(i)) st.used |= (uint8_t)(1u << i);
        st.slot_bars[i] = (uint8_t)seq_bars(&s_pats[i]);
    }
    UNLOCK(&s_lock);
    return st;
}

void seq_snapshot(SeqPattern *out) {
    LOCK(&s_lock);
    *out = s_pats[s_cur];
    UNLOCK(&s_lock);
}

void seq_get_slot(int slot, SeqPattern *out) {
    if (slot < 0 || slot >= SEQ_SLOTS) return;
    LOCK(&s_lock);
    *out = s_pats[slot];
    UNLOCK(&s_lock);
}

void seq_put_slot(int slot, const SeqPattern *p) {
    if (slot < 0 || slot >= SEQ_SLOTS) return;
    LOCK(&s_lock);
    s_pats[slot] = *p;
    normalise_len(&s_pats[slot]);
    if (slot == s_cur) {
        s_nrec = 0;
        if (s_step >= seq_len(p)) s_step = seq_len(p) - 1;
    }
    UNLOCK(&s_lock);
}
