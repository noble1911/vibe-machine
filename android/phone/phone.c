// phone.c -- the phone UI's shell: the frame, the bars, the sheets.
//
// Upright: the transport on top, the page, the tabs along the bottom.
// Sideways: the tabs down the left, the transport on top with the track
// stickers beside it, and the page gets the rest. Every size is in dp, so a
// tablet shows more rather than bigger.

#define FILE_ID 1
#include "phone.h"
#include "radio.h"
#include "share.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#include "engine.h"
#include "motif.h"
#include "patch_names.h"
#include "shapes.h"
#include "storage.h"
#include "ui.h"
#include "vm_android.h"

#define GAP 6.0f
#define BAR_H 48.0f
#define SHOW_H 108.0f  // the open stage under the transport, on PLAY and SOUND

Phone g_phone;
static bool s_on = true, s_loaded, s_awake;
static float s_w, s_h, s_top;  // the window, in dp, and what a camera takes off its top
static unsigned s_tab_t;  // when the page last changed, and from which side
static int s_tab_from;
static R s_stage_gap;   // the stage's clear part, right of the transport
static R s_bar_extra;   // landscape: what's left of the top bar, for the tracks

// -------------------------------------------------------------- settings

#define SETTINGS STORAGE_DIR "/phone.cfg"

static void settings_save(void) {
    FILE *f = fopen(SETTINGS, "w");
    if (!f) return;
    fprintf(f, "ui=%s\nchords=%d\nawake=%d\n", s_on ? "phone" : "3ds", g_phone.chords, s_awake);
    fclose(f);
}
static void settings_load(void) {
    s_loaded = true;
    FILE *f = fopen(SETTINGS, "r");
    if (!f) return;
    char line[64];
    while (fgets(line, sizeof(line), f)) {
        if (!strncmp(line, "ui=3ds", 6)) s_on = false;
        if (!strncmp(line, "chords=1", 8)) g_phone.chords = true;
        if (!strncmp(line, "awake=1", 7)) s_awake = true;
    }
    fclose(f);
    if (s_awake) platform_awake(true);
}

bool phone_awake(void) { return s_awake; }
void phone_set_awake(bool on) {
    s_awake = on;
    platform_awake(on);
    settings_save();
}

bool phone_on(void) {
    if (!s_loaded) settings_load();
    return s_on;
}

void phone_set(bool on) {
    if (on == s_on) return;
    s_on = on;
    release_all();
    touch_all_up();
    if (g_app.page != PAGE_HOME) g_app.page = PAGE_SOUND;
    g_app.roll_rows = ROLL_ROWS;  // (the 3DS's lists show fewer rows: Pattern and Songs set their own)
    g_app.song_rows = SONG_ROWS;
    g_app.arr_view = false;
    roll_scroll_by(0);
    if (on && g_app.page != PAGE_HOME) go_tab(TAB_PLAY);
    settings_save();
}

// ---------------------------------------------------------------- tracks

void pick_track(int track) {
    g_phone.track = track;
    if (track < PARTS) switch_part(track);
}

// The core's page follows the tab: it decides what's refreshed and what the
// roll follows.
void go_tab(Tab tab) {
    static const Page kPage[TABS] = {PAGE_SOUND, PAGE_SEQ, PAGE_SYNTH, PAGE_FX, PAGE_MIX, PAGE_TAPE, PAGE_SONGS};
    if (tab != g_phone.tab) {
        release_all();  // (a finger still on a pad can't let go of it from another page)
        if (g_phone.tab == TAB_FX) fx_pad_release(), punch_lift(PUNCH_ALL);
        settings_save();
        s_tab_t = g_tick;
        s_tab_from = tab > g_phone.tab ? 1 : -1;
    }
    g_phone.tab = tab;
    g_app.page = kPage[tab];
    g_app.confirm_name[0] = '\0';
    if (tab == TAB_SONGS) open_library(false);
}

const char *sound_name(void) {
    const Sound *s = sound_get(g_app.sound);
    if (g_app.sound == sound_crew_index() && part_crew()->name[0]) return part_crew()->name;
    if (s->kind == SOUND_BANK && g_app.patch >= PATCH_FIRST && g_app.patch <= PATCH_LAST) return patch_names[g_app.patch - PATCH_FIRST];
    return s->name;
}

void key_name(char *out, size_t len) {
    snprintf(out, len, "%s %s", music_root_name(g_app.key_root), music_scale_name(g_app.key_scale));
}

void track_row(R *r) {
    const R bar = s_bar_extra.w > 0 ? s_bar_extra : section(r, 40, "TRACK");
    for (int k = 0; k < TRACKS; k++) {
        const R c = col(bar, TRACKS, k, GAP);
        const bool on = g_phone.track == k, muted = (g_app.seq.muted >> k) & 1u;
        char label[24];
        if (k >= DRUMS) snprintf(label, sizeof(label), "%s", strip_name(k));
        else snprintf(label, sizeof(label), "%d %s", k + 1, track_sound(k) == sound_crew_index() ? "MINE" : sound_get(track_sound(k))->name);
        if (creature_button(ID(k), c, track_rgb(k), on, 0, k, label)) pick_track(k);
        // Its level, along the bottom edge; crossed out when it's muted.
        const float m = g_app.mix_meter[k];
        if (muted) sh_bar(c.x + c.w / 2 + 12, c.y + c.h / 2, c.w - 36, 2, -0.2f, opaque(ink_on(ui_theme(), on ? track_rgb(k) : ui_theme()->card)));
        else sh_rect(c.x + 5, c.y + c.h - 9, (c.w - 13) * (m > 1 ? 1 : m), 3, opaque(on ? ui_theme()->ink : track_rgb(k)));
    }
}

