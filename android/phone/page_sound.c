// page_sound.c -- what a track sounds like. A part: pick a sound and play
// with its pad (or its patches, its drawn wave, its sample), and shape it
// further on the other tabs. The drums: the kit.

#define FILE_ID 4
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "patch_names.h"
#include "phone.h"
#include "radio.h"
#include "shapes.h"
#include "ui.h"

#define GAP 6.0f

typedef enum { SUB_SOUND, SUB_ENV, SUB_FILTER, SUB_LFO, SUB_VOICE, SUBS } Sub;
static Sub s_sub;

// --------------------------------------------------------------- helpers

static uint32_t face_of_part(void) { return track_rgb(g_app.part); }

// A pad's card, with a crosshair and the names of its axes.
static void pad_card(R r, uint32_t face, float x, float y, const char *xname, const char *xval, const char *yname, const char *yval) {
    const Theme *t = ui_theme();
    const uint32_t bg = rgb_lerp(t->card, face, 0.22f);
    card(r, bg, false);
    const R i = {r.x + 2, r.y + 2, r.w - 7, r.h - 7}, p = inset(r, 14);
    const u32 faint = rgba(t->ink, 0x18), line = rgba(t->ink, 0x70), ink = opaque(ink_on(t, bg));
    for (int k = 1; k < 8; k++) sh_rect(i.x + i.w * k / 8, i.y, 1, i.h, faint);
    for (int k = 1; k < 4; k++) sh_rect(i.x, i.y + i.h * k / 4, i.w, 1, faint);
    const float px = p.x + x * p.w, py = p.y + (1 - y) * p.h;
    sh_rect(px - 0.75f, i.y, 1.5f, i.h, line);
    sh_rect(i.x, py - 0.75f, i.w, 1.5f, line);
    char s[48];
    snprintf(s, sizeof(s), "%s  %s", xname, xval);
    text(i.x + i.w - 8, i.y + i.h - 13, 13, ink, RIGHT, i.w * 0.6f, s);
    snprintf(s, sizeof(s), "%s  %s", yname, yval);
    text(i.x + 8, i.y + 13, 13, ink, LEFT, i.w * 0.6f, s);
}

static void set_edit(EditParam p, float v) {
    SynthEdit *e = &part_edit()->cur;
    if (fabsf(e->p[p] - v) < 0.0005f) return;
    edit_set(e, p, v);
    apply_edit();
}

// One of the EDIT layer's values. Pale until you've touched it: the sound's own.
static void edit_slider(int id, R r, EditParam p, bool mid) {
    const Theme *t = ui_theme();
    const SynthEdit *e = &part_edit()->cur;
    float v = e->p[p];
    char val[16];
    edit_label(p, v, val, sizeof(val));
    const uint32_t face = (e->set >> p) & 1u ? face_of_part() : rgb_lerp(t->card, face_of_part(), 0.45f);
    if (mid ? slider_mid(id, r, face, &v, edit_param_name(p), val) : slider(id, r, face, &v, edit_param_name(p), val)) set_edit(p, v);
}

// --------------------------------------------------------- SOUND: the pads

static void macro_pad(R r) {
    const Sound *s = sound_get(g_app.sound);
    float x = g_app.macro[0], y = g_app.macro[1];
    char xv[8], yv[8];
    const bool on = xy_pad(ID(0), r, &x, &y, NULL);
    if (on) {
        if (x != g_app.macro[0]) set_macro(0, x);
        if (y != g_app.macro[1]) set_macro(1, y);
    }
    snprintf(xv, sizeof(xv), "%d%%", (int)(x * 100));
    snprintf(yv, sizeof(yv), "%d%%", (int)(y * 100));
    const char *xn = s->macro_name[0], *yn = s->macro_name[1];
    char ways[2][24];
    if (g_app.sound == sound_crew_index()) {  // what its PAD is wired to
        for (int k = 0; k < 2; k++) crew_pad_label(part_crew(), k, ways[k], sizeof(ways[k]));
        xn = ways[0], yn = ways[1];
        if (!strcmp(xn, "NOTHING YET")) xv[0] = 0;
        if (!strcmp(yn, "NOTHING YET")) yv[0] = 0;
    }
    pad_card(r, face_of_part(), x, y, xn, xv, yn, yv);
    const R p = inset(r, 14);
    clip(inset(r, 3));
    creature(g_app.sound, p.x + x * p.w, p.y + (1 - y) * p.h, on ? 34 : 28, face_of_part(), true);
    unclip();
}

