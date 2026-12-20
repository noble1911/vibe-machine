// Vibe Perf. The app's real audio thread, engine and sequencer with a
// repeatable score. The 3DS draws real UI pages without starting autosave or loading songs.
#include <3ds.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include "audio_out.h"
#include "perf_timing.h"
#ifdef __3DS__
#include "perf_ui.h"
#endif
#include "engine.h"
#include "fx.h"
#include "mixer.h"
#include "seq.h"
#include "shots.h"
#include "sounds.h"
#include "tape.h"

#ifdef __3DS__
u32 __stacksize__ = 256 * 1024;
#define PLATFORM "3ds"
#else
#define PLATFORM "host"
#endif

enum { WARM = 512, COUNT = 1536, DRUM = 1, SHOTS = 2, TAPE = 4,
       DRIVE = 8, TONE = 16, ECHO = 32, VERB = 64, SWEEP = 128,
       WET = DRIVE | TONE | ECHO | VERB | SWEEP, PCM = 256,
       CRUSH = 512, NO_SEND = 1024, VISUAL = 2048, STEREO = 4096 };
typedef struct {
    const char *name;
    int patches[PARTS];  // AMY patch numbers, PCM for sampler, -1 for silent
    int notes, extra;
} Case;

static const Case cases[] = {
    {"idle",        {-1,-1,-1},    0, 0},
    {"drums",       {-1,-1,-1},    0, DRUM},
    {"shots",       {-1,-1,-1},    0, SHOTS},
    {"tape4",       {-1,-1,-1},    0, TAPE},
    {"sampler_8s",     {PCM,-1,-1},   3, 0},
    {"juno_note",   {10,-1,-1},    1, 0},
    {"juno_chord",  {10,-1,-1},    3, 0},
    {"juno_three",  {10,0,10},     3, 0},
    {"dx7_note",    {128,-1,-1},   1, 0},
    {"dx7_chord",   {128,-1,-1},   3, 0},
    {"dx7_three",   {128,142,128}, 3, 0},
    {"mix",         {10,128,PCM},  2, DRUM},
    {"mix_shots",   {10,128,PCM},  2, DRUM | SHOTS},
    {"mix_fx",      {10,128,PCM},  2, DRUM | SHOTS | WET},
    {"mix_all",     {10,128,PCM},  2, DRUM | SHOTS | WET | TAPE},
    // Change one control relative to mix_shots. Repeat dry after the effects.
    {"no_sends",    {10,128,PCM},  2, DRUM | SHOTS | NO_SEND},
    {"drive",       {10,128,PCM},  2, DRUM | SHOTS | DRIVE},
    {"crush",       {10,128,PCM},  2, DRUM | SHOTS | CRUSH},
    {"tone",        {10,128,PCM},  2, DRUM | SHOTS | TONE},
    {"echo",        {10,128,PCM},  2, DRUM | SHOTS | ECHO},
    {"reverb",      {10,128,PCM},  2, DRUM | SHOTS | VERB},
    {"sweep",       {10,128,PCM},  2, DRUM | SHOTS | SWEEP},
    {"dry_repeat",  {10,128,PCM},  2, DRUM | SHOTS},
#ifdef __3DS__
    {"dry_ui",      {10,128,PCM},  2, DRUM | SHOTS | VISUAL},
    {"dry_3d",      {10,128,PCM},  2, DRUM | SHOTS | VISUAL | STEREO},
    {"fx_ui",       {10,128,PCM},  2, DRUM | SHOTS | WET | VISUAL},
    {"fx_3d",       {10,128,PCM},  2, DRUM | SHOTS | WET | VISUAL | STEREO},
    {"all_ui",      {10,128,PCM},  2, DRUM | SHOTS | WET | TAPE | VISUAL},
    {"all_3d",      {10,128,PCM},  2, DRUM | SHOTS | WET | TAPE | VISUAL | STEREO},
#endif
};
enum { CASES = sizeof(cases) / sizeof(*cases) };

