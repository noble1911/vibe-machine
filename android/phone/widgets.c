// widgets.c -- see widgets.h.

#include "widgets.h"

#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "motif.h"
#include "phone.h"  // (the creatures)
#include "shapes.h"
#include "vm_android.h"

#define MOVED_DP 9.0f       // further than this and a tap is a drag
#define HOLD_FRAMES 28      // a long press
#define DOUBLE_TAP_FRAMES 20
#define SHADOW 3.0f

// ------------------------------------------------------------- rectangles

R cut_top(R *r, float h, float gap) {
    const R c = {r->x, r->y, r->w, h};
    r->y += h + gap;
    r->h -= h + gap;
    return c;
}
R cut_bottom(R *r, float h, float gap) {
    r->h -= h + gap;
    return (R){r->x, r->y + r->h + gap, r->w, h};
}
R cut_left(R *r, float w, float gap) {
    const R c = {r->x, r->y, w, r->h};
    r->x += w + gap;
    r->w -= w + gap;
    return c;
}
R cut_right(R *r, float w, float gap) {
    r->w -= w + gap;
    return (R){r->x + r->w + gap, r->y, w, r->h};
}
R col(R r, int n, int i, float gap) {
    const float w = (r.w - gap * (n - 1)) / n;
    return (R){r.x + i * (w + gap), r.y, w, r.h};
}
R row(R r, int n, int i, float gap) {
    const float h = (r.h - gap * (n - 1)) / n;
    return (R){r.x, r.y + i * (h + gap), r.w, h};
}

// ---------------------------------------------------------------- fingers

Finger g_fingers[FINGERS];
unsigned g_tick;

// What the touchscreen said since the last frame. A finger that came and
// went between two frames still gets its frame down.
typedef struct {
    bool on, fresh, lifted;
    int32_t id;
    float x, y;
} Raw;
static Raw s_raw[FINGERS];
static int s_layer, s_top_layer;

void touch_down(int32_t id, float x, float y) {
    for (int i = 0; i < FINGERS; i++)
        if (!s_raw[i].on) {
            s_raw[i] = (Raw){true, true, false, id, x, y};
            return;
        }
}
static Raw *raw_of(int32_t id) {
    for (int i = 0; i < FINGERS; i++)
        if (s_raw[i].on && !s_raw[i].lifted && s_raw[i].id == id) return &s_raw[i];
    return NULL;
}
void touch_move(int32_t id, float x, float y) {
    Raw *r = raw_of(id);
    if (r) r->x = x, r->y = y;
}
void touch_up(int32_t id) {
    Raw *r = raw_of(id);
    if (r) r->lifted = true;
}
void touch_all_up(void) {
    for (int i = 0; i < FINGERS; i++) s_raw[i].lifted = true;
}

void touch_frame_begin(float dp) {
    g_tick++;
    s_layer = 0;
    for (int i = 0; i < FINGERS; i++) {
        Raw *r = &s_raw[i];
        Finger *f = &g_fingers[i];
        if (!r->on) {
            f->on = false;
            continue;
        }
        const float x = r->x / dp, y = r->y / dp;
        if (r->fresh) {
            r->fresh = false;
            *f = (Finger){.on = true, .id = r->id, .x = x, .y = y, .x0 = x, .y0 = y, .px = x, .py = y, .down = true, .t = g_tick};
            continue;  // (lifted already? then that's the next frame)
        }
        f->down = false;
        f->px = f->x;
        f->py = f->y;
        f->x = x;
        f->y = y;
        if (fabsf(x - f->x0) > MOVED_DP || fabsf(y - f->y0) > MOVED_DP) f->moved = true;
        f->up = r->lifted;
    }
}

void touch_frame_end(void) {
    for (int i = 0; i < FINGERS; i++) {
        Finger *f = &g_fingers[i];
        if (!f->on) continue;
        if (f->owner == 0) f->owner = -1;  // it went down on nothing: it stays nobody's
        if (f->up) f->on = false, s_raw[i] = (Raw){0};
    }
}

