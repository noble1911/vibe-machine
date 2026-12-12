// page_fx.c -- effects on everything you hear. PAD: four of them, each on
// an XY pad, recorded into the pattern. PUNCH: sixteen you hold, as many at
// once as you have fingers, or put on steps.

#define FILE_ID 5
#include <math.h>
#include <stdio.h>

#include "motif.h"
#include "phone.h"
#include "shapes.h"
#include "ui.h"

#define GAP 6.0f

static uint32_t fx_rgb(int k) { return hue(k + 1); }
static const uint8_t kMotif[FX_COUNT] = {MO_DOTS, MO_SQUIGGLE, MO_ZIGZAG, MO_RING};  // (as on the 3DS)

// Which bar the steps below belong to, when there's more than one.
static void bar_button(R *r) {
    const int bars = seq_bars(&g_app.pattern);
    if (bars == 1) return;
    char label[16];
    snprintf(label, sizeof(label), "BAR %d/%d", g_app.bar_page + 1, bars);
    if (button(ID(0), cut_left(r, 66, 4), hue(2), ACT, label)) g_app.bar_page = (g_app.bar_page + 1) % bars;
}

// ------------------------------------------------------------------- PAD

static void backdrop(FxKind k, R r) {
    const Theme *t = ui_theme();
    const u32 lab = rgba(ink_on(t, t->card), 0xB0);
    const float by = r.y + r.h - 12;
    switch (k) {
        case FX_CRUSH:  // chunkier to the right
            for (int y = 0; y < 12; y++)
                for (int x = 0; x < 14; x++)
                    if ((x + y) & 1)
                        sh_rect(r.x + x * r.w / 14, r.y + y * r.h / 12, r.w / 14, r.h / 12, rgba(hue(x), 0x16 + x * 3));
            text(r.x + 8, by, 12, lab, LEFT, 0, "SMOOTH");
            text(r.x + r.w - 8, by, 12, lab, RIGHT, 0, "CHUNKY");
            break;
        case FX_SWEEP: {  // low-pass to the left, high-pass to the right
            const u32 a = rgba(t->ink, 0x60), a0 = rgba(t->ink, 0), b = rgba(hue(1), 0x80), b0 = rgba(hue(1), 0);
            C2D_DrawRectangle(r.x, r.y, 0.5f, r.w / 2, r.h, a, a0, a, a0);
            C2D_DrawRectangle(r.x + r.w / 2, r.y, 0.5f, r.w / 2, r.h, b0, b, b0, b);
            sh_rect(r.x + r.w * 0.48f, r.y, r.w * 0.04f, r.h, rgba(t->ink, 0x18));
            text(r.x + 8, by, 12, lab, LEFT, 0, "LOWS ONLY");
            text(r.x + r.w / 2, by, 12, lab, CENTER, 0, "OFF");
            text(r.x + r.w - 8, by, 12, lab, RIGHT, 0, "HIGHS ONLY");
            break;
        }
        case FX_STUTTER: {
            static const char *const zones[] = {"1/2", "1/4", "1/8", "1/16", "1/32"};
            for (int z = 0; z < 5; z++) {
                if (z & 1) sh_rect(r.x + z * r.w / 5, r.y, r.w / 5, r.h, rgba(hue(2), 0x30));
                text(r.x + (z + 0.5f) * r.w / 5, by, 13, lab, CENTER, 0, zones[z]);
            }
            break;
        }
        default: {
            static float turn;
            turn += g_app.fx.tape_speed * 0.03f;
            for (int reel = 0; reel < 2; reel++) {
                const float x = r.x + r.w * (reel ? 0.7f : 0.3f), y = r.y + r.h * 0.45f, s = fminf(r.w, r.h) * 0.18f;
                sh_ring(x, y, s, 5, rgba(t->ink, 0x30));
                for (int b = 0; b < 3; b++) sh_bar(x, y, s * 1.6f, 4, turn + b * 1.047f, rgba(t->ink, 0x24));
            }
            text(r.x + 8, by, 12, lab, LEFT, 0, "QUICK STOP");
            text(r.x + r.w - 8, by, 12, lab, RIGHT, 0, "SLOW STOP");
            break;
        }
    }
}

