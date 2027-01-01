// The guide is operated by touch so a bad layout can always be reset.
// Its diagram previews raw inputs without sending notes to the engine.
#ifdef __3DS__
#include <stdio.h>
#include <string.h>

#include "controls.h"
#include "core.h"
#include "shapes.h"
#include "ui.h"
#include "ui_bottom.h"
#include "ui_style.h"

enum { MAP, PLAY, SEQ, SAMPLE, TABS };
enum { BROWSE, LISTEN, SWAP, RESET };
enum { GRID_Y = 63, CELL_H = 43, CELL_W = 79, HELP_H = 25 };
static int s_tab, s_mode, s_focus, s_other;
static uint32_t s_held;

static const char *const kAction[CTL_COUNT] = {
    "KEY 1", "KEY 2", "KEY 3", "KEY 4", "KEY 5", "KEY 6", "KEY 7", "KEY 8",
    "CHORDS", "DRUMS", "SOUND", "PLAY", "PREV", "NEXT", "OCT -", "OCT +",
};

static const char *const kTip[CTL_COUNT][2] = {
    {"First scale note", "or drum / shot 1"}, {"Second scale note", "or drum / shot 2"},
    {"Third scale note", "or drum / shot 3"}, {"Fourth scale note", "or drum / shot 4"},
    {"Fifth scale note", "or drum / shot 5"}, {"Sixth scale note", "or drum / shot 6"},
    {"Seventh scale note", "or drum / shot 7"}, {"Eighth scale note", "or drum / shot 8"},
    {"Hold and play keys", "for chords"}, {"Hold and play keys", "for drums"},
    {"Tap for next sound", "Hold to bend pitch"}, {"Tap to play or stop", "Hold to quit"},
    {"Previous patch", "or sound"}, {"Next patch", "or sound"},
    {"Shift keys down", "one octave"}, {"Shift keys up", "one octave"},
};

// Same physical control, different jobs in the piano roll and the sampler.
static const char *const kSeqTip[CTL_COUNT][2] = {
    [CTL_CHORD] = {"Tap bar to zoom", "Tap note for velocity"},
    [CTL_DRUM] = {"Tap a roll note", "to toggle slide"},
    [CTL_PREV_PATCH] = {"Move SONG row", "one place earlier"},
    [CTL_NEXT_PATCH] = {"Move SONG row", "one place later"},
    [CTL_OCT_DOWN] = {"Repeat SONG row", "one less time"},
    [CTL_OCT_UP] = {"Repeat SONG row", "one more time"},
};

static const char *const kSampleTip[CTL_COUNT][2] = {
    [CTL_CHORD] = {"Hold and tap REC", "to open the radio"},
    [CTL_DLEFT] = {"Tune to the", "previous station"},
    [CTL_DRIGHT] = {"Tune to the", "next station"},
    [CTL_DRUM] = {"Tune to a", "random station"},
    [CTL_Y] = {"Reconnect to", "this station"},
    [CTL_B] = {"Exit radio or", "cancel stretch"},
    [CTL_A] = {"Grab audio or", "apply stretch"},
    [CTL_X] = {"Next favourite or", "preview stretch"},
};

void controls_open(void) {
    release_all();
    home_open(HOME_CONTROLS);
    s_tab = MAP;
    s_mode = BROWSE;
    s_focus = CTL_OCT_UP;
    s_held = 0;
}

static void choose(int action) {
    if (s_mode == LISTEN) {
        s_other = action;
        s_mode = s_focus == action ? BROWSE : SWAP;
    } else {
        s_focus = action;
        s_mode = LISTEN;
    }
}

void controls_press(uint32_t down, uint32_t held) {
    s_held = held;
    if (s_mode == RESET || s_mode == SWAP) return;
    int found = -1;
    for (int i = 0; i < CTL_COUNT; i++) {
        if (!(down & controls_mask(controls_button(i)))) continue;
        if (found >= 0) return;  // ambiguous diagonal or simultaneous presses
        found = i;
    }
    if (found < 0) return;
    if (s_mode == LISTEN) choose(found);
    else s_focus = found;
}

