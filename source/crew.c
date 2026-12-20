// crew.c -- see crew.h. (The ready-made ones are in crewstock.c.)

#include "crew.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#include "rng.h"
#include "storage.h"  // storage_write_file: a synth is never half-written

// --------------------------------------------------------------- the kinds

typedef struct {
    const char *name;
    CrewJob job;
    const char *flavour[4];
    const char *knob[CREW_KNOBS];
    float start[CREW_KNOBS];
    bool lock;
} Kind;

static const Kind kKind[CR_KINDS] = {
    [CR_NONE] = {"", CREW_CHANGES, {0}, {0}, {0}, false},
    [CR_SPEAKER] = {"SPEAKER", CREW_HEARS, {"CHORDS", "ONE NOTE"}, {"LOUD", "GLIDE"}, {0.6f, 0}, false},
    [CR_PAD] = {"PAD", CREW_MOVES, {0}, {0}, {0}, false},
    [CR_WAVE] = {"WAVE", CREW_MAKES, {"SAW", "SQUARE", "SMOOTH"}, {"PITCH", "TUNE", "FAT"}, {0.5f, 0.5f, 0}, false},
    [CR_NOISE] = {"NOISE", CREW_MAKES, {"HISS", "RUMBLE"}, {"LOUD"}, {0.5f}, false},
    [CR_SHAPER] = {"SHAPER", CREW_MAKES, {"BEND", "FOLD", "SYNC"}, {"SHAPE", "PITCH", "TUNE", "FAT"}, {0.5f, 0.5f, 0.5f, 0}, false},
    [CR_FILTER] = {"FILTER", CREW_CHANGES, {"DARK", "NOSE", "THIN"}, {"CUTOFF", "SHARP", "FOLLOW"}, {0.5f, 0.45f, 0.3f}, false},
    [CR_CRUNCH] = {"CRUNCH", CREW_CHANGES, {"FOLD", "CRUSH", "FUZZ"}, {"CRUNCH", "MIX"}, {0.5f, 1}, false},
    [CR_ECHO] = {"ECHO", CREW_CHANGES, {0}, {"TIME", "REPEATS", "MIX"}, {0.5f, 0.5f, 0.5f}, true},
    [CR_WOBBLE] = {"WOBBLE", CREW_MOVES, {"SMOOTH", "SQUARE", "SAW", "RANDOM"}, {"SPEED", "FADE IN"}, {0.6f, 0}, true},
    [CR_PUFF] = {"PUFF", CREW_MOVES, {0}, {"DECAY", "ATTACK", "SUSTAIN", "RELEASE"}, {0.5f, 0.1f, 0, 0.35f}, false},
    [CR_STEPPER] = {"STEPPER", CREW_MOVES, {"HOPS", "SLIDES"}, {"SPEED"}, {0.5f}, true},
    [CR_MORPH] = {"MORPH", CREW_MAKES, {"VOICE", "GLASS", "GROWL", "ORGAN"}, {"SWEEP", "PITCH", "TUNE", "FAT"}, {0.4f, 0.5f, 0.5f, 0}, false},
};
static const Kind *kind_of(int k) { return &kKind[k > 0 && k < CR_KINDS ? k : CR_NONE]; }

CrewJob crew_job(int kind) { return kind_of(kind)->job; }
const char *crew_kind_name(int kind) { return kind_of(kind)->name; }
int crew_flavours(int kind) {
    int n = 0;
    while (n < 4 && kind_of(kind)->flavour[n]) n++;
    return n;
}
const char *crew_flavour_name(int kind, int f) { return f >= 0 && f < crew_flavours(kind) ? kind_of(kind)->flavour[f] : ""; }
int crew_knobs(int kind) {
    int n = 0;
    while (n < CREW_KNOBS && kind_of(kind)->knob[n]) n++;
    return n;
}
const char *crew_knob_name(int kind, int k) { return k >= 0 && k < crew_knobs(kind) ? kind_of(kind)->knob[k] : ""; }
bool crew_can_lock(int kind) { return kind_of(kind)->lock; }

