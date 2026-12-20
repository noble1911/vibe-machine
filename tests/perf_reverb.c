// Benchmark the active reverb inside AMY's mixdown without changing delay.c.
#include <3ds.h>
#include "amy.h"
#include "delay.h"
#include "perf_timing.h"

void perf_stereo_reverb(reverb_params_t *rev, SAMPLE *ri, SAMPLE *li, SAMPLE *ro, SAMPLE *lo, int frames, SAMPLE level) {
    const uint64_t start = svcGetSystemTick();
    stereo_reverb(rev, ri, li, ro, lo, frames, level);
    perf_timing.reverb += svcGetSystemTick() - start;
}