void controls_touch(int x, int y) {
    if (s_mode == RESET || s_mode == SWAP) {
        if (y < 178 || y > 224) return;
        if (x >= 168 && x < 302) {
            if (s_mode == RESET) controls_reset();
            else controls_swap(s_focus, s_other);
            controls_changed();
        } else if (x < 18 || x >= 152) return;
        s_mode = BROWSE;
        return;
    }
    if (y < 31) {
        if (x < 78) home_open(HOME_MENU);
        else if (x >= 242) s_mode = s_mode == LISTEN ? BROWSE : RESET;
        return;
    }
    if (y < GRID_Y) {
        if (s_mode == BROWSE) {
            static const int focus[TABS] = {CTL_OCT_UP, CTL_PLAY, CTL_CHORD, CTL_A};
            s_tab = x / 80;
            s_focus = focus[s_tab];
        }
        return;
    }
    if (s_tab != MAP || y >= GRID_Y + 4 * CELL_H || x < 2 || x >= 318) return;
    choose((y - GRID_Y) / CELL_H * 4 + (x - 2) / CELL_W);
}

static u32 text_on(uint32_t face) { return rgba(ink_on(ui_theme(), face), 255); }

static void chip(int x, int y, int w, int h, uint32_t face, const char *text, float scale) {
    sticker(x, y, w, h, face, false, NULL);
    ui_text(x + w / 2, y + h / 2 - 16 * scale, scale, text_on(face), C2D_AlignCenter, "%s", text);
}

static bool active(int button) {
    return controls_button(s_focus) == button || (s_held & controls_mask(button));
}

static void cluster(int x, int y, int first) {
    static const int offset[4][2] = {{-1,0},{0,1},{1,0},{0,-1}};
    static const int circle[4] = {CTL_PREV_PATCH, CTL_OCT_DOWN, CTL_NEXT_PATCH, CTL_OCT_UP};
    static const char *const face[] = {"Y", "B", "A", "X"};
    const Theme *t = ui_theme();
    const u32 ink = rgba(t->ink, 255);
    const bool pad = first == CTL_PREV_PATCH, abxy = first == CTL_Y;
    if (pad) {
        sh_circle(x, y, 31, ink);
        sh_circle(x, y, 28, rgba(rgb_lerp(t->card, t->ink, .18f), 255));
        sh_circle(x, y, 12, rgba(t->card, 255));
    } else if (!abxy) {
        sh_rect(x - 27, y - 10, 54, 20, ink);
        sh_rect(x - 10, y - 27, 20, 54, ink);
    }
    for (int i = 0; i < 4; i++) {
        const int button = pad ? circle[i] : first + i;
        const bool on = active(button);
        const int r = abxy ? 24 : 18;
        const int cx = x + offset[i][0] * r, cy = y + offset[i][1] * r;
        uint32_t fill = on ? t->pal[0] : abxy ? t->pal[1 + i] : t->card;
        if (on) {
            sh_circle(cx, cy, abxy ? 17 : 12, ink);
            sh_circle(cx, cy, abxy ? 15 : 10, rgba(t->pal[0], 255));
        }
        if (abxy) {
            sh_circle(cx, cy, 12, ink);
            sh_circle(cx, cy, 10, rgba(fill, 255));
            ui_text(cx, cy - 7, .46f, text_on(fill), C2D_AlignCenter, "%s", face[i]);
        } else {
            sh_tri(cx, cy, 5.5f, 3.14159f - i * 1.570796f, on ? text_on(fill) : pad ? ink : rgba(t->card, 255));
        }
    }
}

static void hardware_key(int x, int y, int w, int button, const char *label) {
    const Theme *t = ui_theme();
    chip(x, y, w, 20, active(button) ? t->pal[0] : t->card, label, .41f);
}

