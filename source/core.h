// core.h -- Vibe Machine's state and everything you can do to it: the part
// of the app both front ends share. main.c (the 3DS: buttons, stylus, both
// screens) and android/phone/ (the phone's own screen) turn input into
// these calls and draw g_app. No drawing and no input here.
//
// All of it runs on the UI thread. Sound goes through engine.c and seq.c,
// which do their own locking.
#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "app.h"
#include "audio_out.h"
#include "storage.h"

#ifdef VM_DEMO
#define SONGS_ROOT STORAGE_DIR "/demo-songs"  // the attract build never touches your songs
#else
#define SONGS_ROOT STORAGE_DIR "/songs"
#endif
#define SAMPLES_ROOT STORAGE_DIR "/samples"
#define PRESETS_ROOT STORAGE_DIR "/presets"
#define PRESET_EXT ".vmp"

extern AppState g_app;

// ------------------------------------------------------------ the app's life
void core_init(void);         // after ui_init(): engine, sequencer, files, audio, mic
void core_frame_begin(void);  // each frame, before input: reads back what the audio thread did
void core_frame_end(void);    // each frame, after input: recording, autosave, meters...
void core_run_job(void);      // each frame, after it's shown: a pending save / load
void core_exit(void);         // saves, and stops the sound

void notice(const char *msg);  // a short message over the screen
int theme_next(void);          // switch to the next theme
void theme_step(int dir);

// ------------------------------------------------------------------- HOME
// VM_VERSION comes from the build: a release's tag ("v0.3.1-beta").
const char *app_version(void);  // "VERSION 0.3.1-BETA", or "DEV BUILD"
typedef struct {
    const char *version, *title, *notes[4];
} Release;
bool release_unread(void);
int release_count(void);
const Release *release_current(void);
const char *release_label(void);
void release_step(int delta);  // +1 older, -1 newer
#define APP_WEBSITE "github.com/noble1911/vibe-machine"
void home_open(HomeView view);
void home_new_song(void);       // start another (whatever isn't saved is lost: ask first)
// The options both front ends show: what each is called, what it's set to,
// and what that means; and the next (or previous) setting.
typedef enum { OPT_THEME, OPT_CLICK, OPT_COUNT_IN, OPT_MOTION, OPT_START, OPTION_COUNT } Option;
const char *option_name(int o);
const char *option_value(int o);
const char *option_about(int o);
void option_step(int o, int dir);
#ifdef __3DS__
void controls_changed(void);
#endif
void mix_toggle(int i);  // play g_app.mixes[i], or stop it
void mix_remove(int i);  // ...delete it

// ------------------------------------------------------------- playing notes
// A source holds what one finger (or button) started, so changing mode or
// octave mid-note never leaves a note stuck. Sources 0..MUSIC_KEYS-1 are
// the 3DS's note buttons, then its touch keyboard, then a phone's fingers.
#define SOURCE_TOUCH MUSIC_KEYS
#define FINGERS 10
#define SOURCE_FINGER(i) (MUSIC_KEYS + 1 + (i))
#define NUM_SOURCES (MUSIC_KEYS + 1 + FINGERS)

void source_press(int src, int key);  // one of the eight keys, in g_app.mode and g_app.octave
void source_play(int src, int key, PlayMode mode, const int *notes, int count);  // these notes (key: for the visuals)
void source_release(int src);
int source_key(int src);  // the key it holds, or -1
void release_all(void);
void audition(int pitch);  // a short note on the current part, to hear a pitch

// ----------------------------------------------------- sounds, parts, the key
void select_sound(int index);
void change_patch(int patch);  // within the current BANK sound
void switch_part(int part);
void set_macro(int m, float v);
void set_param(int i, float v);  // an EngineParam: the SOUND page's sliders
void roll_sound(void);           // the dice: random macros, or a random patch
void change_key(int root, int scale);
void set_arp(const SeqArp *a);
void sound_row(int hit);     // a SoundRowHit (ui.h)
void upload_wave(int part);  // after drawing in g_app.parts[part].wave

