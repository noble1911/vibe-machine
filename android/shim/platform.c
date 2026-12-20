// platform.c -- the Android app around Vibe Machine's main(): the
// NativeActivity's lifecycle, the screens' layout, touch, the on-screen
// pad, gamepads and keyboards (as the 3DS's hid), and the files.
//
// main.c's main() (built as vm_main) runs as it does on the 3DS, on the
// NativeActivity's own thread; aptMainLoop() pumps Android's events each
// frame, waits while the app is in the background, and says stop when
// Android closes the app.
//
// Portrait layout: both screens across the phone's full width, stacked
// low where thumbs reach, then one strip of buttons: L, R, OCT- OCT+,
// <SND SND>, SELECT, START. Landscape: the screens side by side, the
// buttons in a column at each edge. The bottom screen's own keys stand in for the
// D-pad and A/B/X/Y (gamepads and keyboards still have them). Phones have
// multi-touch, so a button can be held while the stylus (the finger on the
// bottom screen) plays.
//
// That's the 3DS's interface. The phone's own (android/phone) is the one
// the app starts with: while it's on, touches go to it and none of the above
// is drawn.

#include <3ds.h>
#include <citro2d.h>

#include <android/asset_manager.h>
#include <android/log.h>
#include <android/window.h>
#include <android_native_app_glue.h>
#include <errno.h>
#include <math.h>
#include <pthread.h>
#include <stdio.h>
#include "radio.h"
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include "phone.h"
#include "shapes.h"
#include "ui.h"
#include "ui_style.h"
#include "vm_android.h"

#define LOG(...) __android_log_print(ANDROID_LOG_INFO, "VibeMachine", __VA_ARGS__)

int vm_main(void);  // main.c's main()

static struct android_app *s_app;
static bool s_paused, s_save_req;
static char s_romfs[512];

// ------------------------------------------------------------------ files

const char *vm_romfs_path(const char *name) {
    static char path[600];
    snprintf(path, sizeof(path), "%s/%s", s_romfs, name);
    return path;
}

// The APK's assets (the 3DS romfs) as files: fopen can't read inside the
// APK. Copied once per app version (an asset whose size changed is copied
// again).
static void unpack_asset(const char *name) {
    AAsset *a = AAssetManager_open(s_app->activity->assetManager, name, AASSET_MODE_STREAMING);
    if (!a) {
        LOG("asset %s missing", name);
        return;
    }
    const off_t size = AAsset_getLength(a);
    const char *path = vm_romfs_path(name);
    struct stat st;
    if (stat(path, &st) == 0 && st.st_size == size) {
        AAsset_close(a);
        return;
    }
    char tmp[620];
    snprintf(tmp, sizeof(tmp), "%s.part", path);
    FILE *f = fopen(tmp, "wb");
    if (f) {
        char buf[65536];
        int n;
        while ((n = AAsset_read(a, buf, sizeof(buf))) > 0) fwrite(buf, 1, (size_t)n, f);
        fclose(f);
        rename(tmp, path);
    }
    AAsset_close(a);
}

static void setup_files(void) {
    ANativeActivity *act = s_app->activity;
    snprintf(s_romfs, sizeof(s_romfs), "%s/romfs", act->internalDataPath);
    mkdir(act->internalDataPath, 0700);
    mkdir(s_romfs, 0700);
    unpack_asset("drums.bin");
    unpack_asset("radio.txt");
    unpack_asset("font.ttf");
    // Songs, saves and WAVs: in the app's folder on shared storage
    // (Android/data/<app>/files), which a computer can reach over USB.
    // Without it (no shared storage), in the app's private folder.
    const char *home = act->externalDataPath ? act->externalDataPath : act->internalDataPath;
    mkdir(home, 0700);
    if (chdir(home) != 0) LOG("chdir %s: %s", home, strerror(errno));
    LOG("files in %s", home);
}

// ----------------------------------------------------------------- layout

// Sizes in units of the phone's short side / 400 (in portrait, the top
// screen's pixels).
#define STRIP_H 46.0f
#define GAP 5.0f
#define COL_W 64.0f  // landscape: each column of buttons

static VmScreenRect s_top, s_bot;
static float s_u;
static int s_w, s_h;

// ------------------------------------------------------------- the strip

// The buttons the touchscreen can't stand in for: L and R (chords, drums
// and their modifiers), the circle pad's octave and sound steps, SELECT and
// START. (The eight note buttons are the bottom screen's own keys.)
typedef struct {
    u32 key;
    const char *label;
} StripButton;

