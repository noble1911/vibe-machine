// crewplay.c -- see crewplay.h.
//
// Each note is a voice, and a voice has every creature's own state. Time goes
// by SUB samples at a step: each creature in turn, in the order the wires run,
// reads what the ones before it just wrote. A wire that closes a loop reads
// what was written a step ago, softly clipped, so a loop can scream but never
// run away.

#include "crewplay.h"
#include "crewmorph.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#define SUB 16
#define NOTES 6                  // at once...
#define VOICES (NOTES + 2)       // ...and a couple fading out
#define BUS_GAIN 0.2f            // the strips' headroom (mixer.h's MIX_HEADROOM)...
#define CREW_LOUD 2.8f           // ...and how loud a synth is next to the other sounds
// Dotted quarter at 40 BPM and 48 kHz, plus modulation and interpolation.
// Signed fixed point keeps the full delay below the old 60k float budget.
#ifdef VM_CREW_HANDHELD
#define DELAY 56000  // dotted quarter at 40 BPM plus modulation, even for 48 kHz host checks
#define SMOOTH(x) ((x) * (2.0f - (x)))  // same time constant across twice the time
#define CUT_FRAMES 80
#define WIRE_RAMP 48
#else
#define DELAY 110000
#define SMOOTH(x) (x)
#define CUT_FRAMES 160
#define WIRE_RAMP 96
#endif
#define ECHO_SCALE 10000.0f
#define FAT_MAX 5
#define LONGEST 15               // seconds a note can ring on for after its key

typedef struct {
    float knob[CREW_KNOBS];      // following the real ones, so turning one doesn't crackle
    float out[SUB];
    float ctl;                   // what a MOVES one is at
    float phase[FAT_MAX];
    float y, z;                  // filters, slews
    float dt, mod;               // last step's, to slide from
    float gate;
    float level;                 // PUFF's
    int stage;                   // PUFF's: 0 up, 1 down to SUSTAIN, 2 let go, 3 done
    float held;                  // CRUNCH's sample-and-hold, WOBBLE's random one
    int count;
    uint32_t rng;
    int pos, written;            // ECHO's place in its memory, and how much of that is this note's
    float echo_peak;  // delayed return only, for the picture
    float lag;                   // ...and how far back it reads
    float was;                   // PUFF: what's setting it off, last step
    // Reuse coefficients while their inputs are unchanged. In particular,
    // the XY pad can sweep a filter without recalculating the envelope.
    bool valid, moving;
    float input;
    union {
        struct { float attack, decay, release; } puff;
        struct { float cut, k, nose, a1, a2, a3; } filter;
        float speed;
    } cache;
} Node;

typedef struct {
    bool on, held, cut;
    int wait, note, born;
    float vel, pitch, target;    // pitch: in semitones, sliding to target
    float fade;                  // the cut
    int quiet, age, let_go;      // frames: silent for, going for, since the key came up
    float loud;
    uint16_t needed, closed;
    bool retrace;
    Node n[CREW_MAX];
} Voice;

typedef struct {
    uint8_t from, port, to;
    bool sound, back;            // back: closes a loop
    float gain;
} Wire;

typedef struct {
    bool has, active;
    Crew c;
#ifdef VM_CREW_HANDHELD
    int32_t history[8];
    bool flush;
    int send, tap, direct;
    float send_gain, return_gain, speaker_level, width;
    Node delay;
    int tail;
#endif
    uint16_t fed, holds;         // holds: a sound that stays on after the key, as it goes to a PUFF
    uint8_t order[CREW_MAX];
    int count, echoes;
    uint16_t sources[CREW_MAX];  // direct inputs, including control wires
    Wire wire[CREW_WIRES];       // in order of `to`
    uint8_t first[CREW_MAX + 1];
    int8_t echo[CREW_MAX];       // which echo memory
    float pad[2], pad_now[2];    // pad is published by the UI, pad_now belongs to the audio thread
    float rate, bpm;
#ifdef VM_STUDIO_LIVE
    float dc;
#endif
#ifdef VM_GAP_LOG
    unsigned revision;
#endif
    float last, from;
    int ramp;  // smooth abrupt wiring changes on held notes
    Voice v[VOICES];
    uint8_t keys[16];            // ONE NOTE: the keys that are down, the newest last
    int nkeys;
    float last_pitch;
    int born;
} Part;

static Part s_part[CREW_PARTS];
static int16_t *s_echo[CREW_PARTS][CREW_ECHOES][VOICES];
static float s_bend, s_bpm = 120;
static volatile float s_loud[CREW_PARTS][CREW_MAX], s_at[CREW_PARTS][CREW_MAX];
static volatile bool s_playing[CREW_PARTS];

#ifdef VM_CREW_HANDHELD
static float s_width = 1, s_previous_width = 1;

bool crewplay_voiced(void) {
    for (int k = 0; k < CREW_PARTS; k++) {
        const Part *p = &s_part[k];
        if (!p->has || !p->active) continue;
        for (int i = 0; i < VOICES; i++)
            if (p->v[i].on && !p->v[i].cut) return true;
    }
    return false;
}

// Leave time for the UI before the DSP queue runs out. Fade extra FAT
// layers with hysteresis so the load saving doesn't undo itself.
// The 3DS can also trim stacked releases ahead of the usual
// safeguard (one released voice per 16 blocks under sustained pressure).
// Held notes and the shared echo return never get stolen here.
float crewplay_budget(float load) {
    static bool narrow;
    static int cooldown;
    s_previous_width = s_width;
    if (cooldown) --cooldown;
    if (load > 0.84f) narrow = true;
    if (load < 0.60f) narrow = false;
#ifdef VM_STUDIO_LIVE
    // Fast single notes can stack up as many voices as a chord. Start
    // clearing those tails before narrowing the sound of the held notes.
    const bool check_tails = load > 0.78f;
#else
    const bool check_tails = false;
#endif
    if (!narrow && s_width == 1 && !check_tails) return 1;
    Voice *old = NULL;
    int held = 0, released = 0;
    for (int k = 0; k < CREW_PARTS; k++) {
        Part *p = &s_part[k];
        if (!p->active || !p->has) continue;
        for (int i = 0; i < VOICES; i++) {
            Voice *v = &p->v[i];
            if (!v->on || v->cut) continue;
            if (v->held) ++held;
            else {
                ++released;
                if (!old || v->let_go > old->let_go) old = v;
            }
        }
    }
    if (!held && !old && load < 0.78f) narrow = false;
    if (narrow && s_width > 0) s_width = s_width > 0.125f ? s_width - 0.125f : 0;
    else if (!narrow && s_width < 1) s_width += 1.0f / 16;
    const bool stacked = check_tails && held + released > 3;
    if (held && old && !cooldown && (stacked || (load > 0.93f && s_width == 0))) {
        old->cut = true;
        // One 80-sample fade spans two half-rate blocks. Let it finish.
        cooldown = stacked ? 2 : 16;
#ifdef VM_GAP_LOG
        gap_crew_trimmed();
#endif
    }
#ifdef VM_GAP_LOG
    if (s_width < 1 && (held || old)) gap_crew_reduced();
#endif
    return s_width;
}
#endif

