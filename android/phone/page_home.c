// page_home.c -- HOME: the menu the app opens on, your mixes, the options
// and ABOUT. The whole screen, with the theme's scene behind it.

#define FILE_ID 9
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "click.h"
#include "motif.h"
#include "phone.h"
#include "share.h"
#include "shapes.h"
#include "ui.h"
#include "vm_android.h"

#define GAP 10.0f
#define LINE_H 54.0f

static Scroll s_scroll;

// ----------------------------------------------------------------- menu

static void new_now(void) {
    home_new_song();
    go_tab(TAB_PLAY);
}

// A button with a second line under its name.
static bool big_button(int id, R r, uint32_t face, const char *label, const char *sub) {
    const bool hit = button(id, r, face, ACT, "");
    const Finger *f = held(id);
    const float d = f && !f->up ? 2 : 0;
    const u32 ink = opaque(ink_on(ui_theme(), face));
    const float x = r.x + r.h * 0.72f + d, y = r.y + d;
    icon(IC_PLAY, r.x + r.h * 0.38f + d, y + r.h * 0.47f, r.h * 0.4f, ink, opaque(face));
    text(x, y + r.h * 0.32f, r.h * 0.3f, ink, LEFT, r.x + r.w - x - 12, label);
    text(x, y + r.h * 0.66f, r.h * 0.2f, ink, LEFT, r.x + r.w - x - 12, sub);
    return hit;
}

static void menu_buttons(R r) {
    char sub[48];
    snprintf(sub, sizeof(sub), "%s%s  -  %d BPM", g_app.song_name[0] ? g_app.song_name : "UNTITLED", g_app.song_dirty ? " *" : "", g_app.seq.bpm);
    const float h = fminf(70, (r.h - 4 * GAP) / 4.5f);
    if (big_button(ID(0), cut_top(&r, h * 1.4f, GAP), hue(1), "CONTINUE", sub)) go_tab(g_phone.tab);
    const R a = cut_top(&r, h, GAP), b = cut_top(&r, h, GAP), c = cut_top(&r, h, GAP);
    if (button(ID(1), col(a, 2, 0, GAP), hue(2), ACT, "NEW SONG")) {
        if (g_app.song_dirty) ask("NEW SONG? YOUR CHANGES AREN'T SAVED.", "NEW SONG", new_now);
        else new_now();
    }
    if (button(ID(2), col(a, 2, 1, GAP), hue(3), ACT, "LOAD SONG")) go_tab(TAB_SONGS);
    if (button(ID(3), col(b, 2, 0, GAP), hue(4), ACT, "YOUR MIXES")) {
        s_scroll = (Scroll){0};
        home_open(HOME_MIXES);
    }
    if (button(ID(4), col(b, 2, 1, GAP), hue(0), ACT, "OPTIONS")) home_open(HOME_OPTIONS);
    if (button(ID(5), col(c, 2, 0, GAP), hue(2), ACT, "MY SYNTHS")) studio_open();
    if (button(ID(6), col(c, 2, 1, GAP), hue(3), ACT, "ABOUT")) home_open(HOME_ABOUT);
}

static void version_button(R r) {
    const Theme *t = ui_theme();
    float w = fminf(234, r.w);
    r = rect(r.x + (r.w - w) / 2, r.y, w, r.h);
    int id = ID(0);
    bool hit = button(id, r, t->card, ACT, "");
    const Finger *f = held(id);
    float d = f && !f->up ? 2 : 0, cy = r.y + (r.h - 3) / 2 + d;
    const u32 ink = opaque(ink_on(t, t->card));
    float badge = release_unread() ? 45 : 0;
    if (badge) {
        flat(rect(r.x + 6 + d, cy - 11, 40, 22), hue(2), t->ink);
        text(r.x + 26 + d, cy, 12, opaque(ink_on(t, hue(2))), CENTER, 34, "NEW");
    }
    text(r.x + (w + badge - 16) / 2 + d, cy, 13, ink, CENTER, w - badge - 32, app_version());
    icon(IC_RIGHT, r.x + w - 16 + d, cy, 13, ink, opaque(t->card));
    if (hit) home_open(HOME_RELEASES);
}

