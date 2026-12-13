// page_tape.c -- the four-track: lanes that run past the playhead (drag
// them to scrub), measured in bars; what each track records; the transport;
// and BOUNCE, which turns a part into audio on a track.

#define FILE_ID 7
#include <math.h>
#include <stdio.h>

#include "vm_android.h"
#include "motif.h"
#include "phone.h"
#include "shapes.h"
#include "ui.h"

#define GAP 6.0f

static void wipe(void) { tape_wipe(g_app.tape.track); }

static void track_head(R r, int k) {
    const Theme *t = ui_theme();
    const TapeStatus *tp = &g_app.tape;
    const TapeLabel *l = &g_app.tape_on[k];
    R top = g_phone.wide ? cut_left(&r, r.w * 0.5f, 3) : row(r, 2, 0, 3);
    const R on = g_phone.wide ? r : row(r, 2, 1, 3);
    char n[4], has[32], with[24] = "";
    snprintf(n, sizeof(n), "%d", k + 1);
    if (button_now(ID(k), cut_left(&top, top.w * 0.5f, 3), hue(k), tp->track == k, n)) tape_select(k);
    if (button_now(ID(k), top, hue(0), tp->muted[k], "M")) tape_mute_toggle(k);
    // What's on it, and when it plays.
    tape_label(k, has, sizeof(has));
    if (tp->used[k] && l->slot != TAPE_ANY_SLOT) snprintf(with, sizeof(with), "PATTERN %c", 'A' + l->slot);
    else if (tp->used[k]) snprintf(with, sizeof(with), "ALL PATTERNS");
    if (claim(ID(k), on)) tape_select(k);
    const uint32_t face = tp->used[k] ? t->card : rgb_lerp(t->card, t->bg_a, 0.6f);
    flat(rect(on.x, on.y + 1, on.w - 3, on.h - 5), face, t->ink);
    const u32 ink = rgba(ink_on(t, t->card), tp->used[k] ? 0xFF : 0x80);
    const float x = on.x + 7, w = on.w - 16, y = on.y - 1.5f;
    text(x, y + on.h * (with[0] ? 0.34f : 0.5f), 12, ink, LEFT, w, has);
    if (with[0]) text(x, y + on.h * 0.7f, 9, ink, LEFT, w, with);
}