static void macro_sliders(R r) {
    const Sound *s = sound_get(g_app.sound);
    for (int m = 0; m < SOUND_MACROS; m++) {
        float v = g_app.macro[m];
        char val[8];
        snprintf(val, sizeof(val), "%d%%", (int)(v * 100));
        if (slider(ID(m), col(r, 2, m, GAP), face_of_part(), &v, s->macro_name[m], val) && v != g_app.macro[m]) set_macro(m, v);
    }
}

static Scroll s_patches;
static void patch_row(int i, R r, bool pressed) {
    const Theme *t = ui_theme();
    const int patch = sound_get(g_app.sound)->bank_first + i;
    const bool on = patch == g_app.patch;
    const uint32_t face = on ? face_of_part() : t->card;
    if (on || pressed || (i & 1)) sh_rect(r.x, r.y, r.w, r.h, pressed && !on ? rgba(face_of_part(), 0x80) : on ? opaque(face) : rgba(t->ink, 0x0C));
    textf(r.x + 34, r.y + r.h / 2, 11, rgba(ink_on(t, face), 0xA0), RIGHT, 0, "%d", i + 1);
    text(r.x + 46, r.y + r.h / 2, 14, opaque(ink_on(t, face)), LEFT, r.w - 56, patch_names[patch - PATCH_FIRST]);
}
static void patch_list(R r) {
    const Theme *t = ui_theme();
    const Sound *s = sound_get(g_app.sound);
    static int was = -1;
    card(r, t->card, false);
    const R in = {r.x + 2, r.y + 2, r.w - 7, r.h - 7};
    if (was != g_app.patch) {
        was = g_app.patch;
        scroll_to(&s_patches, was - s->bank_first, 36, in.h);
    }
    const int hit = list(ID(0), in, &s_patches, s->bank_count, 36, patch_row);
    if (hit >= 0) {
        change_patch(s->bank_first + hit);
        was = g_app.patch;
        audition(music_degree_note(0) + 12 * g_app.octave);
    }
}

// The SAMPLER and DRAW are editors: they get the whole page, and the sounds to pick
// from are on a sheet.
static bool editor(void) { return g_app.sound == sound_draw_index() || g_app.sound == sound_sampler_index(); }
static void sound_tiles(R r, int cols);
static void sounds_sheet(R r) {
    const int was = g_app.sound;
    sound_tiles(r, g_phone.wide ? 6 : 4);
    if (g_app.sound != was) sheet_close();
}
static void sounds_button(int id, R r) {
    if (button(id, r, hue(4), ACT, "SOUNDS")) sheet_open(sounds_sheet, 640, g_phone.wide ? 4 * 48 : 5 * 48, "ALL THE SOUNDS");
}

// DRAW: one cycle of the wave, drawn with a finger.
static void draw_pad(R r) {
    const Theme *t = ui_theme();
    static const char *const kShape[4] = {"SINE", "SAW", "SQUARE", "TRIANGLE"};
    DrawWave *w = &g_app.parts[g_app.part].wave;
    const R chips = cut_top(&r, 38, GAP);
    for (int k = 0; k < 4; k++)
        if (button(ID(k), col(chips, 5, k + 1, 4), hue(2), ACT, kShape[k])) {
            draw_preset(w, k);
            upload_wave(g_app.part);
        }
    sounds_button(ID(0), col(chips, 5, 0, 4));
    macro_sliders(cut_bottom(&r, 38, GAP));
    card(r, rgb_lerp(t->card, face_of_part(), 0.18f), false);
    const R in = {r.x + 4, r.y + 4, r.w - 11, r.h - 11};
    const int id = ID(9);
    if (!held(id)) claim(id, r);
    Finger *f = held(id);
    if (f) {
        float x = (f->x - in.x) / in.w, y = 1 - (f->y - in.y) / in.h * 2;
        x = x < 0 ? 0 : x > 1 ? 1 : x;
        y = y < -1 ? -1 : y > 1 ? 1 : y;
        draw_stroke(w, f->down ? x : f->v, f->down ? y : f->v2, x, y);
        f->v = x;
        f->v2 = y;
        if (f->up || g_tick % 3 == 0) upload_wave(g_app.part);
    }
    sh_rect(in.x, in.y + in.h / 2, in.w, 1, rgba(t->ink, 0x50));
    const u32 c = opaque(face_of_part()), ink = opaque(t->ink);
    for (int pass = 0; pass < 2; pass++)
        for (int k = 1; k < DRAW_POINTS; k++) {
            const float x0 = in.x + (k - 1) * in.w / (DRAW_POINTS - 1), x1 = in.x + k * in.w / (DRAW_POINTS - 1);
            const float y0 = in.y + in.h / 2 * (1 - w->pt[k - 1] / 127.0f), y1 = in.y + in.h / 2 * (1 - w->pt[k] / 127.0f);
            C2D_DrawLine(x0, y0, pass ? c : ink, x1, y1, pass ? c : ink, pass ? 4 : 8, 0.5f);
        }
}

