#pragma once
#include "mixer.h"

void perf_ui_init(void);
void perf_ui_begin(int index, int total, const char *name, bool visual, bool stereo, const char *path);
void perf_ui_strip(int i, MixStrip strip);
bool perf_ui_frame(void);
// Wall time in system ticks, including preemption by audio.
typedef struct {
    uint64_t backdrop, scope, bursts;
} PerfLayers;
extern PerfLayers perf_layers;
typedef struct {
    uint64_t update, sync, left, right, bottom, submit;
    unsigned cached;
    PerfLayers layers;
} PerfFrame;
PerfFrame perf_ui_last_frame(void);
void perf_ui_end(const char *message, const char *path);
void perf_ui_exit(void);
