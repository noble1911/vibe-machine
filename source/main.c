// Vibe Machine -- a pocket synth / groovebox for the Nintendo 3DS.
//
// main.c owns the frame loop and turns buttons and touches into calls to
// core.c, which holds the app's state (g_app) and what can be done to it.
// Sound is rendered on a separate thread (audio_out.c), which also runs the
// sequencer clock (seq.c); drawing lives in ui*.c.

#include <3ds.h>
#include <citro2d.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#include "audio_out.h"
#include "core.h"
#include "controls.h"
#include "dice.h"
#include "engine.h"
#include "riffs.h"
#include "mic.h"
#include "radio.h"
#include "music.h"
#include "samples.h"
#include "seq.h"
#include "songs.h"
#include "share.h"
#include "storage.h"
#include "studio.h"
#include "tape.h"

// Save states hold eight patterns of up to four bars: give the main thread
// room for a few of them on its stack.
u32 __stacksize__ = 256 * 1024;
#include "ui.h"
#ifdef __ANDROID__
#include "phone.h"
#endif

#ifdef __3DS__
static bool s_radio_requested;
static int s_tool_pad = LIVE_RADIO;
#endif

#define QUIT_HOLD_FRAMES 60   // hold START this long to quit
#define PLAY_TAP_FRAMES 40    // a shorter press toggles play
#define REPEAT_DELAY 24       // BPM buttons auto-repeat after this...
#define REPEAT_EVERY 3        // ...every this many frames
#define SELECT_TAP_FRAMES 20  // SELECT let go sooner than this is a tap (next sound); longer never changes it

// Logical buttons for keys 0..7. Each cluster is read left, down, right,
// up, so the D-pad and the face buttons share one shape.
static const u32 kKeyButtons[MUSIC_KEYS] = {
    KEY_DLEFT, KEY_DDOWN, KEY_DRIGHT, KEY_DUP, KEY_Y, KEY_B, KEY_A, KEY_X,
};

// What the current touch is doing; decided when the stylus lands.
typedef enum {
    TOUCH_NONE,
    TOUCH_IGNORE,
    TOUCH_SLIDER,
    TOUCH_KEYS,
    TOUCH_CELLS,
    TOUCH_BUTTON,
    TOUCH_SYNTH_PAD,
    TOUCH_BANK,
    TOUCH_FX_PAD,
    TOUCH_PUNCH,        // on a PUNCH pad (g_app.punch_touch; sliding moves between pads)
    TOUCH_REC,
    TOUCH_TAPE_SCRUB,
    TOUCH_TAPE_SPEED,
    TOUCH_TAPE_TRACK,
    TOUCH_SLOT,
    TOUCH_SWING,
    TOUCH_SONG_HOLD,
    TOUCH_HOME_HOLD,    // HOME: g_app.home_hold
    TOUCH_ROLL_NOTE,
    TOUCH_ROLL_KEYS,
    TOUCH_PART_HOLD,
    TOUCH_MIX,
    TOUCH_SMP,
    TOUCH_SONG_BTN,
    TOUCH_BAR_BTN,
    TOUCH_EDIT_ENV,     // dragging an envelope handle (g_app.edit_grab)
    TOUCH_EDIT_PAD,     // the FILT / LFO XY pad
    TOUCH_EDIT_SLIDER,  // a slider on the EDIT view (s_edit_slider)
    TOUCH_DRAW,         // drawing the DRAW sound's wave
    TOUCH_KIT_SLIDER,   // KIT: TUNE or LEVEL (g_app.kit_grab)
    TOUCH_KIT_STEP,     // KIT: holding a sample arrow (repeats)
    TOUCH_SHOT,         // SHOTS: a handle or a slider (g_app.shot_grab)
    TOUCH_SHOT_WIPE,    // SHOTS: holding WIPE
    TOUCH_LANE,         // SHOTS: one on its lane
} TouchMode;

#define BAR_LEN_FRAMES 30  // hold BAR this long to change the pattern's length

#define UNDO_HOLD_FRAMES 40   // hold the SEQ page's ✕ this long to undo
#define SONG_SHEET_FRAMES 30  // hold SONG this long to open / close the SONG sheet

#define PART_MUTE_FRAMES 40  // hold a SYNTH part sticker this long to (un)mute it

#define SONG_HOLD_FRAMES 45  // hold DELETE / NEW (and LOAD over unsaved work)

#define SLOT_COPY_FRAMES 40  // hold a slot sticker this long to copy into it

#define TAPE_WIPE_FRAMES 45  // hold a track sticker this long to wipe it

static TouchMode s_touch;

static touchPosition s_tp;  // this frame's stylus (real, or the story's)
static u32 s_keys_held;     // this frame's held buttons (real, or the story's)
static SeqButton s_button;
static unsigned s_button_frames;
static int s_button_track;  // modifier captured at touch-down, before either button lifts
static int s_paint_row, s_paint_step;
static bool s_paint_on;

static unsigned s_start_down;
static bool s_start_active;
#define MIX_DOUBLE_TAP_FRAMES 20  // tap a knob or fader twice to reset it

static int s_mix_start_y;
static float s_mix_start_v;
static int s_mix_last_tap = -1;  // strip * 8 + what, for double taps
static unsigned s_mix_last_tap_frame;

static void mix_begin(int x, int y) {
    int k = -1;
    const int hit = ui_hit_mix(x, y, &k);
    s_touch = TOUCH_IGNORE;
    if (hit == MIX_HIT_NONE) return;
    if (hit == MIX_HIT_HEAD) {
        if (k < PARTS) switch_part(k);  // play this part from the keys
        return;
    }
    if (hit == MIX_HIT_MUTE) {
        mix_mute(k);
        return;
    }
    if (hit == MIX_HIT_SOLO) {
        mix_solo(k);
        return;
    }
    const int grab = hit == MIX_HIT_FADER ? MIX_GRAB_FADER : MIX_GRAB_KNOB + (hit - MIX_HIT_KNOB);
    const int tap = k * 8 + grab + 1;
    if (tap == s_mix_last_tap && g_app.frame - s_mix_last_tap_frame < MIX_DOUBLE_TAP_FRAMES) {
        *mix_value(k, grab) = mix_default_value(k, grab);  // double tap: back to the start
        mix_apply(k);
        s_mix_last_tap = -1;
        return;
    }
    s_mix_last_tap = tap;
    s_mix_last_tap_frame = g_app.frame;
    g_app.mix_strip = k;
    g_app.mix_grab = grab;
    s_mix_start_y = y;
    s_mix_start_v = *mix_value(k, grab);
    s_touch = TOUCH_MIX;
}

static void mix_drag(int y) {
    const int k = g_app.mix_strip, grab = g_app.mix_grab;
    if (k < 0 || grab == MIX_GRAB_NONE) return;
    float v;
    if (grab == MIX_GRAB_FADER) {
        // Relative, like the knobs: touching the cap doesn't make it jump.
        v = s_mix_start_v + (s_mix_start_y - y) / (float)(MIX_FADER_H - 10);
    } else {
        v = s_mix_start_v + (s_mix_start_y - y) / MIX_KNOB_DRAG;
        const int knob = grab - MIX_GRAB_KNOB;
        if ((knob == MIX_TONE || knob == MIX_PAN) && fabsf(v - 0.5f) < 0.04f) v = 0.5f;  // a detent in the middle
    }
    v = v < 0.0f ? 0.0f : v > 1.0f ? 1.0f : v;
    if (v != *mix_value(k, grab)) {
        *mix_value(k, grab) = v;
        mix_apply(k);
    }
}

static int s_scrub_last_x;
static float s_scrub_v;
static unsigned s_tape_hold_frames;
// Ask for a name with the 3DS keyboard, offering a random one.
#ifdef VM_STORY
static const char *s_story_name = "TURBO PALM";  // what the script "types" when asked for a name
#endif
static bool ask_name_starting_with(char *out, const char *hint, const char *initial) {
    char suggestion[SONG_NAME_MAX + 1], buf[48];
    if (initial && initial[0]) snprintf(suggestion, sizeof(suggestion), "%.*s", SONG_NAME_MAX, initial);
    else song_random_name((uint32_t)svcGetSystemTick(), suggestion);
#if defined(VM_STORY)
    (void)buf;
    (void)hint;
    snprintf(out, SONG_NAME_MAX + 1, "%s", s_story_name);
    return true;
#elif defined(VM_DEMO)
    (void)buf;
    strcpy(out, suggestion);
    return true;
#else
    SwkbdState kb;
    swkbdInit(&kb, SWKBD_TYPE_NORMAL, 2, SONG_NAME_MAX);
    swkbdSetHintText(&kb, hint);
    swkbdSetInitialText(&kb, suggestion);
    swkbdSetValidation(&kb, SWKBD_NOTEMPTY_NOTBLANK, 0, 0);
    if (swkbdInputText(&kb, buf, sizeof(buf)) != SWKBD_BUTTON_CONFIRM) return false;
    song_clean_name(buf, out);
    return true;
#endif
}

static bool ask_name(char *out, const char *hint) { return ask_name_starting_with(out, hint, NULL); }

static bool ask_synth_name(char *out, const char *hint) {
    _Static_assert(SONG_NAME_MAX == CREW_NAME, "the name keyboard fits a saved synth");
    const int i = g_studio.selected;
    const char *initial = g_studio.page == ST_LIST && i >= 0 && i < g_app.synth_yours
                        ? g_app.synths[i].name : part_crew()->name;
    return ask_name_starting_with(out, hint, initial);
}

static unsigned s_song_hold_frames;
static void samples_touch(int x, int y) {
    s_touch = TOUCH_IGNORE;
    const bool confirming = g_app.confirm_name[0] != '\0';
    const int hit = ui_hit_songs(x, y, confirming);
    if (confirming) {
        if (hit == SONG_HIT_CONFIRM) {
            g_app.song_hold = SONG_HIT_CONFIRM;
            s_song_hold_frames = 0;
            s_touch = TOUCH_SONG_HOLD;
        } else {
            g_app.confirm_name[0] = '\0';
        }
        return;
    }
    const bool has_sel = g_app.song_sel >= 0 && g_app.song_sel < g_app.song_count;
    char name[SONG_NAME_MAX + 1];
    if (hit >= SONG_HIT_ROW) {
        int i = g_app.song_scroll + (hit - SONG_HIT_ROW);
        if (i < g_app.song_count) g_app.song_sel = i;
        return;
    }
    switch (hit) {
        case SONG_HIT_UP:
            if (g_app.song_scroll > 0) g_app.song_scroll--;
            break;
        case SONG_HIT_DOWN:
            if (g_app.song_scroll + SONG_ROWS < g_app.song_count) g_app.song_scroll++;
            break;
        case SONG_HIT_SAVE_AS:
            if (!ask_name(name, g_app.lib_presets ? "Name this sound" : "Name your sample")) break;
            if (sample_named(name))
                snprintf(g_app.confirm_name, sizeof(g_app.confirm_name), "%s", name);
            else if (g_app.lib_presets)
                save_preset(name);
            else
                save_sample(name);
            break;
        case SONG_HIT_LOAD:
            if (has_sel) g_app.lib_presets ? load_preset_file(g_app.song_sel) : load_sample(g_app.song_sel);
            break;
        case SONG_HIT_DELETE:
            if (!has_sel) break;
            g_app.song_hold = hit;
            s_song_hold_frames = 0;
            s_touch = TOUCH_SONG_HOLD;
            break;
        case SONG_HIT_NEW:  // BACK, in this mode
            g_app.page = PAGE_SYNTH;
            break;
        default: break;
    }
}

static void songs_touch(int x, int y) {
    if (g_app.lib_samples) {
        samples_touch(x, y);
        return;
    }
    s_touch = TOUCH_IGNORE;
    if (g_app.busy) return;  // busy: ignore taps until it's done
    const bool confirming = g_app.confirm_name[0] != '\0';
#ifdef VM_SHARE
    if (!confirming && x >= 214 && y <= 22) {
        share_open();
        return;
    }
#endif
    const int hit = ui_hit_songs(x, y, confirming);
    if (confirming) {
        if (hit == SONG_HIT_CONFIRM) {
            g_app.song_hold = SONG_HIT_CONFIRM;
            s_song_hold_frames = 0;
            s_touch = TOUCH_SONG_HOLD;
        } else {
            g_app.confirm_name[0] = '\0';  // tapped elsewhere: cancelled
        }
        return;
    }
    const bool has_sel = g_app.song_sel >= 0 && g_app.song_sel < g_app.song_count;
    char name[SONG_NAME_MAX + 1];
    if (hit >= SONG_HIT_ROW) {
        int i = g_app.song_scroll + (hit - SONG_HIT_ROW);
        if (i < g_app.song_count) g_app.song_sel = i;
        return;
    }
    switch (hit) {
        case SONG_HIT_UP:
            if (g_app.song_scroll > 0) g_app.song_scroll--;
            break;
        case SONG_HIT_DOWN:
            if (g_app.song_scroll + SONG_ROWS < g_app.song_count) g_app.song_scroll++;
            break;
        case SONG_HIT_SAVE_AS:
            if (ask_name(name, "Name your song")) save_as(name);
            break;
        case SONG_HIT_SAVE:
            if (g_app.song_name[0])
                song_save();
            else if (ask_name(name, "Name your song"))
                save_as(name);
            break;
        case SONG_HIT_LOAD:
            if (!has_sel) break;
            if (!g_app.song_dirty) {
                song_load_selected();
                break;
            }
            /* fall through: unsaved changes, so LOAD is held */
        case SONG_HIT_DELETE:
        case SONG_HIT_NEW:
            if (hit != SONG_HIT_NEW && !has_sel) break;
            g_app.song_hold = hit;
            s_song_hold_frames = 0;
            s_touch = TOUCH_SONG_HOLD;
            break;
        default: break;
    }
}

// ---------------------------------------------------------------- HOME ----

static unsigned s_home_hold_frames;

static void home_hold_done(int hit) {
    if (hit == HOME_HIT_NEW) home_new_song();
    if (hit == HOME_HIT_DELETE) mix_remove(g_app.mix_sel);
}

static void home_touch(int x, int y) {
    s_touch = TOUCH_IGNORE;
    if (g_app.busy) return;
#ifdef __3DS__
    if (g_app.home == HOME_CONTROLS) {
        controls_touch(x, y);
        return;
    }
#endif
    const int hit = ui_hit_home(x, y);
    switch (hit) {
        case HOME_HIT_CONTINUE: g_app.page = PAGE_SOUND; return;
        case HOME_HIT_LOAD: open_library(false); return;
        case HOME_HIT_MIXES: home_open(HOME_MIXES); return;
#ifdef VM_SHARE
        case HOME_HIT_ONLINE: share_open(); return;
#endif
        case HOME_HIT_OPTIONS: home_open(HOME_OPTIONS); return;
#ifdef __3DS__
        case HOME_HIT_CONTROLS: controls_open(); return;
#endif
        case HOME_HIT_SYNTHS:
            for (int k = 0; k < PARTS && g_app.sound != SOUND_CREW; k++)
                if (g_app.parts[k].sound == SOUND_CREW) switch_part(k);
            if (g_app.sound != SOUND_CREW) select_sound(SOUND_CREW);
            g_app.page = PAGE_SYNTH;
            studio_enter(false);
            return;
        case HOME_HIT_ABOUT: home_open(HOME_ABOUT); return;
        case HOME_HIT_RELEASES: home_open(HOME_RELEASES); return;
        case HOME_HIT_OLDER: release_step(1); return;
        case HOME_HIT_NEWER: release_step(-1); return;
        case HOME_HIT_BACK: home_open(HOME_MENU); return;
        case HOME_HIT_UP:
            if (g_app.mix_scroll > 0) g_app.mix_scroll--;
            return;
        case HOME_HIT_DOWN:
            if (g_app.mix_scroll + HOME_MIX_ROWS < g_app.mix_count) g_app.mix_scroll++;
            return;
        case HOME_HIT_NEW:
            if (!g_app.song_dirty) {
                home_new_song();
                return;
            }
            break;  // unsaved changes: held
        case HOME_HIT_DELETE:
            if (g_app.mix_sel < 0) return;
            break;
        default:
            if (hit < HOME_HIT_ROW) return;
            if (g_app.home == HOME_OPTIONS) option_step(hit - HOME_HIT_ROW, x >= 160 && x < 236 ? -1 : 1);  // (the value's left half: back)
            else mix_toggle(g_app.mix_scroll + hit - HOME_HIT_ROW);
            return;
    }
    g_app.home_hold = hit;
    s_home_hold_frames = 0;
    s_touch = TOUCH_HOME_HOLD;
}

static unsigned s_slot_frames;
static unsigned s_part_hold_frames;

// ------------------------------------------------------- the SAMPLER ----

static void sampler_drag(int x) {
    if (g_app.smp_grab >= 3 && g_app.smp_grab < SMP_GRAB_CUT)
        set_macro(g_app.smp_grab - 3, ui_sampler_slider(x, g_app.smp_grab - 3));
    else
        take_drag(g_app.smp_grab, ui_sampler_pos(x));
}

