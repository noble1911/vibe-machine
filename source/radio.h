#pragma once
#if defined(__3DS__) && !defined(VM_PERF)
#include <citro2d.h>
#include <stdbool.h>
#include <stdint.h>
bool radio_run(C3D_RenderTarget *top, C3D_RenderTarget *right, C3D_RenderTarget *bottom);
bool radio_audio(int16_t *dst, int frames);
#endif