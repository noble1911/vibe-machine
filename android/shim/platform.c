// platform.c -- the Android app around Vibe Machine's main(): the
// NativeActivity's lifecycle, the screens' layout, touch, the on-screen
// pad, gamepads and keyboards (as the 3DS's hid), and the files.
//
// main.c's main() (built as vm_main) runs as it does on the 3DS, on the
// NativeActivity's own thread; aptMainLoop() pumps Android's events each
// frame, waits while the app is in the background, and says stop when
// Android closes the app.
//
// Portrait layout: the top screen across the phone's width, the bottom
// screen under it at the same scale, then the pad: L and R, the circle pad
// and the D-pad on the left, A/B/X/Y on the right, SELECT and START in the
// middle. Phones have multi-touch, so a button can be held while the
// stylus (the finger on the bottom screen) plays.

#include <3ds.h>
#include <citro2d.h>

#include <android/asset_manager.h>
#include <android/log.h>
#include <android_native_app_glue.h>
#include <errno.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include "shapes.h"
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
    // Songs, saves and WAVs: in the app's folder on shared storage
    // (Android/data/<app>/files), which a computer can reach over USB.
    // Without it (no shared storage), in the app's private folder.
    const char *home = act->externalDataPath ? act->externalDataPath : act->internalDataPath;
    mkdir(home, 0700);
    if (chdir(home) != 0) LOG("chdir %s: %s", home, strerror(errno));
    LOG("files in %s", home);
}

// ----------------------------------------------------------------- layout

#define PAD_W 400.0f  // the pad's design size (scaled like the screens)
#define PAD_H 196.0f
#define GAP 6.0f

static VmScreenRect s_top, s_bot;
static float s_pad_x, s_pad_y, s_pad_s;  // the pad's box: top left, scale
static int s_w, s_h;

static void layout(void) {
    gfx_android_size(&s_w, &s_h);
    if (s_w <= 0 || s_h <= 0) return;
    // Margins for the camera cutout above and the gesture bar below.
    const float top_m = s_h * 0.04f, bot_m = s_h * 0.03f;
    const float avail = s_h - top_m - bot_m;
    const float need_h = 240.0f + GAP + 240.0f + GAP + PAD_H;
    float s = s_w / 400.0f;
    if (s * need_h > avail) s = avail / need_h;  // (a wide window: fit the height)
    const float x0 = (s_w - 400.0f * s) * 0.5f;
    const float y0 = top_m;
    s_top = (VmScreenRect){x0, y0, s};
    s_bot = (VmScreenRect){x0 + 40.0f * s, y0 + (240.0f + GAP) * s, s};
    // The pad takes the room left under the screens: bigger buttons for
    // thumbs on a tall phone (up to 1.5x the screens' scale).
    const float pad_top = y0 + (480.0f + 2 * GAP) * s, pad_room = s_h - bot_m - pad_top;
    float ps = fminf(s_w / PAD_W, pad_room / PAD_H);
    ps = fminf(fmaxf(ps, s), s * 1.5f);
    s_pad_s = ps;
    s_pad_x = (s_w - PAD_W * ps) * 0.5f;
    s_pad_y = pad_top + fmaxf(0.0f, (pad_room - PAD_H * ps) * 0.5f);
    gfx_android_set_screens(s_top, s_bot);
}

// ------------------------------------------------------------------ the pad

typedef struct {
    u32 key;
    float x, y, w, h;  // pad units
    const char *label;
    bool round;
} PadButton;

#define CPAD_X 66.0f
#define CPAD_Y 82.0f
#define CPAD_R 40.0f
#define DPAD_X 66.0f
#define DPAD_Y 160.0f
#define DPAD_R 34.0f
#define FACE_X 334.0f
#define FACE_Y 118.0f
#define FACE_D 38.0f  // centre to each face button
#define FACE_R 19.0f