static int notch(float v, int n) {  // which of n places the knob is at
    const int i = (int)(v * (n - 1) + 0.5f);
    return i < 0 ? 0 : i >= n ? n - 1 : i;
}

int crew_pitch_steps(float v) {
    static const int8_t kStep[9] = {-36, -24, -12, -5, 0, 7, 12, 19, 24};
    return kStep[notch(v, 9)];
}
float crew_cut_hz(float v) { return 60.0f * exp2f(v * 8.0f); }       // 60 Hz .. 15 kHz
float crew_puff_secs(float v) { return 0.002f * powf(2000.0f, v); }  // 2 ms .. 4 s
float crew_echo_secs(float v) { return 0.02f + 0.78f * v * v; }
float crew_wobble_hz(float v) { return 0.1f * powf(250.0f, v); }     // .. 25 Hz
float crew_step_hz(float v) { return powf(30.0f, v); }

typedef struct {
    float beats;
    const char *name;
} Beat;
float crew_lock_beats(int kind, float v, const char **name) {
    static const Beat kTurn[9] = {{8, "2 BARS"}, {4, "1 BAR"}, {2, "1/2"}, {1, "1/4"}, {0.75f, "1/8 DOT"},
                                  {0.5f, "1/8"}, {1 / 3.0f, "1/8 TRIP"}, {0.25f, "1/16"}, {0.125f, "1/32"}};
    static const Beat kStep[6] = {{1, "1/4"}, {0.5f, "1/8"}, {1 / 3.0f, "1/8 TRIP"}, {0.25f, "1/16"}, {1 / 6.0f, "1/16 TRIP"}, {0.125f, "1/32"}};
    static const Beat kEcho[6] = {{0.25f, "1/16"}, {1 / 3.0f, "1/8 TRIP"}, {0.5f, "1/8"}, {0.75f, "1/8 DOT"}, {1, "1/4"}, {1.5f, "1/4 DOT"}};
    const Beat *t = kind == CR_STEPPER ? kStep : kind == CR_ECHO ? kEcho : kTurn;
    const Beat *b = &t[notch(v, kind == CR_WOBBLE ? 9 : 6)];
    if (name) *name = b->name;
    return b->beats;
}

static void secs(char *out, int len, float s) {
    if (s < 0.1f) snprintf(out, (size_t)len, "%.0f MS", (double)(s * 1000));
    else snprintf(out, (size_t)len, "%.2f S", (double)s);
}

void crew_knob_value(const CrewOne *o, int k, char *out, int len) {
    const float v = o->knob[k];
    const int kind = o->kind;
    if (k == 0 && o->lock && crew_can_lock(kind)) {
        const char *name;
        crew_lock_beats(kind, v, &name);
        snprintf(out, (size_t)len, "%s", name);
    } else if ((kind == CR_WAVE && k == WAVE_PITCH) || ((kind == CR_SHAPER || kind == CR_MORPH) && k == SHAPER_PITCH)) {
        static const char *const kName[9] = {"-3 OCT", "-2 OCT", "-1 OCT", "-5", "0", "+7", "+1 OCT", "+19", "+2 OCT"};
        snprintf(out, (size_t)len, "%s", kName[notch(v, 9)]);
    } else if ((kind == CR_WAVE && k == WAVE_TUNE) || ((kind == CR_SHAPER || kind == CR_MORPH) && k == SHAPER_TUNE)) {
        snprintf(out, (size_t)len, "%+d", (int)lrintf((v - 0.5f) * 200));  // cents
    } else if (kind == CR_FILTER && k == FILTER_CUT) {
        const float hz = crew_cut_hz(v);
        if (hz < 1000) snprintf(out, (size_t)len, "%.0f HZ", (double)hz);
        else snprintf(out, (size_t)len, "%.1f KHZ", (double)(hz / 1000));
    } else if (kind == CR_ECHO && k == ECHO_TIME) {
        secs(out, len, crew_echo_secs(v));
    } else if (kind == CR_PUFF && k != PUFF_SUSTAIN) {
        secs(out, len, crew_puff_secs(v));
    } else if (kind == CR_WOBBLE && k == WOBBLE_SPEED) {
        snprintf(out, (size_t)len, "%.1f HZ", (double)crew_wobble_hz(v));
    } else if (kind == CR_STEPPER && k == 0) {
        snprintf(out, (size_t)len, "%.1f A SEC", (double)crew_step_hz(v));
    } else {
        snprintf(out, (size_t)len, "%d%%", (int)lrintf(v * 100));
    }
}

