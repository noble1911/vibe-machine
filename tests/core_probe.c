// core_probe -- the app's actions (core.c) with the real engine and
// sequencer and no screen: what the 3DS UI and the phone UI both stand on.
// Built against android/shim's 3ds.h, whose locks and threads are pthreads.
#include <math.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#include "click.h"
#include "core.h"
#include "engine.h"
#include "grooves.h"
#include "riffs.h"
#include "mic.h"
#include "storage.h"
#include "studio.h"
#include "wav.h"
#include "ui.h"

static int s_fails;
#define CHECK(ok, ...)                            \
    do {                                          \
        const bool ok_ = (ok);                    \
        printf("%s  ", ok_ ? "PASS" : "FAIL");    \
        printf(__VA_ARGS__);                      \
        printf("\n");                             \
        if (!ok_) s_fails++;                      \
    } while (0)

// ------------------------------------------- what the front ends provide
static int s_theme;
void ui_key_struck(int key, PlayMode mode) { (void)key, (void)mode; }
void ui_seq_struck(int key, bool drum) { (void)key, (void)drum; }
void ui_set_theme(int index) { s_theme = index; }
int ui_theme_count(void) { return 9; }
const char *ui_theme_name(int index) {
    static const char *const kName[9] = {"A", "B", "C", "D", "E", "F", "G", "H", "I"};
    return kName[index];
}
bool audio_out_init(void) { return true; }
void audio_out_exit(void) {}
void audio_out_capture(bool on) { (void)on; }
int audio_out_capture_read(int16_t *out, int max) { return (void)out, (void)max, 0; }
uint32_t audio_out_capture_dropped(void) { return 0; }
// The microphone hears a tone, s_mic_secs of it.
static bool s_mic_on;
static float s_mic_secs, s_mic_hz;
bool mic_init(void) { return true; }
void mic_exit(void) {}
void mic_start(int max_frames) { (void)max_frames, s_mic_on = true; }
bool mic_poll(void) { return true; }
int16_t *mic_stop(int *frames) {
    static int16_t take[MIC_MAX_FRAMES];
    s_mic_on = false;
    *frames = (int)(s_mic_secs * SAMPLER_RATE);
    for (int i = 0; i < *frames; i++) take[i] = (int16_t)(20000 * sinf(i * 6.2832f * s_mic_hz / SAMPLER_RATE));
    return take;
}
bool mic_recording(void) { return s_mic_on; }
float mic_level(void) { return 0; }
int mic_frames(void) { return 0; }

// The sound, on a thread of its own as in the app: engine.c holds a call
// from the UI back until the audio thread reaches a safe point, so on one
// thread they'd wait for each other.
static volatile bool s_quit;
static pthread_mutex_t s_m = PTHREAD_MUTEX_INITIALIZER;
static double s_sum;
static long s_n;
static SeqClock s_clk;
static void safe_point(void) {
    seq_advance(engine_block_frames(), engine_sample_rate());
    s_clk = seq_clock();
}
static void probe_wait(void) {
#ifdef __MSYS__
    // A 200 us nanosleep can take a full Windows timer tick per audio block.
    // Yield alone lets audio race through an entire shot while the UI
    // is descheduled. Keep the same minimum delay as the POSIX probe.
    u64 until = svcGetSystemTick() + SYSCLOCK_ARM11 / 5000;
    do { sched_yield(); } while (svcGetSystemTick() < until);
#else
    svcSleepThread(200000);
#endif
}

static void *audio(void *arg) {
    while (!s_quit) {
        static int16_t out[1024];
        const int frames = engine_block_frames();
        memcpy(out, engine_render_block(safe_point), (size_t)frames * 4);
        tape_clock(s_clk.bpm, s_clk.playing, s_clk.fired, s_clk.step, s_clk.bars);
        if (s_clk.over) tape_song_over();
        tape_row(s_clk.tapes_off, s_clk.top ? TAPE_ROW_TOP : s_clk.row ? TAPE_ROW_START : TAPE_ROW_SAME);
        tape_play_block(out, frames, engine_sample_rate());
        tape_record_block(out, frames);
        mix_play_block(out, frames, engine_sample_rate());
        click_block(out, frames, engine_sample_rate(), &s_clk);
        pthread_mutex_lock(&s_m);
        for (int i = 0; i < engine_block_frames() * 2; i++, s_n++) s_sum += (double)out[i] * out[i];
        pthread_mutex_unlock(&s_m);
        probe_wait();
    }
    return arg;
}

// Frames of the app, each with at least a frame's worth of sound; returns
// how loud it was.
static float run(int frames) {
    pthread_mutex_lock(&s_m);
    s_sum = 0, s_n = 0;
    pthread_mutex_unlock(&s_m);
    for (int f = 1; f <= frames; f++) {
        core_frame_begin();
        core_frame_end();
        core_run_job();
        for (long n = 0; n < (long)f * (engine_sample_rate() / 60) * 2;) {
            probe_wait();
            pthread_mutex_lock(&s_m);
            n = s_n;
            pthread_mutex_unlock(&s_m);
        }
    }
    pthread_mutex_lock(&s_m);
    const float rms = (float)sqrt(s_sum / (double)s_n);
    pthread_mutex_unlock(&s_m);
    return rms;
}

static int count_notes(const SeqPattern *p, int part) {
    int n = 0;
    for (int i = 0; i < p->count; i++) n += p->notes[i].part == part;
    return n;
}
static void record(int part, float secs, float hz) {
    switch_part(part);
    select_sound(sound_sampler_index());
    s_mic_secs = secs, s_mic_hz = hz;
    mic_begin();
    run(3);
    mic_end();
}
static bool about(float a, float b) { return fabsf(a - b) < 0.02f; }

// A saved state as it was written before each part had a take of its own:
// cut off there, and with `part` on the SAMPLE sound.
static void make_old(const char *path, int part) {
    static SaveState st;
    static uint8_t f[32768];
    if (!storage_load(path, &st)) return;
    const int32_t marker = 0x5A17, old = SOUND_OLD_SAMPLE;  // (storage.c can't write the old number any more)
    st.parts[part].sound = marker;
    storage_save(path, &st);
    FILE *in = fopen(path, "rb");
    if (fread(f, 1, sizeof(f), in) < 100) f[0] = 0;
    fclose(in);
    uint16_t len;
    memcpy(&len, f + 6, 2);
    len -= PARTS * (9 + 4 * (SAMPLER_MAX_SLICES - 1)) + 4 * (1 + MIX_KNOBS) + 4 + SHOT_PADS * (SHOT_NAME_MAX + 1 + 14) + 2 * 8 * SEQ_SLOTS;  // (and the SHOTS after them)
    memcpy(f + 6, &len, 2);
    for (int i = 8; i + 4 <= 8 + len; i++)
        if (memcmp(f + i, &marker, 4) == 0) memcpy(f + i, &old, 4);
    uint32_t h = 2166136261u;
    for (int i = 0; i < len; i++) h = (h ^ f[8 + i]) * 16777619u;
    memcpy(f + 8 + len, &h, 4);
    FILE *out = fopen(path, "wb");
    fwrite(f, 1, 8 + (size_t)len + 4, out);
    fclose(out);
}
static int wav_peak(const char *path) {
    static int16_t b[SAMPLER_MAX_FRAMES];
    int rate, n = wav_read(path, b, SAMPLER_MAX_FRAMES, &rate), top = 0;
    for (int i = 0; i < n; i++) top = abs(b[i]) > top ? abs(b[i]) : top;
    return top;
}

static int part_notes(int part) { return count_notes(&g_app.pattern, part); }