static const StripButton s_strip[] = {
    {KEY_L, "L"},
    {KEY_R, "R"},
    {KEY_CPAD_DOWN, "OCT-"},
    {KEY_CPAD_UP, "OCT+"},
    {KEY_CPAD_LEFT, "<SND"},
    {KEY_CPAD_RIGHT, "SND>"},
    {KEY_SELECT, "SELECT"},
    {KEY_START, "START"},
};
#define STRIP_N (int)(sizeof(s_strip) / sizeof(s_strip[0]))
#define STRIP_MARGIN 4.0f
#define STRIP_SPACE 4.0f

// Each button's face, and the area a finger on it counts in: the areas
// tile the strip (or each column), so there are no dead gaps.
typedef struct {
    float x, y, w, h;
    float hx0, hy0, hx1, hy1;
} StripBox;
static StripBox s_box[STRIP_N];

// Landscape: L's column on the left, R's on the right, top to bottom.
static const int s_left_col[4] = {0, 3, 2, 6};   // L, OCT+, OCT-, SELECT
static const int s_right_col[4] = {1, 4, 5, 7};  // R, <SND, SND>, START

static void column(const int *idx, float x, float w, float y0, float h, float hx0, float hx1) {
    const float sp = STRIP_SPACE * s_u, shadow = 4.0f * s_u;
    const float bh = (h - 3 * sp) / 4;
    for (int k = 0; k < 4; k++) {
        StripBox *b = &s_box[idx[k]];
        b->x = x;
        b->y = y0 + k * (bh + sp);
        b->w = w - shadow;
        b->h = bh - shadow;
        b->hx0 = hx0;
        b->hx1 = hx1;
        b->hy0 = k == 0 ? 0.0f : b->y - sp / 2;
        b->hy1 = k == 3 ? (float)s_h : b->y + bh + sp / 2;
    }
}

// Portrait: both screens across the phone's full width (the bottom one,
// which you play, gets the bigger scale), stacked at the bottom where
// thumbs reach, with the button strip under them. Room left over goes
// above the top screen. A phone too short for that shrinks the top screen
// first.
static void layout_portrait(void) {
    const float top_m = s_h * 0.03f, bot_m = s_h * 0.025f;  // camera cutout; gesture bar
    const float avail = s_h - top_m - bot_m;
    const float u = s_u, gap = GAP * u;
    // Spare height (a tall phone) makes the strip's buttons taller, up to 1.5x.
    const float spare = avail - 240.0f * (s_w / 400.0f) - 240.0f * (s_w / 320.0f) - 2 * gap;
    const float strip_h = fminf(fmaxf(spare * 0.4f, STRIP_H * u), STRIP_H * 1.5f * u);
    float sb = s_w / 320.0f, st = s_w / 400.0f;
    const float rest = avail - 240.0f * sb - 2 * gap - strip_h;  // room for the top screen
    if (240.0f * st > rest) st = fmaxf(rest / 240.0f, st * 0.5f);
    const float need = 240.0f * st + 240.0f * sb + 2 * gap + strip_h;
    if (need > avail) {  // still too tall (a wide window): everything smaller
        const float k = avail / need;
        sb *= k;
        st *= k;
    }
    const float strip_y = s_h - bot_m - strip_h;
    s_bot = (VmScreenRect){(s_w - 320.0f * sb) * 0.5f, strip_y - gap - 240.0f * sb, sb};
    s_top = (VmScreenRect){(s_w - 400.0f * st) * 0.5f, s_bot.y - gap - 240.0f * st, st};

    const float m = STRIP_MARGIN * u, sp = STRIP_SPACE * u;
    const float bw = (s_w - 2 * m - (STRIP_N - 1) * sp) / STRIP_N;
    for (int i = 0; i < STRIP_N; i++) {
        StripBox *b = &s_box[i];
        b->x = m + i * (bw + sp);
        b->y = strip_y;
        b->w = bw;
        b->h = strip_h - 4.0f * u;  // (room for the hard shadow)
        b->hx0 = i == 0 ? 0.0f : b->x - sp / 2;
        b->hx1 = i == STRIP_N - 1 ? (float)s_w : b->x + bw + sp / 2;
        b->hy0 = strip_y - 6.0f * u;
        b->hy1 = (float)s_h;
    }
}