// Group blocks by what the sequencer actually dispatched. Pipeline waits
// can land one block after the note, so keep that group separate too.
enum { ATTACK, RELEASE, FOLLOW, STEADY, GROUPS };
static const char *const group_names[GROUPS] = {"attack", "release", "follow", "steady"};
static unsigned note_flags;
static bool last_note;
typedef struct {
    uint32_t n, late, max;
    uint64_t total, wait, events, split, render, mixdown, dispatch, apply;
    uint64_t late_dispatch, late_apply, late_render;
    uint32_t weight0, weight1, late_weight0, late_weight1;
} Group;
static Group groups[GROUPS];
static uint32_t deadline;

// Separate the chord steps in a mixed pattern from drum/shot starts.
// Keep the original attack group for comparisons with earlier suites.
typedef struct {
    uint32_t n, late, starts, queued;
    uint64_t total, dispatch, apply, render;
} Attack;
static Attack attacks[2];
static uint32_t starts;
static bool pitched;

static void play_note(int synth, int note, float velocity) {
    note_flags |= velocity > 0 ? 1u : 2u;
    if (velocity > 0) {
        ++starts;
        if (synth != SYNTH_DRUMS && synth != SYNTH_SHOTS) pitched = true;
        engine_note_on(synth, note, velocity);
    } else engine_note_off(synth, note);
}

// Shared samples avoid reading the user's library. A one-bar triangle on
// each tape track and four overlapping half-bar one-shots.
static int16_t wave[SAMPLER_MAX_FRAMES];
_Static_assert(SAMPLER_MAX_FRAMES >= 2 * TAPE_RATE, "test wave must fit a tape bar");
static bool prepare(void) {
    if (!tape_init()) return false;
    for (int i = 0; i < SAMPLER_MAX_FRAMES; ++i) wave[i] = (abs((i % 128) - 64) - 32) * 45;
    for (int k = 0; k < TAPE_TRACKS; ++k) {
        tape_load_track(k, wave, 2 * TAPE_RATE);
        tape_set_loop(k, 1);
    }
    seq_set_bpm(120);
    tape_set_bpm(120);
    for (int k = 0; k < 4; ++k) {
        ShotPad pad;
        shot_pad_default(&pad);
        pad.over = 1;
        if (!engine_load_shot(k, wave, SAMPLER_RATE)) return false;
        engine_set_shot(k, &pad);
    }
    engine_set_param(PARAM_VOLUME, 0.10f);
    engine_set_param(PARAM_TONE, 0.5f);
    return true;
}

static bool configure(const Case *c) {
    SeqPattern pat = {.len = SEQ_STEPS};
    const int flags = c->extra;
    for (int i = 0; i < MIX_STRIPS; ++i) {
        MixStrip strip;
        if (i == MIX_SHOTS) mixer_shots_default(&strip);
        else mixer_strip_default(&strip);
        if (flags & DRIVE) strip.knob[MIX_DRIVE] = 0.4f;
        if (flags & CRUSH) strip.knob[MIX_CRUSH] = 0.4f;
        if (flags & TONE) strip.knob[MIX_TONE] = 0.65f;
        if (flags & NO_SEND) strip.knob[MIX_ECHO] = strip.knob[MIX_VERB] = 0;
#ifdef __3DS__
        perf_ui_strip(i, strip);
#endif
        engine_set_strip(i, &strip, true);
    }
    engine_set_param(PARAM_ECHO, (flags & ECHO) ? 0.15f : 0);
    engine_set_param(PARAM_REVERB, (flags & VERB) ? 0.25f : 0);
    for (int i = 0; i < PARTS; i++) {
        int patch = c->patches[i];
        // Reload every part to release the previous patch's tails.
        engine_load_sound(i, patch == PCM ? sound_sampler_index() : patch >= 128 ? 1 : 0, patch < 0 || patch == PCM ? 0 : patch, NULL);
        if (patch == PCM) {
            SampleEdit edit;
            sampler_edit_default(&edit);
            if (!engine_load_sample(i, wave, SAMPLER_MAX_FRAMES, SAMPLER_RATE, &edit)) return false;
        }
        if (patch < 0) continue;
        if (patch == PCM && !c->extra) {
            // Hold for four bars at 120 BPM. Middle C traverses the full take.
            pat.len = 4 * SEQ_STEPS;
            const int pitches[] = {53, 57, 60};
            for (int n = 0; n < 3; ++n)
                pat.notes[pat.count++] = (SeqRollNote){.part = i, .len = pat.len, .vel = 130, .pitch = pitches[n]};
            continue;
        }
        for (int step = 0; step < SEQ_STEPS; step += 4) {
            const int intervals[] = {0, 4, 7};
            for (int n = 0; n < c->notes; ++n)
                pat.notes[pat.count++] = (SeqRollNote){.step = step, .part = i, .len = 4, .vel = 130,
                    .pitch = 48 + 7 * i + intervals[n] + (step & 4 ? 2 : 0)};
        }
    }
    for (int s = 0; s < SEQ_STEPS; ++s) {
        if (c->extra & DRUM) pat.drums[s] = 4 | (s % 4 ? 0 : (s % 8 ? 2 : 1));
        if ((c->extra & SHOTS) && s % 2 == 0) pat.shots[s] = 1 << ((s / 2) % 4);
        if (flags & SWEEP) {
            pat.fx[s] = FX_SWEEP + 1;
            pat.fx_x[s] = 85;
            pat.fx_y[s] = 100;
        }
    }
    seq_set_pattern(&pat);
    tape_rewind();
    tape_play(c->extra & TAPE);
    seq_toggle_play();
    return true;
}