static void menu(R r, float w, float h) {
    const Theme *t = ui_theme();
    if (g_phone.wide) {
        phone_scene(rect(0, 0, w, h));
        R side = cut_right(&r, fminf(380, r.w * 0.5f), 16);
        ui_title(r.x + r.w / 2, r.y + r.h * 0.22f, fminf(48, r.w / 7.4f), true);
        const R v = cut_bottom(&r, 42, 4);
        band(r.x, r.w, r.y + r.h * 0.86f, 26);
        version_button(v);
        menu_buttons(inset(side, 4));
        return;
    }
    const float top = r.y + r.h - 410 < r.h * 0.5f ? r.y + r.h * 0.5f : r.y + r.h - 410;  // the scene: what the buttons leave
    phone_scene(rect(0, 0, w, top));
    band(r.x + 10, r.w - 20, top + 2, 26);
    sh_rect(0, top, w, 2, opaque(t->ink));
    ui_title(w / 2, r.y + (top - r.y) * 0.16f, fminf(52, r.w / 7.4f), true);
    cut_top(&r, top - r.y + 18, 0);
    version_button(cut_bottom(&r, 42, 8));
    menu_buttons(r);
}

static void header(R *r, const char *title) {
    const Theme *t = ui_theme();
    R c = cut_top(r, 44, 12);
    if (icon_button(ID(0), cut_left(&c, 54, 8), hue(0), ACT, IC_LEFT)) home_open(HOME_MENU);
    card(c, t->card, false);
    text(c.x + c.w / 2 - 1.5f, c.y + (c.h - 3) / 2, 18, opaque(ink_on(t, t->card)), CENTER, c.w - 20, title);
}

// ---------------------------------------------------------------- mixes

static void mix_row(int i, R r, bool pressed) {
    const Theme *t = ui_theme();
    const bool on = i == g_app.mix_sel, playing = on && g_app.mix_now.playing;
    const uint32_t face = on ? hue(1) : t->card;
    if (on || pressed || (i & 1)) sh_rect(r.x, r.y, r.w, r.h, on ? opaque(face) : rgba(hue(1), pressed ? 0x80 : 0x18));
    const u32 ink = opaque(ink_on(t, face));
    icon(playing ? IC_STOP : IC_PLAY, r.x + 26, r.y + r.h / 2, 20, ink, opaque(face));
    text(r.x + 52, r.y + r.h / 2, 15, ink, LEFT, r.w - 130, g_app.mixes[i].name);
    const int len = g_app.mixes[i].secs, s = playing ? (int)g_app.mix_now.secs : len;
    textf(r.x + r.w - 16, r.y + r.h / 2, 13, ink, RIGHT, 70, "%d:%02d", s / 60, s % 60);
    if (playing && g_app.mix_now.length > 0) sh_rect(r.x, r.y + r.h - 5, r.w * fminf(1, g_app.mix_now.secs / g_app.mix_now.length), 5, ink);
}

static void delete_now(void) { mix_remove(g_app.mix_sel); }

static void mixes(R r) {
    const Theme *t = ui_theme();
    header(&r, "YOUR MIXES");
    if (button(ID(0), cut_bottom(&r, 44, 10), hue(1), ACT, "ONLINE SONGS")) share_open();
    const bool sel = g_app.mix_sel >= 0 && g_app.mix_sel < g_app.mix_count;
    R foot = cut_bottom(&r, 44, 10);
    if (button(ID(0), cut_right(&foot, 120, 10), hue(0), sel ? ACT : OFF, "DELETE") && sel) {
        char q[80];
        snprintf(q, sizeof(q), "DELETE %s?", g_app.mixes[g_app.mix_sel].name);
        ask(q, "DELETE", delete_now);
    }
    flat(foot, t->card, t->ink);
    text(foot.x + foot.w / 2, foot.y + foot.h / 2, 11, opaque(ink_on(t, t->card)), CENTER, foot.w - 16, "THEY'RE IN YOUR PHONE'S MUSIC FOLDER TOO");
    card(r, t->card, false);
    const R in = {r.x + 2, r.y + 2, r.w - 7, r.h - 7};
    if (!g_app.mix_count)
        nobody(in, "NO MIXES YET. MIXDOWN, ON THE MIX PAGE, MAKES ONE.");
    const int hit = list(ID(1), in, &s_scroll, g_app.mix_count, LINE_H, mix_row);
    if (hit >= 0) mix_toggle(hit);
}

