// page_tape.c -- the four-track: lanes that run past the playhead (drag
// them to scrub), what each track records, and the transport.

#define FILE_ID 7
#include <math.h>
#include <stdio.h>

#include "phone.h"
#include "shapes.h"
#include "ui.h"

#define GAP 6.0f

static void wipe(void) { tape_clear(g_app.tape.track); }

static void track_head(R r, int k) {
    static const char *const kSrc[TAPE_SOURCES] = {"PART 1", "PART 2", "PART 3", "DRUMS"};
    const Theme *t = ui_theme();
    const TapeStatus *tp = &g_app.tape;
    const int src = tp->source[k];
    const bool all = src == TAPE_SRC_ALL;
    R top = g_phone.wide ? cut_left(&r, r.w * 0.55f, 3) : row(r, 2, 0, 3);
    const R source = g_phone.wide ? r : row(r, 2, 1, 3);
    char n[4];
    snprintf(n, sizeof(n), "%d", k + 1);
    if (button_now(ID(k), cut_left(&top, top.w * 0.5f, 3), t->pal[k % THEME_PALETTE], tp->track == k, n)) tape_select(k);
    if (button_now(ID(k), top, t->pal[0], tp->muted[k], "M")) tape_mute(k, !tp->muted[k]);
    // What it records.
    if (button(ID(k), source, all ? t->pal[4] : track_rgb(src), !all, all ? "ALL" : kSrc[src])) tape_source_next(k);
}

static void lanes(R r) {
    static float v;
    const Theme *t = ui_theme();
    const TapeStatus *tp = &g_app.tape;
    const float secs = r.w > 500 ? 12 : 6, per_s = r.w / secs;
    const int id = ID(0);
    Finger *f = held(id) ? NULL : claim(id, r);
    if (f) {
        v = 0;
        tape_scrub(true, 0);  // the tape stops under your finger
    }
    f = held(id);
    if (f) {
        v = v * 0.5f - (f->x - f->px) / per_s * 60 * 0.5f;
        tape_scrub(!f->up, f->up ? 0 : v);
    }
    card(r, t->card, false);
    const R in = {r.x + 2, r.y + 2, r.w - 7, r.h - 7};
    if (!tp->ok) {
        text(in.x + in.w / 2, in.y + in.h / 2, 15, opaque(ink_on(t, t->card)), CENTER, in.w - 20, "NO MEMORY FOR THE TAPE");
        return;
    }
    const float lh = in.h / TAPE_TRACKS, mid_x = in.w / 2;
    for (int s = -(int)secs; s <= (int)secs; s++) {  // seconds
        const float sec = floorf(tp->seconds) + s, x = mid_x + (sec - tp->seconds) * per_s;
        if (x <= 0 || x >= in.w || sec < 0 || sec > TAPE_SECONDS) continue;
        sh_rect(in.x + x, in.y, 1, in.h, rgba(t->ink, 0x28));
        if (x < in.w - 14) textf(in.x + x + 3, in.y + in.h - 7, 9, rgba(t->ink, 0x90), LEFT, 0, "%d", (int)sec);
    }
    for (int k = 0; k < TAPE_TRACKS; k++) {
        const float y = in.y + k * lh, cy = y + lh / 2;
        const uint32_t face = t->pal[k % THEME_PALETTE];
        if (tp->track == k) sh_rect(in.x, y, in.w, lh, rgba(face, 0x28));
        if (k) sh_rect(in.x, y, in.w, 1, rgba(t->ink, 0x40));
        for (float px = 1; px < in.w - 1; px += 3) {
            const float s = tp->seconds + (px - mid_x) / per_s;
            if (s < 0 || s >= TAPE_SECONDS) continue;
            const float pk = tape_peak(k, (int)(s * TAPE_RATE / TAPE_PEAK_BLOCK)) * (lh / 2 - 4);
            if (pk >= 0.4f) sh_rect(in.x + px, cy - pk, 2.2f, pk * 2, rgba(face, tp->muted[k] ? 0x48 : 0xF0));
        }
        if (!tp->used[k]) text(in.x + in.w - 10, cy, 11, rgba(t->ink, 0x70), RIGHT, 0, "EMPTY");
    }
    const u32 head = opaque(tp->recording ? t->pal[0] : t->ink);
    sh_rect(in.x + mid_x - 1.25f, in.y, 2.5f, in.h, head);
    sh_tri(in.x + mid_x, in.y + 6, 8, 1.5708f, head);
}