static void pad(R r) {
    const Theme *t = ui_theme();
    const int k = g_app.fx_sel;
    float x, y;
    bool lifted;
    const bool on = xy_pad(ID(0), r, &x, &y, &lifted);
    const R p = inset(r, 14);
    if (lifted) {
        fx_pad_release();
    } else if (on) {
        fx_pad_move(x, y);
        if (g_tick % 3 == 0) burst(p.x + x * p.w, p.y + (1 - y) * p.h, 1, 14);
    }
    card(r, t->card, false);
    const R in = {r.x + 2, r.y + 2, r.w - 7, r.h - 7};
    backdrop((FxKind)k, in);
    const u32 ink = opaque(ink_on(t, t->card));
    text(in.x + 8, in.y + 14, 13, ink, LEFT, in.w * 0.6f, fx_axis_name((FxKind)k, 1));
    if (g_app.seq.recording && g_app.seq.playing) text(in.x + in.w - 8, in.y + 14, 13, opaque(hue(0)), RIGHT, 0, "RECORDING MOVES");
    if (g_app.fx.on[k] || on) {
        const float px = p.x + g_app.fx_x[k] * p.w, py = p.y + (1 - g_app.fx_y[k]) * p.h;
        sh_rect(px - 0.75f, in.y, 1.5f, in.h, rgba(t->ink, 0x50));
        sh_rect(in.x, py - 0.75f, in.w, 1.5f, rgba(t->ink, 0x50));
        clip(in);
        critter(kMotif[k], k + 60, px, py, 30, fx_rgb(k), ui_bump(), false);
        unclip();
    } else {
        const float s = fminf(34, in.h * 0.15f);
        critter(kMotif[k], k + 60, in.x + in.w / 2, in.y + in.h / 2 - s * 0.8f, s, fx_rgb(k), 0, true);
        textf(in.x + in.w / 2, in.y + in.h / 2 + s * 0.6f + 14, 16, opaque(ink_on(t, t->card)), CENTER, in.w - 20, "TOUCH FOR %s", fx_name((FxKind)k));
    }
}

// What the pattern does with the pad, step by step. Touch a step to clear it.
static void moves(R r) {
    const Theme *t = ui_theme();
    bar_button(&r);
    const int id = ID(0);
    Finger *f = held(id) ? NULL : claim(id, r);
    if (f) undo_touch();
    f = held(id);
    const float w = r.w / SEQ_STEPS;
    if (f) {
        const int c = (int)floorf((f->x - r.x) / w);
        if (c >= 0 && c < SEQ_STEPS && g_app.pattern.fx[page_step(c)]) seq_set_fx(page_step(c), 0, 0, 0);
        if (f->up) undo_touch_end();
    }
    for (int c = 0; c < SEQ_STEPS; c++) {
        const int s = page_step(c), k = g_app.pattern.fx[s];
        const R q = {r.x + c * w, r.y, w - 2, r.h - 3};
        const bool now = g_app.seq.playing && g_app.seq.step == s;
        const uint32_t empty = now ? hue(0) : rgb_lerp(t->card, t->ink, (c / 4) & 1 ? 0.12f : 0);
        flat(q, k ? rgb_lerp(t->card, fx_rgb(k - 1), 0.35f) : empty, t->ink);
        if (k) {
            const float h = (q.h - 4) * (0.2f + 0.8f * g_app.pattern.fx_y[s] / 255.0f);
            sh_rect(q.x + 2, q.y + q.h - 2 - h, q.w - 4, h, opaque(now ? hue(0) : fx_rgb(k - 1)));
        }
    }
}

// ----------------------------------------------------------------- PUNCH

static uint32_t punch_rgb(int k) { return hue(k * 3 + k / 4); }