static bool ok(int part) { return part >= 0 && part < CREW_PARTS; }
static float clampf(float v, float lo, float hi) { return v < lo ? lo : v > hi ? hi : v; }
static float soft(float x) { return x / (1.0f + fabsf(x)); }

// ------------------------------------------------------------------- waves

static float wrap(float p) {
    if (p >= 0 && p < 2) return p < 1 ? p : p - 1;
    if (p < 0 && p >= -1) return p + 1;
    return p - floorf(p);
}
// Forward oscillators advance by less than one turn. Audio-rate pitch
// modulation can cross several turns in either direction and still uses wrap.
static inline float forward(float p) { return p >= 1.0f ? p - 1.0f : p; }
// sin(2 pi p), p 0..1: a polynomial, within 0.0002.
static float sine(float p) {
    float x = p < 0.25f ? p : p < 0.75f ? 0.5f - p : p - 1.0f;
    x *= 6.2831853f;
    const float q = x * x;
    return x * (1.0f + q * (-0.16666667f + q * (0.0083328f + q * -0.00019515f)));
}
// Rounds off the step in a saw or a square, so it doesn't whistle.
static float blep(float p, float d) {
    if (d <= 0) return 0;
    if (p < d) {
        p /= d;
        return p + p - p * p - 1.0f;
    }
    if (p > 1.0f - d) {
        p = (p - 1.0f) / d;
        return p * p + p + p + 1.0f;
    }
    return 0;
}
static float wave(int f, float p, float d) {
    d = fabsf(d);
    if (d > 0.45f) d = 0.45f;
    if (f == 0) return 2.0f * p - 1.0f - blep(p, d);
    if (f == 1) return (p < 0.5f ? 1.0f : -1.0f) + blep(p, d) - blep(forward(p + 0.5f), d);
    return 1.4f * sine(p);
}
static inline float bend_wave(float p, float c) {
    return 1.3f * sine(p < c ? 0.5f * p / c : 0.5f + 0.5f * (p - c) / (1.0f - c));
}
static float shape(int f, float p, float s) {
    s = clampf(s, 0, 1);
    if (f == 0) {  // BEND: the sine's middle pulled over to one side
        const float c = 0.5f * (1.0f - s * 0.95f);
        return bend_wave(p, c);
    }
    if (f == 1) return sine(wrap(0.25f * (1.0f + s * 6.0f) * sine(p) + 1.0f));  // FOLD: turned up, and folded back at the top
    const float r = p * (1.0f + s * 7.0f), e = p * p;                          // SYNC: a faster saw, started over each time
    return (1.0f - 2.0f * (r - (int)r)) * (1.0f - e * e);
}

static float noise(uint32_t *r) {
    *r = *r * 1664525u + 1013904223u;
    return (float)(int32_t)*r * (1.0f / 2147483648.0f);
}

#ifdef VM_CREW_HANDHELD
// A delay with a single unmodulated input and a single output to an
// unmodulated speaker can process the sum of the notes once. Leave all
// feedback routes, per-note modulation and intermediate echoes alone.
static int output_echo(Part *p) {
    for (int w = p->first[CREW_SPEAKER]; w < p->first[CREW_SPEAKER + 1]; w++)
        if (!p->wire[w].sound) return -1;
    for (int w = p->first[CREW_SPEAKER]; w < p->first[CREW_SPEAKER + 1]; w++) {
        const int i = p->wire[w].from;
        if (p->echo[i] < 0 || p->wire[w].back || p->first[i + 1] - p->first[i] != 1) continue;
        const Wire *input = &p->wire[p->first[i]];
        if (!input->sound || input->back) continue;
        int outputs = 0;
        for (int j = 0; j < p->c.wires; j++) outputs += p->wire[j].from == i;
        if (outputs != 1) continue;
        p->tap = input->from;
        p->send_gain = input->gain;
        p->return_gain = p->wire[w].gain;
        return i;
    }
    return -1;
}
#endif

// --------------------------------------------------------------- the wires