static void reel(float x, float y, float s, float a, uint32_t rgb) {
    const u32 ink = opaque(ui_theme()->ink);
    sh_circle(x, y, s, opaque(rgb));
    sh_ring(x, y, s, 2.5f, ink);
    for (int i = 0; i < 3; i++) sh_bar(x, y, s * 1.6f, 2.5f, a + i * 1.047f, ink);
    sh_circle(x, y, s * 0.28f, ink);
}
static void counter(R r) {
    static float turn;
    const Theme *t = ui_theme();
    turn += g_app.tape.speed * 0.1f;
    card(r, t->card, false);
    const float s = r.h * 0.32f, cy = r.y + r.h / 2 - 1.5f;
    reel(r.x + 8 + s, cy, s, turn, t->pal[1]);
    reel(r.x + r.w - 11 - s, cy, s, turn * 0.8f, t->pal[2]);
    const int w = (int)g_app.tape.seconds;
    textf(r.x + r.w / 2 - 1.5f, cy, 16, opaque(ink_on(t, t->card)), CENTER, r.w - 4 * s - 24, "%02d:%02d.%d", w / 60, w % 60,
          (int)((g_app.tape.seconds - w) * 10));
}

static void transport(R r) {
    const Theme *t = ui_theme();
    const TapeStatus *tp = &g_app.tape;
    if (icon_button_now(ID(0), cut_left(&r, 50, GAP), t->pal[2], false, IC_REWIND)) tape_button(TAPE_HIT_REW);
    if (icon_button_now(ID(1), cut_left(&r, 62, GAP), t->pal[3], tp->playing, tp->playing ? IC_STOP : IC_PLAY)) tape_button(TAPE_HIT_PLAY);
    const bool lit = g_app.tape_armed && (!tp->recording || ((g_tick / 14) & 1));
    if (icon_button_now(ID(2), cut_left(&r, 50, GAP), t->pal[0], lit, IC_REC)) {
        tape_button(TAPE_HIT_REC);
        if (g_app.tape_armed && !tp->playing) {
            char msg[40];
            snprintf(msg, sizeof(msg), "PLAY RECORDS ONTO TRACK %d", tp->track + 1);
            notice(msg);
        }
    }
    counter(r);
}

static void speed(R r) {
    const Theme *t = ui_theme();
    const float now = tape_speed_now();
    float v = (now + 2) / 4;
    char val[20];
    if (now == 0) snprintf(val, sizeof(val), "STOPPED");
    else snprintf(val, sizeof(val), now < 0 ? "BACKWARDS x%.2f" : "x%.2f", fabsf(now));
    if (button_now(ID(0), cut_right(&r, 62, GAP), t->pal[2], false, "x1")) tape_speed(1);
    if (slider_mid(ID(1), r, t->pal[1], &v, "SPEED", val)) {
        float s = v * 4 - 2;
        for (int snap = -1; snap <= 1; snap++)
            if (fabsf(s - snap) < 0.12f) s = (float)snap;
        if (s != now) tape_speed(s);
    }
}

static void tools(R r) {
    const Theme *t = ui_theme();
    if (button(ID(0), col(r, 3, 0, GAP), t->pal[3], g_app.tape_link, "WITH THE BEAT")) {
        tape_button(TAPE_HIT_LINK);
        notice(g_app.tape_link ? "TAPE AND SEQUENCER RUN TOGETHER" : "THE TAPE RUNS ON ITS OWN");
    }
    if (button(ID(1), col(r, 3, 1, GAP), t->pal[1], false, "GRAB A BAR")) grab_from_tape();
    char label[16];
    snprintf(label, sizeof(label), "WIPE %d", g_app.tape.track + 1);
    if (button(ID(2), col(r, 3, 2, GAP), t->pal[0], false, label) && g_app.tape.used[g_app.tape.track]) {
        char q[32];
        snprintf(q, sizeof(q), "WIPE TRACK %d?", g_app.tape.track + 1);
        ask(q, "WIPE", wipe);
    }
}

void page_tape(R r) {
    if (g_phone.wide) {
        track_row(&r);
        R low = cut_bottom(&r, 44, GAP), low2 = cut_bottom(&r, 44, GAP);
        transport(cut_left(&low2, low2.w * 0.5f, GAP));
        speed(low2);
        tools(low);
    } else {
        transport(cut_top(&r, 50, GAP));
        speed(cut_bottom(&r, 44, GAP));
        tools(cut_bottom(&r, 44, GAP));
    }
    const R heads = cut_left(&r, g_phone.wide ? 190 : 92, GAP);
    for (int k = 0; k < TAPE_TRACKS; k++) track_head(row(heads, TAPE_TRACKS, k, GAP), k);
    lanes(r);
}