void w_layer(int layer) { s_layer = layer; }
void w_open_layer(int layer) { s_top_layer = layer; }

Finger *claim(int id, R r) {
    if (s_layer != s_top_layer) return NULL;
    for (int i = 0; i < FINGERS; i++) {
        Finger *f = &g_fingers[i];
        if (f->on && f->down && f->owner == 0 && in_rect(r, f->x, f->y)) {
            f->owner = id;
            return f;
        }
    }
    return NULL;
}

Finger *held(int id) {
    for (int i = 0; i < FINGERS; i++)
        if (g_fingers[i].on && g_fingers[i].owner == id) return &g_fingers[i];
    return NULL;
}

// --------------------------------------------------------------- drawing

uint32_t hue(int i) {
    const Theme *t = ui_theme();
    for (int k = 0; k < THEME_PALETTE; k++) {
        const uint32_t c = t->pal[(i + k) % THEME_PALETTE];
        int d = 0;
        for (int s = 0; s <= 16; s += 8) d += abs((int)(c >> s & 0xFF) - (int)(t->card >> s & 0xFF));
        if (d > 60) return c;
    }
    return t->ink;
}

uint32_t track_rgb(int track) { return hue(track * 2 + 1); }

// The font's em is 27.6 units at scale 1, its capitals' middle 14.2 down.
void text(float x, float cy, float size, u32 c, Align a, float max_w, const char *s) {
    float k = size / 27.6f;
    if (max_w > 0.0f) {
        const float w = gfx_android_text_width(s, k);
        if (w > max_w) k *= max_w / w;
    }
    const u32 f = a == CENTER ? C2D_AlignCenter : a == RIGHT ? C2D_AlignRight : 0;
    const float y = cy - 14.2f * k;
    ui_text(x, y, k, c, f, "%s", s);
}
void textf(float x, float cy, float size, u32 c, Align a, float max_w, const char *fmt, ...) {
    char buf[96];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    text(x, cy, size, c, a, max_w, buf);
}

void card(R r, uint32_t face, bool sunk) {
    const Theme *t = ui_theme();
    const float d = sunk ? SHADOW * 0.7f : 0.0f;
    sh_card(r.x + d, r.y + d, r.w - SHADOW, r.h - SHADOW, opaque(face), opaque(t->ink), sunk ? 0.0f : SHADOW);
}
#define PANEL_TOP(label) ((label) ? 18.0f : 3.0f)
#define PANEL_FOOT 3.0f  // (and the controls' own shadows)
#define PANEL_GAP 8.0f
R panel(R all, const char *label) {
    const Theme *t = ui_theme();
    const float top = PANEL_TOP(label);
    if (label) {
        const float w = fminf(all.w, gfx_android_text_width(label, 10 / 27.6f) + 14);
        sh_rect(all.x + w, all.y + 7, all.w - w - 3, 2, rgba(t->on_bg, 0x70));
        flat(rect(all.x, all.y + 1, w, 14), t->ink, t->ink);
        text(all.x + w / 2, all.y + 8, 10, opaque(ink_on(t, t->ink)), CENTER, w - 10, label);
    }
    return rect(all.x, all.y + top, all.w, all.h - top - PANEL_FOOT);
}
R section(R *page, float h, const char *label) { return panel(cut_top(page, h + PANEL_TOP(label) + PANEL_FOOT, PANEL_GAP), label); }
R section_bottom(R *page, float h, const char *label) { return panel(cut_bottom(page, h + PANEL_TOP(label) + PANEL_FOOT, PANEL_GAP), label); }

void corner(R r, uint32_t rgb) {
    const float s = fminf(14, r.h * 0.36f), x = r.x + r.w - SHADOW - 2, y = r.y + r.h - SHADOW - 2;
    const u32 c = opaque(rgb);
    C2D_DrawTriangle(x, y - s, c, x, y, c, x - s, y, c, 0.5f);
}
void flat(R r, uint32_t face, uint32_t edge) {
    sh_rect(r.x, r.y, r.w, r.h, opaque(edge));
    sh_rect(r.x + 1.5f, r.y + 1.5f, r.w - 3, r.h - 3, opaque(face));
}