static bool studio_name(char *out, const char *hint) {
    (void)hint;
    strcpy(out, "TEST BOARD");
    return true;
}

static void stylus(int x, int y, int end_x, int end_y) {
    studio_press(x, y, studio_name);
    studio_move(x, y);
    studio_move(end_x, end_y);
    studio_lift();
}
static void tap_board(int x, int y) { stylus(x, y, x, y); }

static void studio_checks(void) {
    Crew other = g_app.crew[0];
    Crew *c = part_crew();
    const Crew original = *c;
    studio_enter(false);
    CHECK(g_studio.page == ST_GRAPH && !memcmp(c, &original, sizeof(*c)), "opening MY SYNTHS preserves phone coordinates");
    float x, y;
    studio_pad_pos(118, 56, &x, &y);
    CHECK(x == 0 && y == 1, "MY SYNTHS reaches the top of the pad below the editor buttons");
    studio_pad_pos(308, 148, &x, &y);
    CHECK(x == 1 && y == 0, "MY SYNTHS reaches the bottom right of the pad");
    tap_board(270, 220);
    stylus(20, 216, 300, 60);
    CHECK(g_app.macro[0] == 1 && g_app.macro[1] == 1, "the large XY pad reaches both maxima");
    tap_board(25, 16);
    tap_board(32, 220);  // NEW
    CHECK(crew_count(c) == 3 && c->wires == 1, "studio starts with a wired wave");
    tap_board(80, 12);
    tap_board(42, 133);  // FILTER
    CHECK(c->one[3].kind == CR_FILTER && g_studio.page == ST_GRAPH, "the picker adds a filter");
    stylus(66, 114, 94, 114);
    CHECK(crew_find_wire(c, 2, 0, 3) >= 0, "dragging OUT to IN");
    tap_board(254, 114);
    tap_board(146, 114);
    CHECK(crew_find_wire(c, 3, 0, 0) >= 0, "two taps, starting at the speaker input");
    stylus(66, 67, 94, 114);
    CHECK(crew_find_wire(c, CREW_PAD, 1, 3) >= 0, "the pad's Y output has its own port");
    tap_board(120, 114);
    const float before = c->one[3].knob[0];
    stylus(80, 92, 244, 92);
    CHECK(c->one[3].knob[0] == 1.0f, "a slider reaches its endpoint");
    tap_board(18, 15);
    tap_board(230, 12);
    CHECK(c->one[3].knob[0] == before, "one undo for the whole slider gesture");
    tap_board(290, 12);
    CHECK(c->one[3].knob[0] == 1.0f, "redo restores the edit");
    stylus(120, 114, 40, 114);
    CHECK(g_studio.cell[3] == 4 && g_studio.cell[2] == 5 && c->wires == 4, "swapping creatures preserves connections");
    tap_board(196, 219);
    tap_board(132, 80);
    stylus(64, 217, 146, 217);
    CHECK(c->wire[1].amount == 0.5f, "wire list changes just the selected amount");
    tap_board(282, 217);
    CHECK(c->wires == 3 && crew_find_wire(c, 2, 0, 3) < 0, "cut the selected wire");
    tap_board(18, 15);
    tap_board(80, 12);
    tap_board(225, 203);  // STEPPER
    int cell = g_studio.cell[4];
    tap_board(studio_x(cell), studio_y(cell));
    CHECK(c->one[4].lock, "the stepper starts in sync");
    tap_board(270, 47);
    tap_board(24, 219);
    tap_board(293, 128);
    CHECK(c->one[4].kind == CR_STEPPER && !c->one[4].lock && !c->one[4].step[0] && c->one[4].step[7] == 255,
          "stepper sync and first and last bars");
    tap_board(20, 15);
    tap_board(175, 12);
    CHECK(synth_named("TEST BOARD") && synth_kept(), "the studio writes a reusable synth");
    tap_board(175, 12);
    CHECK(g_studio.page == ST_CONFIRM && g_studio.prompt == ST_REPLACE, "saving over a synth needs confirmation");
    tap_board(65, 152);
    tap_board(125, 12);
    tap_board(300, 12);
    tap_board(275, 216);
    CHECK(g_studio.page == ST_LIST && g_studio.selected == -1, "paging cannot delete a hidden selection");
    tap_board(240, 12);
    tap_board(60, 52);
    tap_board(275, 216);
    CHECK(g_studio.page == ST_CONFIRM && g_studio.prompt == ST_DELETE, "delete asks first");
    tap_board(195, 153);
    CHECK(!synth_named("TEST BOARD") && !strcmp(c->name, "TEST BOARD"), "deleting from the list leaves the part intact");
    tap_board(20, 15);
    tap_board(20, 15);
    CHECK(g_studio.page == ST_CLOSED && !memcmp(&other, &g_app.crew[0], sizeof(other)), "done, other parts unchanged");
    *c = original;
    crew_apply();
}

static void viewport_checks(void) {
    static AppState view;
    view.pattern.len = 4 * SEQ_STEPS;
    bool ok = true;
    for (int zoom = 0; zoom <= 1; zoom++) {
        view.seq_zoom = zoom;
        for (int cells = 12; cells <= 32; cells += 4) {
            int at = 0;
            do {
                ok &= visible_start(&view, cells) == at;
                at += visible_cells(&view, cells);
                next_seq_view(&view);
            } while (at < 4 * cells);
            ok &= !view.bar_page && !view.seq_second && at == 4 * cells;
        }
    }
    CHECK(ok, "full and half-bar views cover a four-bar pattern once, including triplets and 32nds");
}

static bool riff_button(int action, const char *label) {
    RiffLayout layout;
    riffs_layout(&layout, true);
    for (int i = 0; i < layout.count; i++)
        if (layout.cells[i].action == action && (!label || !strcmp(layout.cells[i].label, label))) return true;
    return false;
}

// A middle page needs both arrows, plus Undo and (on 3DS) Done. Exercise
// the actual layouts as well as the navigation, including the return trip.
static bool riff_page_ok(int page, int kind, bool close_button) {
    RiffLayout layout;
    riffs_layout(&layout, close_button);
    int picks = 0, tracks = 0, filters = 0;
    bool prev = false, next = false, undo = false, done = false;
    if (layout.count > RIFF_CELLS) return false;
    for (int i = 0; i < layout.count; i++) {
        const RiffCell *c = &layout.cells[i];
        if (c->x < 0 || c->y < 0 || c->x + c->w > 320 || c->y + c->h > 216) return false;
        prev |= c->action == RF_PREV;
        next |= c->action == RF_NEXT;
        undo |= c->action == RF_UNDO;
        done |= c->action == RF_CLOSE;
        if (c->action >= RF_TRACK && c->action < RF_KIND && c->detail[0]) tracks++;
        if (c->action >= RF_KIND && c->action < RF_PICK) filters++;
        if (c->action < RF_PICK) continue;
        const int slot = c->action - RF_PICK;
        if (slot >= RIFF_PAGE || strcmp(c->label, groove_name(page, kind * GROOVES_PER_KIND + slot))) return false;
        const RiffPreview *m = c->preview;
        if (!m || (m->width != 16 && m->width != RIFF_COLUMNS)) return false;
        int dots = 0;
        for (int s = 0; s < m->width; s++) {
            dots |= m->dots[s];
            if (m->held[s] & ~m->dots[s]) return false;
            if (kind == GROOVE_DRUMS && m->held[s]) return false;
        }
        if (!dots || dots >= (1 << RIFF_ROWS)) return false;
        picks |= 1 << slot;
    }
    return picks == (1 << RIFF_PAGE) - 1 && tracks == PARTS + 1 &&
           filters == (kind == GROOVE_DRUMS ? 0 : GROOVE_KINDS - 1) &&
           prev == (page > 0) && next == (page < GROOVE_GENRES - 1) && undo && done == close_button;
}