static void punch(R r) {
    static int on_pad[FINGERS];
    const Theme *t = ui_theme();
    const int cols = g_phone.wide ? 8 : 4, rows = PUNCH_COUNT / cols, id = ID(0), off = page_step(0);
    R steps = section_bottom(&r, g_phone.wide ? 34 : 42, g_phone.wide ? NULL : "STEPS THAT PUNCH IT IN");
    const float w = r.w / cols, h = r.h / rows;
    Finger *f;
    while ((f = claim(id, r))) on_pad[f - g_fingers] = -1;
    uint16_t holding = 0;
    for (int i = 0; i < FINGERS; i++) {
        f = &g_fingers[i];
        if (!f->on || f->owner != id || f->up) continue;
        const int c = (int)floorf((f->x - r.x) / w), y = (int)floorf((f->y - r.y) / h);
        const int k = c < 0 || c >= cols || y < 0 || y >= rows ? -1 : y * cols + c;
        if (k != on_pad[i]) {  // touched it, or slid onto it
            on_pad[i] = k;
            if (k >= 0) {
                punch_press(k);
                burst(r.x + (c + 0.5f) * w, r.y + (y + 0.5f) * h, 6, 17);
            }
        }
        if (k >= 0) holding |= PUNCH_BIT(k);
    }
    punch_lift((uint16_t)~holding);
    for (int k = 0; k < PUNCH_COUNT; k++) {
        const bool lit = g_app.punch.active & PUNCH_BIT(k), wait = (g_app.punch.want & PUNCH_BIT(k)) && !lit;
        const uint32_t pal = punch_rgb(k), face = lit || (wait && (g_tick & 4)) ? pal : t->card;
        const R c = {r.x + (k % cols) * w, r.y + (k / cols) * h, w - 4, h - 4};
        card(c, face, lit);
        const float d = lit ? 2 : 0, cx = c.x + c.w / 2 - 1.5f + d;
        const u32 ink = opaque(ink_on(t, face));
        if (c.h > 64) {
            ui_punch_icon(k, cx, c.y + c.h * 0.42f + d, fminf(c.w, c.h) * 0.2f, lit ? t->card : pal, lit, (float)g_tick, &g_app);
            text(cx, c.y + c.h - 20 + d, 13, ink, CENTER, c.w - 10, punch_label((PunchKind)k));
        } else {
            ui_punch_icon(k, c.x + 24 + d, c.y + c.h / 2 - 1.5f + d, 12, lit ? t->card : pal, lit, (float)g_tick, &g_app);
            text(c.x + 46 + d, c.y + c.h / 2 - 1.5f + d, 14, ink, LEFT, c.w - 54, punch_label((PunchKind)k));
        }
        if (g_app.punch_latched & PUNCH_BIT(k)) sh_circle(c.x + c.w - 14 + d, c.y + 11 + d, 5, ink);
        if (g_app.punch_sel == k) sh_rect(c.x + 5 + d, c.y + c.h - 9 + d, c.w - 13, 3, ink);  // the steps below are its
        int n = 0;
        for (int s = 0; s < SEQ_STEPS; s++) n += (g_app.pattern.punch[off + s] & PUNCH_BIT(k)) != 0;
        for (int i = 0; i < n && i < 4; i++) sh_rect(c.x + 7 + i * 7 + d, c.y + 8 + d, 5, 5, ink);
    }
    bar_button(&steps);
    const float sw = steps.w / SEQ_STEPS;
    if ((f = claim(ID(1), steps))) punch_step_toggle((int)((f->x - steps.x) / sw));
    for (int c = 0; c < SEQ_STEPS; c++) {
        const uint16_t m = g_app.pattern.punch[off + c];
        const bool now = g_app.seq.playing && g_app.seq.step == off + c;
        const R q = {steps.x + c * sw, steps.y, sw - 2, steps.h - 3};
        const uint32_t empty = now ? hue(0) : rgb_lerp(t->card, t->ink, (c / 4) & 1 ? 0.12f : 0);
        flat(q, m & PUNCH_BIT(g_app.punch_sel) ? punch_rgb(g_app.punch_sel) : empty, t->ink);
        int marks = 0;  // the others on this step
        for (int k = 0; k < PUNCH_COUNT && marks < 4; k++)
            if ((m & PUNCH_BIT(k)) && k != g_app.punch_sel) sh_rect(q.x + q.w / 2 - 3, q.y + q.h - 8 - marks++ * 8, 6, 6, opaque(punch_rgb(k)));
    }
}

// ---------------------------------------------------------------- the page

void page_fx(R r) {
    const Theme *t = ui_theme();
    track_row(&r);
    R box = section(&r, g_phone.wide || g_app.fx_punch ? 40 : 40 + 5 + 40, g_phone.wide ? NULL : "EFFECTS");
    R top = cut_top(&box, 40, 5);
    const R hold_at = cut_right(&top, top.w * 0.32f, 14);
    const bool hold = g_app.fx_punch ? g_app.punch_hold : g_app.fx_hold;
    if (button_now(ID(2), hold_at, hue(0), hold, hold ? "HOLD: ON" : "HOLD")) {
        if (g_app.fx_punch) punch_hold_toggle();
        else fx_sticker(FX_HIT_HOLD);
    }
    if (button_now(ID(0), col(top, 2, 0, 4), hue(4), !g_app.fx_punch, "PAD") && g_app.fx_punch) {
        punch_lift(PUNCH_ALL);
        punch_mode(false);
    }
    if (button_now(ID(1), col(top, 2, 1, 4), hue(4), g_app.fx_punch, "PUNCH") && !g_app.fx_punch) {
        fx_pad_release();
        punch_mode(true);
    }
    pads_strip(&r);
    if (g_app.fx_punch) {
        punch(r);
        return;
    }
    const R kinds = g_phone.wide ? panel(cut_left(&r, 130, 12), NULL) : box;
    for (int k = 0; k < FX_COUNT; k++) {
        const R q = g_phone.wide ? row(kinds, FX_COUNT, k, GAP) : col(kinds, FX_COUNT, k, GAP);
        Spot at;
        const bool hit = spot_button(ID(k), q, fx_rgb(k), g_app.fx_sel == k, true, fx_name((FxKind)k), &at);
        critter(kMotif[k], k + 60, at.x, at.y, at.size, at.rgb, g_app.fx.on[k] ? 0.5f + 0.5f * ui_bump() : 0, false);
        if (hit) {
            if (g_app.fx_sel != k && !g_app.fx_latched[g_app.fx_sel] && !g_app.fx_hold) fx_pad_release();
            fx_sticker(k);
        }
        if (g_app.fx.on[k]) sh_circle(q.x + q.w - 12, q.y + 10, 4 + ((g_tick >> 3) & 1), opaque(hue(0)));
    }
    moves(section_bottom(&r, 32, g_phone.wide ? NULL : "MOVES IN THE PATTERN (TOUCH ONE TO CLEAR IT)"));
    pad(r);
}