// --------------------------------------------------------------- the synth

static bool here(const Crew *c, int slot) { return slot >= 0 && slot < CREW_MAX && c->one[slot].kind != CR_NONE; }

static CrewOne fresh(int kind, float x, float y) {
    CrewOne o;
    memset(&o, 0, sizeof(o));
    o.kind = (uint8_t)kind;
    o.x = x;
    o.y = y;
    memcpy(o.knob, kind_of(kind)->start, sizeof(o.knob));
    if (kind == CR_STEPPER) {
        static const uint8_t kStart[CREW_STEPS] = {255, 0, 150, 0, 255, 80, 200, 0};
        memcpy(o.step, kStart, sizeof(o.step));
    }
    o.lock = kind == CR_STEPPER || kind == CR_ECHO;
    return o;
}

static void bare(Crew *c) {
    memset(c, 0, sizeof(*c));
    c->one[CREW_SPEAKER] = fresh(CR_SPEAKER, 0.95f, 0.5f);
    c->one[CREW_PAD] = fresh(CR_PAD, 0.05f, 0.04f);
}

void crew_blank(Crew *c) {
    bare(c);
    snprintf(c->name, sizeof(c->name), "NEW SYNTH");
    crew_connect(c, crew_add(c, CR_WAVE, 0.05f, 0.5f), 0, CREW_SPEAKER, 0.6f);
}

bool crew_empty(const Crew *c) { return c->one[CREW_SPEAKER].kind != CR_SPEAKER; }

static float unit(float v, float def) { return v >= 0.0f && v <= 1.0f ? v : def; }  // NaN fails too

void crew_clamp(Crew *c) {
    if (c->one[CREW_SPEAKER].kind != CR_SPEAKER || c->one[CREW_PAD].kind != CR_PAD) {
        memset(c, 0, sizeof(*c));
        return;
    }
    for (int i = 0, echoes = 0; i < CREW_MAX; i++) {
        CrewOne *o = &c->one[i];
        if (o->kind >= CR_KINDS || (i > CREW_PAD && o->kind <= CR_PAD) || (o->kind == CR_ECHO && ++echoes > CREW_ECHOES)) o->kind = CR_NONE;
        if (o->kind == CR_NONE) {
            memset(o, 0, sizeof(*o));
            continue;
        }
        const int f = crew_flavours(o->kind);
        if (o->flavour >= (f ? f : 1)) o->flavour = 0;
        o->lock = o->lock && crew_can_lock(o->kind);
        o->spare = 0;
        o->x = unit(o->x, 0.5f);
        o->y = unit(o->y, 0.5f);
        for (int k = 0; k < CREW_KNOBS; k++) o->knob[k] = unit(o->knob[k], kind_of(o->kind)->start[k]);
        if (o->kind != CR_STEPPER) memset(o->step, 0, sizeof(o->step));
    }
    int n = 0;
    for (int i = 0; i < c->wires && i < CREW_WIRES; i++) {
        CrewWire w = c->wire[i];
        if (!here(c, w.from) || !here(c, w.to) || !crew_has_out(c->one[w.from].kind) || !crew_has_in(c->one[w.to].kind)) continue;
        w.spare = 0;
        w.port = w.from == CREW_PAD && w.port == 1;
        w.amount = unit(w.amount, 0.5f);
        c->wire[n++] = w;
    }
    c->wires = n;
    memset(c->wire + n, 0, sizeof(CrewWire) * (size_t)(CREW_WIRES - n));
    c->name[CREW_NAME] = '\0';
    const size_t len = strlen(c->name);
    memset(c->name + len, 0, sizeof(c->name) - len);
}

int crew_count(const Crew *c) {
    int n = 0;
    for (int i = 0; i < CREW_MAX; i++) n += c->one[i].kind != CR_NONE;
    return n;
}