static void browser_checks(void) {
    for (int k = 0; k < GROOVE_KINDS; k++) {
        riffs_open(k == GROOVE_DRUMS ? PARTS : k - 1);
        riffs_tap(RF_FACTORY);
        riffs_tap(RF_GENRES);
        riffs_tap(RF_ALL);
        bool ok = true;
        const int last = GROOVE_GENRES - 1;
        for (int step = 0; step <= 2 * last; step++) {
            const int page = step <= last ? step : 2 * last - step;
            ok &= riff_page_ok(page, k, true);
            ok &= riff_page_ok(page, k, false);
            if (step < 2 * last) riffs_tap(step < last ? RF_NEXT : RF_PREV);
        }
        CHECK(ok, "All Genres, %s, both layouts and all previews forward and back", groove_kind_name(k));
    }
    riffs_tap(RF_GENRES);
    riffs_tap(RF_GENRE);
}

static void riff_checks(void) {
    browser_checks();
    // Walk the same actions as both screens. Give the source a hidden bar,
    // other parts, a slide and timing offsets to catch accidental copies.
    seq_set_song(false);
    seq_clear();
    SeqPattern src = {.len = 16, .count = 3, .accents = 4};
    src.notes[0] = (SeqRollNote){2, 47, 5, 133, 1, SEQ_NOTE_SLIDE | (3 << SEQ_NOTE_LATE_SHIFT)};
    src.notes[1] = (SeqRollNote){5, 68, 1, 90, 2, 0};
    src.notes[2] = (SeqRollNote){20, 40, 1, 80, 1, 0};
    src.drums[2] = 3;
    src.ghost[2] = 2;
    src.late[2] = 3;
    src.again[2] = 12;
    seq_set_pattern(&src);
    riffs_open(PARTS);
    CHECK(!riff_button(RF_KIND + GROOVE_BASS, NULL) && riff_button(RF_PICK, "FOUR TO THE FLOOR"), "drums show only beats");
    riffs_tap(RF_GENRES);
    riffs_tap(RF_GENRE + 3);
    CHECK(riff_button(RF_PICK, "2-STEP") && riff_button(RF_PICK + 3, "SIDE STREET"), "direct genre picker reaches UK garage");
    riffs_tap(RF_SAVE);
    riffs_tap(RF_TRACK);
    CHECK(!riff_button(RF_NAME, NULL) && riffs_tap(RF_NAME) == RIFF_STAY, "empty track cannot be saved");
    riffs_tap(RF_TRACK + 1);
    riffs_tap(RF_KIND + GROOVE_BASS);
    CHECK(riffs_tap(RF_NAME) == RIFF_KEYBOARD, "naming a single part");
    seq_clear();
    riffs_named("low../roll");
    CHECK(storage_exists(RIFF_ROOT "/LOW ROLL.vmr") && riff_button(RF_PICK, "LOW ROLL"), "clean filename, library opens on saved riff");
    riffs_tap(RF_GENRES);
    riffs_tap(RF_GENRE);
    CHECK(!riff_button(RF_PICK, NULL), "saved riffs respect genre filter");
    riffs_tap(RF_GENRES);
    riffs_tap(RF_GENRE + 3);
    riffs_tap(RF_TRACK + PARTS);
    CHECK(!riff_button(RF_PICK, NULL), "a melody cannot be loaded onto drums");
    seq_set_pattern(&src);
    riffs_tap(RF_SAVE);
    riffs_named("BEAT");
    CHECK(riff_button(RF_PICK, "BEAT"), "beat saved and shown under drums");
    riffs_tap(RF_SAVE);
    riffs_named("LOW ROLL");
    CHECK(riff_button(RF_REPLACE, NULL), "reusing a name needs confirmation");
    riffs_tap(RF_BACK);
    riffs_tap(RF_BACK);

    SeqPattern dst = {.len = 32, .count = 2, .accents = 1};
    dst.notes[0] = (SeqRollNote){0, 60, 4, 170, 0, 0};
    dst.notes[1] = (SeqRollNote){1, 75, 1, 225, 2, 0};
    dst.drums[0] = dst.fx[4] = dst.punch[7] = dst.shots[9] = 1;
    seq_set_pattern(&dst);
    switch_part(2);
    const int sound = g_app.sound;
    const int bpm = seq_status().bpm;
    g_app.groove_sounds = true;
    riffs_tap(RF_TRACK + 2);
    riffs_tap(RF_KIND + GROOVE_BASS);
    CHECK(riffs_tap(RF_PICK) == RIFF_TRACK, "a saved bass can go to part three");
    run(1);
    CHECK(!strcmp(riffs_info(2).name, "LOW ROLL"), "saved riff name follows the destination part");
    SeqPattern p;
    seq_snapshot(&p);
    CHECK(p.count == 3 && p.notes[1].part == 2 && p.notes[1].pitch == 47 && p.notes[1].step == 2 &&
          p.notes[1].flags == src.notes[0].flags && p.notes[1].len == 5 && p.notes[1].vel == 133 &&
          p.notes[2].step == 18, "one-bar snapshot repeats with slides, velocity and late starts");
    CHECK(p.notes[0].pitch == 60 && p.drums[0] && p.accents == 1 && p.fx[4] && p.punch[7] && p.shots[9] &&
          g_app.sound == sound && seq_status().bpm == bpm, "other parts, drums, sound, tempo and automation unchanged");
    riffs_tap(RF_TRACK + PARTS);
    riffs_tap(RF_PICK);
    seq_snapshot(&p);
    CHECK(p.count == 3 && p.notes[1].pitch == 47 && !p.drums[0] && p.drums[2] == 3 && p.ghost[18] == 2 &&
          p.late[18] == 3 && p.again[18] == 12 && p.accents == (4 | (4ull << 16)), "beats carry ghosts, rolls, timing and accents only");
    riffs_tap(RF_UNDO);
    riffs_tap(RF_UNDO);
    seq_snapshot(&p);
    CHECK(!memcmp(&p, &dst, sizeof(p)), "two undos restore the entire original pattern");

    riffs_tap(RF_TRACK + 2);
    dst.count = SEQ_NOTES;
    for (int i = 0; i < dst.count; i++) dst.notes[i] = (SeqRollNote){i % 32, 40 + i / 32, 1, 140, 0, 0};
    seq_set_pattern(&dst);
    CHECK(riffs_tap(RF_PICK) == RIFF_STAY, "a riff that would overflow is rejected");
    seq_snapshot(&p);
    CHECK(!memcmp(&p, &dst, sizeof(p)), "no truncation or partial replacement");
    FILE *bad = fopen(RIFF_ROOT "/LOW ROLL.vmr", "wb");
    if (bad) {
        fputs("VMR1", bad);
        fclose(bad);
    }
    seq_clear();
    CHECK(bad && riffs_tap(RF_PICK) == RIFF_STAY && !riff_button(RF_PICK, NULL), "damaged file is rejected and removed from the list");
    seq_snapshot(&p);
    CHECK(!p.count, "invalid load changes no notes");

    bool sounds = true;
    for (int g = 0; g < GROOVE_GENRES; g++)
        for (int i = GROOVES_PER_KIND; i < GROOVES; i++) {
            bool found = false;
            for (int k = 0; k < sound_count(); k++) found |= !strcmp(sound_get(k)->name, groove_sound(g, i));
            sounds &= found;
        }
    CHECK(sounds, "all melodic riff sound names resolve to real instruments");
    g_app.groove_sounds = false;
    switch_part(0);
    const int bass = GROOVE_BASS * GROOVES_PER_KIND;
    groove_pick(3, bass + 3);
    groove_pick(3, bass + 1);
    undo_step(false);
    run(1);
    CHECK(!strcmp(riffs_info(0).name, "ELASTIC"), "undo restores the previous riff name");
    undo_step(true);
    run(1);
    CHECK(!strcmp(riffs_info(0).name, groove_name(3, bass + 1)), "redo restores the replacement riff name");
}

