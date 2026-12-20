#pragma once
#include "mixer.h"

void perf_ui_init(void);
void perf_ui_begin(int index, int total, const char *name, bool visual, bool stereo, const char *path);
void perf_ui_strip(int i, MixStrip strip);
bool perf_ui_frame(void);
void perf_ui_end(const char *message, const char *path);
void perf_ui_exit(void);