static const PadButton s_buttons[] = {
    {KEY_L, 6, 2, 104, 30, "L", false},
    {KEY_R, 290, 2, 104, 30, "R", false},
    {KEY_X, FACE_X - FACE_R, FACE_Y - FACE_D - FACE_R, 2 * FACE_R, 2 * FACE_R, "X", true},
    {KEY_Y, FACE_X - FACE_D - FACE_R, FACE_Y - FACE_R, 2 * FACE_R, 2 * FACE_R, "Y", true},
    {KEY_A, FACE_X + FACE_D - FACE_R, FACE_Y - FACE_R, 2 * FACE_R, 2 * FACE_R, "A", true},
    {KEY_B, FACE_X - FACE_R, FACE_Y + FACE_D - FACE_R, 2 * FACE_R, 2 * FACE_R, "B", true},
    {KEY_SELECT, 146, 158, 52, 22, "SELECT", false},
    {KEY_START, 204, 158, 52, 22, "START", false},
};
#define NUM_BUTTONS (int)(sizeof(s_buttons) / sizeof(s_buttons[0]))

static void to_pad(float px, float py, float *ux, float *uy) {
    *ux = (px - s_pad_x) / s_pad_s;
    *uy = (py - s_pad_y) / s_pad_s;
}

// The keys a finger at (ux, uy) presses (buttons a little bigger than drawn).
static u32 pad_keys_at(float ux, float uy) {
    u32 k = 0;
    for (int i = 0; i < NUM_BUTTONS; i++) {
        const PadButton *b = &s_buttons[i];
        const float m = 6.0f;
        if (ux >= b->x - m && ux < b->x + b->w + m && uy >= b->y - m && uy < b->y + b->h + m) k |= b->key;
    }
    const float dx = ux - DPAD_X, dy = uy - DPAD_Y;
    if (fabsf(dx) < DPAD_R + 8 && fabsf(dy) < DPAD_R + 8) {
        const float dead = DPAD_R * 0.3f;
        if (dx < -dead) k |= KEY_DLEFT;
        if (dx > dead) k |= KEY_DRIGHT;
        if (dy < -dead) k |= KEY_DUP;
        if (dy > dead) k |= KEY_DDOWN;
    }
    return k;
}

// ----------------------------------------------------------------- input