void clip(R r) { gfx_android_clip(r.x, r.y, r.w, r.h); }
void unclip(void) { gfx_android_unclip(); }

#define BURSTS 96
static Motif s_burst[BURSTS];
static int s_burst_at;
static Rng s_rng = {77};

void burst(float x, float y, int n, float size) {
    while (n-- > 0) {
        Motif *m = &s_burst[s_burst_at++ % BURSTS];
        *m = motif_random(&s_rng, ui_theme(), x, y, size * 0.6f, size, MO_PUNCHY);
        const float a = rng_range(&s_rng, 0.0f, 6.283f), v = rng_range(&s_rng, 1.2f, 4.0f);
        m->vx = cosf(a) * v;
        m->vy = sinf(a) * v - 0.8f;
        m->spin *= 4.0f;
        m->life = m->max_life = 22 + rng_int(&s_rng, 14);
    }
}

void bursts_draw(void) {
    for (int i = 0; i < BURSTS; i++) {
        Motif *m = &s_burst[i];
        if (m->life <= 0) continue;
        const float k = m->life / (float)m->max_life;
        motif_draw(m, 0, 0.5f + 0.5f * k, (uint8_t)(255 * k), ui_theme()->ink, 1.5f);
        motif_step(m, 0, 0);
    }
}