// SAMPLER touches; false if (x, y) isn't on it.
static bool sampler_begin(int x, int y) {
    const SampleEdit *e = &g_app.sample_edit[g_app.part];
    const int hit = ui_hit_sampler(x, y);
    if (hit == SMP_HIT_NONE) return false;
    s_touch = TOUCH_IGNORE;
    if (hit == SMP_HIT_CHOP) {
        chop_cycle();
    } else if (hit == SMP_HIT_LIB) {
        open_library(true);
    } else if (hit == SMP_HIT_TOKIT) {
        if (e->slices) slices_to_kit();
#ifdef __3DS__
    } else if (hit == SMP_HIT_RADIO || hit == SMP_HIT_FIT) {
        s_tool_pad = hit == SMP_HIT_RADIO ? LIVE_RADIO : FIT_TAKE;
        s_radio_requested = true;
#endif
    } else if (hit == SMP_HIT_WAVE) {
        const float pos = ui_sampler_pos(x), near = 8.0f / SMP_WAVE_W;
        // The nearest boundary: START (0), the cuts, END (slices).
        const int nb = e->slices ? e->slices : 1;
        int best = 0;
        float bd = 2.0f;
        for (int b = 0; b <= nb; b++) {
            const float d = fabsf(pos - sampler_bound(e, b)) + (b == 0 || b == nb ? 0.0f : 0.0005f);  // ties: START / END
            if (d < bd) bd = d, best = b;
        }
        if (y >= SMP_WAVE_Y + SMP_WAVE_H || bd < near) {  // a handle (or its grip)
            g_app.smp_grab = best == 0 ? 1 : best == nb ? 2 : SMP_GRAB_CUT + best - 1;
            s_touch = TOUCH_SMP;
        } else {  // tap the take: hear that slice, or the region
            take_hear(pos);
        }
    } else if (hit >= SMP_HIT_SLIDER) {
        g_app.smp_grab = 3 + (hit - SMP_HIT_SLIDER);
        sampler_drag(x);
        s_touch = TOUCH_SMP;
    }
    return true;
}

static int s_keys_last_y;

static void roll_begin(int x, int y) {
    int part = ui_hit_roll_part(x, y);
    if (part >= 0) {
        switch_part(part);
        s_touch = TOUCH_IGNORE;
        return;
    }
    if (ui_hit_roll_toggle(x, y)) {
        // Keep the same pitch at the bottom when switching scale / chromatic.
        int bottom = roll_pitch(0);
        g_app.roll_chromatic = !g_app.roll_chromatic;
        g_app.roll_scroll = music_roll_row(bottom, g_app.roll_chromatic);
        roll_scroll_by(0);
        s_touch = TOUCH_IGNORE;
        return;
    }
    if (ui_hit_roll_keys(x, y)) {
        int step, row;
        ui_roll_cell_clamped(ROLL_X0, y, SEQ_STEPS, &step, &row);
        audition(roll_pitch(row));
        s_keys_last_y = y;
        s_touch = TOUCH_ROLL_KEYS;
        return;
    }
    const int cells = grid_cells();
    int cell, row;
    const int visible = visible_cells(&g_app, cells);
    if (!ui_roll_cell(x, y, visible, &cell, &row)) {
        s_touch = TOUCH_IGNORE;
        return;
    }
    // R + tap a note: SLIDE on / off.
    const int bar_w = SEQ_STEPS * ROLL_CELL_W;
    const bool right_half = (x - ROLL_X0) * visible % bar_w >= bar_w / 2;
    roll_press(visible_start(&g_app, cells) + cell, row, right_half, g_app.mode == PLAY_DRUM ? ROLL_TOOL_SLIDE : ROLL_TOOL_DRAW);
    s_touch = TOUCH_ROLL_NOTE;
}

static void roll_drag(int x, int y) {
    int cell, row;
    const int cells = grid_cells();
    ui_roll_cell_clamped(x, y, visible_cells(&g_app, cells), &cell, &row);
    roll_move(visible_start(&g_app, cells) + cell, row);
}

// --------------------------------------------------------------- input ----

static void paint_strip_cell(int column, int row) {
    paint_cell(visible_start(&g_app, row_cells(row)) + column, row, s_paint_on);
    s_paint_step = column;
}

static void press_button(SeqButton b) {
    switch (b) {
        case SEQ_BTN_RIFFS:
            g_app.groove_view = !g_app.groove_view;
            if (g_app.groove_view) riffs_open(g_app.roll_view ? g_app.part : PARTS);
            g_app.quant_view = g_app.arr_view = false;
            break;
        case SEQ_BTN_PLAY: start_pressed(); break;
        case SEQ_BTN_REC: g_app.rec_hold = 0; break;  // on release (a hold is QUANTIZE)
        case SEQ_BTN_BPM_DOWN: seq_set_bpm(g_app.seq.bpm - 1); break;
        case SEQ_BTN_BPM_UP: seq_set_bpm(g_app.seq.bpm + 1); break;
        case SEQ_BTN_CLEAR: break;  // on release (a hold is undo)
        case SEQ_BTN_DICE: g_app.dice_hold = 0; break;  // on release (a hold is the pattern library)
        default: break;
    }
}

// --- the EDIT view -------------------------------------------------------

static float s_edit_tmp[ED_PARAMS];  // the envelope while a handle is dragged
static int s_edit_slider = -1;       // EditParam, or ED_PARAMS for MORPH
static int s_edit_slider_x0, s_edit_slider_w;
static bool s_draw_started;          // DRAW: s_draw_x / _y hold the last point drawn
static float s_draw_x, s_draw_y;

static void edit_pad(int x, int y) {
    float nx, ny;
    ui_edit_pad_pos(x, y, &nx, &ny);
    SynthEdit *e = &part_edit()->cur;
    if (g_app.edit_page == EDP_FILTER) {
        edit_set(e, ED_CUTOFF, nx);
        edit_set(e, ED_RESO, ny);
    } else {
        edit_set(e, ED_LFO_RATE, nx);
        edit_set(e, ED_LFO_DEPTH, ny);
    }
    apply_edit();
}

static void edit_slider_move(int x) {
    const float v = ui_edit_slider(x, s_edit_slider_x0, s_edit_slider_w);
    if (s_edit_slider == ED_PARAMS) {
        edit_morph_to(v);
        return;
    }
    edit_set(&part_edit()->cur, (EditParam)s_edit_slider, v);
    apply_edit();
}

static void edit_grab_slider(int param, int x0, int w, int x) {
    s_edit_slider = param;
    s_edit_slider_x0 = x0;
    s_edit_slider_w = w;
    s_touch = TOUCH_EDIT_SLIDER;
    edit_slider_move(x);
}

static void edit_voice_touch(int x, int y) {
    const PartEdit *pe = part_edit();
    const int row = (y - ED_ROW_Y0 + 2) / ED_ROW_PITCH;
    const bool chips = x < ED_SLIDER_X - 2;
    s_touch = TOUCH_IGNORE;
    switch (row) {
        case 0:
            if (chips) {
                edit_mono_toggle();
            } else {
                edit_grab_slider(ED_GLIDE, ED_SLIDER_X, ED_SLIDER_W, x);
            }
            break;
        case 1:
            if (chips) {
                edit_unison(1 + (x - ED_BODY_X) / (ED_CHIP_W + 3));
            } else {
                edit_grab_slider(ED_DETUNE, ED_SLIDER_X, ED_SLIDER_W, x);
            }
            break;
        case 2: edit_grab_slider(ED_BRIGHT, ED_BODY_X, ED_BODY_W, x); break;
        case 3:
            if (chips) edit_mutate_now();
            break;
        default:
            if (row != 4) break;
            if (chips) {  // A / B: store the sound as it is now
                edit_store(x < ED_BODY_X + 35 ? 0 : 1);
            } else if (pe->snaps == 3) {
                edit_grab_slider(ED_PARAMS, ED_SLIDER_X, ED_SLIDER_W, x);
            } else {
                notice("STORE A AND B FIRST");
            }
            break;
    }
}

// --- the KIT view ---------------------------------------------------------

static int s_kit_step_dir, s_kit_step_frames;

static void kit_slider(int x) {
    const int l = g_app.kit_lane;
    if (g_app.kit_grab == 1) {
        const float v = ui_kit_slider(x, KIT_TUNE_X);
        const int semis = (int)lrintf(v * 2 * DRUM_TUNE_MAX) - DRUM_TUNE_MAX;
        if (semis == g_app.kit.lane[l].tune) return;
        drum_lane_set_tune(&g_app.kit, l, semis);
    } else {
        const int pct = (int)lrintf(ui_kit_slider(x, KIT_LEVEL_X) * DRUM_LEVEL_MAX / 5.0f) * 5;  // steps of 5%
        if (pct == g_app.kit.lane[l].level) return;
        drum_lane_set_level(&g_app.kit, l, pct);
    }
    apply_kit();
}

static void kit_touch(int x, int y) {
    s_touch = TOUCH_IGNORE;
    const int hit = ui_hit_kit(x, y);
    if (hit == KIT_HIT_PREV || hit == KIT_HIT_NEXT) {  // another stock kit
        kit_change(hit == KIT_HIT_NEXT ? 1 : -1);
    } else if (hit == KIT_HIT_NAME) {  // hear the kit, lane by lane... just the picked one
        kit_hear(g_app.kit_lane);
    } else if (hit >= KIT_HIT_LANE) {
        g_app.kit_lane = hit - KIT_HIT_LANE;
        kit_hear(g_app.kit_lane);
    } else if (hit == KIT_HIT_SPREV || hit == KIT_HIT_SNEXT) {
        s_kit_step_dir = hit == KIT_HIT_SNEXT ? 1 : -1;
        s_kit_step_frames = 0;
        kit_step(s_kit_step_dir);
        s_touch = TOUCH_KIT_STEP;
    } else if (hit == KIT_HIT_MIC) {  // the MIC take's START..END onto this lane
        kit_lane_from_sampler();
    } else if (hit == KIT_HIT_TUNE || hit == KIT_HIT_LEVEL) {
        g_app.kit_grab = hit == KIT_HIT_TUNE ? 1 : 2;
        kit_slider(x);
        s_touch = TOUCH_KIT_SLIDER;
    }
}

// --- the SHOTS: their pads (SYNTH) and their lanes (SEQ) --------------------

static int s_shot_wipe_frames;

static void shots_drag(int x) {
    const int k = g_app.shot_sel;
    ShotPad *p = &g_app.shot[k];
    const ShotPad was = *p;
    if (g_app.shot_grab <= 2) {
        shot_drag(k, g_app.shot_grab - 1, ui_shots_pos(x));
        return;
    }
    if (g_app.shot_grab == 3) p->tune = (int8_t)(lrintf(ui_shots_slider(x, SHT_TUNE_X) * 2 * SHOT_TUNE_MAX) - SHOT_TUNE_MAX);
    else p->level = lrintf(ui_shots_slider(x, SHT_LEVEL_X) * 20) / 20.0f;  // steps of 5%
    if (memcmp(&was, p, sizeof(was))) shot_apply(k);
}

static void shots_touch(int x, int y) {
    const int hit = ui_hit_shots(x, y), k = g_app.shot_sel;
    const bool full = shot_full(k), splitting = g_app.shot_splitting;
    s_touch = TOUCH_IGNORE;
    if (hit != SHT_HIT_NONE) g_app.shot_splitting = false;
    if (hit >= SHT_HIT_PAD) {
        g_app.shot_sel = hit - SHT_HIT_PAD;
        shot_hear(g_app.shot_sel);
    } else if (hit == SHT_HIT_REC) {
        shot_mic_begin();
        s_touch = TOUCH_REC;
    } else if (hit == SHT_HIT_LIB) {
        shot_library();
    } else if (!full) {
        return;  // (the rest is about what's on it)
    } else if (hit == SHT_HIT_SPLIT) {
        g_app.shot_splitting = !splitting;
    } else if (hit == SHT_HIT_NAME) {
        char name[SONG_NAME_MAX + 1];
        if (ask_name(name, "Name this pad")) shot_rename(k, name);
#ifdef __3DS__
    } else if (hit == SHT_HIT_FIT) {
        s_tool_pad = k;
        s_radio_requested = true;
#endif
    } else if (hit == SHT_HIT_WIPE) {
        s_shot_wipe_frames = 0;
        s_touch = TOUCH_SHOT_WIPE;
    } else if (hit == SHT_HIT_WAVE && splitting) {
        const int i = (x - SHT_WAVE_X - 55) / 44;
        if (x >= SHT_WAVE_X + 55 && i < 3) shot_split(2 << i);
    } else if (hit == SHT_HIT_WAVE) {
        const float pos = ui_shots_pos(x), a = fabsf(pos - g_app.shot[k].start), b = fabsf(pos - g_app.shot[k].end);
        if (y < SHT_WAVE_Y + SHT_WAVE_H && fminf(a, b) > 8.0f / SHT_WAVE_W) {  // the sample, not a handle: hear it
            shot_hear(k);
            return;
        }
        g_app.shot_grab = a < b ? 1 : 2;
        s_touch = TOUCH_SHOT;
    } else if (hit == SHT_HIT_TUNE || hit == SHT_HIT_LEVEL) {
        g_app.shot_grab = hit == SHT_HIT_TUNE ? 3 : 4;
        shots_drag(x);
        s_touch = TOUCH_SHOT;
    } else if (hit == SHT_HIT_OVER) {
        g_app.shot[k].over = !g_app.shot[k].over;
        shot_apply(k);
    }
}

// The lanes. Tap: it starts there. Tap one: gone. Drag one: it moves.
static struct { int at, x; float into; bool moved, stays; } s_lane;

static void lane_begin(int x, int y) {
    const int k = ui_hit_lane(x, y);
    s_touch = TOUCH_IGNORE;
    if (k < 0) return;
    g_app.shot_sel = k;
    if (!shot_full(k)) {  // nothing on it: that's where to change it
        g_app.page = PAGE_SYNTH;
        g_app.shots_view = true;
        g_app.edit_view = g_app.kit_view = g_app.shot_splitting = false;
        return;
    }
    if (x < SEQ_GRID_X) {  // its number
        shot_hear(k);
        return;
    }
    undo_touch();
    const float at = visible_start(&g_app, SEQ_STEPS) + (x - SEQ_GRID_X) / (float)(SEQ_CELL_W * (g_app.seq_zoom ? 2 : 1));
    s_lane.at = shot_find(k, (int)(at * SEQ_SUB));
    if (s_lane.at < 0) s_lane.at = shot_starts((int)at, k);  // (or later in that step)
    s_lane.stays = s_lane.at < 0;
    if (s_lane.stays) {
        s_lane.at = (int)at * SEQ_SUB;
        shot_put(k, s_lane.at);
        if (!g_app.seq.playing) shot_hear(k);
    }
    s_lane.into = at - (float)s_lane.at / SEQ_SUB;
    s_lane.x = x;
    s_lane.moved = false;
    s_touch = TOUCH_LANE;
}

static void lane_drag(int x) {
    const int k = g_app.shot_sel, last = seq_len(&g_app.pattern) - 1;
    if (abs(x - s_lane.x) > 5) s_lane.moved = true;
    if (!s_lane.moved) return;
    int s = (int)lrintf(visible_start(&g_app, SEQ_STEPS) + (x - SEQ_GRID_X) / (float)(SEQ_CELL_W * (g_app.seq_zoom ? 2 : 1)) - s_lane.into);
    s = s < 0 ? 0 : s > last ? last : s;
    if (s == s_lane.at / SEQ_SUB || shot_starts(s, k) >= 0) return;  // (there already, or another one is)
    shot_move(k, s_lane.at, s * SEQ_SUB);
    s_lane.at = s * SEQ_SUB;
}

static void lane_lift(void) {
    if (!s_lane.moved && !s_lane.stays) shot_take(g_app.shot_sel, s_lane.at);
}

// A touch on the SYNTH page that's the EDIT / PRESETS tiles or the EDIT view.
static bool edit_touch(int x, int y) {
    const int extra = ui_hit_synth_extra(x, y);
    if (g_app.sound == SOUND_CREW) {
        if (extra == SYN_HIT_EDIT || extra == SYN_HIT_PRESETS) {
            studio_enter(extra == SYN_HIT_PRESETS);
            s_touch = TOUCH_IGNORE;
            return true;
        }
        if (!g_app.shots_view && !g_app.kit_view && ui_in_synth_pad(x, y) &&
            y < SYN_PAD_Y + 25 && x < SYN_DICE_X - 2) {
            studio_enter(x >= 244);
            s_touch = TOUCH_IGNORE;
            return true;
        }
    }
    if (extra == SYN_HIT_EDIT) {
        g_app.edit_view = !g_app.edit_view;
        g_app.kit_view = g_app.shots_view = false;
        s_touch = TOUCH_IGNORE;
        return true;
    }
    if (extra == SYN_HIT_PAGE) {
        g_app.syn_page = (g_app.syn_page + 1) % ui_sound_pages();
        s_touch = TOUCH_IGNORE;
        return true;
    }
    if (extra == SYN_HIT_KIT) {
        g_app.kit_view = !g_app.kit_view;
        g_app.edit_view = g_app.shots_view = false;
        s_touch = TOUCH_IGNORE;
        return true;
    }
    if (extra == SYN_HIT_SHOTS) {
        g_app.shots_view = !g_app.shots_view;
        g_app.edit_view = g_app.kit_view = g_app.shot_splitting = false;
        s_touch = TOUCH_IGNORE;
        return true;
    }
    if (g_app.shots_view && ui_in_synth_pad(x, y)) {
        shots_touch(x, y);
        return true;
    }
    if (g_app.kit_view && ui_in_synth_pad(x, y)) {
        kit_touch(x, y);
        return true;
    }
    if (extra == SYN_HIT_PRESETS) {
        open_presets();
        s_touch = TOUCH_IGNORE;
        return true;
    }
    if (!g_app.edit_view || !ui_in_synth_pad(x, y)) return false;
    s_touch = TOUCH_IGNORE;
    const int hit = ui_hit_edit(x, y);
    if (hit >= EDH_TAB && hit < EDH_TAB + EDP_PAGES) {
        g_app.edit_page = hit - EDH_TAB;
    } else if (hit == EDH_RESET) {
        edit_reset_now();
    } else if (hit == EDH_BODY) {
        const SynthEdit *e = &part_edit()->cur;
        switch (g_app.edit_page) {
            case EDP_ENV: {
                float hx[3], hy[3];
                ui_env_handles(e->p, hx, hy);
                int best = -1;
                float bd = 26.0f * 26.0f;
                for (int h = 0; h < 3; h++) {
                    const float d = (hx[h] - x) * (hx[h] - x) + (hy[h] - y) * (hy[h] - y);
                    if (d < bd) bd = d, best = h;
                }
                if (best >= 0) {
                    g_app.edit_grab = best;
                    memcpy(s_edit_tmp, e->p, sizeof(s_edit_tmp));
                    s_touch = TOUCH_EDIT_ENV;
                }
                break;
            }
            case EDP_FILTER:
            case EDP_LFO:
                if (y < ED_BODY_Y + ED_PAD_H + 2) {
                    s_touch = TOUCH_EDIT_PAD;
                    edit_pad(x, y);
                } else if (y >= ED_LOW_Y - 3) {
                    if (g_app.edit_page == EDP_FILTER) {
                        edit_grab_slider(ED_FENV, ED_BODY_X, ED_BODY_W, x);
                    } else {
                        edit_lfo_target((x - ED_BODY_X) / 48);
                    }
                }
                break;
            default: edit_voice_touch(x, y); break;
        }
    }
    return true;
}