// -------------------------------------------------------------- options

// The themes, each in its own colours.
static void themes(R r) {
    const int n = ui_theme_count(), cols = 3, rows = (n + cols - 1) / cols;
    for (int i = 0; i < n; i++) {
        const Theme *t = theme_get(i);
        const R c = col(row(r, rows, i / cols, 6), cols, i % cols, 6);
        const bool on = i == ui_theme_index();
        if (claim(ID(i), c) && !on) theme_step(i - ui_theme_index());
        if (on) sh_rect(c.x - 3, c.y - 3, c.w + 6, c.h + 6, opaque(ui_theme()->on_bg));
        sh_rect(c.x, c.y, c.w, c.h, opaque(t->ink));
        const u32 a = opaque(t->bg_a), b = opaque(t->bg_b);
        C2D_DrawRectangle(c.x + 2, c.y + 2, 0.5f, c.w - 4, c.h - 4, a, a, b, b);
        for (int k = 0; k < THEME_PALETTE; k++) {
            const R q = col(rect(c.x + 2, c.y + c.h * 0.62f, c.w - 4, c.h * 0.38f - 2), THEME_PALETTE, k, 0);
            sh_rect(q.x, q.y, q.w, q.h, opaque(t->pal[k]));
        }
        text(c.x + c.w / 2, c.y + c.h * 0.33f, 11, opaque(t->on_bg), CENTER, c.w - 10, t->name);
    }
}

// One setting: what it is, and its button. True when that's pressed.
static bool option(int id, R r, int i, int on, const char *name, const char *about, const char *value) {
    const Theme *t = ui_theme();
    card(r, t->card, false);
    R in = {r.x + 12, r.y + 5, r.w - 21, r.h - 11};
    const R b = cut_right(&in, fminf(150, in.w * 0.42f), 8);
    const u32 ink = opaque(ink_on(t, t->card));
    text(in.x, in.y + in.h * 0.3f, 15, ink, LEFT, in.w, name);
    text(in.x, in.y + in.h * 0.74f, 9.5f, ink, LEFT, in.w, about);
    return button(id, b, hue(i), on, value);
}

static void old_layout(void) { phone_set(false); }

static void options(R r) {
    header(&r, "OPTIONS");
    R left = r;
    if (g_phone.wide) left = cut_left(&r, r.w * 0.42f, 18);
    themes(g_phone.wide ? section(&left, left.h - 24, "THEME") : section(&r, fminf(156, r.h * 0.3f), "THEME"));
    const int n = OPTION_COUNT - 1 + 2;
    const float gap = 6, h = fminf(60, (r.h - gap * (n - 1)) / n);
    for (int o = OPT_CLICK; o < OPTION_COUNT; o++) {
        const int on = o == OPT_CLICK ? g_app.opt.click != CLICK_OFF : o == OPT_COUNT_IN ? g_app.opt.count_in : ACT;
        if (option(ID(o), cut_top(&r, h, gap), o, on, option_name(o), option_about(o), option_value(o))) option_step(o, 1);
    }
    if (option(ID(0), cut_top(&r, h, gap), 5, ACT, "LAYOUT", "THE PHONE'S PAGES, OR THE 3DS'S TWO SCREENS", "PHONE"))
        ask("SWITCH TO THE 3DS'S TWO SCREENS?", "SWITCH", old_layout);
    if (option(ID(0), cut_top(&r, h, gap), 6, phone_awake(), "KEEP SCREEN ON", "IT NEVER DIMS WHILE YOU'RE IN HERE", phone_awake() ? "ON" : "OFF"))
        phone_set_awake(!phone_awake());
}

// ---------------------------------------------------------------- about