// MY SYNTHS: this part's crew. Change it and say crew_apply(); the notes go
// on through it. crew_before_edit() first makes it one step to undo.
#define SYNTHS_MAX 64
static inline Crew *part_crew(void) { return &g_app.crew[g_app.part]; }
void crew_apply(void);
void crew_before_edit(void);
void crew_edit_end(void);  // (the edit is over: if it changed nothing, it's no step)
void crew_undo_step(bool redo);
bool crew_undo_any(bool redo);
void crew_new(void);       // a blank one
void crew_roll(void);      // SURPRISE
void synths_open(void);    // reads the list: g_app.synths
void synth_use(int i);     // a copy of that one, on this part
bool synth_named(const char *name);  // there's one of yours by that name
bool synth_kept(void);     // this part's is in the list just as it is
void synth_keep(const char *name);   // saves this part's, under this name from now on
bool synth_rename(int i, const char *name);
bool synth_copy(int i);
void synth_delete(int i);

// The EDIT layer.
PartEdit *part_edit(void);  // the current part's
void apply_edit(void);      // after changing part_edit()->cur
void edit_env_from(const float *p);  // the four envelope values from p[ED_PARAMS]
void edit_morph_to(float t);
void edit_reset_now(void);
void edit_mono_toggle(void);
void edit_unison(int u);
void edit_lfo_target(int target);
void edit_mutate_now(void);
void edit_store(int snapshot);  // 0 A, 1 B

// The drum kit.
void apply_kit(void);  // after changing g_app.kit
void kit_hear(int lane);
void kit_step(int dir);    // the picked lane's next / previous sample
void kit_change(int dir);  // the next / previous stock kit
void kit_lane_from_sampler(void);

// --------------------------------------------------- the SAMPLER: this part's
const int16_t *stretch_source(int pad, int *frames);
bool stretch_apply(int pad, const int16_t *data, int frames);
bool use_take(int part, const int16_t *data, int frames);
void mic_begin(void);
void mic_end(void);
void chop_cycle(void);   // off -> 4 -> 8 -> off, cut at the hits
void reload_take(void);  // after changing this part's g_app.sample_edit
void slices_to_kit(void);
void take_hear(float pos);  // the slice under pos (0..1), or the whole region
void take_drag(int grab, float pos);  // g_app.smp_grab's START / END / cut to pos
void take_drop(int grab);             // ...let go: onto a zero crossing

// ---------------------------------------------------------- the SHOTS track
// Pads are 0..SHOT_PADS-1, positions in SEQ_SUBs from the pattern's start.
#define SHOT_MIN_LEN 0.02f  // of the sample, between START and END
static inline bool shot_full(int pad) { return g_app.shot_secs[pad] > 0.0f; }
void shot_hear(int pad);       // play it, and (recording) put it in the pattern
bool shots_on_keys(void);    // the eight keys are the eight pads (a SHOTS view is up, and no L or R)
void shots_hush(void);
void shot_mic_begin(void);     // record onto g_app.shot_sel; mic_end() stops
void shot_library(void);       // the samples, for that pad
void shot_apply(int pad);      // after changing g_app.shot[pad]
void shot_drag(int pad, int end, float pos);  // its START (0) or END (1) to pos
void shot_drop(int pad, int end);             // ...let go: onto a zero crossing
void shot_wipe(int pad);
void shot_rename(int pad, const char *name);
void shot_split(int pieces);   // g_app.shot_sel's sample: a piece on it, and on each of the next empty pads
void shot_put(int pad, int at);
void shot_take(int pad, int at);
void shot_move(int pad, int from, int to);
int shot_starts(int step, int pad);    // where in the pattern it starts on that step, or -1
int shot_find(int pad, int pos);       // where the one you hear at `pos` starts, or -1
float shot_length(int pad);            // in steps, at this tempo
float shot_sounds(int pad, int at);    // ...and for how many the one at `at` is heard, before another cuts it off

