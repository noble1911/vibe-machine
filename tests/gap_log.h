// Playable 3DS diagnostic only. The audio thread owns the window and
// the ring. No filesystem access until the audio and DSP threads stop.
#pragma once
#include <sys/stat.h>
#include "../source/storage.h"
#include "../source/crewplay.h"

#if defined(VM_PERF2) || defined(VM_TUNE)
#error "Use one reader of engine_perf at a time"
#endif

// Keep window durations comparable at both 3DS render rates (~501 ms).
#ifdef VM_STUDIO_LIVE
enum { GAP_WINDOW = 96 };
#else
enum { GAP_WINDOW = 128 };
#endif
enum { GAP_ROWS = 2048, GAP_PATCHES = 128 };
typedef struct {
    EnginePerf perf;
    unsigned take, step, bpm, blocks, min_ready, empty, callbacks, dry, edges;
    unsigned peak, silent, longest_silence, legacy, gaps_total;
    unsigned playing, patch[CREW_PARTS], mixed, voices, held, moves;
    uint64_t crew_ticks;
    uint64_t wall_ticks;
    unsigned frames, longest_frame_us, reduced;
    unsigned live_budget, queued_only, dropped, trimmed;
    unsigned views[VIEW_COUNT], master_peak, full_scale;
} GapRow;

static GapRow gap_rows[GAP_ROWS], gap_current;
static unsigned gap_used, gap_take, gap_quiet, gap_min = NUM_WAVEBUFS;
static unsigned gap_callbacks, gap_dry, gap_previous;
static unsigned gap_queued_only;
static bool gap_playing;
static Crew gap_patches[GAP_PATCHES];
static unsigned gap_patch_count, gap_voices, gap_held;
static bool gap_moved;
static unsigned gap_frames[VIEW_COUNT], gap_frame_max, gap_fps;

// Time actual submissions, even when the audio clock itself slows down.
// The reader can reset the maximum concurrently with a frame completing.
void audio_out_frame(AudioView view) {
    static uint64_t previous;
    const uint64_t now = svcGetSystemTick();
    if (previous) {
        const unsigned us = (unsigned)((now - previous) * 1000000ULL / SYSCLOCK_ARM11);
        unsigned old = __atomic_load_n(&gap_frame_max, __ATOMIC_RELAXED);
        while (old < us && !__atomic_compare_exchange_n(&gap_frame_max, &old, us, false, __ATOMIC_RELAXED, __ATOMIC_RELAXED)) {}
    }
    previous = now;
    __atomic_fetch_add(&gap_frames[view], 1, __ATOMIC_RELAXED);
}

// The linked tape softens the final peak even when all tracks are empty.
// Count full-scale channel samples at the engine output, before that stage.
static void gap_master(const int16_t *block, int frames) {
    unsigned peak = gap_current.master_peak, full = 0;
    for (int i = 0; i < frames * 2; ++i) {
        unsigned a = (unsigned)abs(block[i]);
        if (a > peak) peak = a;
        full += a >= 32767;
    }
    gap_current.master_peak = peak;
    gap_current.full_scale += full;
}

void gap_note_crew(int part, const Crew *c, unsigned revision, unsigned voices, unsigned held, const float pad[2]) {
    static unsigned last[CREW_PARTS], id[CREW_PARTS];
    static float xy[CREW_PARTS][2];
    if (!id[part] || revision != last[part] || gap_patch_count - id[part] >= GAP_PATCHES) {
        last[part] = revision;
        id[part] = ++gap_patch_count;
        gap_patches[(id[part] - 1) % GAP_PATCHES] = *c;
    } else if (pad[0] != xy[part][0] || pad[1] != xy[part][1]) gap_moved = true;
    memcpy(xy[part], pad, sizeof(xy[part]));
    if (gap_current.patch[part] && gap_current.patch[part] != id[part]) gap_current.mixed = 1;
    gap_current.patch[part] = id[part];
    gap_voices += voices;
    gap_held += held;
}

void gap_crew_time(uint32_t ticks, bool live_budget) {
    gap_current.crew_ticks += ticks;
    gap_current.live_budget += live_budget;
}
void gap_crew_reduced(void) { gap_current.reduced++; }
void gap_crew_trimmed(void) { gap_current.trimmed++; }