enum { ROLE_NONE, ROLE_STYLUS, ROLE_CPAD, ROLE_PAD };
#define MAX_POINTERS 10
typedef struct {
    int32_t id;
    float x, y;
    int role;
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

static int role_for(float x, float y) {
    if (in_bottom(x, y)) {
        for (int i = 0; i < s_nptr; i++)
            if (s_ptr[i].role == ROLE_STYLUS) return ROLE_NONE;  // one stylus, like the 3DS's screen
        return ROLE_STYLUS;
    }
    float ux, uy;
    to_pad(x, y, &ux, &uy);
    const float dx = ux - CPAD_X, dy = uy - CPAD_Y;
    if (dx * dx + dy * dy < (CPAD_R * 1.3f) * (CPAD_R * 1.3f)) return ROLE_CPAD;
    return ROLE_PAD;
}

static void pointer_down(int32_t id, float x, float y) {
    if (s_nptr >= MAX_POINTERS) return;
    s_ptr[s_nptr++] = (Pointer){id, x, y, role_for(x, y)};
}

static void pointer_up(int32_t id) {
    for (int i = 0; i < s_nptr; i++)
        if (s_ptr[i].id == id) {
            s_ptr[i] = s_ptr[--s_nptr];
            return;
        }
}

static void pointer_move(int32_t id, float x, float y) {
    for (int i = 0; i < s_nptr; i++)
        if (s_ptr[i].id == id) {
            s_ptr[i].x = x;
            s_ptr[i].y = y;
        }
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
        const u32 k = map_keycode(AKeyEvent_getKeyCode(ev));
        if (!k) return 0;  // (volume and the rest: the system's)
        const int32_t act = AKeyEvent_getAction(ev);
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
    const size_t idx = (size_t)((action & AMOTION_EVENT_ACTION_POINTER_INDEX_MASK) >> AMOTION_EVENT_ACTION_POINTER_INDEX_SHIFT);
    switch (masked) {
    case AMOTION_EVENT_ACTION_DOWN:
        s_nptr = 0;  // (a fresh gesture: nothing else is down)
        // fall through
    case AMOTION_EVENT_ACTION_POINTER_DOWN:
        pointer_down(AMotionEvent_getPointerId(ev, idx), AMotionEvent_getX(ev, idx), AMotionEvent_getY(ev, idx));
        break;
    case AMOTION_EVENT_ACTION_MOVE:
        for (size_t i = 0; i < AMotionEvent_getPointerCount(ev); i++)
            pointer_move(AMotionEvent_getPointerId(ev, i), AMotionEvent_getX(ev, i), AMotionEvent_getY(ev, i));
        break;
    case AMOTION_EVENT_ACTION_POINTER_UP:
        pointer_up(AMotionEvent_getPointerId(ev, idx));
        break;
    case AMOTION_EVENT_ACTION_UP:
    case AMOTION_EVENT_ACTION_CANCEL:
        s_nptr = 0;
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
    for (int i = 0; i < s_nptr; i++) {
        const Pointer *p = &s_ptr[i];
        if (p->role == ROLE_STYLUS) {
            touching = true;
            float tx = (p->x - s_bot.x) / s_bot.s, ty = (p->y - s_bot.y) / s_bot.s;
            tx = tx < 0 ? 0 : tx > 319 ? 319 : tx;
            ty = ty < 0 ? 0 : ty > 239 ? 239 : ty;
            s_touch.px = (u16)tx;
            s_touch.py = (u16)ty;
        } else if (p->role == ROLE_CPAD) {
            float ux, uy;
            to_pad(p->x, p->y, &ux, &uy);
            float dx = (ux - CPAD_X) / CPAD_R, dy = -(uy - CPAD_Y) / CPAD_R;
            const float len = sqrtf(dx * dx + dy * dy);
            if (len > 1.0f) {
                dx /= len;
                dy /= len;
            }
            cdx = dx * 156.0f;
            cdy = dy * 156.0f;
        } else if (p->role == ROLE_PAD) {
            float ux, uy;
            to_pad(p->x, p->y, &ux, &uy);
            held |= pad_keys_at(ux, uy);
        }
    }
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

// ---------------------------------------------------------- drawing the pad

void platform_draw_overlay(void) {
    gfx_android_begin_overlay();
    const Theme *t = ui_theme();
    // The phone's screen around the 3DS's: the theme's bottom-screen
    // colours, dimmed, so the pad sits in the same world.
    {
        const u32 a = rgba(rgb_lerp(t->bg_a, 0x000000, 0.55f), 0xFF), b = rgba(rgb_lerp(t->bg_b, 0x000000, 0.7f), 0xFF);
        const float top = s_bot.y + 240.0f * s_bot.s;
        C2D_DrawRectangle(0, 0, 0, (float)s_w, s_top.y, b, b, b, b);
        C2D_DrawRectangle(0, top, 0, (float)s_w, (float)s_h - top, a, a, b, b);
        C2D_DrawRectangle(0, s_bot.y, 0, s_bot.x, 240.0f * s_bot.s, b, b, b, b);
        C2D_DrawRectangle(s_bot.x + 320.0f * s_bot.s, s_bot.y, 0, s_bot.x, 240.0f * s_bot.s, b, b, b, b);
    }
    const float s = s_pad_s, ox = s_pad_x, oy = s_pad_y;
#define PX(u) (ox + (u) * s)
#define PY(u) (oy + (u) * s)
    const u32 ink = rgba(t->ink, 0xFF), face = rgba(t->card, 0xFF), dim = rgba(t->ink, 0x60);
    const float text_scale = 13.0f * s / 30.0f;

    for (int i = 0; i < NUM_BUTTONS; i++) {
        const PadButton *b = &s_buttons[i];
        const bool on = (s_held & b->key) != 0;
        const u32 col = on ? rgba(t->pal[i % THEME_PALETTE], 0xFF) : face;
        const float d = on ? 2.0f * s : 0.0f;  // a pressed sticker sinks onto its shadow
        if (b->round) {
            const float cx = PX(b->x + b->w / 2), cy = PY(b->y + b->h / 2), r = b->w / 2 * s;
            if (!on) sh_circle(cx + 3 * s, cy + 3 * s, r, ink);
            sh_circle(cx + d, cy + d, r, ink);
            sh_circle(cx + d, cy + d, r - 2.0f * s, col);
            ui_text(cx + d, cy + d - 15.0f * text_scale - 1.0f * s, text_scale * 1.2f, ink, C2D_AlignCenter, "%s", b->label);
        } else {
            sh_card(PX(b->x) + d, PY(b->y) + d, b->w * s, b->h * s, col, ink, on ? 0.0f : 3.0f * s);
            ui_text(PX(b->x + b->w / 2) + d, PY(b->y + b->h / 2) + d - 15.0f * text_scale, text_scale, ink, C2D_AlignCenter,
                    "%s", b->label);
        }
    }

    // D-pad: a plus of two bars, the pressed arm lit.
    {
        const float cx = PX(DPAD_X), cy = PY(DPAD_Y), r = DPAD_R * s, w = 22.0f * s;
        sh_rect(cx - r + 3 * s, cy - w / 2 + 3 * s, 2 * r, w, ink);
        sh_rect(cx - w / 2 + 3 * s, cy - r + 3 * s, w, 2 * r, ink);
        sh_rect(cx - r, cy - w / 2, 2 * r, w, ink);
        sh_rect(cx - w / 2, cy - r, w, 2 * r, ink);
        const float in = 2.0f * s;
        sh_rect(cx - r + in, cy - w / 2 + in, 2 * r - 2 * in, w - 2 * in, face);
        sh_rect(cx - w / 2 + in, cy - r + in, w - 2 * in, 2 * r - 2 * in, face);
        const u32 lit = rgba(t->pal[2], 0xFF);
        const float a = r - w / 2;  // an arm's length beyond the centre square
        if (s_held & KEY_DLEFT) sh_rect(cx - r + in, cy - w / 2 + in, a, w - 2 * in, lit);
        if (s_held & KEY_DRIGHT) sh_rect(cx + w / 2 - in, cy - w / 2 + in, a, w - 2 * in, lit);
        if (s_held & KEY_DUP) sh_rect(cx - w / 2 + in, cy - r + in, w - 2 * in, a, lit);
        if (s_held & KEY_DDOWN) sh_rect(cx - w / 2 + in, cy + w / 2 - in, w - 2 * in, a, lit);
    }

    // Circle pad: a well and a knob that follows the thumb.
    {
        const float cx = PX(CPAD_X), cy = PY(CPAD_Y), r = CPAD_R * s;
        sh_circle(cx, cy, r, dim);
        sh_ring(cx, cy, r, 2.0f * s, ink);
        const float kx = cx + s_circle.dx / 156.0f * r * 0.6f, ky = cy - s_circle.dy / 156.0f * r * 0.6f;
        const bool moved = s_circle.dx || s_circle.dy;
        sh_circle(kx + 2 * s, ky + 2 * s, r * 0.55f, ink);
        sh_circle(kx, ky, r * 0.55f, ink);
        sh_circle(kx, ky, r * 0.55f - 2.0f * s, moved ? rgba(t->pal[3], 0xFF) : face);
    }
#undef PX
#undef PY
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
        s_paused = true;
        s_save_req = true;
        s_nptr = 0;  // (fingers lifted while away never come back up)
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
