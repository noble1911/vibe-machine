// crew_probe -- MY SYNTHS (crew.c, crewplay.c) on their own: the rule holds
// (what goes IN comes OUT changed, and only where the OUT is wired to), every
// knob and flavour does something, the ready-made ones and any SURPRISE make
// a sound that ends, no tangle of wires runs away, and the files come back.
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "crew.h"
#include "crewmorph.h"
#include "crewplay.h"
#include "rng.h"

#ifndef RATE
#ifdef VM_CREW_HANDHELD
#define RATE 32728
#else
#define RATE 48000
#endif
#endif
#define LEN 128

static int s_fail;
#define CHECK(ok, ...) do { const bool o_ = (ok); printf("%-4s ", o_ ? "ok" : "FAIL"); printf(__VA_ARGS__); printf("\n"); s_fail += !o_; } while (0)

static float s_out[RATE * 24];
static int rendered;
static bool s_bad;
static float render(float secs) {  // into s_out; returns its rms
    // Windows below read up to secs * RATE. Round up so the last
    // partial block never contains samples from a previous test.
    const int blocks = (int)ceilf(secs * RATE / LEN);
    rendered = blocks * LEN;
    double e = 0;
    for (int b = 0; b < blocks; b++) {
        int32_t bus[2 * LEN] = {0};
        crewplay_mix(0, bus, LEN, 2, RATE);
        for (int i = 0; i < LEN; i++) {
            const float x = bus[i] / 8388608.0f / 0.4f;
            if (bus[i] != bus[i + LEN] || !(fabsf(x) < 4.1f)) s_bad = true;
            s_out[b * LEN + i] = x;
            e += x * x;
        }
    }
    return (float)sqrt(e / (blocks * LEN));
}
static float rms(float from, float to) {
    double e = 0;
    const int a = (int)(from * RATE), b = (int)(to * RATE);
    for (int i = a; i < b; i++) e += s_out[i] * s_out[i];
    return (float)sqrt(e / (b - a));
}
// How much it swings: its quietest and loudest 10 ms.
static void swing(float from, float to, float *lo, float *hi) {
    *lo = 9, *hi = 0;
    for (float t = from; t + 0.01f <= to; t += 0.01f) {
        const float r = rms(t, t + 0.01f);
        *lo = fminf(*lo, r), *hi = fmaxf(*hi, r);
    }
}
static double pitch(float from, float to) {
    int c = 0, first = 0, last = 0;
    const int a = (int)(from * RATE), b = (int)(to * RATE);
    for (int i = a + 1; i < b; i++) {
        if (s_out[i] < 0 || s_out[i - 1] >= 0) continue;
        if (!c++) first = i;
        last = i;
    }
    return c < 2 ? 0 : (double)(c - 1) * RATE / (last - first);
}
static void use(const Crew *c) {
    crewplay_set(0, NULL);
    render(0.02f);
    crewplay_prepare(0, c);
    crewplay_set(0, c);
    crewplay_pad(0, 0, 0.5f);
    crewplay_pad(0, 1, 0.5f);
    render(0.05f);
}
static float play(const Crew *c, int note, float secs) {
    use(c);
    crewplay_on(0, note, 1, 0);
    return render(secs);
}
static void empty(Crew *c) {  // the SPEAKER and the PAD
    crew_blank(c);
    crew_remove(c, 2);
}
// How different two renders of it are, 0..1-ish.
static float s_a[RATE * 2];
static float differs(const Crew *a, const Crew *b, float secs) {
    play(a, 60, secs);
    const int n = (int)(secs * RATE / LEN) * LEN;
    memcpy(s_a, s_out, sizeof(float) * (size_t)n);
    play(b, 60, secs);
    double d = 0, e = 1e-9;
    for (int i = 0; i < n; i++) d += (s_a[i] - s_out[i]) * (s_a[i] - s_out[i]), e += s_a[i] * s_a[i] + s_out[i] * s_out[i];
    return (float)sqrt(d / e);
}