int crew_add(Crew *c, int kind, float x, float y) {
    if (kind <= CR_PAD || kind >= CR_KINDS) return -1;
    int echoes = 0, slot = -1;
    for (int i = CREW_MAX - 1; i > CREW_PAD; i--) {
        if (c->one[i].kind == CR_NONE) slot = i;
        echoes += c->one[i].kind == CR_ECHO;
    }
    if (slot < 0 || (kind == CR_ECHO && echoes >= CREW_ECHOES)) return -1;
    c->one[slot] = fresh(kind, x, y);
    return slot;
}

void crew_remove(Crew *c, int slot) {
    if (slot <= CREW_PAD || !here(c, slot)) return;
    for (int i = c->wires - 1; i >= 0; i--)
        if (c->wire[i].from == slot || c->wire[i].to == slot) crew_cut(c, i);
    memset(&c->one[slot], 0, sizeof(c->one[slot]));
}

uint16_t crew_fed(const Crew *c) {
    uint16_t fed = 0;
    for (int i = 0; i < CREW_MAX; i++)
        if (here(c, i) && crew_job(c->one[i].kind) == CREW_MAKES) fed |= (uint16_t)(1u << i);
    for (uint16_t was = 0; was != fed;) {
        was = fed;
        for (int i = 0; i < c->wires; i++)
            if ((fed >> c->wire[i].from) & 1u) fed |= (uint16_t)(1u << c->wire[i].to);
    }
    return fed;
}

bool crew_carries_sound(const Crew *c, uint16_t fed, int from) {
    return crew_job(c->one[from].kind) != CREW_MOVES || ((fed >> from) & 1u);
}

const char *crew_says(const Crew *c, int from, int to) {
    static const char *const kSound[CR_KINDS] = {
        [CR_SPEAKER] = "COMES OUT OF", [CR_WAVE] = "SCREAMS AT", [CR_NOISE] = "CHOPS UP", [CR_SHAPER] = "GROWLS AT", [CR_FILTER] = "GOES THROUGH",
        [CR_CRUNCH] = "GETS MANGLED BY", [CR_ECHO] = "BOUNCES OFF", [CR_WOBBLE] = "IS WOBBLED BY", [CR_PUFF] = "IS PUFFED BY", [CR_STEPPER] = "IS CHOPPED BY", [CR_MORPH] = "GARBLES"};
    static const char *const kMove[CR_KINDS] = {
        [CR_SPEAKER] = "SHAKES", [CR_WAVE] = "BENDS", [CR_NOISE] = "CHOPS UP", [CR_SHAPER] = "RESHAPES", [CR_FILTER] = "OPENS",
        [CR_CRUNCH] = "HURTS", [CR_ECHO] = "STRETCHES", [CR_WOBBLE] = "HURRIES", [CR_PUFF] = "SETS OFF", [CR_STEPPER] = "HURRIES", [CR_MORPH] = "SWEEPS"};
    if (!here(c, from) || !here(c, to) || !crew_has_out(c->one[from].kind) || !crew_has_in(c->one[to].kind)) return NULL;
    const int k = c->one[to].kind;
    if (from == to && crew_job(k) == CREW_MOVES) return NULL;  // (nothing to hear)
    return (crew_carries_sound(c, crew_fed(c), from) ? kSound : kMove)[k];
}

int crew_find_wire(const Crew *c, int from, int port, int to) {
    for (int i = 0; i < c->wires; i++)
        if (c->wire[i].from == from && c->wire[i].to == to && c->wire[i].port == port) return i;
    return -1;
}

int crew_connect(Crew *c, int from, int port, int to, float amount) {
    if (!crew_says(c, from, to)) return -1;
    port = from == CREW_PAD && port == 1;
    const int had = crew_find_wire(c, from, port, to);
    if (had >= 0) return had;
    if (c->wires >= CREW_WIRES) return -1;
    c->wire[c->wires] = (CrewWire){(uint8_t)from, (uint8_t)port, (uint8_t)to, 0, unit(amount, 0.5f)};
    return c->wires++;
}

