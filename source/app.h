// app.h -- the app's state (core.c's g_app), as the front ends read it and draw it.
#pragma once

#include <stdbool.h>

#include "engine.h"
#include "crew.h"
#include "fx.h"
#include "drawwave.h"
#include "drums.h"
#include "mixer.h"
#include "mixes.h"
#include "punch.h"
#include "synthedit.h"
#include "sampler.h"
#include "music.h"
#include "seq.h"
#include "shots.h"
#include "songs.h"
#include "sounds.h"
#include "tape.h"

// PAGE_COUNT pages have tabs; SONGS and HOME (the main menu, where the app
// opens) open from the SOUND page.
typedef enum { PAGE_SOUND, PAGE_SEQ, PAGE_SYNTH, PAGE_MIX, PAGE_FX, PAGE_TAPE, PAGE_COUNT, PAGE_SONGS = PAGE_COUNT, PAGE_HOME } Page;

// What HOME shows.
typedef enum { HOME_MENU, HOME_MIXES, HOME_OPTIONS, HOME_ABOUT, HOME_CONTROLS, HOME_RELEASES } HomeView;

// The app's own settings, whatever the song (options.cfg). The theme is one
// of them too: core.c's theme_next().
typedef struct {
    int click;       // the metronome: a ClickMode (click.h)
    bool count_in;   // a bar before a recording starts
    bool calm;       // the backgrounds stay still
    bool skip_home;  // open where you left off, not on HOME
} AppOptions;

// What a touch on the MIX page grabbed (MIX_GRAB_KNOB + knob for a knob).
typedef enum { MIX_GRAB_NONE = -1, MIX_GRAB_FADER, MIX_GRAB_KNOB } MixGrab;

// Each instrument part keeps its own sound; AppState.sound / patch / macro
// below are a working copy of the current part's.
typedef struct {
    int sound, patch;
    float macro[SOUND_MACROS];
    PartEdit pe;    // the EDIT layer, and MORPH's snapshots
    DrawWave wave;  // the DRAW sound's waveform
} PartState;

