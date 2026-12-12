// page_tape.c -- the four-track: lanes that run past the playhead (drag
// them to scrub), measured in bars; what each track records; the transport;
// and BOUNCE, which turns a part into audio on a track.

#define FILE_ID 7
#include <math.h>
#include <stdio.h>

#include "vm_android.h"
#include "phone.h"
#include "shapes.h"
#include "ui.h"

#define GAP 6.0f

static void wipe(void) { tape_wipe(g_app.tape.track); }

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
    if (button_now(ID(k), cut_left(&top, top.w * 0.5f, 3), hue(k), tp->track == k, n)) tape_select(k);
    if (button_now(ID(k), top, hue(0), tp->muted[k], "M")) tape_mute(k, !tp->muted[k]);
    // What it records.
    if (button(ID(k), source, all ? hue(4) : track_rgb(src), all ? OFF : ACT, all ? "ALL" : kSrc[src])) tape_source_next(k);
}

static void lanes(R r) {
    static float v;
    const Theme *t = ui_theme();
    const TapeStatus *tp = &g_app.tape;
    const float bar = tp->bar > 0 ? tp->bar : 2, per_s = r.w / ((g_phone.wide ? 5 : 2.5f) * bar);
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
    const int here = (int)(tp->seconds / bar * 4);  // beats
    for (int q = here - 12; q <= here + 13; q++) {
        const float at = q * bar / 4, x = mid_x + (at - tp->seconds) * per_s;
        if (q < 0 || x <= 0 || x >= in.w || at > tp->length + 0.01f) continue;
        const bool line = q % 4 == 0;
        sh_rect(in.x + x, in.y, line ? 2 : 1, in.h, rgba(t->ink, line ? 0x50 : 0x1C));
    }
    for (int k = 0; k < TAPE_TRACKS; k++) {
        const float y = in.y + k * lh, cy = y + lh / 2;
        const uint32_t face = hue(k);
        if (tp->track == k) sh_rect(in.x, y, in.w, lh, rgba(face, 0x28));
        if (k) sh_rect(in.x, y, in.w, 1, rgba(t->ink, 0x40));
        for (float px = 1; px < in.w - 1; px += 3) {
            const float s = tp->seconds + (px - mid_x) / per_s;
            if (s < 0 || s >= tp->length) continue;
            const float pk = tape_peak(k, (int)(s * TAPE_RATE / TAPE_PEAK_BLOCK)) * (lh / 2 - 4);
            if (pk >= 0.4f) sh_rect(in.x + px, cy - pk, 2.2f, pk * 2, rgba(face, tp->muted[k] ? 0x48 : 0xF0));
        }
        // Where a loop goes round: a notch each side of the line.
        const float loop = tp->loop[k] * bar;
        for (int n = loop > 0 ? (int)((tp->seconds - mid_x / per_s) / loop) : 0; loop > 0; n++) {
            const float x = mid_x + (n * loop - tp->seconds) * per_s;
            if (x >= in.w - 8 || n * loop > tp->length + 0.01f) break;
            if (n < 0 || x < 8) continue;
            sh_rect(in.x + x - 1, y, 3, lh, opaque(t->ink));
            sh_tri(in.x + x + 6, cy, 6, 0, opaque(t->ink));
        }
        if (!tp->used[k]) text(in.x + in.w - 10, cy, 11, rgba(t->ink, 0x70), RIGHT, 0, "EMPTY");
    }
    for (int n = here / 4 - 3; n <= here / 4 + 4; n++) {  // the bars' numbers, over it all
        const float x = mid_x + (n * bar - tp->seconds) * per_s;
        if (n < 0 || x <= 0 || x >= in.w - 16 || n * bar >= tp->length - 0.01f) continue;
        char num[8];
        snprintf(num, sizeof(num), "%d", n + 1);
        const float w = gfx_android_text_width(num, 12 / 27.6f) + 8;
        sh_rect(in.x + x, in.y + in.h - 16, w, 16, opaque(t->ink));
        text(in.x + x + w / 2, in.y + in.h - 8, 12, opaque(t->card), CENTER, 0, num);
    }
    const u32 head = opaque(tp->recording ? hue(0) : t->ink);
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
    reel(r.x + 8 + s, cy, s, turn, hue(1));
    reel(r.x + r.w - 11 - s, cy, s, turn * 0.8f, hue(2));
    int bar, beat;
    tape_where(&bar, &beat);
    textf(r.x + r.w / 2 - 1.5f, cy, 16, opaque(ink_on(t, t->card)), CENTER, r.w - 4 * s - 24, "BAR %d.%d", bar, beat);
}