void crew_cut(Crew *c, int wire) {
    if (wire < 0 || wire >= c->wires) return;
    memmove(&c->wire[wire], &c->wire[wire + 1], sizeof(CrewWire) * (size_t)(c->wires - wire - 1));
    memset(&c->wire[--c->wires], 0, sizeof(CrewWire));
}

void crew_pad_label(const Crew *c, int port, char *out, int len) {
    int n = 0, to = 0;
    for (int i = 0; i < c->wires; i++)
        if (c->wire[i].from == CREW_PAD && c->wire[i].port == port && n++ == 0) to = c->wire[i].to;
    if (!n) snprintf(out, (size_t)len, "NOTHING YET");
    else if (n == 1) snprintf(out, (size_t)len, "%s", crew_kind_name(c->one[to].kind));
    else snprintf(out, (size_t)len, "%s +%d", crew_kind_name(c->one[to].kind), n - 1);
}

void crew_spread(Crew *c) {
    float lo[2] = {1, 1}, hi[2] = {0, 0};
    for (int i = 0; i < CREW_MAX; i++) {
        if (c->one[i].kind == CR_NONE) continue;
        const float at[2] = {c->one[i].x, c->one[i].y};
        for (int k = 0; k < 2; k++) lo[k] = fminf(lo[k], at[k]), hi[k] = fmaxf(hi[k], at[k]);
    }
    for (int i = 0; i < CREW_MAX; i++) {
        CrewOne *o = &c->one[i];
        if (o->kind == CR_NONE) continue;
        if (hi[0] - lo[0] > 0.2f) o->x = 0.02f + 0.96f * (o->x - lo[0]) / (hi[0] - lo[0]);
        if (hi[1] - lo[1] > 0.2f) o->y = 0.02f + 0.96f * (o->y - lo[1]) / (hi[1] - lo[1]);
    }
}

// ---------------------------------------------------------------- SURPRISE

static float between(Rng *r, float a, float b) { return rng_range(r, a, b); }

