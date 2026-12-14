// page_shots.c -- the SHOTS track: eight pads that each play one sample once
// (a line of the vocal, a shout, a riser), placed on the pattern like drum
// hits. PLAY, PATTERN and SOUND show these when it's picked.

#define FILE_ID 10
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "phone.h"
#include "radio.h"
#include "shapes.h"
#include "ui.h"

#define GAP 6.0f

static uint32_t pad_rgb(int k) { return hue(k + k / 2); }
static bool playing(int k) { return g_app.shot_now[k] >= 0; }

// A pad's waveform, from a to b of the sample (0..1).
static void wave(R r, int k, float a, float b, u32 c) {
    const int n = (int)fmaxf(1, r.w / 3);
    for (int i = 0; i < n; i++) {
        const float at = a + (b - a) * (i + 0.5f) / n, h = fmaxf(1.5f, g_app.shot_wave[k][(int)(at * (SAMPLER_OVERVIEW - 0.01f))] * r.h);
        sh_rect(r.x + i * 3, r.y + (r.h - h) / 2, 2, h, c);
    }
}

// -------------------------------------------------------------- the pads

// To play (PLAY, and under the pattern), or to pick one to change (SOUND).
static void pads(int id, R r, int cols, int rows, bool play) {
    const Theme *t = ui_theme();
    for (int k = 0; k < SHOT_PADS; k++) {
        const R c = col(row(r, rows, k / cols, 4), cols, k % cols, 4);
        const ShotPad *p = &g_app.shot[k];
        const bool full = shot_full(k), on = play ? playing(k) : g_app.shot_sel == k;
        if (claim(id + k, c)) {
            if (!g_app.mic_rec) g_app.shot_sel = k;  // (the pad it's for stays picked)
            if (full && !g_app.mic_rec) {
                shot_hear(k);
                burst(c.x + c.w / 2, c.y + c.h / 2, 5, 14);
            } else if (play) {
                go_tab(TAB_SOUND);
            }
        }
        const uint32_t pal = pad_rgb(k), face = full ? (on ? pal : rgb_lerp(t->card, pal, play ? 0.45f : 0.2f)) : t->card;
        card(c, face, on);
        const float d = on ? 2 : 0, w = c.w - 3, h = c.h - 3;
        const bool tall = h > 44;
        if (!full) {
            const u32 pale = rgba(ink_on(t, face), 0x90);
            text(c.x + w / 2 + d, c.y + h * (play ? 0.36f : 0.5f) + d, 11, pale, CENTER, w - 8, "EMPTY");
            if (play) text(c.x + w / 2 + d, c.y + h * 0.7f + d, 11, pale, CENTER, w - 8, "+ ADD");
            continue;
        }
        text(c.x + w / 2 + d, c.y + (tall ? fmaxf(13, h * 0.2f) : h * 0.32f) + d, tall && play && h > 80 ? 15 : 11, opaque(ink_on(t, face)), CENTER, w - 8, p->name);
        const R in = {c.x + 7 + d, c.y + h * (tall ? 0.38f : 0.54f) + d, w - 14, h * (tall ? 0.46f : 0.34f)};
        wave(in, k, p->start, p->end, rgba(ink_on(t, face), playing(k) ? 0xFF : 0xB0));
        if (playing(k)) sh_rect(in.x + in.w * g_app.shot_now[k], in.y - 2, 2, in.h + 4, opaque(t->card));
    }
}

void shots_strip(R r) { pads(ID(0), r, SHOT_PADS, 1, true); }
void shots_pads(R r) { pads(ID(0), r, g_phone.wide ? 4 : 2, g_phone.wide ? 2 : 4, true); }

// --------------------------------------------------------------- the grid

