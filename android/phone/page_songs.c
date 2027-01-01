// page_songs.c -- your songs: save, load, start another; and the way to
// the main menu.

#define FILE_ID 8
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "motif.h"
#include "phone.h"
#include "share.h"
#include "shapes.h"
#include "ui.h"

#define GAP 6.0f
#define LINE_H 50.0f

static Scroll s_scroll;

static const SongInfo *picked(void) {
    return g_app.song_sel >= 0 && g_app.song_sel < g_app.song_count ? &g_app.songs[g_app.song_sel] : NULL;
}

static void song_row(int i, R r, bool pressed) {
    const Theme *t = ui_theme();
    const SongInfo *s = &g_app.songs[i];
    const bool on = i == g_app.song_sel, open = !strcmp(s->name, g_app.song_name);
    const uint32_t face = on ? hue(1) : t->card;
    if (on || pressed || (i & 1)) sh_rect(r.x, r.y, r.w, r.h, on ? opaque(face) : rgba(hue(1), pressed ? 0x80 : 0x18));
    const u32 ink = opaque(ink_on(t, face));
    // Each has a face of its own, from its name. The one that's open is awake.
    static const uint8_t kKind[] = {MO_CIRCLE, MO_TRI, MO_SQUIGGLE, MO_BAR, MO_CROSS, MO_DOTS, MO_RING, MO_ZIGZAG, MO_TRI_OUTLINE};
    uint32_t h = 7;
    for (const char *p = s->name; *p; p++) h = h * 31 + (uint8_t)*p;
    critter(kKind[(h >> 4) % sizeof(kKind)], (int)(h % 97), r.x + 24, r.y + r.h / 2, 12, on ? t->card : hue((int)(h >> 9) & 15), open ? ui_bump() : 0, !open);
    text(r.x + 46, r.y + r.h / 2, 16, ink, LEFT, r.w - 150, s->name);
    if (s->bpm <= 0) return;  // (not read yet)
    textf(r.x + r.w - 14, r.y + r.h * 0.34f, 12, ink, RIGHT, 100, "%d BPM", s->bpm);
    if (open) text(r.x + r.w - 14, r.y + r.h * 0.68f, 10, ink, RIGHT, 100, "OPEN NOW");
    else textf(r.x + r.w - 14, r.y + r.h * 0.68f, 10, ink, RIGHT, 100, "%d PATTERN%s", s->patterns, s->patterns == 1 ? "" : "S");
}

static void confirm_save(void) { song_hold_done(SONG_HIT_CONFIRM); }
static void named(const char *name) {
    save_as(name);
    if (!g_app.confirm_name[0]) return;
    char q[48];  // that name's taken, by another song
    snprintf(q, sizeof(q), "REPLACE %s?", name);
    ask(q, "REPLACE", confirm_save);
}
static void name_it(void) {
    char name[SONG_NAME_MAX + 1];
    if (g_app.song_name[0]) snprintf(name, sizeof(name), "%s", g_app.song_name);
    else song_random_name((uint32_t)svcGetSystemTick(), name);
    ask_text("NAME YOUR SONG", name, named);
}
static void load_now(void) { song_load_selected(); }
static void new_now(void) { song_hold_done(SONG_HIT_NEW); }
static void delete_now(void) { song_hold_done(SONG_HIT_DELETE); }

static void song_buttons(R r) {
    const SongInfo *s = picked();
    char q[64];
    const R a = row(r, 2, 0, GAP), b = row(r, 2, 1, GAP);
    if (button(ID(0), col(a, 2, 0, GAP), hue(3), g_app.song_dirty ? ACT : OFF, "SAVE")) {
        if (g_app.song_name[0]) song_save();
        else name_it();
    }
    if (button(ID(1), col(a, 2, 1, GAP), hue(3), ACT, "SAVE AS...")) name_it();
    if (button(ID(2), col(b, 3, 0, GAP), hue(1), s ? ACT : OFF, "LOAD") && s) {
        snprintf(q, sizeof(q), "LOAD %s? YOUR CHANGES AREN'T SAVED.", s->name);
        if (g_app.song_dirty) ask(q, "LOAD", load_now);
        else load_now();
    }
    if (button(ID(3), col(b, 3, 1, GAP), hue(2), ACT, "NEW")) {
        if (g_app.song_dirty) ask("NEW SONG? YOUR CHANGES AREN'T SAVED.", "NEW SONG", new_now);
        else new_now();
    }
    if (button(ID(4), col(b, 3, 2, GAP), hue(0), s ? ACT : OFF, "DELETE") && s) {
        snprintf(q, sizeof(q), "DELETE %s?", s->name);
        ask(q, "DELETE", delete_now);
    }
}