// --------------------------------------------------------------- the bars

static void tab_bar(R r, bool wide) {
    static const char *const kName[TABS] = {"PLAY", "PATTERN", "SOUND", "FX", "MIX", "TAPE", "SONGS"};
    static const Icon kIcon[TABS] = {IC_PADS, IC_GRID, IC_WAVE, IC_BOLT, IC_FADERS, IC_TAPE, IC_FLOPPY};
    const Theme *t = ui_theme();
    for (int i = 0; i < TABS; i++) {
        const R c = wide ? row(r, TABS, i, 4) : col(r, TABS, i, 4);
        const bool on = g_phone.tab == (Tab)i;
        const uint32_t pal = hue(i), face = on ? pal : t->card;
        if (claim(ID(i), inset(c, -2)) && !on) go_tab((Tab)i);
        card(c, face, on);
        if (!on) corner(c, pal);
        const float d = on ? 2 : 0;
        const u32 ink = opaque(ink_on(t, face));
        const unsigned age = g_tick - s_tab_t;
        const float hop = on && s_tab_t && age < 16 ? 7 * sinf(age / 16.0f * 3.1416f) : 0;
        icon(kIcon[i], c.x + c.w / 2 - 1.5f + d, c.y + (c.h - 3) * 0.37f + d - hop, 19, ink, opaque(face));
        text(c.x + c.w / 2 - 1.5f + d, c.y + (c.h - 3) * 0.78f + d, 9.5f, ink, CENTER, c.w - 13, kName[i]);
    }
}

static int16_t s_scope[SCOPE_POINTS];

// The 3DS's top screen (its scene, not its stickers), filling r: the part of
// it around the waveform, where the bursts fly. cy: how far down r that is.
static void scene_at(R r, float cy, float k) {
    const float dp = platform_dp();
    clip(r);
    gfx_android_view(r.x + r.w / 2 - TOP_W / 2.0f * k, r.y + cy - 100 * k, k);
    sh_detail(dp * k);
    ui_draw_scene(&g_app, s_scope, 0);
    gfx_android_begin_phone(dp);
    sh_detail(dp);
}

void phone_scene(R r) { scene_at(r, r.h / 2, fmaxf(r.w / TOP_W, r.h / 124)); }

static void song_label(char *out, size_t len) {
    snprintf(out, len, "%s%s", g_app.song_name[0] ? g_app.song_name : "NEW SONG", g_app.song_dirty ? " *" : "");
}

// What else is going on: the song's row, the tape, the mixdown.
static bool status(char *out, size_t len) {
    const SeqStatus *st = &g_app.seq;
    const int secs = (int)g_app.mixdown_secs;
    const TapeStatus *tp = &g_app.tape;
    SongPos pos;
    int bar, beat;
    tape_where(&bar, &beat);
    if (g_app.mixdown) snprintf(out, len, "%s %d:%02d", g_app.mixdown == 2 ? "TAIL" : "MIXDOWN", secs / 60, secs % 60);
    else if (bounce_state(NULL) != BOUNCE_OFF) {
        char what[32];
        bounce_name(g_app.bounce_src, what, sizeof(what));
        snprintf(out, len, "%s > TAPE %d", what, g_app.bounce_track + 1);
    }
    else if (g_app.tape_armed) snprintf(out, len, "TAPE %d %s", tp->track + 1, tp->recording ? "REC" : "ARMED");
    else if (song_pos(&pos)) snprintf(out, len, "SONG %d:%02d / %d:%02d", (int)pos.secs / 60, (int)pos.secs % 60, (int)(pos.total + 0.5f) / 60, (int)(pos.total + 0.5f) % 60);
    else if (st->song) snprintf(out, len, "SONG MODE");
    else if (tp->playing && (tp->used[0] || tp->used[1] || tp->used[2] || tp->used[3])) snprintf(out, len, "TAPE BAR %d", bar);
    else return false;
    return true;
}

// hue(), but skipping what's too near the ink: the strip's band is dark.
static uint32_t bright(int i) {
    const uint32_t ink = ui_theme()->ink;
    for (int k = 0; k < THEME_PALETTE; k++) {
        const uint32_t c = hue(i + k);
        int d = 0;
        for (int s = 0; s < 24; s += 8) d += abs((int)((c >> s) & 0xFF) - (int)((ink >> s) & 0xFF));
        if (d > 200) return c;
    }
    return ui_theme()->card;
}

