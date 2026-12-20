// Vibe Perf only. One writer (audio thread) except for the two
// atomic counters updated by the DSP callback. Never print or allocate here.
#pragma once
#include <stdint.h>
typedef struct {
    uint64_t wait, merge, events, split, render, mixdown, tape, punch, fx, tail;
    uint64_t submit, flush, stats, reverb, dispatch, apply;
    uint32_t submissions, pre_empty, pre_checks, pre_min;
    uint32_t weight0, weight1;  // current block, in plain oscillator equivalents
    uint32_t queued;  // AMY delta count before playback, including future events
} PerfTiming;
extern PerfTiming perf_timing;
extern uint32_t perf_dry_edges, perf_dry_frames;
