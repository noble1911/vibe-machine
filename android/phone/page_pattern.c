// page_pattern.c -- the sequencer: the drums on a grid, a part's notes on a
// piano roll. The grid zooms between a whole bar and half of one, and the
// strip above it is the whole pattern in miniature: touch it to go there.

#define FILE_ID 3
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "grooves.h"
#include "phone.h"
#include "shapes.h"
#include "ui.h"

#define GAP 6.0f
#define LANES (DRUM_LANES + 1)  // and the accents

static bool s_zoom;   // half a bar on screen instead of a whole one
static int s_half;    // ...which half
static RollTool s_tool;
static bool s_shots_bar;  // SHOTS shows a bar, instead of the whole pattern

static int view_steps(void) { return s_zoom ? SEQ_STEPS / 2 : SEQ_STEPS; }
static int view_first(void) { return g_app.bar_page * SEQ_STEPS + (s_zoom ? s_half * SEQ_STEPS / 2 : 0); }

// ------------------------------------------------------- the song (arranging)

// Where it is: the row, what comes next, the time, and the song as a line
// with a piece for each row.
static void song_line(R r) {
    const Theme *t = ui_theme();
    const SeqArrangement *a = &g_app.arr;
    SongPos pos;
    const bool going = song_pos(&pos);
    card(r, t->card, false);
    const R in = {r.x + 8, r.y, r.w - 19, r.h - 3};
    const u32 ink = opaque(ink_on(t, t->card));
    char line[48], next[24] = "THEN IT STOPS";
    if (!pos.rows) snprintf(line, sizeof(line), g_app.seq.song && g_app.seq.playing ? "PATTERN %c" : "NO ROWS YET", 'A' + g_app.seq.slot);
    else if (!going) snprintf(line, sizeof(line), "%d ROW%s, %d BARS", pos.rows, pos.rows > 1 ? "S" : "", pos.bars);
    else if (a->rows[pos.row].reps > 1) snprintf(line, sizeof(line), "ROW %d: %c, %d OF %d", pos.row + 1, 'A' + a->rows[pos.row].slot, g_app.seq.arr_rep + 1, a->rows[pos.row].reps);
    else snprintf(line, sizeof(line), "ROW %d: %c", pos.row + 1, 'A' + a->rows[pos.row].slot);
    if (pos.next >= 0) snprintf(next, sizeof(next), "NEXT: %c", 'A' + a->rows[pos.next].slot);
    text(in.x, in.y + in.h * 0.3f, 14, ink, LEFT, in.w * 0.62f, line);
    char secs[24];
    if (going) snprintf(secs, sizeof(secs), "%d:%02d / %d:%02d", (int)pos.secs / 60, (int)pos.secs % 60, (int)(pos.total + 0.5f) / 60, (int)(pos.total + 0.5f) % 60);
    else snprintf(secs, sizeof(secs), "%d:%02d", (int)(pos.total + 0.5f) / 60, (int)(pos.total + 0.5f) % 60);
    if (pos.rows) text(in.x + in.w, in.y + in.h * 0.3f, 12, ink, RIGHT, in.w * 0.36f, secs);
    if (going) text(in.x + in.w, in.y + in.h * 0.62f, 9.5f, ink, RIGHT, in.w * 0.4f, next);
    float x = in.x;
    const float y = in.y + in.h * 0.78f, h = in.h * 0.14f;
    for (int i = 0, bar = 0; i < pos.rows; i++) {
        const int bars = a->rows[i].reps * g_app.seq.slot_bars[a->rows[i].slot];
        const float w = in.w * bars / pos.bars;
        const uint32_t c = hue(a->rows[i].slot);
        sh_rect(x, y, w - 1.5f, h, rgba(c, 0x50));
        const float done = !going ? 0 : i < pos.row ? 1 : i == pos.row ? pos.row_at : 0;
        sh_rect(x, y, (w - 1.5f) * done, h, opaque(c));
        if (going && i == pos.row) sh_rect(x + (w - 1.5f) * done - 1, y - 3, 2.5f, h + 6, ink);
        x += w;
        bar += bars;
    }
}

static void arrange_row(R r, int i) {
    const Theme *t = ui_theme();
    const SeqArrangement *a = &g_app.arr;
    const SeqArrRow *w = &a->rows[i];
    const uint32_t pal = hue(w->slot);
    const bool on = i == g_app.arr_sel, going = g_app.seq.song && g_app.seq.playing && g_app.seq.arr_row >= 0, now = going && g_app.seq.arr_row == i;
    const uint32_t face = going && !now ? rgb_lerp(pal, t->card, 0.5f) : pal;  // the playing one stands out
    if (button(ID(i), r, face, ACT, "")) g_app.arr_sel = on ? -1 : i;
    const u32 ink = opaque(ink_on(t, face));
    const float cx = r.x + r.w / 2 + 0.5f;
    char what[8];
    snprintf(what, sizeof(what), w->reps > 1 ? "%c x%d" : "%c", 'A' + w->slot, w->reps & 15);
    text(cx, r.y + r.h * 0.36f, r.h > 36 ? 15 : 13, ink, CENTER, r.w - 6, what);
    // Who plays: the tracks, then the tape's tracks.
    int dots = MIX_STRIPS;
    for (int k = 0; k < TAPE_TRACKS; k++) dots += g_app.tape.used[k];
    const float pitch = fminf(6, (r.w - 10) / dots);
    float x = cx - pitch * dots / 2;
    for (int k = 0; k < SEQ_ARR_TAPE + TAPE_TRACKS; k++) {
        const bool tape = k >= SEQ_ARR_TAPE;
        if (tape && !g_app.tape.used[k - SEQ_ARR_TAPE]) continue;
        const bool plays = !((w->mutes >> k) & 1u);
        if (tape) sh_rect(x, r.y + r.h * 0.66f + 1, pitch - 1.5f, 2, rgba(ink_on(t, face), plays ? 0xFF : 0x30));
        else sh_rect(x, r.y + r.h * 0.66f, pitch - 1.5f, 4, rgba(ink_on(t, face), plays ? 0xFF : 0x30));
        x += pitch;
    }
    if (now) {  // fills as it goes round
        SongPos pos;
        song_pos(&pos);
        sh_rect(r.x + 2, r.y + r.h - 7, (r.w - 7) * pos.row_at, 4, ink);
    }
    if (on) {
        const R o = inset(r, -2.5f);
        const u32 c = opaque(t->on_bg);
        sh_rect(o.x, o.y, o.w, 2.5f, c), sh_rect(o.x, o.y + o.h - 2.5f, o.w, 2.5f, c);
        sh_rect(o.x, o.y, 2.5f, o.h, c), sh_rect(o.x + o.w - 2.5f, o.y, 2.5f, o.h, c);
    }
}