// Who goes after whom, which wires close a loop, what each carries.
static void plan(Part *p) {
    const Crew *c = &p->c;
    p->fed = crew_fed(c);
    uint16_t todo = 0;
    p->echoes = 0;
    for (int i = 0; i < CREW_MAX; i++) {
        p->echo[i] = -1;
        if (c->one[i].kind == CR_NONE) continue;
        todo |= (uint16_t)(1u << i);
        if (c->one[i].kind == CR_ECHO && p->echoes < CREW_ECHOES) p->echo[i] = (int8_t)p->echoes++;
    }
    p->count = 0;
    while (todo) {
        int next = -1, loop = -1;
        for (int i = 0; i < CREW_MAX && next < 0; i++) {
            if (!((todo >> i) & 1u)) continue;
            bool ready = true, some = crew_job(c->one[i].kind) == CREW_MAKES;
            for (int w = 0; w < c->wires; w++) {
                if (c->wire[w].to != i || c->wire[w].from == i) continue;
                if ((todo >> c->wire[w].from) & 1u) ready = false;
                else some = true;
            }
            if (ready) next = i;
            else if (i != CREW_SPEAKER && (loop < 0 || (some && crew_job(c->one[loop].kind) != CREW_MAKES))) loop = i;
        }
        if (next < 0) next = loop;  // everyone's waiting for someone: cut in where there's a sound
        if (next < 0) break;
        todo &= (uint16_t)~(1u << next);
        p->order[p->count++] = (uint8_t)next;
    }
    int place[CREW_MAX] = {0}, n = 0;
    for (int i = 0; i < p->count; i++) place[p->order[i]] = i;
    for (int to = 0; to < CREW_MAX; to++) {
        p->first[to] = (uint8_t)n;
        p->sources[to] = 0;
        for (int w = 0; w < c->wires; w++) {
            const CrewWire *x = &c->wire[w];
            if (x->to != to) continue;
            p->sources[to] |= (uint16_t)(1u << x->from);
            const bool sound = crew_carries_sound(c, p->fed, x->from);
            const int kind = c->one[to].kind, fk = c->one[x->from].kind;
            const float a = x->amount;
            float gain = a;
            if (sound)
                gain = kind == CR_WAVE ? a * a * 8.0f : crew_job(kind) == CREW_MAKES ? a * 2.0f : a * 1.5f;
            else if (kind == CR_WAVE)
                gain = a * a * 2.0f * (fk == CR_PUFF ? 2.0f : 1.0f);
            else if (kind == CR_FILTER)
                gain = a * 3.6f * (fk == CR_WOBBLE || fk == CR_PAD ? 1.0f : 1.5f);
            p->wire[n++] = (Wire){x->from, x->port, x->to, sound, place[x->from] >= place[to], gain};
        }
    }
    p->first[CREW_MAX] = (uint8_t)n;
    // What leads, as a sound, to a PUFF that has one: the PUFF ends the note.
    uint16_t holds = 0;
    for (int i = 0; i < CREW_MAX; i++)
        if (c->one[i].kind == CR_PUFF && ((p->fed >> i) & 1u)) holds |= (uint16_t)(1u << i);
    for (uint16_t was = 0; was != holds;) {
        was = holds;
        for (int w = 0; w < n; w++)
            if (p->wire[w].sound && ((holds >> p->wire[w].to) & 1u) && crew_job(c->one[p->wire[w].to].kind) != CREW_MAKES)
                holds |= (uint16_t)(1u << p->wire[w].from);
    }
    p->holds = holds;
#ifdef VM_CREW_HANDHELD
    p->send = output_echo(p);
    // A single dry feed (possibly in parallel with a shared echo)
    // needs no modulation ramp, summing buffer or feedback processing.
    p->direct = -1;
    for (int w = p->first[CREW_SPEAKER]; w < p->first[CREW_SPEAKER + 1]; w++) {
        const Wire *x = &p->wire[w];
        if (x->from == p->send) continue;
        if (p->direct >= 0 || !x->sound || x->back) {
            p->direct = -1;
            break;
        }
        p->direct = w;
    }
#endif
}

// Once a released PUFF has reached zero, its input cannot reach the
// speaker through it again. Walk backwards, keeping parallel dry paths,
// controls, feedback and delays AFTER the envelope alive. A new patch or
// a wiring edit always rebuilds this mask.
static void trace_release(const Part *p, Voice *v) {
    uint16_t todo = 1u << CREW_SPEAKER, seen = 0;
    while (todo) {
        const int i = __builtin_ctz((unsigned)todo);
        const uint16_t bit = (uint16_t)(1u << i);
        seen |= bit;
        todo &= ~bit;
        if (!(v->closed & bit)) todo |= p->sources[i] & ~seen;
    }
    v->needed = seen;
    v->retrace = false;
#ifdef VM_CREW_HANDHELD
    // Retire this note as soon as only closed envelopes and the shared
    // return are left. Another branch or an internal delay keeps it alive.
    unsigned terminal = v->closed | (1u << CREW_SPEAKER) | (1u << CREW_PAD);
    if (p->send >= 0) terminal |= 1u << p->send;
    if (!(seen & ~terminal)) v->on = false;
#endif
}

// ---------------------------------------------------------- one of them

static void begin(Node *n, const CrewOne *o, uint32_t seed) {
    memset(n, 0, sizeof(*n));
    memcpy(n->knob, o->knob, sizeof(n->knob));
    n->rng = seed * 2654435761u + 12345u;
    for (int k = 1; k < FAT_MAX; k++) n->phase[k] = 0.5f + 0.5f * noise(&n->rng);  // (a fat one's copies: anywhere)
    n->held = noise(&n->rng);
}

static void echo_process(Node *n, int16_t *m, const float *in, float *out, float t) {
    n->echo_peak = 0;
    if (!m) {
        memcpy(out, in, sizeof(n->out));  // unity bypass on allocation failure
        return;
    }
    t = clampf(t, SUB, DELAY - 4);
    if (n->lag == 0) n->lag = t;
    const float fb = n->knob[ECHO_REPEATS] * 0.94f, wet = 1.4f * n->knob[ECHO_MIX], dry = 1.0f - 0.5f * n->knob[ECHO_MIX];
    for (int i = 0; i < SUB; i++) {
        float e = 0;
        n->lag += (t - n->lag) * SMOOTH(0.0004f);  // (like a tape: the pitch slides as it gets there)
        if (n->lag + 2 < n->written) {
            float r = (float)n->pos - n->lag;
            if (r < 0) r += DELAY;
            // The ring position is nonnegative. Rounding can put it
            // exactly at DELAY, so wrap the index after interpolation's floor.
            const int base = (int)r, a = base < DELAY ? base : 0, b = a + 1 < DELAY ? a + 1 : 0;
            e = (m[a] + (m[b] - m[a]) * (r - base)) / ECHO_SCALE;
        }
        n->y += (e - n->y) * SMOOTH(0.5f);  // each one duller than the last
        m[n->pos] = (int16_t)(clampf(in[i] + n->y * fb, -3, 3) * ECHO_SCALE);
        if (++n->pos >= DELAY) n->pos = 0;
        if (n->written < DELAY) n->written++;
        out[i] = in[i] * dry + e * wet;
        if (fabsf(e * wet) > n->echo_peak) n->echo_peak = fabsf(e * wet);
    }
}

