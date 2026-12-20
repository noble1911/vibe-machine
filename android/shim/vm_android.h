// vm_android.h -- what the Android shim's files share with each other.
#pragma once

#include <android/native_window.h>
#include <android/native_activity.h>
#include <stdbool.h>

// A 3DS screen's place on the phone's: its top left corner and its scale,
// in device pixels per 3DS pixel.
typedef struct {
    float x, y, s;
} VmScreenRect;

// gfx_gles.c
bool gfx_android_attach(ANativeWindow *win);  // EGL on this window (context kept across windows)
void gfx_android_detach(void);                // the window is going away
bool gfx_android_ready(void);
void gfx_android_size(int *w, int *h);
void gfx_android_set_screens(VmScreenRect top, VmScreenRect bottom);
void gfx_android_begin_phone(float k);  // the whole window, k pixels to the unit (android/phone)
void gfx_android_stretch(float x, float y, float sx, float sy);  // reset with (0,0,1,1)
void gfx_android_view(float x, float y, float k);  // ...with its origin moved to (x, y) and scaled by k, until begin_phone
void gfx_android_clip(float x, float y, float w, float h);  // ...only inside this box, until...
void gfx_android_unclip(void);
void gfx_android_begin_overlay(void);  // draw in device pixels, over everything (C2D_* calls)
// Text width in units of the 3DS's font at this scale (for the overlay's labels).
float gfx_android_text_width(const char *s, float scale);

// platform.c: the button strip, drawn after the app's screens each frame,
// and the colour around the screens.
void platform_draw_overlay(void);
unsigned platform_background(void);  // citro2d colour

ANativeActivity *platform_activity(void);
void platform_stage(bool on);  // sideways and awake, or as the manifest has it
void platform_awake(bool on);  // the screen never dims
void platform_open_url(const char *url);  // in the browser
float platform_dp(void);  // pixels per dp
void platform_insets(int *left, int *top, int *right, int *bottom);  // pixels the system's bars and the camera take

// ndsp_aaudio.c
void ndsp_android_service(void);
void ndsp_android_pause(bool paused);

// mixes_android.c: mixdowns, copied to the phone's Music folder.
struct ANativeActivity;
void mixes_android_init(struct ANativeActivity *act);

// anr_report.c: Android's report of the last "not responding", if any,
// shown once over the screens (a tap hides it) and saved in vibe-machine/.
#define VM_REPORT_LINES 48
#define VM_REPORT_COLS 100
void anr_report_check(struct ANativeActivity *act);
int anr_report_lines(const char *const **lines);
void anr_report_dismiss(void);