static void the_rule(void) {
    Crew c;
    float lo, hi;
    empty(&c);
    const int w = crew_add(&c, CR_WAVE, 0, 0), b = crew_add(&c, CR_WOBBLE, 0, 0), f = crew_add(&c, CR_FILTER, 0, 0);
    CHECK(crew_fed(&c) == 1u << w, "only the WAVE has a sound to begin with");
    CHECK(play(&c, 48, 0.3f) == 0, "nothing's wired to the SPEAKER: silence");
    crew_connect(&c, w, 0, b, 0.6f);
    crew_connect(&c, w, 0, f, 0.6f);
    crew_connect(&c, f, 0, CREW_SPEAKER, 0.6f);
    play(&c, 48, 1);
    swing(0.2f, 1, &lo, &hi);
    CHECK(lo > 0.03f && hi / lo < 1.6f, "WAVE > WOBBLE goes nowhere, WAVE > FILTER > SPEAKER doesn't wobble (%.3f-%.3f)", lo, hi);
    Crew d = c;
    crew_cut(&d, crew_find_wire(&d, f, 0, CREW_SPEAKER));
    crew_connect(&d, b, 0, CREW_SPEAKER, 0.6f);
    play(&d, 48, 1);
    swing(0.2f, 1, &lo, &hi);
    CHECK(hi > 0.05f && lo < hi * 0.2f, "WAVE > WOBBLE > SPEAKER wobbles (%.3f-%.3f)", lo, hi);
    empty(&c);
    const int w2 = crew_add(&c, CR_WAVE, 0, 0), b2 = crew_add(&c, CR_WOBBLE, 0, 0);
    crew_connect(&c, w2, 0, CREW_SPEAKER, 0.6f);
    crew_connect(&c, b2, 0, CREW_SPEAKER, 1);
    CHECK(!strcmp(crew_says(&c, b2, CREW_SPEAKER), "SHAKES"), "with nothing in, WOBBLE SHAKES the SPEAKER");
    play(&c, 48, 1);
    swing(0.2f, 1, &lo, &hi);
    CHECK(lo < hi * 0.3f, "...and it does (%.3f-%.3f)", lo, hi);
    CHECK(!crew_says(&c, CREW_SPEAKER, w2) && !crew_says(&c, w2, CREW_PAD) && !crew_says(&c, b2, b2), "what doesn't fit");
}

static void watch_filter(void) {
    Crew c;
    empty(&c);
    const int w = crew_add(&c, CR_WAVE, 0, 0), f = crew_add(&c, CR_FILTER, 0, 0);
    crew_connect(&c, w, 0, f, 0.6f);
    crew_connect(&c, CREW_PAD, 0, f, 0.5f);
    crew_connect(&c, f, 0, CREW_SPEAKER, 0.6f);
    play(&c, 60, 0.1f);
    CrewWatch low, high;
    crewplay_pad(0, 0, 0);
    render(0.15f);
    crewplay_watch(0, &low);
    crewplay_pad(0, 0, 1);
    render(0.15f);
    crewplay_watch(0, &high);
    CHECK(low.at[f] < -0.2f && high.at[f] > 0.2f, "filter mouth tracks both directions of pad modulation");
    crewplay_off(0, 60);
}

static void slow_echo(void) {
    Crew c;
    empty(&c);
    const int w = crew_add(&c, CR_WAVE, 0, 0), e = crew_add(&c, CR_ECHO, 0, 0);
    crew_connect(&c, w, 0, e, 0.6f);
    crew_connect(&c, e, 0, CREW_SPEAKER, 0.6f);
    c.one[e].lock = 1;
    c.one[e].knob[ECHO_TIME] = c.one[e].knob[ECHO_MIX] = 1;
    const int bpms[] = {40, 60, 72, 73};
    for (int i = 0; i < 4; i++) {
        const float t = 90.0f / bpms[i];
        crewplay_tempo(bpms[i]);
        play(&c, 60, 0.08f);
        crewplay_off(0, 60);
        render(t - 0.05f);
        CrewWatch reply;
        crewplay_watch(0, &reply);
        CHECK(reply.at[e] > 0.01f, "ECHO picture reacts to the delayed return at %d BPM", bpms[i]);
        play(&c, 60, 0.08f);
        crewplay_off(0, 60);
        render(t + 0.1f);
        CHECK(rms(t / 2 - 0.06f, t / 2) < 0.001f && rms(t - 0.06f, t) > 0.01f,
              "dotted quarter echo at %d BPM arrives after %.3f s", bpms[i], t);
    }
    crewplay_tempo(120);
}

