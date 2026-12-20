// Draw the production scope, reactive top scene and MIX page from the
// benchmark score. No core_init, file browsing, autosave or song loading.
#include <3ds.h>
#include <math.h>
#include <stdio.h>
#include "perf_ui.h"
#include "core.h"
#include "ui.h"
#include "ui_style.h"
#include "shapes.h"

static C3D_RenderTarget *top, *right, *bottom;
static bool drawing, dual;
static uint32_t last_step;
static char title[48];
static PerfFrame last_frame;
PerfLayers perf_layers;
PerfFrame perf_ui_last_frame(void) { return last_frame; }

static void begin(C3D_RenderTarget *target) {
    C2D_TargetClear(target, rgba(0x161731, 255));
    C2D_SceneBegin(target);
}

static void card(const char *path, bool done) {
    AudioStats stats = {0};
    ui_update(&g_app, &stats);
    C3D_FrameBegin(C3D_FRAME_SYNCDRAW);
    begin(top);
    ui_text(200, 46, 0.65f, rgba(0x8BF8DB, 255), C2D_AlignCenter, "VIBE PERF   /   V6");
    ui_text(200, 99, 0.52f, rgba(0xFFFFFF, 255), C2D_AlignCenter, "%s", title);
    ui_text(200, 158, 0.4f, rgba(0xFFCD63, 255), C2D_AlignCenter, "%s", path);
    begin(bottom);
    ui_text(160, 61, 0.48f, rgba(0xFFFFFF, 255), C2D_AlignCenter,
            done ? "START to close" : "Audio only   /   static display");
    ui_text(160, 115, 0.4f, rgba(0x8BF8DB, 255), C2D_AlignCenter,
            done ? "Completed rows saved to SD" : "Keep volume low. START stops.");
    C3D_FrameEnd(0);
}

void perf_ui_init(void) {
    gfxSet3D(true);
    C3D_Init(C3D_DEFAULT_CMDBUF_SIZE);
    C2D_Init(16384);
    C2D_Prepare();
    top = C2D_CreateScreenTarget(GFX_TOP, GFX_LEFT);
    right = C2D_CreateScreenTarget(GFX_TOP, GFX_RIGHT);
    bottom = C2D_CreateScreenTarget(GFX_BOTTOM, GFX_LEFT);
    ui_init();
    g_app.page = PAGE_MIX;
    g_app.mix_strip = g_app.mix_grab = g_app.part_hold = -1;
    g_app.fx.tape_speed = 1;
    g_app.parts[0].sound = g_app.sound = 0;
    g_app.parts[0].patch = g_app.patch = 10;
    g_app.parts[1].sound = 1;
    g_app.parts[1].patch = 128;
    g_app.parts[2].sound = sound_sampler_index();
    g_app.pattern.len = SEQ_STEPS;
}

void perf_ui_begin(int index, int total, const char *name, bool visual, bool stereo, const char *path) {
    // Only called from run(), after audio_out_init() succeeded. This
    // harness skips core_init(), which normally sets the app's audio flag.
    g_app.audio_ok = true;
    drawing = visual;
    dual = stereo;
    snprintf(title, sizeof(title), "%02d / %02d    %s", index, total, name);
    if (!drawing) card(path, false);
    last_step = 0;
}

void perf_ui_strip(int i, MixStrip strip) { g_app.mix[i] = strip; }

bool perf_ui_frame(void) {
    if (!drawing) return false;
    uint64_t start = svcGetSystemTick();
    AudioStats stats = audio_out_stats();
    int16_t scope[SCOPE_POINTS];
    audio_out_scope(scope);
    g_app.frame++;
    g_app.seq = seq_status();
    seq_snapshot(&g_app.pattern);
    g_app.tape = tape_status();
    g_app.fx = fx_state();
    for (int i = 0; i < MIX_STRIPS; i++) {
        float v = sqrtf(mixer_peak(i) * 0.1f);
        g_app.mix_meter[i] = fmaxf(fminf(1, v), g_app.mix_meter[i] * 0.88f);
    }
    if (last_step != g_app.seq.fired) {
        last_step = g_app.seq.fired;
        ui_seq_struck(g_app.seq.step % MUSIC_KEYS, true);
        if (!(g_app.seq.step % 4)) ui_seq_struck(3, false);
    }
    ui_update(&g_app, &stats);
    uint64_t updated = svcGetSystemTick();
    C3D_FrameBegin(C3D_FRAME_SYNCDRAW);
    uint64_t synced = svcGetSystemTick();
    bool cached = ui_mix_prepare(&g_app);
    perf_layers = (PerfLayers){0};
    uint64_t prepared = svcGetSystemTick();
    begin(top);
    ui_draw_top(&g_app, &stats, scope, dual ? -1 : 0);
    uint64_t left = svcGetSystemTick();
    if (dual) {
        begin(right);
        ui_draw_top(&g_app, &stats, scope, 1);
    }
    uint64_t right_eye = dual ? svcGetSystemTick() : left;
    begin(bottom);
    ui_draw_bottom(&g_app);
    sh_rect(86, 0, 148, 19, rgba(0x161731, 255));
    ui_text(160, 1, 0.37f, rgba(0xFFFFFF, 255), C2D_AlignCenter, "%s", title);
    uint64_t drawn = svcGetSystemTick();
    C3D_FrameEnd(0);
    last_frame = (PerfFrame){updated - start, synced - updated, left - prepared,
                            right_eye - left, drawn - right_eye + (prepared - synced),
                            svcGetSystemTick() - drawn, cached, perf_layers};
    return true;
}

void perf_ui_end(const char *message, const char *path) {
    drawing = false;
    snprintf(title, sizeof(title), "%s", message);
    card(path, true);
}

void perf_ui_exit(void) {
    ui_exit();
    C2D_Fini();
    C3D_Fini();
}