// Landscape: a column of buttons at each edge (L's side, R's side), and
// between them the top screen and then the bottom one, side by side. The
// bottom screen, the one you play, gets the height; the top one gets at
// least half its scale, and whatever width is left.
static void layout_landscape(void) {
    const float u = s_u, gap = GAP * u;
    const float side_m = s_w * 0.01f, top_m = s_h * 0.03f, bot_m = s_h * 0.045f;  // (gesture bar)
    const float col_w = COL_W * u;
    const float avail_h = s_h - top_m - bot_m;
    const float avail_w = s_w - 2 * side_m - 2 * col_w - 3 * gap;
    const float sb = fminf(avail_h / 240.0f, avail_w / (320.0f + 400.0f * 0.5f));
    const float st = fminf(avail_h / 240.0f, (avail_w - 320.0f * sb) / 400.0f);
    const float spare = avail_w - 320.0f * sb - 400.0f * st;
    const float x0 = side_m + col_w + gap + spare * 0.5f;
    s_top = (VmScreenRect){x0, top_m + (avail_h - 240.0f * st) * 0.5f, st};
    s_bot = (VmScreenRect){x0 + 400.0f * st + gap, top_m + (avail_h - 240.0f * sb) * 0.5f, sb};
    column(s_left_col, side_m, col_w, top_m, avail_h, 0.0f, side_m + col_w + gap / 2);
    column(s_right_col, s_w - side_m - col_w, col_w, top_m, avail_h, s_w - side_m - col_w - gap / 2, (float)s_w);
}

static void layout(void) {
    gfx_android_size(&s_w, &s_h);
    if (s_w <= 0 || s_h <= 0) return;
    s_u = (s_w < s_h ? s_w : s_h) / 400.0f;
    if (s_w > s_h) layout_landscape();
    else layout_portrait();
    gfx_android_set_screens(s_top, s_bot);
}

static void strip_button_box(int i, float *x, float *y, float *w, float *h) {
    *x = s_box[i].x;
    *y = s_box[i].y;
    *w = s_box[i].w;
    *h = s_box[i].h;
}

// The button whose area a finger is in (0: none).
static u32 strip_key_at(float x, float y) {
    for (int i = 0; i < STRIP_N; i++) {
        const StripBox *b = &s_box[i];
        if (x >= b->hx0 && x < b->hx1 && y >= b->hy0 && y < b->hy1) return s_strip[i].key;
    }
    return 0;
}

static bool in_strip(float x, float y) { return strip_key_at(x, y) != 0; }

// ----------------------------------------------------------------- input

enum { ROLE_NONE, ROLE_STYLUS, ROLE_STRIP, ROLE_KEY };
#define MAX_POINTERS 10
typedef struct {
    int32_t id;
    float x, y;
    int role;
    bool seen;  // a frame has read it
    bool gone;  // lifted before any frame read it: kept for one frame, so a quick tap still counts
} Pointer;
static Pointer s_ptr[MAX_POINTERS];
static int s_nptr;

static u32 s_key_bits;         // gamepad / keyboard buttons
static float s_stick_x, s_stick_y;  // gamepad left stick (-1..1, y up)
static u32 s_hat_bits;

static u32 s_held, s_down, s_up, s_repeat, s_prev;
static u32 s_rep_delay = 18, s_rep_interval = 5, s_rep_count;
static touchPosition s_touch;
static circlePosition s_circle;

static bool in_bottom(float x, float y) {
    return x >= s_bot.x && x < s_bot.x + 320.0f * s_bot.s && y >= s_bot.y && y < s_bot.y + 240.0f * s_bot.s;
}

// A phone pixel as a bottom-screen one, held to the screen's edges.
static void to_bottom(float x, float y, int *bx, int *by) {
    const float tx = (x - s_bot.x) / s_bot.s, ty = (y - s_bot.y) / s_bot.s;
    *bx = (int)(tx < 0 ? 0 : tx > 319 ? 319 : tx);
    *by = (int)(ty < 0 ? 0 : ty > 239 ? 239 : ty);
}

// The bottom screen's note keys are the one place every finger counts: the
// 3DS's touchscreen reads one point, but its eight note buttons each hold
// their own note. So a finger on a key is that key's button (main.c's
// kKeyButtons, in the same order), and the stylus stays free for the rest.
static const u32 s_note_buttons[MUSIC_KEYS] = {
    KEY_DLEFT, KEY_DDOWN, KEY_DRIGHT, KEY_DUP, KEY_Y, KEY_B, KEY_A, KEY_X,
};

static u32 note_button_at(float x, float y) {  // 0: not on a key
    if (g_app.page == PAGE_HOME) return 0;  // (no keys there)
    int bx, by;
    to_bottom(x, y, &bx, &by);
    const int k = ui_hit_key(bx, by);
    return k >= 0 ? s_note_buttons[k] : 0;
}

static int role_for(float x, float y) {
    if (in_bottom(x, y)) {
        if (note_button_at(x, y)) return ROLE_KEY;
        for (int i = 0; i < s_nptr; i++)
            if (s_ptr[i].role == ROLE_STYLUS && !s_ptr[i].gone) return ROLE_NONE;  // one stylus, like the 3DS's screen
        return ROLE_STYLUS;
    }
    if (in_strip(x, y)) return ROLE_STRIP;
    return ROLE_NONE;  // (the top screen, the margins)
}