// DRAW: the stylus draws the wave across the pad (left to right is one
// cycle); the sound updates as you go.
static void draw_touch(int x, int y) {
    float nx, ny;
    ui_synth_pad_pos(x, y, &nx, &ny);
    g_app.pad_touch = true;
    g_app.pad_x = nx;
    g_app.pad_y = ny;
    DrawWave *w = &g_app.parts[g_app.part].wave;
    const float wy = ny * 2.0f - 1.0f;  // up is +
    draw_stroke(w, s_draw_started ? s_draw_x : nx, s_draw_started ? s_draw_y : wy, nx, wy);
    s_draw_started = true;
    s_draw_x = nx;
    s_draw_y = wy;
    if (g_app.frame % 3 == 0) upload_wave(g_app.part);  // a few times a second is plenty
}

static void touch_begin(int x, int y) {
    if (g_app.page == PAGE_HOME) {
        home_touch(x, y);
        return;
    }
    int tab = ui_hit_tab(x, y);
    if (tab >= 0) {
        g_app.page = (Page)tab;
        g_app.confirm_name[0] = '\0';  // a REPLACE prompt never outlives the page
        s_touch = TOUCH_IGNORE;
        return;
    }
if (g_app.page == PAGE_SEQ && g_app.groove_view && y >= RIFF_Y) {
        s_touch = TOUCH_IGNORE;
        const RiffResult result = riffs_tap(ui_hit_groove(x, y));
        if (result == RIFF_CLOSE) g_app.groove_view = false;
        else if (result == RIFF_KEYBOARD) {
            char name[SONG_NAME_MAX + 1];
            if (ask_name(name, "Name this riff")) riffs_named(name);
        } else if (result == RIFF_TRACK) {
            const int track = riffs_track();
            g_app.lanes_view = false;
            g_app.roll_view = track != PARTS;
            if (track != PARTS && track != g_app.part) switch_part(track);
        }
        return;
    }
    if (ui_hit_key(x, y) >= 0) {
        s_touch = TOUCH_KEYS;
        return;
    }
    if (g_app.page == PAGE_MIX) {
        if (ui_hit_mixdown(x, y)) {
            mixdown_button();
            s_touch = TOUCH_IGNORE;
            return;
        }
        mix_begin(x, y);
        return;
    }
    if (g_app.page == PAGE_TAPE) {
        const int hit = ui_hit_tape(x, y);
        s_touch = TOUCH_IGNORE;
        if (g_app.bounce_view && hit == TAPE_HIT_WINDOW) {
            const int b = ui_hit_bounce(x, y);
            const bool on = g_app.tape.used[g_app.bounce_track];
            if (bounce_state(NULL) != BOUNCE_OFF) bounce_cancel();
            else if (b >= BNC_HIT_ONTO) g_app.bounce_track = b - BNC_HIT_ONTO;
            else if (b >= BNC_HIT_WHAT) bounce_pick(b - BNC_HIT_WHAT);
            else if (b == BNC_HIT_GO || (b >= 0 && !on)) bounce_start();
            else if (b >= 0) g_app.bounce_merge = b == BNC_HIT_MERGE;
            return;
        }
        if (g_app.tape_tools && hit == TAPE_HIT_WINDOW) {
            const int tool = ui_hit_tape_tools(x, y);
            if (tool >= TAPE_TOOL_USE) tape_bar_use(tool - TAPE_TOOL_USE);
            else if (tool == TAPE_TOOL_SAMPLE) tape_bar_to_sample();
            else if (tool == TAPE_TOOL_LOOP) tape_loop_next(g_app.tape.track);
            else if (tool == TAPE_TOOL_SLOT && g_app.tape.used[g_app.tape.track]) tape_slot_toggle(g_app.tape.track);
            else if (tool == TAPE_TOOL_BOUNCE) {
                bounce_defaults();
                g_app.bounce_view = true;
            }
            return;
        }
        if (hit >= TAPE_HIT_MUTE) {
            tape_mute_toggle(hit - TAPE_HIT_MUTE);
        } else if (hit >= TAPE_HIT_TRACK) {
            g_app.tape_hold_track = hit - TAPE_HIT_TRACK;
            s_tape_hold_frames = 0;
            s_touch = TOUCH_TAPE_TRACK;
        } else if (hit == TAPE_HIT_WINDOW) {
            s_scrub_last_x = x;
            s_scrub_v = 0.0f;
            tape_scrub(true, 0.0f);  // the tape stops under your finger
            s_touch = TOUCH_TAPE_SCRUB;
        } else if (hit == TAPE_HIT_SPEED) {
            s_touch = TOUCH_TAPE_SPEED;
        } else if (hit == TAPE_HIT_TOOLS) {
            if (bounce_state(NULL) != BOUNCE_OFF) bounce_cancel();
            if (g_app.bounce_view) g_app.bounce_view = false;  // (back to the tools)
            else g_app.tape_tools = !g_app.tape_tools;
        } else if (hit != TAPE_HIT_NONE) {
            tape_button(hit);
        }
        return;
    }
    if (g_app.page == PAGE_SYNTH && edit_touch(x, y)) return;
    if (g_app.page == PAGE_SYNTH && g_app.sound == sound_sampler_index() && ui_hit_synth_rec(x, y)) {
#ifdef __3DS__
        if (s_keys_held & KEY_L) {
            s_radio_requested = true;
            s_touch = TOUCH_IGNORE;
            return;
        }
#endif
        mic_begin();
        s_touch = TOUCH_REC;
        return;
    }
    if (g_app.page == PAGE_SYNTH) {
        int part = ui_hit_part_tab(x, y);
        if (part >= 0) {  // tap: pick this part; hold: mute it
            g_app.shots_view = false;  // (the keys play it again)
            g_app.part_hold = part;
            s_part_hold_frames = 0;
            s_touch = TOUCH_PART_HOLD;
            return;
        }
    }
    if (g_app.page == PAGE_SYNTH && ui_hit_synth_dice(x, y)) {
        roll_sound();
        s_touch = TOUCH_IGNORE;
        return;
    }
    if (g_app.page == PAGE_SYNTH && g_app.sound == sound_sampler_index() && sampler_begin(x, y)) return;
    if (g_app.page == PAGE_SYNTH) {
        int tile = ui_hit_sound_tile(x, y, g_app.syn_page);
        if (tile >= 0) {
            g_app.shots_view = false;  // (so you hear it)
            select_sound(tile);
            if (tile == SOUND_CREW) g_app.kit_view = g_app.edit_view = false;
            s_touch = TOUCH_IGNORE;
        } else if (ui_in_synth_pad(x, y)) {
            if (sound_get(g_app.sound)->kind == SOUND_BANK) {
                s_touch = TOUCH_BANK;
                s_paint_step = -1;
            } else if (g_app.sound == sound_draw_index() && ui_hit_draw_shape(x, y) >= 0) {
                draw_preset(&g_app.parts[g_app.part].wave, ui_hit_draw_shape(x, y));
                upload_wave(g_app.part);
                s_touch = TOUCH_IGNORE;
            } else if (g_app.sound == sound_draw_index()) {
                s_draw_started = false;
                s_touch = TOUCH_DRAW;
                draw_touch(x, y);
            } else {
                s_touch = TOUCH_SYNTH_PAD;
            }
        } else {
            s_touch = TOUCH_IGNORE;
        }
        return;
    }
    if (g_app.page == PAGE_FX && ui_hit_fx_mode(x, y) >= 0) {
        punch_mode(ui_hit_fx_mode(x, y) == 1);
        s_touch = TOUCH_IGNORE;
        return;
    }
    if (g_app.page == PAGE_FX && g_app.fx_punch) {
        const int pad = ui_hit_punch_pad(x, y), cell = ui_hit_punch_step(x, y);
        if (ui_hit_punch_hold(x, y)) {
            punch_hold_toggle();
            s_touch = TOUCH_IGNORE;
        } else if (pad >= 0) {
            punch_pad_down(pad);
            s_touch = TOUCH_PUNCH;
        } else if (cell >= 0) {
            punch_step_toggle(cell);
            s_touch = TOUCH_IGNORE;
        } else {
            s_touch = TOUCH_IGNORE;
        }
        return;
    }
    if (g_app.page == PAGE_FX) {
        int hit = ui_hit_fx_sticker(x, y), step = ui_hit_fx_auto(x, y);
        if (step >= 0) step = page_step(step);
        if (hit >= 0) {
            fx_sticker(hit);
            s_touch = TOUCH_IGNORE;
        } else if (step >= 0 && g_app.pattern.fx[step]) {  // tap a recorded step: erase it
            seq_set_fx(step, 0, 0.0f, 0.0f);
            s_touch = TOUCH_IGNORE;
        } else {
            s_touch = ui_in_fx_pad(x, y) ? TOUCH_FX_PAD : TOUCH_IGNORE;
        }
        return;
    }
    if (g_app.page == PAGE_SONGS) {
        songs_touch(x, y);
        return;
    }
    if (g_app.page == PAGE_SOUND && ui_hit_songs_button(x, y)) {
        open_library(false);
        s_touch = TOUCH_IGNORE;
        return;
    }
    if (g_app.page == PAGE_SOUND) {
        const int row = ui_hit_sound_rows(x, y);
        if (row != SND_HIT_NONE) {
            sound_row(row);
            s_touch = TOUCH_IGNORE;
            return;
        }
        if (ui_hit_menu(x, y)) {
            home_open(HOME_MENU);
            s_touch = TOUCH_IGNORE;
            return;
        }
        g_app.active_slider = ui_hit_slider(x, y);
        s_touch = g_app.active_slider >= 0 ? TOUCH_SLIDER : TOUCH_IGNORE;
        return;
    }
    int slot = ui_hit_seq_slot(x, y);
    if (slot >= 0) {
        if (slot == SEQ_HIT_BAR) {  // tap: next bar on screen; hold: the pattern's length
            if (s_keys_held & KEY_L) {
                g_app.seq_zoom = !g_app.seq_zoom;
                g_app.seq_second = false;
                notice(g_app.seq_zoom ? "ZOOM ON   TAP BAR FOR NEXT HALF" : "ZOOM OFF   WHOLE BAR");
                s_touch = TOUCH_IGNORE;
                return;
            }
            g_app.bar_hold = 0;
            s_touch = TOUCH_BAR_BTN;
        } else if (slot == SEQ_HIT_ROLL) {
            // The next of GRID, ROLL and SHOTS; or, from a sheet, back to the one under it.
            if (!g_app.arr_view && !g_app.groove_view && !g_app.quant_view) {
                const bool grid = !g_app.roll_view && !g_app.lanes_view;
                g_app.lanes_view = g_app.roll_view;
                g_app.roll_view = grid;
            }
            g_app.arr_view = g_app.groove_view = g_app.quant_view = false;
            s_touch = TOUCH_IGNORE;
        } else if (slot == SEQ_HIT_SONG) {  // tap: SONG on/off; hold: the SONG sheet
            g_app.song_btn_hold = 0;
            s_touch = TOUCH_SONG_BTN;
        } else if (slot == SEQ_HIT_SWING) {
            seq_set_swing(ui_swing_at(x));
            s_touch = TOUCH_SWING;
        } else {
            g_app.slot_hold = slot;  // tap = switch, hold = copy here
            s_slot_frames = 0;
            s_touch = TOUCH_SLOT;
        }
        return;
    }
    SeqButton b = ui_hit_seq_button(x, y);
    if (b != SEQ_BTN_NONE) {
        press_button(b);
        s_button = b;
        s_button_track = (s_keys_held & KEY_R) ? PARTS : (s_keys_held & KEY_L) ? g_app.part : -1;
        if (g_app.groove_view) s_button_track = riffs_track();
        s_button_frames = 0;
        s_touch = TOUCH_BUTTON;
        return;
    }
    if (g_app.quant_view) {
        const int hit = ui_hit_quant(x, y);
        if (hit == QNT_HIT_CLOSE) g_app.quant_view = false;
        else if (hit == QNT_HIT_PART || hit == QNT_HIT_DRUMS) quantize_track(hit == QNT_HIT_DRUMS ? PARTS : g_app.part);
        else if (hit == QNT_HIT_SHOTS) quantize_track(PARTS + 1);
        else if (hit >= QNT_HIT_GRID) seq_set_quantize(hit - QNT_HIT_GRID);
        s_touch = TOUCH_IGNORE;
        return;
    }
    if (g_app.arr_view) {
        arr_hit(ui_hit_arr(x, y));
        s_touch = TOUCH_IGNORE;
        return;
    }
    if (g_app.roll_view) {
        roll_begin(x, y);
        return;
    }
    if (g_app.lanes_view) {
        lane_begin(x, y);
        return;
    }
    if (ui_hit_seq_part_chip(x, y)) {  // the synth row's chip: next part
        switch_part((g_app.part + 1) % PARTS);
        s_touch = TOUCH_IGNORE;
        return;
    }
    int step, row;
    if (ui_hit_seq_cell(&g_app, x, y, grid_cells(), &step, &row)) {
        // The first cell decides: paint "on" over empty cells, "off" over
        // full ones, for the rest of the drag along this row.
        s_paint_row = row;
        s_paint_on = !cell_on(visible_start(&g_app, row_cells(row)) + step, row);
        undo_touch();  // the whole stroke is one undo
        paint_strip_cell(step, row);
        s_touch = TOUCH_CELLS;
        return;
    }
    s_touch = TOUCH_IGNORE;
}

static int s_bank_pending = -1, s_bank_wait;  // the patch the stylus is on, loaded once it rests there

#ifdef VM_SHARE
static void online_input(u32 down) {
    share_poll();
    ShareView *v = &g_share;
    if (v->busy) return;
    if (down & KEY_B) { share_action(SHARE_BACK); return; }
    const int x = s_tp.px, y = s_tp.py;
    if (v->removing) {
        if ((down & KEY_TOUCH) && y >= 134 && y < 168) {
            if (x >= 8 && x <= 148) share_action(SHARE_BACK);
            if (x >= 172 && x <= 312) share_action(SHARE_UNPUBLISH);
        }
        return;
    }
    if (v->confirm) {
        if ((down & KEY_TOUCH) && y >= 166 && y < 200) {
            if (x >= 8 && x <= 148) share_action(SHARE_BACK);
            if (x >= 172 && x <= 312) share_action(SHARE_PUBLISH);
        }
        return;
    }
    if (v->picking) {
        if ((down & KEY_DUP) && v->pick_index > v->pick_offset) v->pick_index--;
        if ((down & KEY_DDOWN) && v->pick_index + 1 < v->pick_offset + share_pick_count()) v->pick_index++;
        if (down & KEY_DLEFT) share_action(SHARE_PREV);
        if (down & KEY_DRIGHT) share_action(SHARE_NEXT);
        if (!(down & KEY_TOUCH)) return;
        if (y < 28 && x < 72) share_action(SHARE_BACK);
        if (y >= 32 && y < 32 + share_pick_count() * 28) v->pick_index = v->pick_offset + (y - 32) / 28;
        if (y >= 178 && y < 202) share_action(x < 158 ? SHARE_SEND : x >= 242 ? SHARE_NEXT : SHARE_PREV);
        return;
    }
    if ((down & KEY_DUP) && v->selected > 0) v->selected--;
    if ((down & KEY_DDOWN) && v->selected + 1 < v->count) v->selected++;
    if (down & KEY_DLEFT) share_action(SHARE_PREV);
    if (down & KEY_DRIGHT) share_action(SHARE_NEXT);
    if (!(down & KEY_TOUCH) || v->busy) return;
    if (y < 28) {
        if (x < 72) share_action(SHARE_BACK);
        if (x >= 244) share_action(SHARE_RETRY);
    } else if (y >= 32 && y < 32 + SHARE_ROWS * 24) {
        int row = (y - 32) / 24;
        if (row < v->count) v->selected = row;
    } else if (y >= 177 && y <= 201) {
        share_action(x < 78 ? SHARE_PREV : x >= 242 ? SHARE_NEXT :
                     share_mine() && x >= 147 ? SHARE_REMOVE : SHARE_GET);
    } else if (y >= 207 && y <= 234) share_action(SHARE_SEND);
}
#endif