// Where the music is, on every page: the bar, and its four beats of four
// steps. The steps with something on them are filled; the playing one jumps.
static void beats(R r) {
    const Theme *t = ui_theme();
    const SeqStatus *st = &g_app.seq;
    const int bars = seq_bars(&g_app.pattern), bar = st->playing ? st->step / SEQ_STEPS : g_app.bar_page;
    const bool rec = st->recording, counting = st->count > 0;
    const R c = cut_left(&r, 92, 5);
    const uint32_t mark = bright(0), face = rec ? mark : t->card;
    if (claim(ID(0), c)) song_open();
    SongPos pos;
    const bool going = song_pos(&pos);
    if (going) {  // the song, as a line over it all: how far, and where each row starts
        const R line = cut_top(&r, 5, 1);
        sh_rect(line.x, line.y, line.w, line.h, opaque(rgb_lerp(t->card, t->ink, 0.35f)));
        sh_rect(line.x, line.y, line.w * pos.at, line.h, opaque(mark));
        for (int i = 0, bar0 = 0; i < pos.rows; i++) {
            if (i) sh_rect(line.x + line.w * bar0 / pos.bars - 0.75f, line.y, 1.5f, line.h, opaque(t->ink));
            bar0 += g_app.arr.rows[i].reps * st->slot_bars[g_app.arr.rows[i].slot];
        }
    }
    card(c, face, false);
    const u32 ink = opaque(ink_on(t, face));
    const float h = c.h - 3, cx = c.x + c.w / 2 - 1.5f;
    const bool low = h < 34;  // (sideways)
    if (counting) textf(cx, c.y + h * (bars > 1 ? 0.27f : 0.35f), low ? 13 : 15, ink, CENTER, c.w - 8, "IN %d...", st->count);
    else textf(cx, c.y + h * (bars > 1 ? 0.27f : 0.35f), low ? 13 : 15, ink, CENTER, c.w - 8, "BAR %d/%d", bar + 1, bars);
    const float y2 = c.y + h * (bars > 1 ? 0.57f : 0.74f);
    if (going && !rec) textf(cx, y2, low ? 8 : 9, ink, CENTER, c.w - 8, "SONG %d/%d: %c", pos.row + 1, pos.rows, 'A' + st->slot);
    else textf(cx, y2, low ? 8 : 9, ink, CENTER, c.w - 8, rec ? st->playing ? "RECORDING %c" : "REC: PRESS PLAY" : st->song ? "SONG: %c" : "PATTERN %c", 'A' + st->slot);
    const R blocks = {c.x + 7, c.y + h * 0.74f, c.w - 17, h * 0.16f};
    for (int k = 0; bars > 1 && k < bars; k++) {  // one for each bar of the pattern
        const R q = col(blocks, bars, k, 3);
        sh_rect(q.x, q.y, q.w, q.h, rgba(ink_on(t, face), k == bar ? 0xFF : 0x38));
    }
    for (int beat = 0; beat < 4; beat++) {
        const R g = col(r, 4, beat, 6);
        const bool now = counting ? beat == 4 - st->count : st->playing && (st->step % SEQ_STEPS) / 4 == beat;
        for (int k = 0; k < 4; k++) {
            const int s = bar * SEQ_STEPS + beat * 4 + k;
            const bool head = counting ? now && !k : st->playing && s == st->step;
            int dummy[1];
            const bool full = g_app.pattern.drums[s] || g_app.pattern.shots[s] || seq_notes_at(&g_app.pattern, -1, s, dummy, 1) > 0;
            const R q = col(g, 4, k, 1);
            uint32_t f = head ? mark : full ? bright(1 + beat) : rgb_lerp(t->card, t->ink, 0.15f);
            if (st->playing && !now) f = rgb_lerp(f, t->ink, 0.5f);  // the beat you're on stands out
            const float up = head ? 3 : 0;
            flat(rect(q.x, q.y + 3 - up, q.w, q.h - 5), f, t->ink);
            if (!k) textf(q.x + q.w / 2, q.y + q.h / 2 - up, now ? 14 : 11, opaque(ink_on(t, f)), CENTER, 0, "%d", beat + 1);
        }
    }
}

static void stage_open(void);
static void claim_stage(R r) {
    if (claim(ID((int)r.x), r)) stage_open();
}

// The stage, behind everything at the top: the scene, and the picked track's
// creature on it. The transport and the beats are stickers on top.
static void show(R all, float cy) {
    scene_at(all, cy, fmaxf(all.w / TOP_W, fmaxf(cy / 100, (all.h - cy) / 140)));
    const bool tall = g_phone.show.w > 0;
    const R s = tall ? g_phone.show : s_stage_gap;
    const float size = tall ? 27 : 14, feet = tall ? s.y + 3 : s.y + s.h + 1;
    track_creature(g_phone.track, tall ? s.x + s.w / 2 : s.x + s.w - 18, feet - size * 0.95f, size, track_rgb(g_phone.track));
}

