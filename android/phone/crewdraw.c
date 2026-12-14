// crewdraw.c -- the creatures a synth of your own is made of (crew.h): what
// each looks like, doing what its sound does. The studio (page_studio.c), the
// SOUND page and the little pictures in the list all draw them with this.

#include <math.h>
#include <stdlib.h>

#include "crewmorph.h"
#include "phone.h"
#include "shapes.h"

#define TURN 6.2831853f

// The theme's colours by number, without the ones that would be lost in the
// dark or on a card (some themes have black, and white).
uint32_t crew_hue(int i) {
    const Theme *t = ui_theme();
    uint32_t ok[THEME_PALETTE];
    int n = 0;
    for (int k = 0; k < THEME_PALETTE; k++) {
        int ink = 0, card = 0;
        for (int s = 0; s <= 16; s += 8) {
            ink += abs((int)(t->pal[k] >> s & 0xFF) - (int)(t->ink >> s & 0xFF));
            card += abs((int)(t->pal[k] >> s & 0xFF) - (int)(t->card >> s & 0xFF));
        }
        if (ink > 150 && card > 60) ok[n++] = t->pal[k];
    }
    return n ? ok[i % n] : t->card;
}

uint32_t crew_rgb(int kind) {
    static const uint8_t kHue[CR_KINDS] = {0, 0, 3, 1, 0, 4, 2, 3, 1, 4, 3, 0, 0};
    return crew_hue(kHue[kind]);
}
static uint32_t grey(void) { return rgb_lerp(ui_theme()->card, ui_theme()->ink, 0.45f); }

// What they stand on: the theme's sky with the lights down, so every one of them shows.
uint32_t crew_floor(void) {
    const Theme *t = ui_theme();
    return rgb_lerp(rgb_lerp(t->bg_a, t->bg_b, 0.4f), t->ink, 0.68f);
}

// How the current part's are doing, smoothed: up at once, down slowly.
const CrewWatch *crew_live(void) {
    static CrewWatch s;
    static unsigned at;
    static int part = -1;
    if (part == g_app.part && at == g_tick) return &s;
    if (part != g_app.part || g_tick - at > 1) s = (CrewWatch){0};
    part = g_app.part;
    at = g_tick;
    CrewWatch w;
    engine_watch_crew(g_app.part, &w);
    s.playing = w.playing;
    for (int i = 0; i < CREW_MAX; i++) {
        s.loud[i] += (w.loud[i] - s.loud[i]) * (w.loud[i] > s.loud[i] ? 0.6f : 0.15f);
        const int kind = part_crew()->one[i].kind;
        if (kind == CR_ECHO) s.at[i] = fmaxf(w.at[i], s.at[i] * 0.84f);
        else if (kind == CR_FILTER) s.at[i] += (w.at[i] - s.at[i]) * 0.46f;
        else s.at[i] = w.playing ? w.at[i] : s.at[i] * 0.85f;
    }
    return &s;
}

// One turn of SHAPER's wave (crewplay.c's shape(), near enough to see).
static float turn(int f, float p, float s) {
    if (f == 0) {
        const float c = 0.5f * (1 - s * 0.95f);
        return sinf(TURN * (p < c ? 0.5f * p / c : 0.5f + 0.5f * (p - c) / (1 - c)));
    }
    if (f == 1) return sinf(1.5708f * (1 + s * 6) * sinf(TURN * p));
    const float r = p * (1 + s * 7);
    return (1 - 2 * (r - floorf(r))) * (1 - p * p * p * p);
}

typedef struct {
    const CrewOne *o;
    float x, y, r, loud, at;
} Pose;

// MORPH is a flipbook: the page it's at in front, its wave for a hairline, and
// the next few fanned out behind. How far round the turn p is its hair, -1..1.
static float hair(const CrewOne *o, float p, float sweep) {
    const int16_t *w = morph_prepare() ? morph_level(o->flavour, 0.5f / 8) : NULL;  // (only as fine as there's room to see)
    const float y = w ? morph_at(w, p, sweep) : sinf(TURN * p);
    return y / (0.55f + 0.5f * fabsf(y));
}
static void page(const Pose *p, float x, float y, float sweep, float fat, u32 c) {
    const int n = p->r > 12 ? 40 : 16;
    const float w = p->r * 1.9f + 2 * fat, foot = y + p->r * 0.95f + fat, left = x - w / 2;
    float was = 0;
    for (int i = 0; i <= n; i++) {
        const float top = y - p->r * 0.62f - fat - p->r * 0.36f * hair(p->o, (float)(i % n) / n, sweep), at = left + w * i / n;
        if (i) sh_quad(at - w / n, was, at, top, at, foot, at - w / n, foot, c);
        was = top;
    }
}
static float swept(const Pose *p) { return fminf(1, fmaxf(0, p->o->knob[MORPH_SWEEP] + p->at)); }