// SAMPLER: the part's take, its START and END, and CHOP's cuts.
static float take_bound(int b) {
    const SampleEdit *e = &g_app.sample_edit[g_app.part];
    return e->slices ? sampler_bound(e, b) : b ? e->end : e->start;
}
static void take_editor(R r) {
    const Theme *t = ui_theme();
    const SampleEdit *e = &g_app.sample_edit[g_app.part];
    R top = cut_top(&r, 40, GAP);
    const R kit = !e->slices ? (R){0} : g_phone.wide ? cut_right(&top, top.w * 0.18f, GAP) : cut_bottom(&r, 38, GAP);
    sounds_button(ID(5), col(top, 6, 0, GAP));
    char rec[24];
    static float peak;
    if (g_app.mic_rec) peak = fmaxf(peak, g_app.mic_level);
    if (g_app.mic_rec) snprintf(rec, sizeof(rec), "STOP %.1fs", g_app.mic_secs);
    else snprintf(rec, sizeof(rec), "MIC");
    if (button(ID(0), col(top, 6, 1, GAP), hue(0), g_app.mic_rec ? ON : ACT, rec)) {
        if (g_app.mic_rec) {
            mic_end();
            if (peak < 0.005f) notice("HEARD NOTHING: KEPT THE OLD ONE");
        } else {
            peak = 0;
            mic_begin();
            if (!g_app.mic_rec) notice("ALLOW THE MICROPHONE, THEN TRY AGAIN");
        }
    }
    if (button(ID(1), col(top, 6, 2, GAP), hue(3), ACT, "LIB")) library_open(LIB_SAMPLES);
    char chop[16];
    snprintf(chop, sizeof(chop), e->slices ? "CHOP: %d" : "CHOP", e->slices);
    if (button(ID(2), col(top, 6, 3, GAP), hue(1), e->slices > 0 ? ON : ACT, chop)) chop_cycle();
    if (button(ID(7), col(top, 6, 4, GAP), hue(2), ACT, "RADIO")) radio_open(LIVE_RADIO);
    if (button(ID(8), col(top, 6, 5, GAP), hue(4), ACT, "FIT")) radio_open(FIT_TAKE);
    if (e->slices) {
        if (button(ID(3), kit, hue(2), ACT, g_phone.wide ? "SLICES TO DRUMS" : "PUT THE SLICES ON THE DRUMS")) {
            slices_to_kit();
            pick_track(DRUMS);
        }
    }
    macro_sliders(cut_bottom(&r, 38, GAP));

    const uint32_t face = face_of_part();
    card(r, rgb_lerp(t->card, face, 0.12f), false);
    const R in = {r.x + 14, r.y + 4, r.w - 31, r.h - 11};
    const int id = ID(4);
    Finger *f = held(id) ? NULL : claim(id, r);
#define AT(v) (in.x + (v) * in.w)
    if (f) {  // the nearest handle, or (away from them) hear what's there
        float best = 22;
        f->i = 0;
        const int bounds = e->slices ? e->slices : 1;
        for (int b = 0; b <= bounds; b++) {
            const float d = fabsf(AT(take_bound(b)) - f->x);
            if (d < best) best = d, f->i = b == 0 ? 1 : b == bounds ? 2 : SMP_GRAB_CUT + b - 1;
        }
        f->v = (f->x - in.x) / in.w;
    }
    f = held(id);
    g_app.smp_grab = f && f->moved ? f->i : 0;
    if (f) {
        const float v = (f->x - in.x) / in.w;
        if (f->up && !f->moved) take_hear(v < 0 ? 0 : v > 1 ? 1 : v);
        else if (f->up) take_drop(f->i);
        else if (f->moved && f->i) take_drag(f->i, v < 0 ? 0 : v > 1 ? 1 : v);
    }
    const float mid = in.y + in.h / 2;
    for (int k = 0; k < SAMPLER_OVERVIEW; k++) {
        const float pos = (k + 0.5f) / SAMPLER_OVERVIEW, h = fmaxf(g_app.take_overview[g_app.part][k] * (in.h - 30), 2);
        const bool live = pos >= e->start && pos <= e->end;
        bool flash = g_app.smp_flash_frames > 0 && live;
        if (flash && e->slices && g_app.smp_flash >= 0)
            flash = pos >= sampler_bound(e, g_app.smp_flash) && pos < sampler_bound(e, g_app.smp_flash + 1);
        sh_rect(AT((float)k / SAMPLER_OVERVIEW), mid - h / 2, in.w / SAMPLER_OVERVIEW - 1, h,
                flash ? opaque(hue(0)) : live ? opaque(face) : rgba(t->ink, 0x40));
    }
    for (int b = 0; b <= (e->slices ? e->slices : 1); b++) {
        const bool end = b == 0 || b == (e->slices ? e->slices : 1);
        const float x = AT(take_bound(b));
        const u32 c = opaque(end ? t->ink : rgb_lerp(hue(0), t->ink, 0.3f));
        sh_rect(x - 1.25f, in.y, 2.5f, in.h, c);
        sh_circle(x, end ? in.y + in.h - 10 : in.y + 10, end ? 9 : 7, c);
        if (b < e->slices) textf(x + (b ? 6 : 13), in.y + in.h - 10, 11, rgba(t->ink, 0xC0), LEFT, 0, "%d", b + 1);
    }
#undef AT
    if (g_app.mic_rec) {
        const float w = (in.w - 20) * fminf(1, g_app.mic_level);
        sh_rect(in.x + 10, mid - 8, in.w - 20, 16, opaque(t->ink));
        sh_rect(in.x + 10, mid - 8, w, 16, opaque(hue(0)));
    }
}

