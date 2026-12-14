// creature.c -- the sounds' mascots (the 3DS has one on every SYNTH tile and
// on its top screen): a shape with googly eyes that hops to its own track.

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "mascot.h"
#include "vm_android.h"
#include "motif.h"
#include "phone.h"
#include "shapes.h"
#include "ui.h"

// A hop is measured in body radii. Only the face and body move, never the controls.
typedef struct {
    float last, y, v, squash, pulse, lag, angle, shimmy;
    int sound, age;
} Hop;
static Hop s_hop[TRACKS];
static int s_soloist = -1;
static unsigned s_glance;

void creatures_step(void) {
    const unsigned attacks = engine_take_attacks();
    float strongest = 0;
    for (int k = 0; k < TRACKS; k++) {
        Hop *h = &s_hop[k];
        const int sound = track_sound(k);
        if (h->sound != sound) *h = (Hop){.sound = sound, .age = 100};
        const char *name = sound < 0 ? "" : sound_get(sound)->name;
        const bool bass = !strcmp(name, "BOOM") || !strcmp(name, "REESE");
        const bool pad = !strcmp(name, "STRINGS") || !strcmp(name, "BREEZE");
        const bool pluck = !strcmp(name, "PLUCK") || !strcmp(name, "MALLET");
        const bool chip = !strcmp(name, "CHIP");
        const bool bell = !strcmp(name, "BELL");
        const bool piano = !strcmp(name, "E.PIANO");
        const bool short_hit = k == DRUMS || chip;
        const float m = fminf(1, g_app.mix_meter[k]), rise = m - h->last;
        const bool hit = (attacks >> k) & 1u;
        h->last = m;
        h->squash *= 0.72f;
        h->pulse *= 0.74f;
        if (h->age < 1000) h->age++;
        if (hit || (rise > 0.09f && h->age > 5)) {
            h->age = 0;
            h->pulse = 1;
            const float kick = short_hit ? 0.15f : bass ? 0.11f : pad ? 0.07f :
                               pluck ? 0.20f : k == SHOTS ? 0.22f : bell ? 0.10f : piano ? 0.085f : 0.15f;
            // A rapid second attack can interrupt a descent without stacking jumps.
            if (h->y < 0.12f) h->v = kick * (0.84f + 0.24f * m);
            else if (h->v < 0) h->v *= 0.45f;
            if (m > strongest && g_tick - s_glance > 48) {
                strongest = m;
                s_soloist = k;
            }
        }
        const float before = h->y;
        h->y += h->v;
        h->v -= short_hit ? 0.055f : pad ? 0.010f : pluck ? 0.037f : bass ? 0.036f : 0.029f;
        if (h->y <= 0) {
            if (before > 0) h->squash = bass ? 1.0f : pad ? 0.28f : 0.72f;
            h->y = h->v = 0;
        }
        h->lag = h->lag * 0.56f + (h->y - before) * 0.36f;
        h->angle = sinf(g_tick * 0.05f + k) * 0.12f;
        if (chip) h->angle = h->pulse > 0.35f ? 0.18f : -0.08f;
        if (pad) h->angle *= 0.5f;
        h->shimmy = 0;
        if (bell && h->age < 75) h->shimmy = 0.26f * sinf(h->age * 0.36f) * expf(-h->age * 0.065f);
        else if (bass) h->shimmy = m * 0.065f * sinf(g_tick * 1.3f);
        else if (k < PARTS && !strcmp(name, "SUPERSAW")) {
            const float spread = k == g_app.part ? g_app.macro[0] : g_app.parts[k].macro[0];
            h->shimmy = m * (0.02f + spread * 0.08f) * sinf(g_tick * 1.7f);
        }
    }
    if (strongest > 0) s_glance = g_tick;
}

bool creature_blink(int seed) { return mascot_blink(g_tick, seed); }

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
        mascot_look(g_tick, seed, lx, ly);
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