void controls_top(void) {
    const Theme *t = ui_theme();
    const u32 ink = rgba(t->ink, 255);
    const uint32_t face = rgb_lerp(t->card, t->pal[2], .22f);
    // The lower half of a 3DS, with the shoulders visible above the hinge.
    chip(112, 9, 174, 25, t->pal[1], "BUTTON GUIDE", .53f);
    sh_card(14, 42, 369, 148, rgba(face, 255), ink, 5);
    hardware_key(24, 24, 64, CTL_CHORD, "L");
    hardware_key(310, 24, 64, CTL_DRUM, "R");
    cluster(62, 83, CTL_PREV_PATCH);
    cluster(62, 152, CTL_DLEFT);
    cluster(333, 91, CTL_Y);
    hardware_key(305, 132, 57, CTL_PLAY, "START");
    hardware_key(305, 158, 57, CTL_NEXT, "SELECT");

    sh_card(111, 54, 174, 120, rgba(t->card, 255), ink, 4);
    sh_rect(113, 56, 170, 27, rgba(t->pal[0], 255));
    const char *title = kAction[s_focus];
    const char *const *tip = kTip[s_focus];
    if (s_tab == SEQ && kSeqTip[s_focus][0]) {
        title = s_focus == CTL_CHORD || s_focus == CTL_DRUM ? "SEQ" : "SONG";
        tip = kSeqTip[s_focus];
    } else if (s_tab == SAMPLE && kSampleTip[s_focus][0]) {
        title = "SAMPLE";
        tip = kSampleTip[s_focus];
    }
    ui_text(198, 60, .55f, text_on(t->pal[0]), C2D_AlignCenter, "%s", title);
    ui_text(198, 88, .74f, text_on(t->card), C2D_AlignCenter, "%s", controls_name(s_focus));
    for (int i = 0; i < 2; i++)
        ui_text(198, 121 + i * 19, .48f, text_on(t->card), C2D_AlignCenter, "%s", tip[i]);
    const char *prompt = s_mode == SWAP ? "Check both new bindings before swapping"
                       : s_mode == RESET ? "Only your button layout will change"
                       : s_mode == LISTEN ? "Press a new button or tap a second tile"
                       : s_tab == MAP ? "Press to check a button   /   Tap a tile to rebind"
                       : "D = D-pad     PAD = Circle Pad     MAP to rebind";
    chip(15, 202, 368, 28, t->card, prompt, .44f);
}

static void draw_map(void) {
    const Theme *t = ui_theme();
    for (int i = 0; i < CTL_COUNT; i++) {
        const int x = 4 + (i % 4) * CELL_W, y = GRID_Y + 2 + (i / 4) * CELL_H;
        const bool on = active(controls_button(i));
        const uint32_t face = on ? t->pal[0] : t->card;
        const uint32_t stripe = on ? t->pal[0] : t->pal[1 + i / 4];
        sh_card(x, y, 73, 37, rgba(face, 255), rgba(t->ink, 255), 3);
        sh_rect(x + 2, y + 2, 69, 15, rgba(stripe, 255));
        ui_text(x + 36, y + 3, .38f, text_on(stripe), C2D_AlignCenter, "%s", kAction[i]);
        ui_text(x + 36, y + 19, .41f, text_on(face), C2D_AlignCenter, "%s", controls_name(i));
    }
}

static void row(int index, const char *description, const char *format, int a, int b, int c) {
    const Theme *t = ui_theme();
    const int y = GRID_Y + 1 + HELP_H * index;
    char keys[64];
    snprintf(keys, sizeof(keys), format, controls_name(a), controls_name(b), controls_name(c));
    if (strlen(keys) > 26) snprintf(keys, sizeof(keys), format, controls_short(a), controls_short(b), controls_short(c));
    const uint32_t face = t->pal[1 + index % 4];
    sh_card(5, y, 307, 21, rgba(t->card, 255), rgba(t->ink, 255), 2);
    sh_rect(7, y + 2, 139, 17, rgba(face, 255));
    ui_text(76, y + 4, strlen(keys) > 21 ? .31f : .39f, text_on(face), C2D_AlignCenter, "%s", keys);
    ui_text(153, y + 4, .39f, text_on(t->card), 0, "%s", description);
}

