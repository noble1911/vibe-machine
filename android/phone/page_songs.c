// page_songs.c -- your songs: save, load, start another; and the way to
// the main menu.

#define FILE_ID 8
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "motif.h"
#include "phone.h"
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
    const Theme *t = ui_theme();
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
    if (button(ID(0), col(a, 2, 0, GAP), hue(4), ACT, "SAMPLES")) library_open(LIB_SAMPLES, -1);
    if (button(ID(1), col(a, 2, 1, GAP), hue(4), ACT, "SAVED SOUNDS")) library_open(LIB_SOUNDS, -1);
    if (button(ID(2), b, hue(0), ACT, "MAIN MENU: MIXES, THEMES, OPTIONS")) home_open(HOME_MENU);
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