// MY SYNTHS: the creatures, playing, and the pad that's one of them.
static bool crewed(void) { return g_app.sound == sound_crew_index(); }
static void crew_stage(R r) {
    if (claim(ID(0), r)) studio_open();
    card(r, crew_floor(), false);
    const R in = {r.x + 2, r.y + 2, r.w - 7, r.h - 7};
    clip(in);
    crew_picture(part_crew(), in, true);
    unclip();
}

static void sound_tiles(R r, int cols) {
    const int n = sound_count(), rows = (n + cols - 1) / cols;
    for (int i = 0; i < n; i++) {
        const R c = col(row(r, rows, i / cols, 4), cols, i % cols, 4);
        if (creature_button(ID(i), c, i == g_app.sound ? face_of_part() : hue(i), i == g_app.sound, i, -1, sound_get(i)->name) && i != g_app.sound) {
            select_sound(i);
            audition(music_degree_note(0) + 12 * g_app.octave);
        }
    }
}

static void sub_sound(R r) {
    if (crewed()) {
        crew_stage(g_phone.wide ? cut_left(&r, r.w * 0.58f, 12) : cut_top(&r, r.h * 0.56f, 8));
    } else if (editor()) {
        // (the page is theirs)
    } else if (g_phone.wide) {
        sound_tiles(panel(cut_left(&r, r.w * 0.58f, 12), NULL), 5);
    } else {
        sound_tiles(section(&r, fminf(5 * 40, r.h * 0.52f), "ALL THE SOUNDS"), 4);
    }
    const Sound *s = sound_get(g_app.sound);
    if (s->kind == SOUND_BANK) patch_list(r);
    else if (g_app.sound == sound_draw_index()) draw_pad(r);
    else if (g_app.sound == sound_sampler_index()) take_editor(r);
    else macro_pad(r);
}

// --------------------------------------------------- the EDIT layer's tabs

static void split(R *r, R *controls, float h) {  // the picture, and the sliders under (or beside) it
    if (g_phone.wide) *controls = panel(cut_right(r, r->w * 0.48f, 12), NULL);
    else *controls = section_bottom(r, h, NULL);
}