static void release_paths(void) {
    Crew c;
    crew_blank(&c);
    crew_cut(&c, 0);
    const int env = crew_add(&c, CR_PUFF, 0, 0);
    const int echo = crew_add(&c, CR_ECHO, 0, 0);
    c.one[env].knob[PUFF_ATTACK] = c.one[env].knob[PUFF_RELEASE] = 0;
    c.one[env].knob[PUFF_SUSTAIN] = 1;
    c.one[echo].lock = 1;
    c.one[echo].knob[ECHO_TIME] = c.one[echo].knob[ECHO_MIX] = 1;
    crew_connect(&c, 2, 0, env, 0.7f);
    crew_connect(&c, env, 0, echo, 0.7f);
    crew_connect(&c, echo, 0, CREW_SPEAKER, 0.7f);
    crewplay_tempo(120);
    play(&c, 60, 0.08f);
    crewplay_off(0, 60);
    render(0.86f);
    CHECK(rms(0.20f, 0.50f) == 0 && rms(0.70f, 0.74f) > 0.01f, "a delayed repeat survives a closed envelope");
#ifdef VM_CREW_HANDHELD
    CHECK(!crewplay_voiced(), "a shared echo alone releases the worker budget");
#endif

    // The same oscillator also reaches a slower envelope directly.
    const int other = crew_add(&c, CR_PUFF, 0, 0);
    c.one[other].knob[PUFF_ATTACK] = 0;
    c.one[other].knob[PUFF_SUSTAIN] = c.one[other].knob[PUFF_RELEASE] = 1;
    crew_connect(&c, 2, 0, other, 0.7f);
    crew_connect(&c, other, 0, CREW_SPEAKER, 0.7f);
    play(&c, 60, 0.08f);
    crewplay_off(0, 60);
    render(0.3f);
    CHECK(rms(0.12f, 0.25f) > 0.01f, "a closed envelope leaves a parallel release audible");
#ifdef VM_CREW_HANDHELD
    CHECK(crewplay_voiced(), "parallel releases keep the worker budget");
#endif
}

#if defined(VM_STUDIO_LIVE) && defined(VM_GAP_LOG)
static unsigned voices, held, trimmed;
void gap_note_crew(int part, const Crew *c, unsigned revision, unsigned n, unsigned down, const float pad[2]) {
    (void)part; (void)c; (void)revision; (void)pad;
    voices = n;
    held = down;
}
void gap_crew_reduced(void) {}
void gap_crew_trimmed(void) { ++trimmed; }

static void overlapping_releases(void) {
    Crew c;
    empty(&c);
    const int wave = crew_add(&c, CR_WAVE, 0, 0), env = crew_add(&c, CR_PUFF, 0, 0);
    crew_connect(&c, wave, 0, env, 0.6f);
    crew_connect(&c, env, 0, CREW_SPEAKER, 0.6f);
    c.one[env].knob[PUFF_SUSTAIN] = c.one[env].knob[PUFF_RELEASE] = 1;
    use(&c);
    trimmed = 0;
    for (int i = 0; i < 6; ++i) {
        crewplay_on(0, 60 + i, 0.8f, 0);
        render(0.05f);
        if (i < 5) crewplay_off(0, 60 + i);
    }
    crewplay_budget(0.60f);
    render(0.01f);
    CHECK(held == 1 && voices == 6 && !trimmed, "single notes can overlap normally with headroom");
    bool smooth = true;
    for (unsigned b = 0; b < 9; ++b) {
        if (crewplay_budget(0.81f) != 1 || trimmed > 1 + b / 2) smooth = false;
        render(0.003f);
    }
    CHECK(smooth && trimmed == 3 && voices == 3 && held == 1, "staggered fades keep the held key and two tails");
    for (int i = 0; i < 3; ++i) crewplay_on(0, 70 + i, 0.8f, 0);
    for (int b = 0; b < 12; ++b) {
        crewplay_budget(0.81f);
        render(0.003f);
    }
    CHECK(trimmed == 5 && voices == 4 && held == 4, "all four held keys survive pressure");
    crewplay_set(0, NULL);
    render(0.05f);
}