#ifdef VM_CREW_HANDHELD
// Keep the oscillator switch out of the voice-mixing loop on ARM11.
__attribute__((noinline))
#endif
static void run(Part *p, Voice *v, int vi, int slot, float rate) {
    const CrewOne *o = &p->c.one[slot];
    Node *n = &v->n[slot];
    const int kind = o->kind, job = (int)crew_job(kind);
    if (v->closed & (1u << slot)) {
        memset(n->out, 0, sizeof(n->out));
        n->ctl = 0;
        return;
    }
    if (n->moving) {
        n->moving = false;
        for (int k = 0; k < CREW_KNOBS; k++) {
            const float before = n->knob[k];
            n->knob[k] += (o->knob[k] - before) * SMOOTH(0.12f);
            if (n->knob[k] != before) n->moving = true;
        }
        if (n->moving) n->valid = false;
    }
    const bool refresh = !n->valid;
    n->valid = true;
#ifdef VM_CREW_HANDHELD
    if (slot == CREW_SPEAKER && p->direct >= 0 && n->mod == 0) {
        const Wire *x = &p->wire[p->direct];
        const float *src = v->n[x->from].out;
        for (int i = 0; i < SUB; i++) n->out[i] = src[i] * x->gain * n->knob[SPEAKER_LOUD];
        return;
    }
#endif

    // What comes in: the sounds, sample by sample, and the movements.
    float in[SUB] = {0}, mod = 0;
    bool any = false;
    for (int w = p->first[slot]; w < p->first[slot + 1]; w++) {
        const Wire *x = &p->wire[w];
#ifdef VM_CREW_HANDHELD
        if (x->from == p->send) continue;
#endif
        if (!x->sound) {
            const float val = x->from == CREW_PAD ? p->pad_now[x->port] : v->n[x->from].ctl;
            mod += x->gain * val;
            continue;
        }
        any = true;
        const float *src = v->n[x->from].out;
        const float g = x->gain;
        if (x->back) for (int i = 0; i < SUB; i++) in[i] += soft(src[i] * 1.5f) * g;
        else for (int i = 0; i < SUB; i++) in[i] += src[i] * g;
    }
    const float mod0 = n->mod, dmod = (mod - mod0) / SUB;
    n->mod = mod;
    float *out = n->out;
    const bool has = (p->fed >> slot) & 1u;

    // A sound stops with its key, unless a PUFF is seeing to that.
    float gate = 1;
    if (job == CREW_MAKES) {
        const float want = v->held || ((p->holds >> slot) & 1u) ? 1.0f : 0.0f;
        n->gate += (want - n->gate) * (want > n->gate ? SMOOTH(0.15f) : SMOOTH(0.02f));
        gate = n->gate;
    }

    switch (kind) {
        case CR_WAVE:
        case CR_SHAPER:
        case CR_MORPH: {
            const bool sh = kind != CR_WAVE;
            const float fat = n->knob[sh ? SHAPER_FAT : WAVE_FAT];
            const float semis = v->pitch + s_bend + crew_pitch_steps(o->knob[sh ? SHAPER_PITCH : WAVE_PITCH]) + (n->knob[sh ? SHAPER_TUNE : WAVE_TUNE] - 0.5f) * 2.0f +
                                (sh ? 0 : mod * 12.0f);
            const float dt = !refresh && semis == n->input ? n->dt :
                             clampf(440.0f * exp2f((semis - 69.0f) / 12.0f) / rate, 0, 0.45f);
            n->input = semis;
            if (n->dt == 0) n->dt = dt;
            const float dd = (dt - n->dt) / SUB;
            const int layers = fat < 0.02f ? 1 : fat < 0.5f || sh ? 3 : FAT_MAX;
            static const float kSpread[3][FAT_MAX] = {{0}, {0, -1, 1}, {0, -1, 1, -0.47f, 0.52f}};
            const float *sp = kSpread[layers >> 1];
#ifdef VM_CREW_HANDHELD
            const float width = p->width;
#else
            const float width = 1;
#endif
            const int copies = width == 0 ? 1 : layers;
            const float norm = 0.36f * gate / sqrtf(1 + (layers - 1) * width * width);
            const int16_t *pages = kind == CR_MORPH ? morph_level(o->flavour, (dt > n->dt ? dt : n->dt) * 1.02f) : NULL;
            memset(out, 0, sizeof(n->out));
            if (kind == CR_MORPH) n->ctl = mod;  // (how far it's swept, for its picture)
            if (kind == CR_MORPH && !pages) break;
            // A single set of sweep positions serves all unison copies.
            MorphPair pair[SUB];
            const bool fixed = !any && dmod == 0;
            if (pages) {
                for (int i = 0; i < (fixed ? 1 : SUB); i++)
                    pair[i] = morph_pair(pages, n->knob[MORPH_SWEEP] + mod0 + dmod * i + in[i]);
            }
            for (int k = 0; k < copies; k++) {
                const float vol = k ? norm * width : norm;
                const float det = 1.0f + sp[k] * (0.1f + fat) * 0.02f;
                float ph = n->phase[k], d0 = n->dt;
                if (!sh) {
                    for (int i = 0; i < SUB; i++) {
                        d0 += dd;
                        const float d = d0 * det * (1.0f + in[i]);
                        ph = any ? wrap(ph + d) : forward(ph + d);
                        out[i] += wave(o->flavour, ph, d) * vol;
                    }
                } else if (pages) {
                    for (int i = 0; i < SUB; i++) {
                        d0 += dd;
                        ph = forward(ph + d0 * det);
                        out[i] += morph_sample(pair[fixed ? 0 : i], ph) * vol;
                    }
#ifdef VM_CREW_HANDHELD
                } else if (o->flavour == 0) {
                    // BEND uses one pivot for both oversamples, even when
                    // the XY pad or a second oscillator sweeps it at audio rate.
                    for (int i = 0; i < SUB; i++) {
                        d0 += dd;
                        const float d = d0 * det, s = n->knob[SHAPER_SHAPE] + mod0 + dmod * i + in[i];
                        const float c = 0.5f * (1.0f - clampf(s, 0, 1) * 0.95f);
                        const float a = bend_wave(forward(ph + d * 0.5f), c);
                        ph = forward(ph + d);
                        out[i] += 0.5f * (a + bend_wave(ph, c)) * vol;
                    }
#endif
                } else {  // (twice a sample: the sharper shapes whistle less)
                    for (int i = 0; i < SUB; i++) {
                        d0 += dd;
                        const float d = d0 * det, s = n->knob[SHAPER_SHAPE] + mod0 + dmod * i + in[i];
                        const float a = shape(o->flavour, forward(ph + d * 0.5f), s);
                        ph = forward(ph + d);
                        out[i] += 0.5f * (a + shape(o->flavour, ph, s)) * vol;
                    }
                }
                n->phase[k] = ph;
            }
            n->dt = dt;
            break;
        }
        case CR_NOISE:
            for (int i = 0; i < SUB; i++) {
                float x = noise(&n->rng);
                if (o->flavour) n->y += (x - n->y) * SMOOTH(0.03f), x = n->y * 5.0f;
                out[i] = 0.5f * x * gate * clampf(n->knob[0] + mod0 + dmod * i + in[i], 0, 1.5f);
            }
            break;
        case CR_FILTER: {
            const float oct = mod + n->knob[FILTER_FOLLOW] * (v->pitch - 60.0f) / 12.0f;
            if (refresh) {
                n->cache.filter.cut = crew_cut_hz(n->knob[FILTER_CUT]);
                n->cache.filter.k = 1.0f / (0.6f * powf(30.0f, n->knob[FILTER_SHARP]));
                n->cache.filter.nose = 2.3f * sqrtf(n->cache.filter.k);
            }
            const float k = n->cache.filter.k, nose = n->cache.filter.nose;
            if (refresh || oct != n->input) {
                n->input = oct;
                const float fc = clampf(n->cache.filter.cut * exp2f(clampf(oct, -8, 8)), 20, rate * 0.42f);
                const float g = tanf(3.14159265f * fc / rate);
                n->cache.filter.a1 = 1.0f / (1.0f + g * (g + k));
                n->cache.filter.a2 = g * n->cache.filter.a1;
                n->cache.filter.a3 = g * n->cache.filter.a2;
            }
            const float a1 = n->cache.filter.a1, a2 = n->cache.filter.a2, a3 = n->cache.filter.a3;
            float y = n->y, z = n->z;
            for (int i = 0; i < SUB; i++) {
                const float x = in[i] + 1e-12f, v3 = x - z, v1 = a1 * y + a2 * v3, v2 = z + a2 * y + a3 * v3;
                y = clampf(2.0f * v1 - y, -6, 6);
                z = clampf(2.0f * v2 - z, -6, 6);
                out[i] = o->flavour == 0 ? v2 : o->flavour == 1 ? v1 * nose : x - k * v1 - v2;
            }
            n->y = y;
            n->z = z;
            break;
        }
        case CR_CRUNCH: {
            const float how = n->knob[CRUNCH_HOW], mix = n->knob[CRUNCH_MIX];
            const int hold = 1 + (int)(how * how * 14);
            for (int i = 0; i < SUB; i++) {
                const float d = clampf(how * how + mod0 + dmod * i, 0, 2);
                float y;
                if (o->flavour == 0) y = 0.4f * sine(wrap(in[i] * (0.35f + d * 2.6f) + 1.0f));
                else if (o->flavour == 2) y = 0.4f * soft(in[i] * (1.5f + d * 40.0f)) * 1.5f;
                else {
                    if (--n->count <= 0) {
                        const float steps = 2.5f + 12.0f * (1 - how) * (1 - how);
                        n->count = hold;
                        n->held = (floorf(in[i] * (1.0f + d) * steps) + 0.5f) / steps * (fabsf(in[i]) > 0.002f);
                    }
                    y = n->held * 0.8f;
                }
                out[i] = in[i] + (y - in[i]) * mix;
            }
            break;
        }
        case CR_ECHO: {
            int16_t *m = p->echo[slot] >= 0 ? s_echo[p - s_part][p->echo[slot]][vi] : NULL;
            if (refresh) n->cache.speed = o->lock ? crew_lock_beats(CR_ECHO, o->knob[ECHO_TIME], NULL) * 60.0f / s_bpm :
                                                    crew_echo_secs(n->knob[ECHO_TIME]);
            float t = (n->cache.speed + mod * 0.02f) * rate;
            echo_process(n, m, in, out, t);
            break;
        }
        case CR_WOBBLE: {
            if (refresh) n->cache.speed = o->lock ? s_bpm / 60.0f / crew_lock_beats(CR_WOBBLE, o->knob[0], NULL) :
                                                    crew_wobble_hz(n->knob[0]);
            if (refresh || mod != mod0) n->dt = clampf(n->cache.speed * exp2f(clampf(mod * 3.0f, -5, 5)), 0.01f, 200) / rate;
            const float fade = n->knob[WOBBLE_FADE] < 0.02f ? 1.0f : fminf(1.0f, (float)v->age / rate / (3.0f * n->knob[WOBBLE_FADE] * n->knob[WOBBLE_FADE] + 0.01f));
            const float d = n->dt;
            for (int i = 0; i < SUB; i++) {
                float ph = n->phase[0] + d;
                if (ph >= 1) ph -= 1, n->held = noise(&n->rng);
                n->phase[0] = ph;
                const float x = o->flavour == 0 ? sine(ph) : o->flavour == 1 ? (ph < 0.5f ? 1.0f : -1.0f) : o->flavour == 2 ? 1.0f - 2.0f * ph : n->held;
                n->y += (x - n->y) * (o->flavour ? SMOOTH(0.03f) : 1.0f);
                out[i] = has ? in[i] * (1.0f - fade * (0.5f - 0.5f * n->y)) : n->y * fade;
            }
            n->ctl = n->y * fade;
            break;
        }
        case CR_PUFF: {
            if (mod > 0.3f && n->was <= 0.3f && v->age > 0) n->stage = 0;  // set off (again)
            n->was = mod;
            if (!v->held && n->stage < 2) n->stage = 2;
            if (refresh) {
                n->cache.puff.attack = 1.0f / (crew_puff_secs(n->knob[PUFF_ATTACK]) * rate);
                n->cache.puff.decay = 1.0f - expf(-4.0f / (crew_puff_secs(n->knob[PUFF_DECAY]) * rate));
                n->cache.puff.release = 1.0f - expf(-4.0f / (crew_puff_secs(n->knob[PUFF_RELEASE]) * rate));
            }
            const float up = n->cache.puff.attack, sus = n->knob[PUFF_SUSTAIN];
            const float down = n->cache.puff.decay, gone = n->cache.puff.release;
            for (int i = 0; i < SUB; i++) {
                if (n->stage == 0) {
                    n->level += up;
                    if (n->level >= 1) n->level = 1, n->stage = 1;
                } else if (n->stage == 1) {
                    n->level += (sus - n->level) * down;
                } else {
                    n->level -= n->level * gone;
                    if (n->level < 0.0005f) n->level = 0, n->stage = 3;
                }
                out[i] = has ? in[i] * n->level : n->level;
            }
            n->ctl = n->level;
            if (!v->held && n->stage == 3) {
                v->closed |= (uint16_t)(1u << slot);
                v->retrace = true;
            }
            break;
        }
        case CR_STEPPER: {
            if (refresh) n->cache.speed = o->lock ? s_bpm / 60.0f / crew_lock_beats(CR_STEPPER, o->knob[0], NULL) :
                                                    crew_step_hz(n->knob[0]);
            if (refresh || mod != mod0) n->dt = clampf(n->cache.speed * exp2f(clampf(mod * 3.0f, -5, 5)), 0.01f, 300) / rate;
            const float d = n->dt;
            for (int i = 0; i < SUB; i++) {
                const int s = (int)n->phase[0] % CREW_STEPS;
                float x = o->step[s] / 255.0f;
                if (o->flavour) x += (o->step[(s + 1) % CREW_STEPS] / 255.0f - x) * (n->phase[0] - s);
                n->y += (x - n->y) * SMOOTH(0.02f);
                out[i] = has ? in[i] * n->y : n->y;
                n->phase[0] += d;
                if (n->phase[0] >= CREW_STEPS) n->phase[0] -= CREW_STEPS;
            }
            n->ctl = n->y;
            break;
        }
        case CR_SPEAKER:
            for (int i = 0; i < SUB; i++) out[i] = any ? in[i] * n->knob[SPEAKER_LOUD] * clampf(1.0f + mod0 + dmod * i, 0, 2) : 0;
            break;
        default: memset(out, 0, sizeof(n->out)); break;
    }
}