// An envelope, v: attack, decay, sustain, release. Drag its corners; true when that changed it.
bool env_shape(int id, R r, uint32_t face, float p[4]) {
    const Theme *t = ui_theme();
    enum { A, D, S, REL };
    bool changed = false;
    const R in = {r.x + 16, r.y + 18, r.w - 35, r.h - 34};
    const float seg = in.w * 0.29f, base = in.y + in.h;
    const float ax = in.x + 4 + p[A] * seg, dx = ax + 8 + p[D] * seg, sy = base - p[S] * in.h;
    const float hx = dx + in.w * 0.1f, rx = hx + p[REL] * seg;
    Finger *f = held(id) ? NULL : claim(id, r);
    if (f) {
        const float xs[3] = {ax, (dx + hx) / 2, rx}, ys[3] = {in.y, sy, base};
        float best = 1e9f;
        for (int k = 0; k < 3; k++) {
            const float d = (xs[k] - f->x) * (xs[k] - f->x) + (ys[k] - f->y) * (ys[k] - f->y) * 0.3f;
            if (d < best) best = d, f->i = k;
        }
        f->v = p[f->i == 0 ? A : f->i == 1 ? D : REL];
        f->v2 = p[S];
    }
    f = held(id);
    if (f && f->moved && !f->up) {
        const float nx = f->v + (f->x - f->x0) / seg, ny = f->v2 - (f->y - f->y0) / in.h;
        p[f->i == 0 ? A : f->i == 1 ? D : REL] = nx < 0 ? 0 : nx > 1 ? 1 : nx;
        if (f->i == 1) p[S] = ny < 0 ? 0 : ny > 1 ? 1 : ny;
        changed = true;
    }
    card(r, rgb_lerp(t->card, face, 0.15f), false);
    const u32 fill = rgba(face, 0xB0), ink = opaque(t->ink);
    const float x0 = in.x + 4;
    sh_quad(x0, base, ax, in.y, ax, base, ax, base, fill);
    sh_quad(ax, in.y, dx, sy, dx, base, ax, base, fill);
    sh_quad(dx, sy, hx, sy, hx, base, dx, base, fill);
    sh_quad(hx, sy, rx, base, rx, base, hx, base, fill);
    const float lx[5] = {x0, ax, dx, hx, rx}, ly[5] = {base, in.y, sy, sy, base};
    for (int k = 1; k < 5; k++) C2D_DrawLine(lx[k - 1], ly[k - 1], ink, lx[k], ly[k], ink, 3, 0.5f);
    const float kx[3] = {ax, (dx + hx) / 2, rx}, ky[3] = {in.y, sy, base};
    for (int k = 0; k < 3; k++) {
        sh_circle(kx[k], ky[k], 10, ink);
        sh_circle(kx[k], ky[k], 7, opaque(f && f->i == k ? hue(0) : t->card));
    }
    return changed;
}

static void sub_env(R r) {
    static const EditParam kP[4] = {ED_ATTACK, ED_DECAY, ED_SUSTAIN, ED_RELEASE};
    R c;
    split(&r, &c, 4 * 44);
    for (int k = 0; k < 4; k++) edit_slider(ID(k), row(c, 4, k, GAP), kP[k], false);
    const int id = ID(9);
    const float *e = part_edit()->cur.p;
    float q[ED_PARAMS], v[4] = {e[ED_ATTACK], e[ED_DECAY], e[ED_SUSTAIN], e[ED_RELEASE]};
    memcpy(q, e, sizeof(q));
    if (env_shape(id, r, face_of_part(), v)) {
        for (int k = 0; k < 4; k++) q[kP[k]] = v[k];
        edit_env_from(q);
    }
}

static void sub_filter(R r) {
    const Theme *t = ui_theme();
    R c;
    split(&r, &c, 3 * 44);
    edit_slider(ID(0), row(c, 3, 0, GAP), ED_CUTOFF, false);
    edit_slider(ID(1), row(c, 3, 1, GAP), ED_RESO, false);
    edit_slider(ID(2), row(c, 3, 2, GAP), ED_FENV, true);
    const float *p = part_edit()->cur.p;
    float x = p[ED_CUTOFF], y = p[ED_RESO];
    if (xy_pad(ID(3), r, &x, &y, NULL)) set_edit(ED_CUTOFF, x), set_edit(ED_RESO, y);
    char xv[16], yv[16];
    edit_label(ED_CUTOFF, x, xv, sizeof(xv));
    edit_label(ED_RESO, y, yv, sizeof(yv));
    pad_card(r, face_of_part(), x, y, "CUTOFF", xv, "RESO", yv);
    // What gets through: flat, a bump at the cutoff, then away.
    const R in = {r.x + 14, r.y + 8, r.w - 28, r.h - 18};
    const u32 k = opaque(face_of_part()), ink = opaque(t->ink);
    float ly = 0;
    for (int i = 0; i <= 60; i++) {
        const float u = i / 60.0f, d = u - x, peak = y * 0.45f * expf(-d * d * 260);
        const float g = 0.42f / (1 + expf(d * 26)) + peak, v = in.y + in.h * (0.94f - g);
        if (i) {
            C2D_DrawLine(in.x + in.w * (i - 1) / 60, ly, ink, in.x + in.w * u, v, ink, 7, 0.5f);
            C2D_DrawLine(in.x + in.w * (i - 1) / 60, ly, k, in.x + in.w * u, v, k, 3.5f, 0.5f);
        }
        ly = v;
    }
}