// The picked row: its pattern, who plays in it, how often, its place.
static void arrange_edit(R edit) {
    const Theme *t = ui_theme();
    const u32 on_bg = opaque(t->on_bg);
    const SeqArrangement *a = &g_app.arr;
    if (g_app.arr_sel < 0 || g_app.arr_sel >= a->count) {
        static const char *const kHelp[3] = {"A SONG IS A LIST OF PATTERNS.", "+ ADDS THE PATTERN YOU'RE ON TO IT.", "WITHOUT ANY, IT GOES THROUGH THEM ALL."};
        if (edit.h > 130) band(edit.x, edit.w, edit.y + edit.h * 0.5f + 50, 26);
        if (a->count) text(edit.x + 2, edit.y + 12, 13, on_bg, LEFT, edit.w, "TAP A ROW TO CHANGE IT, + TO ADD ONE.");
        for (int i = 0; i < 3 && !a->count; i++) text(edit.x + 2, edit.y + 12 + i * 20, 13, on_bg, LEFT, edit.w, kHelp[i]);
        return;
    }
    const SeqArrRow *w = &a->rows[g_app.arr_sel];
    const float h = (edit.h - 14 - 3 * GAP) / 4;
    char title[32];
    snprintf(title, sizeof(title), "ROW %d PLAYS", g_app.arr_sel + 1);
    text(edit.x + 2, cut_top(&edit, 14, 0).y + 5, 12, on_bg, LEFT, edit.w, title);
    const R slots = cut_top(&edit, h, GAP);
    for (int k = 0; k < SEQ_SLOTS; k++) {
        const char label[2] = {(char)('A' + k), 0};
        if (button(ID(k), col(slots, SEQ_SLOTS, k, 4), hue(k), w->slot == k, label)) arr_set_slot(k);
    }
    const R parts = cut_top(&edit, h, GAP);
    for (int k = 0; k < MIX_STRIPS; k++)
        if (button(ID(k), col(parts, MIX_STRIPS, k, 4), track_rgb(k), !((w->mutes >> k) & 1u), strip_name(k))) arr_hit(ARR_HIT_MUTE + k);
    const R tapes = cut_top(&edit, h, GAP);  // ...and from the tape
    for (int k = 0; k < TAPE_TRACKS; k++) {
        const R c = col(tapes, TAPE_TRACKS, k, 4);
        const bool used = g_app.tape.used[k], on = used && !((w->mutes >> (SEQ_ARR_TAPE + k)) & 1u);
        char has[32], label[40];
        tape_label(k, has, sizeof(has));
        snprintf(label, sizeof(label), "TAPE %d", k + 1);
        if (!used) {
            flat(inset(c, 2), rgb_lerp(t->card, t->bg_a, 0.6f), t->ink);
            text(c.x + c.w / 2, c.y + c.h / 2, 10, rgba(ink_on(t, t->card), 0x80), CENTER, c.w - 8, label);
            continue;
        }
        if (button(ID(k), c, hue(k), on, "")) arr_hit(ARR_HIT_MUTE + SEQ_ARR_TAPE + k);
        const float d = on ? 2 : 0;
        const u32 ink = opaque(ink_on(t, on ? hue(k) : t->card));
        text(c.x + c.w / 2 - 1 + d, c.y + c.h * 0.3f + d, 11, ink, CENTER, c.w - 10, label);
        text(c.x + c.w / 2 - 1 + d, c.y + c.h * 0.66f + d, 9, ink, CENTER, c.w - 10, has);
    }
    if (button(ID(0), cut_right(&edit, 76, GAP), hue(0), ACT, "REMOVE")) arr_hit(ARR_HIT_DEL);
    if (icon_button(ID(1), cut_left(&edit, 40, 2), hue(2), ACT, IC_LEFT)) arr_move(-1);
    if (icon_button(ID(2), cut_left(&edit, 40, GAP), hue(2), ACT, IC_RIGHT)) arr_move(1);
    if (icon_button_now(ID(3), cut_left(&edit, 40, 2), hue(3), ACT, IC_MINUS)) arr_set_reps(w->reps - 1);
    if (icon_button_now(ID(4), cut_right(&edit, 40, 2), hue(3), ACT, IC_PLUS)) arr_set_reps(w->reps + 1);
    card(edit, t->card, false);
    textf(edit.x + edit.w / 2 - 1.5f, edit.y + edit.h / 2 - 1.5f, 13, opaque(ink_on(t, t->card)), CENTER, edit.w - 8, w->reps > 1 ? "%d TIMES" : "ONCE", w->reps);
}