static void handle_touch(u32 down, u32 held, u32 up) {
    if (g_studio.page != ST_CLOSED) {
        if (down & KEY_TOUCH) studio_press(s_tp.px, s_tp.py, ask_synth_name);
        if (held & KEY_TOUCH) studio_move(s_tp.px, s_tp.py);
        if (up & KEY_TOUCH) studio_lift();
        return;
    }
    if (up & KEY_TOUCH) {
        if (s_touch == TOUCH_FX_PAD) fx_pad_release();
        if (s_touch == TOUCH_PUNCH) punch_pad_up();
        if (s_touch == TOUCH_ROLL_NOTE) roll_lift((s_keys_held & KEY_L) ? ROLL_TOOL_VEL : ROLL_TOOL_DRAW);
        if (s_touch == TOUCH_BANK && s_bank_pending >= 0) change_patch(s_bank_pending);
        s_bank_pending = -1;
        if (s_touch == TOUCH_PART_HOLD && s_part_hold_frames < PART_MUTE_FRAMES) switch_part(g_app.part_hold);
        g_app.part_hold = -1;
        g_app.part_hold_t = 0.0f;
        if (s_touch == TOUCH_REC) mic_end();
        if (s_touch == TOUCH_TAPE_SCRUB) tape_scrub(false, 0.0f);
        if (s_touch == TOUCH_TAPE_TRACK && s_tape_hold_frames < TAPE_WIPE_FRAMES) tape_select(g_app.tape_hold_track);
        g_app.tape_hold_track = -1;
        g_app.tape_hold = 0.0f;
        if (s_touch == TOUCH_SLOT && s_slot_frames < SLOT_COPY_FRAMES) pattern_slot(g_app.slot_hold);
        if (s_touch == TOUCH_BUTTON && s_button == SEQ_BTN_CLEAR && s_button_frames < UNDO_HOLD_FRAMES) {
            if (s_button_track < 0) clear_pattern();
            else clear_track(s_button_track);
        }
        g_app.clear_hold_t = 0.0f;
        if (s_touch == TOUCH_BUTTON && s_button == SEQ_BTN_DICE && g_app.dice_hold >= 0) {
            if (s_button_track < 0) dice_pattern();
            else dice_track(s_button_track);
        }
        g_app.dice_hold = -1;
        if (s_touch == TOUCH_BUTTON && s_button == SEQ_BTN_REC && g_app.rec_hold >= 0) record_toggle();
        g_app.rec_hold = -1;
        if (s_touch == TOUCH_SONG_BTN && g_app.song_btn_hold >= 0) song_toggle();
        g_app.song_btn_hold = -1;
        if (s_touch == TOUCH_BAR_BTN && g_app.bar_hold >= 0)
            next_seq_view(&g_app);
        g_app.bar_hold = -1;
        g_app.slot_hold = -1;
        g_app.roll_active = -1;
        g_app.mix_strip = -1;
        g_app.mix_grab = MIX_GRAB_NONE;
        if (s_touch == TOUCH_SMP) take_drop(g_app.smp_grab);  // START / END / a cut lands on a zero crossing
        g_app.smp_grab = 0;
        if (s_touch == TOUCH_SHOT) {
            if (g_app.shot_grab <= 2) shot_drop(g_app.shot_sel, g_app.shot_grab - 1);
            if (!g_app.seq.recording) shot_hear(g_app.shot_sel);  // (recording, that would put it in the pattern)
        }
        if (s_touch == TOUCH_LANE) lane_lift();
        g_app.shot_grab = 0;
        g_app.shot_wipe_t = 0;
        g_app.slot_hold_t = 0.0f;
        g_app.song_hold = g_app.home_hold = -1;
        g_app.song_hold_t = g_app.home_hold_t = 0.0f;
        g_app.pad_touch = false;
        g_app.edit_grab = -1;
        g_app.kit_grab = 0;
        source_release(SOURCE_TOUCH);
        g_app.active_slider = -1;
        s_touch = TOUCH_NONE;
        undo_touch_end();
        return;
    }
    if (!(held & KEY_TOUCH)) return;

    const touchPosition tp = s_tp;
    if (down & KEY_TOUCH) touch_begin(tp.px, tp.py);

    switch (s_touch) {
        case TOUCH_SLIDER:
            // A drag stays on the slider it started on.
            set_param(g_app.active_slider, ui_slider_value(tp.py));
            break;
        case TOUCH_KEYS: {
            // Sliding across keys re-triggers, like a ribbon.
            int key = ui_hit_key(tp.px, tp.py);
            if (key < 0)
                source_release(SOURCE_TOUCH);
            else if (key != source_key(SOURCE_TOUCH))
                source_press(SOURCE_TOUCH, key);
            break;
        }
        case TOUCH_CELLS: {
            int step, row;
            if (ui_hit_seq_cell(&g_app, tp.px, tp.py, grid_cells(), &step, &row) && row == s_paint_row && step != s_paint_step)
                paint_strip_cell(step, row);
            break;
        }
        case TOUCH_SYNTH_PAD: {
            float nx, ny;
            if (g_app.sound == SOUND_CREW) studio_pad_pos(tp.px, tp.py, &nx, &ny);
            else ui_synth_pad_pos(tp.px, tp.py, &nx, &ny);
            g_app.pad_touch = true;
            g_app.pad_x = nx;
            g_app.pad_y = ny;
            set_macro(0, nx);
            set_macro(1, ny);
            break;
        }
        case TOUCH_EDIT_ENV:
            ui_env_drag(g_app.edit_grab, tp.px, tp.py, s_edit_tmp);
            edit_env_from(s_edit_tmp);
            break;
        case TOUCH_EDIT_PAD: edit_pad(tp.px, tp.py); break;
        case TOUCH_EDIT_SLIDER: edit_slider_move(tp.px); break;
        case TOUCH_DRAW: draw_touch(tp.px, tp.py); break;
        case TOUCH_KIT_SLIDER: kit_slider(tp.px); break;
        case TOUCH_KIT_STEP:  // held: after a moment, step on every few frames
            if (++s_kit_step_frames > 20 && s_kit_step_frames % 4 == 0) kit_step(s_kit_step_dir);
            break;
        case TOUCH_SHOT: shots_drag(tp.px); break;
        case TOUCH_LANE: lane_drag(tp.px); break;
        case TOUCH_SHOT_WIPE:
            if (s_shot_wipe_frames < SONG_HOLD_FRAMES && ++s_shot_wipe_frames == SONG_HOLD_FRAMES) shot_wipe(g_app.shot_sel);
            g_app.shot_wipe_t = (float)s_shot_wipe_frames / SONG_HOLD_FRAMES;
            break;
        case TOUCH_BANK: {
            // Slide across the dots to audition patches.
            int cell = ui_hit_bank_cell(tp.px, tp.py);
            const Sound *snd = sound_get(g_app.sound);
            // (A patch loads once the stylus has rested on its dot a moment,
            // or lifts: loading one stops the sound for an instant, so
            // sliding across twenty of them mustn't load all twenty.)
            if (cell >= 0 && cell < snd->bank_count && cell != s_paint_step) {
                s_paint_step = cell;
                s_bank_pending = snd->bank_first + cell;
                s_bank_wait = 0;
            } else if (s_bank_pending >= 0 && ++s_bank_wait >= 9) {
                change_patch(s_bank_pending);
                s_bank_pending = -1;
            }
            break;
        }
        case TOUCH_FX_PAD: {
            float nx, ny;
            ui_fx_pad_pos(tp.px, tp.py, &nx, &ny);
            g_app.pad_touch = true;
            g_app.pad_x = nx;
            g_app.pad_y = ny;
            fx_pad_move(nx, ny);
            break;
        }
        case TOUCH_PUNCH: punch_pad_move(ui_hit_punch_pad(tp.px, tp.py)); break;
        case TOUCH_TAPE_SCRUB: {
            // Drag the tape like a record: 1 px of finger = 1 px of tape.
            const float secs_per_px = TAPE_WIN_BARS * g_app.tape.bar / TAPE_WIN_W;
            float v = -(tp.px - s_scrub_last_x) * secs_per_px * 60.0f;
            s_scrub_v = s_scrub_v * 0.5f + v * 0.5f;
            tape_scrub(true, s_scrub_v);
            s_scrub_last_x = tp.px;
            break;
        }
        case TOUCH_SWING: seq_set_swing(ui_swing_at(tp.px)); break;
        case TOUCH_ROLL_NOTE: roll_drag(tp.px, tp.py); break;
        case TOUCH_MIX: mix_drag(tp.py); break;
        case TOUCH_SMP: sampler_drag(tp.px); break;
        case TOUCH_BAR_BTN:
            if (g_app.bar_hold >= 0 && ++g_app.bar_hold >= BAR_LEN_FRAMES) {
                pattern_length_next();
                g_app.bar_hold = -1;  // done: the release does nothing
            }
            break;
        case TOUCH_SONG_BTN:
            if (g_app.song_btn_hold >= 0 && ++g_app.song_btn_hold >= SONG_SHEET_FRAMES) {
                g_app.arr_view = !g_app.arr_view;
                g_app.groove_view = g_app.quant_view = false;
                if (g_app.arr_view) seq_set_song(true);  // you're arranging a song
                g_app.song_btn_hold = -1;  // done: the release does nothing
            }
            break;
        case TOUCH_PART_HOLD:
            if (s_part_hold_frames < PART_MUTE_FRAMES && ++s_part_hold_frames == PART_MUTE_FRAMES) {
                mix_mute(g_app.part_hold);
            }
            g_app.part_hold_t = (float)s_part_hold_frames / PART_MUTE_FRAMES;
            break;
        case TOUCH_ROLL_KEYS: {
            // Drag the keyboard: it moves with your finger, a row at a time.
            int dy = tp.py - s_keys_last_y;
            if (dy >= ROLL_ROW_H || dy <= -ROLL_ROW_H) {
                roll_scroll_by(dy / ROLL_ROW_H);
                s_keys_last_y += (dy / ROLL_ROW_H) * ROLL_ROW_H;
            }
            break;
        }
        case TOUCH_SONG_HOLD:
            if (s_song_hold_frames < SONG_HOLD_FRAMES && ++s_song_hold_frames == SONG_HOLD_FRAMES)
                song_hold_done(g_app.song_hold);
            g_app.song_hold_t = (float)s_song_hold_frames / SONG_HOLD_FRAMES;
            break;
        case TOUCH_HOME_HOLD:
            if (s_home_hold_frames < SONG_HOLD_FRAMES && ++s_home_hold_frames == SONG_HOLD_FRAMES) home_hold_done(g_app.home_hold);
            g_app.home_hold_t = (float)s_home_hold_frames / SONG_HOLD_FRAMES;
            break;
        case TOUCH_SLOT:
            if (s_slot_frames < SLOT_COPY_FRAMES && ++s_slot_frames == SLOT_COPY_FRAMES) {
                pattern_copy_to(g_app.slot_hold);
            }
            g_app.slot_hold_t = (float)s_slot_frames / SLOT_COPY_FRAMES;
            break;
        case TOUCH_TAPE_SPEED:
            tape_speed(ui_tape_speed_at(tp.px));
            break;
        case TOUCH_TAPE_TRACK:
            if (s_tape_hold_frames < TAPE_WIPE_FRAMES && ++s_tape_hold_frames == TAPE_WIPE_FRAMES) {
                tape_wipe(g_app.tape_hold_track);
                ui_key_struck(g_app.tape_hold_track * 2, PLAY_DRUM);  // poof
            }
            g_app.tape_hold = (float)s_tape_hold_frames / TAPE_WIPE_FRAMES;
            break;
        case TOUCH_BUTTON:
            s_button_frames++;
            if (s_button == SEQ_BTN_CLEAR) {  // hold ✕: undo
                g_app.clear_hold_t = s_button_frames / (float)UNDO_HOLD_FRAMES;
                if (s_button_frames == UNDO_HOLD_FRAMES) undo_step((s_keys_held & KEY_L) != 0);
            }
            if (s_button == SEQ_BTN_REC && g_app.rec_hold >= 0 && ++g_app.rec_hold >= SONG_SHEET_FRAMES) {
                g_app.quant_view = !g_app.quant_view;
                g_app.groove_view = false;
                g_app.rec_hold = -1;  // done: the release does nothing
            }
            if (s_button == SEQ_BTN_DICE && g_app.dice_hold >= 0 && ++g_app.dice_hold >= SONG_SHEET_FRAMES) {
                press_button(SEQ_BTN_RIFFS);
                g_app.dice_hold = -1;  // done: the release does nothing
            }
            if ((s_button == SEQ_BTN_BPM_DOWN || s_button == SEQ_BTN_BPM_UP) && s_button_frames > REPEAT_DELAY &&
                s_button_frames % REPEAT_EVERY == 0)
                press_button(s_button);
            break;
        default: break;
    }
}

#ifdef VM_STORY
static int s_story_cpad_x;  // the script's circle pad (x), for bends
#endif
static void handle_buttons(u32 down, u32 held, u32 up, u32 repeat) {
    if (g_app.page == PAGE_HOME && g_app.home == HOME_RELEASES) {
        if (down & KEY_B) home_open(HOME_MENU);
        else if (down & KEY_DLEFT) release_step(1);
        else if (down & KEY_DRIGHT) release_step(-1);
        down &= ~(KEY_B | KEY_DLEFT | KEY_DRIGHT);
    }
    g_app.mode = (held & KEY_L) ? PLAY_CHORD : (held & KEY_R) ? PLAY_DRUM : PLAY_NOTE;

    for (int k = 0; k < MUSIC_KEYS; k++) {
        if (down & kKeyButtons[k]) source_press(k, k);
        if (up & kKeyButtons[k]) source_release(k);
    }

    // HOME: the keys play (and stir the scene), but nothing changes unseen.
    if (g_app.page == PAGE_HOME) {
        const u32 off = KEY_SELECT | KEY_CPAD_UP | KEY_CPAD_DOWN | KEY_CPAD_LEFT | KEY_CPAD_RIGHT;
        down &= ~off, held &= ~off, up &= ~off, repeat &= ~off;
    }

    // SELECT held: the circle pad bends the pitch (springs back when you
    // let go). SELECT tapped -- quickly, without bending -- next sound.
    static bool s_bent;
#ifndef VM_TUNE
    if ((held & (KEY_L | KEY_R)) == (KEY_L | KEY_R) && (down & KEY_SELECT)) {
        g_app.stage = !g_app.stage;
        s_bent = true;  // releasing SELECT must not change instrument
    }
#else
    // L + R + SELECT (a tuning build, make TUNE=1): step the share of core 1
    // the synth asks for. 65% measured best on an original 3DS.
    if ((held & (KEY_L | KEY_R)) == (KEY_L | KEY_R) && (down & KEY_SELECT)) {
        static const int steps[] = {65, 80, 0, 15, 30, 50};
        int i = 0;
        while (i < 6 && steps[i] != engine_core1_limit()) i++;
        const int pct = steps[(i + 1) % 6];
        engine_set_core1_limit(pct);
        char msg[sizeof(g_app.notice)];
        if (pct) snprintf(msg, sizeof(msg), "CORE 1: %d%% FOR THE SYNTH", pct);
        else snprintf(msg, sizeof(msg), "CORE 1: OFF (ONE CORE)");
        notice(msg);
        s_bent = true;  // (this SELECT isn't "next sound")
    }
#endif
    static unsigned s_select_down;
    if (down & KEY_SELECT) s_select_down = g_app.frame;
    if (held & KEY_SELECT) {
        circlePosition c;
        hidCircleRead(&c);
#ifdef VM_STORY
        c.dx = (s16)s_story_cpad_x;
#elif defined(__3DS__)
        c.dx = controls_bend(c.dx, c.dy, held);
#endif
        float b = c.dx / 150.0f;
        b = b < -1.0f ? -1.0f : b > 1.0f ? 1.0f : b;
        if (fabsf(b) < 0.08f) b = 0.0f;  // a dead zone, so a resting pad doesn't detune
        if (b != 0.0f) s_bent = true;
        if (fabsf(b - g_app.bend) > 0.01f || (b == 0.0f && g_app.bend != 0.0f)) {
            g_app.bend = b;
            engine_pitch_bend(b * 2.0f);  // +-2 semitones
        }
    } else if (g_app.bend != 0.0f) {
        g_app.bend = 0.0f;
        engine_pitch_bend(0.0f);
    }
    if (up & KEY_SELECT) {
        if (g_studio.page == ST_CLOSED && !s_bent && g_app.frame - s_select_down < SELECT_TAP_FRAMES) select_sound(g_app.sound + 1);
        s_bent = false;
    }
    // Circle pad left/right: next patch inside a bank, otherwise next sound;
    // up/down: octave. (Not while SELECT is held: then it's bending.)
    if (!(held & KEY_SELECT) && g_app.page == PAGE_SEQ && g_app.arr_view &&
        g_app.arr_sel >= 0 && g_app.arr_sel < g_app.arr.count) {
        const int reps = g_app.arr.rows[g_app.arr_sel].reps;
        if (repeat & KEY_CPAD_LEFT) arr_move(-1);
        else if (repeat & KEY_CPAD_RIGHT) arr_move(1);
        else if (repeat & KEY_CPAD_UP) arr_set_reps(reps + 1);
        else if (repeat & KEY_CPAD_DOWN) arr_set_reps(reps - 1);
    } else if (!(held & KEY_SELECT)) {
        const bool bank = sound_get(g_app.sound)->kind == SOUND_BANK;
        if (g_studio.page == ST_CLOSED) {
            if (repeat & KEY_CPAD_RIGHT) bank ? change_patch(g_app.patch + 1) : select_sound(g_app.sound + 1);
            if (repeat & KEY_CPAD_LEFT) bank ? change_patch(g_app.patch - 1) : select_sound(g_app.sound - 1);
        }
        if (down & KEY_CPAD_UP) sound_row(SND_HIT_OCT_UP);
        if (down & KEY_CPAD_DOWN) sound_row(SND_HIT_OCT_DOWN);
    }

    // START: tap to play/stop; holding it quits (checked in the main loop).
    if (down & KEY_START) s_start_down = g_app.frame, s_start_active = true;
    if (s_start_active && (up & KEY_START) && g_app.frame - s_start_down < PLAY_TAP_FRAMES) start_pressed();
    if (!(held & KEY_START)) s_start_active = false;
}