// Who's on track k: the drums, or the first part on it.
static void rider(int k, float x, float y, float size) {
    const TapeStatus *tp = &g_app.tape;
    const int parts = g_app.tape_on[k].parts;
    int who = DRUMS;
    for (int p = PARTS - 1; p >= 0; p--)
        if ((parts >> p) & 1) who = p;
    if ((parts >> DRUMS) & 1) who = DRUMS;
    const int sound = track_sound(who);
    const bool asleep = tp->muted[k] || !tp->playing;
    const float e = asleep ? 0 : fminf(1, 2 * tape_peak(k, (int)(tp->seconds * TAPE_RATE / TAPE_PEAK_BLOCK)));
    critter(sound < 0 ? MO_CIRCLE : sound_get(sound)->motif, sound + 1, x, y, size, hue(k), e, asleep);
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
    for (int k = 0; k < TAPE_TRACKS; k++)
        if (tp->used[k]) rider(k, in.x + mid_x, in.y + (k + 0.55f) * lh, fminf(17, lh * 0.26f));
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

// --- BOUNCE: what, onto which track, and what happens to what's on that

static void label_at(R r, const char *s) { text(r.x + 2, r.y + r.h / 2, 12, opaque(ui_theme()->on_bg), LEFT, r.w, s); }

static void bounce_going(R r) {
    const Theme *t = ui_theme();
    float at;
    const BounceState st = bounce_state(&at);
    if (st == BOUNCE_OFF) {  // done: the page shows it
        sheet_close();
        return;
    }
    const int src = g_app.bounce_src, bars = seq_bars(&g_app.pattern);
    uint32_t rgb = hue(4);
    for (int k = MIX_STRIPS - 1; k >= 0; k--)
        if ((src >> k) & 1) rgb = track_rgb(k);
    const u32 ink = opaque(t->on_bg);
    char line[48], name[24];
    bounce_name(src, name, sizeof(name));
    snprintf(line, sizeof(line), "%s > TAPE %d", name, g_app.bounce_track + 1);
    text(r.x + r.w / 2, cut_top(&r, 30, 8).y + 15, 22, ink, CENTER, r.w, line);
    if (st == BOUNCE_READY) snprintf(line, sizeof(line), "WAITING FOR SILENCE...");
    else if (st == BOUNCE_TAIL) snprintf(line, sizeof(line), "...AND WHAT RINGS ON AFTER IT");
    else snprintf(line, sizeof(line), "RECORDING PATTERN %c: BAR %d OF %d", 'A' + g_app.seq.slot, (int)(fminf(at, 0.999f) * bars) + 1, bars);
    text(r.x + r.w / 2, cut_top(&r, 18, 12).y + 9, 13, ink, CENTER, r.w, line);
    const R b = cut_top(&r, 26, 16);
    card(b, t->card, true);
    const R in = {b.x + 4, b.y + 4, b.w - 8, b.h - 8};
    sh_rect(in.x, in.y, in.w * at, in.h, opaque(st == BOUNCE_TAIL && ((g_tick / 10) & 1) ? rgb_lerp(rgb, t->ink, 0.3f) : rgb));
    if (button(ID(0), cut_top(&r, 46, 0), t->card, ACT, "CANCEL")) bounce_cancel();
}

static void bounce_sheet(R r) {
    const Theme *t = ui_theme();
    const TapeStatus *tp = &g_app.tape;
    const bool wide = r.w > 560;
    const int src = g_app.bounce_src, track = g_app.bounce_track;
    const R foot = cut_bottom(&r, 48, 10);
    R what = wide ? cut_left(&r, r.w * 0.4f, 14) : cut_top(&r, 18 + 42 * 2 + 4, 12);
    char line[64], name[24];
    snprintf(line, sizeof(line), "1. RECORD FROM PATTERN %c: ANY MIX OF THESE", 'A' + g_app.seq.slot);
    label_at(cut_top(&what, 14, 4), line);
    for (int k = 0; k <= MIX_STRIPS; k++) {
        const bool all = k == MIX_STRIPS, on = src & (all ? TAPE_HAS_MIX : 1 << k);
        const R c = k < PARTS ? col(row(what, 2, 0, 4), PARTS, k, 4) : col(row(what, 2, 1, 4), 2, k - PARTS, 4);
        const uint32_t rgb = all ? hue(4) : track_rgb(k);
        if (all ? button(ID(k), c, rgb, on, "EVERYTHING") : creature_button(ID(k), c, rgb, on, 0, k, strip_name(k))) bounce_pick(k);
        const bool none = bounce_empty(all ? TAPE_HAS_MIX : 1 << k);
        if (none || all) text(c.x + c.w / 2, c.y + c.h - 10, 8.5f, opaque(ink_on(t, on ? rgb : t->card)), CENTER, c.w - 8, none ? "EMPTY" : "THE TAPE AND FX TOO");
    }
    label_at(cut_top(&r, 14, 4), "2. ONTO");
    const bool used = tp->used[track];
    R how = cut_bottom(&r, used ? 58 : 18, 8);
    for (int k = 0; k < TAPE_TRACKS; k++) {
        const R c = row(r, TAPE_TRACKS, k, 4);
        const bool on = track == k;
        const uint32_t face = on ? hue(k) : t->card;
        char has[32], label[56];
        tape_label(k, has, sizeof(has));
        if (!tp->used[k]) snprintf(label, sizeof(label), "EMPTY");
        else if (g_app.tape_on[k].slot == TAPE_ANY_SLOT) snprintf(label, sizeof(label), "HAS %s", has);
        else snprintf(label, sizeof(label), "HAS %s (PATTERN %c)", has, 'A' + g_app.tape_on[k].slot);
        if (button(ID(k), c, hue(k), on, "")) g_app.bounce_track = k;
        const float d = on ? 2 : 0;
        const u32 ink = opaque(ink_on(t, face));
        textf(c.x + 12 + d, c.y + c.h / 2 - 1.5f + d, 14, ink, LEFT, 60, "TAPE %d", k + 1);
        text(c.x + 84 + d, c.y + c.h / 2 - 1.5f + d, 11, ink, LEFT, c.w - 96, label);
    }
    if (used) {
        const R b = cut_top(&how, 40, 4);
        if (button(ID(0), col(b, 2, 0, 4), hue(3), g_app.bounce_merge, "MERGE WITH IT")) g_app.bounce_merge = true;
        if (button(ID(1), col(b, 2, 1, 4), hue(1), !g_app.bounce_merge, "REPLACE IT")) g_app.bounce_merge = false;
        label_at(how, g_app.bounce_merge ? "BOTH WILL PLAY FROM THIS TRACK." : "WHAT'S THERE NOW IS GONE.");
    } else {
        label_at(how, "IT PLAYS FROM THERE INSTEAD OF LIVE.");
    }
    const bool empty = bounce_empty(src);
    bounce_name(src, name, sizeof(name));
    if (!src) snprintf(line, sizeof(line), "PICK WHAT TO RECORD");
    else if (empty) snprintf(line, sizeof(line), "PATTERN %c HAS NOTHING FOR THAT", 'A' + g_app.seq.slot);
    else snprintf(line, sizeof(line), "%s %s %s TAPE %d", used ? g_app.bounce_merge ? "MERGE" : "PUT" : "RECORD", name, used && g_app.bounce_merge ? "WITH" : "ONTO", track + 1);
    if (button(ID(2), foot, hue(0), empty ? OFF : ACT, line)) {
        bounce_start();
        if (bounce_state(NULL) != BOUNCE_OFF) sheet_open(bounce_going, 400, 168, "BOUNCING");
    }
}

// --- a bar of it as a sample: saved; does a part want it?

static void sample_sheet(R r) {
    const Theme *t = ui_theme();
    char line[56];
    snprintf(line, sizeof(line), "%s IS IN YOUR SAMPLES.", g_app.tape_sample);
    const R top = cut_top(&r, 40, 6);
    text(top.x + 4, top.y + 10, 14, opaque(t->on_bg), LEFT, top.w - 8, line);
    text(top.x + 4, top.y + 30, 12, opaque(t->on_bg), LEFT, top.w - 8, "PLAY IT ON A PART (ITS SOUND BECOMES THE SAMPLER)?");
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
    if (button(ID(0), wide ? col(a, 6, 0, GAP) : col(a, 3, 0, GAP), hue(0), ACT, "BOUNCE...")) {
        if (bounce_state(NULL) != BOUNCE_OFF) {
            sheet_open(bounce_going, 400, 168, "BOUNCING");
        } else {
            bounce_defaults();
            sheet_open(bounce_sheet, wide ? 760 : 400, wide ? 290 : 450, "BOUNCE TO TAPE");
        }
    }
    if (button(ID(1), wide ? col(a, 6, 1, GAP) : col(a, 3, 1, GAP), hue(1), ACT, "BAR > SAMPLE") && tape_bar_to_sample())
        sheet_open(sample_sheet, 380, 150, "SAMPLE SAVED");
    if (button(ID(3), wide ? col(a, 6, 2, GAP) : col(a, 3, 2, GAP), hue(3), g_app.tape_link, "WITH THE BEAT")) {
        tape_button(TAPE_HIT_LINK);
        notice(g_app.tape_link ? "TAPE AND SEQUENCER RUN TOGETHER" : "THE TAPE RUNS ON ITS OWN");
    }
    if (loop) snprintf(label, sizeof(label), "%d LOOPS %d BAR%s", k + 1, loop, loop > 1 ? "S" : "");
    else snprintf(label, sizeof(label), "%d: NO LOOP", k + 1);
    if (button(ID(2), wide ? col(b, 6, 3, GAP) : col(b, 3, 0, GAP), hue(k), loop > 0, label)) tape_loop_next(k);
    const int slot = g_app.tape_on[k].slot;
    const bool only = g_app.tape.used[k] && slot != TAPE_ANY_SLOT;
    if (only) snprintf(label, sizeof(label), "%d: PATTERN %c ONLY", k + 1, 'A' + slot);
    else snprintf(label, sizeof(label), g_app.tape.used[k] ? "%d: ALL PATTERNS" : "%d IS EMPTY", k + 1);
    if (button(ID(5), wide ? col(b, 6, 4, GAP) : col(b, 3, 1, GAP), hue(only ? slot : k), only, label) && g_app.tape.used[k]) tape_slot_toggle(k);
    snprintf(label, sizeof(label), "WIPE %d", k + 1);
    if (button(ID(4), wide ? col(b, 6, 5, GAP) : col(b, 3, 2, GAP), hue(0), ACT, label) && g_app.tape.used[k]) {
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