static void bend_offset(void) {
    Crew c;
    empty(&c);
    int osc = crew_add(&c, CR_SHAPER, 0, 0);
    c.one[osc].flavour = 0;
    c.one[osc].knob[SHAPER_SHAPE] = 0.85f;
    c.one[osc].knob[SHAPER_FAT] = 0;
    crew_connect(&c, osc, 0, CREW_SPEAKER, 0.6f);
    use(&c);
    crewplay_on(0, 45, 0.8f, 0);
    render(1.5f);
    double dc = 0;
    for (int i = RATE / 2; i < RATE / 2 + RATE; i++) dc += s_out[i];
    CHECK(fabs(dc / RATE) < 0.001 && rms(0.5f, 1.5f) > 0.05f && fabs(pitch(0.5f, 1.5f) - 110) < 1,
          "BEND keeps its low fundamental without a sustained DC offset (%.6f)", dc / RATE);
    crewplay_set(0, NULL);
    render(0.5f);
    CHECK(rms(0.3f, 0.5f) == 0, "removing a held BEND patch drains the DC filter to silence");
}
#endif

#ifdef VM_CREW_HANDHELD
static void pressure(void) {
    Crew c;
    crew_blank(&c);
    c.one[2].knob[WAVE_FAT] = 1;
    use(&c);
    CHECK(!crewplay_voiced(), "choosing a patch leaves the original bank budget alone");
    crewplay_on(0, 69, 1, 1);
    CHECK(crewplay_voiced(), "the worker budget responds on key-down before rendering");
    render(0.1f);
    crewplay_on(0, 57, 1, 0);
    bool ramp = true;
    for (int b = 1; b <= 8; b++) {
        if (crewplay_budget(1.1f) != 1 - b / 8.0f) ramp = false;
        render(0.003f);
    }
    CHECK(ramp && crewplay_budget(0.74f) == 0, "extra unison fades out and stays off near the limit");
    crewplay_off(0, 57);
    crewplay_budget(1.05f);
    render(0.3f);
    CHECK(rms(0.1f, 0.29f) > 0.03f && fabs(pitch(0.1f, 0.29f) - 440) < 2,
          "under pressure the held key keeps its level and pitch");
    for (int b = 0; b < 16; b++) {
        crewplay_budget(0.4f);
        render(0.003f);
    }
    CHECK(crewplay_budget(0.7f) == 1 && render(0.1f) > 0.01f, "unison returns when there is headroom");
    crewplay_off(0, 69);
}
#endif

static void the_notes(void) {
    Crew c;
    for (int f = 0; f < 3; f++) {
        crew_blank(&c);
        c.one[2].flavour = (uint8_t)f;
        play(&c, 69, 1);
        CHECK(fabs(pitch(0.1f, 1) - 440) < 2, "WAVE %s plays A at %.1f Hz", crew_flavour_name(CR_WAVE, f), pitch(0.1f, 1));
    }
    crewplay_off(0, 69);
    render(0.5f);
    CHECK(rms(0.2f, 0.49f) < 0.0005f, "it stops with its key (%g)", rms(0.2f, 0.49f));
    // A PUFF sees to the end of the note.
    empty(&c);
    const int w = crew_add(&c, CR_WAVE, 0, 0), p = crew_add(&c, CR_PUFF, 0, 0);
    crew_connect(&c, w, 0, p, 0.6f);
    crew_connect(&c, p, 0, CREW_SPEAKER, 0.6f);
    c.one[p].knob[PUFF_SUSTAIN] = 1;
    c.one[p].knob[PUFF_RELEASE] = 0.85f;
    play(&c, 60, 0.5f);
    crewplay_off(0, 60);
    render(6);
    CHECK(rms(0.1f, 0.2f) > 0.05f && rms(5, 6) < 0.0005f, "...unless a PUFF has it: RELEASE rings on (%.3f), then ends (%.4f)", rms(0.1f, 0.2f), rms(5, 6));
    c.one[p].knob[PUFF_ATTACK] = 0.8f;
    play(&c, 60, 1);
    CHECK(rms(0, 0.05f) < rms(0.8f, 1) * 0.2f, "a slow ATTACK swells");
    // ONE NOTE, with GLIDE.
    crew_blank(&c);
    c.one[CREW_SPEAKER].flavour = 1;
    c.one[CREW_SPEAKER].knob[SPEAKER_GLIDE] = 0.5f;
    play(&c, 57, 0.3f);
    crewplay_on(0, 69, 1, 0);
    render(1);
    CHECK(fabs(pitch(0.7f, 1) - 440) < 3 && pitch(0, 0.03f) < 400, "ONE NOTE slides to the next key (%.0f, then %.0f Hz)", pitch(0, 0.03f), pitch(0.7f, 1));
    crewplay_off(0, 69);
    render(1);
    CHECK(fabs(pitch(0.7f, 1) - 220) < 3, "...and back to the one still down (%.0f Hz)", pitch(0.7f, 1));
    crewplay_off(0, 57);
    render(0.5f);
    CHECK(rms(0.3f, 0.49f) < 0.001f, "...and stops");
    // CHORDS: more notes than it has.
    crew_blank(&c);
    use(&c);
    for (int k = 0; k < 12; k++) crewplay_on(0, 48 + k * 3, 1, 0), render(0.05f);
    for (int k = 0; k < 12; k++) crewplay_off(0, 48 + k * 3);
    render(0.5f);
    CHECK(rms(0.3f, 0.49f) < 0.001f, "twelve keys at once, and none left on");
}