// perf.mk redirects just audio_out.o's engine_block_done() here. Counters
// are snapped by their owner. Release/acquire publishes a whole result.
static int remaining;
PerfTiming perf_timing;
static PerfTiming timing;
uint32_t perf_dry_edges, perf_dry_frames;
static uint32_t edges, dry_frames;
static uint64_t measure_start, measure_end;
static uint32_t ticks[COUNT], stalls, gaps;
static EnginePerf result;
static AudioDiag diag;
static float peak;
static PerfTiming previous;

static void count_group(uint32_t elapsed) {
    Group *g = &groups[note_flags & 1 ? ATTACK : note_flags ? RELEASE : last_note ? FOLLOW : STEADY];
    g->n++;
    g->late += elapsed > deadline;
    if (elapsed > g->max) g->max = elapsed;
    g->total += elapsed;
    g->wait += perf_timing.wait - previous.wait;
    g->events += perf_timing.events - previous.events;
    g->dispatch += perf_timing.dispatch - previous.dispatch;
    g->apply += perf_timing.apply - previous.apply;
    g->weight0 += perf_timing.weight0;
    g->weight1 += perf_timing.weight1;
    if (elapsed > deadline) {
        g->late_weight0 += perf_timing.weight0;
        g->late_weight1 += perf_timing.weight1;
        g->late_dispatch += perf_timing.dispatch - previous.dispatch;
        g->late_apply += perf_timing.apply - previous.apply;
        g->late_render += perf_timing.render - previous.render;
    }
    g->split += perf_timing.split - previous.split;
    g->render += perf_timing.render - previous.render;
    g->mixdown += perf_timing.mixdown - previous.mixdown;
    if (starts) {
        Attack *a = &attacks[pitched];
        a->n++;
        a->late += elapsed > deadline;
        a->starts += starts;
        a->queued += perf_timing.queued;
        a->total += elapsed;
        a->dispatch += perf_timing.dispatch - previous.dispatch;
        a->apply += perf_timing.apply - previous.apply;
        a->render += perf_timing.render - previous.render;
    }
    previous = perf_timing;
}