static void extras(R r) {
    const R a = row(r, 2, 0, GAP), b = row(r, 2, 1, GAP);
    if (button(ID(0), col(a, 2, 0, GAP), hue(4), ACT, "SAMPLES")) library_open(LIB_SAMPLES);
    if (button(ID(1), col(a, 2, 1, GAP), hue(4), ACT, "SAVED SOUNDS")) library_open(LIB_SOUNDS);
    if (button(ID(2), col(b, 2, 0, GAP), hue(1), ACT, "ONLINE SONGS")) share_open();
    if (button(ID(3), col(b, 2, 1, GAP), hue(0), ACT, "MAIN MENU")) home_open(HOME_MENU);
}

static void online_label(R r, const char *s) {
    const Theme *t = ui_theme();
    card(r, t->card, false);
    text(r.x + r.w / 2, r.y + r.h / 2, 15, opaque(ink_on(t, t->card)), CENTER, r.w - 16, s);
}

void page_online(R r) {
    ShareView *v = &g_share;
    char buf[80];
    if (r.w > 540) { r.x += (r.w - 540) / 2; r.w = 540; }
    if (r.h > 590) { r.y += (r.h - 590) / 2; r.h = 590; }
    if (v->removing) {
        const SharedSong *song = &v->rows[v->selected];
        snprintf(buf, sizeof(buf), "#%d   %s", song->id, song->title);
        online_label(row(r, 7, 1, GAP), "REMOVE ONLINE COPY?");
        online_label(row(r, 7, 2, GAP), buf);
        online_label(row(r, 7, 3, GAP), "Saved and downloaded copies will stay.");
        R buttons = row(r, 7, 4, GAP);
        if (button(ID(0), col(buttons, 2, 0, GAP), hue(2), ACT, "CANCEL")) share_action(SHARE_BACK);
        if (button(ID(1), col(buttons, 2, 1, GAP), hue(0), ACT, "UNPUBLISH")) share_action(SHARE_UNPUBLISH);
        return;
    }
    if (v->confirm) {
        const Theme *t = ui_theme();
        u32 ink = opaque(ink_on(t, t->card));
        const float h = fminf(192, r.h * 0.61f), cx = r.x + r.w / 2;
        R panel = {r.x, r.y + (r.h - h - 56) / 2, r.w, h};
        card(panel, t->card, false);
        text(cx, panel.y + h * .15f, 16, ink, CENTER, r.w - 22, "PUBLISH SAVED SONG?");
        text(cx, panel.y + h * .34f, 23, ink, CENTER, r.w - 22, v->local);
        text(cx, panel.y + h * .57f, 15, ink, CENTER, r.w - 22, "Anyone can download this save,");
        text(cx, panel.y + h * .69f, 15, ink, CENTER, r.w - 22, "including recordings, samples and tapes.");
        text(cx, panel.y + h * .87f, 14, ink, CENTER, r.w - 22, "Only share sounds you have permission to use.");
        R buttons = {r.x, panel.y + h + 10, r.w, 46};
        if (button(ID(0), col(buttons, 2, 0, GAP), hue(2), ACT, "CANCEL")) share_action(SHARE_BACK);
        if (button(ID(1), col(buttons, 2, 1, GAP), hue(0), ACT, "PUBLISH")) share_action(SHARE_PUBLISH);
        return;
    }
    R header = row(r, 9, 0, GAP);
    if (button(ID(0), col(header, 3, 0, GAP), hue(0), v->busy ? OFF : ACT, "BACK")) share_action(SHARE_BACK);
    if (v->picking) {
        online_label(col(header, 3, 1, GAP), "YOUR SONGS");
        for (int i = 0; i < share_pick_count(); i++) {
            int k = v->pick_offset + i;
            if (button(ID(i), row(r, 9, 1 + i, GAP), k == v->pick_index ? hue(1) : ui_theme()->card,
                       ACT, g_app.songs[k].name)) v->pick_index = k;
        }
        online_label(row(r, 9, 6, GAP), "Only the selected save can be published.");
        R buttons = row(r, 9, 7, GAP);
        if (button(ID(1), col(buttons, 3, 0, GAP), hue(1), ACT, "REVIEW UPLOAD")) share_action(SHARE_SEND);
        if (button(ID(0), col(buttons, 3, 1, GAP), hue(2), v->pick_offset ? ACT : OFF, "PREV")) share_action(SHARE_PREV);
        if (button(ID(2), col(buttons, 3, 2, GAP), hue(2), v->pick_offset + SHARE_ROWS < g_app.song_count ? ACT : OFF, "NEXT")) share_action(SHARE_NEXT);
        return;
    }
    online_label(col(header, 3, 1, GAP), "ONLINE SONGS");
    if (button(ID(1), col(header, 3, 2, GAP), hue(3), v->busy ? OFF : ACT, "REFRESH")) share_action(SHARE_RETRY);
    for (int i = 0; i < v->count; i++) {
        share_row_label(i, buf, sizeof(buf));
        if (button(ID(i), row(r, 9, 1 + i, GAP), i == v->selected ? hue(1) : ui_theme()->card,
                   v->busy ? OFF : ACT, buf) && !v->busy) v->selected = i;
    }
    online_label(row(r, 9, 6, GAP), v->status);
    R actions = row(r, 9, 7, GAP);
    int cols = share_mine() ? 4 : 3;
    if (button(ID(0), col(actions, cols, 0, GAP), hue(2), !v->busy && v->offset ? ACT : OFF, "PREV")) share_action(SHARE_PREV);
    if (button(ID(1), col(actions, cols, 1, GAP), hue(1), !v->busy && v->selected >= 0 ? ACT : OFF, "DOWNLOAD")) share_action(SHARE_GET);
    if (cols == 4 && button(ID(3), col(actions, cols, 2, GAP), hue(0), v->busy ? OFF : ACT, "UNPUBLISH")) share_action(SHARE_REMOVE);
    if (button(ID(2), col(actions, cols, cols - 1, GAP), hue(2), !v->busy && v->more ? ACT : OFF, "NEXT")) share_action(SHARE_NEXT);
    bool enabled = share_upload_label(buf, sizeof(buf));
    if (button(ID(0), row(r, 9, 8, GAP), hue(4), !v->busy && enabled ? ACT : OFF, buf)) share_action(SHARE_SEND);
}

