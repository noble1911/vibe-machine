// ui_home.c -- HOME on the touchscreen: the menu, your mixes, the options
// and ABOUT. The whole screen (no tabs, no keys) over the theme's backdrop;
// the top screen has the theme's scene and the big title (ui_top.c).

#include <math.h>

#include "core.h"
#include "controls.h"
#include "motif.h"
#include "shapes.h"
#include "ui.h"
#include "ui_bottom.h"
#include "ui_style.h"

// The title, big: a sticker per letter, bobbing, `pitch` wide each.
void ui_title(float cx, float y, float pitch, bool two_lines) {
    static const char *const kWord[2] = {"VIBE", "MACHINE"};
    static const int8_t kLen[2] = {4, 7};
    const Theme *t = ui_theme();
    const float w = pitch * 0.92f, h = pitch * 1.15f;
    const bool calm = g_app.opt.calm;
    float x = cx - pitch * (two_lines ? kLen[0] : 11.5f) / 2;
    for (int i = 0, word = 0; word < 2; word++) {
        for (int k = 0; k < kLen[word]; k++, i++) {
            const uint32_t face = t->pal[i % THEME_PALETTE];
            const float up = calm ? (i * 7 % 4) / 3.0f : 0.5f + 0.5f * sinf(g_app.frame * 0.05f + i * 1.1f);
            const float ly = y + pitch * (0.22f * up - 0.25f * ui_bump() * (i & 1));
            sh_card(x, ly, w, h, rgba(face, 0xFF), rgba(t->ink, 0xFF), pitch * 0.12f);
            for (int d = -1; d <= 1; d += 2)  // (twice: bolder)
                ui_text(x + w / 2 + d * pitch * 0.018f, ly + h / 2 - pitch * 0.46f, pitch * 0.0325f, rgba(ink_on(t, face), 0xFF), C2D_AlignCenter,
                        "%c", kWord[word][k]);
            x += pitch;
        }
        if (two_lines) x = cx - pitch * kLen[1] / 2.0f, y += pitch * 1.6f;
        else x += pitch * 0.5f;
    }
}

static bool in_box(int x, int y, int bx, int by, int bw, int bh) { return x >= bx && x < bx + bw && y >= by && y < by + bh; }

// The menu's stickers, in HomeHit's order.
static const struct {
    int16_t x, y, w, h;
    const char *label;
} kMenu[] = {
    {16, 12, 286, 50, "CONTINUE"},   {16, 72, 139, 38, "NEW SONG"}, {163, 72, 139, 38, "LOAD SONG"},
    {16, 120, 139, 38, "YOUR MIXES"}, {163, 120, 139, 38, "OPTIONS"},
    {16, 168, 139, 34, "MY SYNTHS"}, {163, 168, 139, 34, "ABOUT"},
#ifdef __3DS__
    {16, 211, 139, 24, "CONTROLS"},
#endif
};

#define MENU_COUNT ((int)(sizeof(kMenu) / sizeof(kMenu[0])))

int ui_hit_home(int x, int y) {
    if (g_app.home == HOME_MENU) {
        for (int i = HOME_HIT_CONTINUE; i < MENU_COUNT; i++)
            if (in_box(x, y, kMenu[i].x - 3, kMenu[i].y - 4, kMenu[i].w + 6, kMenu[i].h + 9)) return i;
        return HOME_HIT_NONE;
    }
    if (in_box(x, y, 0, 0, HOME_BACK_W + 10, HOME_BACK_H + 8)) return HOME_HIT_BACK;
    if (g_app.home == HOME_OPTIONS) {
        const int i = (y - HOME_OPT_Y0 + 2) / HOME_OPT_PITCH;
        return y >= HOME_OPT_Y0 - 2 && i < OPTION_COUNT ? HOME_HIT_ROW + i : HOME_HIT_NONE;
    }
    if (g_app.home == HOME_MIXES) {
#ifdef VM_SHARE
        if (in_box(x, y, 6, 207, 306, 30)) return HOME_HIT_ONLINE;
#endif
        if (in_box(x, y, HOME_DEL_X, 0, HOME_DEL_W + 10, HOME_BACK_H + 8)) return HOME_HIT_DELETE;
        const int i = (y - HOME_MIX_Y0 + 2) / HOME_MIX_PITCH, half = HOME_MIX_ROWS * HOME_MIX_PITCH / 2;
        if (y < HOME_MIX_Y0 - 2 || i >= HOME_MIX_ROWS) return HOME_HIT_NONE;
        if (x >= HOME_SCROLL_X - 3) return y < HOME_MIX_Y0 + half ? HOME_HIT_UP : HOME_HIT_DOWN;
        return HOME_HIT_ROW + i;
    }
    return HOME_HIT_NONE;
}