// ----------------------------------------------------------------- transport
void start_pressed(void);   // play / stop (with SEQ LINK, the tape too)
void tape_button(int hit);  // TAPE_HIT_REW / PLAY / REC / LINK (ui.h)
void tape_speed(float speed);
float tape_speed_now(void);
void tape_wipe(int track);       // (a part that was bounced there plays live again)
void tape_mute_toggle(int track);  // (the same, for as long as it's muted)
void tape_slot_toggle(int track);  // plays with the pattern it came from <-> with every one
void tape_label(int track, char *out, size_t len);  // what's on it: "EMPTY", "DRUMS + PART 2"...
void tape_loop_next(int track);  // whole tape -> the pattern's length -> twice that... -> whole tape
// BOUNCE: the pattern once, from the top, recorded with what rings on after
// it: just the parts in g_app.bounce_src (you hear only those), or everything.
// Then it stops, and tape track g_app.bounce_track loops it: instead of what
// was there, or (g_app.bounce_merge) with it. From then on that plays in the
// pattern, not the live parts. The tape is as it was until it's done.
void bounce_start(void);
void bounce_cancel(void);
// What it's doing; `at` (may be NULL) 0..1 how far through the pattern.
typedef enum { BOUNCE_OFF, BOUNCE_READY, BOUNCE_REC, BOUNCE_TAIL } BounceState;
BounceState bounce_state(float *at);
void bounce_pick(int k);          // the sheet: part k, MIX_DRUMS or MIX_SHOTS in or out of it; MIX_STRIPS: everything
bool bounce_empty(int src);       // there's nothing of it (bits, like bounce_src) in this pattern
void bounce_defaults(void);       // opening the sheet: the current part, onto the first free track
void bounce_name(int src, char *out, size_t len);  // "DRUMS + PARTS 1+2", "EVERYTHING"
const char *strip_name(int k);    // "PART 1".. "DRUMS", "SHOTS"
// The tape track that plays part `k` (or MIX_DRUMS, MIX_SHOTS) in this pattern, or -1.
int part_on_tape(int k);
void tape_where(int *bar, int *beat);     // the playhead, both from 1
bool tape_bar_to_sample(void);  // the bar under it on the picked track -> the SAMPLES library
void tape_bar_use(int part);    // ...and from there onto a part's SAMPLE sound

// --------------------------------------------------------------- the pattern
// The grid and the roll are written on at the QUANTIZE grid: the steps, or
// 1/32s (32 cells to a bar), or triplets (24 or 12). The grid's synth and
// accent rows always go by the step.
int grid_cells(void);      // in a bar
int row_cells(int row);    // ...in this row of the grid
// They show one bar: column c of `cells` is the pattern's cell...
static inline int page_cell(int column, int cells) { return g_app.bar_page * cells + column; }
static inline int page_step(int column) { return page_cell(column, SEQ_STEPS); }
bool cell_on(int cell, int row);              // row: 0 the part, 1.. the drum lanes, SEQ_ROW_ACCENT
void paint_cell(int cell, int row, bool on);  // (the part's row gets the last note you played)
// To draw them: a lane's hits on a step, where each starts and how wide it is,
// in SEQ_SUBs. Returns how many. And where a note ends.
int drum_marks(int step, int lane, int at[2], int width[2]);
int roll_note_end(const SeqRollNote *n);
void clear_pattern(void);                     // the roll: this part's notes; the grid: everything
void dice_pattern(void);
void clear_track(int track);  // a part's notes, or (PARTS) the drums and accents, or (PARTS + 1) the shots
void dice_track(int track);   // ...new ones
int groove_here(int target);  // preset id, personal riff id, or -1 if edited (PARTS = drums)
int groove_at(int slot, const SeqPattern *p, int target);
void groove_saved(int slot, const SeqPattern *snapshot, int track, int id);
bool place_riff(const SeqPattern *riff, int target, int id);  // PARTS for drums, otherwise the destination part
bool groove_pick(int genre, int i);  // a ready-made pattern (grooves.h): the drums, or this part's notes
void groove_tempo(int genre);        // ...and that genre's usual tempo and swing
void record_toggle(void);
const char *quantize_name(int q);  // a SeqQuantize: "1/16"
void quantize_track(int track);    // a part's notes, or (PARTS) the drums, or (PARTS + 1) the shots, onto the QUANTIZE grid
void pattern_length_next(void);  // 1 -> 2 -> 4 bars
void pattern_copy_to(int slot);
void pattern_slot(int slot);  // play / edit this one (and give it to the picked arrangement row)
void song_mode(bool on);      // PLAY plays the song, or the pattern you're on
void song_toggle(void);
void song_play(void);         // the song from its first row, or stop
// Where the song is. False (and `row` -1) when it isn't playing; its length
// is there anyway.
typedef struct {
    int row, rows;
    int next;         // the row after this one, or -1: it ends
    int bar, bars;    // of the whole song (from 0)
    float secs, total;
    float at, row_at;  // 0..1 through the song, and through this row
} SongPos;
bool song_pos(SongPos *out);
void arr_hit(int hit);        // an ArrHit (ui.h) on the SONG sheet
void arr_set_slot(int slot);  // the picked arrangement row: its pattern...
void arr_set_reps(int reps);  // ...how many times...
void arr_move(int dir);       // ...and its place in the song
int roll_pitch(int row);      // the pitch of a row on screen
void roll_scroll_by(int rows);

