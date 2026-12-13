// creature.c -- the sounds' mascots (the 3DS has one on every SYNTH tile and
// on its top screen): a shape with googly eyes that hops to its own track.

#include <math.h>
#include <stdlib.h>

#include "motif.h"
#include "phone.h"
#include "shapes.h"
#include "ui.h"

// Each track's hop: off the ground on every new note, squashed as it lands.
static struct {
    float last, y, v, squash;
} s_hop[TRACKS];

void creatures_step(void) {
    for (int k = 0; k < TRACKS; k++) {
        const float m = g_app.mix_meter[k], rise = m - s_hop[k].last;
        s_hop[k].last = m;
        if (rise > 0.05f && s_hop[k].y < 0.2f) s_hop[k].v = 0.12f + 0.08f * m;
        s_hop[k].squash *= 0.8f;
        if (s_hop[k].y <= 0 && s_hop[k].v <= 0) continue;
        s_hop[k].y += s_hop[k].v;
        s_hop[k].v -= 0.028f;
        if (s_hop[k].y <= 0) s_hop[k].y = s_hop[k].v = 0, s_hop[k].squash = 1;
    }
}

// They watch your finger; left alone, they look about.
void creature_look(float x, float y, int seed, float *lx, float *ly) {
    const Finger *near = NULL;
    for (int i = 0; i < FINGERS; i++)
        if (g_fingers[i].on && (!near || g_fingers[i].t >= near->t)) near = &g_fingers[i];
    if (near) {
        const float dx = near->x - x, dy = y - near->y, d = fmaxf(40, sqrtf(dx * dx + dy * dy));
        *lx = dx / d;
        *ly = dy / d;
    } else {
        *lx = sinf(g_tick * 0.031f + seed) * 0.8f;
        *ly = cosf(g_tick * 0.023f + seed) * 0.5f;
    }
}

// The motif's shape with more flesh on it: the 3DS's lines are too thin for a
// body this big. `fat` more all round (for the outline).
static void body(const Motif *m, float x, float y, float s, float fat, u32 c) {
    const float a = m->angle, th = s * 0.42f + 2 * fat;
    switch (m->kind) {
        case MO_SQUIGGLE: sh_squiggle(x, y, s * 1.7f + 2 * fat, s * 0.3f, a, th, 0, c); break;
        case MO_ZIGZAG: sh_zigzag(x, y, s * 1.6f + 2 * fat, s * 0.3f, a, th, 4, c); break;
        case MO_BAR: sh_bar(x, y, s * 1.8f + 2 * fat, s * 0.75f + 2 * fat, a, c); break;
        case MO_CROSS:
            sh_bar(x, y, s * 1.7f + 2 * fat, s * 0.55f + 2 * fat, a, c);
            sh_bar(x, y, s * 1.7f + 2 * fat, s * 0.55f + 2 * fat, a + 1.5708f, c);
            break;
        case MO_DOTS:
            for (int i = 0; i < 9; i++) {
                const float u = (i % 3 - 1) * s * 0.58f, v = (i / 3 - 1) * s * 0.58f, ca = cosf(a), sa = sinf(a);
                sh_circle(x + u * ca - v * sa, y + u * sa + v * ca, s * 0.27f + fat, c);
            }
            break;
        case MO_RING:
        case MO_CIRCLE: sh_circle(x, y, s * 0.8f + fat, c); break;
        case MO_BOLT: sh_bolt(x, y, s * 2.5f + 4 * fat, a + 1.8f, c); break;
        case MO_SPOT: sh_blob(x, y, s * 0.9f + fat, m->seed, c); break;
        default: sh_tri(x, y, s * 1.1f + 2 * fat, a, c); break;
    }
}