static void hold_bar(const AppState *app, int hit, float x, float y, float w, u32 c) {
    if (app->home_hold == hit && app->home_hold_t > 0.0f) sh_rect(x, y, w * app->home_hold_t, 3, c);
}

static void draw_menu(const AppState *app) {
    const Theme *t = ui_theme();
    for (int i = HOME_HIT_CONTINUE; i < MENU_COUNT; i++) {
        const float x = kMenu[i].x, y = kMenu[i].y, w = kMenu[i].w, h = kMenu[i].h;
        const uint32_t face = colourful(t, i);
        const u32 ink = rgba(ink_on(t, face), 0xFF);
        sticker(x, y, w, h, face, false, 0);
        if (i == HOME_HIT_CONTINUE) {
            sh_tri(x + 26, y + h / 2, 13, 0, ink);
            ui_text(x + 50, y + 5, 0.68f, ink, 0, "%s", kMenu[i].label);
            ui_text(x + 50, y + 28, 0.46f, ink, 0, "%s%s", app->song_name[0] ? app->song_name : "UNTITLED",
                    app->song_dirty ? " *" : "");
            ui_text(x + w - 10, y + 29, 0.42f, ink, C2D_AlignRight, "%d BPM", app->seq.bpm);
            continue;
        }
        const bool hold = i == HOME_HIT_NEW && app->song_dirty;  // (there's something to lose)
        ui_text(x + w / 2, y + h / 2 - (hold ? 14 : 8), 0.52f, ink, C2D_AlignCenter, "%s", kMenu[i].label);
        if (hold) ui_text(x + w / 2, y + h / 2 + 3, 0.36f, ink, C2D_AlignCenter, "hold: not saved");
        hold_bar(app, i, x + 3, y + h - 5, w - 6, ink);
    }
#ifdef __3DS__
    ui_text(233, 216, 0.4f, rgba(ink_on(t, t->bg_b), 0xFF), C2D_AlignCenter, "%s", app_version());
#else
    ui_text(BOTTOM_W / 2.0f, 212, 0.4f, rgba(ink_on(t, t->bg_b), 0xFF), C2D_AlignCenter, "%s", app_version());
#endif
}

static void header(const char *title) {
    const Theme *t = ui_theme();
    sticker(6, 4, HOME_BACK_W, HOME_BACK_H, t->card, false, 0);
    sh_tri(17, 4 + HOME_BACK_H / 2.0f, 5.5f, 3.14159f, rgba(ink_on(t, t->card), 0xFF));
    ui_text(43, 8, 0.42f, rgba(ink_on(t, t->card), 0xFF), C2D_AlignCenter, "MENU");
    sticker(BOTTOM_W / 2.0f - 62, 4, 124, HOME_BACK_H, t->pal[0], false, 0);
    ui_text(BOTTOM_W / 2.0f, 6, 0.5f, rgba(ink_on(t, t->pal[0]), 0xFF), C2D_AlignCenter, "%s", title);
}

static void draw_options(void) {
    const Theme *t = ui_theme();
    const u32 ink = rgba(ink_on(t, t->card), 0xFF);
    header("OPTIONS");
    for (int i = 0; i < OPTION_COUNT; i++) {
        const float y = HOME_OPT_Y0 + i * HOME_OPT_PITCH, h = HOME_OPT_PITCH - 6, vx = 164, vw = 144;
        const uint32_t face = colourful(t, i);
        sticker(6, y, 306, h, t->card, false, 0);
        ui_text(14, y + 2, 0.46f, ink, 0, "%s", option_name(i));
        ui_text(14, y + 18, 0.34f, ink, 0, "%s", option_about(i));
        // What it's set to: the left half goes back, the right half on.
        sh_card(vx, y + 4, vw, 14, rgba(face, 0xFF), rgba(t->ink, 0xFF), 0);
        const u32 on = rgba(ink_on(t, face), 0xFF);
        sh_tri(vx + 9, y + 11, 4, 3.14159f, on);
        sh_tri(vx + vw - 9, y + 11, 4, 0, on);
        ui_text(vx + vw / 2, y + 4, 0.4f, on, C2D_AlignCenter, "%s", option_value(i));
    }
}