static void box(float x, float y, float w, float h, float fat, u32 c) { sh_rect(x - w / 2 - fat, y - h / 2 - fat, w + 2 * fat, h + 2 * fat, c); }

// The outline of it, `fat` more all round.
static void outline(const Pose *p, float dx, float fat, u32 c) {
    const CrewOne *o = p->o;
    const float x = p->x + dx, y = p->y + dx, r = p->r;
    switch (o->kind) {
        case CR_SPEAKER: box(x, y, r * 1.9f, r * 2.2f, fat, c); break;
        case CR_PAD: box(x, y, r * 2.2f, r * 2.0f, fat, c); break;
        case CR_WAVE:
            if (o->flavour == 0) sh_tri(x, y + r * 0.22f, r * 1.22f + fat * 1.9f, -1.5708f, c);
            else if (o->flavour == 1) box(x, y, r * 1.75f, r * 1.75f, fat, c);
            else sh_circle(x, y, r * 0.98f + fat, c);
            break;
        case CR_NOISE:
            for (int i = 0; i < 4; i++) {
                const float j = p->loud > 0.02f ? p->loud * 0.6f * sinf((float)(g_tick * 7 + i * 5)) : 0;
                sh_bar(x, y, r * (2.05f + j) + 2 * fat, r * 0.62f + 2 * fat, i * 0.7854f + 0.2f, c);
            }
            break;
        case CR_SHAPER: {
            const int n = 64;
            const float spin = g_tick * 0.004f;
            float lx = 0, ly = 0;
            for (int i = 0; i <= n; i++) {
                const float a = (float)i / n * TURN + spin, q = r * (0.84f + 0.22f * turn(o->flavour, (float)(i % n) / n, o->knob[SHAPER_SHAPE])) + fat;
                const float px = x + cosf(a) * q, py = y + sinf(a) * q;
                if (i) C2D_DrawTriangle(x, y, c, lx, ly, c, px, py, c, 0.5f);
                lx = px, ly = py;
            }
            break;
        }
        case CR_MORPH: page(p, x, y, swept(p), fat, c); break;
        case CR_FILTER: box(x, y, r * 1.95f, r * 1.75f, fat, c); break;
        case CR_CRUNCH: {
            const float j = p->loud * r * 0.2f * sinf(g_tick * 2.1f);
            sh_bolt(x + j, y - j * 0.5f, r * 2.7f + 4 * fat, 0.25f, c);
            break;
        }
        case CR_WOBBLE: sh_squiggle(x + p->at * r * 0.25f, y, r * 2.0f + 2 * fat, r * 0.3f, 1.5708f, r * 0.62f + 2 * fat, g_tick * 0.02f, c); break;
        case CR_STEPPER: box(x, y, r * 3.6f, r * 2.1f, fat, c); break;
        case CR_PUFF: sh_circle(x, y, r * (0.74f + 0.42f * fminf(1, fmaxf(0, p->at))) + fat, c); break;
        default: sh_circle(x, y, r * 0.88f + fat, c); break;
    }
}

static void eyes(const Pose *p, float y, float q, bool asleep, uint32_t rgb) {
    const Theme *t = ui_theme();
    const float edge = fmaxf(0.8f, q * 0.22f);
    if (asleep || creature_blink(p->o->kind * 5 + (int)(p->o->y * 19))) {
        for (int side = -1; side <= 1; side += 2) {
            const float ex = p->x + side * q * 1.05f;
            sh_circle(ex, y, q + edge, opaque(t->ink));
            sh_circle(ex, y, q, opaque(rgb_lerp(rgb, t->card, 0.45f)));
            sh_rect(ex - q * 0.9f, y + q * 0.2f, q * 1.8f, fmaxf(1, q * 0.24f), opaque(t->ink));
        }
        return;
    }
    float lx, ly;
    creature_look(p->x, y, (int)p->o->kind * 5, &lx, &ly);
    sh_eyes(p->x, y, q * (1 + 0.25f * p->loud), lx, ly, false, opaque(t->ink));
}