void icon(Icon i, float cx, float cy, float s, u32 c, u32 back) {
    const float h = s * 0.5f, th = s * 0.13f;
    switch (i) {
        case IC_PLAY: sh_tri(cx - h * 0.1f, cy, h, 0.0f, c); break;
        case IC_STOP: sh_rect(cx - h * 0.7f, cy - h * 0.7f, h * 1.4f, h * 1.4f, c); break;
        case IC_REC: sh_circle(cx, cy, h * 0.75f, c); break;
        case IC_PLUS: sh_rect(cx - th / 2, cy - h * 0.7f, th, h * 1.4f, c);  // and the bar of the minus
        // fall through
        case IC_MINUS: sh_rect(cx - h * 0.7f, cy - th / 2, h * 1.4f, th, c); break;
        case IC_LEFT: sh_tri(cx + h * 0.15f, cy, h * 0.8f, 3.14159f, c); break;
        case IC_RIGHT: sh_tri(cx - h * 0.15f, cy, h * 0.8f, 0.0f, c); break;
        case IC_UP: sh_tri(cx, cy + h * 0.15f, h * 0.8f, -1.5708f, c); break;
        case IC_DOWN: sh_tri(cx, cy - h * 0.15f, h * 0.8f, 1.5708f, c); break;
        case IC_UNDO:
        case IC_REDO: {  // a hooked arrow
            const float d = i == IC_UNDO ? 1.0f : -1.0f;
            sh_tri(cx - d * h * 0.55f, cy - h * 0.25f, h * 0.5f, d > 0 ? 3.14159f : 0.0f, c);
            const float x0 = cx - d * h * 0.5f, x1 = cx + d * h * 0.7f;
            sh_rect(x0 < x1 ? x0 : x1, cy - h * 0.25f - th / 2, fabsf(x1 - x0), th, c);
            sh_rect(x1 - (d > 0 ? th : 0), cy - h * 0.25f, th, h * 0.95f, c);
            sh_rect(d > 0 ? cx - h * 0.2f : x1, cy + h * 0.7f - th, h * 0.9f, th, c);
            break;
        }
        case IC_DICE:
            sh_rect(cx - h * 0.8f, cy - h * 0.8f, h * 1.6f, h * 1.6f, c);
            for (int p = -1; p <= 1; p++) sh_circle(cx + p * h * 0.45f, cy + p * h * 0.45f, h * 0.17f, back);
            sh_circle(cx + h * 0.45f, cy - h * 0.45f, h * 0.17f, back);
            sh_circle(cx - h * 0.45f, cy + h * 0.45f, h * 0.17f, back);
            break;
        case IC_CLEAR:
        case IC_CLOSE:
            sh_bar(cx, cy, h * 1.5f, th * 1.3f, 0.7854f, c);
            sh_bar(cx, cy, h * 1.5f, th * 1.3f, -0.7854f, c);
            break;
        case IC_REWIND:
            sh_rect(cx - h * 0.75f, cy - h * 0.6f, th, h * 1.2f, c);
            sh_tri(cx + h * 0.25f, cy, h * 0.75f, 3.14159f, c);
            break;
        case IC_PADS:
            for (int b = 0; b < 4; b++) sh_rect(cx - h * 0.8f + (b & 1) * h * 0.9f, cy - h * 0.8f + (b >> 1) * h * 0.9f, h * 0.7f, h * 0.7f, c);
            break;
        case IC_GRID:
            for (int b = 0; b < 9; b++)
                if (b != 1 && b != 5 && b != 6)
                    sh_rect(cx - h * 0.85f + (b % 3) * h * 0.6f, cy - h * 0.85f + (b / 3) * h * 0.6f, h * 0.48f, h * 0.48f, c);
            break;
        case IC_WAVE: sh_squiggle(cx, cy, s * 0.95f, s * 0.24f, 0, s * 0.14f, g_tick * 0.04f, c); break;
        case IC_BOLT: sh_bolt(cx, cy, s, 0.25f, c); break;
        case IC_FADERS:
            for (int b = 0; b < 3; b++) {
                const float x = cx + (b - 1) * h * 0.65f, ky = cy + h * (b == 0 ? 0.3f : b == 1 ? -0.4f : 0.05f);
                sh_rect(x - th * 0.35f, cy - h * 0.8f, th * 0.7f, h * 1.6f, c);
                sh_rect(x - h * 0.25f, ky - th * 0.8f, h * 0.5f, th * 1.6f, c);
            }
            break;
        case IC_TAPE:
            sh_rect(cx - h, cy - h * 0.65f, h * 2, h * 1.3f, c);
            sh_circle(cx - h * 0.42f, cy - h * 0.05f, h * 0.27f, back);
            sh_circle(cx + h * 0.42f, cy - h * 0.05f, h * 0.27f, back);
            break;
        case IC_FLOPPY: sh_floppy(cx - h * 0.8f, cy - h * 0.8f, h * 1.6f, back, back, c); break;
    }
}

// --------------------------------------------------------------- controls

static bool over(const Finger *f, R r) {  // (with slack: a thumb rolls as it lifts)
    return in_rect(inset(r, -10.0f), f->x, f->y);
}

// 0 nothing, 1 a finger is on it, 2 just touched, 3 just let go on it
static int press(int id, R r) {
    const Finger *f = claim(id, r);
    if (f) return 2;
    f = held(id);
    if (!f || !over(f, r)) return 0;
    return f->up ? 3 : 1;
}

static uint32_t lit(uint32_t face) { return rgb_lerp(face, 0xFFFFFF, 0.35f); }

static void sticker(R r, uint32_t face, int on, bool down, const char *label, int ic) {
    const Theme *t = ui_theme();
    const bool sunk = on == ON || down;
    const uint32_t f = down ? lit(face) : on ? face : t->card;
    card(r, f, sunk);
    if (!on && !down) corner(r, face);
    const float d = sunk ? SHADOW * 0.7f : 0.0f, cx = r.x + (r.w - SHADOW) / 2 + d, cy = r.y + (r.h - SHADOW) / 2 + d;
    const u32 ink = opaque(ink_on(t, f));
    const float size = fminf(15.0f, r.h * 0.42f);
    if (label) text(cx, cy, size, ink, CENTER, r.w - SHADOW - 8, label);
    else icon((Icon)ic, cx, cy, fminf(22.0f, fminf(r.w, r.h) * 0.55f), ink, opaque(f));
}