void perf_block_done(uint32_t elapsed) {
    engine_block_done(elapsed);
    int n = __atomic_load_n(&remaining, __ATOMIC_ACQUIRE);
    if (!n) { note_flags = starts = 0; pitched = false; return; }
    if (n == COUNT + 1) {
        stalls = engine_perf().stalls;
        gaps = audio_out_stats().late;
        audio_out_diag();
        peak = 0;
        perf_timing = (PerfTiming){0};
        previous = (PerfTiming){0};
        memset(groups, 0, sizeof(groups));
        memset(attacks, 0, sizeof(attacks));
        edges = __atomic_load_n(&perf_dry_edges, __ATOMIC_RELAXED);
        dry_frames = __atomic_load_n(&perf_dry_frames, __ATOMIC_RELAXED);
        measure_start = svcGetSystemTick();
    } else if (n <= COUNT) {
        ticks[COUNT - n] = elapsed;
        count_group(elapsed);
        if (!(n % 64)) {
            float level = audio_out_stats().level;
            if (level > peak) peak = level;
        }
    }
    last_note = note_flags != 0;
    note_flags = starts = 0;
    pitched = false;
    if (n == 1) {
        measure_end = svcGetSystemTick();
        timing = perf_timing;
        edges = __atomic_load_n(&perf_dry_edges, __ATOMIC_RELAXED) - edges;
        dry_frames = __atomic_load_n(&perf_dry_frames, __ATOMIC_RELAXED) - dry_frames;
        result = engine_perf();
        stalls = result.stalls - stalls;
        gaps = audio_out_stats().late - gaps;
        diag = audio_out_diag();
        // Stop even if a saturated audio thread is starving the display.
        seq_toggle_play();
        tape_play(false);
    }
    __atomic_store_n(&remaining, n - 1, __ATOMIC_RELEASE);
}

static int by_ticks(const void *a, const void *b) {
    uint32_t x = *(const uint32_t *)a, y = *(const uint32_t *)b;
    return (x > y) - (x < y);
}

static bool poll(void) {
#ifdef __3DS__
    if (!aptMainLoop()) return false;
    hidScanInput();
    if (hidKeysDown() & KEY_START) return false;
    if (!perf_ui_frame()) gspWaitForVBlank();
#else
    svcSleepThread(1000000);
#endif
    return true;
}