static void draw_help(void) {
    if (s_tab == PLAY) {
        row(0, "Chords / drums", "%s / %s + keys", CTL_CHORD, CTL_DRUM, 0);
        row(1, "Play / stop, hold to quit", "%s", CTL_PLAY, 0, 0);
        row(2, "Next instrument", "Tap %s", CTL_NEXT, 0, 0);
        row(3, "Patch or sound", "%s / %s", CTL_PREV_PATCH, CTL_NEXT_PATCH, 0);
        row(4, "Bend with PREV / NEXT", "Hold %s", CTL_NEXT, 0, 0);
        row(5, "Octave down / up", "%s / %s", CTL_OCT_DOWN, CTL_OCT_UP, 0);
        row(6, "Full visualiser", "%s + %s + %s", CTL_CHORD, CTL_DRUM, CTL_NEXT);
    } else if (s_tab == SEQ) {
        row(0, "Zoom in / out", "%s + bar", CTL_CHORD, 0, 0);
        row(1, "Velocity / slide", "%s / %s + note", CTL_CHORD, CTL_DRUM, 0);
        row(2, "Dice or clear one part", "Hold %s", CTL_CHORD, 0, 0);
        row(3, "Dice or clear drums", "Hold %s", CTL_DRUM, 0, 0);
        row(4, "Undo / redo", "Hold clear / + %s", CTL_CHORD, 0, 0);
        row(5, "Move SONG row", "%s / %s", CTL_PREV_PATCH, CTL_NEXT_PATCH, 0);
        row(6, "Fewer / more repeats", "%s / %s", CTL_OCT_DOWN, CTL_OCT_UP, 0);
    } else {
        row(0, "Sampler radio", "%s + REC", CTL_CHORD, 0, 0);
        row(1, "Previous / next station", "%s / %s", CTL_DLEFT, CTL_DRIGHT, 0);
        row(2, "Random / favourite", "%s / %s", CTL_DRUM, CTL_X, 0);
        row(3, "Reconnect", "%s", CTL_Y, 0, 0);
        row(4, "Grab / exit", "%s / %s", CTL_A, CTL_B, 0);
        row(5, "Stretch preview", "%s", CTL_X, 0, 0);
        row(6, "Apply / cancel stretch", "%s / %s", CTL_A, CTL_B, 0);
    }
}

static const char *swap_warning(void) {
    if (s_focus == CTL_PLAY || s_other == CTL_PLAY) return "Hold the new PLAY button to quit.";
    if (controls_clash(CTL_CHORD, CTL_DRUM, s_focus, s_other) ||
        controls_clash(CTL_CHORD, CTL_NEXT, s_focus, s_other) ||
        controls_clash(CTL_DRUM, CTL_NEXT, s_focus, s_other))
        return "Opposite directions block visualiser.";
    if (controls_clash(CTL_NEXT, CTL_PREV_PATCH, s_focus, s_other) ||
        controls_clash(CTL_NEXT, CTL_NEXT_PATCH, s_focus, s_other))
        return "Opposite directions limit pitch bend.";
    return NULL;
}

static void confirm(void) {
    const Theme *t = ui_theme();
    const bool reset = s_mode == RESET;
    sh_card(10, 33, 297, 196, rgba(t->card, 255), rgba(t->ink, 255), 4);
    const u32 ink = text_on(t->card);
    ui_text(159, 49, .58f, ink, C2D_AlignCenter, "%s", reset ? "RESTORE DEFAULTS?" : "SWAP BUTTONS?");
    if (reset) {
        ui_text(159, 94, .46f, ink, C2D_AlignCenter, "Restore all 16 original bindings.");
        ui_text(159, 120, .43f, ink, C2D_AlignCenter, "Your songs and settings stay intact.");
    } else {
        for (int i = 0; i < 2; i++) {
            int a = i ? s_other : s_focus, b = i ? s_focus : s_other;
            chip(24, 82 + 34 * i, 88, 25, t->pal[i], kAction[a], .43f);
            ui_text(120, 88 + 34 * i, .4f, ink, 0, "%s  >  %s", controls_name(a), controls_name(b));
        }
        const char *warning = swap_warning();
        if (warning) ui_text(159, 150, .4f, ink, C2D_AlignCenter, "%s", warning);
    }
    chip(22, 180, 126, 37, t->pal[1], "CANCEL", .49f);
    chip(169, 180, 126, 37, t->pal[0], reset ? "RESET" : "SWAP", .49f);
}

void controls_bottom(void) {
    const Theme *t = ui_theme();
    if (s_mode == SWAP || s_mode == RESET) {
        confirm();
        return;
    }
    chip(5, 4, 66, 23, t->card, "< MENU", .4f);
    chip(82, 4, 154, 23, t->pal[0], "CONTROLS", .52f);
    chip(247, 4, 65, 23, t->card, s_mode == LISTEN ? "CANCEL" : "RESET", .4f);
    if (s_mode == LISTEN) {
        chip(5, 34, 307, 23, t->pal[3], "CHOOSE A NEW BUTTON", .45f);
    } else {
        static const char *const tabs[] = {"MAP", "PLAY", "SEQ", "SAMPLE"};
        for (int i = 0; i < TABS; i++)
            chip(4 + i * CELL_W, 34, 73, 23, i == s_tab ? t->pal[1] : t->card, tabs[i], .42f);
    }
    if (s_tab == MAP) draw_map();
    else draw_help();
}
#endif