void crew_one(const CrewOne *o, float x, float y, float r, float loud, float at, int look) {
    const Theme *t = ui_theme();
    const bool asleep = look == CREW_ASLEEP;
    const uint32_t rgb = look ? grey() : crew_rgb(o->kind);
    const u32 ink = opaque(t->ink), white = opaque(t->card);
    if (asleep) loud = at = 0, r *= 1 + 0.025f * sinf(g_tick * 0.04f + x);
    Pose p = {o, x, y - loud * r * 0.14f, r, loud, at};
    const float edge = fminf(2.5f, fmaxf(0.8f, r * 0.1f));
    if (r > 9) outline(&p, edge * 1.3f, edge, ink);
    if (o->kind == CR_ECHO)  // the ones that came before
        for (int i = 2; i > 0; i--) sh_circle(p.x - r * 0.34f * i * (1 + at), p.y, r * 0.72f, rgba(rgb, (uint8_t)(0xA0 - i * 0x30)));
    if (o->kind == CR_MORPH)  // the pages to come
        for (int i = 2; i > 0; i--) {
            const float s = fminf(1, swept(&p) + i * 0.14f), dx = r * 0.2f * i, dy = -r * 0.15f * i;
            page(&p, p.x + dx, p.y + dy, s, edge, ink);
            page(&p, p.x + dx, p.y + dy, s, 0, opaque(rgb_lerp(rgb, t->card, 0.3f * i)));
        }
    outline(&p, 0, edge, ink);
    outline(&p, 0, 0, opaque(rgb));
    x = p.x, y = p.y;
    float ey = y - r * 0.15f, q = r * 0.27f;
    switch (o->kind) {
        case CR_SPEAKER: {
            const float z = r * (0.52f + 0.24f * loud);
            ey = y - r * 0.68f, q = r * 0.24f;
            sh_circle(x, y + r * 0.34f, z + edge, ink);
            sh_circle(x, y + r * 0.34f, z, opaque(look ? rgb_lerp(rgb, t->card, 0.4f) : crew_hue(1)));
            sh_circle(x, y + r * 0.34f, z * 0.36f, ink);
            break;
        }
        case CR_PAD: {  // a pad with your finger on it
            ey = y - r * 0.62f, q = r * 0.22f;
            const float w = r * 1.9f, h = r * 1.15f, px = x - w / 2 + w * g_app.macro[0], py = y + r * 0.88f - h * g_app.macro[1];
            sh_rect(x - w / 2, y - r * 0.27f, w, h, ink);
            sh_rect(px - 0.5f, y - r * 0.27f, 1, h, white);
            sh_rect(x - w / 2, py - 0.5f, w, 1, white);
            sh_circle(px, py, r * 0.17f, opaque(crew_hue(0)));
            break;
        }
        case CR_WAVE: ey = y + (o->flavour == 0 ? r * 0.22f : -r * 0.12f); break;
        case CR_MORPH: {  // under its eyes, how far through the book it is
            const float w = r * 1.4f, h = fmaxf(1, r * 0.16f);
            ey = y + r * 0.06f, q = r * 0.25f;
            sh_rect(x - w / 2, y + r * 0.56f, w, h, ink);
            sh_rect(x - w / 2 + (w - r * 0.3f) * swept(&p), y + r * 0.56f - h * 0.5f, r * 0.3f, h * 2, white);
            break;
        }
        case CR_FILTER: {  // its mouth: how much it lets through
            const float open = r * (0.08f + 0.62f * fminf(1, fmaxf(0, o->knob[FILTER_CUT] + at)));
            ey = y - r * 0.42f, q = r * 0.24f;
            sh_rect(x - r * 0.65f, y + r * 0.05f, r * 1.3f, open, ink);
            if (open > r * 0.22f)
                for (int k = 0; k < 2; k++) sh_rect(x + (k ? r * 0.03f : -r * 0.33f), y + r * 0.05f, r * 0.3f, r * 0.14f, white);
            break;
        }
        case CR_STEPPER: {
            const int now = loud > 0.001f || at > 0 ? (int)at : -1;
            ey = y - r * 0.64f, q = r * 0.22f;
            sh_rect(x - r * 1.7f, y - r * 0.25f, r * 3.4f, r * 1.2f, ink);
            for (int i = 0; i < CREW_STEPS; i++) {
                const float h = fmaxf(1.5f, r * 1.1f * o->step[i] / 255.0f);
                sh_rect(x - r * 1.66f + i * r * 0.42f, y + r * 0.92f - h, r * 0.37f, h, i == now && !asleep ? white : opaque(o->step[i] ? rgb : rgb_lerp(t->ink, rgb, 0.35f)));
            }
            break;
        }
        default: break;
    }
    if (r > 4) eyes(&p, ey, q, asleep, rgb);
    if (asleep && r > 12) snore(x, y, r, ink_on(t, crew_floor()));
}