static void gap_callback(bool dry) {
    // Empty callbacks before the very first buffer are startup, not a gap.
    static bool primed;
    if (!dry) primed = true;
    if (!primed) return;
    __atomic_fetch_add(&gap_callbacks, 1, __ATOMIC_RELAXED);
    if (dry) __atomic_fetch_add(&gap_dry, 1, __ATOMIC_RELAXED);
    else {
        // A buffer may still be queued for submission while the channel
        // has no buffer marked playing. Track this separately from empty.
        for (int i = 0; i < NUM_WAVEBUFS; i++)
            if (s_wavebufs[i].status == NDSP_WBUF_PLAYING) return;
        __atomic_fetch_add(&gap_queued_only, 1, __ATOMIC_RELAXED);
    }
}

static void gap_ready(unsigned n) {
    gap_min = n;  // also include the refill that contains the first block
    if (gap_current.blocks) {
        if (n < gap_current.min_ready) gap_current.min_ready = n;
        if (!n) ++gap_current.empty;
    }
}

static void gap_finish(void) {
    GapRow *r = &gap_current;
    if (!r->blocks) return;
    r->wall_ticks = svcGetSystemTick() - r->wall_ticks;
    for (int i = 0; i < VIEW_COUNT; i++) {
        r->views[i] = __atomic_exchange_n(&gap_frames[i], 0, __ATOMIC_RELAXED);
        r->frames += r->views[i];
    }
    r->longest_frame_us = __atomic_exchange_n(&gap_frame_max, 0, __ATOMIC_RELAXED);
    if (r->wall_ticks > SYSCLOCK_ARM11 / 4)
        __atomic_store_n(&gap_fps, (unsigned)((r->frames * (uint64_t)SYSCLOCK_ARM11 + r->wall_ticks / 2) / r->wall_ticks), __ATOMIC_RELAXED);
    r->perf = engine_perf();
    r->callbacks = __atomic_load_n(&gap_callbacks, __ATOMIC_RELAXED) - r->callbacks;
    r->dry = __atomic_load_n(&gap_dry, __ATOMIC_RELAXED) - r->dry;
    r->queued_only = __atomic_load_n(&gap_queued_only, __ATOMIC_RELAXED) - r->queued_only;
    r->dropped = ndspGetDroppedFrames() - r->dropped;
    r->gaps_total = audio_queue_gaps(&s_queue_meter);
    r->edges = r->gaps_total - gap_previous;
    gap_previous = r->gaps_total;
    if (r->playing || r->voices || r->peak || r->edges || r->dry)
        gap_rows[gap_used++ % GAP_ROWS] = *r;
    *r = (GapRow){0};
}

static void gap_begin(const SeqClock *clock) {
    if (gap_playing != clock->playing || gap_current.blocks == GAP_WINDOW || gap_current.mixed) gap_finish();
    if (gap_playing != clock->playing) {
        if (clock->playing) ++gap_take;
        gap_quiet = 0;
    }
    gap_playing = clock->playing;
    gap_voices = gap_held = 0;
    gap_moved = false;
    if (!gap_current.blocks) {
        gap_current = (GapRow){
            .playing = gap_playing,
            .wall_ticks = svcGetSystemTick(),
            .take = gap_take, .step = clock->step, .bpm = clock->bpm, .min_ready = gap_min,
            .callbacks = __atomic_load_n(&gap_callbacks, __ATOMIC_RELAXED),
            .dry = __atomic_load_n(&gap_dry, __ATOMIC_RELAXED),
            .queued_only = __atomic_load_n(&gap_queued_only, __ATOMIC_RELAXED),
            .dropped = ndspGetDroppedFrames(),
        };
    }
}