static void arrange_sheet(R r) {
    const SeqArrangement *a = &g_app.arr;
    const bool wide = r.w > 600, song = g_app.seq.song;
    R left = wide ? cut_left(&r, r.w * 0.5f, 14) : r;
    const float bh = wide ? 34 : 40;
    // What PLAY plays: the way into the song, and back out of it.
    R modes = cut_top(&left, bh, 8);
    char pat[16];
    snprintf(pat, sizeof(pat), "PATTERN %c", 'A' + g_app.seq.slot);
    text(modes.x + 2, modes.y + modes.h / 2, 12, opaque(ui_theme()->on_bg), LEFT, 74, "PLAY PLAYS");
    cut_left(&modes, 80, 0);
    if (button(ID(0), col(modes, 2, 0, GAP), hue(g_app.seq.slot), !song, pat)) song_mode(false);
    if (button(ID(1), col(modes, 2, 1, GAP), hue(1), song, "THE SONG")) song_mode(true);
    R now = cut_top(&left, wide ? 42 : 48, 8);
    const bool going = song && g_app.seq.playing;
    if (icon_button_now(ID(2), cut_left(&now, 54, GAP), hue(1), going ? ON : ACT, going ? IC_STOP : IC_PLAY)) song_play();
    song_line(now);
    R end = cut_top(&left, wide ? 30 : 34, 12);
    text(end.x + 2, end.y + end.h / 2, 12, opaque(ui_theme()->on_bg), LEFT, 70, "AT THE END");
    cut_left(&end, 80, 0);
    if (button(ID(3), col(end, 2, 0, GAP), hue(0), !a->loop, "STOP") && a->loop) arr_hit(ARR_HIT_END);
    if (button(ID(4), col(end, 2, 1, GAP), hue(3), a->loop, "START AGAIN") && !a->loop) arr_hit(ARR_HIT_END);
    if (!wide) r = cut_bottom(&left, 14 + 4 * 40 + 3 * GAP, 12);
    const int rows = SEQ_ARR_ROWS / 8;
    const R grid = {left.x, left.y, left.w, fminf(left.h, rows * 50)};
    for (int i = 0; i <= a->count && i < SEQ_ARR_ROWS; i++) {
        const R c = col(row(grid, rows, i / 8, 5), 8, i % 8, 5);
        if (i < a->count) arrange_row(c, i);
        else if (icon_button(ID(i), c, hue(0), ACT, IC_PLUS)) {
            if (a->count == 0) seq_set_song(true);
            arr_hit(ARR_HIT_CELL + i);
            break;
        }
    }
    arrange_edit(r);
}
void song_open(void) { sheet_open(arrange_sheet, g_phone.wide ? 800 : 430, g_phone.wide ? 300 : 560, "SONG"); }

// ------------------------------------------------------------ the controls

static void slots(R r, int cols) {
    const Theme *t = ui_theme();
    const int rows = SEQ_SLOTS / cols;
    for (int k = 0; k < SEQ_SLOTS; k++) {
        const R c = col(row(r, rows, k / cols, 4), cols, k % cols, 4);
        const bool on = g_app.seq.slot == k, next = g_app.seq.queued == k, used = (g_app.seq.used >> k) & 1u;
        const uint32_t pal = hue(k);
        const char label[2] = {(char)('A' + k), 0};
        const int hit = hold_button(ID(k), c, pal, on || (next && (g_tick & 8)), label);
        if (hit == 1) pattern_slot(k);
        if (hit == 2) {
            char msg[40];
            snprintf(msg, sizeof(msg), "%c COPIED TO %c", 'A' + g_app.seq.slot, 'A' + k);
            pattern_copy_to(k);
            notice(msg);
        }
        if (used && !on) sh_circle(c.x + c.w - 11, c.y + 8, 3, opaque(pal));  // something in it
    }
}