void crew_surprise(Crew *c, uint32_t seed) {
    static const uint8_t kMake[6] = {CR_WAVE, CR_WAVE, CR_SHAPER, CR_SHAPER, CR_MORPH, CR_MORPH}, kMore[4] = {CR_WAVE, CR_NOISE, CR_SHAPER, CR_MORPH};
    static const uint8_t kChange[4] = {CR_FILTER, CR_FILTER, CR_CRUNCH, CR_ECHO}, kMove[3] = {CR_WOBBLE, CR_PUFF, CR_STEPPER};
    Rng r = {seed | 1u};
    char name[sizeof(c->name)];
    memcpy(name, c->name, sizeof(name));
    bare(c);
    memcpy(c->name, name, sizeof(name));
#define AT(px, py) px + between(&r, -0.02f, 0.02f), py + between(&r, -0.02f, 0.02f)
    const int a = crew_add(c, kMake[rng_int(&r, 6)], AT(0.18f, 0.4f));
    const int fx = crew_add(c, kChange[rng_int(&r, 4)], AT(0.5f, 0.36f));
    const int m = crew_add(c, kMove[rng_int(&r, 3)], AT(0.3f, 0.92f));
    const int env = crew_add(c, CR_PUFF, AT(0.82f, 0.12f));
    for (int i = CREW_PAD + 1; i < CREW_MAX; i++) {
        CrewOne *o = &c->one[i];
        if (o->kind == CR_NONE) continue;
        const int f = crew_flavours(o->kind);
        if (f) o->flavour = (uint8_t)rng_int(&r, f);
        o->knob[0] = between(&r, 0.25f, 0.8f);
    }
    // The note's own shape.
    CrewOne *e = &c->one[env];
    const bool pluck = rng_int(&r, 3) == 0;
    e->knob[PUFF_ATTACK] = between(&r, 0, pluck ? 0.1f : 0.5f);
    e->knob[PUFF_DECAY] = between(&r, pluck ? 0.65f : 0.55f, 0.82f);
    e->knob[PUFF_SUSTAIN] = pluck ? 0 : between(&r, 0.4f, 0.9f);
    e->knob[PUFF_RELEASE] = between(&r, 0.3f, 0.65f);
    if (c->one[m].kind == CR_STEPPER)
        for (int i = 0; i < CREW_STEPS; i++) c->one[m].step[i] = rng_int(&r, 3) ? (uint8_t)rng_int(&r, 256) : 0;
    crew_connect(c, a, 0, fx, between(&r, 0.5f, 0.9f));
    crew_connect(c, fx, 0, env, 0.6f);
    crew_connect(c, env, 0, CREW_SPEAKER, pluck ? 0.85f : 0.6f);
    crew_connect(c, m, 0, rng_int(&r, 2) ? a : fx, between(&r, 0.2f, 0.65f));
    if (rng_int(&r, 3)) {
        const int b = crew_add(c, kMore[rng_int(&r, 4)], AT(0.18f, 0.67f));
        CrewOne *o = &c->one[b];
        o->flavour = (uint8_t)rng_int(&r, crew_flavours(o->kind));
        if (o->kind == CR_WAVE) o->knob[WAVE_PITCH] = between(&r, 0.1f, 0.9f), o->knob[WAVE_TUNE] = between(&r, 0.4f, 0.6f);
        crew_connect(c, b, 0, rng_int(&r, 2) ? a : fx, between(&r, 0.2f, 0.6f));
    }
    if (rng_int(&r, 2)) {
        const int x = crew_add(c, rng_int(&r, 2) ? CR_ECHO : CR_CRUNCH, AT(0.55f, 0.68f));
        if (x >= 0) {
            c->one[x].knob[0] = between(&r, 0.3f, 0.7f);
            crew_connect(c, env, 0, x, 0.5f);
            crew_connect(c, x, 0, rng_int(&r, 4) ? CREW_SPEAKER : fx, 0.4f);
        }
    }
#undef AT
    // Nothing that could come out silent: a filter lets enough through, and a
    // low smooth note isn't all there is.
    CrewOne *s = &c->one[a], *f = &c->one[fx];
    if (s->kind == CR_WAVE) {
        // Keep the lead on the played note or its octave. The second
        // oscillator can still supply fifths and other colours.
        s->knob[WAVE_PITCH] = rng_int(&r, 4) ? 0.5f : 0.25f;
        s->knob[WAVE_FAT] = rng_int(&r, 2) ? between(&r, 0.2f, 0.7f) : 0;
        if (s->flavour == 2 && f->kind == CR_FILTER) f->flavour = 0;
    } else if (rng_int(&r, 2)) {
        s->knob[SHAPER_FAT] = between(&r, 0.2f, 0.6f);
    }
    if (f->kind == CR_FILTER) {
        f->knob[FILTER_CUT] = f->flavour == 2 ? between(&r, 0.15f, 0.4f) : f->flavour == 1 ? between(&r, 0.35f, 0.55f) : between(&r, 0.45f, 0.75f);
        f->knob[FILTER_SHARP] = between(&r, 0.2f, 0.8f);
    }
    crew_connect(c, CREW_PAD, 0, fx, 0.6f);
    crew_connect(c, CREW_PAD, 1, s->kind != CR_WAVE && rng_int(&r, 2) ? a : m, 0.5f);
    crew_spread(c);
}

// --------------------------------------------------------------- the files
// A version byte, the name, then who's there and the wires, each its fields
// one by one (little-endian, as everything this runs on is).

#define PACK_VERSION 1
#define ONE_BYTES (4 + 4 * (2 + CREW_KNOBS) + CREW_STEPS)
#define WIRE_BYTES 7
#define HEAD_BYTES (1 + CREW_NAME + 2)
_Static_assert(HEAD_BYTES + CREW_MAX * ONE_BYTES + CREW_WIRES * WIRE_BYTES <= CREW_PACK_MAX, "it fits");
_Static_assert(sizeof(CrewOne) == ONE_BYTES && sizeof(CrewWire) == 8 && sizeof(Crew) == 20 + CREW_MAX * sizeof(CrewOne) + CREW_WIRES * 8 + 4, "no padding");

