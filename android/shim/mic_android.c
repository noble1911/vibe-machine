// mic_android.c -- mic.h on Android: not yet (it needs the RECORD_AUDIO
// permission and an AAudio input stream). Until then the app says the mic
// is unavailable, as a 3DS does when its mic service won't start; MIC keeps
// its placeholder sound and WAV import still works.

#include "mic.h"

#include <stddef.h>

static int16_t s_none[1];

bool mic_init(void) { return false; }
void mic_exit(void) {}
void mic_start(void) {}
bool mic_poll(void) { return false; }
int16_t *mic_stop(int *frames) {
    *frames = 0;
    return s_none;
}
bool mic_recording(void) { return false; }
float mic_level(void) { return 0.0f; }
int mic_frames(void) { return 0; }