// The whole pattern, small: the part's notes (or the drums), the playhead,
// and a frame around what's on screen.
static void overview(int id, R r) {
    const Theme *t = ui_theme();
    const SeqPattern *p = &g_app.pattern;
    const int len = seq_len(p);
    claim(id, r);
    const Finger *f = held(id);
    const R i = {r.x + 2, r.y + 2, r.w - 7, r.h - 7};
    if (f) {
        int s = (int)((f->x - i.x) / i.w * len);
        s = s < 0 ? 0 : s >= len ? len - 1 : s;
        g_app.bar_page = s / SEQ_STEPS;
        s_half = (s % SEQ_STEPS) / (SEQ_STEPS / 2);
    }
    card(r, t->card, false);
    const float sw = i.w / len;
    for (int b = 0; b < seq_bars(p); b++)
        if (b & 1) sh_rect(i.x + b * SEQ_STEPS * sw, i.y, SEQ_STEPS * sw, i.h, rgba(t->ink, 0x18));
    const u32 c = opaque(rgb_lerp(track_rgb(g_phone.track), t->ink, 0.25f));
    if (g_phone.track == SHOTS) {
        shots_overview(i);
    } else if (g_phone.track == DRUMS) {
        const float h = i.h / DRUM_LANES;
        for (int s = 0; s < len; s++)
            for (int l = 0; l < DRUM_LANES; l++)
                if ((p->drums[s] >> l) & 1u) sh_rect(i.x + s * sw, i.y + l * h, fmaxf(sw - 1, 1.5f), h, c);
    } else {
        int lo = 127, hi = 0;
        for (int n = 0; n < p->count; n++)
            if (p->notes[n].part == g_app.part) lo = p->notes[n].pitch < lo ? p->notes[n].pitch : lo, hi = p->notes[n].pitch > hi ? p->notes[n].pitch : hi;
        const float span = hi - lo < 12 ? 12 : hi - lo;
        for (int n = 0; n < p->count; n++) {
            const SeqRollNote *q = &p->notes[n];
            if (q->part != g_app.part || q->step >= len) continue;  // (a longer pattern's are still there)
            const float x = i.x + q->step * sw, w = fminf(q->len * sw - 0.7f, i.x + i.w - x);
            sh_rect(x, i.y + 3 + (i.h - 9) * (1 - (q->pitch - lo) / span), w, 3, c);
        }
    }
    if (g_app.seq.playing) sh_rect(i.x + g_app.seq.step * sw, i.y, 2, i.h, opaque(hue(0)));
    const float x = i.x + view_first() * sw, w = view_steps() * sw;
    const u32 ink = opaque(t->ink);
    if (view_steps() < len && (g_phone.track != SHOTS || s_shots_bar)) sh_rect(x, i.y, w, 2, ink), sh_rect(x, i.y + i.h - 2, w, 2, ink), sh_rect(x, i.y, 2, i.h, ink), sh_rect(x + w - 2, i.y, 2, i.h, ink);
}

static void length_button(R r) {
    char label[16];
    const int bars = seq_bars(&g_app.pattern);
    snprintf(label, sizeof(label), "%d BAR%s", bars, bars > 1 ? "S" : "");
    if (button(ID(0), r, hue(2), ACT, label)) pattern_length_next();
}
static void song_button(R r) {
    if (button(ID(0), r, hue(g_app.seq.song ? 0 : 1), g_app.seq.song ? ON : ACT, g_app.seq.song ? "SONG ON" : "SONG...")) song_open();
}

// ------------------------------------------------------- ready-made patterns

// Three of a kind. Lit: that's what `target` (a part, or the drums) has in
// this pattern now; one that another part has says so.
static void groove_row(R line, int kind, int target) {
    const Theme *t = ui_theme();
    const int genre = g_app.groove_genre;
    text(line.x, line.y + line.h / 2, 12, opaque(t->on_bg), LEFT, 54, groove_kind_name(kind));
    cut_left(&line, 58, 0);
    for (int k = 0; k < GROOVES_PER_KIND; k++) {
        const int i = kind * GROOVES_PER_KIND + k;
        const R c = col(line, GROOVES_PER_KIND, k, 4);
        const bool tapped = button(ID(i), c, hue(kind), groove_here(target) == genre * GROOVES + i, groove_name(genre, i));
        for (int p = 0; p < PARTS && kind != GROOVE_DRUMS; p++)
            if (p != target && groove_here(p) == genre * GROOVES + i) {
                const R tag = {c.x + 2, c.y + 2, 13, 11};
                sh_rect(tag.x, tag.y, tag.w, tag.h, opaque(track_rgb(p)));
                textf(tag.x + tag.w / 2, tag.y + tag.h / 2, 9, opaque(ink_on(t, track_rgb(p))), CENTER, 0, "%d", p + 1);
            }
        if (!tapped) continue;
        if (kind == GROOVE_DRUMS) g_phone.track = DRUMS;
        else if (g_phone.track == DRUMS) g_phone.track = g_app.part;
        groove_pick(genre, i);
    }
}

// Tap one and it's in the pattern, so you can go through them as it plays.
static void groove_sheet(R r) {
    const Theme *t = ui_theme();
    const bool wide = r.w > 500;
    const int cols = wide ? 6 : 3, lines = GROOVE_GENRES / cols, genre = g_app.groove_genre;
    const R genres = cut_top(&r, lines * (wide ? 32 : 34), 12);
    for (int k = 0; k < GROOVE_GENRES; k++)
        if (button_now(ID(k), col(row(genres, lines, k / cols, 4), cols, k % cols, 4), hue(k), genre == k, groove_genre_name(k))) g_app.groove_genre = k;
    R foot = cut_bottom(&r, 40, 12);
    const bool playing = g_app.seq.playing;
    if (icon_button_now(ID(0), cut_left(&foot, 52, GAP), hue(1), playing ? ON : ACT, playing ? IC_STOP : IC_PLAY)) start_pressed();
    if (icon_button(ID(1), cut_left(&foot, 52, GAP), hue(3), undo_any(false) ? ACT : OFF, IC_UNDO) && undo_any(false)) undo_step(false);
    char bpm[16];
    snprintf(bpm, sizeof(bpm), "%d BPM", groove_bpm(genre));
    if (button(ID(2), col(foot, 2, 0, GAP), hue(2), g_app.seq.bpm == groove_bpm(genre) ? ON : ACT, bpm)) groove_tempo(genre);
    if (button(ID(3), col(foot, 2, 1, GAP), hue(4), g_app.groove_sounds, g_app.groove_sounds ? "AND ITS SOUND" : "KEEP MY SOUND")) g_app.groove_sounds = !g_app.groove_sounds;
    // The drums; then what goes to a part, and which part that is.
    const float lh = (r.h - 2 * 10 - 4 * 3 - 18) / 5;
    R line = cut_top(&r, lh, 10);
    groove_row(line, GROOVE_DRUMS, PARTS);
    char has[64];
    const int on = groove_here(g_app.part);
    if (on >= 0) snprintf(has, sizeof(has), "PART %d HAS %s %s", g_app.part + 1, groove_genre_name(on / GROOVES), groove_name(on / GROOVES, on % GROOVES));
    else snprintf(has, sizeof(has), "PART %d HAS %s", g_app.part + 1, bounce_empty(1 << g_app.part) ? "NOTHING YET: PICK ONE" : "ITS OWN NOTES: A PICK REPLACES THEM");
    const R says = cut_top(&r, 14, 4);
    text(says.x, says.y + 7, 12, opaque(t->on_bg), LEFT, says.w, has);
    R parts = cut_top(&r, lh, 4);  // whose notes
    text(parts.x, parts.y + parts.h / 2, 12, opaque(t->on_bg), LEFT, 54, "FOR");
    cut_left(&parts, 58, 0);
    for (int k = 0; k < PARTS; k++) {
        char name[24];
        snprintf(name, sizeof(name), "PART %d", k + 1);
        if (creature_button(ID(k), col(parts, PARTS, k, 4), track_rgb(k), g_app.part == k, 0, k, name)) pick_track(k);
    }
    for (int kind = GROOVE_BASS; kind < GROOVE_KINDS; kind++) groove_row(cut_top(&r, lh, 4), kind, g_app.part);
}
static void groove_open(void) { sheet_open(groove_sheet, 640, 480, "READY-MADE PATTERNS"); }