int crew_pack(const Crew *c, uint8_t *out, int max) {
    const int count = crew_empty(c) ? 0 : crew_count(c), wires = count ? c->wires : 0;
    if (HEAD_BYTES + count * ONE_BYTES + wires * WIRE_BYTES > max) return 0;
    uint8_t *p = out;
    *p++ = PACK_VERSION;
    memcpy(p, c->name, CREW_NAME), p += CREW_NAME;
    *p++ = (uint8_t)count;
    *p++ = (uint8_t)wires;
    for (int i = 0; i < CREW_MAX && count; i++) {
        const CrewOne *o = &c->one[i];
        if (o->kind == CR_NONE) continue;
        *p++ = (uint8_t)i;
        *p++ = o->kind;
        *p++ = o->flavour;
        *p++ = o->lock;
        memcpy(p, &o->x, 4), p += 4;
        memcpy(p, &o->y, 4), p += 4;
        memcpy(p, o->knob, sizeof(o->knob)), p += sizeof(o->knob);
        memcpy(p, o->step, sizeof(o->step)), p += sizeof(o->step);
    }
    for (int i = 0; i < wires; i++) {
        *p++ = c->wire[i].from;
        *p++ = c->wire[i].port;
        *p++ = c->wire[i].to;
        memcpy(p, &c->wire[i].amount, 4), p += 4;
    }
    return (int)(p - out);
}

int crew_unpack(Crew *c, const uint8_t *in, int n) {
    memset(c, 0, sizeof(*c));
    if (n < HEAD_BYTES || in[0] != PACK_VERSION) return 0;
    const uint8_t *p = in + 1;
    memcpy(c->name, p, CREW_NAME), p += CREW_NAME;
    const int count = *p++, wires = *p++, need = HEAD_BYTES + count * ONE_BYTES + wires * WIRE_BYTES;
    if (count > CREW_MAX || wires > CREW_WIRES || n < need) {
        memset(c, 0, sizeof(*c));
        return 0;
    }
    for (int i = 0; i < count; i++) {
        const int slot = *p++;
        CrewOne o;
        memset(&o, 0, sizeof(o));
        o.kind = *p++;
        o.flavour = *p++;
        o.lock = *p++;
        memcpy(&o.x, p, 4), p += 4;
        memcpy(&o.y, p, 4), p += 4;
        memcpy(o.knob, p, sizeof(o.knob)), p += sizeof(o.knob);
        memcpy(o.step, p, sizeof(o.step)), p += sizeof(o.step);
        if (slot < CREW_MAX) c->one[slot] = o;
    }
    for (int i = 0; i < wires; i++) {
        CrewWire *w = &c->wire[i];
        w->from = *p++;
        w->port = *p++;
        w->to = *p++;
        memcpy(&w->amount, p, 4), p += 4;
    }
    c->wires = wires;
    crew_clamp(c);
    return need;
}

static uint32_t fnv(const uint8_t *b, size_t n) {
    uint32_t h = 2166136261u;
    for (size_t i = 0; i < n; i++) h = (h ^ b[i]) * 16777619u;
    return h;
}

bool crew_save(const char *path, const Crew *c) {
    uint8_t b[4 + CREW_PACK_MAX + 4];
    memcpy(b, "VMC1", 4);
    const int n = crew_pack(c, b + 4, CREW_PACK_MAX);
    if (!n) return false;
    const uint32_t sum = fnv(b, (size_t)n + 4);
    memcpy(b + 4 + n, &sum, 4);
    return storage_write_file(path, b, (size_t)n + 8);
}

static bool load_one(const char *path, void *out) {
    FILE *f = fopen(path, "rb");
    if (!f) return false;
    uint8_t b[4 + CREW_PACK_MAX + 4];
    const int n = (int)fread(b, 1, sizeof(b), f);
    fclose(f);
    if (n < 12 || memcmp(b, "VMC1", 4) != 0) return false;
    uint32_t sum;
    memcpy(&sum, b + n - 4, 4);
    if (fnv(b, (size_t)n - 4) != sum) return false;
    Crew c;
    if (crew_unpack(&c, b + 4, n - 8) != n - 8 || crew_empty(&c)) return false;
    *(Crew *)out = c;
    return true;
}
bool crew_load_file(const char *path, Crew *c) { return storage_read_newest(path, load_one, c); }