static void transport(R r) {
    const Theme *t = ui_theme();
    const TapeStatus *tp = &g_app.tape;
    if (icon_button_now(ID(0), cut_left(&r, 50, GAP), hue(2), ACT, IC_REWIND)) tape_button(TAPE_HIT_REW);
    if (icon_button_now(ID(1), cut_left(&r, 62, GAP), hue(3), tp->playing ? ON : ACT, tp->playing ? IC_STOP : IC_PLAY)) tape_button(TAPE_HIT_PLAY);
    const bool lit = g_app.tape_armed && (!tp->recording || ((g_tick / 14) & 1));
    if (icon_button_now(ID(2), cut_left(&r, 50, GAP), hue(0), lit, IC_REC)) {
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
    if (button_now(ID(0), cut_right(&r, 62, GAP), hue(2), ACT, "x1")) tape_speed(1);
    if (slider_mid(ID(1), r, hue(1), &v, "SPEED", val)) {
        float s = v * 4 - 2;
        for (int snap = -1; snap <= 1; snap++)
            if (fabsf(s - snap) < 0.12f) s = (float)snap;
        if (s != now) tape_speed(s);
    }
}

// --- BOUNCE: what to turn into audio, and what's on tape already

static void bounce_row(R r, int i, int src) {
    const Theme *t = ui_theme();
    int track;
    const BounceState st = bounce_state(src, &track);
    char name[32], what[40];
    if (src < 0) snprintf(name, sizeof(name), "EVERYTHING");
    else if (src == MIX_DRUMS) snprintf(name, sizeof(name), "DRUMS");
    else snprintf(name, sizeof(name), "%d %s", src + 1, sound_get(g_app.parts[src].sound)->name);
    switch (st) {
        case BOUNCE_WAIT: snprintf(what, sizeof(what), "WAITING FOR THE TOP: TAP TO CANCEL"); break;
        case BOUNCE_REC: snprintf(what, sizeof(what), "RECORDING ON TAPE %d: TAP TO CANCEL", track + 1); break;
        case BOUNCE_ON_TAPE: snprintf(what, sizeof(what), "ON TAPE %d: TAP TO PLAY IT LIVE AGAIN", track + 1); break;
        default: snprintf(what, sizeof(what), "LIVE: TAP TO BOUNCE IT"); break;
    }
    const uint32_t rgb = src < 0 ? hue(4) : track_rgb(src), face = st == BOUNCE_LIVE ? t->card : rgb;
    if (button(ID(i), r, rgb, st != BOUNCE_LIVE, "")) {
        bounce(src);
        if (st == BOUNCE_LIVE) sheet_close();
    }
    const float d = st != BOUNCE_LIVE ? 2 : 0;
    const u32 ink = opaque(ink_on(t, face));
    text(r.x + 14 + d, r.y + r.h * 0.33f + d, 16, ink, LEFT, r.w - 28, name);
    text(r.x + 14 + d, r.y + r.h * 0.69f + d, 10.5f, ink, LEFT, r.w - 28, what);
}
static void bounce_sheet(R r) {
    const Theme *t = ui_theme();
    const int bars = seq_bars(&g_app.pattern);
    const R top = cut_top(&r, 40, 4);
    char line[64];
    snprintf(line, sizeof(line), bars > 1 ? "ONCE ROUND PATTERN %c (%d BARS), AS AUDIO ON A TAPE TRACK." : "ONCE ROUND PATTERN %c (%d BAR), AS AUDIO ON A TAPE TRACK.",
             'A' + g_app.seq.slot, bars);
    text(top.x + 4, top.y + 10, 12, opaque(t->on_bg), LEFT, top.w - 8, line);
    text(top.x + 4, top.y + 28, 12, opaque(t->on_bg), LEFT, top.w - 8, "IT LOOPS THERE, AND THE LIVE ONE IS MUTED.");
    if (g_phone.wide) {
        for (int k = 0; k < TAPE_SOURCES + 1; k++) bounce_row(col(row(r, 3, k / 2, GAP), k == 4 ? 1 : 2, k & 1, GAP), k, k < TAPE_SOURCES ? k : TAPE_SRC_ALL);
        return;
    }
    for (int k = 0; k < TAPE_SOURCES + 1; k++) bounce_row(row(r, TAPE_SOURCES + 1, k, GAP), k, k < TAPE_SOURCES ? k : TAPE_SRC_ALL);
}

// --- a bar of it as a sample: saved; does a part want it?

static void sample_sheet(R r) {
    const Theme *t = ui_theme();
    char line[56];
    snprintf(line, sizeof(line), "%s IS IN YOUR SAMPLES.", g_app.tape_sample);
    const R top = cut_top(&r, 40, 6);
    text(top.x + 4, top.y + 10, 14, opaque(t->on_bg), LEFT, top.w - 8, line);
    text(top.x + 4, top.y + 30, 12, opaque(t->on_bg), LEFT, top.w - 8, "PLAY IT ON A PART (ITS SOUND BECOMES THE SAMPLE)?");
    const R parts = cut_top(&r, 48, GAP);
    for (int k = 0; k < PARTS; k++) {
        char label[24];
        snprintf(label, sizeof(label), "%d %s", k + 1, sound_get(g_app.parts[k].sound)->name);
        if (button(ID(k), col(parts, PARTS, k, GAP), track_rgb(k), ACT, label)) {
            tape_bar_use(k);
            pick_track(k);
            sheet_close();
        }
    }
    if (button(ID(9), cut_top(&r, 40, 0), t->card, ACT, "NO, JUST KEEP IT")) sheet_close();
}

static void tools(R r) {
    const int k = g_app.tape.track, loop = g_app.tape.loop[k];
    const bool wide = g_phone.wide;
    const R a = wide ? r : row(r, 2, 0, GAP), b = wide ? r : row(r, 2, 1, GAP);
    char label[24];
    if (button(ID(0), wide ? col(a, 5, 0, GAP) : col(a, 2, 0, GAP), hue(0), g_app.tape.bounce ? ON : ACT, "BOUNCE..."))
        sheet_open(bounce_sheet, g_phone.wide ? 620 : 380, g_phone.wide ? 220 : 360, "BOUNCE TO TAPE");
    if (button(ID(1), wide ? col(a, 5, 1, GAP) : col(a, 2, 1, GAP), hue(1), ACT, "BAR TO SAMPLE") && tape_bar_to_sample())
        sheet_open(sample_sheet, 380, 150, "SAMPLE SAVED");
    if (loop) snprintf(label, sizeof(label), "%d LOOPS %d BAR%s", k + 1, loop, loop > 1 ? "S" : "");
    else snprintf(label, sizeof(label), "%d: NO LOOP", k + 1);
    if (button(ID(2), wide ? col(b, 5, 2, GAP) : col(b, 3, 0, GAP), hue(k), loop > 0, label)) tape_loop_next(k);
    if (button(ID(3), wide ? col(b, 5, 3, GAP) : col(b, 3, 1, GAP), hue(3), g_app.tape_link, "WITH THE BEAT")) {
        tape_button(TAPE_HIT_LINK);
        notice(g_app.tape_link ? "TAPE AND SEQUENCER RUN TOGETHER" : "THE TAPE RUNS ON ITS OWN");
    }
    snprintf(label, sizeof(label), "WIPE %d", k + 1);
    if (button(ID(4), wide ? col(b, 5, 4, GAP) : col(b, 3, 2, GAP), hue(0), ACT, label) && g_app.tape.used[k]) {
        char q[32];
        snprintf(q, sizeof(q), "WIPE TRACK %d?", k + 1);
        ask(q, "WIPE", wipe);
    }
}

void page_tape(R r) {
    if (g_phone.wide) {
        track_row(&r);
        R low = section_bottom(&r, 38, NULL), low2 = section_bottom(&r, 40, NULL);
        transport(cut_left(&low2, low2.w * 0.5f, 14));
        speed(low2);
        tools(low);
    } else {
        transport(section(&r, 48, "TAPE"));
        speed(section_bottom(&r, 40, "SPEED"));
        tools(section_bottom(&r, 86, "TOOLS"));
    }
    const R heads = cut_left(&r, g_phone.wide ? 190 : 92, GAP);
    for (int k = 0; k < TAPE_TRACKS; k++) track_head(row(heads, TAPE_TRACKS, k, GAP), k);
    lanes(r);
}