// --------------------------------------------------------------- quantize

static void quantize_sheet(R r) {
    static const char *const kWhat[SEQ_Q_COUNT] = {
        "NOTHING MOVES: IT PLAYS BACK AS YOU PLAYED IT.", "32ND NOTES: FAST ROLLS.",       "16TH NOTE TRIPLETS.", "16TH NOTES: ONE STEP OF THE GRID.",
        "8TH NOTE TRIPLETS: A SWUNG, ROLLING FEEL.",      "8TH NOTES: TWO STEPS APART.", "ON THE BEAT."};
    const u32 on_bg = opaque(ui_theme()->on_bg);
    const int q = seq_quantize();
    text(r.x, cut_top(&r, 14, 8).y + 7, 13, on_bg, LEFT, r.w, "THE GRID: WHAT YOU PLAY AND DRAW LANDS ON IT");
    const R grids = cut_top(&r, 42 * 2 + 4, 10);
    if (button(ID(0), row(grids, 2, 0, 4), hue(3), q == SEQ_Q_OFF, "OFF: AS PLAYED")) seq_set_quantize(SEQ_Q_OFF);
    for (int k = 1; k < SEQ_Q_COUNT; k++)
        if (button(ID(k), col(row(grids, 2, 1, 4), SEQ_Q_COUNT - 1, k - 1, 4), hue(1), q == k, quantize_name(k))) {
            seq_set_quantize(k);
            if (seq_grid_cells(k) > SEQ_STEPS && !g_phone.wide) s_zoom = true;  // (else the cells are thinner than a finger)
        }
    text(r.x, cut_top(&r, 14, 18).y + 7, 13, on_bg, LEFT, r.w, kWhat[q]);
    char label[48];
    if (g_phone.track >= DRUMS) snprintf(label, sizeof(label), "MOVE THE %s ONTO %s", strip_name(g_phone.track), q ? quantize_name(q) : "IT");
    else snprintf(label, sizeof(label), "MOVE PART %c'S NOTES ONTO %s", (char)('1' + g_phone.track), q ? quantize_name(q) : "IT");
    text(r.x, cut_top(&r, 14, 8).y + 7, 13, on_bg, LEFT, r.w, "WHAT'S THERE ALREADY (UNDO PUTS IT BACK):");
    if (button(ID(0), cut_top(&r, 44, 0), hue(2), q ? ACT : OFF, label) && q) quantize_track(g_phone.track);
}
static void quantize_button(R r) {
    char label[24];
    snprintf(label, sizeof(label), "GRID %s", quantize_name(seq_quantize()));
    if (button(ID(0), r, hue(1), ACT, label)) sheet_open(quantize_sheet, 430, 244, "QUANTIZE");
}

// Three little groups: back and forth, what fills it (or empties it), the view.
static R edit_cell(R r, int i) {
    const float between = g_phone.wide ? 8 : 14, w = (r.w - 2 * between - 3 * 4) / 6;
    const int group = i < 2 ? 0 : i < 5 ? 1 : 2;
    return rect(r.x + i * w + (i - group) * 4 + group * between, r.y, w, r.h);
}
static void edit_buttons(R r) {
    if (g_phone.track == SHOTS) {
        const R all = cut_right(&r, r.w * 0.34f, 4);
        if (icon_button(ID(6), col(r, 3, 0, 4), hue(3), ACT, IC_UNDO) && undo_any(false)) undo_step(false);
        if (icon_button(ID(7), col(r, 3, 1, 4), hue(3), ACT, IC_REDO) && undo_any(true)) undo_step(true);
        if (icon_button(ID(8), col(r, 3, 2, 4), hue(0), ACT, IC_CLEAR)) clear_track(SHOTS);
        if (button(ID(9), all, hue(4), !s_shots_bar, "ALL BARS")) s_shots_bar = !s_shots_bar;
        return;
    }
    const Theme *t = ui_theme();
    if (icon_button(ID(0), edit_cell(r, 0), hue(3), ACT, IC_UNDO) && undo_any(false)) undo_step(false);
    if (icon_button(ID(1), edit_cell(r, 1), hue(3), ACT, IC_REDO) && undo_any(true)) undo_step(true);
    if (button(ID(5), edit_cell(r, 2), hue(1), ACT, "RIFFS")) groove_open();
    if (icon_button(ID(2), edit_cell(r, 3), hue(2), ACT, IC_DICE)) dice_track(g_phone.track);
    if (icon_button(ID(3), edit_cell(r, 4), hue(0), ACT, IC_CLEAR)) {
        clear_track(g_phone.track);
        notice("CLEARED (UNDO BRINGS IT BACK)");
    }
    if (button(ID(4), edit_cell(r, 5), hue(4), s_zoom, "ZOOM")) s_zoom = !s_zoom;
}