// What's on it, as tags in the part left clear. Tapped: it fills the screen.
static void show_tags(R in) {
    const Theme *t = ui_theme();
    if (g_phone.show.w > 0) claim_stage(rect(0, g_phone.show.y - 62, s_w, 62));
    claim_stage(in);
    char name[SONG_NAME_MAX + 4];
    song_label(name, sizeof(name));
    const float w = fminf(in.w - (g_phone.show.w > 0 ? 0 : 36), gfx_android_text_width(name, 10 / 27.6f) + 10);  // (the creature's beside it)
    const R tag = {in.x, in.y + in.h - 14, w, 14};
    sh_rect(tag.x, tag.y - 1.5f, tag.w + 1.5f, tag.h + 1.5f, opaque(t->ink));
    sh_rect(tag.x, tag.y, tag.w, tag.h, opaque(t->card));
    text(tag.x + tag.w / 2, tag.y + tag.h / 2, 10, opaque(ink_on(t, t->card)), CENTER, tag.w - 6, name);
    if (!status(name, sizeof(name))) return;
    const float sw = fminf(in.w, gfx_android_text_width(name, 10 / 27.6f) + 10);
    sh_rect(in.x + in.w - sw - 1.5f, in.y, sw + 1.5f, 15.5f, opaque(t->ink));
    sh_rect(in.x + in.w - sw, in.y, sw, 14, opaque(hue(0)));
    text(in.x + in.w - sw / 2, in.y + 7, 10, opaque(ink_on(t, hue(0))), CENTER, sw - 6, name);
}

// ------------------------------------------------------------- the stage

// The visualiser and nothing else, for playing to people: the phone turns
// sideways and stays awake. Fingers throw shapes, and bring up play and
// close for a moment.
#define STAGE_BUTTONS 150  // frames they stay
static bool s_stage;
static unsigned s_stage_touched;

static void stage_open(void) {
    release_all();
    s_stage = true;
    s_stage_touched = g_tick;
    platform_stage(true);
}
static void stage_close(void) {
    if (!s_stage) return;
    s_stage = false;
    platform_stage(false);
}

static void stage(R safe) {
    const Theme *t = ui_theme();
    phone_scene((R){0, 0, s_w, s_h});
    const int age = (int)(g_tick - s_stage_touched);
    band(safe.x + safe.w * 0.1f, safe.w * 0.8f, safe.y + safe.h - 46, 34);
    if (age < STAGE_BUTTONS || g_app.seq.recording) beats(rect(safe.x, safe.y + safe.h - 40, safe.w, 40));
    if (age < STAGE_BUTTONS) {  // (they slide off at the end)
        const float out = age > STAGE_BUTTONS - 12 ? (age - STAGE_BUTTONS + 12) / 12.0f * 80 : 0;
        R top = {safe.x, safe.y - out, safe.w, 52};
        const bool playing = g_app.seq.playing;
        if (icon_button_now(ID(0), cut_left(&top, 64, GAP), hue(1), playing ? ON : ACT, playing ? IC_STOP : IC_PLAY)) {
            start_pressed();
            s_stage_touched = g_tick;
        }
        if (icon_button(ID(1), cut_right(&top, 64, GAP), hue(0), ACT, IC_CLOSE)) stage_close();
    }
    const int id = ID(2);
    Finger *f;
    while ((f = claim(id, (R){0, 0, s_w, s_h}))) {
        burst(f->x, f->y, 8, 30);
        ui_bump_kick();
        s_stage_touched = g_tick;
    }
    for (int i = 0; i < FINGERS; i++) {  // a trail behind each finger
        f = &g_fingers[i];
        if (f->on && f->owner == id && !f->down && fabsf(f->x - f->px) + fabsf(f->y - f->py) > 4) burst(f->x, f->y, 1, 22);
    }
}

static void tempo(R r) {
    const Theme *t = ui_theme();
    const uint32_t face = hue(3);
    R c = r;
    if (icon_repeat(ID(0), cut_left(&c, 38, 2), face, IC_MINUS)) seq_set_bpm(g_app.seq.bpm - 1);
    if (icon_repeat(ID(0), cut_right(&c, 38, 2), face, IC_PLUS)) seq_set_bpm(g_app.seq.bpm + 1);
    const int id = ID(1);
    Finger *f = claim(id, c);  // or drag the number, up or to the right
    if (f) f->i = g_app.seq.bpm;
    f = held(id);
    if (f && f->moved) seq_set_bpm(f->i + (int)((f->x - f->x0 + f->y0 - f->y) / 4));
    card(c, t->card, false);
    const u32 ink = opaque(ink_on(t, t->card));
    textf(c.x + c.w / 2 - 1.5f, c.y + c.h * 0.38f, 17, ink, CENTER, c.w - 8, "%d", g_app.seq.bpm);
    text(c.x + c.w / 2 - 1.5f, c.y + c.h * 0.72f, 9, ink, CENTER, 0, "BPM");
}