static void in_time(void) {
    Crew c;
    empty(&c);
    const int w = crew_add(&c, CR_WAVE, 0, 0), s = crew_add(&c, CR_STEPPER, 0, 0);
    crew_connect(&c, w, 0, s, 0.6f);
    crew_connect(&c, s, 0, CREW_SPEAKER, 0.6f);
    for (int k = 0; k < CREW_STEPS; k++) c.one[s].step[k] = k & 1 ? 0 : 255;
    c.one[s].knob[0] = 0.2f;  // 1/8
    crewplay_tempo(120);
    play(&c, 60, 2);
    CHECK(rms(0.02f, 0.24f) > 0.05f && rms(0.27f, 0.49f) < 0.001f && rms(1.52f, 1.74f) > 0.05f && rms(1.77f, 1.99f) < 0.001f, "STEPPER at 1/8 and 120 BPM: a step is a quarter of a second");
    crewplay_tempo(60);
    play(&c, 60, 2);
    CHECK(rms(0.3f, 0.48f) > 0.05f && rms(0.52f, 0.98f) < 0.001f, "...and half as fast at 60");
    crewplay_tempo(120);
}

static void everything_works(void) {  // every knob and flavour is heard
    for (int kind = CR_SPEAKER; kind < CR_KINDS; kind++) {
        if (kind == CR_PAD) continue;
        Crew c;
        empty(&c);
        int at = CREW_SPEAKER;
        const int src = crew_add(&c, crew_job(kind) == CREW_MAKES ? kind : CR_WAVE, 0, 0);
        if (crew_job(kind) == CREW_MAKES) at = src, crew_connect(&c, src, 0, CREW_SPEAKER, 0.5f);
        else if (kind == CR_SPEAKER) crew_connect(&c, src, 0, CREW_SPEAKER, 0.5f);
        else at = crew_add(&c, kind, 0, 0), crew_connect(&c, src, 0, at, 0.6f), crew_connect(&c, at, 0, CREW_SPEAKER, 0.6f);
        if (kind == CR_PUFF) c.one[at].knob[PUFF_SUSTAIN] = 0.5f;
        for (int k = 0; k < crew_knobs(kind); k++) {
            if ((kind == CR_SPEAKER && k == SPEAKER_GLIDE) || (kind == CR_PUFF && k == PUFF_RELEASE)) continue;  // (the_notes has these)
            Crew a = c, b = c;
            a.one[at].knob[k] = 0.15f;
            b.one[at].knob[k] = 0.85f;
            if (kind == CR_FILTER && k == FILTER_FOLLOW) {  // (from middle C it follows nothing)
                float ra, rb;
                a.one[at].knob[FILTER_CUT] = b.one[at].knob[FILTER_CUT] = 0.3f;
                play(&a, 84, 0.5f), ra = rms(0.1f, 0.5f), play(&b, 84, 0.5f), rb = rms(0.1f, 0.5f);
                CHECK(rb > ra * 1.02f, "FILTER FOLLOW opens it up the keys (%.3f, %.3f)", ra, rb);
                continue;
            }
            const float d = differs(&a, &b, 1);
            CHECK(d > 0.1f, "%s %s is heard (%.2f)", crew_kind_name(kind), crew_knob_name(kind, k), d);
        }
        for (int f = 1; f < crew_flavours(kind) && kind != CR_SPEAKER; f++) {
            Crew a = c, b = c;
            b.one[at].flavour = (uint8_t)f;
            CHECK(differs(&a, &b, 1) > 0.1f, "%s %s isn't %s", crew_kind_name(kind), crew_flavour_name(kind, f), crew_flavour_name(kind, 0));
        }
        // A movement into it, from the PAD, and (a sound) from itself.
        Crew a = c;
        const int wi = crew_connect(&a, CREW_PAD, 0, at, 0.8f);
        use(&a);
        crewplay_pad(0, 0, 0.1f);
        crewplay_on(0, 60, 1, 0);
        render(1);
        memcpy(s_a, s_out, sizeof(s_a) / 2);
        use(&a);
        crewplay_pad(0, 0, 1.0f);
        crewplay_on(0, 60, 1, 0);
        render(1);
        double d = 0, e = 1e-9;
        for (int i = RATE / 4; i < RATE * 9 / 10; i++) d += (s_a[i] - s_out[i]) * (s_a[i] - s_out[i]), e += s_a[i] * s_a[i] + s_out[i] * s_out[i];
        if (kind != CR_PUFF) CHECK(wi >= 0 && sqrt(d / e) > 0.08, "the PAD %s %s (%.2f)", crew_says(&a, CREW_PAD, at), crew_kind_name(kind), sqrt(d / e));
    }
}