// A way back to the phone UI, in the top screen's corner.
static bool on_phone_chip(float x, float y) {
    return x >= s_top.x && x < s_top.x + 110 * s_u && y >= s_top.y + 78 * s_top.s && y < s_top.y + 78 * s_top.s + 44 * s_u;
}

static void pointer_remove(int i) { s_ptr[i] = s_ptr[--s_nptr]; }

static void pointer_down(int32_t id, float x, float y) {
    if (s_nptr >= MAX_POINTERS) return;
    // First, on its own: role_for() looks through the fingers already down. In
    // the same expression as s_nptr++ it could see the new slot too, with the
    // last tap still in it, and so ignored every other tap.
    const int role = role_for(x, y);
    s_ptr[s_nptr++] = (Pointer){id, x, y, role, false, false};
}

static void pointer_up_at(int i) {
    if (s_ptr[i].seen) pointer_remove(i);
    else s_ptr[i].gone = true;
}

static void pointer_up(int32_t id) {
    for (int i = 0; i < s_nptr; i++)
        if (s_ptr[i].id == id && !s_ptr[i].gone) {
            pointer_up_at(i);
            return;
        }
}

static void all_up(void) {
    for (int i = s_nptr - 1; i >= 0; i--)
        if (!s_ptr[i].gone) pointer_up_at(i);
}

static void pointer_move(int32_t id, float x, float y) {
    for (int i = 0; i < s_nptr; i++)
        if (s_ptr[i].id == id && !s_ptr[i].gone) {
            s_ptr[i].x = x;
            s_ptr[i].y = y;
        }
}

// Where a touch goes: the phone UI, or the 3DS's screens and buttons.
static void finger_down(int32_t id, float x, float y) {
    if (phone_on()) touch_down(id, x, y);
    else if (on_phone_chip(x, y)) phone_set(true);
    else pointer_down(id, x, y);
}
static void finger_move(int32_t id, float x, float y) { phone_on() ? touch_move(id, x, y) : pointer_move(id, x, y); }
static void finger_up(int32_t id) {
    touch_up(id);  // (both: it may have gone down on the other one)
    pointer_up(id);
}
static void fingers_all_up(void) {
    touch_all_up();
    all_up();
}

static u32 map_keycode(int32_t code) {
    switch (code) {
    case AKEYCODE_BUTTON_A: case AKEYCODE_X: return KEY_A;
    case AKEYCODE_BUTTON_B: case AKEYCODE_Z: case AKEYCODE_BACK: return KEY_B;
    case AKEYCODE_BUTTON_X: case AKEYCODE_S: return KEY_X;
    case AKEYCODE_BUTTON_Y: case AKEYCODE_A: return KEY_Y;
    case AKEYCODE_BUTTON_L1: case AKEYCODE_Q: return KEY_L;
    case AKEYCODE_BUTTON_R1: case AKEYCODE_W: return KEY_R;
    case AKEYCODE_BUTTON_L2: return KEY_ZL;
    case AKEYCODE_BUTTON_R2: return KEY_ZR;
    case AKEYCODE_BUTTON_START: case AKEYCODE_ENTER: return KEY_START;
    case AKEYCODE_BUTTON_SELECT: case AKEYCODE_SHIFT_RIGHT: case AKEYCODE_DEL: return KEY_SELECT;
    case AKEYCODE_DPAD_UP: return KEY_DUP;
    case AKEYCODE_DPAD_DOWN: return KEY_DDOWN;
    case AKEYCODE_DPAD_LEFT: return KEY_DLEFT;
    case AKEYCODE_DPAD_RIGHT: return KEY_DRIGHT;
    case AKEYCODE_I: return KEY_CPAD_UP;
    case AKEYCODE_K: return KEY_CPAD_DOWN;
    case AKEYCODE_J: return KEY_CPAD_LEFT;
    case AKEYCODE_L: return KEY_CPAD_RIGHT;
    default: return 0;
    }
}