static void draw(int kind, int seed, float x, float y, float size, uint32_t rgb, float angle, float scale, bool asleep) {
    const Theme *t = ui_theme();
    int near_ink = 0;  // (a black one: lighter, or its outline doesn't show)
    for (int s = 0; s < 24; s += 8) near_ink += abs((int)((rgb >> s) & 0xFF) - (int)((t->ink >> s) & 0xFF));
    if (near_ink < 90) rgb = rgb_lerp(rgb, t->card, 0.35f);
    const Motif m = {.angle = angle, .kind = (uint8_t)kind, .seed = (uint32_t)seed * 31u + 7u};
    const float s = size * scale, edge = fminf(2.5f, fmaxf(1, size * 0.1f)), r = size * 0.27f, ey = y - size * 0.05f;
    if (size > 12) body(&m, x + edge * 1.3f, y + edge * 1.3f, s, edge, opaque(t->ink));
    body(&m, x, y, s, edge, opaque(t->ink));
    body(&m, x, y, s, 0, opaque(rgb));
    if (m.kind == MO_TRI_STRIPED || m.kind == MO_TRI_OUTLINE || m.kind == MO_TRI_DOTTED || m.kind == MO_RING)  // (a belly, so they differ)
        m.kind == MO_RING ? sh_circle(x, y, s * 0.5f, opaque(rgb_lerp(rgb, t->card, 0.5f))) : sh_tri(x, y, s * 0.62f, angle, opaque(rgb_lerp(rgb, t->card, 0.5f)));
    if (asleep || (g_tick + seed * 37) % 190 < 7) {  // lids down (or a blink)
        for (int side = -1; side <= 1; side += 2) {
            const float ex = x + side * r * 1.05f;
            sh_circle(ex, ey, r + edge * 0.6f, opaque(t->ink));
            sh_circle(ex, ey, r, opaque(rgb_lerp(rgb, t->card, 0.45f)));
            sh_rect(ex - r * 0.9f, ey + r * 0.2f, r * 1.8f, fmaxf(1, r * 0.22f), opaque(t->ink));
        }
        return;
    }
    float lx, ly;
    creature_look(x, y, seed, &lx, &ly);
    sh_eyes(x, ey, r, lx, ly, false, opaque(t->ink));
}

static int sound_motif(int sound) { return sound == -2 ? MO_BOLT : sound < 0 ? MO_CIRCLE : sound_get(sound)->motif; }

void critter(int kind, int seed, float x, float y, float size, uint32_t rgb, float energy, bool asleep) {
    const float sway = sinf(g_tick * (energy > 0 ? 0.15f : 0.05f) + seed);
    draw(kind, seed, x, y - energy * size * 0.5f, size, rgb, -1.5708f + (asleep ? 0.3f : sway * 0.15f),
         1 + 0.15f * energy + (asleep ? 0.04f * sinf(g_tick * 0.04f + seed) : 0), asleep);
}

void creature(int sound, float x, float y, float size, uint32_t rgb, bool lively) {
    const float sway = sinf(g_tick * (lively ? 0.15f : 0.05f) + sound);
    draw(sound_motif(sound), sound + 1, x, y + (lively ? sway * size * 0.15f : 0), size, rgb, -1.5708f + sway * 0.15f, 1 + (lively ? 0.15f * ui_bump() : 0), false);
}

int track_sound(int track) {
    return track == SHOTS ? -2 : track == DRUMS ? -1 : track == g_app.part ? g_app.sound : g_app.parts[track].sound;
}

int track_motif(int track) { return sound_motif(track_sound(track)); }

void snore(float x, float y, float size, uint32_t rgb) {
    for (int k = 0; k < 2; k++) {
        const float at = fmodf(g_tick * 0.008f + k * 0.5f, 1), w = 7 + 5 * at, zx = x + size * (0.9f + at * 0.8f), zy = y - size * (0.4f + at);
        const u32 c = rgba(rgb, (uint8_t)(255 * (1 - at)));
        sh_rect(zx, zy, w, 2, c);
        sh_rect(zx, zy + w, w, 2, c);
        sh_bar(zx + w / 2, zy + w / 2 + 1, w * 1.3f, 2, -0.7854f, c);
    }
}

void track_creature(int track, float x, float y, float size, uint32_t rgb) {
    const float m = fminf(1, g_app.mix_meter[track]), sway = sinf(g_tick * 0.05f + track);
    const bool asleep = ((g_app.seq.muted >> track) & 1u) && m < 0.05f;  // (you can still play it yourself)
    const float scale = 1 + 0.12f * m - 0.15f * s_hop[track].squash + (asleep ? 0.04f * sinf(g_tick * 0.04f) : 0);
    draw(sound_motif(track_sound(track)), track_sound(track) + 1, x, y - s_hop[track].y * size * 0.9f, size, rgb, -1.5708f + (asleep ? 0.3f : sway * 0.15f), scale, asleep);
    if (asleep && size >= 16) snore(x, y, size, ui_theme()->on_bg);
}

void band(float x, float w, float feet, float size) {
    for (int k = 0; k < TRACKS; k++) track_creature(k, x + w * (k + 0.5f) / TRACKS, feet - size * 0.95f, size, track_rgb(k));
}

// Nothing here yet: somebody's asleep in it.
void nobody(R r, const char *why) {
    const Theme *t = ui_theme();
    const float size = fminf(38, r.h * 0.16f), x = r.x + r.w / 2, y = r.y + r.h / 2 - size * 0.8f;
    sh_bar(x, y + size * 1.15f, size * 3, 3, 0, rgba(t->ink, 0x50));
    critter(MO_CIRCLE, 3, x, y, size, hue(1), 0, true);
    snore(x, y, size, t->ink);
    text(x, y + size * 1.15f + 24, 14, opaque(ink_on(t, t->card)), CENTER, r.w - 20, why);
}