static void top_bar(R r, bool wide) {
    R c = r;
    const bool playing = g_app.seq.playing, rec = g_app.seq.recording;
    const float beat = playing && (g_app.seq.step & 3) == 0 ? 0.3f : 0.0f;
    if (icon_button_now(ID(0), cut_left(&c, 58, GAP), rgb_lerp(hue(1), 0xFFFFFF, beat), playing ? ON : ACT, playing ? IC_STOP : IC_PLAY))
        start_pressed();
    if (icon_button_now(ID(0), cut_left(&c, 46, GAP), hue(0), rec, IC_REC)) record_toggle();
    tempo(cut_left(&c, 128, GAP));
    show_tags(wide ? cut_left(&c, fminf(150, c.w * 0.24f), GAP) : c);
    s_bar_extra = wide ? c : (R){0};
}

// ---------------------------------------------------------------- sheets

static SheetFn s_sheet;
static float s_sheet_w, s_sheet_h;
static const char *s_sheet_title;
static unsigned s_sheet_t;

void sheet_open(SheetFn draw, float w, float h, const char *title) {
    s_sheet = draw;
    s_sheet_w = w;
    s_sheet_h = h;
    s_sheet_title = title;
    s_sheet_t = g_tick;
}
void sheet_close(void) {
    s_sheet = NULL;
    g_app.confirm_name[0] = '\0';
}

bool sheet_shown(void) { return s_sheet != NULL; }

static void sheet_draw(void) {
    const Theme *t = ui_theme();
    w_layer(1);
    const float in = fminf(1.0f, (g_tick - s_sheet_t) / 7.0f), slide = (1 - in) * (1 - in) * 40;
    sh_rect(0, 0, s_w, s_h, rgba(0x000000, (uint8_t)(0x90 * in)));
    const float w = fminf(s_sheet_w, s_w - 16), h = fminf(s_sheet_h + 44, s_h - 16 - g_phone.bottom);
    R r = {(s_w - w) / 2, (s_h - g_phone.bottom - h) / 2 + slide, w, h};
    track_creature(g_phone.track, r.x + r.w * 0.8f, r.y - 13 * in, 26, track_rgb(g_phone.track));  // (looking over the top)
    sh_card(r.x, r.y, r.w, r.h, opaque(rgb_lerp(t->bg_a, t->bg_b, 0.5f)), opaque(t->ink), 6);
    const R whole = r;
    R c = inset(r, 10);
    R head = cut_top(&c, 34, 6);
    const bool close = icon_button(ID(0), cut_right(&head, 40, 0), hue(0), ACT, IC_CLOSE);
    text(head.x + 4, head.y + head.h / 2, 18, opaque(t->on_bg), LEFT, head.w - 10, s_sheet_title);
    const SheetFn was = s_sheet;
    s_sheet(c);
    claim(ID(1), whole);  // a tap between its controls does nothing
    if (close || claim(ID(2), rect(0, 0, s_w, s_h)))
        if (s_sheet == was) sheet_close();
    w_layer(0);
}

static const char *s_ask_q, *s_ask_yes;
static char s_ask_buf[96];
static void (*s_ask_fn)(void);
static void ask_sheet(R r) {
    const Theme *t = ui_theme();
    text(r.x + r.w / 2, r.y + 18, 15, opaque(t->on_bg), CENTER, r.w - 10, s_ask_q);
    const R b = cut_bottom(&r, 48, 0);
    if (button(ID(0), col(b, 2, 0, 10), t->card, ACT, "CANCEL")) sheet_close();
    if (button(ID(1), col(b, 2, 1, 10), hue(0), ACT, s_ask_yes)) {
        void (*fn)(void) = s_ask_fn;
        s_sheet = NULL;  // (not sheet_close(): fn may want g_app.confirm_name)
        fn();
    }
}
void ask(const char *question, const char *yes, void (*fn)(void)) {
    snprintf(s_ask_buf, sizeof(s_ask_buf), "%s", question);
    s_ask_q = s_ask_buf;
    s_ask_yes = yes;
    s_ask_fn = fn;
    sheet_open(ask_sheet, 340, 110, "SURE?");
}