static int32_t on_input(struct android_app *app, AInputEvent *ev) {
    (void)app;
    const int32_t type = AInputEvent_getType(ev);
    if (type == AINPUT_EVENT_TYPE_KEY) {
        const int32_t act = AKeyEvent_getAction(ev);
        if (AKeyEvent_getKeyCode(ev) == AKEYCODE_BACK && phone_on()) {
            static bool ours;
            if (act == AKEY_EVENT_ACTION_DOWN) ours = phone_back();
            return ours;  // (not ours: Android leaves the app)
        }
        const u32 k = map_keycode(AKeyEvent_getKeyCode(ev));
        if (!k) return 0;  // (volume and the rest: the system's)
        if (act == AKEY_EVENT_ACTION_DOWN) s_key_bits |= k;
        else if (act == AKEY_EVENT_ACTION_UP) s_key_bits &= ~k;
        return 1;
    }
    if (type != AINPUT_EVENT_TYPE_MOTION) return 0;
    const int32_t src = AInputEvent_getSource(ev);
    if ((src & AINPUT_SOURCE_JOYSTICK) == AINPUT_SOURCE_JOYSTICK) {
        s_stick_x = AMotionEvent_getAxisValue(ev, AMOTION_EVENT_AXIS_X, 0);
        s_stick_y = -AMotionEvent_getAxisValue(ev, AMOTION_EVENT_AXIS_Y, 0);
        const float hx = AMotionEvent_getAxisValue(ev, AMOTION_EVENT_AXIS_HAT_X, 0);
        const float hy = AMotionEvent_getAxisValue(ev, AMOTION_EVENT_AXIS_HAT_Y, 0);
        s_hat_bits = (hx < -0.5f ? KEY_DLEFT : 0) | (hx > 0.5f ? KEY_DRIGHT : 0) | (hy < -0.5f ? KEY_DUP : 0) |
                     (hy > 0.5f ? KEY_DDOWN : 0);
        return 1;
    }
    const int32_t action = AMotionEvent_getAction(ev);
    const int32_t masked = action & AMOTION_EVENT_ACTION_MASK;
    {  // The "not responding" report, if it's up: a tap hides it.
        const char *const *lines;
        if (anr_report_lines(&lines) > 0) {
            if (masked == AMOTION_EVENT_ACTION_DOWN) anr_report_dismiss();
            return 1;
        }
    }
    const size_t idx = (size_t)((action & AMOTION_EVENT_ACTION_POINTER_INDEX_MASK) >> AMOTION_EVENT_ACTION_POINTER_INDEX_SHIFT);
    switch (masked) {
    case AMOTION_EVENT_ACTION_DOWN:
        fingers_all_up();  // (a fresh gesture: nothing else is down)
        // fall through
    case AMOTION_EVENT_ACTION_POINTER_DOWN:
        finger_down(AMotionEvent_getPointerId(ev, idx), AMotionEvent_getX(ev, idx), AMotionEvent_getY(ev, idx));
        break;
    case AMOTION_EVENT_ACTION_MOVE:
        for (size_t i = 0; i < AMotionEvent_getPointerCount(ev); i++)
            finger_move(AMotionEvent_getPointerId(ev, i), AMotionEvent_getX(ev, i), AMotionEvent_getY(ev, i));
        break;
    case AMOTION_EVENT_ACTION_POINTER_UP:
        finger_up(AMotionEvent_getPointerId(ev, idx));
        break;
    case AMOTION_EVENT_ACTION_UP:
    case AMOTION_EVENT_ACTION_CANCEL:
        fingers_all_up();
        break;
    }
    return 1;
}

static u32 cpad_bits(float dx, float dy) {  // 3DS units (+-156): the keys libctru derives
    u32 k = 0;
    if (dx > 41) k |= KEY_CPAD_RIGHT;
    if (dx < -41) k |= KEY_CPAD_LEFT;
    if (dy > 41) k |= KEY_CPAD_UP;
    if (dy < -41) k |= KEY_CPAD_DOWN;
    return k;
}