// ---------------------------------------------------------------- main ----

#ifdef VM_STORY
// ---------------------------------------------------------------- STORY ----
// make STORY=1: a scripted session that makes a song from nothing to a
// mixdown, by playing the 3DS the way a person would: stylus taps, drags
// and holds that go through the real touch handlers (so it's an end-to-end
// test of the UI as well as the demo video). Captions say what's happening.

typedef enum { S_CAP, S_WAIT, S_WAITSEC, S_TAP, S_HOLD, S_DRAG, S_ROLL, S_CALL, S_KEYS, S_DRAGH } StoryKind;
typedef struct {
    StoryKind k;
    int a, b, c, d, n;  // TAP/HOLD: x y; DRAG: x y x2 y2 frames; ROLL: step pitch len
    const char *text;   // CAP
    void (*fn)(void);   // CALL
} StoryEv;

#define CAP(num, t) {S_CAP, num, 0, 0, 0, 0, t, NULL}
#define WAIT(f) {S_WAIT, 0, 0, 0, 0, f, NULL, NULL}
#define WAITSEC(s) {S_WAITSEC, 0, 0, 0, 0, s, NULL, NULL}  // seconds of (emulated) time, whatever the frame rate
#define TAP(x, y) {S_TAP, x, y, 0, 0, 5, NULL, NULL}
#define HOLD(x, y, f) {S_HOLD, x, y, 0, 0, f, NULL, NULL}
#define HOLDMS(x, y, ms) {S_HOLD, x, y, ms, 0, 0, NULL, NULL}  // held for real (emulated) time
#define DRAG(x, y, x2, y2, f) {S_DRAG, x, y, x2, y2, f, NULL, NULL}
#define ROLL(step, pitch, len) {S_ROLL, step, pitch, len, 0, 0, NULL, NULL}
#define CALL(f) {S_CALL, 0, 0, 0, 0, 0, NULL, f}
#define KEYS(mask) {S_KEYS, (int)(mask), 0, 0, 0, 0, NULL, NULL}  // buttons held from now on
#define PRESS(mask, f) KEYS(mask), WAIT(f), KEYS(0), WAIT(5)          // a button tapped, held f frames
#define DRAGH(h, x2, y2, f) {S_DRAGH, h, 0, x2, y2, f, NULL, NULL}   // an EDIT envelope handle, dragged
#define ROLLTAP(step, pitch) {S_ROLL, step, pitch, 0, 0, 0, NULL, NULL}  // a tap on a roll note

// Where things are (the middles of the stickers the hit tests answer for).
#define TABX(p) (TAB_X0 + (p) * TAB_PITCH + TAB_W / 2)
#define TABY (TAB_Y + TAB_H / 2)
#define GX(s) (SEQ_GRID_X + (s) * SEQ_CELL_W + SEQ_CELL_W / 2)
#define DY(l) (SEQ_DRUM_Y + (l) * SEQ_DRUM_PITCH + SEQ_DRUM_H / 2)
#define SLX(i) (SEQ_SLOT_X0 + (i) * SEQ_SLOT_PITCH + SEQ_SLOT_W / 2)
#define SLY (SEQ_SLOT_Y + SEQ_SLOT_H / 2)
#define SONGX (SEQ_SONG_X + SEQ_SONG_W / 2)
#define BARX (SEQ_BAR_X + SEQ_BAR_W / 2)
#define SWINGX(f) ((int)(SEQ_SWING_X + 3 + (f) * (SEQ_SWING_W - 6)))
#define ROLLX (SEQ_ROLL_X + SEQ_ROLL_W / 2)
#define PLAYX (SEQ_PLAY_X + SEQ_BTN_W / 2)
#define RECX (SEQ_REC_X + SEQ_BTN_W / 2)
#define TILEX(i) (SYN_TILE_X0 + ((i) % SYN_TILE_COLS) * SYN_TILE_PITCH_X + SYN_TILE_W / 2)
#define TILEY(i) (SYN_TILE_Y0 + ((i) / SYN_TILE_COLS) * SYN_TILE_PITCH_Y + SYN_TILE_H / 2)
#define PICKX(k) (ROLL_PART_X0 + (k) * ROLL_PART_PITCH + ROLL_PART_W / 2)
#define PICKY (ROLL_TOGGLE_Y + ROLL_TOGGLE_H / 2)
#define KEYX(k) ((k) * KEY_W + KEY_W / 2)
#define KEYY (KEYS_Y0 + 30)
#define DOTX(c) (BANK_X0 + (c) * BANK_CELL_W + BANK_CELL_W / 2)
#define DOTY(r) (BANK_Y0 + (r) * BANK_CELL_H + BANK_CELL_H / 2)
#define STRIPX(k) (MIX_X0 + (k) * MIX_PITCH)
#define SOLOX(k) (STRIPX(k) + MIX_SOLO_DX + MIX_BTN_W / 2)
#define SOLOY (MIX_BTN_Y + MIX_BTN_H / 2)
#define KNOBX(k, i) (STRIPX(k) + MIX_KNOB_X(i))
#define KNOBY(i) MIX_KNOB_Y(i)
#define CAPY(level) ((int)(MIX_FADER_Y + MIX_FADER_H - 5 - (level) * (MIX_FADER_H - 10)))
#define FADERX(k) (STRIPX(k) + MIX_FADER_DX + MIX_FADER_W / 2)
#define FXSX (FX_STICK_X + FX_STICK_W / 2)
#define FXSY(i) (FX_STICK_Y0 + (i) * FX_STICK_PITCH + FX_STICK_H / 2)
#define CELLX(i) (ARR_X0 + ((i) % ARR_COLS) * ARR_PITCH_X + ARR_CELL_W / 2)
#define CELLY(i) (ARR_Y0 + ((i) / ARR_COLS) * ARR_PITCH_Y + ARR_CELL_H / 2)
#define CHIPX(k) (ARR_MUTE_X0 + (k) * ARR_MUTE_PITCH + ARR_MUTE_W / 2)
#define CHIPY (ARR_HEAD_Y + ARR_HEAD_H / 2)
#define ROOTX(up) (ROW_X0 + ((up) ? ROOT_W * 3 / 4 : ROOT_W / 4))
#define SCALEX(next) (SCALE_X + ((next) ? SCALE_W * 3 / 4 : SCALE_W / 4))
#define KEYROWY (KEYROW_Y + ROW_H / 2)
#define ARPX(i) (ROW_X0 + (i) * ARP_PITCH + ARP_W / 2)
#define ARPROWY (ARPROW_Y + ROW_H / 2)

static void story_blank(void) {  // a new song, really empty
    song_delete(SONGS_ROOT, "TURBO PALM");  // from a previous run: SAVE AS would ask to replace it
    new_song();  // (C major, 112 BPM, a JUNO, a PLUCK and a BELL)
    seq_clear();
    switch_part(0);
    g_app.page = PAGE_SOUND;
    g_app.roll_view = g_app.lanes_view = g_app.shots_view = false;
    g_app.arr_view = false;
}
#ifdef VM_RECORD
#define REC_DIR STORAGE_DIR "/record"
#define REC_EVERY 4
static FILE *s_rec_top, *s_rec_bot, *s_rec_times;  // both screens' raw framebuffers, every 4th frame, for tools/make-video.sh

static void rec_start(void) {
    mkdir(REC_DIR, 0777);
    s_rec_top = fopen(REC_DIR "/top.raw", "wb");
    s_rec_bot = fopen(REC_DIR "/bottom.raw", "wb");
    s_rec_times = fopen(REC_DIR "/times.bin", "wb");
    if (s_rec_top) setvbuf(s_rec_top, NULL, _IOFBF, 256 * 1024);
    if (s_rec_bot) setvbuf(s_rec_bot, NULL, _IOFBF, 256 * 1024);
    wav_stream_open(&g_rec_audio, REC_DIR "/audio.wav", engine_sample_rate(), 2);
    audio_out_capture(true);
    g_rec_on = s_rec_top && s_rec_bot && s_rec_times;
}
static void rec_stop(void) {
    if (!g_rec_on) return;
    mixdown_drain();
    g_rec_on = false;
    audio_out_capture(false);
    fclose(s_rec_top);
    fclose(s_rec_bot);
    fclose(s_rec_times);
    wav_stream_close(&g_rec_audio);
    FILE *f = fopen(REC_DIR "/done", "wb");  // the host waits for this
    if (f) fclose(f);
}
// Called with the GPU idle (right after a synced frame begin): the back
// buffers hold a finished frame.
static void rec_frame(void) {
    if (!g_rec_on || g_app.frame % REC_EVERY) return;
    // When it was, by the sound's clock (writing frames slows the frame
    // loop, so frame counts aren't time; the host lines frames up by this).
    const uint32_t t = g_rec_audio.frames;
    fwrite(&t, sizeof(t), 1, s_rec_times);
    u16 w, h;
    u8 *fb = gfxGetFramebuffer(GFX_TOP, GFX_LEFT, &w, &h);
    fwrite(fb, 3, (size_t)w * h, s_rec_top);
    fb = gfxGetFramebuffer(GFX_BOTTOM, GFX_LEFT, &w, &h);
    fwrite(fb, 3, (size_t)w * h, s_rec_bot);
}
#else
static void rec_start(void) {}
static void rec_stop(void) {}
#endif

#ifndef VM_TOUR
static void story_scroll_bass(void) { g_app.roll_scroll = music_roll_row(36, false); }    // C2 at the bottom
static void story_scroll_chords(void) { g_app.roll_scroll = music_roll_row(53, false); }  // F3 at the bottom
#endif

#ifdef VM_TOUR
static void next_theme(void) { theme_next(); }
// --- the feature tour (make STORY=1 TOUR=1): every feature, one at a time ---

#define EDITX (SYN_TILE_X0 + SYN_EDIT_W / 2)
#define EDITY (SYN_EDIT_Y + SYN_TILE_H / 2)
#define KITHEADY (KIT_HEAD_Y + KIT_HEAD_H / 2)
#define KITLANEX(l) (KIT_LANE_X0 + ((l) % 2) * KIT_LANE_PITCH_X + KIT_LANE_W / 2)
#define KITLANEY(l) (KIT_LANE_Y0 + ((l) / 2) * KIT_LANE_PITCH_Y + KIT_LANE_H / 2)
#define KITSMPY (KIT_SMP_Y + KIT_SMP_H / 2)
#define KITSLY (KIT_SLIDER_Y + KIT_SLIDER_H / 2)
#define ETABX(i) (ED_TAB_X0 + (i) * ED_TAB_PITCH + ED_TAB_W / 2)
#define ETABY (ED_TAB_Y + ED_TAB_H / 2)
#define EPADX(f) ((int)(ED_BODY_X + 6 + (f) * (ED_BODY_W - 12)))
#define EPADY(f) ((int)(ED_BODY_Y + 6 + (1.0f - (f)) * (ED_PAD_H - 12)))
#define ELOWY (ED_LOW_Y + ED_ROW_H / 2)
#define EROWY(r) (ED_ROW_Y0 + (r) * ED_ROW_PITCH + ED_ROW_H / 2)
#define ESLX(f) ((int)(ED_SLIDER_X + 3 + (f) * (ED_SLIDER_W - 6)))
#define EFULLX(f) ((int)(ED_BODY_X + 3 + (f) * (ED_BODY_W - 6)))
#define ECHIPX (ED_BODY_X + 20)
#define EUNIX(u) (ED_BODY_X + ((u) - 1) * (ED_CHIP_W + 3) + ED_CHIP_W / 2)
#define EABX(b) (ED_BODY_X + (b) * 37 + 17)
#define ETGTX(i) (ED_BODY_X + (i) * 48 + 23)
#define PADX(f) ((int)(SYN_PAD_X + 8 + (f) * (SYN_PAD_W - 16)))
#define PADY(f) ((int)(SYN_PAD_Y + 20 + (1.0f - (f)) * (SYN_PAD_H - 28)))
#define SHAPEX(i) (DRAW_CHIP_X + (i) * DRAW_CHIP_PITCH + DRAW_CHIP_W / 2)
#define SHAPEY (DRAW_CHIP_Y + DRAW_CHIP_H / 2)
#define ACCY (SEQ_ACC_Y + SEQ_ACC_H / 2)
#define CHOPX (SMP_CHOP_X + SMP_CHOP_W / 2)
#define CHOPY (SYN_DICE_Y + SYN_DICE_W / 2)
#define GRIPY (SMP_WAVE_Y + SMP_WAVE_H + SMP_GRIP_H / 2)
#define GRIPX(f) ((int)(SMP_WAVE_X + (f) * SMP_WAVE_W))
#define FXPX(f) ((int)(FX_PAD_X + 10 + (f) * (FX_PAD_W - 20)))
#define FXPY(f) ((int)(FX_PAD_Y + 10 + (1.0f - (f)) * (FX_PAD_H - 30)))
#define FXMODEX(i) (FX_MODE_X0 + (i) * FX_MODE_PITCH + FX_MODE_W / 2)
#define PHOLDX (PUNCH_HOLD_X + PUNCH_HOLD_W / 2)
#define PUNCHX(k) (PUNCH_X0 + ((k) % PUNCH_COLS) * PUNCH_PITCH_X + PUNCH_PAD_W / 2)
#define PUNCHY(k) (PUNCH_Y0 + ((k) / PUNCH_COLS) * PUNCH_PITCH_Y + PUNCH_PAD_H / 2)
#define PSTEPX(c) ((int)(PUNCH_STRIP_X0 + (c) * PUNCH_STRIP_PITCH + PUNCH_STRIP_PITCH / 2))
#define PSTEPY (PUNCH_STRIP_Y + PUNCH_STRIP_H / 2)
#define TBTNY (TAPE_BTN_Y + TAPE_BTN_H / 2)
#define TWINY (TAPE_WIN_Y + TAPE_WIN_H / 2)
#define SONGBTNY(i) (SONG_BTN_Y0 + (i) * SONG_BTN_PITCH + SONG_BTN_H / 2)
#define SONGBTNX (SONG_BTN_X + SONG_BTN_W / 2)
enum { T_JUNO, T_DX7, T_PLUCK, T_SQUELCH, T_BELL, T_BREEZE, T_SAW, T_FOLD, T_WAVY, T_MIC, T_DRAW, T_PAGE };
// Page 2's tiles, by slot.
enum { T2_CHIP, T2_BOOM, T2_ORGAN, T2_VOX, T2_REESE, T2_STRINGS, T2_MALLET, T2_EPIANO, T2_ZAP, T2_SAMPLE };
#define PRESETX (SYN_PRESET_X + SYN_PRESET_W / 2)

static void tour_setup(void) {
    story_blank();
    seq_set_bpm(112);
    s_story_name = "TOUR SONG";
    song_delete(SONGS_ROOT, "TOUR SONG");
    char path[160];  // a preset from an earlier run would make SAVE AS ask to replace it
    sample_path(PRESETS_ROOT, "WIDE WAVY" PRESET_EXT, path, sizeof(path));
    remove(path);
}
static void tour_name_preset(void) { s_story_name = "WIDE WAVY"; }
static void tour_name_song(void) { s_story_name = "TOUR SONG"; }
static void tour_bass_rows(void) { g_app.roll_scroll = music_roll_row(41, false); }   // F2 at the bottom
static void tour_chord_rows(void) { g_app.roll_scroll = music_roll_row(53, false); }  // F3 at the bottom
static void bend_0(void) { s_story_cpad_x = 0; }
static void bend_up(void) { s_story_cpad_x = 150; }
static void bend_half(void) { s_story_cpad_x = 75; }
static void bend_down(void) { s_story_cpad_x = -150; }