// --------------------------------------------------------------- the notes

static void start(Part *p, Voice *v, int note, float vel, int wait) {
    const bool glide = p->c.one[CREW_SPEAKER].knob[SPEAKER_GLIDE] > 0.02f && p->last_pitch > 0;
    v->on = v->held = true;
    v->cut = false;
    v->wait = wait;
    v->note = note;
    p->active = true;
    v->born = ++p->born;
    v->vel = vel;
    v->target = (float)note;
    v->pitch = glide ? p->last_pitch : v->target;
    v->fade = 1;
    v->quiet = v->age = v->let_go = 0;
    v->loud = 0;
    v->needed = UINT16_MAX;
    v->closed = 0;
    v->retrace = false;
    for (int i = 0; i < CREW_MAX; i++) begin(&v->n[i], &p->c.one[i], (uint32_t)(v->born * 31 + i));
    p->last_pitch = v->target;
}

static Voice *spare(Part *p) {
    Voice *oldest = NULL, *to = NULL;
    int going = 0;
    for (int i = 0; i < VOICES; i++) {
        Voice *v = &p->v[i];
        if (!v->on) {
            if (!to) to = v;
            continue;
        }
        if (v->cut) continue;
        going++;
        // (one that's been let go before one that's held)
        if (!oldest || (oldest->held && !v->held) || (oldest->held == v->held && v->born < oldest->born)) oldest = v;
    }
    if (going >= NOTES && oldest) oldest->cut = true;
    if (to) return to;
    for (int i = 0; i < VOICES; i++)  // full: one that's on its way out
        if (p->v[i].cut && (!to || p->v[i].fade < to->fade)) to = &p->v[i];
    return to;
}