static bool press_sticker(int id, R r, uint32_t face, int on, const char *label, int ic, bool now) {
    const int p = press(id, r);
    sticker(r, face, on, p == 1 || p == 2, label, ic);
    return now ? p == 2 : p == 3;
}
bool button(int id, R r, uint32_t face, int on, const char *label) { return press_sticker(id, r, face, on, label, 0, false); }
bool button_now(int id, R r, uint32_t face, int on, const char *label) { return press_sticker(id, r, face, on, label, 0, true); }
bool spot_button(int id, R r, uint32_t face, int on, bool now, const char *label, Spot *at) {
    const Theme *t = ui_theme();
    const bool hit = press_sticker(id, r, face, on, "", 0, now);
    const Finger *f = held(id);
    const bool down = f && over(f, r), sunk = on == ON || down;
    const uint32_t bg = down ? lit(face) : on ? face : t->card;
    const float d = sunk ? SHADOW * 0.7f : 0.0f, size = fminf(11.0f, (r.h - SHADOW) * 0.34f);
    const float x = r.x + size + 7 + d, y = r.y + (r.h - SHADOW) / 2 + d;
    *at = (Spot){x, y, size, on || down ? t->card : face};
    const float x0 = x + size + 3, x1 = r.x + r.w - SHADOW - 5 + d;
    text((x0 + x1) / 2, y, fminf(14.0f, r.h * 0.42f), opaque(ink_on(t, bg)), CENTER, x1 - x0, label);
    return hit;
}
bool creature_button(int id, R r, uint32_t face, int on, int sound, int track, const char *label) {
    Spot s;
    const bool hit = spot_button(id, r, face, on, track >= 0, label, &s);
    if (track >= 0) track_creature(track, s.x, s.y + s.size * 0.15f, s.size, s.rgb);
    else creature(sound, s.x, s.y, s.size, s.rgb, on == ON);
    return hit;
}
bool icon_button(int id, R r, uint32_t face, int on, Icon ic) { return press_sticker(id, r, face, on, NULL, ic, false); }
bool icon_button_now(int id, R r, uint32_t face, int on, Icon ic) { return press_sticker(id, r, face, on, NULL, ic, true); }

bool icon_repeat(int id, R r, uint32_t face, Icon ic) {
    const int p = press(id, r);
    sticker(r, face, ACT, p == 1 || p == 2, NULL, ic);
    if (p == 2) return true;
    const Finger *f = p == 1 ? held(id) : NULL;
    const unsigned age = f ? g_tick - f->t : 0;
    return age > 24 && age % (age > 100 ? 2 : 4) == 0;
}

int hold_button(int id, R r, uint32_t face, int on, const char *label) {
    const int p = press(id, r);
    sticker(r, face, on, p == 1 || p == 2, label, 0);
    Finger *f = held(id);
    if (!f || !p) return 0;
    const unsigned age = g_tick - f->t;
    if (p == 1 && f->i == 0) {
        if (age > 8) {  // filling up
            const float k = (age - 8) / (float)(HOLD_FRAMES - 8);
            sh_rect(r.x + 4, r.y + r.h - 9, (r.w - 8) * (k > 1 ? 1 : k), 4, opaque(ui_theme()->ink));
        }
        if (age >= HOLD_FRAMES) {
            f->i = 1;  // done: the release does nothing
            return 2;
        }
    }
    return p == 3 && f->i == 0 ? 1 : 0;
}

// The look of the 3DS's sliders: a solid fill with a pattern in it, an ink
// edge where it ends, and a triangle pointing there. The pattern stays still
// as the fill moves, so all of it is drawn and the rest covered up.
static void pattern_fill(R i, float x0, float y0, float x1, float y1, uint32_t face, int pat, float strength) {
    const Theme *t = ui_theme();
    const u32 back = opaque(t->card);
    sh_rect_pattern(i.x, i.y, i.w, i.h, opaque(rgb_lerp(t->card, face, strength)), (FillPattern)(pat & 3), rgba(t->ink, (uint8_t)(0x50 * strength)));
    sh_rect(i.x, i.y, x0 - i.x, i.h, back);
    sh_rect(x1, i.y, i.x + i.w - x1, i.h, back);
    sh_rect(x0, i.y, x1 - x0, y0 - i.y, back);
    sh_rect(x0, y1, x1 - x0, i.y + i.h - y1, back);
}