// A keyboard of our own for names: capitals, figures and "-" are all a song
// name can have (song_clean_name), and it needs no Java.
static char s_typed[SONG_NAME_MAX + 1];
static bool s_untouched;  // the suggestion: the first letter replaces it
static void (*s_typed_fn)(const char *);
static void type_sheet(R r) {
    static const char *const kRows[4] = {"1234567890", "QWERTYUIOP", "ASDFGHJKL-", "ZXCVBNM"};
    const Theme *t = ui_theme();
    const float kh = (r.h - 5 * 5) / 6;
    const R box = cut_top(&r, kh, 5);
    card(box, t->card, true);
    const u32 ink = opaque(ink_on(t, t->card));
    textf(box.x + box.w / 2, box.y + box.h / 2, 20, s_untouched ? rgba(t->ink, 0x90) : ink, CENTER, box.w - 20, "%s%s", s_typed,
          (g_tick / 30) & 1 ? "_" : " ");
    size_t n = strlen(s_typed);
    for (int y = 0; y < 4; y++) {
        const R line = cut_top(&r, kh, 5);
        for (int x = 0; kRows[y][x]; x++) {
            const char label[2] = {kRows[y][x], 0};
            if (!button_now(ID(y * 10 + x), col(line, 10, x, 4), hue(y), ACT, label)) continue;
            if (s_untouched) n = 0, s_untouched = false;
            if (n < SONG_NAME_MAX) s_typed[n++] = label[0], s_typed[n] = 0;
        }
        if (y == 3) {  // DELETE takes the last three columns
            const R a = col(line, 10, 7, 4), b = col(line, 10, 9, 4);
            if (button_now(ID(99), rect(a.x, a.y, b.x + b.w - a.x, a.h), hue(0), ACT, s_untouched ? "CLEAR" : "DELETE")) {
                if (s_untouched) s_typed[0] = 0, s_untouched = false;
                else if (n > 0) s_typed[n - 1] = 0;
            }
        }
    }
    const R line = cut_top(&r, kh, 0);
    if (button_now(ID(0), col(line, 2, 0, 5), t->card, ACT, "SPACE") && n > 0 && n < SONG_NAME_MAX) {
        s_untouched = false;
        s_typed[n] = ' ', s_typed[n + 1] = 0;
    }
    if (button(ID(1), col(line, 2, 1, 5), hue(1), ACT, "OK") && s_typed[0]) {
        char clean[SONG_NAME_MAX + 1];
        song_clean_name(s_typed, clean);
        s_sheet = NULL;
        s_typed_fn(clean);
    }
}
void ask_text(const char *title, const char *initial, void (*done)(const char *)) {
    snprintf(s_typed, sizeof(s_typed), "%s", initial ? initial : "");
    s_untouched = s_typed[0] != 0;
    s_typed_fn = done;
    sheet_open(type_sheet, 560, 290, title);
}

// ------------------------------------------------------------ the library

static Scroll s_lib_scroll;
static LibKind s_lib_kind;
static char s_lib_name[SONG_NAME_MAX + 1];

static void lib_row(int i, R r, bool pressed) {
    const Theme *t = ui_theme();
    const bool on = i == g_app.song_sel;
    const uint32_t face = on ? hue(1) : t->card;
    if (on || pressed || (i & 1)) sh_rect(r.x, r.y, r.w, r.h, on ? opaque(face) : rgba(hue(1), pressed ? 0x80 : 0x18));
    text(r.x + 14, r.y + r.h / 2, 15, opaque(ink_on(t, face)), LEFT, r.w - 24, g_app.songs[i].name);
}
static void lib_save(void) {
    s_lib_kind == LIB_SOUNDS ? save_preset(s_lib_name) : save_sample(s_lib_name);
    library_open(s_lib_kind);
}
static void lib_named(const char *name) {
    snprintf(s_lib_name, sizeof(s_lib_name), "%s", name);
    if (!sample_named(name)) {
        lib_save();
        return;
    }
    char q[48];
    snprintf(q, sizeof(q), "REPLACE %s?", name);
    ask(q, "REPLACE", lib_save);
}
static void lib_delete(void) {
    song_hold_done(SONG_HIT_DELETE);
    library_open(s_lib_kind);
}
static void lib_sheet(R r) {
    const Theme *t = ui_theme();
    const bool sounds = s_lib_kind == LIB_SOUNDS;
    R foot = cut_bottom(&r, 44, 8);
    char keep[24];
    const bool shot = s_lib_kind == LIB_SHOT;
    if (sounds) snprintf(keep, sizeof(keep), "SAVE THIS SOUND");
    else snprintf(keep, sizeof(keep), "SAVE %s %d'S", shot ? "PAD" : "PART", (shot ? g_app.shot_sel : g_app.part) + 1);
    const bool any = sounds || (shot ? shot_full(g_app.shot_sel) : g_app.take_secs[g_app.part] > 0);
    if (button(ID(0), cut_left(&foot, foot.w * 0.5f, GAP), hue(3), any ? ACT : OFF, keep) && any) {
        char name[SONG_NAME_MAX + 1];
        song_random_name((uint32_t)svcGetSystemTick(), name);
        ask_text(sounds ? "NAME THE SOUND" : "NAME THE SAMPLE", name, lib_named);
        return;
    }
    const bool sel = g_app.song_sel >= 0 && g_app.song_sel < g_app.song_count, file = sel && g_app.song_sel >= g_app.lib_takes;
    if (button(ID(1), col(foot, 2, 0, GAP), hue(0), file ? ACT : OFF, "DELETE") && file) {
        char q[48];
        snprintf(q, sizeof(q), "DELETE %s?", g_app.songs[g_app.song_sel].name);
        ask(q, "DELETE", lib_delete);
        return;
    }
    if (button(ID(2), col(foot, 2, 1, GAP), hue(1), sel ? ACT : OFF, "LOAD") && sel) {
        sounds ? load_preset_file(g_app.song_sel) : load_sample(g_app.song_sel);
        g_app.page = PAGE_SYNTH;
        sheet_close();
        return;
    }
    card(r, t->card, false);
    const R in = {r.x + 2, r.y + 2, r.w - 7, r.h - 7};
    if (!g_app.song_count)
        nobody(in, sounds ? "NONE YET: SAVE ONE AND IT'S HERE FOR EVERY SONG" : "NONE YET: RECORD ONE, OR SAVE A BAR OF THE TAPE");
    const int hit = list(ID(3), in, &s_lib_scroll, g_app.song_count, 42, lib_row);
    if (hit >= 0) g_app.song_sel = hit;
}
void library_open(LibKind kind) {
    const Page page = g_app.page;
    s_lib_kind = kind;
    const int sel = g_app.song_sel;
    if (kind == LIB_SOUNDS) open_presets();
    else if (kind == LIB_SHOT) shot_library();
    else open_library(true);
    if (sheet_shown()) g_app.song_sel = sel < g_app.song_count ? sel : -1;
    else s_lib_scroll = (Scroll){0};
    g_app.page = page;
    sheet_open(lib_sheet, 420, 440, kind == LIB_SOUNDS ? "SAVED SOUNDS" : "SAMPLES");
}