static const char *run(FILE *out, const char *path_for_display) {
    const double us = 1e6 / SYSCLOCK_ARM11;
    const double budget = 1e6 * engine_block_frames() / engine_sample_rate();
    deadline = (uint32_t)((float)engine_block_frames() / engine_sample_rate() * SYSCLOCK_ARM11);
    fprintf(out, "suite,platform,scenario,rate,frames,requested_cpu_pct,core1_worker,blocks,deadline_us,mean_us,p50_us,p95_us,p99_us,max_us,over_budget,dsp_gaps,worker_stalls,core0_us,core1_us,mixdown_us,mixer_hook_us,wait_max_us,weight_mean,share_end_pct,level,cb_gap_max_us,wake_gap_max_us,wait_us,merge_us,events_us,split_us,render0_us,transport_tape_us,punch_us,fx_us,tail_us,stats_us,flush_us,handoff_us,submit_us,submit_max_us,refill_max_us,pre_checks,pre_empty,min_ready,dry_edges,dry_callbacks,callbacks,elapsed_ms,ui_frames,ui_fps,");
    for (int i = 0; i < GROUPS; i++) {
        const char *g = group_names[i];
        fprintf(out, "%s_blocks,%s_late,%s_mean_us,%s_max_us,%s_wait_us,%s_events_us,%s_split_us,%s_render0_us,%s_mixdown_us,",
                g, g, g, g, g, g, g, g, g);
        fprintf(out, "%s_dispatch_us,%s_apply_us,%s_late_dispatch_us,%s_late_apply_us,%s_late_render0_us,",
                g, g, g, g, g);
        fprintf(out, "%s_weight0,%s_weight1,%s_late_weight0,%s_late_weight1,", g, g, g, g);
    }
    for (int i = 0; i < 2; ++i) {
        const char *g = i ? "pitched" : "rhythm";
        fprintf(out, "%s_blocks,%s_late,%s_starts,%s_queued,%s_mean_us,%s_dispatch_us,%s_apply_us,%s_render0_us,",
                g, g, g, g, g, g, g, g);
    }
    fprintf(out, "ui_update_ms,ui_sync_ms,ui_left_ms,ui_right_ms,ui_bottom_ms,ui_submit_ms,ui_cache_frames,"
                 "ui_backdrop_ms,ui_scope_ms,ui_bursts_ms,ui_overlay_ms,reverb_us,core_report\n");
    for (int k = 0; k < CASES; ++k) {
#ifdef __3DS__
        perf_ui_begin(k + 1, CASES, cases[k].name, cases[k].extra & VISUAL, cases[k].extra & STEREO, path_for_display);
#endif
        printf("%2d/%d %-12s ", k + 1, CASES, cases[k].name);
        fflush(stdout);
        engine_batch_begin();
        bool ok = configure(&cases[k]);
        if (ok) __atomic_store_n(&remaining, WARM + COUNT, __ATOMIC_RELEASE);
        engine_batch_end();
        if (!ok) return "Sample allocation failed";
        u64 start = svcGetSystemTick();
        int ui_frames = 0;
#ifdef __3DS__
        PerfFrame ui = {0};
#endif
        while (__atomic_load_n(&remaining, __ATOMIC_ACQUIRE)) {
            if (!poll()) return "Stopped by user";
#ifdef __3DS__
            int left = __atomic_load_n(&remaining, __ATOMIC_ACQUIRE);
            if ((cases[k].extra & VISUAL) && left && left <= COUNT) {
                ++ui_frames;
                PerfFrame f = perf_ui_last_frame();
                ui.update += f.update;
                ui.sync += f.sync;
                ui.left += f.left;
                ui.right += f.right;
                ui.bottom += f.bottom;
                ui.submit += f.submit;
                ui.cached += f.cached;
                ui.layers.backdrop += f.layers.backdrop;
                ui.layers.scope += f.layers.scope;
                ui.layers.bursts += f.layers.bursts;
            }
#endif
            if (svcGetSystemTick() - start > 60ULL * SYSCLOCK_ARM11) return "Audio timeout";
        }
        qsort(ticks, COUNT, sizeof(*ticks), by_ticks);
        EnginePerf p = result;
        if (p.w_blocks != COUNT) return "Counter mismatch";
        // The host sink has no DSP queue. Use -1 for unavailable fields.
        int late = -1, cb = -1, wake = -1;
        double hook = -1;
#ifdef __3DS__
        hook = p.w_hook * budget;
        late = (int)gaps;
        cb = (int)diag.callback_gap_us;
        wake = (int)diag.wake_gap_us;
#endif
        printf("%5.1f%%  %4lu over", p.w_total * 100, (unsigned long)p.w_over);
        if (late >= 0) printf(" %3d gaps", late);
        printf("\n");
        fprintf(out, "7,%s,%s,%d,%d,%d,%d,%d,%.2f,%.2f,%.2f,%.2f,%.2f,%.2f,%lu,%d,%lu,%.2f,%.2f,%.2f,%.2f,%.2f,%.2f,%.2f,%.5f,%d,%d,",
            PLATFORM, cases[k].name, engine_sample_rate(), engine_block_frames(), engine_core1_limit(),
            engine_two_cores(), COUNT, budget, p.w_total * budget, us * ticks[COUNT / 2],
            us * ticks[COUNT * 95 / 100], us * ticks[COUNT * 99 / 100], us * ticks[COUNT - 1],
            (unsigned long)p.w_over, late, (unsigned long)stalls, p.w_core0 * budget, p.w_core1 * budget,
            p.w_fill * budget, hook, p.wait_max * budget, p.w_weight, p.share * 100, peak, cb, wake);
        double scale = us / COUNT;
        double elapsed = (measure_end - measure_start) * us / 1000.0;
        fprintf(out, "%.2f,%.2f,%.2f,%.2f,%.2f,%.2f,%.2f,%.2f,%.2f,%.2f,",
                timing.wait * scale, timing.merge * scale, timing.events * scale,
                timing.split * scale, timing.render * scale, timing.tape * scale,
                timing.punch * scale, timing.fx * scale, timing.tail * scale, timing.stats * scale);
#ifdef __3DS__
        double per_buffer = us / (timing.submissions ? timing.submissions : 1);
        fprintf(out, "%.2f,%.2f,", timing.flush * per_buffer, (timing.submit - timing.flush) * per_buffer);
        fprintf(out, "%.2f,%u,%u,%u,%u,%u,%u,%u,%u,",
                timing.submit * per_buffer,
                (unsigned)diag.queue_us, (unsigned)diag.fill_us, (unsigned)timing.pre_checks,
                (unsigned)timing.pre_empty, (unsigned)timing.pre_min, (unsigned)edges,
                (unsigned)dry_frames, (unsigned)diag.callbacks);
#else
        fprintf(out, "-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,");
#endif
        fprintf(out, "%.2f,%d,%.2f,", elapsed, ui_frames, elapsed > 0 ? ui_frames * 1000.0 / elapsed : 0);
        for (int i = 0; i < GROUPS; i++) {
            const Group *g = &groups[i];
            double u = g->n ? us / g->n : 0;
            fprintf(out, "%u,%u,%.2f,%.2f,%.2f,%.2f,%.2f,%.2f,%.2f,",
                    (unsigned)g->n, (unsigned)g->late, g->total * u, g->max * us, g->wait * u,
                    g->events * u, g->split * u, g->render * u, g->mixdown * u);
            const double ul = g->late ? us / g->late : 0;
            fprintf(out, "%.2f,%.2f,%.2f,%.2f,%.2f,", g->dispatch * u, g->apply * u,
                    g->late_dispatch * ul, g->late_apply * ul, g->late_render * ul);
            // Exact sums allow comparisons against just the on-time blocks.
            fprintf(out, "%lu,%lu,%lu,%lu,", (unsigned long)g->weight0, (unsigned long)g->weight1,
                    (unsigned long)g->late_weight0, (unsigned long)g->late_weight1);
        }
        for (int i = 0; i < 2; ++i) {
            const Attack *a = &attacks[i];
            const double u = a->n ? us / a->n : 0;
            fprintf(out, "%lu,%lu,%lu,%lu,%.2f,%.2f,%.2f,%.2f,", (unsigned long)a->n,
                    (unsigned long)a->late, (unsigned long)a->starts, (unsigned long)a->queued,
                    a->total * u, a->dispatch * u, a->apply * u, a->render * u);
        }
#ifdef __3DS__
        if (ui_frames) {
            double ms = us / (1000 * ui_frames);
            fprintf(out, "%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%u,", ui.update * ms, ui.sync * ms,
                    ui.left * ms, ui.right * ms, ui.bottom * ms, ui.submit * ms, ui.cached);
            const uint64_t overlay = ui.left + ui.right - ui.layers.backdrop - ui.layers.scope - ui.layers.bursts;
            fprintf(out, "%.3f,%.3f,%.3f,%.3f,", ui.layers.backdrop * ms, ui.layers.scope * ms,
                    ui.layers.bursts * ms, overlay * ms);
        } else
#endif
            fprintf(out, "-1,-1,-1,-1,-1,-1,0,-1,-1,-1,-1,");
        fprintf(out, "%.2f,\"%s\"\n", timing.reverb * scale, engine_core_report());
        if (fflush(out) || ferror(out)) return "CSV write failed";
    }
    return "Finished";
}

