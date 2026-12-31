// Playable 3DS diagnostic only. The audio thread owns the window and
// the ring. No filesystem access until the audio and DSP threads stop.
#pragma once
#include <sys/stat.h>
#include "../source/storage.h"

#if defined(VM_PERF2) || defined(VM_TUNE)
#error "Use one reader of engine_perf at a time"
#endif

enum { GAP_WINDOW = 128, GAP_ROWS = 1024 };
typedef struct {
    EnginePerf perf;
    unsigned take, step, bpm, blocks, min_ready, empty, callbacks, dry, edges;
    unsigned peak, silent, longest_silence, legacy, gaps_total;
} GapRow;

static GapRow gap_rows[GAP_ROWS], gap_current;
static unsigned gap_used, gap_take, gap_quiet, gap_min = NUM_WAVEBUFS;
static unsigned gap_callbacks, gap_dry, gap_previous;
static bool gap_playing;

static void gap_callback(bool dry) {
    __atomic_fetch_add(&gap_callbacks, 1, __ATOMIC_RELAXED);
    if (dry) __atomic_fetch_add(&gap_dry, 1, __ATOMIC_RELAXED);
}

static void gap_ready(unsigned n) {
    gap_min = n;  // also include the refill that contains the first block
    if (gap_playing) {
        if (n < gap_current.min_ready) gap_current.min_ready = n;
        if (!n) ++gap_current.empty;
    }
}

static void gap_finish(void) {
    GapRow *r = &gap_current;
    if (!r->blocks) return;
    r->perf = engine_perf();
    r->callbacks = __atomic_load_n(&gap_callbacks, __ATOMIC_RELAXED) - r->callbacks;
    r->dry = __atomic_load_n(&gap_dry, __ATOMIC_RELAXED) - r->dry;
    r->gaps_total = audio_queue_gaps(&s_queue_meter);
    r->edges = r->gaps_total - gap_previous;
    gap_previous = r->gaps_total;
    gap_rows[gap_used++ % GAP_ROWS] = *r;
    *r = (GapRow){0};
}

static void gap_begin(const SeqClock *clock) {
    if (gap_playing && (!clock->playing || gap_current.blocks == GAP_WINDOW)) gap_finish();
    if (!gap_playing && clock->playing) {
        engine_perf();  // discard startup, patch changes and idle time
        ++gap_take;
        gap_quiet = 0;
        gap_previous = audio_queue_gaps(&s_queue_meter);
    }
    gap_playing = clock->playing;
    if (gap_playing && !gap_current.blocks) {
        gap_current = (GapRow){
            .take = gap_take, .step = clock->step, .bpm = clock->bpm, .min_ready = gap_min,
            .callbacks = __atomic_load_n(&gap_callbacks, __ATOMIC_RELAXED),
            .dry = __atomic_load_n(&gap_dry, __ATOMIC_RELAXED),
        };
    }
}

static void gap_block(unsigned peak) {
    if (!gap_playing) return;
    ++gap_current.blocks;
    if (peak > gap_current.peak) gap_current.peak = peak;
    if (peak == 0) {
        ++gap_current.silent;
        ++gap_quiet;
        if (gap_quiet > gap_current.longest_silence) gap_current.longest_silence = gap_quiet;
    } else gap_quiet = 0;
}

static void gap_save(void) {
    if (!gap_used) return;
    FILE *f = NULL;
    for (int n = 1; n < 1000; n++) {
        char path[128];
        snprintf(path, sizeof(path), STORAGE_DIR "/gaps-%03d.csv", n);
        struct stat info;
        if (stat(path, &info) == 0 || errno != ENOENT) continue;
        f = fopen(path, "w");
        break;
    }
    if (!f) return;
    fprintf(f, "take,step,bpm,blocks,mean_pct,max_pct,late,weight,max_weight,core0_pct,core1_pct,"
               "mix_pct,max_wait_pct,max_park_pct,max_lock_pct,stalls_total,callbacks,dry_callbacks,"
               "dry_edges,min_ready,empty_refills,peak,silent_blocks,longest_silent_run,legacy_refills,gaps_total\n");
    for (unsigned i = gap_used > GAP_ROWS ? gap_used - GAP_ROWS : 0; i < gap_used; ++i) {
        const GapRow *r = &gap_rows[i % GAP_ROWS];
        const EnginePerf *p = &r->perf;
        fprintf(f, "%u,%u,%u,%u,%.2f,%.2f,%lu,%.2f,%.0f,%.2f,%.2f,%.2f,%.2f,%.2f,%.2f,"
                   "%lu,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u\n",
                r->take, r->step, r->bpm, r->blocks, p->w_total * 100, p->total_max * 100,
                (unsigned long)p->w_over, p->w_weight, p->w_weight_max, p->w_core0 * 100, p->w_core1 * 100,
                p->w_fill * 100, p->wait_max * 100, p->park_max * 100, p->lock_max * 100,
                (unsigned long)p->stalls, r->callbacks, r->dry, r->edges, r->min_ready, r->empty,
                r->peak, r->silent, r->longest_silence, r->legacy, r->gaps_total);
    }
    fclose(f);
}