static void release_notes(R r) {
    if (r.w > 570) { r.x += (r.w - 570) / 2; r.w = 570; }
    if (r.h > 510) { r.y += (r.h - 510) / 2; r.h = 510; }
    const Theme *t = ui_theme();
    const Release *release = release_current();
    int i = g_app.release_page, total = release_count();
    header(&r, "WHAT'S NEW");
    R buttons = cut_bottom(&r, fminf(54, r.h * .20f), 12);
    card(r, t->card, false);
    const u32 ink = opaque(ink_on(t, t->card));
    const float cx = r.x + r.w / 2, pad = fminf(14, r.h * .05f);
    r = inset(r, pad);
    R bar = cut_top(&r, fminf(42, r.h * .21f), pad);
    uint32_t face = hue(i % 5);
    flat(bar, face, t->ink);
    const u32 on = opaque(ink_on(t, face));
    textf(bar.x + 12, bar.y + bar.h / 2, 16, on, LEFT, bar.w - 100, "v%s", release_label());
    textf(bar.x + bar.w - 12, bar.y + bar.h / 2, 14, on, RIGHT, 72, "%d / %d", i + 1, total);
    R title = cut_top(&r, fminf(48, r.h * .21f), pad);
    text(cx, title.y + title.h / 2, fminf(26, title.h * .85f), ink, CENTER, title.w - 12, release->title);
    int n = 0;
    while (n < 4 && release->notes[n]) n++;
    float step = fminf(46, r.h / n);
    for (int j = 0; j < n; j++) {
        float cy = r.y + r.h / 2 + (j - (n - 1) * .5f) * step;
        sh_circle(r.x + 10, cy, 6, opaque(t->ink));
        sh_circle(r.x + 10, cy, 4, opaque(hue(j + 1)));
        text(r.x + 25, cy, fminf(17, step * .7f), ink, LEFT, r.w - 32, release->notes[j]);
    }
    if (button(ID(0), col(buttons, 2, 0, GAP), hue(3), i + 1 < total ? ACT : OFF, "PREVIOUS VERSION")) release_step(1);
    if (button(ID(1), col(buttons, 2, 1, GAP), hue(1), i > 0 ? ACT : OFF, "NEXT VERSION")) release_step(-1);
}

static void about(R r) {
    const Theme *t = ui_theme();
    header(&r, "ABOUT");
    R c = g_phone.wide ? r : cut_top(&r, fminf(r.h, 400), 0);
    card(c, t->card, false);
    c = inset(c, 14);
    const R web = cut_bottom(&c, fminf(52, c.h * .22f), 10);
    if (button(ID(0), web, hue(1), ACT, "OPEN THE WEBSITE")) platform_open_url("https://" APP_WEBSITE);
    const u32 ink = opaque(ink_on(t, t->card));
    R name = cut_top(&c, fminf(42, c.h * .16f), 4);
    text(name.x + name.w / 2, name.y + name.h / 2, fminf(24, name.h * .85f), ink, CENTER, name.w, "VIBE MACHINE");
    char label[64];
    snprintf(label, sizeof(label), "%s    WHAT'S NEW  >", app_version());
    if (button(ID(1), cut_top(&c, fminf(48, c.h * .25f), 6), hue(2), ACT, label)) home_open(HOME_RELEASES);
    static const struct {
        float size;
        const char *s;
    } kLine[] = {
        {15, "A POCKET SYNTH AND GROOVEBOX, FREE AND OPEN SOURCE"},
        {13, APP_WEBSITE},    {11, "NEW VERSIONS, THE GUIDE AND BUG REPORTS ARE ALL THERE"},
        {11, "SYNTH ENGINE: AMY (MIT LICENCE)"}, {11, "LETTERING: FREDOKA (SIL OPEN FONT LICENCE)"},
    };
    const int n = (int)(sizeof(kLine) / sizeof(kLine[0]));
    for (int i = 0; i < n; i++)
        text(c.x + c.w / 2, c.y + c.h * (i + 0.5f) / n, fminf(kLine[i].size, c.h / n * .85f), ink, CENTER, c.w, kLine[i].s);
}

void page_home(R r, float w, float h) {
    if (g_app.home == HOME_MENU) {
        menu(r, w, h);
        return;
    }
    if (g_phone.wide) r = inset(r, 2);
    switch (g_app.home) {
        case HOME_RELEASES: release_notes(r); break;
        case HOME_MIXES: mixes(r); break;
        case HOME_OPTIONS: options(r); break;
        default: about(r); break;
    }
}