// How much of s_out (half a second of it, from `from`) isn't at hz or one of its overtones, 0..1.
static double stray(float from, double hz) {
    const int a = (int)(from * RATE), n = RATE / 2;
    double all = 0, at = 0, sum = 0;
    for (int i = 0; i < n; i++) {
        const double w = 0.5 - 0.5 * cos(6.283185307 * i / n);
        sum += w;
        all += w * s_out[a + i] * s_out[a + i];
    }
    for (int h = 1; h * hz < RATE / 2; h++) {
        double re = 0, im = 0;
        for (int i = 0; i < n; i++) {
            const double w = 0.5 - 0.5 * cos(6.283185307 * i / n), p = 6.283185307 * fmod(h * hz * i / RATE, 1);
            re += w * s_out[a + i] * cos(p), im += w * s_out[a + i] * sin(p);
        }
        at += 2 * (re * re + im * im) / (sum * sum);
    }
    return 1 - at / (all / sum);
}
static float jump(int n, float *last) {  // the largest step from a sample to the next
    float most = 0;
    for (int i = 0; i < n; i++) most = fmaxf(most, fabsf(s_out[i] - *last)), *last = s_out[i];
    return most;
}
static void morph(void) {
    Crew c;
    empty(&c);
    const int m = crew_add(&c, CR_MORPH, 0, 0);
    crew_connect(&c, m, 0, CREW_SPEAKER, 0.5f);
    for (int f = 0; f < crew_flavours(CR_MORPH); f++) {
        const char *name = crew_flavour_name(CR_MORPH, f);
        c.one[m].flavour = (uint8_t)f;
        double off = 0, high = 0;
        float lo = 9, hi = 0, still = 0, last;
        for (int i = 0; i <= 2 * (MORPH_PAGES - 1); i++) {  // each page, and halfway to the next
            c.one[m].knob[MORPH_SWEEP] = i / (2.0f * (MORPH_PAGES - 1));
            play(&c, 69, 0.7f);
            const float r = rms(0.1f, 0.7f);
            lo = fminf(lo, r), hi = fmaxf(hi, r);
            last = s_out[0];
            still = fmaxf(still, jump((int)(0.69f * RATE), &last));
            if (i % 6) continue;
            off = fmax(off, stray(0.1f, 440));
            play(&c, 103, 0.7f);
            high = fmax(high, stray(0.1f, 440 * pow(2, 34 / 12.0)));
        }
        CHECK(off < 0.01, "MORPH %s plays A, anywhere along its SWEEP (%.3f%% off it)", name, off * 100);
        CHECK(high < 0.01, "...and doesn't whistle up high (%.3f%%)", high * 100);
        CHECK(lo > 0.03f && hi < lo * 1.5f, "...as loud all the way along (%.3f-%.3f)", lo, hi);
        c.one[m].knob[MORPH_SWEEP] = 0;
        play(&c, 69, 0.1f);
        last = s_out[rendered - 1];
        float most = 0;
        for (int i = 0; i <= 200; i++) {
            c.one[m].knob[MORPH_SWEEP] = i / 200.0f;
            crewplay_set(0, &c);
            render(0.0081f);
            most = fmaxf(most, jump(rendered, &last));
        }
        CHECK(most < still * 1.15f, "...and turns without a click (%.3f a sample, %.3f standing still)", most, still);
    }
}