// One touch on the current part's roll, as the cells it goes through (of the
// pattern's grid_cells(), and the row on screen). An empty cell: a new note, stretched by
// dragging; a note's last cell: stretches it; elsewhere on it: moves it. A
// tap that moved nothing removes the note -- or, with the VEL tool, makes
// it louder / softer, or with SLIDE switches its glide.
typedef enum { ROLL_TOOL_DRAW, ROLL_TOOL_VEL, ROLL_TOOL_SLIDE } RollTool;
void roll_press(int cell, int row, bool right_half, RollTool tool);
void roll_move(int cell, int row);
void roll_lift(RollTool tool);

// Undo. An edit saves the slot first; a touch that may edit several times
// is one level, dropped if it changed nothing.
void undo_before_edit(void);  // one edit to the current slot
void undo_touch(void);        // the touch in progress is about to edit
void undo_touch_end(void);
void undo_step(bool redo);
bool undo_any(bool redo);

// --------------------------------------------------------------------- MIX
bool mix_audible(int strip);
void mix_apply(int strip);  // after changing g_app.mix[strip]
void mix_mute(int strip);   // toggles
void mix_solo(int strip);
float mix_default_value(int strip, int grab);  // grab: a MixGrab
float *mix_value(int strip, int grab);
void mixdown_button(void);

// ------------------------------------------------------------- FX and PUNCH
void fx_pad_move(float x, float y);  // a finger on the pad (g_app.fx_sel)
void fx_pad_release(void);
void fx_sticker(int hit);  // an FxKind, or FX_HIT_HOLD (ui.h)
void punch_pad_down(int k);
void punch_pad_move(int k);  // -1: off the grid
void punch_pad_up(void);
void punch_press(int k);          // the same for fingers: several pads at once
void punch_lift(uint16_t mask);   // ...these let go (PUNCH_BIT)
void punch_hold_toggle(void);
void punch_step_toggle(int cell);
void punch_mode(bool punch);

// ------------------------------------------------- songs, samples and presets
void open_library(bool samples);
void open_presets(void);
void refresh_songs(void);  // the list in g_app.songs
void song_save(void);      // under its own name (which it must have)
void save_as(const char *name);  // asks first if it would replace another song
bool song_load_selected(void);   // false: nothing picked
void song_hold_done(int button);  // a SongHit held long enough: DELETE, NEW, LOAD, CONFIRM
bool sample_named(const char *name);
void save_sample(const char *name);
void load_sample(int i);
void save_preset(const char *name);
void load_preset_file(int i);

#ifdef VM_DEMO
bool save_song(const char *name);
void update_song_dirty(void);
#endif
#ifdef VM_STORY
void new_song(void);
#endif
#ifdef VM_RECORD
// The story recording itself (make STORY=1 RECORD=1): the soundtrack that
// core.c drains along with the mixdown.
#include "wav.h"
extern WavStream g_rec_audio;
extern bool g_rec_on;
void mixdown_drain(void);
#endif