// A name or a value on a little card, so it reads over any pattern. x: its
// left edge, or its right one.
static void tag(float x, float cy, float size, bool right, float max_w, const char *s) {
    const Theme *t = ui_theme();
    const float tw = fminf(gfx_android_text_width(s, size / 27.6f), max_w - 10), w = tw + 10, h = size + 5;
    const float x0 = right ? x - w : x;
    sh_rect(x0 - 1.5f, cy - h / 2 - 1.5f, w + 3, h + 3, opaque(t->ink));
    sh_rect(x0, cy - h / 2, w, h, opaque(t->card));
    text(x0 + w / 2, cy, size, opaque(ink_on(t, t->card)), CENTER, w - 6, s);
}

static bool slide(int id, R r, uint32_t face, float *v, const char *label, const char *value, bool mid) {
    const Theme *t = ui_theme();
    claim(id, r);
    const Finger *f = held(id);
    const float x = r.x + 2, w = r.w - SHADOW - 4;
    bool set = false;
    if (f && !f->up) {
        const float nv = (f->x - x - 4) / (w - 8);
        *v = nv < 0 ? 0 : nv > 1 ? 1 : nv;
        if (mid && fabsf(*v - 0.5f) < 0.03f) *v = 0.5f;
        set = true;
    }
    card(r, t->card, false);
    const R i = {x, r.y + 2, w, r.h - SHADOW - 4};
    const float at = i.x + i.w * *v, from = mid ? i.x + i.w / 2 : i.x;
    const u32 ink = opaque(t->ink);
    pattern_fill(i, fminf(at, from), i.y, fmaxf(at, from), i.y + i.h, f ? lit(face) : face, id + (id >> 10), 1);
    if (mid) sh_rect(from - 0.5f, i.y, 1, i.h, rgba(t->ink, 0x60));
    const float line = fminf(fmaxf(at - 1.25f, i.x), i.x + i.w - 2.5f);
    sh_rect(line, i.y, 2.5f, i.h, ink);
    const float cy = i.y + i.h / 2, size = fminf(13.0f, i.h * 0.42f);
    if (label) tag(i.x + 6, cy, size, false, w * 0.55f, label);
    if (value && value[0]) tag(i.x + i.w - 6, cy, size, true, w * 0.4f, value);
    // The pointer, on the edge: over the tags, and bigger while it's dragged.
    const float big = f ? 9 : 7, px = fminf(fmaxf(at, i.x + 5), i.x + i.w - 5);
    sh_tri(px, i.y + big * 0.3f, big + 2.5f, 1.5708f, ink);
    sh_tri(px, i.y + big * 0.3f - 0.5f, big - 0.5f, 1.5708f, opaque(face));
    return set;
}
bool slider(int id, R r, uint32_t face, float *v, const char *label, const char *value) { return slide(id, r, face, v, label, value, false); }
bool slider_mid(int id, R r, uint32_t face, float *v, const char *label, const char *value) { return slide(id, r, face, v, label, value, true); }