static void sub_lfo(R r) {
    const Theme *t = ui_theme();
    R c;
    split(&r, &c, 3 * 44);
    const R to = row(c, 3, 0, GAP);
    const SynthEdit *e = &part_edit()->cur;
    const bool works = e->p[ED_LFO_DEPTH] > 0.001f && ((e->set >> ED_LFO_DEPTH) & 1u);
    for (int k = 0; k < LFO_TARGETS; k++)
        if (button(ID(k), col(to, LFO_TARGETS, k, 4), face_of_part(), works && e->lfo_target == k, lfo_target_name(k))) edit_lfo_target(k);
    edit_slider(ID(8), row(c, 3, 1, GAP), ED_LFO_RATE, false);
    edit_slider(ID(9), row(c, 3, 2, GAP), ED_LFO_DEPTH, false);
    float x = e->p[ED_LFO_RATE], y = e->p[ED_LFO_DEPTH];
    if (xy_pad(ID(10), r, &x, &y, NULL)) set_edit(ED_LFO_RATE, x), set_edit(ED_LFO_DEPTH, y);
    char xv[16], yv[16];
    edit_label(ED_LFO_RATE, x, xv, sizeof(xv));
    edit_label(ED_LFO_DEPTH, y, yv, sizeof(yv));
    pad_card(r, face_of_part(), x, y, "RATE", xv, "DEPTH", yv);
    const R in = inset(r, 8);
    static float phase;
    phase += 0.02f + x * 0.25f;
    const u32 k = opaque(face_of_part()), ink = opaque(t->ink);
    clip(inset(r, 3));
    for (int pass = 0; pass < 2; pass++) {
        float ly = 0;
        for (int i = 0; i <= 80; i++) {
            const float u = i / 80.0f, v = in.y + in.h / 2 - sinf(phase + u * (4 + x * 40)) * (3 + y * in.h * 0.36f);
            if (i) C2D_DrawLine(in.x + in.w * (i - 1) / 80, ly, pass ? k : ink, in.x + in.w * u, v, pass ? k : ink, pass ? 3.5f : 7, 0.5f);
            ly = v;
        }
    }
    unclip();
}

static void sub_voice(R r) {
    const Theme *t = ui_theme();
    PartEdit *pe = part_edit();
    const SynthEdit *e = &pe->cur;
    const int rows = 5;
    if (r.h > rows * 56) r.h = rows * 56;
    R a = row(r, rows, 0, GAP);
    const float left = r.w * 0.42f;
    if (button(ID(0), cut_left(&a, left, GAP), hue(1), e->mono, e->mono ? "MONO" : "CHORDS (POLY)")) edit_mono_toggle();
    edit_slider(ID(1), a, ED_GLIDE, false);
    a = row(r, rows, 1, GAP);
    const R u = cut_left(&a, left, GAP);
    const bool can = sound_unison_kind(g_app.sound) == 1;
    static const char *const kUni[UNISON_MAX] = {"UNI 1", "UNI 2", "UNI 3"};
    for (int k = 0; k < UNISON_MAX; k++)
        if (button(ID(2 + k), col(u, UNISON_MAX, k, 4), hue(3), can && e->unison == k + 1, kUni[k])) edit_unison(k + 1);
    edit_slider(ID(1), a, ED_DETUNE, false);
    edit_slider(ID(1), row(r, rows, 2, GAP), ED_BRIGHT, false);
    a = row(r, rows, 3, GAP);  // two sounds, and everything between them
    const R ab = cut_left(&a, left, GAP);
    if (button(ID(0), col(ab, 2, 0, 4), hue(2), pe->snaps & 1u, "KEEP A")) edit_store(0);
    if (button(ID(1), col(ab, 2, 1, 4), hue(2), pe->snaps & 2u, "KEEP B")) edit_store(1);
    float m = pe->morph;
    const bool both = pe->snaps == 3;
    if (slider(ID(2), a, both ? hue(2) : rgb_lerp(t->card, hue(2), 0.3f), &m, "MORPH A - B", both ? "" : "KEEP BOTH FIRST") && both && m != pe->morph)
        edit_morph_to(m);
    a = row(r, rows, 4, GAP);
    if (button(ID(0), col(a, 2, 0, GAP), hue(4), ACT, "MUTATE")) edit_mutate_now();
    if (button(ID(1), col(a, 2, 1, GAP), hue(0), ACT, "RESET THE SHAPING")) edit_reset_now();
}