static void draw(int kind, int seed, float x, float y, float size, uint32_t rgb, float angle, float scale, bool asleep, const Hop *hop, int glance) {
    const Theme *t = ui_theme();
    int near_ink = 0;  // (a black one: lighter, or its outline doesn't show)
    for (int s = 0; s < 24; s += 8) near_ink += abs((int)((rgb >> s) & 0xFF) - (int)((t->ink >> s) & 0xFF));
    if (near_ink < 90) rgb = rgb_lerp(rgb, t->card, 0.35f);
    const Motif m = {.angle = angle, .kind = (uint8_t)kind, .seed = (uint32_t)seed * 31u + 7u};
    const float s = size * scale, edge = fminf(2.5f, fmaxf(1, size * 0.1f)), r = size * 0.27f;
    const float squash = hop && !asleep ? 0.21f * hop->squash - 0.12f * hop->pulse : 0;
    const float ey = y - size * 0.05f + size * (0.62f * squash + (hop ? hop->lag : 0));
    if (squash) gfx_android_stretch(x, y + s * 0.8f, 1 + squash * 0.74f, 1 - squash);
    if (size > 12) body(&m, x + edge * 1.3f, y + edge * 1.3f, s, edge, opaque(t->ink));
    body(&m, x, y, s, edge, opaque(t->ink));
    body(&m, x, y, s, 0, opaque(rgb));
    if (m.kind == MO_TRI_STRIPED || m.kind == MO_TRI_OUTLINE || m.kind == MO_TRI_DOTTED || m.kind == MO_RING)  // (a belly, so they differ)
        m.kind == MO_RING ? sh_circle(x, y, s * 0.5f, opaque(rgb_lerp(rgb, t->card, 0.5f))) : sh_tri(x, y, s * 0.62f, angle, opaque(rgb_lerp(rgb, t->card, 0.5f)));
    if (squash) gfx_android_stretch(0, 0, 1, 1);
    if (asleep || creature_blink(seed)) {  // lids down (or a blink)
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
    if (glance) {
        bool touched = false;
        for (int i = 0; i < FINGERS; i++) touched |= g_fingers[i].on;
        if (!touched) {
            const float weight = sinf((g_tick - s_glance) * 0.15708f);
            lx += (0.9f * glance - lx) * weight;
            ly *= 1 - weight;
        }
    }
    sh_eyes(x, ey, r * (1 + (hop ? 0.11f * hop->pulse : 0)), lx, ly, false, opaque(t->ink));
}

static int sound_motif(int sound) { return sound == -2 ? MO_BOLT : sound < 0 ? MO_CIRCLE : sound_get(sound)->motif; }

void critter(int kind, int seed, float x, float y, float size, uint32_t rgb, float energy, bool asleep) {
    const float sway = sinf(g_tick * (energy > 0 ? 0.15f : 0.05f) + seed);
    draw(kind, seed, x, y - energy * size * 0.5f, size, rgb, -1.5708f + (asleep ? 0.3f : sway * 0.15f),
         1 + 0.15f * energy + (asleep ? 0.04f * sinf(g_tick * 0.04f + seed) : 0), asleep, NULL, 0);
}

void creature(int sound, float x, float y, float size, uint32_t rgb, bool lively) {
    const float sway = sinf(g_tick * (lively ? 0.15f : 0.05f) + sound);
    draw(sound_motif(sound), sound + 1, x, y + (lively ? sway * size * 0.15f : 0), size, rgb, -1.5708f + sway * 0.15f, 1 + (lively ? 0.15f * ui_bump() : 0), false, NULL, 0);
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

static void draw_track(int track, float x, float y, float size, uint32_t rgb, bool together) {
    const Hop *h = &s_hop[track];
    const bool asleep = ((g_app.seq.muted >> track) & 1u) && h->last < 0.05f;
    const float scale = 1 + 0.10f * h->last + (asleep ? 0.04f * sinf(g_tick * 0.04f + track) : 0);
    int glance = 0;
    if (together && s_soloist >= 0 && s_soloist != track && g_tick - s_glance < 20 && h->pulse < 0.3f)
        glance = s_soloist > track ? 1 : -1;
    draw(sound_motif(h->sound), h->sound + 1 + track * 23, x + size * h->shimmy, y - h->y * size * 0.9f,
         size, rgb, -1.5708f + (asleep ? 0.3f : h->angle), scale, asleep, h, glance);
    if (asleep && size >= 16) snore(x, y, size, ui_theme()->on_bg);
}

void track_creature(int track, float x, float y, float size, uint32_t rgb) {
    draw_track(track, x, y, size, rgb, false);
}

void band(float x, float w, float feet, float size) {
    for (int k = 0; k < TRACKS; k++) draw_track(k, x + w * (k + 0.5f) / TRACKS, feet - size * 0.95f, size, track_rgb(k), true);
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