void crewplay_on(int part, int note, float vel, int wait) {
    if (!ok(part) || !s_part[part].has) return;
    Part *p = &s_part[part];
    if (p->c.one[CREW_SPEAKER].flavour == 1) {  // ONE NOTE: the one that's playing moves to it
        for (int i = 0; i < p->nkeys; i++)
            if (p->keys[i] == note) memmove(&p->keys[i], &p->keys[i + 1], (size_t)(p->nkeys - i - 1)), p->nkeys--, i--;
        if (p->nkeys == (int)sizeof(p->keys)) memmove(p->keys, p->keys + 1, (size_t)--p->nkeys);
        p->keys[p->nkeys++] = (uint8_t)note;
        Voice *now = NULL;
        for (int i = 0; i < VOICES; i++) {
            Voice *v = &p->v[i];
            if (!v->on || v->cut) continue;
            if (v->held && !now) now = v;
            else v->cut = true;
        }
        if (now) {
            now->note = note;
            now->target = p->last_pitch = (float)note;
            now->vel = vel;
            return;
        }
    } else {
        for (int i = 0; i < VOICES; i++)  // the same key again: it starts over
            if (p->v[i].on && p->v[i].note == note) p->v[i].held ? (void)(p->v[i].cut = true) : (void)0;
    }
    Voice *v = spare(p);
    if (v) start(p, v, note, vel, wait);
}

void crewplay_off(int part, int note) {
    if (!ok(part)) return;
    Part *p = &s_part[part];
    for (int i = 0; i < p->nkeys; i++)
        if (p->keys[i] == note) memmove(&p->keys[i], &p->keys[i + 1], (size_t)(p->nkeys - i - 1)), p->nkeys--, i--;
    const bool one = p->c.one[CREW_SPEAKER].flavour == 1;
    for (int i = 0; i < VOICES; i++) {
        Voice *v = &p->v[i];
        if (!v->on || !v->held || v->cut || v->note != note) continue;
        if (one && p->nkeys > 0) {  // back to the key before it, still down
            v->note = p->keys[p->nkeys - 1];
            v->target = p->last_pitch = (float)v->note;
        } else {
            v->held = false;
        }
    }
}

// ---------------------------------------------------------------- from outside

bool crewplay_prepare(int part, const Crew *c) {
    if (!ok(part) || !c) return false;
    int n = 0;
    bool got = true;
    for (int i = 0; i < CREW_MAX; i++) n += c->one[i].kind == CR_ECHO;
    for (int i = 0; i < CREW_MAX; i++)
        if (c->one[i].kind == CR_MORPH) got = morph_prepare() && got;
    for (int e = 0; e < n && e < CREW_ECHOES; e++)
        for (int v = 0; v < VOICES; v++)
            if (!s_echo[part][e][v]) got = (s_echo[part][e][v] = calloc(DELAY, sizeof(int16_t))) != NULL && got;
    return got;
}

void crewplay_set(int part, const Crew *c) {
    if (!ok(part)) return;
    Part *p = &s_part[part];
    if (!c || crew_empty(c)) {
        p->has = false;
#ifdef VM_CREW_HANDHELD
        p->tail = 0;
#endif
        p->nkeys = 0;
        for (int i = 0; i < VOICES; i++) p->v[i].cut = true;
        return;
    }
    const bool one = c->one[CREW_SPEAKER].flavour == 1, was_one = p->has && p->c.one[CREW_SPEAKER].flavour == 1;
    int8_t echo[CREW_MAX];
    memcpy(echo, p->echo, sizeof(echo));
    uint8_t kind[CREW_MAX];
    for (int i = 0; i < CREW_MAX; i++) kind[i] = p->has ? p->c.one[i].kind : CR_NONE;
    bool changed = p->c.wires != c->wires;
    for (int i = 0; !changed && i < c->wires; i++)
        changed = p->c.wire[i].from != c->wire[i].from || p->c.wire[i].to != c->wire[i].to ||
                  p->c.wire[i].port != c->wire[i].port;
    for (int i = 0; !changed && i < CREW_MAX; i++)
        changed = kind[i] != c->one[i].kind || p->c.one[i].flavour != c->one[i].flavour;
    if (changed && p->active && p->has) {
        p->from = p->last;
        p->ramp = WIRE_RAMP;
    }
    p->c = *c;
#ifdef VM_GAP_LOG
    ++p->revision;
#endif
#ifdef VM_CREW_HANDHELD
    const int old_send = p->has ? p->send : -1;
#endif
    plan(p);
#ifdef VM_CREW_HANDHELD
    if (changed || old_send != p->send) {
        p->tail = 0;
        p->speaker_level = c->one[CREW_SPEAKER].knob[SPEAKER_LOUD];
        if (p->send >= 0) begin(&p->delay, &c->one[p->send], 0);
    }
#endif
    p->has = true;
    if (one != was_one) p->nkeys = 0;
    for (int j = 0; j < VOICES; j++) {
        Voice *v = &p->v[j];
        if (!v->on) continue;
        v->needed = UINT16_MAX;
        v->closed = 0;
        v->retrace = false;
        for (int i = 0; i < CREW_MAX; i++) {
            v->n[i].valid = false;
            v->n[i].moving = true;
        }
    }
    for (int i = 0; i < CREW_MAX; i++) {  // whoever's new in a slot starts afresh, in the notes going on too
        bool reset = kind[i] != c->one[i].kind || echo[i] != p->echo[i];
#ifdef VM_CREW_HANDHELD
        if (i == old_send && p->send != old_send) reset = true;
#endif
        if (!reset) continue;
        for (int v = 0; v < VOICES; v++)
            if (p->v[v].on) begin(&p->v[v].n[i], &c->one[i], (uint32_t)(p->v[v].born * 31 + i));
    }
}