// ---------------------------------------------------------------- the kit

static void kit_page(R r) {
    const Theme *t = ui_theme();
    R head = g_phone.wide ? section(&r, 40, NULL) : g_phone.show;
    if (icon_button(ID(0), cut_left(&head, 46, 2), hue(3), ACT, IC_LEFT)) kit_change(-1);
    if (icon_button(ID(1), cut_right(&head, 46, 2), hue(3), ACT, IC_RIGHT)) kit_change(1);
    card(head, t->card, false);
    textf(head.x + head.w / 2, head.y + head.h / 2 - 1.5f, 15, opaque(ink_on(t, t->card)), CENTER, head.w - 16, "%s KIT%s", drum_kit_name(g_app.kit.kit),
          g_app.kit.edited ? " (YOURS)" : "");

    // The picked lane: its sample, tune and level.
    R ed;
    const int l = g_app.kit_lane;
    if (g_phone.wide) ed = panel(cut_right(&r, r.w * 0.45f, 12), drum_lane_name(l));
    else ed = section_bottom(&r, 4 * 44, drum_lane_name(l));
    const DrumLane *d = &g_app.kit.lane[l];
    const uint32_t face = hue(l + l / 2);
    R a = row(ed, 4, 0, GAP);
    if (icon_repeat(ID(2), cut_left(&a, 46, 2), face, IC_LEFT)) kit_step(-1);
    if (icon_repeat(ID(3), cut_right(&a, 46, 2), face, IC_RIGHT)) kit_step(1);
    if (claim(ID(4), a)) kit_hear(l);
    card(a, t->card, false);
    const u32 ink = opaque(ink_on(t, t->card));
    textf(a.x + a.w / 2, a.y + a.h * 0.36f, 14, ink, CENTER, a.w - 12, "%s: %s", drum_lane_name(l), drum_lane_sample_name(&g_app.kit, l));
    text(a.x + a.w / 2, a.y + a.h * 0.7f, 10, ink, CENTER, a.w - 12, drum_lane_bank_name(&g_app.kit, l));
    char val[16];
    float v = (d->tune + DRUM_TUNE_MAX) / (2.0f * DRUM_TUNE_MAX);
    snprintf(val, sizeof(val), "%+d", d->tune);
    if (slider_mid(ID(5), row(ed, 4, 1, GAP), face, &v, "TUNE", val)) {
        const int semis = (int)lrintf(v * 2 * DRUM_TUNE_MAX) - DRUM_TUNE_MAX;
        if (semis != d->tune) {
            drum_lane_set_tune(&g_app.kit, l, semis);
            apply_kit();
            if (!g_app.seq.playing) kit_hear(l);
        }
    }
    v = d->level / (float)DRUM_LEVEL_MAX;
    snprintf(val, sizeof(val), "%d%%", d->level);
    if (slider(ID(6), row(ed, 4, 2, GAP), face, &v, "LEVEL", val)) {
        const int pct = (int)lrintf(v * DRUM_LEVEL_MAX / 5.0f) * 5;
        if (pct != d->level) {
            drum_lane_set_level(&g_app.kit, l, pct);
            apply_kit();
            if (!g_app.seq.playing) kit_hear(l);
        }
    }
    if (button(ID(7), row(ed, 4, 3, GAP), hue(2), ACT, "USE THE SAMPLER'S SAMPLE")) kit_lane_from_sampler();

    const int cols = 2;
    for (int k = 0; k < DRUM_LANES; k++) {
        const R c = col(row(r, DRUM_LANES / cols, k / cols, GAP), cols, k % cols, GAP);
        const uint32_t pal = hue(k + k / 2);
        const bool on = k == l, hit = g_app.drum_flash[k] > 0;
        if (claim(ID(10 + k), c)) {
            g_app.kit_lane = k;
            kit_hear(k);
        }
        const uint32_t f = hit ? rgb_lerp(pal, 0xFFFFFF, 0.6f) : on ? pal : t->card;
        card(c, f, on || hit);
        if (!on && !hit) corner(c, pal);
        const float o = on || hit ? 2 : 0;
        const u32 i2 = opaque(ink_on(t, f));
        const bool tall = c.h > 52;
        text(c.x + 10 + o, c.y + (tall ? 17 : c.h / 2 - 1) + o, 15, i2, LEFT, c.w * 0.5f, drum_lane_name(k));
        if (tall) text(c.x + 10 + o, c.y + c.h - 18 + o, 12, i2, LEFT, c.w - 70, drum_lane_sample_name(&g_app.kit, k));
        else text(c.x + c.w - 52 + o, c.y + c.h / 2 - 1 + o, 11, i2, RIGHT, c.w * 0.35f, drum_lane_sample_name(&g_app.kit, k));
        critter(drum_motif(k), k + 40, c.x + c.w - 30 + o, c.y + c.h / 2 - 1 + o, fminf(15, c.h * 0.3f), on || hit ? t->card : pal, hit ? 1 : 0, false);
    }
}