typedef struct {
    int part;                   // part being played / edited (0..PARTS-1)
    int part_hold;              // SYNTH part sticker being held (to mute), or -1
    float part_hold_t;
    PartState parts[PARTS];
    int sound;                  // index into sounds.c
    int patch;                  // AMY patch number (BANK sounds), PATCH_FIRST..PATCH_LAST
    float macro[SOUND_MACROS];  // CUSTOM sound macros, 0..1
    int octave;                 // MUSIC_OCTAVE_MIN..MUSIC_OCTAVE_MAX
    int key_root, key_scale;    // the song's key (music.h)
    SeqArp arp;                 // the arpeggiator's settings
    PlayMode mode;              // live mode from the shoulder buttons
    float params[PARAM_COUNT];  // slider positions, 0..1
    bool key_lit[MUSIC_KEYS];   // keys currently sounding (any source)
    int active_slider;          // slider being dragged, or -1
    bool audio_ok;              // false if ndsp could not start
    unsigned frame;             // frame counter, drives animation
    Page page;                  // bottom-screen page
    SeqPattern pattern;         // snapshot of the sequencer, taken each frame
    SeqStatus seq;
    bool edit_view;             // SYNTH: the pad shows the EDIT layer
    int edit_page;              // EditPage
    int edit_grab;              // what's being dragged in it (page-specific), or -1
    bool kit_view;              // SYNTH: the pad shows the drum KIT
    int syn_page;               // SYNTH: which page of sound tiles is showing
    int kit_lane;               // the lane picked in it
    int kit_grab;               // KIT: 0, or 1 TUNE / 2 LEVEL being dragged
    DrumKit kit;                // the drum kit
    uint8_t drum_flash[8];      // KIT: frames each lane stays lit after a hit
    float bend;                 // pitch bend now (-1..1), from SELECT + circle pad
    int bar_page;               // the bar of the pattern the grid / roll / FX strip show (0..3)
    bool seq_zoom, seq_second;  // classic layout only, shared by GRID, ROLL and SHOTS
    bool stage;                 // visuals without the top-screen controls
    int bar_hold;               // frames BAR has been held (hold: change the length), or -1
    bool roll_view;             // SEQ page shows the piano roll instead of the grid
    bool lanes_view;            // ...or the SHOTS track's lanes
    bool arr_view;              // ...or the SONG sheet (the arrangement), which wins
    SeqArrangement arr;         // snapshot of the arrangement, taken each frame
    int arr_sel;                // SONG sheet: the picked row, or -1
    float clear_hold_t;         // 0..1 progress of holding ✕ (undo)
    bool groove_view;           // SEQ: the library of ready-made patterns (hold the dice), over the rest
    int groove_genre;           // ...the genre it shows
    bool groove_sounds;         // ...picking one also picks the sound (or the kit) it was written for
    bool quant_view;            // SEQ: the QUANTIZE sheet (hold REC)
    int rec_hold;               // frames REC has been held (hold: that sheet), or -1
    int dice_hold;              // frames the dice has been held (hold: that library), or -1
    int song_btn_hold;          // frames SONG has been held (hold: open the sheet), or -1
    bool roll_chromatic;        // roll rows: every semitone, or only the scale
    int roll_scroll;            // roll row shown at the bottom
    int roll_rows;              // how many rows the screen shows
    int roll_active;            // roll note being dragged, or -1
    uint8_t live_pitch[16];     // bit p = MIDI note p is being played live (shown on the roll)
    int slot_hold;              // slot sticker being held (to copy into), or -1
    float slot_hold_t;          // 0..1 progress of that hold

    // MIX page
    MixStrip mix[MIX_STRIPS];   // parts 0..PARTS-1, then the drums and the shots
    uint8_t mix_solo;           // bit n = strip n soloed (mutes live in seq.muted)
    float mix_meter[MIX_STRIPS];  // 0..1, with a fall-back, for the meters
    int mix_strip;              // strip being dragged, or -1
    int mix_grab;               // MixGrab: its fader, or MIX_GRAB_KNOB + knob
    // Story build (make STORY=1): the caption on the top screen, and the
    // pretend stylus on the bottom one.
    const char *caption;
    int caption_n;              // step number shown with it (0: none)
    bool cursor_on, cursor_down;
    float cursor_x, cursor_y;
    int mixdown;                // 0, 1 recording the song, 2 letting the echoes ring out
    float mixdown_secs;         // length written so far

    // FX page
    FxState fx;                 // what the audio thread is doing (read back each frame)
    int fx_sel;                 // FX shown on the pad
    bool fx_hold;               // HOLD: effects stay on after the stylus lifts
    bool fx_latched[FX_COUNT];  // effects left on by HOLD
    float fx_x[FX_COUNT], fx_y[FX_COUNT];
    bool fx_punch;              // the FX page shows PUNCH (the 4x4 pads) instead of PLAY (the XY pad)
    PunchState punch;           // what the audio thread's PUNCH is doing (read back each frame)
    int punch_sel;              // the pad last touched: the step strip shows (and edits) its steps
    int punch_touch;            // the pad under the stylus, or -1
    bool punch_hold;            // PUNCH's HOLD: pads stay on after the stylus lifts
    uint16_t punch_latched;     // pads left on by it
    // The SAMPLER: each part has a take of its own
    bool mic_ok;                // microphone service available
    bool mic_rec;               // recording right now
    float mic_level;            // live input level, 0..1
    float mic_secs;             // length of the take so far
    float take_overview[PARTS][SAMPLER_OVERVIEW];  // waveform of each part's take
    SampleEdit sample_edit[PARTS];  // ...and its START / END / CHOP
    int smp_grab;               // SAMPLER: 0, 1 START / 2 END being dragged, 3 + m a slider,
                                // SMP_GRAB_CUT + k CHOP's cut k
#define SMP_GRAB_CUT 10
    int smp_flash, smp_flash_frames;  // a slice (or -1: the region) just auditioned
    bool lib_samples;           // the SONGS page is showing the sample library (or, with lib_presets, sounds)
    bool lib_presets;           // ... the saved sounds (PRESETS)
    int lib_takes;              // the samples library's first rows: the other parts' takes, to copy
    float take_secs[PARTS];     // how long each part's take is (0: the boing, it has none)

    // The SHOTS track (shots.h): eight pads, each a sample that plays once
    ShotPad shot[SHOT_PADS];
    float shot_secs[SHOT_PADS];   // how long each pad's sample is (0: nothing on it)
    float shot_wave[SHOT_PADS][SAMPLER_OVERVIEW];
    float shot_now[SHOT_PADS];    // how far through it's playing, 0..1, or -1
    int shot_sel;                 // the pad picked
    bool shots_view;              // SYNTH: the pad shows the SHOTS' pads (3DS)
    bool shot_splitting;          // ...asking how many pieces
    int shot_grab;                // ...being dragged: 0, or 1 START / 2 END / 3 TUNE / 4 LEVEL
    float shot_wipe_t;            // ...0..1 progress of holding WIPE
    int mic_pad;                  // recording: the pad it's for, or -1: the part's SAMPLER
    bool lib_shot;                // the samples library is for that pad, not the part's SAMPLER

    // MY SYNTHS (crew.h): each part's own copy, whatever its sound is now
    Crew crew[PARTS];
    Crew *synths;                 // the ones you kept (SYNTHS_ROOT), and the ready-made ones after them: synths_open()
    int synth_count, synth_yours; // (yours come first)

    // TAPE page
    TapeStatus tape;            // read back from the tape each frame
    bool tape_armed;            // TAPE's record is armed (it records while the tape plays)
    bool tape_link;             // tape PLAY / REWIND also drive the sequencer
    TapeLabel tape_on[TAPE_TRACKS];  // what's on each track
    uint8_t bounce_src;         // the BOUNCE sheet: the parts (bit n, MIX_DRUMS too: any mix of them) or TAPE_HAS_MIX, everything...
    int bounce_track;           // ...the track it goes to...
    bool bounce_merge;          // ...and, if there's something on that, together with it
    int tape_hold_track;        // track sticker being held (to clear), or -1
    float tape_hold;            // 0..1 progress of that hold
    bool tape_tools;            // TAPE shows its tools sheet (loop, sample...)
    bool bounce_view;           // ...or the BOUNCE one, over it
    char tape_sample[SONG_NAME_MAX + 1];  // the bar last saved as a sample ("" = none): tape_bar_use()

    // Songs
    char song_name[SONG_NAME_MAX + 1];  // "" until saved or loaded
    bool song_dirty;            // changes since it was last saved / loaded
    SongInfo songs[SONGS_MAX];  // the SONGS page list
    int song_count, song_sel, song_scroll;
    int song_rows;              // how many rows the screen shows
    int song_hold;              // SONGS button being held, or -1
    float song_hold_t;
    const char *busy;           // "SAVING..." etc. while a slow job runs, else NULL
    char confirm_name[SONG_NAME_MAX + 1];  // SAVE AS would replace this song: hold to confirm
    char notice[40];            // a short message ("SAVE FAILED"), shown while notice_frames > 0
    int notice_frames;
    int notice_age;             // frames since it appeared (for the pop-up)

    // HOME
    AppOptions opt;
    HomeView home;
    int release_page;  // 0 = this build, increasing into the past
    MixFile mixes[MIXES_MAX];   // your mixes (HOME_MIXES)
    int mix_count, mix_sel, mix_scroll;  // mix_sel: the one playing, or last touched (-1)
    MixStatus mix_now;
    int home_hold;              // a HomeHit being held (3DS), -1 = none
    float home_hold_t;          // its progress 0..1

    bool pad_touch;             // stylus is on the SYNTH or FX pad
    float pad_x, pad_y;         // where (0..1, y up)
} AppState;

// Keep the sequencer's grid and note positions in full bars. Only the
// visible columns and their stylus coordinates change when zoomed.
static inline int visible_cells(const AppState *app, int cells) {
    return app->seq_zoom ? cells / 2 : cells;
}
static inline int visible_start(const AppState *app, int cells) {
    return app->bar_page * cells + (app->seq_zoom && app->seq_second ? cells / 2 : 0);
}
static inline void next_seq_view(AppState *app) {
    if (app->seq_zoom) app->seq_second = !app->seq_second;
    if (!app->seq_zoom || !app->seq_second) app->bar_page = (app->bar_page + 1) % seq_bars(&app->pattern);
}