static void gap_block(unsigned peak) {
    if (gap_voices > gap_current.voices) gap_current.voices = gap_voices;
    if (gap_held > gap_current.held) gap_current.held = gap_held;
    if (gap_moved) ++gap_current.moves;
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
    char patches[128];
    for (int n = 1; n < 1000; n++) {
        char path[128];
        snprintf(path, sizeof(path), STORAGE_DIR "/gaps-%03d.csv", n);
        snprintf(patches, sizeof(patches), STORAGE_DIR "/patches-%03d.csv", n);
        struct stat info;
        if (stat(path, &info) == 0 || errno != ENOENT) continue;
        if (stat(patches, &info) == 0 || errno != ENOENT) continue;
        f = fopen(path, "w");
        break;
    }
    if (!f) return;
    fprintf(f, "take,step,bpm,blocks,mean_pct,max_pct,late,weight,max_weight,core0_pct,core1_pct,"
               "mix_pct,max_wait_pct,max_park_pct,max_lock_pct,stalls_total,callbacks,dry_callbacks,"
               "dry_edges,min_ready,empty_refills,peak,silent_blocks,longest_silent_run,legacy_refills,gaps_total,"
               "playing,crew_pct,voices,held,pad_moves,patch1,patch2,patch3,mixed_patches,"
               "wall_ms,frames,fps,max_frame_ms,reduced_blocks,live_budget_blocks,queued_only,dsp_dropped,"
               "rate_hz,blocks_per_buffer,trimmed_releases,"
               "synth_frames,board_frames,xy_frames,other_frames,master_peak,full_scale_samples\n");
    for (unsigned i = gap_used > GAP_ROWS ? gap_used - GAP_ROWS : 0; i < gap_used; ++i) {
        const GapRow *r = &gap_rows[i % GAP_ROWS];
        const EnginePerf *p = &r->perf;
        fprintf(f, "%u,%u,%u,%u,%.2f,%.2f,%lu,%.2f,%.0f,%.2f,%.2f,%.2f,%.2f,%.2f,%.2f,"
                   "%lu,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,",
                r->take, r->step, r->bpm, r->blocks, p->w_total * 100, p->total_max * 100,
                (unsigned long)p->w_over, p->w_weight, p->w_weight_max, p->w_core0 * 100, p->w_core1 * 100,
                p->w_fill * 100, p->wait_max * 100, p->park_max * 100, p->lock_max * 100,
                (unsigned long)p->stalls, r->callbacks, r->dry, r->edges, r->min_ready, r->empty,
                r->peak, r->silent, r->longest_silence, r->legacy, r->gaps_total);
        const double budget = (double)r->blocks * engine_block_frames() * SYSCLOCK_ARM11 / engine_sample_rate();
        const double wall = (double)r->wall_ticks / SYSCLOCK_ARM11;
        fprintf(f, "%u,%.2f,%u,%u,%u,%u,%u,%u,%u,%.2f,%u,%.2f,%.2f,%u,%u,%u,%u,%d,%d,%u,", r->playing, r->crew_ticks * 100.0 / budget,
                r->voices, r->held, r->moves, r->patch[0], r->patch[1], r->patch[2], r->mixed,
                wall * 1000.0, r->frames, wall > 0 ? r->frames / wall : 0.0, r->longest_frame_us / 1000.0, r->reduced,
                r->live_budget, r->queued_only, r->dropped, engine_sample_rate(), BLOCKS_PER_WAVEBUF, r->trimmed);
        fprintf(f, "%u,%u,%u,%u,%u,%u\n", r->views[VIEW_SYNTH], r->views[VIEW_BOARD], r->views[VIEW_XY],
                r->views[VIEW_OTHER], r->master_peak, r->full_scale);
    }
    fclose(f);
    if (!gap_patch_count || !(f = fopen(patches, "w"))) return;
    // Keep a bounded set of reproducible graphs outside the synth library.
    // Remove the user's name for the patch before storing the diagnostic.
    fprintf(f, "patch,packed_hex\n");
    for (unsigned i = gap_patch_count > GAP_PATCHES ? gap_patch_count - GAP_PATCHES : 0; i < gap_patch_count; i++) {
        Crew *c = &gap_patches[i % GAP_PATCHES];
        memset(c->name, 0, sizeof(c->name));
        uint8_t packed[CREW_PACK_MAX];
        char hex[2 * CREW_PACK_MAX + 1];
        static const char digits[] = "0123456789abcdef";
        const int n = crew_pack(c, packed, sizeof(packed));
        for (int k = 0; k < n; k++) {
            hex[k * 2] = digits[packed[k] >> 4];
            hex[k * 2 + 1] = digits[packed[k] & 15];
        }
        hex[n * 2] = 0;
        fprintf(f, "%u,%s\n", i + 1, hex);
    }
    fclose(f);
}