// --------------------------------------------------------------- wires

void wire_draw(const float (*pt)[2], int n, u32 c, float w, float buzz, float rate) {
    enum { SUB = 3, MOST = 64 };
    float p[MOST][2];
    int m = 0;
    for (int i = 0; i + 1 < n; i++) {
        const float dx = pt[i + 1][0] - pt[i][0], dy = pt[i + 1][1] - pt[i][1], d = fmaxf(1, sqrtf(dx * dx + dy * dy));
        for (int j = 0; j < SUB && m < MOST - 1; j++) {
            const float u = (float)j / SUB, t = (i + u) / (n - 1), o = sinf(t * 10 - g_tick * rate) * buzz * sinf(t * 3.1416f);
            p[m][0] = pt[i][0] + dx * u - dy / d * o;
            p[m++][1] = pt[i][1] + dy * u + dx / d * o;
        }
    }
    p[m][0] = pt[n - 1][0], p[m++][1] = pt[n - 1][1];
    const u32 ink = opaque(ui_theme()->ink);
    for (int pass = 0; pass < 2; pass++) {
        const u32 k = pass ? c : ink;
        const float t = pass ? w : w + 4;
        for (int i = 0; i < m; i++) {
            if (t > 3) sh_circle(p[i][0], p[i][1], t / 2, k);
            if (i) C2D_DrawLine(p[i - 1][0], p[i - 1][1], k, p[i][0], p[i][1], k, t, 0.5f);
        }
    }
}

void crew_place(R f, float r, float x, float y, float *px, float *py) {
    const float side = r * 2.0f, top = r * 1.35f, foot = r * 2.75f;
    *px = f.x + side + x * (f.w - 2 * side);
    *py = f.y + top + y * (f.h - top - foot);
}

// The whole crew, small: no knobs. Over a stage (live) it plays.
float wire_activity(const CrewWatch *w, int from) {
    if (from == CREW_PAD) return w->playing ? 0.35f : 0;
    return fminf(1, w->loud[from] * 2.5f);
}

void crew_picture(const Crew *c, R f, bool live) {
    const float r = fminf(f.w / 12, f.h / 9.5f);
    const CrewWatch *w = live ? crew_live() : NULL;
    const uint16_t fed = crew_fed(c);
    float at[CREW_MAX][2];
    Crew all = *c;
    crew_spread(&all);
    for (int i = 0; i < CREW_MAX; i++) crew_place(f, r, all.one[i].x, all.one[i].y, &at[i][0], &at[i][1]);
    for (int i = 0; i < c->wires; i++) {
        const CrewWire *q = &c->wire[i];
        const bool idle = crew_job(c->one[q->from].kind) == CREW_CHANGES && !((fed >> q->from) & 1u);
        const float x0 = at[q->from][0] + r * 0.6f, y0 = at[q->from][1] + r * 0.5f, x1 = at[q->to][0] - r * 0.6f, y1 = at[q->to][1] + r * 0.5f;
        const float sag = r * 0.8f + 0.1f * fabsf(x1 - x0);
        float pt[9][2];
        for (int k = 0; k < 9; k++) {
            const float t = k / 8.0f;
            pt[k][0] = x0 + (x1 - x0) * t;
            pt[k][1] = y0 + (y1 - y0) * t + 4 * sag * t * (1 - t);
        }
        wire_draw((const float(*)[2])pt, 9, opaque(idle ? grey() : crew_rgb(c->one[q->from].kind)), fmaxf(1.2f, r * (0.1f + 0.22f * q->amount)), live && !idle ? wire_activity(w, q->from) * r * 0.14f : 0, 0.12f);
    }
    for (int i = 0; i < CREW_MAX; i++) {
        const CrewOne *o = &c->one[i];
        if (o->kind == CR_NONE) continue;
        const bool hungry = (crew_job(o->kind) == CREW_CHANGES || i == CREW_SPEAKER) && !((fed >> i) & 1u);
        crew_one(o, at[i][0], at[i][1], r, live ? w->loud[i] : 0, live ? w->at[i] : 0, hungry ? CREW_ASLEEP : CREW_AWAKE);
    }
}