// A lane for each pad. Tap: it starts there. What's drawn is as long as it
// sounds. Tap one: gone. Drag one: it moves. `n` steps from `first`.
void shots_grid(R r, int first, int n) {
    const Theme *t = ui_theme();
    const int len = seq_len(&g_app.pattern);
    const R names = cut_left(&r, g_phone.wide ? 96 : 74, 0);
    const float cw = r.w / n, ch = r.h / SHOT_PADS;
    const int snap = n <= SEQ_STEPS ? 1 : n / SEQ_STEPS;  // (a cell a finger can hit)
    const int id = ID(0), nid = ID(1);
    static int lane;
    Finger *f = held(id) ? NULL : claim(id, r);
    if (f) {
        const int k = (int)((f->y - r.y) / ch), cell = first + (int)((f->x - r.x) / cw) / snap * snap;
        lane = k < SHOT_PADS ? k : SHOT_PADS - 1;
        g_app.shot_sel = lane;
        f->i = -1;
        f->v = 0;
        if (!shot_full(lane)) {
            go_tab(TAB_SOUND);
            notice("NOTHING ON THIS PAD YET: RECORD ONE");
        } else {
            undo_touch();
            const float at = first + (f->x - r.x) / cw;
            f->i = shot_find(lane, (int)(at * SEQ_SUB));
            for (int s = cell; s < cell + snap && f->i < 0; s++) f->i = shot_starts(s, lane);  // (or one that starts later in the cell)
            if (f->i < 0) {
                f->i = cell * SEQ_SUB;
                f->v = 1;  // just put there: lifting leaves it
                shot_put(lane, f->i);
                if (!g_app.seq.playing) shot_hear(lane);
            }
            f->v2 = at - (float)f->i / SEQ_SUB;  // how far into it the finger is, in steps
        }
    }
    f = held(id);
    if (f && f->i >= 0) {
        if (f->moved) {
            int s = (int)lrintf((first + (f->x - r.x) / cw - f->v2) / snap) * snap;
            s = s < 0 ? 0 : s >= len ? len - snap : s;
            if (s != f->i / SEQ_SUB) {
                shot_move(lane, f->i, s * SEQ_SUB);
                if (shot_starts(s, lane) == s * SEQ_SUB && shot_starts(f->i / SEQ_SUB, lane) != f->i) f->i = s * SEQ_SUB, f->v = 1;
            }
        } else if (f->up && f->v <= 0) {
            shot_take(lane, f->i);
        }
        if (f->up) undo_touch_end();
    }
    f = claim(nid, names);
    if (f) {
        const int k = (int)((f->y - names.y) / ch);
        g_app.shot_sel = k < SHOT_PADS ? k : SHOT_PADS - 1;
        if (shot_full(g_app.shot_sel)) shot_hear(g_app.shot_sel);
        else go_tab(TAB_SOUND);
    }

    sh_card(names.x, names.y, names.w + r.w - 3, r.h - 3, opaque(t->card), opaque(t->ink), 3);
    for (int k = 0; k < SHOT_PADS; k++) {
        const float y = r.y + k * ch;
        const bool full = shot_full(k), lit = playing(k);
        const uint32_t pal = pad_rgb(k);
        if (lit || k == g_app.shot_sel) sh_rect(names.x + 2, y + 2, names.w - 4, ch - 4, lit ? opaque(pal) : rgba(pal, 0x50));
        else sh_rect(names.x + 2, y + 2, 5, ch - 4, opaque(full ? pal : rgb_lerp(t->card, pal, 0.35f)));
        text(names.x + 12, y + ch / 2 - 1, fminf(12, ch * 0.5f), full ? opaque(ink_on(t, lit ? pal : t->card)) : rgba(t->ink, 0x80), LEFT, names.w - 17, full ? g_app.shot[k].name : "+ ADD");
        for (int q = 0; q < n; q += snap) sh_rect(r.x + q * cw + 1, y + 2, snap * cw - 2, ch - 4, rgba(t->ink, (n > SEQ_STEPS ? q / SEQ_STEPS : q / 4) & 1 ? 0x26 : 0x12));
    }
    const int now = g_app.seq.playing ? g_app.seq.step : -1;
    if (now >= first && now < first + n) sh_rect(r.x + (now - first) * cw + 1, r.y + 2, cw - 2, r.h - 7, rgba(hue(0), 0x50));
    clip(rect(r.x, r.y, r.w - 5, r.h));
    for (int k = 0; k < SHOT_PADS; k++) {
        const float all = shot_length(k);
        const ShotPad *p = &g_app.shot[k];
        for (int s = 0; s < len && shot_full(k); s++) {
            const int start = shot_starts(s, k);
            if (start < 0) continue;
            const float steps = shot_sounds(k, start), at = (float)start / SEQ_SUB;
            if (at + steps <= first || at >= first + n) continue;
            const uint32_t pal = pad_rgb(k), face = playing(k) && now >= s && now < at + steps ? rgb_lerp(pal, 0xFFFFFF, 0.45f) : pal;
            const R c = {r.x + (at - first) * cw + 1, r.y + k * ch + 2, fmaxf(steps * cw, 9) - 2, ch - 4};
            flat(c, face, t->ink);
            const R in = {c.x + 5, c.y + 4, steps * cw - 10, c.h - 8};
            if (in.w > 4) wave(in, k, p->start, p->start + (p->end - p->start) * steps / all, rgba(ink_on(t, face), 0xB0));
            if (steps < all - 0.05f) sh_rect(c.x + c.w - 4, c.y, 4, c.h, opaque(t->ink));  // cut off here
        }
    }
    unclip();
}