float fader_y(R r, float v) { return r.y + 13 + (r.h - SHADOW - 26) * (1.0f - v); }
bool fader(int id, R r, uint32_t face, float *v, float def, float meter, bool dim) {
    static int last_id;
    static unsigned last_tap;
    const Theme *t = ui_theme();
    Finger *f = claim(id, r);
    bool set = false;
    const float h = r.h - SHADOW - 4, travel = h - 22;
    if (f) {
        f->v = *v;
        if (last_id == id && g_tick - last_tap < DOUBLE_TAP_FRAMES) {
            *v = f->v = def;
            set = true;
        }
        last_id = id;
        last_tap = g_tick;
    }
    f = held(id);
    if (f && f->moved) {
        const float nv = f->v + (f->y0 - f->y) / travel;
        *v = nv < 0 ? 0 : nv > 1 ? 1 : nv;
        set = true;
    }
    card(r, t->card, false);
    const float x = r.x + 2, y = r.y + 2, w = r.w - SHADOW - 4;
    const float cy = y + 11 + travel * (1.0f - *v);
    pattern_fill(rect(x, y, w, h), x, cy, x + w, y + h, face, id, dim ? 0.3f : 1);
    // The meter: a column of lights, the top two running hot.
    const R m = {x + w / 2 - 6, y + 6, 12, h - 12};
    const int segs = (int)(m.h / 9), on = (int)((meter > 1 ? 1 : meter) * segs + 0.5f);
    sh_rect(m.x - 1.5f, m.y - 1.5f, m.w + 3, m.h + 3, opaque(t->ink));
    for (int s = 0; s < segs; s++) {
        const uint32_t c = s >= segs - 2 ? hue(0) : lit(face);
        sh_rect(m.x, m.y + m.h - (s + 1) * m.h / segs + 1, m.w, m.h / segs - 1.5f, opaque(rgb_lerp(t->ink, c, s >= on ? 0.22f : dim ? 0.5f : 1)));
    }
    const float dy = y + 11 + travel * (1.0f - def);
    sh_rect(x + 5, dy - 0.75f, w - 10, 1.5f, rgba(t->ink, 0x60));  // where def is
    const R cap = {x + 4, cy - 11, w - 8, 22};
    const uint32_t cf = f ? lit(face) : dim ? t->card : face;
    flat(cap, cf, t->ink);
    sh_rect(cap.x + 4, cy - 1, cap.w - 8, 2, opaque(ink_on(t, cf)));
    return set;
}

bool xy_pad(int id, R r, float *x, float *y, bool *lifted) {
    claim(id, r);
    const Finger *f = held(id);
    if (lifted) *lifted = f && f->up;
    if (!f) return false;
    const R i = inset(r, 14);
    const float nx = (f->x - i.x) / i.w, ny = 1.0f - (f->y - i.y) / i.h;
    *x = nx < 0 ? 0 : nx > 1 ? 1 : nx;
    *y = ny < 0 ? 0 : ny > 1 ? 1 : ny;
    return true;
}

int list(int id, R r, Scroll *s, int n, float row_h, void (*draw)(int i, R r, bool pressed)) {
    claim(id, r);
    const Finger *f = held(id);
    int tapped = -1, pressed = -1;
    if (f) {
        const int i = (int)floorf((f->y - r.y + s->y) / row_h);
        if (f->moved) {
            s->v = f->py - f->y;
            s->y += s->v;
        } else if (i >= 0 && i < n) {
            if (f->up) tapped = i;
            else if (g_tick - f->t > 3) pressed = i;
        }
    } else {
        s->y += s->v;
        s->v *= 0.93f;
    }
    const float max = n * row_h > r.h ? n * row_h - r.h : 0.0f;
    if (s->y > max) s->y = max, s->v = 0;
    if (s->y < 0) s->y = 0, s->v = 0;
    clip(r);
    for (int i = (int)(s->y / row_h); i < n && i * row_h - s->y < r.h; i++)
        draw(i, rect(r.x, r.y + i * row_h - s->y, r.w, row_h), i == pressed);
    unclip();
    if (max > 0) {  // where you are in it
        const float bh = r.h * r.h / (n * row_h);
        sh_rect(r.x + r.w - 3, r.y + (r.h - bh) * (s->y / max), 3, bh, rgba(ui_theme()->ink, 0x90));
    }
    return tapped;
}

void scroll_to(Scroll *s, int i, float row_h, float view_h) {
    if (i * row_h < s->y) s->y = i * row_h;
    if ((i + 1) * row_h > s->y + view_h) s->y = (i + 1) * row_h - view_h;
}