bool phone_back(void) {
    if (g_share.open) { share_action(SHARE_BACK); return true; }
    if (radio_active()) { radio_cancel(); return true; }
    if (s_stage) {
        stage_close();
        return true;
    }
    if (s_sheet) {
        sheet_close();
        return true;
    }
    if (studio_shown()) {
        studio_close();
        return true;
    }
    // A finger sliding off a pad at the screen's edge is Android's back
    // gesture too, so leaving takes two.
    static unsigned last;
    const bool home = g_app.page == PAGE_HOME, again = last && g_tick - last < 150;
    if (home && g_app.home != HOME_MENU) {
        home_open(HOME_MENU);
        return true;
    }
    if (home && again) return false;
    last = again ? 0 : g_tick;
    if (again) g_app.notice_frames = 0, home_open(HOME_MENU);
    else notice(home ? "BACK AGAIN TO LEAVE" : "BACK AGAIN FOR THE MENU");
    return true;
}

// ----------------------------------------------------------- the messages

static void toast(void) {
    const Theme *t = ui_theme();
    if (g_app.notice_frames > 0) {
        const float a = fminf(1.0f, fminf(g_app.notice_frames / 12.0f, g_app.notice_age / 6.0f));
        const float w = fminf(gfx_android_text_width(g_app.notice, 14.0f / 27.6f) + 32, s_w - 24), h = 38;
        const float x = (s_w - w) / 2, y = s_top + 12 - (1 - a) * 20;  // (over the transport: it hides nothing you're working on)
        sh_rect(x + 4, y + 4, w, h, rgba(t->ink, (uint8_t)(0xFF * a)));
        sh_rect(x, y, w, h, rgba(t->ink, (uint8_t)(0xFF * a)));
        sh_rect(x + 2, y + 2, w - 4, h - 4, rgba(t->card, (uint8_t)(0xFF * a)));
        text(x + w / 2, y + h / 2, 14, rgba(ink_on(t, t->card), (uint8_t)(0xFF * a)), CENTER, w - 16, g_app.notice);
    }
    if (g_app.busy) {
        sh_rect(0, 0, s_w, s_h, rgba(0x000000, 0x80));
        const R r = {s_w / 2 - 110, s_h / 2 - 36, 220, 72};
        card(r, t->card, false);
        text(s_w / 2, s_h / 2, 18, opaque(ink_on(t, t->card)), CENTER, 200, g_app.busy);
    }
}

// --------------------------------------------------------- the background

#define DRIFTERS 26
static void background(void) {
    static Motif m[DRIFTERS];
    static int theme = -1;
    static float w, h;
    const Theme *t = ui_theme();
    if (theme != ui_theme_index() || w != s_w || h != s_h) {
        theme = ui_theme_index();
        w = s_w;
        h = s_h;
        Rng rng = {1234u + (uint32_t)theme * 99u};
        for (int i = 0; i < DRIFTERS; i++)
            m[i] = motif_random(&rng, t, rng_range(&rng, 0, w), rng_range(&rng, 0, h), 10, 30,
                                t->spots ? MO_BIT(MO_SPOT) | MO_BIT(MO_TRI) : MO_ALL & ~MO_BIT(MO_SPOT));
    }
    const u32 a = opaque(t->bg_a), b = opaque(t->bg_b);
    C2D_DrawRectangle(0, 0, 0.5f, w, h, a, a, b, b);
    if (t->grid) sh_grid(0, 0, w, h, 20, opaque(t->grid_rgb));
    for (int i = 0; i < DRIFTERS; i++) {
        motif_draw(&m[i], 0, 1.0f + 0.12f * ui_bump(), 0xE0, t->ink, 2.5f);
        if (!g_app.opt.calm) motif_step(&m[i], w, h);
    }
}

// ------------------------------------------------------------- one frame