bool crewplay_has(int part) { return ok(part) && s_part[part].has; }

void crewplay_pad(int part, int way, float v) {
    if (!ok(part) || (way != 0 && way != 1)) return;
    float value = clampf(v, 0, 1) * 2.0f - 1.0f;
    __atomic_store(&s_part[part].pad[way], &value, __ATOMIC_RELAXED);
}
void crewplay_bend(float semitones) { s_bend = semitones; }
void crewplay_tempo(float bpm) { s_bpm = clampf(bpm, 20, 400); }

static bool mix_nodes(int part, int32_t *bus, int len, int channels, int rate) {
    if (!ok(part)) return false;
    Part *p = &s_part[part];
    // The pad has independent, smoothed axes. Sample their latest targets
    // once per block without parking the audio thread for every stylus move.
    float pad[2];
    for (int i = 0; i < 2; ++i) __atomic_load(&p->pad[i], &pad[i], __ATOMIC_RELAXED);
    if (!p->active) {
        p->ramp = 0;
        memcpy(p->pad_now, pad, sizeof(pad));
        return false;
    }
    const float sr = (float)rate, g = BUS_GAIN * CREW_LOUD * 8388608.0f;
    if (p->rate != sr || p->bpm != s_bpm) {
        p->rate = sr;
        p->bpm = s_bpm;
        for (int j = 0; j < VOICES; j++)
            for (int k = 0; k < CREW_MAX; k++) p->v[j].n[k].valid = false;
    }
    const float glide = p->c.one[CREW_SPEAKER].knob[SPEAKER_GLIDE];
    const float slide = glide < 0.02f ? 1.0f : 1.0f - expf(-(float)SUB / (sr * (0.004f + 0.25f * glide * glide)));
#ifdef VM_CREW_HANDHELD
    const int send = p->send;
    const bool echo = p->echoes > (send >= 0);
    float send_time = 0;
    if (send >= 0) {
        const CrewOne *o = &p->c.one[send];
        send_time = (o->lock ? crew_lock_beats(CR_ECHO, o->knob[ECHO_TIME], NULL) * 60.0f / s_bpm :
                              crew_echo_secs(o->knob[ECHO_TIME])) * sr;
    }
#else
    const bool echo = p->echoes > 0;
#endif
    float sum[SUB], loud[CREW_MAX] = {0}, returns[CREW_MAX] = {0};
    const Voice *newest = NULL;
    bool any = false;
#ifdef VM_GAP_LOG
    unsigned voices = 0, held = 0;
#endif
    for (int i = 0; i < VOICES; i++) {
        Voice *v = &p->v[i];
        if (v->on && v->wait > 0) continue;
#ifdef VM_GAP_LOG
        if (v->on) {
            ++voices;
            if (v->held && !v->cut) ++held;
        }
#endif
        if (v->on && !v->cut && (!newest || v->born > newest->born)) newest = v;
    }
#ifdef VM_GAP_LOG
    if (voices || p->has) gap_note_crew(part, &p->c, p->revision, voices, held, pad);
#endif
    for (int at = 0; at + SUB <= len; at += SUB) {
        bool here = false;
#ifdef VM_CREW_HANDHELD
        float input[SUB] = {0};
        p->width = s_previous_width + (s_width - s_previous_width) * ((float)(at + SUB) / len);
#endif
        memset(sum, 0, sizeof(sum));
        for (int w = 0; w < 2; w++) p->pad_now[w] += (pad[w] - p->pad_now[w]) * SMOOTH(0.03f);
        for (int i = 0; i < VOICES; i++) {
            Voice *v = &p->v[i];
            if (!v->on || v->wait > 0) continue;
            if (v->retrace) trace_release(p, v);
            if (!v->on) continue;
            here = true;
            v->pitch += (v->target - v->pitch) * slide;
            for (int j = 0; j < p->count; j++) {
                const int k = p->order[j];
#ifdef VM_CREW_HANDHELD
                if (k == send) continue;
#endif
                if (k != CREW_PAD && (v->needed & (1u << k))) run(p, v, i, k, sr);
            }
            const float *out = v->n[CREW_SPEAKER].out;
            float peak = 0;
#ifdef VM_CREW_HANDHELD
            // Only releases need a silence check. A held note has no fade.
            if (v->held && !v->cut) {
                for (int k = 0; k < SUB; k++) sum[k] += out[k] * v->vel;
                if (send >= 0) {
                    const float *tap = v->n[p->tap].out;
                    for (int k = 0; k < SUB; k++) input[k] += tap[k] * p->send_gain * v->vel;
                }
            } else
#endif
            for (int k = 0; k < SUB; k++) {
                if (v->cut) v->fade = fmaxf(0, v->fade - 1.0f / CUT_FRAMES);
                sum[k] += out[k] * v->vel * v->fade;
#ifdef VM_CREW_HANDHELD
                if (send >= 0) {
                    const float tap = v->n[p->tap].out[k] * p->send_gain;
                    input[k] += tap * v->vel * v->fade;
                    if (fabsf(tap) > peak) peak = fabsf(tap);
                }
#endif
                if (fabsf(out[k]) > peak) peak = fabsf(out[k]);
            }
            v->age += SUB;
            v->let_go = v->held ? 0 : v->let_go + SUB;
            if (v->let_go > rate * LONGEST) v->cut = true;  // (a loop that won't end)
            v->quiet = v->held || peak > 0.0004f ? 0 : v->quiet + SUB;
            // Over: silent, for longer than an echo can take to come back.
            if ((v->cut && v->fade <= 0) || v->quiet > (echo ? DELAY : rate / 10)) v->on = false;
            // Sample each sounding voice, including tails of earlier notes.
            for (int j = 0; j < p->count; j++) {
                const int k = p->order[j];
                if (!(v->needed & (1u << k))) continue;
                const float a = fabsf(v->n[k].out[SUB - 1]) * v->fade;
                if (a > loud[k]) loud[k] = a;
                if (v->n[k].echo_peak > returns[k]) returns[k] = v->n[k].echo_peak;
            }
        }
#ifdef VM_CREW_HANDHELD
        if (send >= 0 && (here || p->tail > 0)) {
            Node *n = &p->delay;
            for (int k = 0; k < CREW_KNOBS; k++)
                n->knob[k] += (p->c.one[send].knob[k] - n->knob[k]) * SMOOTH(0.12f);
            echo_process(n, s_echo[part][p->echo[send]][0], input, n->out, send_time);
            p->speaker_level += (p->c.one[CREW_SPEAKER].knob[SPEAKER_LOUD] - p->speaker_level) * SMOOTH(0.12f);
            const float gain = p->return_gain * p->speaker_level;
            for (int k = 0; k < SUB; k++) sum[k] += n->out[k] * gain;
            if (n->echo_peak > returns[send]) returns[send] = n->echo_peak;
            if (n->echo_peak > loud[send]) loud[send] = n->echo_peak;
            if (here && p->has) p->tail = rate * LONGEST;
            else {
                p->tail -= SUB;
                if (n->echo_peak > 0.0004f) n->count = 0;
                else n->count += SUB;
                if (n->count > (int)n->lag + SUB || p->tail <= 0) {
                    p->tail = 0;
                    n->written = n->count = 0;
                    n->y = 0;
                }
            }
            if (here) n->count = 0;
            here = true;
        }
#endif
#ifdef VM_STUDIO_LIVE
        // Finish the filter's decay even if a voice was stolen or the
        // patch was removed. A later note must start with a clean state.
        if (!here && fabsf(p->dc) < 0.000001f) {
            p->dc = 0;
            break;
        }
#else
        if (!here) break;
#endif
        any = true;
        for (int k = 0; k < SUB; k++) {
            float x = sum[k];
#ifdef VM_STUDIO_LIVE
            // BEND can spend most of a cycle below zero. Stacked voices
            // and their echoes then drive the limiter with a DC offset.
            // Remove it once per part, outside the graph and before any
            // output saturation. ~10 Hz at the 3DS synth rate of 12,273 Hz.
            p->dc += 0.005f * (x - p->dc);
            x -= p->dc;
#endif
            const float a = fabsf(x);
            if (a > 0.6f) x = (x < 0 ? -1.0f : 1.0f) * (0.6f + 0.6f * soft((a - 0.6f) / 0.6f));  // never past 1.2: the rest of the mix has to live with it
            if (p->ramp > 0) {
                x += (p->from - x) * (p->ramp / WIRE_RAMP);
                p->ramp--;
            }
            p->last = x;
            const int32_t y = (int32_t)(x * g);
            for (int c = 0; c < channels; c++) bus[c * len + at + k] += y;
        }
    }
    for (int i = 0; i < VOICES; i++)
        if (p->v[i].on && p->v[i].wait > 0) p->v[i].wait--;
    for (int k = 0; k < CREW_MAX; k++) {
        s_loud[part][k] = loud[k];
        // Read the DSP state without feeding display values into modulation.
        const Node *n = newest ? &newest->n[k] : NULL;
        const int kind = p->c.one[k].kind;
        float position = n ? n->ctl : 0;
        if (kind == CR_ECHO) position = fminf(1, returns[k] * 5);
        if (n && kind == CR_STEPPER) position = n->phase[0];
        if (n && kind == CR_FILTER) {
            // crew_cut_hz spans eight octaves. Report the offset from the dial.
            const float oct = n->mod + n->knob[FILTER_FOLLOW] * (newest->pitch - 60) / 12;
            position = n->knob[FILTER_CUT] - p->c.one[k].knob[FILTER_CUT] + oct / 8;
        }
        s_at[part][k] = position;
    }
    // Keep one final silent pass to clear the meters after the tail.
    p->active = any;
    for (int i = 0; !p->active && i < VOICES; i++) p->active = p->v[i].on;
    s_playing[part] = newest && newest->on;
    return any;
}