static const StoryEv kStory[] = {
    CAP(0, "VIBE MACHINE: EVERY FEATURE, ONE BY ONE"),
    CALL(tour_setup),
    CALL(rec_start),
    WAIT(120),

    CAP(1, "PLAY: D-PAD AND Y B A X ARE THE KEYS"),
    PRESS(KEY_DLEFT, 12), PRESS(KEY_DDOWN, 12), PRESS(KEY_DRIGHT, 12), PRESS(KEY_DUP, 12),
    PRESS(KEY_Y, 12), PRESS(KEY_B, 12), PRESS(KEY_A, 12), PRESS(KEY_X, 30),
    CAP(2, "HOLD L: EVERY KEY PLAYS A CHORD"),
    PRESS(KEY_L | KEY_DLEFT, 40), PRESS(KEY_L | KEY_DUP, 40), PRESS(KEY_L | KEY_Y, 40), PRESS(KEY_L | KEY_B, 50),
    CAP(3, "HOLD R: THE KEYS ARE DRUMS"),
    PRESS(KEY_R | KEY_DLEFT, 8), PRESS(KEY_R | KEY_DRIGHT, 8), PRESS(KEY_R | KEY_DDOWN, 8), PRESS(KEY_R | KEY_DLEFT, 8),
    PRESS(KEY_R | KEY_DLEFT, 8), PRESS(KEY_R | KEY_DRIGHT, 8), PRESS(KEY_R | KEY_DDOWN, 8), PRESS(KEY_R | KEY_A, 12),

    CAP(4, "SOUND PAGE: THE SONG'S KEY (A MINOR)"),
    TAP(ROOTX(0), KEYROWY), TAP(ROOTX(0), KEYROWY), TAP(ROOTX(0), KEYROWY),
    TAP(SCALEX(1), KEYROWY),
    PRESS(KEY_DLEFT, 10), PRESS(KEY_DRIGHT, 10), PRESS(KEY_Y, 10), PRESS(KEY_X, 20),

    CAP(5, "THE ARPEGGIATOR: HOLD A CHORD"),
    TAP(ARPX(0), ARPROWY),
    KEYS(KEY_L | KEY_DLEFT), WAITSEC(2), KEYS(0),
    TAP(ARPX(1), ARPROWY), TAP(ARPX(3), ARPROWY),
    KEYS(KEY_L | KEY_Y), WAITSEC(2), KEYS(0),
    TAP(ARPX(1), ARPROWY), TAP(ARPX(1), ARPROWY), TAP(ARPX(1), ARPROWY), TAP(ARPX(3), ARPROWY),
    TAP(ARPX(0), ARPROWY),

    CAP(6, "NINE COLOUR THEMES"),
    CALL(next_theme), WAIT(30),
    CALL(next_theme), WAIT(30),

    CAP(7, "STEP SEQUENCER: TAP IN A BEAT"),
    TAP(TABX(PAGE_SEQ), TABY),
    TAP(GX(0), DY(0)), TAP(GX(6), DY(0)), TAP(GX(8), DY(0)), TAP(GX(11), DY(0)),
    TAP(GX(4), DY(1)), TAP(GX(12), DY(1)),
    DRAG(GX(0), DY(2), GX(15), DY(2), 60),
    TAP(PLAYX, TABY),
    WAIT(90),
    CAP(8, "ACCENTS HIT HARDER; SWING SHUFFLES"),
    TAP(GX(0), ACCY), TAP(GX(8), ACCY), TAP(GX(14), ACCY),
    DRAG(SWINGX(0.0f), SLY, SWINGX(0.45f), SLY, 30),
    WAIT(120),
    CAP(9, "HOLD BAR: PATTERNS OF 1, 2 OR 4 BARS"),
    HOLD(BARX, SLY, 40),
    TAP(BARX, SLY),  // bar 2 on screen: vary it
    TAP(GX(14), DY(1)), TAP(GX(15), DY(1)), TAP(GX(13), DY(3)),
    WAIT(90),
    TAP(BARX, SLY),

    CAP(10, "SYNTH: ELEVEN SOUNDS, A MASCOT EACH"),
    TAP(TABX(PAGE_SYNTH), TABY),
    TAP(TILEX(T_PLUCK), TILEY(T_PLUCK)), PRESS(KEY_DLEFT, 8), PRESS(KEY_DRIGHT, 8), PRESS(KEY_Y, 14),
    TAP(TILEX(T_BELL), TILEY(T_BELL)), PRESS(KEY_DLEFT, 14), PRESS(KEY_A, 14),
    TAP(TILEX(T_BREEZE), TILEY(T_BREEZE)), PRESS(KEY_DUP, 40),
    TAP(TILEX(T_FOLD), TILEY(T_FOLD)), PRESS(KEY_DLEFT, 14), PRESS(KEY_DRIGHT, 14),
    TAP(TILEX(T_WAVY), TILEY(T_WAVY)), PRESS(KEY_Y, 30),
    CAP(10, "PAGE 2: TEN MORE SOUNDS"),
    TAP(TILEX(T_PAGE), TILEY(T_PAGE)),
    TAP(TILEX(T2_CHIP), TILEY(T2_CHIP)), PRESS(KEY_DLEFT, 8), PRESS(KEY_DRIGHT, 8), PRESS(KEY_Y, 12),
    TAP(TILEX(T2_BOOM), TILEY(T2_BOOM)), PRESS(KEY_DLEFT, 20), PRESS(KEY_DUP, 20),
    TAP(TILEX(T2_ORGAN), TILEY(T2_ORGAN)), PRESS(KEY_L | KEY_DLEFT, 40),
    TAP(TILEX(T2_VOX), TILEY(T2_VOX)), PRESS(KEY_L | KEY_DLEFT, 40),
    TAP(TILEX(T2_REESE), TILEY(T2_REESE)), PRESS(KEY_DLEFT, 30),
    TAP(TILEX(T2_STRINGS), TILEY(T2_STRINGS)), PRESS(KEY_L | KEY_Y, 60),
    TAP(TILEX(T2_MALLET), TILEY(T2_MALLET)), PRESS(KEY_DLEFT, 8), PRESS(KEY_DRIGHT, 8), PRESS(KEY_Y, 8), PRESS(KEY_X, 14),
    TAP(TILEX(T2_EPIANO), TILEY(T2_EPIANO)), PRESS(KEY_L | KEY_DLEFT, 40),
    TAP(TILEX(T2_ZAP), TILEY(T2_ZAP)), PRESS(KEY_DLEFT, 10), PRESS(KEY_DUP, 10), PRESS(KEY_X, 10),
    TAP(TILEX(T_PAGE), TILEY(T_PAGE)),  // back to page 1
    CAP(11, "DRAG THE CREATURE: ITS TWO MACROS"),
    TAP(TILEX(T_SAW), TILEY(T_SAW)),
    KEYS(KEY_L | KEY_DLEFT),
    DRAG(PADX(0.2f), PADY(0.3f), PADX(0.9f), PADY(0.8f), 60),
    DRAG(PADX(0.9f), PADY(0.8f), PADX(0.4f), PADY(0.2f), 50),
    KEYS(0),
    CAP(12, "JUNO AND DX7: SLIDE ACROSS 128 PATCHES"),
    TAP(TILEX(T_JUNO), TILEY(T_JUNO)),
    KEYS(KEY_L | KEY_DLEFT),
    DRAG(DOTX(0), DOTY(1), DOTX(9), DOTY(1), 70),
    KEYS(0),
    TAP(TILEX(T_DX7), TILEY(T_DX7)),
    PRESS(KEY_DLEFT, 14), PRESS(KEY_DRIGHT, 14),
    DRAG(DOTX(2), DOTY(3), DOTX(7), DOTY(3), 50),
    PRESS(KEY_DLEFT, 14), PRESS(KEY_Y, 20),

    CAP(13, "EDIT: DRAW THE ENVELOPE (ON WAVY)"),
    TAP(TILEX(T_WAVY), TILEY(T_WAVY)),
    TAP(EDITX, EDITY),
    PRESS(KEY_L | KEY_DLEFT, 40),
    DRAGH(0, ED_ENV_X + 50, ED_ENV_Y, 25),                                // slow attack
    PRESS(KEY_L | KEY_DLEFT, 50),
    DRAGH(1, ED_ENV_X + ED_ENV_W * 52 / 100, ED_ENV_Y + ED_ENV_H * 7 / 10, 25),  // lower sustain
    DRAGH(2, ED_ENV_X + ED_ENV_W - 6, ED_ENV_Y + ED_ENV_H, 25),            // long release
    PRESS(KEY_L | KEY_DUP, 40), WAIT(60),
    DRAGH(0, ED_ENV_X + 4, ED_ENV_Y, 20),                                 // snappy again
    CAP(14, "FILTER: CUTOFF x RESONANCE, ENV AMOUNT"),
    TAP(ETABX(EDP_FILTER), ETABY),
    KEYS(KEY_L | KEY_DLEFT),
    DRAG(EPADX(0.75f), EPADY(0.1f), EPADX(0.25f), EPADY(0.75f), 60),
    DRAG(EPADX(0.25f), EPADY(0.75f), EPADX(0.6f), EPADY(0.5f), 40),
    KEYS(0),
    DRAG(EFULLX(0.5f), ELOWY, EFULLX(0.85f), ELOWY, 25),
    PRESS(KEY_L | KEY_DDOWN, 30), PRESS(KEY_L | KEY_DLEFT, 30),
    CAP(15, "LFO: SPEED x DEPTH, FOUR TARGETS"),
    TAP(ETABX(EDP_LFO), ETABY),
    TAP(ETGTX(LFO_FILTER), ELOWY),
    KEYS(KEY_L | KEY_DLEFT),
    DRAG(EPADX(0.2f), EPADY(0.2f), EPADX(0.45f), EPADY(0.7f), 50),
    WAIT(30),
    TAP(ETGTX(LFO_PAN), ELOWY), WAIT(50),
    TAP(ETGTX(LFO_PITCH), ELOWY),
    DRAG(EPADX(0.45f), EPADY(0.7f), EPADX(0.6f), EPADY(0.25f), 30),
    WAIT(40),
    KEYS(0),
    DRAG(EPADX(0.6f), EPADY(0.25f), EPADX(0.6f), EPADY(0.0f), 15),  // depth off
    CAP(16, "UNISON x3: FATTER, ON FEWER VOICES"),
    TAP(ETABX(EDP_VOICE), ETABY),
    TAP(EUNIX(3), EROWY(1)),
    KEYS(KEY_DLEFT),
    DRAG(ESLX(0.1f), EROWY(1), ESLX(0.7f), EROWY(1), 50),
    KEYS(0),
    CAP(17, "MUTATE: NUDGE EVERYTHING A LITTLE"),
    TAP(ECHIPX, EROWY(3)), PRESS(KEY_L | KEY_DLEFT, 30),
    TAP(ECHIPX, EROWY(3)), PRESS(KEY_L | KEY_DLEFT, 30),
    CAP(18, "STORE A AND B, THEN MORPH BETWEEN"),
    TAP(EABX(0), EROWY(4)),
    TAP(ECHIPX, EROWY(3)), TAP(ECHIPX, EROWY(3)), TAP(ECHIPX, EROWY(3)),
    TAP(EABX(1), EROWY(4)),
    KEYS(KEY_L | KEY_DLEFT),
    DRAG(ESLX(1.0f), EROWY(4), ESLX(0.0f), EROWY(4), 50),
    DRAG(ESLX(0.0f), EROWY(4), ESLX(0.6f), EROWY(4), 40),
    KEYS(0),
    CAP(19, "PRESETS: SAVE THE SOUND YOU MADE"),
    CALL(tour_name_preset),
    TAP(PRESETX, EDITY),
    TAP(SONGBTNX, SONGBTNY(0)),  // SAVE AS
    WAIT(60),
    TAP(SONGBTNX, SONGBTNY(4)),  // BACK
    CALL(tour_name_song),
    CAP(20, "DX7 BRIGHT: HOW HARD THE FM HITS"),
    TAP(TILEX(T_DX7), TILEY(T_DX7)),
    TAP(ETABX(EDP_VOICE), ETABY),
    PRESS(KEY_DLEFT, 20),
    DRAG(EFULLX(0.5f), EROWY(2), EFULLX(0.05f), EROWY(2), 20),
    PRESS(KEY_DLEFT, 20), PRESS(KEY_DRIGHT, 20),
    DRAG(EFULLX(0.05f), EROWY(2), EFULLX(0.95f), EROWY(2), 30),
    PRESS(KEY_DLEFT, 20), PRESS(KEY_DRIGHT, 20),
    TAP(EDITX, EDITY),

    CAP(21, "DRAW: A WAVE YOU DRAW YOURSELF"),
    TAP(TILEX(T_DRAW), TILEY(T_DRAW)),
    TAP(SHAPEX(0), SHAPEY), PRESS(KEY_DLEFT, 20),
    TAP(SHAPEX(2), SHAPEY), PRESS(KEY_DLEFT, 20),
    KEYS(KEY_L | KEY_DLEFT),
    DRAG(PADX(0.0f), PADY(0.5f), PADX(0.2f), PADY(0.95f), 15),
    DRAG(PADX(0.2f), PADY(0.95f), PADX(0.45f), PADY(0.2f), 15),
    DRAG(PADX(0.45f), PADY(0.2f), PADX(0.6f), PADY(0.75f), 15),
    DRAG(PADX(0.6f), PADY(0.75f), PADX(0.8f), PADY(0.05f), 15),
    DRAG(PADX(0.8f), PADY(0.05f), PADX(1.0f), PADY(0.5f), 15),
    WAIT(20),
    KEYS(0),
    CAP(22, "PITCH BEND: SELECT + CIRCLE PAD"),
    KEYS(KEY_DLEFT), WAIT(20),
    CALL(bend_half), KEYS(KEY_DLEFT | KEY_SELECT), WAIT(12),
    CALL(bend_up), WAIT(25), CALL(bend_0), WAIT(15), CALL(bend_down), WAIT(25), CALL(bend_up), WAIT(25),
    CALL(bend_0), KEYS(KEY_DLEFT), WAIT(10), KEYS(0), WAIT(20),

    CAP(23, "ACID BASS: SQUELCH, MONO + GLIDE"),
    TAP(TILEX(T_SQUELCH), TILEY(T_SQUELCH)),
    TAP(EDITX, EDITY),
    TAP(ETABX(EDP_VOICE), ETABY),
    TAP(ECHIPX, EROWY(0)),  // MONO
    DRAG(ESLX(0.0f), EROWY(0), ESLX(0.45f), EROWY(0), 25),  // GLIDE
    PRESS(KEY_DLEFT, 14), PRESS(KEY_X, 14), PRESS(KEY_DLEFT, 14), PRESS(KEY_Y, 14),
    TAP(EDITX, EDITY),
    CAP(24, "PIANO ROLL: NOTES OF ANY LENGTH"),
    TAP(TABX(PAGE_SEQ), TABY),
    TAP(ROLLX, SLY),
    CALL(tour_bass_rows),
    ROLL(0, 45, 2), ROLL(2, 57, 1), ROLL(3, 45, 1), ROLL(4, 48, 2), ROLL(6, 50, 1), ROLL(7, 52, 1),
    ROLL(8, 45, 2), ROLL(10, 55, 2), ROLL(12, 43, 2), ROLL(14, 45, 2),
    WAIT(60),
    CAP(25, "HOLD R + TAP A NOTE: IT SLIDES"),
    KEYS(KEY_R),
    ROLLTAP(3, 45), ROLLTAP(6, 50), ROLLTAP(10, 55),
    KEYS(0),
    WAITSEC(4),
    CAP(26, "PART 2: CHORDS ON THE ROLL"),
    TAP(PICKX(1), PICKY),
    CALL(tour_chord_rows),
    ROLL(0, 57, 8), ROLL(0, 60, 8), ROLL(0, 64, 8),
    ROLL(8, 55, 8), ROLL(8, 59, 8), ROLL(8, 62, 8),
    WAITSEC(3),

    CAP(27, "SAMPLER: START, END, CHOP"),
    TAP(PICKX(2), PICKY),
    TAP(TABX(PAGE_SYNTH), TABY),
    TAP(TILEX(T_MIC), TILEY(T_MIC)),
    PRESS(KEY_DLEFT, 20), PRESS(KEY_DUP, 20),
    DRAG(GRIPX(0.0f), GRIPY, GRIPX(0.15f), GRIPY, 20),
    TAP(CHOPX, CHOPY),
    PRESS(KEY_DLEFT, 10), PRESS(KEY_DDOWN, 10), PRESS(KEY_DRIGHT, 10), PRESS(KEY_DUP, 10),
    CAP(28, "CHOPPED SLICES -> THE DRUM LANES"),
    TAP(SMP_TOKIT_X + SMP_TOKIT_W / 2, CHOPY),
    PRESS(KEY_R | KEY_DLEFT, 12), PRESS(KEY_R | KEY_DDOWN, 12), PRESS(KEY_R | KEY_DRIGHT, 12), PRESS(KEY_R | KEY_DUP, 12),

    CAP(29, "KIT: SEVEN DRUM KITS"),
    TAP(KIT_PREV_X + KIT_ARROW_W / 2, KITHEADY),  // back from the slices: the stock kits
    WAITSEC(2),
    TAP(KIT_NEXT_X + KIT_ARROW_W / 2, KITHEADY), WAITSEC(2),
    TAP(KIT_NEXT_X + KIT_ARROW_W / 2, KITHEADY), WAITSEC(2),
    TAP(KIT_NEXT_X + KIT_ARROW_W / 2, KITHEADY), WAITSEC(2),
    CAP(30, "BUILD YOUR OWN: ANY SAMPLE, TUNED"),
    TAP(KITLANEX(1), KITLANEY(1)),
    TAP(KIT_SNEXT_X + KIT_ARROW_W / 2, KITSMPY), TAP(KIT_SNEXT_X + KIT_ARROW_W / 2, KITSMPY),
    TAP(KIT_SNEXT_X + KIT_ARROW_W / 2, KITSMPY),
    DRAG(KIT_TUNE_X + KIT_SLIDER_W / 2, KITSLY, KIT_TUNE_X + KIT_SLIDER_W * 3 / 4, KITSLY, 20),
    TAP(KITLANEX(0), KITLANEY(0)),
    DRAG(KIT_LEVEL_X + KIT_SLIDER_W / 2, KITSLY, KIT_LEVEL_X + KIT_SLIDER_W * 3 / 4, KITSLY, 20),
    WAITSEC(3),
    TAP(SYN_KIT_X + SYN_EDIT_W / 2, EDITY),

    CAP(31, "FX: CRUSH"),
    TAP(TABX(PAGE_FX), TABY),
    TAP(FXSX, FXSY(FX_CRUSH)),
    DRAG(FXPX(0.2f), FXPY(0.2f), FXPX(0.9f), FXPY(0.8f), 60),
    CAP(32, "FX: SWEEP"),
    TAP(FXSX, FXSY(FX_SWEEP)),
    DRAG(FXPX(0.1f), FXPY(0.6f), FXPX(0.9f), FXPY(0.6f), 70),
    CAP(33, "FX: STUTTER"),
    TAP(FXSX, FXSY(FX_STUTTER)),
    DRAG(FXPX(0.3f), FXPY(0.3f), FXPX(0.7f), FXPY(0.7f), 60),
    CAP(34, "FX: TAPE STOP"),
    TAP(FXSX, FXSY(FX_TAPE)),
    HOLD(FXPX(0.5f), FXPY(0.5f), 60),
    WAIT(30),

    CAP(35, "PUNCH: HOLD A PAD, IT LANDS ON THE 16TH"),
    TAP(FXMODEX(1), TABY),
    HOLDMS(PUNCHX(PUNCH_LOOP8), PUNCHY(PUNCH_LOOP8), 1600),
    DRAG(PUNCHX(PUNCH_LOOP4), PUNCHY(PUNCH_LOOP4), PUNCHX(PUNCH_LOOP32), PUNCHY(PUNCH_LOOP32), 110),  // a roll
    HOLDMS(PUNCHX(PUNCH_TRIPLET), PUNCHY(PUNCH_TRIPLET), 1200),
    HOLDMS(PUNCHX(PUNCH_REVERSE), PUNCHY(PUNCH_REVERSE), 1100),
    HOLDMS(PUNCHX(PUNCH_SHUFFLE), PUNCHY(PUNCH_SHUFFLE), 2300),
    HOLDMS(PUNCHX(PUNCH_SCRATCH), PUNCHY(PUNCH_SCRATCH), 1300),
    CAP(36, "PUNCH: OCTAVES, RISER, GATE, KILLS, DUB"),
    HOLDMS(PUNCHX(PUNCH_OCT_UP), PUNCHY(PUNCH_OCT_UP), 1100),
    HOLDMS(PUNCHX(PUNCH_OCT_DOWN), PUNCHY(PUNCH_OCT_DOWN), 1100),
    HOLDMS(PUNCHX(PUNCH_RISER), PUNCHY(PUNCH_RISER), 2200),
    HOLDMS(PUNCHX(PUNCH_LOFI), PUNCHY(PUNCH_LOFI), 1300),
    HOLDMS(PUNCHX(PUNCH_GATE), PUNCHY(PUNCH_GATE), 1500),
    HOLDMS(PUNCHX(PUNCH_KILL_LOW), PUNCHY(PUNCH_KILL_LOW), 1000),
    HOLDMS(PUNCHX(PUNCH_KILL_HIGH), PUNCHY(PUNCH_KILL_HIGH), 1000),
    HOLDMS(PUNCHX(PUNCH_DUB), PUNCHY(PUNCH_DUB), 500),
    WAITSEC(2),  // (the echo rings on)
    CAP(37, "HOLD STACKS THEM; THE STRIP SEQUENCES THEM"),
    TAP(PHOLDX, TABY),
    TAP(PUNCHX(PUNCH_GATE), PUNCHY(PUNCH_GATE)), TAP(PUNCHX(PUNCH_KILL_HIGH), PUNCHY(PUNCH_KILL_HIGH)),
    WAITSEC(2),
    TAP(PHOLDX, TABY),  // HOLD off: they all let go
    TAP(PUNCHX(PUNCH_LOOP16), PUNCHY(PUNCH_LOOP16)),
    TAP(PSTEPX(6), PSTEPY), TAP(PSTEPX(7), PSTEPY), TAP(PSTEPX(14), PSTEPY), TAP(PSTEPX(15), PSTEPY),
    TAP(PUNCHX(PUNCH_REVERSE), PUNCHY(PUNCH_REVERSE)),
    TAP(PSTEPX(11), PSTEPY), TAP(PSTEPX(12), PSTEPY),
    WAITSEC(5),
    TAP(PSTEPX(11), PSTEPY), TAP(PSTEPX(12), PSTEPY),  // (off again for the rest of the tour)
    TAP(PUNCHX(PUNCH_LOOP16), PUNCHY(PUNCH_LOOP16)),
    TAP(PSTEPX(6), PSTEPY), TAP(PSTEPX(7), PSTEPY), TAP(PSTEPX(14), PSTEPY), TAP(PSTEPX(15), PSTEPY),
    TAP(FXMODEX(0), TABY),

    CAP(38, "MIX: DRIVE, CRUSH, TONE, PAN, MUTE, SOLO"),
    TAP(TABX(PAGE_MIX), TABY),
    DRAG(KNOBX(0, MIX_DRIVE), KNOBY(MIX_DRIVE), KNOBX(0, MIX_DRIVE), KNOBY(MIX_DRIVE) - 40, 30),
    DRAG(KNOBX(MIX_DRUMS, MIX_CRUSH), KNOBY(MIX_CRUSH), KNOBX(MIX_DRUMS, MIX_CRUSH), KNOBY(MIX_CRUSH) - 25, 30),
    DRAG(KNOBX(1, MIX_PAN), KNOBY(MIX_PAN), KNOBX(1, MIX_PAN), KNOBY(MIX_PAN) + 16, 25),
    DRAG(FADERX(2), CAPY(0.75f), FADERX(2), CAPY(0.55f), 25),
    CAP(39, "ECHO AND VERB SENDS ON EVERY PART"),
    DRAG(KNOBX(MIX_DRUMS, MIX_ECHO), KNOBY(MIX_ECHO), KNOBX(MIX_DRUMS, MIX_ECHO), KNOBY(MIX_ECHO) + 40, 30),
    DRAG(KNOBX(MIX_DRUMS, MIX_VERB), KNOBY(MIX_VERB), KNOBX(MIX_DRUMS, MIX_VERB), KNOBY(MIX_VERB) + 40, 30),
    WAIT(60),

    CAP(40, "TAPE: RECORD THE JAM, THEN SCRATCH IT"),
    TAP(TABX(PAGE_TAPE), TABY),
    TAP(TAPE_REC_X + TAPE_BTN_W / 2, TBTNY),
    TAP(TAPE_PLAY_X + TAPE_BTN_W / 2, TBTNY),
    WAITSEC(5),
    TAP(TAPE_PLAY_X + TAPE_BTN_W / 2, TBTNY),
    TAP(TAPE_REC_X + TAPE_BTN_W / 2, TBTNY),
    TAP(TAPE_REW_X + TAPE_BTN_W / 2, TBTNY),
    TAP(TAPE_PLAY_X + TAPE_BTN_W / 2, TBTNY),
    WAITSEC(2),
    DRAG(TAPE_WIN_X + 160, TWINY, TAPE_WIN_X + 60, TWINY, 20),
    DRAG(TAPE_WIN_X + 60, TWINY, TAPE_WIN_X + 150, TWINY, 20),
    DRAG(TAPE_WIN_X + 150, TWINY, TAPE_WIN_X + 70, TWINY, 20),
    WAITSEC(2),
    TAP(TAPE_PLAY_X + TAPE_BTN_W / 2, TBTNY),

    CAP(41, "HOLD SONG: ARRANGE THE PATTERNS"),
    TAP(TABX(PAGE_SEQ), TABY),
    TAP(ROLLX, SLY), TAP(ROLLX, SLY),
    HOLD(SONGX, SLY, 40),
    TAP(CELLX(0), CELLY(0)), TAP(SLX(0), SLY), TAP(CELLX(0), CELLY(0)), TAP(CHIPX(0), CHIPY), TAP(CHIPX(1), CHIPY),
    TAP(CELLX(1), CELLY(1)), TAP(SLX(0), SLY), TAP(CELLX(1), CELLY(1)), TAP(CELLX(1), CELLY(1)),
    WAIT(120),

    CAP(42, "SAVE IT, THEN MIX IT DOWN TO A WAV"),
    TAP(TABX(PAGE_SOUND), TABY),
    TAP(SONGS_BTN_X + SONGS_BTN_W / 2, SONGS_BTN_Y + SONGS_BTN_H / 2),
    TAP(SONGBTNX, SONGBTNY(0)),
    WAIT(150),
    TAP(TABX(PAGE_MIX), TABY),
    TAP(MIXDOWN_X + MIXDOWN_W / 2, TABY),
    WAITSEC(4),
    TAP(TABX(PAGE_SEQ), TABY),
    WAITSEC(10),

    CAP(0, "THAT'S VIBE MACHINE. HAVE FUN!"),
    WAIT(200),
    CALL(rec_stop),
    WAIT(100000),
};
#else
static const StoryEv kStory[] = {
    CAP(0, "VIBE MACHINE: FROM NOTHING TO A FINISHED SONG"),
    CALL(story_blank),
    CALL(rec_start),
    WAIT(150),

    CAP(1, "DRUMS: TAP THE GRID"),
    TAP(TABX(PAGE_SEQ), TABY),
    TAP(GX(0), DY(0)), TAP(GX(4), DY(0)), TAP(GX(8), DY(0)), TAP(GX(12), DY(0)),
    TAP(PLAYX, TABY),
    TAP(GX(4), DY(4)), TAP(GX(12), DY(4)),
    CAP(1, "DRUMS: DRAG TO PAINT THE HATS"),
    DRAG(GX(2), DY(2), GX(3), DY(2), 10), DRAG(GX(6), DY(2), GX(7), DY(2), 10),
    DRAG(GX(10), DY(2), GX(11), DY(2), 10), DRAG(GX(14), DY(2), GX(15), DY(2), 10),
    TAP(GX(2), DY(3)), TAP(GX(6), DY(3)), TAP(GX(10), DY(3)), TAP(GX(14), DY(3)),
    TAP(GX(3), DY(5)), TAP(GX(6), DY(5)), TAP(GX(11), DY(5)), TAP(GX(14), DY(5)),
    TAP(GX(0), SEQ_ACC_Y + SEQ_ACC_H / 2),
    CAP(1, "...AND SOME SWING"),
    DRAG(SWINGX(0.0f), SLY, SWINGX(0.68f), SLY, 30),
    WAITSEC(3),

    CAP(2, "BASS: PART 1, A JUNO BRASS SWELL"),
    TAP(TABX(PAGE_SYNTH), TABY),
    TAP(DOTX(1), DOTY(0)),  // (A12)
    HOLD(KEYX(0), KEYY, 20), HOLD(KEYX(0), KEYY, 20),
    TAP(TABX(PAGE_SEQ), TABY),
    TAP(ROLLX, SLY),
    CALL(story_scroll_bass),
    CAP(2, "BASS: LOW NOTES, OFF THE BEAT"),
    ROLLTAP(2, 36), ROLLTAP(6, 36), ROLLTAP(10, 36), ROLLTAP(14, 36),
    WAITSEC(4),

    CAP(3, "CHORDS: PART 2, A PLUCK"),
    TAP(PICKX(1), PICKY),
    CALL(story_scroll_chords),
    ROLLTAP(0, 55), ROLLTAP(0, 59), ROLLTAP(0, 60), ROLLTAP(0, 64),
    ROLLTAP(3, 55), ROLLTAP(3, 59), ROLLTAP(3, 60), ROLLTAP(3, 64),
    ROLLTAP(9, 55), ROLLTAP(9, 59), ROLLTAP(9, 60), ROLLTAP(9, 64),
    ROLLTAP(12, 55), ROLLTAP(12, 59), ROLLTAP(12, 60), ROLLTAP(12, 64),
    WAITSEC(3),

    CAP(4, "A SECOND BAR: HOLD BAR, IT COPIES THE FIRST"),
    HOLD(BARX, SLY, 40),
    TAP(BARX, SLY),  // bar 2 on screen
    CAP(4, "...MOVE ITS CHORDS: C TO F, THEN G"),
    ROLLTAP(0, 55), ROLLTAP(0, 59), ROLLTAP(0, 57), ROLLTAP(0, 65),
    ROLLTAP(3, 55), ROLLTAP(3, 59), ROLLTAP(3, 57), ROLLTAP(3, 65),
    ROLLTAP(9, 55), ROLLTAP(9, 59), ROLLTAP(9, 57), ROLLTAP(9, 65),
    ROLLTAP(12, 60), ROLLTAP(12, 64), ROLLTAP(12, 62), ROLLTAP(12, 65),
    CAP(4, "...AND AN EXTRA KICK TO TURN IT ROUND"),
    TAP(ROLLX, SLY), TAP(ROLLX, SLY),  // past the SHOTS, back to the grid
    TAP(GX(15), DY(0)), TAP(GX(14), DY(5)), TAP(GX(13), DY(5)),
    WAITSEC(6),

    CAP(5, "MIX: SOLO EACH PART TO CHECK IT"),
    TAP(TABX(PAGE_MIX), TABY),
    TAP(SOLOX(0), SOLOY), WAITSEC(3), TAP(SOLOX(0), SOLOY),
    TAP(SOLOX(1), SOLOY), WAITSEC(4), TAP(SOLOX(1), SOLOY),
    WAITSEC(3),

    CAP(6, "VARIATION: HOLD B TO COPY, THEN CHANGE IT"),
    TAP(TABX(PAGE_SEQ), TABY),
    HOLD(SLX(1), SLY, 50),
    WAITSEC(5),  // playing, the switch to B waits for the pattern's end
    TAP(GX(13), DY(6)), TAP(GX(14), DY(1)), TAP(GX(15), DY(6)),  // a fill, in bar 2
    TAP(BARX, SLY),
    TAP(GX(0), DY(7)),
    WAITSEC(4),

    CAP(7, "RECORD A FILTER SWEEP INTO PATTERN B"),
    TAP(RECX, TABY),
    TAP(TABX(PAGE_FX), TABY),
    TAP(FXSX, FXSY(FX_SWEEP)),
    DRAG(FX_PAD_X + 30, FX_PAD_Y + 112, FX_PAD_X + FX_PAD_W - 20, FX_PAD_Y + 88, 250),
    TAP(TABX(PAGE_SEQ), TABY),
    TAP(RECX, TABY),
    WAITSEC(4),

    CAP(8, "ARRANGE: HOLD SONG, ADD ROWS"),
    HOLD(SONGX, SLY, 40),
    TAP(CELLX(0), CELLY(0)), TAP(SLX(0), SLY), TAP(CHIPX(MIX_DRUMS), CHIPY),
    TAP(CELLX(1), CELLY(1)), TAP(SLX(0), SLY),
    TAP(CELLX(2), CELLY(2)), TAP(SLX(1), SLY), TAP(CELLX(2), CELLY(2)),
    TAP(CELLX(3), CELLY(3)), TAP(SLX(0), SLY),
    TAP(CELLX(4), CELLY(4)), TAP(SLX(1), SLY),
    WAIT(150),

    CAP(9, "SAVE IT: SONGS, SAVE AS"),
    TAP(TABX(PAGE_SOUND), TABY),
    TAP(SONGS_BTN_X + SONGS_BTN_W / 2, SONGS_BTN_Y + SONGS_BTN_H / 2),
    TAP(SONG_BTN_X + SONG_BTN_W / 2, SONG_BTN_Y0 + SONG_BTN_H / 2),
    WAIT(200),

    CAP(10, "MIXDOWN: THE WHOLE SONG TO A WAV"),
    TAP(TABX(PAGE_MIX), TABY),
    TAP(MIXDOWN_X + MIXDOWN_W / 2, TABY),
    WAITSEC(4),
    TAP(TABX(PAGE_SEQ), TABY),  // watch the song go by on the SONG sheet...
    WAITSEC(13),
    TAP(TABX(PAGE_FX), TABY),   // ...and the filter sweep play itself in B
    WAITSEC(14),

    CAP(0, "DONE: mixes/TURBO PALM.wav"),
    WAIT(240),
    CALL(rec_stop),
    WAIT(100000),
};
#endif