#ifdef __3DS__
int main(void) {
    gfxInitDefault();
    perf_ui_init();
    puts("VIBE PERF   /   3DS audio test\nKeep volume low. START stops the run.");
    mkdir("sdmc:/3ds", 0777);
    mkdir("sdmc:/3ds/vibe-perf", 0777);
    char path[64];
    FILE *out = NULL;
    for (int i = 1; i < 1000; ++i) {
        snprintf(path, sizeof(path), "sdmc:/3ds/vibe-perf/v7-%03d.csv", i);
        struct stat st;
        if (stat(path, &st) == 0) continue;
        out = fopen(path, "w");
        break;
    }
#else
int main(int argc, char **argv) {
    if (argc != 2) return 2;
    const char *path = argv[1];
    FILE *out = fopen(path, "w");
#endif
    const char *msg = "Cannot open CSV";
    if (out) {
        printf("%s\n", path);
        engine_init();
        seq_init(play_note);
        printf("CPU request %d%%   Core 1 worker %s\n", engine_core1_limit(), engine_two_cores() ? "yes" : "no");
        if (!prepare()) msg = "Memory allocation failed";
        else if (!audio_out_init()) msg = audio_out_error();
        else {
            msg = run(out, path);
            audio_out_exit();
        }
        if (fclose(out)) msg = "CSV close failed";
        engine_exit();
        tape_exit();
    }
    puts(msg);
#ifdef __3DS__
    perf_ui_end(msg, path);
    while (poll()) {}
    perf_ui_exit();
    gfxExit();
#endif
    return strcmp(msg, "Finished") != 0;
}