static void draw_mixes(const AppState *app) {
    const Theme *t = ui_theme();
    const u32 ink = rgba(ink_on(t, t->card), 0xFF);
    header("YOUR MIXES");
#ifdef VM_SHARE
    const uint32_t online = colourful(t, 1);
    sticker(6, 208, 306, 26, online, false, 0);
    ui_text(159, 212, 0.45f, rgba(ink_on(t, online), 255), C2D_AlignCenter, "ONLINE SONGS");
#endif
    const bool sel = app->mix_sel >= 0 && app->mix_sel < app->mix_count;
    const uint32_t del = sel ? colourful(t, 3) : t->card;
    sticker(HOME_DEL_X, 4, HOME_DEL_W, HOME_BACK_H, del, false, 0);
    ui_text(HOME_DEL_X + HOME_DEL_W / 2.0f, 8, 0.38f, rgba(ink_on(t, del), sel ? 0xFF : 0x60), C2D_AlignCenter, "DELETE (hold)");
    hold_bar(app, HOME_HIT_DELETE, HOME_DEL_X + 2, 4 + HOME_BACK_H - 5, HOME_DEL_W - 4, rgba(ink_on(t, del), 0xFF));
    const float half = HOME_MIX_ROWS * HOME_MIX_PITCH / 2.0f;
    if (!app->mix_count) {
        sh_card(20, 70, 280, 64, rgba(t->card, 0xFF), rgba(t->ink, 0xFF), 3);
        ui_text(160, 78, 0.5f, ink, C2D_AlignCenter, "no mixes yet");
        ui_text(160, 104, 0.4f, ink, C2D_AlignCenter, "MIXDOWN on the MIX page makes one");
        return;
    }
    for (int r = 0; r < HOME_MIX_ROWS; r++) {
        const int i = app->mix_scroll + r;
        if (i >= app->mix_count) break;
        const bool on = i == app->mix_sel, playing = on && app->mix_now.playing;
        const float y = HOME_MIX_Y0 + r * HOME_MIX_PITCH, w = HOME_SCROLL_X - 14;
        const uint32_t face = on ? colourful(t, i) : t->card;
        const u32 c = rgba(ink_on(t, face), 0xFF);
        sticker(6, y, w, HOME_MIX_PITCH - 5, face, false, 0);
        if (playing) sh_rect(14, y + 6, 10, 10, c);
        else sh_tri(18, y + 11, 7, 0, c);
        ui_text(32, y + 3, 0.44f, c, 0, "%s", app->mixes[i].name);
        const int s = playing ? (int)app->mix_now.secs : app->mixes[i].secs;
        ui_text(w, y + 4, 0.38f, c, C2D_AlignRight, "%d:%02d", s / 60, s % 60);
        if (playing && app->mix_now.length > 0) sh_rect(8, y + HOME_MIX_PITCH - 10, (w - 4) * fminf(1, app->mix_now.secs / app->mix_now.length), 3, c);
    }
    const bool up = app->mix_scroll > 0, down = app->mix_scroll + HOME_MIX_ROWS < app->mix_count;
    sticker(HOME_SCROLL_X, HOME_MIX_Y0, 30, half - 6, up ? colourful(t, 3) : t->card, false, 0);
    sh_tri(HOME_SCROLL_X + 15, HOME_MIX_Y0 + half / 2 - 3, 7, -1.5708f, rgba(t->ink, up ? 0xFF : 0x40));
    sticker(HOME_SCROLL_X, HOME_MIX_Y0 + half, 30, half - 6, down ? colourful(t, 3) : t->card, false, 0);
    sh_tri(HOME_SCROLL_X + 15, HOME_MIX_Y0 + half * 1.5f - 3, 7, 1.5708f, rgba(t->ink, down ? 0xFF : 0x40));
}

static void draw_about(void) {
    const Theme *t = ui_theme();
    const u32 ink = rgba(ink_on(t, t->card), 0xFF), soft = rgba(ink_on(t, t->card), 0xB0);
    header("ABOUT");
    sh_card(12, 36, 296, 190, rgba(t->card, 0xFF), rgba(t->ink, 0xFF), 3);
    sh_rect(14, 38, 292, 6, rgba(t->pal[0], 0xFF));
    ui_text(160, 50, 0.7f, ink, C2D_AlignCenter, "VIBE MACHINE");
    ui_text(160, 74, 0.44f, ink, C2D_AlignCenter, "%s", app_version());
    ui_text(160, 98, 0.42f, ink, C2D_AlignCenter, "A pocket synth and groovebox,");
    ui_text(160, 112, 0.42f, ink, C2D_AlignCenter, "free and open source.");
    ui_text(160, 134, 0.42f, ink, C2D_AlignCenter, APP_WEBSITE);
    ui_text(160, 160, 0.36f, soft, C2D_AlignCenter, "Synth engine: AMY (MIT licence)");
    ui_text(160, 174, 0.36f, soft, C2D_AlignCenter, "Built with devkitARM, libctru and citro2d");
    ui_text(160, 196, 0.36f, soft, C2D_AlignCenter, "New versions, the guide and bug reports: the website");
}

void ui_draw_home(const AppState *app) {
    switch (app->home) {
        case HOME_MIXES: draw_mixes(app); break;
        case HOME_OPTIONS: draw_options(); break;
        case HOME_ABOUT: draw_about(); break;
#ifdef __3DS__
        case HOME_CONTROLS: controls_bottom(); break;
#endif
        default: draw_menu(app); break;
    }
}