bool crewplay_mix(int part, int32_t *bus, int len, int channels, int rate) {
#ifdef VM_CREW_HANDHELD
    // Only the custom instrument is rendered at half rate. Reconstruct
    // the missing midpoints with a symmetric eight-tap half-band filter
    // before adding it to the normal full-rate strip. Keep seven samples
    // across block boundaries. The coefficients sum to 128 at DC.
    if (!ok(part) || len <= 0 || len > 128 || len % (2 * SUB)) return false;
    const int half = len / 2;
    Part *p = &s_part[part];
    int32_t mono[8 + 64] = {0};
    const bool active = mix_nodes(part, mono + 8, half, 1, rate / 2);
    if (!active && !p->flush) return false;
    p->flush = active;
    memcpy(mono, p->history, sizeof(p->history));
    for (int i = 0; i < half; i++) {
        const int32_t *x = mono + i + 1;
        const int32_t mid = (79 * (x[3] + x[4]) - 21 * (x[2] + x[5])
                           + 8 * (x[1] + x[6]) - 2 * (x[0] + x[7])) >> 7;
        for (int ch = 0; ch < channels; ch++) {
            bus[ch * len + 2 * i] += x[3];
            bus[ch * len + 2 * i + 1] += mid;
        }
    }
    memcpy(p->history, mono + half, sizeof(p->history));
    return true;
#else
    return mix_nodes(part, bus, len, channels, rate);
#endif
}

void crewplay_watch(int part, CrewWatch *w) {
    memset(w, 0, sizeof(*w));
    if (!ok(part)) return;
    w->playing = s_playing[part];
    for (int k = 0; k < CREW_MAX; k++) {
        w->loud[k] = fminf(1, s_loud[part][k] * 1.6f);
        w->at[k] = s_at[part][k];
    }
}