static void swing(R r) {
    char pct[8];
    float v = g_app.seq.swing / SEQ_SWING_MAX;
    snprintf(pct, sizeof(pct), "%d%%", (int)lrintf(v * 100));
    if (slider(ID(0), r, hue(3), &v, "SWING", pct)) seq_set_swing(v * SEQ_SWING_MAX);
}

static void roll_tools(R r) {
    static const char *const kTool[3] = {"DRAW", "LOUD", "SLIDE"};
    for (int k = 0; k < 3; k++)
        if (button_now(ID(k), col(r, 3, k, 4), hue(1), s_tool == (RollTool)k, kTool[k]) && s_tool != (RollTool)k) {
            s_tool = (RollTool)k;
            if (k) notice(k == 1 ? "TAP A NOTE: LOUD, SOFT, NORMAL" : "TAP A NOTE: IT SLIDES INTO THE NEXT");
        }
}
static void scale_button(R r) {
    if (!button(ID(0), r, hue(4), g_app.roll_chromatic, g_app.roll_chromatic ? "ALL NOTES" : "IN KEY")) return;
    const int mid = roll_pitch(g_app.roll_rows / 2);
    g_app.roll_chromatic = !g_app.roll_chromatic;
    roll_scroll_by(music_roll_row(mid, g_app.roll_chromatic) - g_app.roll_rows / 2 - g_app.roll_scroll);
}

// ------------------------------------------------------------ the drum grid

static void drum_grid(R r) {
    static bool editing;
    const Theme *t = ui_theme();
    const int n = view_steps(), first = view_first();
    const int cells = grid_cells() * n / SEQ_STEPS;  // on screen, in the drums' rows (the accents go by the step)
    const R names = cut_left(&r, g_phone.wide ? 76 : 62, 0);
    const float cw = r.w / n, ch = r.h / LANES;
    // Each finger paints along the lane it went down on: what the first cell
    // wasn't.
    const int id = ID(0);
    Finger *f;
    while ((f = claim(id, r))) {
        const int lane = (int)((f->y - r.y) / ch), in = lane < DRUM_LANES ? cells : n;
        undo_touch();
        editing = true;
        f->i = lane < DRUM_LANES ? 1 + lane : SEQ_ROW_ACCENT;
        f->v = first * in / n + (int)((f->x - r.x) * in / r.w);
        f->v2 = !cell_on((int)f->v, f->i);
        paint_cell((int)f->v, f->i, f->v2 > 0);
        if (f->v2 > 0 && !g_app.seq.playing && lane < DRUM_LANES) kit_hear(lane);
    }
    bool any = false;
    for (int k = 0; k < FINGERS; k++) {
        f = &g_fingers[k];
        if (!f->on || f->owner != id) continue;
        any |= !f->up;
        const int in = f->i == SEQ_ROW_ACCENT ? n : cells, from = first * in / n;
        int s = from + (int)floorf((f->x - r.x) * in / r.w);
        s = s < from ? from : s >= from + in ? from + in - 1 : s;
        while ((int)f->v != s) {
            f->v += s > f->v ? 1 : -1;
            paint_cell((int)f->v, f->i, f->v2 > 0);
        }
    }
    if (editing && !any) {
        undo_touch_end();
        editing = false;
    }
    const int nid = ID(1);
    while ((f = claim(nid, names))) {
        const int lane = (int)((f->y - names.y) / ch);
        if (lane < DRUM_LANES) kit_hear(lane);
    }

    sh_card(names.x, names.y, names.w + r.w - 3, r.h - 3, opaque(t->card), opaque(t->ink), 3);
    for (int l = 0; l < LANES; l++) {
        const float y = r.y + l * ch;
        const bool acc = l == DRUM_LANES;
        const uint32_t pal = acc ? t->ink : hue(l + l / 2);
        const bool lit = !acc && g_app.drum_flash[l] > 0;
        if (lit) sh_rect(names.x + 2, y + 2, names.w - 2, ch - 3, opaque(pal));
        if (!acc) drum_shape(l, names.x + 12, y + ch / 2 - 1, fminf(8, ch * 0.3f), lit ? t->card : pal);
        text(names.x + (acc ? 7 : 23), y + ch / 2 - 1, fminf(12, ch * 0.5f), opaque(ink_on(t, lit ? pal : t->card)), LEFT, names.w - (acc ? 10 : 26),
             acc ? "ACCENT" : drum_lane_name(l));
        const float w = acc ? cw : r.w / cells, gap = w > 14 ? 1 : 0.5f;
        for (int k = 0; k < (acc ? n : cells); k++)  // where you can tap
            sh_rect(r.x + k * w + gap, y + 2, w - 2 * gap, ch - 4, rgba(t->ink, ((int)(k * w / cw + 0.01f) / 4) & 1 ? 0x26 : 0x12));
        for (int k = 0; k < n; k++) {
            const int s = first + k;
            const bool here = g_app.seq.playing && g_app.seq.step == s, loud = cell_on(s, SEQ_ROW_ACCENT);
            int at[2] = {0}, width[2] = {SEQ_SUB};
            const int hits = acc ? loud : drum_marks(s, l, at, width);
            if (here) sh_rect(r.x + k * cw + 1, y + 2, cw - 2, ch - 4, rgba(hue(0), 0x70));
            for (int h = 0; h < hits; h++) {
                const uint32_t face = here ? rgb_lerp(pal, 0xFFFFFF, 0.55f) : pal;
                const R c = {r.x + k * cw + at[h] * cw / SEQ_SUB + gap, y + 2, width[h] * cw / SEQ_SUB - 2 * gap, ch - 4};
                flat(c, face, t->ink);
                if (loud && !acc && c.w > 10) sh_rect(c.x + 4, c.y + 4, c.w - 8, 2, rgba(ink_on(t, face), 0xC0));
            }
        }
    }
}