// Gamepads and keyboards keep the 3DS's buttons: eight notes, chords with L,
// drums with R, START to play.
static void gamepad(void) {
    static const u32 kKeys[MUSIC_KEYS] = {KEY_DLEFT, KEY_DDOWN, KEY_DRIGHT, KEY_DUP, KEY_Y, KEY_B, KEY_A, KEY_X};
    hidScanInput();
    const u32 down = hidKeysDown(), now = hidKeysHeld(), up = hidKeysUp();
    g_app.mode = (now & KEY_L) ? PLAY_CHORD : (now & KEY_R) || g_phone.track == DRUMS ? PLAY_DRUM : PLAY_NOTE;
    for (int k = 0; k < MUSIC_KEYS; k++) {
        if (down & kKeys[k]) source_press(k, k);
        if (up & kKeys[k]) source_release(k);
    }
    if (down & KEY_START) start_pressed();
    if ((down & KEY_CPAD_UP) && g_app.octave < MUSIC_OCTAVE_MAX) g_app.octave++;
    if ((down & KEY_CPAD_DOWN) && g_app.octave > MUSIC_OCTAVE_MIN) g_app.octave--;
}

static void frame_end(void) {
    bursts_draw();
    if (s_sheet) sheet_draw();
    toast();
    touch_frame_end();

    core_frame_end();
    C3D_FrameEnd(0);
    core_run_job();  // after the frame that says "SAVING..."
}

void phone_frame(void) {
    core_frame_begin();
    if (!radio_active() && !g_share.open) gamepad();
    AudioStats stats = audio_out_stats();
    audio_out_scope(s_scope);
    ui_update(&g_app, &stats);

    C3D_FrameBegin(C3D_FRAME_SYNCDRAW);
    int pw, ph, il, it, ir, ib;
    gfx_android_size(&pw, &ph);
    const float dp = platform_dp();
    platform_insets(&il, &it, &ir, &ib);
    gfx_android_begin_phone(dp);
    sh_detail(dp);
    s_w = pw / dp;
    s_h = ph / dp;
    g_phone.wide = s_w > s_h;
    g_phone.bottom = ib / dp;
    s_top = it / dp;
    touch_frame_begin(dp);
    creatures_step();
    w_open_layer(s_sheet || g_app.busy ? 1 : 0);
    if (g_app.part != g_phone.track && g_phone.track < PARTS) g_phone.track = g_app.part;  // (a song loaded, MIX picked one)

    const float m = 8;
    R r = {il / dp + m, it / dp + m, s_w - (il + ir) / dp - 2 * m, s_h - (it + ib) / dp - 2 * m};
    if (g_share.open) {
        background();
        share_poll();
        page_online(r);
        frame_end();
        return;
    }
    if (radio_active()) {
        background();
        radio_phone(r);
        frame_end();
        return;
    }
    if (s_stage) {
        stage(r);
        frame_end();
        return;
    }
    background();
    if (studio_shown()) {  // (no bars on these two)
        page_studio(r);
        frame_end();
        return;
    }
    if (g_app.page == PAGE_HOME) {
        page_home(r, s_w, s_h);
        frame_end();
        return;
    }
    // The transport and the tabs each sit on a band of their own, to the
    // screen's edge (the confetti shows through); the page is what's between.
    const u32 band = rgba(ui_theme()->ink, 0x70), ink = opaque(ui_theme()->ink);
    if (g_phone.wide) {
        const R tabs = cut_left(&r, 62, 14);
        sh_rect(0, 0, tabs.x + tabs.w + 4, s_h, band);
        sh_rect(tabs.x + tabs.w + 4, 0, 2, s_h, ink);
        tab_bar(tabs, true);
    } else {
        const R tabs = cut_bottom(&r, 56, 14);
        sh_rect(0, tabs.y - 6, s_w, s_h - tabs.y + 6, band);
        sh_rect(0, tabs.y - 6, s_w, 2, ink);
        tab_bar(tabs, false);
    }
    const R top = cut_top(&r, BAR_H, 4);
    const bool open = !g_phone.wide && (g_phone.tab == TAB_PLAY || g_phone.tab == TAB_SOUND);
    R floor = open ? cut_top(&r, SHOW_H, 6) : (R){0};
    g_phone.show = open ? cut_bottom(&floor, 40, 0) : (R){0};
    const R strip = cut_top(&r, g_phone.wide ? 32 : 38, 12);
    const float left = g_phone.wide ? top.x - 8 : 0, past = 58 + 46 + 128 + 3 * GAP;  // (top_bar's)
    s_stage_gap = rect(top.x + past, top.y, g_phone.wide ? fminf(150, (top.w - past) * 0.24f) : top.w - past, top.h);
    show(rect(left, 0, s_w - left, strip.y + strip.h + 4), open ? floor.y + floor.h * 0.5f : top.y + top.h / 2);
    sh_rect(left, strip.y + strip.h + 4, s_w - left, 2, ink);
    top_bar(top, g_phone.wide);
    beats(strip);
    const unsigned age = g_tick - s_tab_t;
    if (s_tab_t && age < 9) {  // a new page slides in, from its tab's side
        const float k = 1 - age / 9.0f;
        r.x += s_tab_from * 36 * k * k;
    }
    switch (g_phone.tab) {
        case TAB_PLAY: page_play(r); break;
        case TAB_PATTERN: page_pattern(r); break;
        case TAB_SOUND: page_sound(r); break;
        case TAB_FX: page_fx(r); break;
        case TAB_MIX: page_mix(r); break;
        case TAB_TAPE: page_tape(r); break;
        default: page_songs(r); break;
    }
    frame_end();
}