void hidScanInput(void) {
    u32 held = s_key_bits | s_hat_bits;
    float cdx = s_stick_x * 156.0f, cdy = s_stick_y * 156.0f;
    bool touching = false;
    u32 again = 0;  // keys struck again while still down
    for (int i = 0; i < s_nptr; i++) {
        Pointer *p = &s_ptr[i];
        if (p->role == ROLE_KEY) {  // (slides from key to key; off them, silent)
            const u32 b = note_button_at(p->x, p->y);
            if (!p->seen && (s_prev & b)) {
                again |= b;  // let the key up for this frame; this finger presses it on the next
                continue;
            }
            held |= b;
        }
        p->seen = true;
        if (p->role == ROLE_STYLUS) {
            touching = true;
            int bx, by;
            to_bottom(p->x, p->y, &bx, &by);
            s_touch.px = (u16)bx;
            s_touch.py = (u16)by;
        } else if (p->role == ROLE_STRIP) {
            held |= strip_key_at(p->x, p->y);
        }
    }
    for (int i = s_nptr - 1; i >= 0; i--)  // taps lifted before this frame: counted once, now gone
        if (s_ptr[i].gone && s_ptr[i].seen) pointer_remove(i);
    held &= ~again;
    // The strip's circle-pad buttons push the circle pad all the way, so
    // SELECT + <SND / SND> bends the pitch as on the 3DS.
    if (held & KEY_CPAD_LEFT) cdx = -156.0f;
    if (held & KEY_CPAD_RIGHT) cdx = 156.0f;
    if (held & KEY_CPAD_UP) cdy = 156.0f;
    if (held & KEY_CPAD_DOWN) cdy = -156.0f;
    if (touching) held |= KEY_TOUCH;
    else s_touch.px = s_touch.py = 0;
    s_circle.dx = (s16)cdx;
    s_circle.dy = (s16)cdy;
    held |= cpad_bits(cdx, cdy);

    s_down = held & ~s_prev;
    s_up = s_prev & ~held;
    // libctru's key repeat: a new press repeats at once, then after
    // `delay` frames every `interval` frames while the keys stay held.
    if (s_down) {
        s_repeat = s_down;
        s_rep_count = s_rep_delay;
    } else if (held && held == s_prev) {
        s_repeat = 0;
        if (s_rep_count > 0 && --s_rep_count == 0) {
            s_repeat = held;
            s_rep_count = s_rep_interval;
        }
    } else {
        s_repeat = 0;
        s_rep_count = s_rep_delay;
    }
    s_prev = s_held = held;
}

u32 hidKeysDown(void) { return s_down; }
u32 hidKeysHeld(void) { return s_held; }
u32 hidKeysUp(void) { return s_up; }
u32 hidKeysDownRepeat(void) { return s_repeat; }
void hidTouchRead(touchPosition *tp) { *tp = s_touch; }
void hidCircleRead(circlePosition *cp) { *cp = s_circle; }
void hidSetRepeatParameters(u32 delay, u32 interval) {
    s_rep_delay = delay;
    s_rep_interval = interval;
}

// -------------------------------------------------------- drawing the strip

// The phone's screen around the 3DS's: the theme's bottom-screen colour,
// darkened (gfx_gles.c clears to it every frame).
u32 platform_background(void) { return rgba(rgb_lerp(ui_theme()->bg_b, 0x000000, 0.6f), 0xFF); }

void platform_draw_overlay(void) {
    gfx_android_begin_overlay();
    const Theme *t = ui_theme();
    const float u = s_u, ts = 12.0f * u / 30.0f;  // labels 12 units tall
    const u32 ink = rgba(t->ink, 0xFF);
    if (!phone_on()) {
        const float x = s_top.x + 6 * u, y = s_top.y + 78 * s_top.s + 8 * u;
        sh_card(x, y, 96 * u, 28 * u, rgba(t->pal[0], 0xFF), ink, 3.0f * u);
        ui_text(x + 48 * u, y + 14 * u - 13.0f * ts, ts, rgba(ink_on(t, t->pal[0]), 0xFF), C2D_AlignCenter, "PHONE UI");
    }
    for (int i = 0; i < STRIP_N && !phone_on(); i++) {
        float x, y, w, h;
        strip_button_box(i, &x, &y, &w, &h);
        const bool on = (s_held & s_strip[i].key) != 0;
        // Pairs share a colour: L R, OCT, SND, SELECT START.
        const uint32_t face = t->pal[(i / 2) % THEME_PALETTE];
        const float d = on ? 3.0f * u : 0.0f;  // a pressed sticker sinks onto its shadow
        sh_card(x + d, y + d, w, h, rgba(on ? rgb_lerp(face, 0xFFFFFF, 0.35f) : face, 0xFF), ink, on ? 0.0f : 3.0f * u);
        ui_text(x + w / 2 + d, y + h / 2 + d - 13.0f * ts, ts, rgba(ink_on(t, face), 0xFF), C2D_AlignCenter, "%s",
                s_strip[i].label);
    }
    // Over everything: the last "not responding" report, once.
    const char *const *lines;
    const int n = anr_report_lines(&lines);
    if (n > 0) {
        int W, H;
        gfx_android_size(&W, &H);
        float widest = 1.0f;
        for (int i = 0; i < n; i++) {
            const float w = gfx_android_text_width(lines[i], 1.0f);
            if (w > widest) widest = w;
        }
        float s = 0.96f * (float)W / widest;
        if (s > ts) s = ts;
        const float line = 32.0f * s, y0 = 0.06f * (float)H;
        C2D_DrawRectSolid(0, 0, 0, (float)W, (float)H, rgba(t->bg_b, 0xFF));
        for (int i = 0; i < n; i++)
            ui_text(0.02f * (float)W, y0 + i * line, s, rgba(i == 0 ? t->pal[0] : ink_on(t, t->bg_b), 0xFF), 0, "%s", lines[i]);
    }
}