#define STORY_MOVE 14  // frames the stylus takes to get somewhere
#define STORY_GAP 10   // frames between gestures

static int s_story_i, s_story_t;
static u32 s_story_keys, s_story_keys_was;  // buttons the script is holding
static float s_story_x = 160, s_story_y = 120;

// Fills in this frame's input from the script. Returns nothing: it just
// replaces what the hardware said.
static void story_touch(u32 *down, u32 *held, u32 *up, touchPosition *tp);
static void story_input(u32 *down, u32 *held, u32 *up, touchPosition *tp) {
    *down = s_story_keys & ~s_story_keys_was;  // buttons first; the stylus adds KEY_TOUCH below
    *held = s_story_keys;
    *up = s_story_keys_was & ~s_story_keys;
    s_story_keys_was = s_story_keys;
    story_touch(down, held, up, tp);
}

static void story_touch(u32 *down, u32 *held, u32 *up, touchPosition *tp) {
    while (s_story_i < (int)(sizeof(kStory) / sizeof(kStory[0]))) {
        const StoryEv *e = &kStory[s_story_i];
        if (e->k == S_CAP) {
            g_app.caption = e->text;
            g_app.caption_n = e->a;
            s_story_i++;
            continue;
        }
        if (e->k == S_CALL) {
            e->fn();
            s_story_i++;
            continue;
        }
        if (e->k == S_KEYS) {
            s_story_keys = (u32)e->a;
            s_story_i++;
            continue;
        }
        if (e->k == S_WAIT) {
            if (++s_story_t >= e->n) {
                s_story_i++;
                s_story_t = 0;
            }
            return;
        }
        if (e->k == S_WAITSEC) {
            static uint64_t until;
            if (s_story_t++ == 0) until = svcGetSystemTick() + (uint64_t)e->n * SYSCLOCK_ARM11;
            if (svcGetSystemTick() >= until) {
                s_story_i++;
                s_story_t = 0;
            }
            return;
        }
        // A gesture: glide there, press, (drag / hold), lift, pause.
        int x = e->a, y = e->b, x2 = e->a, y2 = e->b, press = e->n;
        if (e->k == S_DRAG) {
            x2 = e->c;
            y2 = e->d;
        } else if (e->k == S_DRAGH) {  // from wherever that handle is now
            static int hx0, hy0;
            if (s_story_t == 0) {
                float hx[3], hy[3];
                ui_env_handles(part_edit()->cur.p, hx, hy);
                hx0 = (int)hx[e->a];
                hy0 = (int)hy[e->a];
            }
            x = hx0;
            y = hy0;
            x2 = e->c;
            y2 = e->d;
        } else if (e->k == S_ROLL && e->c == 0) {  // just a tap on the note there
            const int row = music_roll_row(e->b, g_app.roll_chromatic) - g_app.roll_scroll;
            x = x2 = ROLL_X0 + e->a * ROLL_CELL_W + ROLL_CELL_W / 2;
            y = y2 = ROLL_Y0 + (ROLL_ROWS - 1 - row) * ROLL_ROW_H + ROLL_ROW_H / 2;
            press = 5;
        } else if (e->k == S_ROLL) {  // a note on the piano roll, stretched to its length
            const int row = music_roll_row(e->b, g_app.roll_chromatic) - g_app.roll_scroll;
            x = ROLL_X0 + e->a * ROLL_CELL_W + ROLL_CELL_W / 2;
            y = ROLL_Y0 + (ROLL_ROWS - 1 - row) * ROLL_ROW_H + ROLL_ROW_H / 2;
            // Length 1 after a longer note: a nudge left sets it (new notes
            // take the last length you stretched to).
            x2 = e->c > 1 ? x + (e->c - 1) * ROLL_CELL_W : x - ROLL_CELL_W;
            y2 = y;
            press = 6 + e->c * 3;
        }
        const int t = s_story_t++;
        const float sx = s_story_x, sy = s_story_y;
        g_app.cursor_on = true;
        if (t < STORY_MOVE) {  // gliding over
            const float f = (float)(t + 1) / STORY_MOVE, ease = f * f * (3 - 2 * f);
            g_app.cursor_x = sx + (x - sx) * ease;
            g_app.cursor_y = sy + (y - sy) * ease;
            g_app.cursor_down = false;
            if (t == STORY_MOVE - 1) {
                s_story_x = x;
                s_story_y = y;
            }
            return;
        }
        const int p = t - STORY_MOVE;
        if (e->k == S_HOLD && e->c > 0) {  // a timed hold: down until the time is up
            static uint64_t until;
            static int end;  // the frame it ended on, fixed once it has (-1 while held)
            if (p == 0) {
                until = svcGetSystemTick() + (uint64_t)e->c * (SYSCLOCK_ARM11 / 1000);
                end = -1;
            }
            if (end < 0 && p > 0 && svcGetSystemTick() >= until) end = p - 1;
            press = end < 0 ? p + 1 : end;
        }
        if (p <= press) {  // stylus down (dragging along, if it's a drag)
            const float f = press > 0 ? (float)p / press : 1.0f;
            const float cx = x + (x2 - x) * f, cy = y + (y2 - y) * f;
            *held |= KEY_TOUCH;
            if (p == 0) *down |= KEY_TOUCH;
            tp->px = (u16)cx;
            tp->py = (u16)cy;
            g_app.cursor_x = cx;
            g_app.cursor_y = cy;
            g_app.cursor_down = true;
            return;
        }
        if (p == press + 1) {  // lift
            *up |= KEY_TOUCH;
            s_story_x = x2;
            s_story_y = y2;
            g_app.cursor_down = false;
            return;
        }
        if (p < press + 1 + STORY_GAP) return;
        s_story_i++;
        s_story_t = 0;
    }
}
#endif