void shots_overview(R i) {
    const int len = seq_len(&g_app.pattern);
    const float sw = i.w / len, h = i.h / SHOT_PADS;
    for (int k = 0; k < SHOT_PADS; k++)
        for (int s = 0; s < len; s++)
            if (shot_full(k) && shot_starts(s, k) >= 0)
                sh_rect(i.x + s * sw, i.y + k * h, fmaxf(fminf(shot_sounds(k, shot_starts(s, k)), len - s) * sw - 1, 2), h, opaque(rgb_lerp(pad_rgb(k), ui_theme()->ink, 0.2f)));
}

// --------------------------------------------------------------- a pad

// One long take, in pieces: a line of the song on each pad.
static void split_sheet(R r) {
    const Theme *t = ui_theme();
    int room = 1;
    for (int k = 0; k < SHOT_PADS; k++) room += k != g_app.shot_sel && !shot_full(k);
    text(r.x, cut_top(&r, 16, 10).y + 8, 13, opaque(t->on_bg), LEFT, r.w, "CUT IT AT THE GAPS: A PIECE HERE, THE REST ON EMPTY PADS.");
    static const int kN[3] = {2, 4, 8};
    for (int i = 0; i < 3; i++) {
        char label[16];
        snprintf(label, sizeof(label), "%d PIECES", kN[i]);
        if (!button(ID(i), col(r, 3, i, GAP), hue(1), kN[i] <= room ? ACT : OFF, label)) continue;
        shot_split(kN[i]);
        if (kN[i] <= room) sheet_close();
    }
}

static void renamed(const char *name) { shot_rename(g_app.shot_sel, name); }
static void wipe_now(void) { shot_wipe(g_app.shot_sel); }

static void record_button(R r) {
    const bool rec = g_app.mic_rec;
    char label[24];
    if (rec) snprintf(label, sizeof(label), "STOP %.1fs", g_app.mic_secs);
    else snprintf(label, sizeof(label), "RECORD");
    if (!button(ID(0), r, hue(0), rec ? ON : ACT, label)) return;
    if (rec) {
        mic_end();
        return;
    }
    shot_mic_begin();
    if (!g_app.mic_rec) notice("ALLOW THE MICROPHONE, THEN TRY AGAIN");
}

static void sample_view(R r, uint32_t pal) {
    const Theme *t = ui_theme();
    const int k = g_app.shot_sel;
    const ShotPad *p = &g_app.shot[k];
    card(r, rgb_lerp(t->card, pal, 0.14f), false);
    const R in = {r.x + 14, r.y + 30, r.w - 31, r.h - 40};
    if (g_app.mic_rec) {
        textf(r.x + r.w / 2, r.y + r.h * 0.3f, 18, opaque(t->ink), CENTER, r.w - 20, "LISTENING... %.1f OF %d SECONDS", g_app.mic_secs, SHOT_SECONDS);
        const R bar = {in.x, r.y + r.h * 0.55f, in.w, 16};
        sh_rect(bar.x, bar.y, bar.w, bar.h, opaque(t->ink));
        sh_rect(bar.x, bar.y, bar.w * fminf(1, g_app.mic_level), bar.h, opaque(hue(0)));
        return;
    }
    // Its name, to change; then START and END to drag, or a tap to hear it.
    if (button(ID(0), rect(r.x + 8, r.y + 6, fminf(130, r.w * 0.4f), 24), t->card, ACT, p->name)) ask_text("NAME THE PAD", p->name, renamed);
    const int id = ID(1);
    Finger *f = held(id) ? NULL : claim(id, r);
    if (f) {
        const float a = fabsf(in.x + p->start * in.w - f->x), b = fabsf(in.x + p->end * in.w - f->x);
        f->i = fminf(a, b) > 26 ? 0 : a < b ? 1 : 2;
    }
    f = held(id);
    if (f) {
        if (f->i && f->moved) {
            shot_drag(k, f->i - 1, fminf(1, fmaxf(0, (f->x - in.x) / in.w)));
            if (f->up) shot_drop(k, f->i - 1);
        }
        if (f->up) shot_hear(k);
    }
    const int n = (int)(in.w / 4);
    const float at = playing(k) ? p->start + (p->end - p->start) * g_app.shot_now[k] : -1;
    for (int i = 0; i < n; i++) {
        const float x = (i + 0.5f) / n, h = fmaxf(2, g_app.shot_wave[k][(int)(x * (SAMPLER_OVERVIEW - 0.01f))] * in.h * 0.9f);
        sh_rect(in.x + i * in.w / n, in.y + (in.h - h) / 2, 3, h, x < p->start || x > p->end ? rgba(t->ink, 0x40) : x < at ? opaque(hue(0)) : opaque(pal));
    }
    for (int e = 0; e < 2; e++) {
        const float x = in.x + (e ? p->end : p->start) * in.w;
        sh_rect(x - 1.25f, in.y - 4, 2.5f, in.h + 8, opaque(t->ink));
        sh_circle(x, in.y + in.h - 2, 9, opaque(t->ink));
    }
    const float steps = shot_length(k);
    textf(r.x + r.w - 15, r.y + 17, 13, opaque(t->ink), RIGHT, r.w * 0.5f, "%.1fs = %.2g BAR%s", steps * 15 / g_app.seq.bpm, steps / SEQ_STEPS, steps > SEQ_STEPS ? "S" : "");
}