// ---------------------------------------------------------------- the page

void page_sound(R r) {
    const Theme *t = ui_theme();
    track_row(&r);
    if (g_phone.track == SHOTS) {
        shots_sound(r);
        return;
    }
    if (g_phone.track == DRUMS) {
        kit_page(r);
        return;
    }
    static const char *const kSub[SUBS] = {"SOUND", "SHAPE", "FILTER", "LFO", "VOICE"};
    R top = g_phone.wide ? section(&r, 40, NULL) : g_phone.show, subs;
    if (g_phone.wide) subs = cut_right(&top, top.w * 0.5f, 14);
    else subs = section(&r, 38, crewed() ? "MY SYNTHS" : "WHAT TO CHANGE");
    if (crewed()) {  // (its creatures do all that)
        s_sub = SUB_SOUND;
        sounds_button(ID(0), col(subs, 3, 0, GAP));
        if (button(ID(1), col(subs, 3, 1, GAP), hue(1), ACT, "LIST")) synths_sheet();
        if (button(ID(2), col(subs, 3, 2, GAP), hue(0), ACT, "EDIT")) studio_open();
    }
    for (int k = 0; k < SUBS && !crewed(); k++)
        if (button_now(ID(k), col(subs, SUBS, k, 4), hue(4), s_sub == (Sub)k, kSub[k])) s_sub = (Sub)k;
    if (!crewed() && button(ID(0), cut_right(&top, 70, GAP), hue(3), ACT, "SAVED")) library_open(LIB_SOUNDS);
    if (icon_button(ID(1), cut_right(&top, 46, GAP), hue(2), ACT, IC_DICE)) {
        roll_sound();
        audition(music_degree_note(0) + 12 * g_app.octave);
    }
    const bool bank = sound_get(g_app.sound)->kind == SOUND_BANK;
    int d = 0;
    if (icon_button(ID(2), cut_left(&top, 42, 2), face_of_part(), ACT, IC_LEFT)) d = -1;
    if (icon_button(ID(3), cut_right(&top, 42, 2), face_of_part(), ACT, IC_RIGHT)) d = 1;
    if (d) {
        if (bank) change_patch(g_app.patch + d);
        else if (crewed()) synth_step(d);
        else select_sound(g_app.sound + d);
        audition(music_degree_note(0) + 12 * g_app.octave);
    }
    card(top, t->card, false);
    text(top.x + top.w / 2 - 1.5f, top.y + top.h / 2 - 1.5f, 14, opaque(ink_on(t, t->card)), CENTER, top.w - 12, sound_name());

    pads_strip(&r);
    switch (s_sub) {
        case SUB_ENV: sub_env(r); break;
        case SUB_FILTER: sub_filter(r); break;
        case SUB_LFO: sub_lfo(r); break;
        case SUB_VOICE: sub_voice(r); break;
        default: sub_sound(r); break;
    }
}