// ------------------------------------------------- sizes, for the phone UI

// A dp is 1/160 inch by the system's density; a phone whose short side would
// come out under 360 of them gets smaller ones, so the layout always has
// its minimum.
float platform_dp(void) {
    const int d = AConfiguration_getDensity(s_app->config);
    float dp = d > 0 && d < 2000 ? d / 160.0f : 2.0f;
    const float side = (float)(s_w < s_h ? s_w : s_h);
    if (side > 0 && side / dp < 360.0f) dp = side / 360.0f;
    return dp > 0.1f ? dp : 1.0f;
}

ANativeActivity *platform_activity(void) { return s_app ? s_app->activity : NULL; }

static bool s_awake, s_on_stage;
static void awake_apply(void) {
    ANativeActivity *act = platform_activity();
    const bool on = s_awake || s_on_stage;
    if (act) ANativeActivity_setWindowFlags(act, on ? AWINDOW_FLAG_KEEP_SCREEN_ON : 0, on ? 0 : AWINDOW_FLAG_KEEP_SCREEN_ON);
}
void platform_awake(bool on) {
    s_awake = on;
    awake_apply();
}

void platform_open_url(const char *url) {
    ANativeActivity *act = platform_activity();
    JNIEnv *env = NULL;
    if (!act || (*act->vm)->AttachCurrentThread(act->vm, &env, NULL) != JNI_OK) return;
    if ((*env)->PushLocalFrame(env, 16) == 0) {
        // startActivity(new Intent(Intent.ACTION_VIEW, Uri.parse(url)))
        const jclass uri = (*env)->FindClass(env, "android/net/Uri"), intent = (*env)->FindClass(env, "android/content/Intent");
        const jobject at = (*env)->CallStaticObjectMethod(
            env, uri, (*env)->GetStaticMethodID(env, uri, "parse", "(Ljava/lang/String;)Landroid/net/Uri;"), (*env)->NewStringUTF(env, url));
        const jobject view = (*env)->NewObject(env, intent, (*env)->GetMethodID(env, intent, "<init>", "(Ljava/lang/String;Landroid/net/Uri;)V"),
                                               (*env)->NewStringUTF(env, "android.intent.action.VIEW"), at);
        (*env)->CallVoidMethod(env, act->clazz, (*env)->GetMethodID(env, (*env)->GetObjectClass(env, act->clazz), "startActivity",
                                                                    "(Landroid/content/Intent;)V"), view);
        if ((*env)->ExceptionCheck(env)) (*env)->ExceptionClear(env);  // (no browser)
        (*env)->PopLocalFrame(env, NULL);
    }
    (*act->vm)->DetachCurrentThread(act->vm);
}

void platform_stage(bool on) {
    ANativeActivity *act = platform_activity();
    JNIEnv *env = NULL;
    if (!act) return;
    s_on_stage = on;
    awake_apply();
    if ((*act->vm)->AttachCurrentThread(act->vm, &env, NULL) != JNI_OK) return;
    if ((*env)->PushLocalFrame(env, 4) == 0) {
        jmethodID set = (*env)->GetMethodID(env, (*env)->GetObjectClass(env, act->clazz), "setRequestedOrientation", "(I)V");
        if (set) (*env)->CallVoidMethod(env, act->clazz, set, on ? 11 : 13);  // userLandscape : fullUser
        if ((*env)->ExceptionCheck(env)) (*env)->ExceptionClear(env);  // (then it stays as you hold it)
        (*env)->PopLocalFrame(env, NULL);
    }
    (*act->vm)->DetachCurrentThread(act->vm);
}