int main(void) {
    viewport_checks();
    if (system("rm -rf build/core && mkdir -p build/core")) return 1;
    setvbuf(stdout, NULL, _IOLBF, 0);
    core_init();
    pthread_t thread;
    pthread_create(&thread, NULL, audio, NULL);
    run(2);
    CHECK(g_app.part == 0 && g_app.sound == 0, "starts on part 1's JUNO");
    CHECK(g_app.page == PAGE_HOME && g_app.home == HOME_MENU, "...and on HOME");
    g_app.page = PAGE_SOUND;

    const float quiet = run(20);
    source_press(0, 0);
    const float loud = run(20);
    CHECK(loud > quiet + 100, "a key sounds (%.0f -> %.0f)", quiet, loud);
    CHECK(source_key(0) == 0 && g_app.key_lit[0], "...and is held, and lit");
    source_release(0);
    run(2);
    CHECK(source_key(0) == -1 && !g_app.key_lit[0], "let go: it isn't");

    // Ten fingers, each its own note.
    for (int f = 0; f < FINGERS; f++) {
        const int note = music_degree_note(f);
        source_play(SOURCE_FINGER(f), f % MUSIC_KEYS, PLAY_NOTE, &note, 1);
    }
    run(5);
    bool all = true;
    for (int f = 0; f < FINGERS; f++) {
        const int p = music_degree_note(f);
        all = all && (g_app.live_pitch[p >> 3] >> (p & 7)) & 1;
    }
    CHECK(all, "ten fingers hold ten notes");
    release_all();
    run(60);

    select_sound(2);
    set_macro(0, 0.9f);
    select_sound(3);
    select_sound(2);
    CHECK(g_app.sound == 2 && fabsf(g_app.macro[0] - 0.9f) < 0.02f, "a sound comes back as it was left");
    switch_part(1);
    CHECK(g_app.part == 1 && g_app.parts[0].sound == 2, "part 2 picked; part 1 keeps its sound");

    // The pattern, and undo.
    const bool was = cell_on(5, 3);
    undo_touch();
    paint_cell(5, 3, !was);
    undo_touch_end();
    run(1);
    CHECK(cell_on(5, 3) == !was, "a drum step painted");
    undo_step(false);
    run(1);
    CHECK(cell_on(5, 3) == was, "...and undone");
    undo_step(true);
    run(1);
    CHECK(cell_on(5, 3) == !was, "...and redone");

    // The grid and the roll at 1/32: two places to a step.
    seq_set_quantize(SEQ_Q_32ND);
    run(1);
    const int n32 = g_app.pattern.count;
    for (int c = 20; c < 24; c++) paint_cell(c, 4, true), run(1);
    bool four = true;
    for (int c = 20; c < 24; c++) four &= cell_on(c, 4);
    CHECK(four && !cell_on(24, 4), "1/32 cells painted on the grid");
    paint_cell(21, 4, false);
    run(1);
    CHECK(cell_on(20, 4) && !cell_on(21, 4) && cell_on(22, 4), "...and one taken away");
    for (int c = 20; c < 24; c++) paint_cell(c, 4, false), run(1);
    for (int c = 8; c < 12; c++) roll_press(c, 5, false, ROLL_TOOL_DRAW), roll_lift(ROLL_TOOL_DRAW), undo_touch_end(), run(1);
    CHECK(g_app.pattern.count == n32 + 4, "1/32 notes drawn side by side on the roll");
    roll_press(9, 5, false, ROLL_TOOL_DRAW);
    roll_move(15, 5);
    roll_lift(ROLL_TOOL_DRAW);
    undo_touch_end();
    run(1);
    const SeqRollNote *moved = &g_app.pattern.notes[g_app.pattern.count - 3];
    CHECK(moved->step == 7 && seq_note_late(moved->flags) == 8, "...and one moved to another half step");
    for (int c = 8; c < 16; c++)
        if (c == 8 || c == 10 || c == 11 || c == 15) roll_press(c, 5, false, ROLL_TOOL_DRAW), roll_lift(ROLL_TOOL_DRAW), undo_touch_end(), run(1);
    CHECK(g_app.pattern.count == n32, "...and taken away");
    seq_set_quantize(SEQ_Q_16TH);
    run(1);

    // The roll: draw a note, stretch it, tap it away.
    const int had = g_app.pattern.count;
    int at = 0;
    while (seq_roll_find(g_app.part, at, roll_pitch(6)) >= 0) at++;
    roll_press(at, 6, false, ROLL_TOOL_DRAW);
    roll_move(at + 2, 6);
    roll_lift(ROLL_TOOL_DRAW);
    undo_touch_end();
    run(1);
    const int drawn = seq_roll_find(g_app.part, at, roll_pitch(6));
    CHECK(drawn >= 0 && g_app.pattern.notes[drawn].len == 3, "a roll note drawn, three steps long");
    roll_press(at, 6, false, ROLL_TOOL_DRAW);
    roll_lift(ROLL_TOOL_VEL);
    run(1);
    CHECK(g_app.pattern.notes[drawn].vel > 200, "...made loud");
    roll_press(at, 6, false, ROLL_TOOL_DRAW);
    roll_lift(ROLL_TOOL_DRAW);
    undo_touch_end();
    run(1);
    CHECK(g_app.pattern.count == had, "...and tapped away");

    // One track's dice and clear leave the others alone.
    SeqPattern before = g_app.pattern;
    dice_track(1);
    undo_touch_end();
    run(1);
    bool same = memcmp(before.drums, g_app.pattern.drums, sizeof(before.drums)) == 0;
    CHECK(same && part_notes(1) > 0 && part_notes(0) == count_notes(&before, 0), "dice for part 2 only");
    clear_track(1);
    undo_touch_end();
    run(1);
    same = memcmp(before.drums, g_app.pattern.drums, sizeof(before.drums)) == 0;
    CHECK(same && part_notes(1) == 0 && part_notes(0) == count_notes(&before, 0), "...and cleared");
    undo_step(false);
    run(1);
    CHECK(part_notes(1) > 0, "...and undone");
    undo_step(false);
    run(1);
    before = g_app.pattern;
    clear_track(PARTS);
    undo_touch_end();
    run(1);
    same = true;
    for (int i = 0; i < SEQ_STEPS; i++) same = same && g_app.pattern.drums[i] == 0;
    CHECK(same && g_app.pattern.count == before.count, "the drums cleared, the notes kept");
    undo_step(false);
    run(1);

    // A ready-made bassline for part 2: two bars, so the drums repeat.
    undo_before_edit();
    switch_part(1);
    g_app.groove_sounds = true;
    groove_pick(1, GROOVE_BASS * GROOVES_PER_KIND + 1);  // TECHNO's ACID
    run(1);
    CHECK(seq_len(&g_app.pattern) == 32 && part_notes(1) > 10, "a two-bar bassline makes it two bars");
    CHECK(g_app.pattern.drums[16] == g_app.pattern.drums[0] && part_notes(0) == 2 * count_notes(&before, 0), "...and the rest repeats");
    CHECK(!strcmp(sound_get(g_app.sound)->name, "SQUELCH"), "...with its sound");
    CHECK(part_edit()->cur.mono && edit_real(ED_GLIDE, part_edit()->cur.p[ED_GLIDE]) > 40,
          "factory acid uses mono portamento");
    CHECK(groove_here(1) == GROOVES + GROOVE_BASS * GROOVES_PER_KIND + 1 && groove_here(0) < 0 && groove_here(2) < 0 && groove_here(PARTS) < 0,
          "it's the one shown on that part, and nothing on the others");
    g_app.groove_sounds = false;  // (part 1 keeps its own: checked at the end)
    switch_part(0);
    seq_set_bars(1);
    groove_pick(1, GROOVE_BASS * GROOVES_PER_KIND);
    run(1);
    const int first = groove_here(0);
    switch_part(1);
    groove_pick(1, GROOVE_BASS * GROOVES_PER_KIND + 1);
    run(1);
    CHECK(first >= 0 && groove_here(0) == first && groove_here(1) >= 0, "a longer one on another part: the first is still itself");
    undo_step(false);
    run(1);
    undo_step(false);
    run(1);
    undo_step(false);
    run(1);
    CHECK(groove_here(1) < 0, "...undone, it isn't");
    CHECK(seq_len(&g_app.pattern) == 16, "...undone, it's one bar again");

    // The song's rows.
    SeqArrangement arr = {.count = 2, .rows = {{0, 1, 0}, {1, 2, 0}}}, got;
    seq_set_arrangement(&arr);
    g_app.arr_sel = 0;
    arr_set_slot(4);
    arr_set_reps(99);
    arr_move(1);
    arr_move(1);  // already last
    seq_get_arrangement(&got);
    CHECK(g_app.arr_sel == 1 && got.rows[1].slot == 4 && got.rows[1].reps == SEQ_ARR_REPS_MAX && got.rows[0].slot == 1,
          "a row of the song changed and moved");
    arr.count = 0;
    seq_set_arrangement(&arr);

    // PUNCH with fingers: HOLD latches, a second press lets go.
    punch_hold_toggle();
    punch_press(2);
    punch_press(5);
    punch_lift(PUNCH_BIT(2) | PUNCH_BIT(5));
    CHECK(g_app.punch_latched == (PUNCH_BIT(2) | PUNCH_BIT(5)), "HOLD keeps two punch pads on");
    punch_press(2);
    CHECK(g_app.punch_latched == PUNCH_BIT(5), "...a second press lets one go");
    punch_hold_toggle();
    CHECK(g_app.punch_latched == 0, "...HOLD off, all");

    start_pressed();
    run(60);
    CHECK(g_app.seq.playing && g_app.seq.fired > 0, "it plays (step %d)", g_app.seq.step);
    start_pressed();
    run(2);
    CHECK(!g_app.seq.playing, "it stops");

    // BOUNCE: the drums become audio on the tape, and play from there.
    {
        seq_set_bpm(240);  // a bar a second
        arr = (SeqArrangement){.count = 2, .rows = {{0, 2, 0}, {1, 1, 0}}};
        seq_set_arrangement(&arr);
        run(2);
        CHECK(bounce_state(NULL) == BOUNCE_OFF && !g_app.seq.muted && !bounce_empty(1 << MIX_DRUMS), "the drums are live");
        g_app.mode = PLAY_DRUM;
        bounce_defaults();
        g_app.mode = PLAY_NOTE;
        CHECK(g_app.bounce_src == 1 << MIX_DRUMS && g_app.bounce_track == 0, "a bounce offers them, and the first free track");
        bounce_start();
        run(5);
        CHECK(bounce_state(NULL) == BOUNCE_READY && !mix_audible(0) && mix_audible(MIX_DRUMS), "it waits for silence, with just them on");
        for (int k = 0; k < 220 && bounce_state(NULL) != BOUNCE_REC; k++) run(1);
        float at;
        run(30);
        CHECK(bounce_state(&at) == BOUNCE_REC && at > 0.3f && at < 0.7f && g_app.seq.playing, "...plays the pattern once (%.2f)", at);
        for (int k = 0; k < 600 && bounce_state(NULL) != BOUNCE_OFF; k++) run(1);
        char what[24];
        run(2);
        tape_label(0, what, sizeof(what));
        CHECK(!g_app.seq.playing && !g_app.tape.playing && g_app.tape.used[0] && g_app.tape.loop[0] == 1 && !strcmp(what, "DRUMS"),
              "...and stops, with %s on the tape (%s)", what, g_app.notice);
        CHECK(((g_app.seq.muted >> MIX_DRUMS) & 1u) && part_on_tape(MIX_DRUMS) == 0, "the live ones are off");
        seq_get_arrangement(&got);
        CHECK(got.rows[0].mutes == 1u << PARTS && got.rows[1].mutes == 1u << SEQ_ARR_TAPE, "the song's rows know: the tape in the first, live in the other");
        start_pressed();
        run(5);
        const float taped = run(60);
        tape_mute_toggle(0);
        run(2);
        CHECK(!((g_app.seq.muted >> MIX_DRUMS) & 1u), "the track muted, they're live again");
        tape_mute_toggle(0);
        mix_mute(MIX_DRUMS);
        run(2);
        CHECK(!g_app.tape.muted[0] && !((g_app.seq.muted >> MIX_DRUMS) & 1u), "unmuted on MIX, both play");
        tape_mute_toggle(0), tape_mute_toggle(0);
        run(2);
        CHECK(g_app.tape.playing && taped > 100, "they're heard from the tape (%.0f)", taped);
        start_pressed();
        run(30);
        CHECK(!g_app.tape.playing && !g_app.seq.playing, "both stop together");
        // The song, to its end: three bars, and everything stops.
        song_play();
        run(30);
        SongPos pos;
        CHECK(song_pos(&pos) && pos.row == 0 && pos.bars == 3 && pos.bar == 0 && pos.next == 1 && g_app.tape.playing, "the song plays, row 1 of %d", pos.rows);
        run(105);
        CHECK(song_pos(&pos) && pos.row == 1 && pos.bar == 2 && pos.next == -1, "...row 2, the last (bar %d)", pos.bar + 1);
        run(90);
        CHECK(!g_app.seq.playing && !g_app.tape.playing && !song_pos(&pos), "it ends, and the tape with it");
        pattern_slot(0);
        run(2);
        CHECK(!g_app.seq.song && g_app.seq.slot == 0, "a pattern's button goes back to it: %s", g_app.notice);

        CHECK(g_app.tape.bpm == 240, "the tape knows its tempo");
        seq_set_bpm(120);
        run(2);
        CHECK(tape_bar_to_sample() && !strcmp(g_app.tape_sample, "TAPE 1 BAR 1"), "its bar saved as a sample: %s", g_app.tape_sample);
        CHECK(tape_bar_to_sample() && !strcmp(g_app.tape_sample, "TAPE 1 BAR 1-2"), "...and again, next to it");
        const int part = g_app.part, sound = g_app.parts[2].sound;
        tape_bar_use(2);
        CHECK(g_app.part == 2 && g_app.sound == sound_sampler_index() && fabsf(g_app.take_secs[2] - 2.0f) < 0.02f,
              "...onto part 3, as long as it is at this tempo (%.2f s)", g_app.take_secs[2]);
        select_sound(sound);
        switch_part(part);
        seq_set_bpm(240);
        // Part 1 onto the same track, merged.
        seq_roll_add(0, 0, 60, 2, 200);
        run(2);
        g_app.bounce_src = 1, g_app.bounce_track = 0, g_app.bounce_merge = true;
        const uint32_t gen = tape_track_generation(0);
        bounce_start();
        for (int k = 0; k < 220 && bounce_state(NULL) != BOUNCE_REC; k++) run(1);
        run(10);
        start_pressed();  // stopped half way
        run(5);
        CHECK(tape_track_generation(0) == gen && bounce_state(NULL) == BOUNCE_OFF && !g_app.seq.playing, "stopped, a bounce leaves the tape as it was");
        bounce_start();
        for (int k = 0; k < 900 && (k < 5 || bounce_state(NULL) != BOUNCE_OFF); k++) run(1);
        tape_label(0, what, sizeof(what));
        CHECK(!strcmp(what, "DRUMS + PART 1") && part_on_tape(0) == 0 && part_on_tape(MIX_DRUMS) == 0, "merged: %s (%s)", what, g_app.notice);
        // Any mix of parts: 1 and 2 (and 3, which has nothing), not the drums.
        seq_roll_add(1, 4, 64, 2, 200);
        run(2);
        tape_mute_toggle(0);  // (so they're all live)
        g_app.bounce_src = 1 << MIX_DRUMS, g_app.bounce_track = 1, g_app.bounce_merge = false;
        bounce_pick(MIX_STRIPS);
        CHECK(g_app.bounce_src == TAPE_HAS_MIX, "everything is on its own");
        bounce_pick(0), bounce_pick(1), bounce_pick(2), bounce_pick(MIX_DRUMS), bounce_pick(MIX_DRUMS);
        CHECK(g_app.bounce_src == 7, "...and parts are in or out (%d)", g_app.bounce_src);
        bounce_start();
        run(5);
        CHECK(mix_audible(0) && mix_audible(1) && !mix_audible(2) && !mix_audible(MIX_DRUMS), "parts 1 and 2 are heard, the drums aren't");
        for (int k = 0; k < 900 && bounce_state(NULL) != BOUNCE_OFF; k++) run(1);
        run(2);
        tape_label(1, what, sizeof(what));
        CHECK(!strcmp(what, "PARTS 1+2") && part_on_tape(0) == 1 && part_on_tape(1) == 1 && part_on_tape(2) < 0 && part_on_tape(MIX_DRUMS) < 0,
              "on the tape: %s (%s)", what, g_app.notice);
        g_app.bounce_src = 0;
        bounce_start();
        CHECK(bounce_state(NULL) == BOUNCE_OFF, "nothing picked, nothing done: %s", g_app.notice);
        tape_wipe(1);
        tape_mute_toggle(0);
        run(2);
        g_app.bounce_track = 0;
        // Everything, instead of it: for the song that's saved below.
        g_app.bounce_src = TAPE_HAS_MIX, g_app.bounce_merge = false;
        bounce_start();
        for (int k = 0; k < 900 && (k < 5 || bounce_state(NULL) != BOUNCE_OFF); k++) run(1);
        run(2);
        tape_label(0, what, sizeof(what));
        CHECK(!strcmp(what, "EVERYTHING") && (g_app.seq.muted & 0x1F) == 0x1F, "everything onto the tape (%s)", g_app.notice);
        pattern_slot(1);
        run(2);
        CHECK(!g_app.seq.muted, "...but pattern B is as it was");
        pattern_slot(0);
        arr.count = 0;
        seq_set_arrangement(&arr);
        run(2);
    }

    // A song, saved, changed and loaded back.
    change_key(5, 1);
    seq_set_bpm(97);
    *mix_value(1, MIX_GRAB_FADER) = 0.3f;
    mix_apply(1);
    save_as("PROBE SONG");
    run(4);
    CHECK(strcmp(g_app.song_name, "PROBE SONG") == 0 && !g_app.song_dirty, "saved as PROBE SONG");
    CHECK(g_app.song_count == 1 && g_app.song_sel == 0, "...and listed");
    song_hold_done(SONG_HIT_NEW);
    run(4);
    CHECK(g_app.song_name[0] == 0 && g_app.seq.bpm == 112 && g_app.key_root == 0, "NEW starts afresh");
    CHECK(song_load_selected(), "load it");
    run(4);
    CHECK(g_app.seq.bpm == 97 && g_app.key_root == 5 && g_app.key_scale == 1, "its tempo and key are back");
    CHECK(fabsf(g_app.mix[1].level - 0.3f) < 0.01f, "its mix is back");
    CHECK(g_app.tape.bpm == 240 && part_on_tape(0) == 0 && g_app.tape.loop[0] == 1 && g_app.tape.tail[0] == 1,
          "its tape is back, at its tempo and looping");
    CHECK(g_app.parts[0].sound == 2 && cell_on(5, 3) == !was, "its sounds and pattern are back");

    // The options are the app's, not the song's.
    run(2);
    run(40);  // (it looks every half second)
    const bool dirty = g_app.song_dirty;
    theme_next();
    run(40);  // (it looks every half second)
    CHECK(s_theme == 1 && g_app.song_dirty == dirty, "the next theme; the song's as saved as it was");
    CHECK(song_load_selected(), "load the song again");
    run(4);
    CHECK(s_theme == 1, "...and the theme stays");
    for (int o = 0; o < OPTION_COUNT; o++) {
        char was_value[24];
        snprintf(was_value, sizeof(was_value), "%s", option_value(o));
        option_step(o, 1);
        const bool changed = strcmp(was_value, option_value(o)) != 0;
        option_step(o, -1);
        CHECK(changed && !strcmp(was_value, option_value(o)), "%s: %s, and back", option_name(o), was_value);
    }
    option_step(OPT_CLICK, 1);
    option_step(OPT_COUNT_IN, 1);
    option_step(OPT_MOTION, 1);
    run(40);
    char saved[128] = "";
    FILE *cfg = fopen(STORAGE_DIR "/options.cfg", "r");
    if (cfg) saved[fread(saved, 1, sizeof(saved) - 1, cfg)] = 0, fclose(cfg);
    CHECK(!strcmp(saved, "theme=1\nclick=1\ncount=1\ncalm=1\nskip_home=0\n"), "the options are kept");
    if (g_app.seq.playing) start_pressed();
    run(2);
    if (!g_app.seq.recording) record_toggle();
    start_pressed();
    run(4);
    CHECK(g_app.seq.count == 4, "a recording counts in");
    start_pressed();
    record_toggle();
    run(2);

    // Your mixes.
    mkdir(STORAGE_DIR "/mixes", 0777);
    static int16_t tone[2 * 44100];
    for (int i = 0; i < 2 * 44100; i++) tone[i] = (int16_t)(8000 * sinf(i * 0.05f));
    wav_write(STORAGE_DIR "/mixes/A MIX.wav", tone, 2 * 44100, 44100);
    home_open(HOME_MIXES);
    CHECK(g_app.mix_count == 1 && !strcmp(g_app.mixes[0].name, "A MIX") && g_app.mixes[0].secs == 2, "a mix is listed");
    mix_toggle(0);
    const float mixed = run(20);
    CHECK(g_app.mix_now.playing && mixed > 1000, "...and plays (%.0f)", mixed);
    home_open(HOME_MENU);
    run(2);
    CHECK(!g_app.mix_now.playing, "...until you leave the list");
    home_open(HOME_MIXES);
    mix_remove(0);
    CHECK(g_app.mix_count == 0, "...and goes");
    home_new_song();
    run(4);
    CHECK(g_app.page == PAGE_SOUND && g_app.song_name[0] == 0, "NEW SONG, from the menu");
    CHECK(!strcmp(app_version(), "DEV BUILD"), "a dev build says so");
    home_open(HOME_RELEASES);
    CHECK(!release_unread() && !g_app.release_page && release_count() > 1, "dev builds can browse notes without a NEW badge");
    const Release *latest = release_current();
    release_step(-1);
    CHECK(release_current() == latest, "newest release cannot go forward");
    for (int i = 0; i < release_count(); i++) {
        CHECK(g_app.release_page == i && release_label()[0] && release_current()->notes[0], "release %s has notes", release_label());
        release_step(1);
    }
    CHECK(g_app.release_page == release_count() - 1, "oldest release cannot go back further");
    release_step(-1);
    CHECK(g_app.release_page == release_count() - 2, "next version advances toward the current build");
    home_open(HOME_RELEASES);
    CHECK(release_current() == latest, "opening What's New again starts on the latest notes");
    g_app.page = PAGE_SOUND;

    // The SAMPLER: a take for each part.
    record(0, 1.0f, 300);
    record(1, 2.0f, 500);
    CHECK(about(g_app.take_secs[0], 1) && about(g_app.take_secs[1], 2) && g_app.take_secs[2] == 0, "parts 1 and 2 each record their own (%.2f, %.2f s)",
          g_app.take_secs[0], g_app.take_secs[1]);
    chop_cycle();
    CHECK(g_app.sample_edit[1].slices == 4 && g_app.sample_edit[0].slices == 0, "chopping one leaves the other whole");
    const float still = run(20);
    switch_part(0);
    source_press(0, 0);
    const float one = run(20);
    source_release(0);
    switch_part(1);
    run(40);
    source_press(0, 0);
    const float two = run(10);
    source_release(0);
    CHECK(one > still + 100 && two > still + 100, "both are heard (%.0f, %.0f)", one, two);
    // Recording for a part, then moving on before it's done.
    switch_part(0);
    s_mic_secs = 1.5f;
    mic_begin();
    switch_part(1);
    mic_end();
    CHECK(about(g_app.take_secs[0], 1.5f) && about(g_app.take_secs[1], 2), "a take goes to the part it was started on");
    // Another part's, from the library.
    switch_part(2);
    select_sound(sound_sampler_index());
    open_library(true);
    CHECK(g_app.lib_takes == 2 && !strcmp(g_app.songs[1].name, "PART 2'S SAMPLE"), "the library has the other parts' first: %s", g_app.songs[0].name);
    load_sample(1);
    CHECK(about(g_app.take_secs[2], 2) && g_app.sample_edit[2].slices == 4, "...to copy, with its chop: %s", g_app.notice);
    g_app.song_sel = 0;
    song_hold_done(SONG_HIT_DELETE);
    CHECK(g_app.lib_takes == 2 && g_app.take_secs[0] > 0, "...not to delete");
    g_app.page = PAGE_SOUND;
    // With the song.
    chop_cycle(), chop_cycle();  // 4 -> 8 -> whole
    record(2, 0.5f, 700);
    open_library(false);
    g_app.page = PAGE_SOUND;
    save_as("TAKES");
    run(4);
    CHECK(!g_app.song_dirty && !strcmp(g_app.song_name, "TAKES"), "a song with three, saved");
    home_new_song();
    run(4);
    CHECK(g_app.take_secs[0] == 0 && g_app.take_secs[1] == 0 && g_app.sample_edit[1].slices == 0, "a new song has none");
    for (int i = 0; i < g_app.song_count; i++)
        if (!strcmp(g_app.songs[i].name, "TAKES")) g_app.song_sel = i;
    song_load_selected();
    run(4);
    CHECK(about(g_app.take_secs[0], 1.5f) && about(g_app.take_secs[1], 2) && about(g_app.take_secs[2], 0.5f) && g_app.sample_edit[1].slices == 4 &&
              !g_app.sample_edit[2].slices, "...and they're back with it");
    // The SHOTS: recorded, placed, cut, split, and saved with the song.
    run(2);
    if (g_app.seq.playing) start_pressed();
    clear_track(PARTS), clear_track(PARTS + 1);
    for (int k = 0; k < PARTS; k++) run(1), clear_track(k);
    run(40);
    g_app.shot_sel = 2;
    s_mic_secs = 6.0f, s_mic_hz = 440;
    shot_mic_begin();
    run(2);
    CHECK(g_app.mic_rec && g_app.mic_pad == 2, "recording onto pad 3");
    switch_part(1);
    mic_end();
    CHECK(about(g_app.shot_secs[2], 6) && !strcmp(g_app.shot[2].name, "TAKE 1") && about(g_app.take_secs[1], 2), "six seconds on it, and the part's take is as it was");
    shot_library();
    CHECK(g_app.lib_takes == 3, "its library has every part's take");
    g_app.shot_sel = 0;
    load_sample(0);
    open_library(false);
    g_app.page = PAGE_SOUND;
    CHECK(about(g_app.shot_secs[0], 1.5f) && !strcmp(g_app.shot[0].name, "PART 1") && !shot_full(1), "...one onto pad 1");
    seq_set_bpm(120);  // a step is 1/8 s
    run(1);
    CHECK(about(shot_length(0), 12), "a second and a half is 12 steps (%.2f)", shot_length(0));
    const float hush = run(30);
    shot_hear(0);
    const float heard = run(20);
    CHECK(heard > hush + 300 && g_app.shot_now[0] > 0, "tapped, it's heard (%.0f, %.0f)", hush, heard);
    run(90);
    undo_before_edit();
    shot_put(0, 0);
    shot_put(2, 4 * SEQ_SUB);
    CHECK(about(shot_sounds(0, 0), 4) && shot_find(0, 3 * SEQ_SUB) == 0 && shot_find(0, 5 * SEQ_SUB) == -1 && shot_find(2, 9 * SEQ_SUB) == 4 * SEQ_SUB, "pad 3 cuts pad 1 off after 4 steps");
    g_app.shot[2].over = 1;
    shot_apply(2);
    CHECK(about(shot_sounds(0, 0), 12), "...unless it plays over it");
    shot_move(0, 0, 8 * SEQ_SUB);
    CHECK(shot_starts(0, 0) < 0 && shot_starts(8, 0) == 8 * SEQ_SUB, "moved");
    start_pressed();
    const float sung = run(60);
    CHECK(sung > hush + 300 && g_app.shot_now[2] > 0, "the pattern plays them (%.0f)", sung);
    start_pressed();
    run(10);
    CHECK(g_app.shot_now[2] < 0, "...and STOP stops them");
    CHECK(bounce_empty(1 << MIX_DRUMS) && !bounce_empty(1 << MIX_SHOTS), "there to bounce");
    undo_step(false);
    run(1);
    CHECK(shot_starts(4, 2) < 0 && shot_starts(8, 0) < 0, "undone");
    shot_put(2, 4 * SEQ_SUB);
    g_app.shot_sel = 2;
    shot_split(8);
    CHECK(about(g_app.shot_secs[2], 6), "no room for eight: %s", g_app.notice);
    shot_split(4);
    CHECK(shot_full(2) && shot_full(3) && shot_full(4) && shot_full(5) && !shot_full(6) && !strcmp(g_app.shot[4].name, "TAKE 1.3") && g_app.shot[5].over &&
              fabsf(g_app.shot_secs[2] + g_app.shot_secs[3] + g_app.shot_secs[4] + g_app.shot_secs[5] - 6) < 0.05f, "...four: %s (%.2f %.2f %.2f %.2f)", g_app.notice,
          g_app.shot_secs[2], g_app.shot_secs[3], g_app.shot_secs[4], g_app.shot_secs[5]);
    shot_wipe(3);
    CHECK(!shot_full(3), "%s", g_app.notice);
    shot_rename(4, "HOOK");
    shot_drag(4, 0, 0.5f), shot_drop(4, 0);
    *mix_value(MIX_SHOTS, MIX_GRAB_FADER) = 0.6f;
    mix_apply(MIX_SHOTS);
    run(40);
    CHECK(g_app.song_dirty, "that's unsaved");
    song_save();
    run(4);
    CHECK(!g_app.song_dirty, "saved");
    remove(STORAGE_DIR "/songs/TAKES/shot5.wav");  // (it shouldn't write this again: it hasn't changed)
    g_app.shot[4].level = 0.5f, shot_apply(4);
    song_save();
    run(4);
    FILE *again_f = fopen(STORAGE_DIR "/songs/TAKES/shot5.wav", "rb");
    CHECK(!again_f, "saved again: only what changed");
    g_app.shot_sel = 4;
    s_mic_secs = 1.0f;
    shot_mic_begin(), mic_end();
    shot_rename(4, "HOOK");
    shot_drag(4, 0, 0.5f);
    song_save();
    run(4);
    home_new_song();
    run(4);
    CHECK(!shot_full(2) && !g_app.pattern.shots[4] && about(g_app.mix[MIX_SHOTS].level, 0.75f) && about(g_app.mix[MIX_SHOTS].knob[MIX_ECHO], 0.3f), "a new song has none");
    for (int i = 0; i < g_app.song_count; i++)
        if (!strcmp(g_app.songs[i].name, "TAKES")) g_app.song_sel = i;
    song_load_selected();
    run(4);
    CHECK(about(g_app.shot_secs[0], 1.5f) && shot_full(4) && !shot_full(3) && !strcmp(g_app.shot[4].name, "HOOK") && g_app.shot[4].start > 0.45f && shot_starts(4, 2) == 4 * SEQ_SUB &&
              about(g_app.mix[MIX_SHOTS].level, 0.6f) && !g_app.song_dirty, "...and they're back with it (%.2f)", g_app.shot_secs[4]);
    FILE *auto_f = fopen(STORAGE_DIR "/shot5.wav", "rb");
    CHECK(auto_f != NULL, "...and the autosave has them");
    if (auto_f) fclose(auto_f);
    shot_wipe(0), shot_wipe(2), shot_wipe(4), shot_wipe(5);
    clear_track(PARTS + 1);
    song_save();
    run(4);

    // MY SYNTHS: on a part, in a song, and the list of them.
    {
        switch_part(1);
        float lo = 1e9f, hi = 0;
        double logs = 0;
        int n = 0;
        for (int i = 0; i < sound_crew_index() + crew_stock_count(); i++) {
            const bool mine = i >= sound_crew_index();
            if (i == sound_sampler_index()) continue;
            select_sound(mine ? sound_crew_index() : i);
            if (mine) crew_stock(i - sound_crew_index(), part_crew()), crew_apply();
            float sum = 0;
            for (int key = 0; key < 3; key++) {
                source_press(key, key);
                sum += run(30);
                source_release(key);
                run(20);
            }
            const float rms = sum / 3;
            printf("  %-16s %6.0f\n", mine ? part_crew()->name : sound_get(i)->name, rms);
            if (!mine) logs += log(rms), n++, lo = fminf(lo, rms), hi = fmaxf(hi, rms);
            else CHECK(rms > lo * 0.8f && rms < hi * 1.25f, "as loud as the rest");
        }
        printf("  the rest: %.0f to %.0f, typically %.0f\n", lo, hi, exp(logs / n));
        select_sound(0);
        select_sound(sound_crew_index());
        studio_checks();
        crew_new();
        CHECK(crew_count(part_crew()) == 3 && crew_undo_any(false), "a new one: the SPEAKER, the PAD and a WAVE");
        source_press(0, 0);
        CHECK(run(10) > quiet * 10 + 50, "...which plays");
        crew_undo_step(false);
        CHECK(crew_count(part_crew()) > 3 && crew_undo_any(true) && run(10) > 50, "undone under the held note");
        source_release(0);
        synths_open();
        CHECK(g_app.synth_yours == 0 && g_app.synth_count == crew_stock_count(), "the list starts with the ready-made ones");
        crew_roll();
        CHECK(!synth_kept(), "a surprise isn't in it");
        synth_keep("WOBBLY JIM");
        CHECK(g_app.synth_yours == 1 && synth_named("WOBBLY JIM") && synth_kept(), "...kept, it is");
        CHECK(synth_copy(0) && g_app.synth_yours == 2 && synth_named("WOBBLY JIM 2"), "a copy");
        CHECK(!synth_rename(1, "WOBBLY JIM"), "two can't have one name");
        CHECK(synth_rename(0, "BIG JIM") && synth_named("BIG JIM") && !synth_named("WOBBLY JIM") && synth_kept(), "renamed, here too");
        synth_delete(0);
        CHECK(g_app.synth_yours == 1 && !synth_named("BIG JIM"), "deleted");
        const Crew mine = *part_crew();
        song_save();
        run(4);
        switch_part(0);
        home_new_song();
        run(4);
        CHECK(crew_empty(&g_app.crew[1]), "a new song has none");
        for (int i = 0; i < g_app.song_count; i++)
            if (!strcmp(g_app.songs[i].name, "TAKES")) g_app.song_sel = i;
        song_load_selected();
        run(4);
        CHECK(g_app.parts[1].sound == sound_crew_index() && memcmp(&g_app.crew[1], &mine, sizeof(mine)) == 0 && !g_app.song_dirty, "the song has its own copy: it's back, deleted or not");
        switch_part(1);
        source_press(0, 0);
        CHECK(run(20) > 50, "...and plays");
        source_release(0);
        memset(g_app.crew, 0, sizeof(g_app.crew));
        select_sound(0);
        song_save();
        run(4);
    }

    // An older song: one take for parts 1 and 3 (MIC), part 2 on SAMPLE.
    const char *song = STORAGE_DIR "/songs/TAKES/song.vms";
    CHECK(rename(STORAGE_DIR "/songs/TAKES/part1.wav", STORAGE_DIR "/songs/TAKES/mic.wav") == 0, "(an older song's files)");
    remove(STORAGE_DIR "/songs/TAKES/part3.wav");
    const int loud_then = wav_peak(STORAGE_DIR "/songs/TAKES/mic.wav");
    make_old(song, 1);
    for (int again = 0; again < 2; again++) {
        song_load_selected();
        run(4);
        CHECK(g_app.parts[1].sound == sound_sampler_index() && about(g_app.take_secs[0], 1.5f) && about(g_app.take_secs[2], 1.5f) && about(g_app.take_secs[1], 2) &&
                  !g_app.sample_edit[1].slices && !g_app.song_dirty,
              again ? "...and again, saved as a new one" : "an older song: MIC's on parts 1 and 3, SAMPLE's on part 2");
        song_save();
        run(4);
    }
    const float turned = (float)wav_peak(STORAGE_DIR "/songs/TAKES/part1.wav") / loud_then;
    CHECK(fabsf(turned - 2 / 2.7f) < 0.01f, "...as loud as it was: turned down once (%.2f)", turned);
    CHECK(wav_peak(STORAGE_DIR "/part3.wav") > 0, "...and the autosave has them");

    riff_checks();
    s_quit = true;
    pthread_join(thread, NULL);
    core_exit();
    printf(s_fails ? "\n%d FAILED\n" : "\nall core checks pass\n", s_fails);
    return s_fails != 0;
}