int main(void) {
    gfxInitDefault();
    gfxSet3D(true);  // the top-screen scene has real depth; the slider scales it
    C3D_Init(C3D_DEFAULT_CMDBUF_SIZE);
    C2D_Init(16384);  // the pattern engine draws a lot of small triangles
    C2D_Prepare();
    C3D_RenderTarget *top = C2D_CreateScreenTarget(GFX_TOP, GFX_LEFT);
    C3D_RenderTarget *top_right = C2D_CreateScreenTarget(GFX_TOP, GFX_RIGHT);
    C3D_RenderTarget *bottom = C2D_CreateScreenTarget(GFX_BOTTOM, GFX_LEFT);
    ui_init();

    core_init();

    hidSetRepeatParameters(18, 5);
    u32 bg = C2D_Color32(0x00, 0x00, 0x00, 0xFF);
    int16_t scope[SCOPE_POINTS];

    while (aptMainLoop()) {
#ifdef __ANDROID__
        if (phone_on()) {  // the phone's own UI (android/phone) instead of the 3DS's
            phone_frame();
            continue;
        }
#endif
        hidScanInput();
        u32 down = hidKeysDown(), held = hidKeysHeld(), up = hidKeysUp(), repeat = hidKeysDownRepeat();
        hidTouchRead(&s_tp);
#ifdef VM_STORY
        story_input(&down, &held, &up, &s_tp);  // the script plays the 3DS
        repeat = 0;
#elif defined(__3DS__)
        const bool guide = g_app.page == PAGE_HOME && g_app.home == HOME_CONTROLS;
        if (guide) controls_press(down, held);
        controls_filter(guide, &down, &held, &up, &repeat);
#endif
        s_keys_held = held;
        // (Not on the press frame itself: s_start_down is only set below.)
        if (s_start_active && (held & KEY_START) && !(down & KEY_START) && g_app.frame - s_start_down >= QUIT_HOLD_FRAMES) break;

        core_frame_begin();
        ui_tape_ui_state(g_app.tape_armed, tape_speed_now());

#ifdef VM_DEMO
        // Debug attract mode (make DEMO=1): silent, starts the sequencer and
        // rotates themes, flipping to the SEQ page half the time.
        if (g_app.frame == 1) {
            select_sound(sound_sampler_index() - 1);  // the first SYNTH visit lands on the SAMPLER
            for (int i = 1; i < 4; i++) {  // a little song: A, then three rolled variations
                SeqPattern pat;
                dice_groove(&pat, 777u * i, 0);
                for (int k = 0; k < pat.count; k++) pat.notes[k].part = (uint8_t)(k % PARTS);  // all three parts play
                seq_put_slot(i, &pat);
            }
            seq_set_song(true);
            seq_set_swing(0.18f);
            g_app.tape_armed = true;                // and the tape records the demo
            tape_record(true);
            tape_button(TAPE_HIT_PLAY);
        }
        if (g_app.frame % 300 == 299) tape_select((int)((g_app.frame / 300) % TAPE_TRACKS));
        if (g_app.frame % 480 == 479) theme_next();
        g_app.page = (Page)((g_app.frame / 120) % (PAGE_COUNT + 2));  // + SONGS and HOME
        if (g_app.frame == 40 || g_app.frame == 50 || g_app.frame == 60) {
            char nm[SONG_NAME_MAX + 1];
            song_random_name(g_app.frame * 7919u, nm);
            save_song(nm);
        }
        if (g_app.page == PAGE_SONGS && g_app.frame % 120 == 0) refresh_songs();
        g_app.roll_view = (g_app.frame / 720) % 3 == 1;  // SEQ shows the grid, the piano roll and the SHOTS in turn
        g_app.lanes_view = (g_app.frame / 720) % 3 == 2;
        if (g_app.frame % 720 == 0) switch_part((int)((g_app.frame / 720) % PARTS));
        update_song_dirty();
        if (g_app.page == PAGE_SYNTH && g_app.frame % 120 == 0) select_sound(g_app.sound + 1);
        if (g_app.page == PAGE_MIX) {  // someone at the desk: knobs turning, a fader riding
            const float ph = g_app.frame * 0.03f;
            g_app.mix[1].knob[MIX_DRIVE] = 0.55f + 0.4f * sinf(ph);
            g_app.mix[MIX_DRUMS].knob[MIX_CRUSH] = 0.35f;
            g_app.mix[0].knob[MIX_PAN] = 0.5f + 0.35f * sinf(ph * 0.6f);
            g_app.mix[2].knob[MIX_TONE] = 0.78f;
            g_app.mix[2].level = 0.55f + 0.15f * sinf(ph * 0.8f);
            g_app.mix_solo = 0;
            g_app.mix_strip = 1;
            g_app.mix_grab = MIX_GRAB_KNOB + MIX_DRIVE;  // shows its value
            for (int k = 0; k < MIX_STRIPS; k++) mix_apply(k);
        } else if (g_app.mix_strip >= 0) {
            g_app.mix_strip = -1;
            g_app.mix_grab = MIX_GRAB_NONE;
        }
        {   // wander a pretend stylus around the pads
            float a = g_app.frame * 0.05f;
            float px = 0.5f + 0.38f * sinf(a), py = 0.5f + 0.38f * cosf(a * 1.3f);
            g_app.pad_touch = g_app.page == PAGE_SYNTH || g_app.page == PAGE_FX;
            g_app.pad_x = px;
            g_app.pad_y = py;
            if (g_app.page == PAGE_SYNTH && sound_get(g_app.sound)->kind == SOUND_CUSTOM) {
                set_macro(0, px);
                set_macro(1, py);
            }
            // Pretend to record when the SAMPLER comes round, for screenshots.
            unsigned f = g_app.frame % 120;
            g_app.mic_rec = g_app.page == PAGE_SYNTH && g_app.sound == sound_sampler_index() && f > 30 && f < 100;
            g_app.mic_level = fabsf(sinf(g_app.frame * 0.4f)) * 0.8f;
            if (g_app.mic_rec) g_app.mic_secs = (f - 30) / 60.0f;
            g_app.fx_sel = (int)((g_app.frame / 480) % FX_COUNT);
            for (int k = 0; k < FX_COUNT; k++)
                if (k != g_app.fx_sel || g_app.page != PAGE_FX) fx_set((FxKind)k, false, px, py);
            if (g_app.page == PAGE_FX) fx_pad_move(px, py);
        }
#endif
#ifdef VM_SHARE
        if (g_share.open) online_input(down);
        else
#endif
        {
            handle_buttons(down, held, up, repeat);
            handle_touch(down, held, up);
        }
        core_frame_end();

        AudioStats stats = audio_out_stats();
#if defined(VM_TUNE) && !defined(VM_DEMO)  // (make TUNE=1: a tuning build)
        {   // perf log (sdmc:/3ds/vibe-machine/perf.txt, started afresh each run):
            // every 2 s while something plays, where each audio block's time
            // went, as percentages of real time. For tuning on real hardware.
            static FILE *pf;
            static int lines;
            if (!pf) {
                pf = fopen(STORAGE_DIR "/perf.txt", "w");
                if (pf) setvbuf(pf, NULL, _IOFBF, 256 * 1024);  // big enough that stdio never writes mid-song by itself
                if (pf) fprintf(pf, "%s\n", engine_core_report());
                if (pf) fprintf(pf, "second core: %s\nframe page oscs | core0: render mix post | core1 | total worst | cpu peak gaps | share stalls punch | core1 limit %%\n",
                                engine_two_cores() ? "running" : "NOT AVAILABLE (everything on core 0)");
            }
            if (pf && g_app.frame % 120 == 0 && lines < 3000) {
                const EnginePerf ep = engine_perf();
                {  // (every time: an idle line is evidence too)
                    const AudioDiag ad = audio_out_diag();
                    fprintf(pf, "%u %d %.0f | %.0f %.0f %.0f | %.0f | %.0f %.0f | %.0f %.0f %u | %.2f %u %04X | %d"
                                " | cb %lu gap %lums | wake %lu gap %lums | found empty 0:%lu 1:%lu 2:%lu 3:%lu 4:%lu | fill %lums queue %luus"
                                " | wait %.0f park %.0f lock %.0f | sounds %d %d %d patches %d %d %d"
                                " | window: weight avg %.0f max %.0f, core0 avg %.0f, core1 avg %.0f max %.0f, total avg %.0f, over100 %lu of %lu, mixdown %.0f of which hook %.0f | echo %.0f verb %.0f\n",
                            (unsigned)g_app.frame, (int)g_app.page, (double)ep.oscs, (double)(ep.render0 * 100),
                            (double)(ep.fill * 100), (double)(ep.post * 100), (double)(ep.core1 * 100),
                            (double)(ep.total * 100), (double)(ep.total_max * 100), (double)(stats.load * 100),
                            (double)(stats.load_peak * 100), (unsigned)stats.late, (double)ep.share, (unsigned)ep.stalls,
                            (unsigned)punch_state().active, engine_core1_limit(), (unsigned long)ad.callbacks,
                            (unsigned long)(ad.callback_gap_us / 1000), (unsigned long)ad.wakes, (unsigned long)(ad.wake_gap_us / 1000),
                            (unsigned long)ad.filled[0], (unsigned long)ad.filled[1], (unsigned long)ad.filled[2],
                            (unsigned long)ad.filled[3], (unsigned long)ad.filled[4], (unsigned long)(ad.fill_us / 1000),
                            (unsigned long)ad.queue_us, (double)(ep.wait_max * 100), (double)(ep.park_max * 100),
                            (double)(ep.lock_max * 100), g_app.parts[0].sound, g_app.parts[1].sound, g_app.parts[2].sound,
                            g_app.parts[0].patch, g_app.parts[1].patch, g_app.parts[2].patch, (double)ep.w_weight,
                            (double)ep.w_weight_max, (double)(ep.w_core0 * 100), (double)(ep.w_core1 * 100),
                            (double)(ep.w_core1_max * 100), (double)(ep.w_total * 100), (unsigned long)ep.w_over,
                            (unsigned long)ep.w_blocks, (double)(ep.w_fill * 100), (double)(ep.w_hook * 100),
                            (double)(g_app.params[PARAM_ECHO] * 100), (double)(g_app.params[PARAM_REVERB] * 100));
                    lines++;
                }
                if (!g_app.seq.playing && !g_app.tape.playing && g_app.frame % 300 == 0) fflush(pf);  // (the SD card: only when stopped)
            }
        }
#endif
        audio_out_scope(scope);

        ui_update(&g_app, &stats);
        float depth = osGet3DSliderState();

        C3D_FrameBegin(C3D_FRAME_SYNCDRAW);
#ifdef __3DS__
        ui_mix_prepare(&g_app);
#endif
#ifdef VM_RECORD
        rec_frame();
#endif
        C2D_TargetClear(top, bg);
        C2D_SceneBegin(top);
        ui_draw_top(&g_app, &stats, scope, -depth);
        if (depth > 0.0f) {
            C2D_TargetClear(top_right, bg);
            C2D_SceneBegin(top_right);
            ui_draw_top(&g_app, &stats, scope, depth);
        }
        C2D_TargetClear(bottom, bg);
        C2D_SceneBegin(bottom);
        ui_draw_bottom(&g_app);
        C3D_FrameEnd(0);
#ifdef VM_GAP_LOG
        AudioView view = VIEW_OTHER;
        if (g_studio.page == ST_GRAPH) view = VIEW_BOARD;
        else if (g_studio.page == ST_KNOBS && g_studio.node == CREW_PAD) view = VIEW_XY;
        else if (g_studio.page == ST_CLOSED && g_app.page == PAGE_SYNTH) view = VIEW_SYNTH;
        audio_out_frame(view);
#endif
        core_run_job();  // after the frame that shows "SAVING..." has gone out
#ifdef __3DS__
        if (s_radio_requested) {
            s_radio_requested = false;
            // The radio modal consumes the stylus-up event.
            handle_touch(0, 0, KEY_TOUCH);
            s_start_active = false;
            if (!radio_run(top, top_right, bottom, s_tool_pad)) break;
            s_tool_pad = LIVE_RADIO;
        }
#endif
    }

#ifdef VM_SHARE
    share_shutdown();
#endif
    core_exit();
    ui_exit();
    C2D_Fini();
    C3D_Fini();
    gfxExit();
    return 0;
}