static bool ends(float secs, float *left) {  // all keys up: does it stop?
    for (int n = 0; n < 128; n++) crewplay_off(0, n);
    for (float t = 0; t < secs; t += 1) {
        const float r = render(1);
        *left = r;
        if (r < 1e-5f) return true;
    }
    return false;
}

static void ready_made(void) {
    for (int i = 0; i < crew_stock_count(); i++) {
        Crew c, back;
        crew_stock(i, &c);
        Crew same = c;
        crew_clamp(&same);
        uint8_t b[CREW_PACK_MAX];
        const int n = crew_pack(&c, b, sizeof(b));
        s_bad = false;
        const float one = play(&c, 48, 1.5f);
        float peak = 0;
        for (int k = 0; k < RATE; k++) peak = fmaxf(peak, fabsf(s_out[k]));
        float left;
        const bool end = ends(20, &left);
        use(&c);
        crewplay_on(0, 48, 1, 0), crewplay_on(0, 55, 1, 0), crewplay_on(0, 60, 1, 0);
        const float chord = render(1.5f);
        char ax[24], ay[24];
        crew_pad_label(&c, 0, ax, sizeof(ax));
        crew_pad_label(&c, 1, ay, sizeof(ay));
        CHECK(!memcmp(&c, &same, sizeof(c)) && crew_unpack(&back, b, n) == n && !memcmp(&back, &c, sizeof(c)) && one > 0.10f && one < 0.25f && !s_bad && end,
              "%-13s note %.3f (peak %.2f) chord %.3f, ends (%g), pad: %s / %s", c.name, one, peak, chord, left, ax, ay);
        float most[2];
        for (int way = 0; way < 2; way++) {  // each way of the pad
            double d = 0, e = 1e-9;
            for (int side = 0; side < 2; side++) {
                use(&c);
                crewplay_pad(0, way, (float)side);
                render(0.1f);
                crewplay_on(0, 48, 1, 0);
                render(1.5f);
                if (!side) memcpy(s_a, s_out, sizeof(float) * (size_t)(RATE * 1.4f));
            }
            for (int k = 0; k < RATE * 1.4f; k++) d += (s_a[k] - s_out[k]) * (s_a[k] - s_out[k]), e += s_a[k] * s_a[k] + s_out[k] * s_out[k];
            most[way] = (float)sqrt(d / e);
        }
        CHECK(most[0] > 0.1f && most[1] > 0.1f, "   its pad moves it (%.2f across, %.2f up)", most[0], most[1]);
    }
}

static void surprises(int n) {
    int silent = 0, endless = 0, full = 0;
    s_bad = false;
    for (int i = 0; i < n; i++) {
        Crew c;
        crew_blank(&c);
        crew_surprise(&c, (uint32_t)i * 7919u + 3u);
        const float r = play(&c, 45, 1.2f);
        float left;
        if (r < 0.008f) {
            printf("     seed %d is silent (%.4f):", i, r);
            for (int k = 2; k < CREW_MAX; k++) if (c.one[k].kind) printf(" %s/%s %.2f", crew_kind_name(c.one[k].kind), crew_flavour_name(c.one[k].kind, c.one[k].flavour), c.one[k].knob[0]);
            for (int k = 0; k < c.wires; k++) printf(" %d>%d:%.2f", c.wire[k].from, c.wire[k].to, c.wire[k].amount);
            printf("\n");
            silent++;
        }
        if (!ends(17, &left)) endless++;
        full = crew_count(&c) > full ? crew_count(&c) : full;
    }
    CHECK(!silent && !endless && !s_bad, "%d SURPRISEs: %d silent, %d that never end, up to %d creatures", n, silent, endless, full);
}