// What the window's edges lose to the camera's cutout and the gesture bar.
// The system says (API 28+), through Java; asked once a layout.
static int s_inset[4];  // left, top, right, bottom
static void insets_ask(void) {
    JNIEnv *env;
    JavaVM *vm = s_app->activity->vm;
    memset(s_inset, 0, sizeof(s_inset));
    if (s_app->activity->sdkVersion < 28 || (*vm)->AttachCurrentThread(vm, &env, NULL) != JNI_OK) return;
    (*env)->PushLocalFrame(env, 16);
    const jclass act = (*env)->GetObjectClass(env, s_app->activity->clazz);
    const jobject win = (*env)->CallObjectMethod(env, s_app->activity->clazz,
                                                 (*env)->GetMethodID(env, act, "getWindow", "()Landroid/view/Window;"));
    const jobject view = win ? (*env)->CallObjectMethod(env, win, (*env)->GetMethodID(env, (*env)->GetObjectClass(env, win),
                                                                                     "getDecorView", "()Landroid/view/View;"))
                             : NULL;
    const jobject in = view ? (*env)->CallObjectMethod(env, view, (*env)->GetMethodID(env, (*env)->GetObjectClass(env, view),
                                                                                     "getRootWindowInsets",
                                                                                     "()Landroid/view/WindowInsets;"))
                            : NULL;
    if (in) {
        const jclass ic = (*env)->GetObjectClass(env, in);
        const jobject cut = (*env)->CallObjectMethod(env, in, (*env)->GetMethodID(env, ic, "getDisplayCutout",
                                                                                 "()Landroid/view/DisplayCutout;"));
        static const char *const kCut[4] = {"getSafeInsetLeft", "getSafeInsetTop", "getSafeInsetRight", "getSafeInsetBottom"};
        static const char *const kSys[4] = {"getSystemWindowInsetLeft", "getSystemWindowInsetTop", "getSystemWindowInsetRight",
                                            "getSystemWindowInsetBottom"};
        for (int i = 0; i < 4; i++) {
            const int a = cut ? (*env)->CallIntMethod(env, cut, (*env)->GetMethodID(env, (*env)->GetObjectClass(env, cut), kCut[i], "()I")) : 0;
            const int b = (*env)->CallIntMethod(env, in, (*env)->GetMethodID(env, ic, kSys[i], "()I"));
            s_inset[i] = a > b ? a : b;
        }
    }
    if ((*env)->ExceptionCheck(env)) (*env)->ExceptionClear(env);
    (*env)->PopLocalFrame(env, NULL);
}

void platform_insets(int *left, int *top, int *right, int *bottom) {
    static int w, h, age;
    if (w != s_w || h != s_h) age = 0, w = s_w, h = s_h;
    if (age < 40 && age++ % 10 == 0) insets_ask();  // (a few times: the system settles after a turn)
    *left = s_inset[0];
    *top = s_inset[1];
    *right = s_inset[2];
    *bottom = s_inset[3];
}

// -------------------------------------------------------- the app's life

static void on_cmd(struct android_app *app, int32_t cmd) {
    switch (cmd) {
    case APP_CMD_INIT_WINDOW:
        if (app->window) gfx_android_attach(app->window);
        layout();
        break;
    case APP_CMD_TERM_WINDOW:
        gfx_android_detach();
        break;
    case APP_CMD_WINDOW_RESIZED:
    case APP_CMD_CONFIG_CHANGED:
        layout();
        break;
    case APP_CMD_PAUSE:
        radio_cancel();
        s_paused = true;
        s_save_req = true;
        s_nptr = 0;  // (fingers lifted while away never come back up)
        touch_all_up();
        s_key_bits = 0;
        ndsp_android_pause(true);
        break;
    case APP_CMD_RESUME:
        s_paused = false;
        ndsp_android_pause(false);
        break;
    default:
        break;
    }
}

bool vm_android_save_requested(void) {
    const bool r = s_save_req;
    s_save_req = false;
    return r;
}

bool aptMainLoop(void) {
    for (;;) {
        // Nothing to show (no window, or in the background): wait for
        // Android's next event. A save asked for still gets its frame.
        const bool idle = (!gfx_android_ready() || s_paused) && !s_save_req;
        int events;
        struct android_poll_source *src;
        const int rc = ALooper_pollOnce(idle ? -1 : 0, NULL, &events, (void **)&src);
        if (rc >= 0 && src) src->process(s_app, src);
        if (s_app->destroyRequested) return false;
        if (rc == ALOOPER_POLL_TIMEOUT && !idle) break;  // no more events: on with the frame
    }
    ndsp_android_service();
    layout();
    return true;
}

void android_main(struct android_app *app) {
    s_app = app;
    app->onAppCmd = on_cmd;
    app->onInputEvent = on_input;
    setup_files();
    anr_report_check(app->activity);
    mixes_android_init(app->activity);
    pthread_setname_np(pthread_self(), "vm-ui");  // (in the system's thread dumps; after JNI, which names it too)
    // Wait for the first window, so the first frame has somewhere to go.
    while (!gfx_android_ready() && !app->destroyRequested) {
        int events;
        struct android_poll_source *src;
        if (ALooper_pollOnce(-1, NULL, &events, (void **)&src) >= 0 && src) src->process(app, src);
    }
    if (!app->destroyRequested) vm_main();
    // main() returned (START held, or Android closed the app): everything
    // is saved. A NativeActivity's process can be reused for the next
    // launch, and main.c's statics would carry over: end the process.
    ANativeActivity_finish(app->activity);
    exit(0);
}