// ---------------------------------------------------------- the piano roll

static void roll(R r) {
    const Theme *t = ui_theme();
    const SeqPattern *p = &g_app.pattern;
    const bool chrom = g_app.roll_chromatic;
    const int n = view_steps(), first = view_first(), all = music_roll_rows(chrom);
    const R whole = r;
    const R keys = cut_left(&r, 46, 0);
    r.w -= 5, r.h -= 5, r.y += 2;
    int rows = (int)(r.h / (chrom ? 21 : 25));
    rows = rows > all ? all : rows < 4 ? 4 : rows;
    if (g_app.roll_rows != rows) g_app.roll_rows = rows, roll_scroll_by(0);
    // Come up on the notes there are.
    static int was = -1;
    const int now = g_app.part * 16 + g_app.seq.slot;
    if (was != now) {
        was = now;
        int sum = 0, count = 0;
        for (int i = 0; i < p->count; i++)
            if (p->notes[i].part == g_app.part) sum += music_roll_row(p->notes[i].pitch, chrom), count++;
        if (count) roll_scroll_by(sum / count - rows / 2 - g_app.roll_scroll);
    }
    const float cw = r.w / n, ch = r.h / rows;

    // The keys: tap to hear one, drag to scroll.
    const int kid = ID(0);
    Finger *f = held(kid) ? NULL : claim(kid, keys);
    if (f) {
        f->i = g_app.roll_scroll;
        const int up = rows - 1 - (int)((f->y - r.y) / ch);
        if (up >= 0 && up < rows) audition(roll_pitch(up));
    }
    f = held(kid);
    if (f && f->moved) roll_scroll_by(f->i + (int)lrintf((f->y - f->y0) / ch) - g_app.roll_scroll);

    // The notes: one finger at a time.
    const int id = ID(1);
    const int cells = grid_cells() * n / SEQ_STEPS, cell0 = first * cells / n;  // on screen
    f = held(id) ? NULL : claim(id, r);
    if (f) {
        const float fx = (f->x - r.x) * cells / r.w;
        roll_press(cell0 + (int)fx, rows - 1 - (int)((f->y - r.y) / ch), fx - floorf(fx) > 0.5f, s_tool);
    }
    f = held(id);
    if (f && !f->down) {
        int k = (int)floorf((f->x - r.x) * cells / r.w), up = rows - 1 - (int)floorf((f->y - r.y) / ch);
        k = k < 0 ? 0 : k >= cells ? cells - 1 : k;
        up = up < 0 ? 0 : up >= rows ? rows - 1 : up;
        if (f->moved) roll_move(cell0 + k, up);
        if (f->up) {
            roll_lift(s_tool);
            undo_touch_end();
        }
    }

    sh_card(whole.x, whole.y, whole.w - 3, whole.h - 3, opaque(t->card), opaque(t->ink), 3);
    const uint32_t mine = track_rgb(g_app.part);
    for (int q = 0; q < rows; q++) {
        const int pitch = roll_pitch(q);
        const float y = r.y + (rows - 1 - q) * ch;
        const bool live = (g_app.live_pitch[pitch >> 3] >> (pitch & 7)) & 1u, root = pitch % 12 == g_app.key_root, out = !music_in_scale(pitch);
        const uint32_t face = live ? mine : root ? rgb_lerp(mine, 0xFFFFFF, 0.5f) : out ? t->ink : t->card;
        sh_rect(keys.x + 2, y, keys.w - 3, ch - 1, opaque(face));
        text(keys.x + 8, y + ch / 2, fminf(12, ch * 0.55f), opaque(ink_on(t, face)), LEFT, keys.w - 12, music_note_name(pitch));
        if (live) sh_rect(r.x, y, r.w, ch, rgba(mine, 0x50));
        else if (root) sh_rect(r.x, y, r.w, ch, rgba(mine, 0x30));
        else if (out) sh_rect(r.x, y, r.w, ch, rgba(t->ink, 0x1C));
        sh_rect(r.x, y + ch - 0.5f, r.w, 1, rgba(t->ink, 0x20));
    }
    for (int k = 0; k < n; k++) {
        const int s = first + k;
        const float x = r.x + k * cw;
        if ((s / 4) & 1) sh_rect(x, r.y, cw, r.h, rgba(t->ink, 0x12));
        if (g_app.seq.playing && g_app.seq.step == s) sh_rect(x, r.y, cw, r.h, rgba(hue(0), 0x50));
    }
    for (int k = 0; k < cells; k++) sh_rect(r.x + k * r.w / cells, r.y, 1, r.h, rgba(t->ink, k % (cells * 4 / n) == 0 ? 0x60 : 0x20));
    clip(r);
    for (int pass = 0; pass < 2; pass++)  // the other parts' faintly, then this one's
        for (int i = 0; i < p->count; i++) {
            const SeqRollNote *q = &p->notes[i];
            if ((q->part == g_app.part) != (pass == 1)) continue;
            const int up = music_roll_row(q->pitch, chrom) - g_app.roll_scroll;
            if (up < 0 || up >= rows || q->step + q->len <= first || q->step >= first + n) continue;
            const int late = seq_note_late(q->flags);  // starts part way into its step
            const R c = {r.x + (q->step - first) * cw + late * cw / SEQ_SUB + 1, r.y + (rows - 1 - up) * ch + 1, (roll_note_end(q) - q->step * SEQ_SUB - late) * cw / SEQ_SUB - 2, ch - 2};
            if (!pass) {
                sh_rect(c.x, c.y + ch * 0.25f, c.w, ch * 0.4f, rgba(track_rgb(q->part), 0x70));
                continue;
            }
            const bool sounding = g_app.seq.playing && g_app.seq.step >= q->step && g_app.seq.step < q->step + q->len;
            uint32_t face = q->vel < 120 ? rgb_lerp(mine, t->card, 0.6f) : mine;
            if (sounding || g_app.roll_active == i) face = rgb_lerp(face, 0xFFFFFF, 0.5f);
            const u32 ink = opaque(ink_on(t, face));
            flat(c, face, t->ink);
            if (q->vel > 200) sh_rect(c.x + 3, c.y + 3, c.w - 6, 2.5f, ink);
            if (!chrom && !music_in_scale(q->pitch)) text(c.x + 5, c.y + c.h / 2, 11, ink, LEFT, 0, "#");
            sh_rect(c.x + c.w - 4.5f, c.y + c.h * 0.3f, 1.5f, c.h * 0.4f, ink);  // the end: drag it
            if (q->flags & SEQ_NOTE_SLIDE) sh_tri(c.x + c.w - 10, c.y + c.h / 2, 5, 0, ink);
        }
    unclip();
}