static void tangles(int n) {  // anything into anything, changed while it plays
    Rng r = {99};
    s_bad = false;
    Crew c;
    crew_blank(&c);
    use(&c);
    for (int i = 0; i < n; i++) {
        const int u = rng_int(&r, 20), slot = rng_int(&r, CREW_MAX);
        if (u < 4) crew_add(&c, CR_WAVE + rng_int(&r, CR_KINDS - CR_WAVE), rng_f(&r), rng_f(&r));
        else if (u < 10) crew_connect(&c, slot, rng_int(&r, 2), rng_int(&r, CREW_MAX), rng_f(&r));
        else if (u < 11) crew_remove(&c, slot);
        else if (u < 13 && c.wires) crew_cut(&c, rng_int(&r, c.wires));
        else if (u < 16 && c.one[slot].kind) c.one[slot].knob[rng_int(&r, CREW_KNOBS)] = rng_int(&r, 3) ? rng_f(&r) : (float)rng_int(&r, 2);
        else if (c.one[slot].kind) c.one[slot].flavour = (uint8_t)(crew_flavours(c.one[slot].kind) ? rng_int(&r, crew_flavours(c.one[slot].kind)) : 0);
        Crew same = c;
        crew_clamp(&same);
        if (memcmp(&same, &c, sizeof(c))) s_bad = true, printf("     step %d isn't a clean synth\n", i);
        uint8_t b[CREW_PACK_MAX];
        const int len = crew_pack(&c, b, sizeof(b));
        if (!len || crew_unpack(&same, b, len) != len || memcmp(&same, &c, sizeof(c))) s_bad = true, printf("     step %d doesn't pack\n", i);
        crewplay_prepare(0, &c);
        crewplay_set(0, &c);
        if (rng_int(&r, 2)) crewplay_on(0, 24 + rng_int(&r, 80), rng_f(&r), rng_int(&r, 2));
        else crewplay_off(0, 24 + rng_int(&r, 80));
        crewplay_pad(0, rng_int(&r, 2), rng_f(&r));
        render(0.03f);
        if (s_bad) break;
    }
    float left;
    const bool end = ends(20, &left);
    CHECK(!s_bad && end, "%d changes to a synth as it plays: always in bounds, and it ends", n);
}

static void files(void) {
    Crew c, d;
    crew_stock(1, &c);
    remove("build/x.vsy"), remove("build/x.vsy.new"), remove("build/x.vsy.bak");
    CHECK(crew_save("build/x.vsy", &c) && crew_load_file("build/x.vsy", &d) && !memcmp(&c, &d, sizeof(c)), "a synth is saved, and comes back");
    FILE *f = fopen("build/x.vsy", "r+b");
    fseek(f, 60, SEEK_SET);
    fputc(0x5A, f);
    fclose(f);
    CHECK(!crew_load_file("build/x.vsy", &d), "a damaged one isn't opened");
    uint8_t b[CREW_PACK_MAX];
    const int n = crew_pack(&c, b, sizeof(b));
    Rng r = {5};
    bool safe = true;
    for (int i = 0; i < 20000; i++) {  // any bytes at all
        uint8_t x[CREW_PACK_MAX];
        memcpy(x, b, sizeof(x));
        for (int k = 0; k < 4; k++) x[1 + rng_int(&r, n - 1)] = (uint8_t)rng_u32(&r);
        Crew e;
        if (crew_unpack(&e, x, n)) {
            Crew g = e;
            crew_clamp(&g);
            safe = safe && !memcmp(&g, &e, sizeof(g)) && e.wires <= CREW_WIRES;
        }
    }
    CHECK(safe, "nonsense in a file never gets into a synth");
}

static void cost(void) {
    Crew c;
    for (int i = 0; i < crew_stock_count(); i++) {
        crew_stock(i, &c);
        c.one[CREW_SPEAKER].flavour = 0;
        use(&c);
        for (int k = 0; k < 6; k++) crewplay_on(0, 48 + k * 4, 1, 0);
        const clock_t t = clock();
        render(4);
        printf("     %-13s %d creatures, six notes: %.1f%% of this PC's core\n", c.name, crew_count(&c), (double)(clock() - t) / CLOCKS_PER_SEC / 4 * 100);
    }
}

int main(void) {
    const clock_t t = clock();
    CHECK(morph_prepare(), "MORPH's waves: %.0f ms to make, on this PC", (double)(clock() - t) / CLOCKS_PER_SEC * 1000);
    the_rule();
    the_notes();
    watch_filter();
    slow_echo();
    release_paths();
#ifdef VM_CREW_HANDHELD
    pressure();
#if defined(VM_STUDIO_LIVE) && defined(VM_GAP_LOG)
    overlapping_releases();
    bend_offset();
#endif
#endif
    in_time();
    everything_works();
    morph();
    ready_made();
    surprises(300);
    tangles(6000);
    files();
    cost();
    printf(s_fail ? "%d PROBLEMS\n" : "crew: all good\n", s_fail);
    return s_fail != 0;
}
