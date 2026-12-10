// vm_android.h -- what the Android shim's files share with each other.
#pragma once

#include <android/native_window.h>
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
void gfx_android_begin_overlay(void);  // draw in device pixels, over everything (C2D_* calls)
// Text width in units of the 3DS's font at this scale (for the overlay's labels).
float gfx_android_text_width(const char *s, float scale);

// platform.c: the button strip, drawn after the app's screens each frame,
// and the colour around the screens.
void platform_draw_overlay(void);
unsigned platform_background(void);  // citro2d colour

// ndsp_aaudio.c
void ndsp_android_service(void);
void ndsp_android_pause(bool paused);