void page_songs(R r) {
    const Theme *t = ui_theme();
    if (g_app.lib_samples && !sheet_shown()) open_library(false);  // (the library sheet borrows the list)
    if (g_phone.wide) {
        track_row(&r);
        R side = cut_right(&r, r.w * 0.45f, 12);
        const float h = fminf(96, (side.h - 8 - 2 * 19) / 2);
        song_buttons(section(&side, h, "SONGS"));
        extras(section(&side, h, "LIBRARY AND MENU"));
    } else {
        extras(section_bottom(&r, 90, "LIBRARY AND MENU"));
        song_buttons(section_bottom(&r, 94, "SONGS"));
    }
    card(r, t->card, false);
    const R in = {r.x + 2, r.y + 2, r.w - 7, r.h - 7};
    if (g_app.lib_samples) return;
    if (!g_app.song_count)
        nobody(in, "NO SONGS YET. SAVE PUTS THIS ONE HERE.");
    static int sel = -1;
    if (sel != g_app.song_sel) {
        sel = g_app.song_sel;
        if (sel >= 0) scroll_to(&s_scroll, sel, LINE_H, in.h);
    }
    const int hit = list(ID(0), in, &s_scroll, g_app.song_count, LINE_H, song_row);
    if (hit >= 0) sel = g_app.song_sel = hit;
    g_app.song_rows = (int)(in.h / LINE_H) + 2;  // (the core reads the details of the rows on screen)
    g_app.song_scroll = (int)(s_scroll.y / LINE_H);
}
