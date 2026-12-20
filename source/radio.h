#pragma once
#if (defined(__3DS__) || defined(__ANDROID__)) && !defined(VM_PERF)
enum { LIVE_RADIO = -2, FIT_TAKE = -1 }; // non-negative values select SHOTS
#include <citro2d.h>
#include <stdbool.h>
#include <stdint.h>
#ifdef __ANDROID__
#include "widgets.h"
void radio_open(int pad);
bool radio_active(void);
void radio_phone(R area);
void radio_cancel(void);
#else
bool radio_run(C3D_RenderTarget *top, C3D_RenderTarget *right, C3D_RenderTarget *bottom, int pad);
#endif
bool radio_audio(int16_t *dst, int frames);
#endif