static void editor(R r) {
    const Theme *t = ui_theme();
    const int k = g_app.shot_sel;
    ShotPad *p = &g_app.shot[k];
    const bool full = shot_full(k), free_now = full && !g_app.mic_rec;
    const uint32_t pal = pad_rgb(k);
    const R top = cut_top(&r, 42, GAP);
    record_button(col(top, 5, 0, GAP));
    if (button(ID(1), col(top, 5, 1, GAP), hue(3), g_app.mic_rec ? OFF : ACT, "SAMPLES") && !g_app.mic_rec) library_open(LIB_SHOT);
    if (button(ID(2), col(top, 5, 2, GAP), hue(1), free_now ? ACT : OFF, "SPLIT...") && free_now) sheet_open(split_sheet, 420, 72, "SPLIT IT ACROSS THE PADS");
    if (button(ID(8), col(top, 5, 4, GAP), hue(4), free_now ? ACT : OFF, "FIT") && free_now) radio_open(k);
    if (button(ID(3), col(top, 5, 3, GAP), hue(0), free_now ? ACT : OFF, "REMOVE") && free_now) {
        char q[48];
        snprintf(q, sizeof(q), "TAKE %s OFF THIS PAD?", p->name);
        ask(q, "REMOVE", wipe_now);
    }

    const R knobs = cut_bottom(&r, 40, GAP), sw = cut_bottom(&r, 40, GAP);
    char val[16];
    const ShotPad was = *p;
    snprintf(val, sizeof(val), "%d%%", (int)lrintf(p->level * 100));
    slider(ID(4), col(knobs, 2, 0, GAP), pal, &p->level, "LEVEL", val);
    float tune = 0.5f + p->tune / (2.0f * SHOT_TUNE_MAX);
    snprintf(val, sizeof(val), "%+d", p->tune);
    if (slider_mid(ID(5), col(knobs, 2, 1, GAP), pal, &tune, "TUNE", val)) p->tune = (int8_t)lrintf((tune - 0.5f) * 2 * SHOT_TUNE_MAX);
    if (button_now(ID(6), col(sw, 2, 0, GAP), hue(2), !p->over, "CUTS THE OTHERS OFF")) p->over = 0;
    if (button_now(ID(7), col(sw, 2, 1, GAP), hue(2), p->over, "PLAYS OVER THEM")) p->over = 1;
    if (memcmp(&was, p, sizeof(was))) shot_apply(k);

    if (full || g_app.mic_rec) {
        sample_view(r, pal);
        return;
    }
    card(r, t->card, false);
    nobody(r, "EMPTY: RECORD SOMETHING, OR PICK A SAMPLE");
}

void shots_sound(R r) {
    char label[32];
    if (g_phone.wide) pads(ID(0), panel(cut_left(&r, r.w * 0.38f, 12), "PADS"), 2, 4, false);
    else pads(ID(1), section(&r, 2 * 58 + 4, "PADS"), 4, 2, false);
    snprintf(label, sizeof(label), "PAD %d: %s", g_app.shot_sel + 1, shot_full(g_app.shot_sel) ? g_app.shot[g_app.shot_sel].name : "EMPTY");
    editor(panel(r, label));
}