// ---------------------------------------------------------------- the page

void page_pattern(R r) {
    const bool shots = g_phone.track == SHOTS, drums = g_phone.track == DRUMS || shots;
    g_app.roll_view = !drums;
    if (g_app.seq.playing && g_app.seq.recording) s_half = (g_app.seq.step % SEQ_STEPS) / (SEQ_STEPS / 2);
    track_row(&r);
    if (g_phone.wide) {
        // Recording: pads to play, under the grid that follows the bars.
        // (Else there's no room to spare for them; and then the tools for
        // single notes make way.)
        const bool rec = g_app.seq.recording;
        if (rec) pads_strip(&r);
        R side = cut_left(&r, 204, 14);
        const int edits = rec ? 1 : drums ? 2 : 3;
        const float h = fminf(40, (side.h - 2 * 19 - 8 - 4 * 4) / (3 + (rec ? 1 : 3)));
        R a = section(&side, h * 3 + 4, g_app.seq.song ? "SONG - TAP A PATTERN: BACK TO IT" : "PATTERN");
        slots(cut_top(&a, h * 2, 4), 4);
        length_button(col(a, 2, 0, 4));
        song_button(col(a, 2, 1, 4));
        a = section(&side, h * edits + 4 * (edits - 1), "EDIT");
        edit_buttons(cut_top(&a, h, 4));
        if (rec) {  // (that's all)
        } else if (drums) {
            quantize_button(cut_right(&a, 88, 4));
            swing(a);
        } else {
            roll_tools(cut_top(&a, h, 4));
            scale_button(col(a, 2, 0, 4));
            quantize_button(col(a, 2, 1, 4));
        }
        overview(ID(0), cut_top(&r, 30, 4));
    } else {
        pads_strip(&r);  // play along, or record, with the grid in view
        R a = section(&r, 38 * 2 + 5, g_app.seq.song ? "SONG MODE - TAP A PATTERN TO GO BACK TO IT" : "PATTERN");
        slots(cut_top(&a, 38, 5), SEQ_SLOTS);
        song_button(cut_right(&a, 72, GAP));
        length_button(cut_right(&a, 72, GAP));
        overview(ID(1), a);
        a = section(&r, shots ? 38 : 38 * 2 + 5, "EDIT");
        if (shots) quantize_button(cut_right(&a, 92, GAP));
        edit_buttons(cut_top(&a, 38, 5));
        if (!shots) quantize_button(cut_right(&a, 92, drums ? GAP : 4));
        if (shots) {  // (that's all)
        } else if (drums) {
            swing(a);
        } else {
            scale_button(cut_right(&a, 80, 14));
            roll_tools(a);
        }
    }
    if (shots) shots_grid(r, s_shots_bar ? g_app.bar_page * SEQ_STEPS : 0, s_shots_bar ? SEQ_STEPS : seq_len(&g_app.pattern));
    else if (drums) drum_grid(r);
    else roll(r);
}
