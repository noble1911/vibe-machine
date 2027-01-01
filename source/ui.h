// ui.h -- citro2d drawing for both screens, plus the bottom-screen layout
// that touch input hit-tests against.
//
// Look: loud 90s Memphis. Switchable themes (see theme.c), layered
// see-through triangles with real stereoscopic depth on the top screen,
// pattern backgrounds and sticker-style cards with hard shadows below.
// Every note fires a burst of motifs.
#pragma once

#include <citro2d.h>

#include "app.h"
#include "audio_out.h"

#define TOP_W 400
#define TOP_H 240
#define BOTTOM_W 320
#define BOTTOM_H 240

// Bottom screen, every page: a row of six icon tabs at the top...
#define TAB_Y 2
#define TAB_H 18
#define TAB_X0 2
#define TAB_W 20
#define TAB_PITCH 22
// ...and the eight-key strip at the bottom.
#define KEYS_Y0 166
#define KEYS_H 66
#define KEY_W (BOTTOM_W / MUSIC_KEYS)

// SOUND page: four vertical sliders and the MENU button.
#define SLIDER_X0 8
#define SLIDER_W 46
#define SLIDER_GAP 16
#define SLIDER_LABEL_Y 26
#define SLIDER_Y0 46
#define SLIDER_H 54
// ...then the KEY row (root, scale) and the ARP row (on, mode, rate, octaves).
#define KEYROW_Y 124
#define ARPROW_Y 144
#define ROW_H 16
#define ROW_X0 8
#define ROOT_W 54     // KEY: tap the left half to go down a semitone, the right half up
#define SCALE_X 66
#define SCALE_W 174   // the scale: left half back, right half on
#define ARP_W 54      // ARP stickers: on/off, mode, rate, octaves
#define ARP_PITCH 58
typedef enum {
    SND_HIT_NONE = -1,
    SND_HIT_ROOT_DOWN,
    SND_HIT_ROOT_UP,
    SND_HIT_SCALE_PREV,
    SND_HIT_SCALE_NEXT,
    SND_HIT_ARP_ON,
    SND_HIT_ARP_MODE,
    SND_HIT_ARP_RATE,
    SND_HIT_ARP_OCT,
    SND_HIT_OCT_DOWN,
    SND_HIT_OCT_UP,
} SoundRowHit;
#define MENU_X 262
#ifdef __3DS__
#define OCT_UP_Y 26
#define OCT_DOWN_Y 76
#define OCT_H 24
#define MENU_Y 106
#define MENU_H 24
#else
#define MENU_Y 46
#define MENU_H 62
#endif
#define MENU_W 52

// SEQ page: transport stickers in the tab row, then the step grid
// (one synth row above eight drum lanes).
#define SEQ_PLAY_X 134
#define SEQ_REC_X 162
#define SEQ_BTN_W 26
#define SEQ_BPM_DOWN_X 190
#define SEQ_BPM_VALUE_X 206
#define SEQ_BPM_VALUE_W 30
#define SEQ_BPM_UP_X 238
#define SEQ_BPM_BTN_W 14
#define SEQ_CLEAR_X 256
#define SEQ_CLEAR_W 28
#define SEQ_DICE_X 288
#define SEQ_DICE_W 28
#define SEQ_GRID_X 22
#define SEQ_CELL_W 18
#define SEQ_SYNTH_Y 27
#define SEQ_SYNTH_H 14
#define SEQ_ACC_Y 44     // thin accent row between the synth row and the drums
#define SEQ_ACC_H 7
#define SEQ_DRUM_Y 53
#define SEQ_DRUM_PITCH 11
#define SEQ_DRUM_H 10
#define SEQ_ROW_ACCENT (1 + SEQ_LANES)  // ui_hit_seq_cell row for the accent row
// Pattern slots A..H, SONG and SWING along the bottom of the SEQ page.
#define SEQ_SLOT_Y 145
#define SEQ_SLOT_H 17
#define SEQ_SLOT_X0 4
#define SEQ_SLOT_W 18
#define SEQ_SLOT_PITCH 20
#define SEQ_SONG_X 166
#define SEQ_SONG_W 30
#define SEQ_ROLL_X 199       // GRID, ROLL, SHOTS: tap for the next
#define SEQ_ROLL_W 30
#define SEQ_BAR_X 232       // BAR: which bar is on screen (tap) / the length (hold)
#define SEQ_BAR_W 36
#define SEQ_SWING_X 271
#define SEQ_SWING_W 45
#define SEQ_HIT_SONG SEQ_SLOTS        // ui_hit_seq_slot results beyond 0..7
#define SEQ_HIT_SWING (SEQ_SLOTS + 1)
#define SEQ_HIT_ROLL (SEQ_SLOTS + 2)
#define SEQ_HIT_BAR (SEQ_SLOTS + 3)

// SEQ page, ROLL view: a scale/chromatic toggle and a keyboard strip on the
// left, then 16 step columns by ROLL_ROWS pitch rows.
#define ROLL_TOGGLE_X 4
#define ROLL_TOGGLE_Y 26
#define ROLL_TOGGLE_W 20
#define ROLL_TOGGLE_H 11
#define ROLL_KEYS_X 4
#define ROLL_KEYS_W 20
#define ROLL_X0 26
#define ROLL_CELL_W 18
#define ROLL_Y0 38
#define ROLL_ROW_H 8
#define ROLL_ROWS 13
#define ROLL_PART_X0 28   // part pickers in the roll's header
#define ROLL_PART_W 16
#define ROLL_PART_PITCH 18

// SEQ page, SHOTS view: a lane for each pad; its number on the left, then the
// bar's 16 steps.
#define LANE_Y 27
#define LANE_PITCH 14
#define LANE_H 13

// SEQ page, SONG sheet (hold SONG): the arrangement as stickers, 8 x 4.
#define ARR_HEAD_Y 26
#define ARR_HEAD_H 15
#define ARR_END_X 4
#define ARR_END_W 50
#define ARR_MUTE_X0 115   // who plays in the picked row: the parts, the drums, the shots, the tape's tracks
#define ARR_MUTE_W 15
#define ARR_MUTE_PITCH 15.8f
#define ARR_WHO (SEQ_ARR_TAPE + TAPE_TRACKS)
#define ARR_DEL_X 258
#define ARR_DEL_W 34
#define ARR_X0 4
#define ARR_Y0 45
#define ARR_COLS 8
#define ARR_CELL_W 36
#define ARR_CELL_H 21
#define ARR_PITCH_X 39
#define ARR_PITCH_Y 24
typedef enum {
    ARR_HIT_NONE = -1,
    ARR_HIT_END,
    ARR_HIT_DEL,
    ARR_HIT_CLOSE,
    ARR_HIT_MUTE,                // + part (PARTS = drums, then the shots; SEQ_ARR_TAPE + t: a tape track)
    ARR_HIT_CELL = ARR_HIT_MUTE + ARR_WHO,  // + row
} ArrHit;

// SEQ page, the library of ready-made patterns (hold the dice): its tabs,
// SOUND (takes the sound too) and the close box, then 2 x 6 names.
#define GRV_HEAD_Y 26
#define GRV_HEAD_H 15
#define GRV_PREV_X 4      // < GENRE >
#define GRV_ARROW_W 18
#define GRV_NAME_X 24
#define GRV_NAME_W 96
#define GRV_NEXT_X 122
#define GRV_BPM_X 146     // that genre's tempo: tap to take it
#define GRV_BPM_W 58
#define GRV_SND_X 210
#define GRV_SND_W 76
#define GRV_CLOSE_X 292
#define GRV_CLOSE_W 22
#define GRV_X0 4
#define GRV_Y0 46
#define GRV_W 152
#define GRV_H 14
#define GRV_PITCH_X 157
#define GRV_PITCH_Y 16
typedef enum { GRV_HIT_NONE = -1, GRV_HIT_CLOSE, GRV_HIT_SOUND, GRV_HIT_PREV, GRV_HIT_NEXT, GRV_HIT_BPM, GRV_HIT_ROW } GrooveHit;
// The QUANTIZE sheet: a chip for each SeqQuantize, and what's there already
// moved onto the grid (this part's notes, the drums, the shots).
#define QNT_X0 4
#define QNT_W 41
#define QNT_PITCH 45
#define QNT_Y 48
#define QNT_H 20
#define QNT_TIDY_Y 108
#define QNT_TIDY_H 20
#define QNT_TIDY_W 100
#define QNT_TIDY_PITCH 105
typedef enum { QNT_HIT_NONE = -1, QNT_HIT_CLOSE, QNT_HIT_PART, QNT_HIT_DRUMS, QNT_HIT_SHOTS, QNT_HIT_GRID } QuantHit;

// SYNTH page: part stickers in the tab row (tap: pick, hold: mute).
#define PART_TAB_X0 136
#define PART_TAB_W 58
#define PART_TAB_PITCH 60

// SYNTH page: a 2x5 grid of sound tiles, and the pad (an XY creature pad
// for CUSTOM sounds, a 16x8 patch-dot grid for BANK sounds).
#define SYN_TILE_COLS 2
#define SYN_TILE_X0 4
#define SYN_TILE_Y0 26
#define SYN_TILE_W 49
#define SYN_TILE_H 17
#define SYN_TILE_PITCH_X 52
#define SYN_TILE_PITCH_Y 19
#define SYN_TILE_ROWS 6      // a page: SOUNDS_PER_PAGE sounds + the PAGE tile; then EDIT | KIT | SHOTS | PRESET
#define SYN_EDIT_Y (SYN_TILE_Y0 + SYN_TILE_ROWS * SYN_TILE_PITCH_Y)
#define SYN_EDIT_W 26                    // EDIT, KIT, SHOTS and PRESET share the bottom row
#define SYN_KIT_X (SYN_TILE_X0 + 28)
#define SYN_KIT_W 20
#define SYN_SHOTS_X (SYN_TILE_X0 + 50)
#define SYN_SHOTS_W 31
#define SYN_PRESET_X (SYN_TILE_X0 + 83)
#define SYN_PRESET_W 18
#define SYN_PAGE_SLOT SOUNDS_PER_PAGE    // the tile after a page's sounds turns the page
typedef enum { SYN_HIT_NONE = -1, SYN_HIT_PRESETS, SYN_HIT_EDIT, SYN_HIT_KIT, SYN_HIT_SHOTS, SYN_HIT_PAGE } SynHit;
int ui_sound_pages(void);

// KIT view (in the SYNTH pad): the kit along the top (◀ name ▶), the eight
// lanes (tap: pick and hear), then the picked lane's sample (◀ name ▶, SMPL:
// the SAMPLER's take) and its TUNE and LEVEL.
#define KIT_HEAD_Y 29
#define KIT_HEAD_H 16
#define KIT_ARROW_W 20
#define KIT_PREV_X 114
#define KIT_NEXT_X 290
#define KIT_NAME_X (KIT_PREV_X + KIT_ARROW_W + 3)
#define KIT_NAME_W (KIT_NEXT_X - 3 - KIT_NAME_X)
#define KIT_LANE_X0 114
#define KIT_LANE_Y0 49
#define KIT_LANE_W 96
#define KIT_LANE_H 17
#define KIT_LANE_PITCH_X 100
#define KIT_LANE_PITCH_Y 19
#define KIT_SMP_Y 126
#define KIT_SMP_H 15
#define KIT_SNAME_X (KIT_PREV_X + KIT_ARROW_W + 3)
#define KIT_SNEXT_X 246
#define KIT_SNAME_W (KIT_SNEXT_X - 3 - KIT_SNAME_X)
#define KIT_MIC_X 270
#define KIT_MIC_W 40
#define KIT_SLIDER_Y 144
#define KIT_SLIDER_H 13
#define KIT_TUNE_X 114
#define KIT_LEVEL_X 214
#define KIT_SLIDER_W 96
typedef enum {
    KIT_HIT_NONE = -1, KIT_HIT_PREV, KIT_HIT_NEXT, KIT_HIT_NAME, KIT_HIT_SPREV, KIT_HIT_SNEXT, KIT_HIT_MIC,
    KIT_HIT_TUNE, KIT_HIT_LEVEL, KIT_HIT_LANE  // + lane
} KitHit;
int ui_hit_kit(int x, int y);
float ui_kit_slider(int x, int x0);  // 0..1 along a KIT slider

// SHOTS view (in the SYNTH pad): the eight pads (tap: pick and hear); the
// picked one's sample with START and END to drag; TUNE, LEVEL, and whether it
// cuts the others off. REC, LIB, SPLIT, NAME and WIPE along the top.
#define SHT_HEAD_Y 29
#define SHT_HEAD_H 15
#define SHT_BTN_X0 114
#define SHT_BTN_PITCH 33
#define SHT_BTN_W 30
#define SHT_PAD_X0 114
#define SHT_PAD_Y0 48
#define SHT_PAD_W 47
#define SHT_PAD_H 16
#define SHT_PAD_PITCH_X 50
#define SHT_PAD_PITCH_Y 19
#define SHT_WAVE_X 118
#define SHT_WAVE_Y 89
#define SHT_WAVE_W 190
#define SHT_WAVE_H 36
#define SHT_GRIP_H 11
#define SHT_LOW_Y 142
#define SHT_LOW_H 13
#define SHT_TUNE_X 114
#define SHT_LEVEL_X 183
#define SHT_SLIDER_W 65
#define SHT_OVER_X 252
#define SHT_OVER_W 58
typedef enum {
    SHT_HIT_NONE = -1, SHT_HIT_REC, SHT_HIT_LIB, SHT_HIT_SPLIT, SHT_HIT_NAME, SHT_HIT_WIPE, SHT_HIT_FIT, SHT_HIT_WAVE, SHT_HIT_TUNE,
    SHT_HIT_LEVEL, SHT_HIT_OVER, SHT_HIT_PAD  // + pad
} ShtHit;
int ui_hit_shots(int x, int y);
float ui_shots_pos(int x);             // position along the sample, 0..1
float ui_shots_slider(int x, int x0);  // 0..1 along TUNE or LEVEL
int ui_hit_lane(int x, int y);         // SEQ page, SHOTS view: the pad whose lane it is, or -1
// EDIT view (in place of the pad): four sub-pages and RESET in its header,
// the page's controls below.
#define ED_TAB_X0 114
#define ED_TAB_W 38
#define ED_TAB_PITCH 40
#define ED_TAB_Y 29
#define ED_TAB_H 16
#define ED_RESET_X 274
#define ED_RESET_W 38
#define ED_BODY_X 118
#define ED_BODY_Y 50
#define ED_BODY_W 190
#define ED_BODY_H 102
typedef enum { EDP_ENV, EDP_FILTER, EDP_LFO, EDP_VOICE, EDP_PAGES } EditPage;
// VOICE page rows: a chip column on the left, a slider on the right.
#define ED_ROW_Y0 52
#define ED_ROW_PITCH 20
#define ED_ROW_H 16
#define ED_CHIP_W 22
#define ED_SLIDER_X 196
#define ED_SLIDER_W 112
#define ED_PAD_H 74          // FILT / LFO: the XY pad's height; then a row at ED_LOW_Y
#define ED_LOW_Y 132
// ENV: the graph, and its three handles (attack peak, decay/sustain, release).
#define ED_ENV_X (ED_BODY_X + 4)
#define ED_ENV_Y (ED_BODY_Y + 6)
#define ED_ENV_W (ED_BODY_W - 8)
#define ED_ENV_H 66
typedef enum {
    EDH_NONE = -1,
    EDH_TAB,      // + page
    EDH_RESET = EDH_TAB + EDP_PAGES,
    EDH_BODY,     // the page's area (the page decides what)
} EditHit;
#define SYN_PAD_X 110
#define SYN_PAD_Y 26
#define SYN_PAD_W 206
#define SYN_PAD_H 132
#define SYN_DICE_X (SYN_PAD_X + SYN_PAD_W - 22)
#define SYN_DICE_Y (SYN_PAD_Y + 3)
#define SYN_DICE_W 18
#define SYN_REC_X (SYN_DICE_X - 42)
#define SYN_REC_W 38
// DRAW: shape stickers in the pad's header (sine, saw, square, triangle).
#define DRAW_CHIP_X (SYN_PAD_X + 60)
#define DRAW_CHIP_PITCH 30
#define DRAW_CHIP_W 27
#define DRAW_CHIP_Y (SYN_PAD_Y + 3)
#define DRAW_CHIP_H 13
int ui_hit_draw_shape(int x, int y);  // 0..3, or -1
// SYNTH page, SAMPLER: the sample editor in place of the creature pad.
// CHOP and LIB stickers beside REC; the take with START / END handles; DECAY
// and TONE sliders underneath.
#define SMP_TOKIT_X (SYN_PAD_X + 4)  // where the name is, when chopped
#define SMP_TOKIT_W 44
#define SMP_CHOP_X 160
#define SMP_CHOP_W 42
#define SMP_LIB_X 206
#define SMP_LIB_W 42
#define SMP_WAVE_X 118
#define SMP_WAVE_Y 71
#define SMP_WAVE_W 190
#define SMP_WAVE_H 49
#define SMP_GRIP_H 12      // handle grips under the wave
#define SMP_SLIDER_Y 138
#define SMP_SLIDER_H 15
#define SMP_SLIDER_X0 116
#define SMP_SLIDER_W 94
#define SMP_SLIDER_PITCH 100
typedef enum {
    SMP_HIT_NONE = -1,
    SMP_HIT_RADIO, SMP_HIT_FIT,
    SMP_HIT_CHOP,
    SMP_HIT_LIB,
    SMP_HIT_WAVE,      // the take (and the grips under it)
    SMP_HIT_TOKIT,     // chopped: the slices onto the drum lanes
    SMP_HIT_SLIDER,    // + macro
} SmpHit;
#define BANK_COLS 16
#define BANK_ROWS 8
#define BANK_X0 (SYN_PAD_X + 6)
#define BANK_Y0 (SYN_PAD_Y + 18)
#define BANK_CELL_W 12
#define BANK_CELL_H 13

// FX page: four effect stickers and HOLD on the left, the pad on the right.
#define FX_STICK_X 4
#define FX_STICK_W 72
#define FX_STICK_Y0 26
#define FX_STICK_H 24
#define FX_STICK_PITCH 27
#define FX_HOLD_Y 136
#define FX_HOLD_H 22
#define FX_PAD_X 82
#define FX_PAD_Y 26
#define FX_PAD_W 234
#define FX_PAD_H 132
#define FX_HIT_HOLD FX_COUNT  // ui_hit_fx_sticker() result for HOLD
// FX automation: 16 step cells along the bottom of the pad (tap one: erase it).
#define FX_AUTO_Y (FX_PAD_Y + FX_PAD_H - 11)
#define FX_AUTO_H 7
#define FX_AUTO_X0 (FX_PAD_X + 8)
#define FX_AUTO_PITCH ((FX_PAD_W - 16) / 16.0f)
// Both FX views: PLAY (the XY pad above) and PUNCH stickers in the tab row.
#define FX_MODE_X0 212
#define FX_MODE_W 50
#define FX_MODE_PITCH 54
// PUNCH: a 4x4 grid of pads, a strip of the bar's 16 steps under it, and
// its own HOLD in the tab row.
#define PUNCH_HOLD_X 148
#define PUNCH_HOLD_W 56
#define PUNCH_X0 4
#define PUNCH_Y0 25
#define PUNCH_PAD_W 75
#define PUNCH_PAD_H 27
#define PUNCH_PITCH_X 79
#define PUNCH_PITCH_Y 30
#define PUNCH_COLS 4
#define PUNCH_STRIP_X0 4
#define PUNCH_STRIP_Y 147
#define PUNCH_STRIP_H 11
#define PUNCH_STRIP_PITCH 19.5f

// TAPE page: track stickers (tap: arm, M: mute, hold: wipe) and SEQ LINK on
// the left; the scrolling 4-lane tape window (drag to scratch), transport
// and the speed strip on the right.
#define TAPE_TRK_X 4
#define TAPE_TRK_W 74
#define TAPE_TRK_Y0 26
#define TAPE_TRK_H 24
#define TAPE_TRK_PITCH 27
#define TAPE_MUTE_W 20
#define TAPE_SRC_DX 15   // what's on it, from the sticker's left
#define TAPE_SRC_W 37
#define TAPE_LINK_Y 136
#define TAPE_LINK_H 22
#define TAPE_WIN_X 82
#define TAPE_WIN_Y 26
#define TAPE_WIN_W 234
#define TAPE_WIN_H 80
#define TAPE_WIN_BARS 4.0f  // bars of tape visible in the window
// TOOLS, over the window: bounce to tape; the track's loop, a bar to a
// sample; that sample onto a part.
#define TAPE_TOOL_X 126      // the chips, right of each row's label
#define TAPE_TOOL_PITCH 37
#define TAPE_TOOL_W 34
#define TAPE_TOOL_Y 31
#define BNC_WHAT_PITCH 31    // (the bounce sheet's first row has six)
#define BNC_WHAT_W 28
#define TAPE_TOOL_ROW 24
#define TAPE_TOOL_H 19
#define BNC_MERGE_W 58       // the bounce sheet's last row
#define BNC_REPLACE_X (TAPE_TOOL_X + 61)
#define BNC_REPLACE_W 66
#define BNC_GO_X (TAPE_TOOL_X + 130)
#define BNC_GO_W 53
#define TAPE_BTN_Y 110
#define TAPE_BTN_H 22
#define TAPE_REW_X 82
#define TAPE_PLAY_X 118
#define TAPE_REC_X 154
#define TAPE_BTN_W 32
#define TAPE_TIME_X 190
#define TAPE_TIME_W 84
#define TAPE_SMP_X 278      // TOOLS
#define TAPE_SMP_W 38
#define TAPE_SPEED_Y 136
#define TAPE_SPEED_H 22

// MIX page: five channel strips (parts 1-3, drums, shots). Each: a name sticker
// (tap: play that part), a fader with its meter inside, four knobs in two
// rows (DRIVE CRUSH / TONE PAN; drag up and down), then MUTE and SOLO.
#define MIX_X0 3
#define MIX_W 60
#define MIX_PITCH 63
#define MIX_HEAD_Y 25
#define MIX_HEAD_H 17
#define MIX_FADER_DX 2      // from the strip's left edge
#define MIX_FADER_W 18
#define MIX_FADER_Y 47
#define MIX_FADER_H 90
#define MIX_KNOB_DX0 32     // knob centres, from the strip's left edge
#define MIX_KNOB_DX1 51
#define MIX_KNOB_Y0 58      // three rows: DRV CRSH / ECHO VERB / TONE PAN
#define MIX_KNOB_PITCH_Y 30
// Where each MixKnob sits: its column (0, 1) and row (0..2).
static inline int mix_knob_col(int knob) { return knob & 1; }
static inline int mix_knob_row(int knob) { return knob < 2 ? 0 : knob < 4 ? 2 : 1; }
static inline int mix_knob_at(int row, int col) { return row == 0 ? col : row == 1 ? 4 + col : 2 + col; }
// (Plain expressions, so the story build's script can use them as constants.)
#define MIX_KNOB_X(knob) (((knob) & 1) ? MIX_KNOB_DX1 : MIX_KNOB_DX0)
#define MIX_KNOB_Y(knob) (MIX_KNOB_Y0 + ((knob) < 2 ? 0 : (knob) < 4 ? 2 : 1) * MIX_KNOB_PITCH_Y)
#define MIX_KNOB_R 6.5f
#define MIX_BTN_Y 142
#define MIX_BTN_H 19
#define MIX_MUTE_DX 1
#define MIX_SOLO_DX 31
#define MIX_BTN_W 27
#define MIX_KNOB_DRAG 90.0f  // pixels of drag for the whole knob range
#define MIXDOWN_X 222        // MIXDOWN sticker, in the tab row of the MIX page
#define MIXDOWN_W 94
typedef enum {
    MIX_HIT_NONE = -1,
    MIX_HIT_HEAD,
    MIX_HIT_FADER,
    MIX_HIT_MUTE,
    MIX_HIT_SOLO,
    MIX_HIT_KNOB,  // + knob
} MixHit;

// SOUND page: SONGS button under MENU.
#define SONGS_BTN_X MENU_X
#define SONGS_BTN_Y 136
#define SONGS_BTN_W MENU_W
#define SONGS_BTN_H 22
// SONGS page: the list (with scroll stickers) and a column of buttons.
#define SONG_LIST_X 4
#define SONG_LIST_W 196
#define SONG_LIST_Y0 26
#define SONG_ROW_H 22
#define SONG_ROW_PITCH 26
#define SONG_ROWS 5
#define SONG_SCROLL_X 204
#define SONG_SCROLL_W 22
#define SONG_SCROLL_H 62
#define SONG_BTN_X 232
#define SONG_BTN_W 84
#define SONG_BTN_Y0 26
#define SONG_BTN_H 24
#define SONG_BTN_PITCH 27
typedef enum {
    SONG_HIT_NONE = -1,
    SONG_HIT_SAVE_AS,
    SONG_HIT_SAVE,
    SONG_HIT_LOAD,
    SONG_HIT_DELETE,
    SONG_HIT_NEW,
    SONG_HIT_UP,
    SONG_HIT_DOWN,
    SONG_HIT_CONFIRM,  // the "replace?" card while it is up
    SONG_HIT_ROW,      // + visible row index
} SongHit;
// HOME (the main menu): its own whole screen, no tabs and no keys.
#define HOME_BACK_W 64      // MENU, top left of the pages under it
#define HOME_BACK_H 20
#define HOME_OPT_Y0 34      // OPTIONS: a row each; the left half steps back, the right half on
#define HOME_OPT_PITCH 40
#define HOME_MIX_Y0 34      // YOUR MIXES: the list, and its scroll stickers
#define HOME_MIX_ROWS 6
#define HOME_MIX_PITCH 29
#define HOME_SCROLL_X 282
#define HOME_DEL_X 232
#define HOME_DEL_W 80
typedef enum {
    HOME_HIT_NONE = -1,
    HOME_HIT_CONTINUE,
    HOME_HIT_NEW,
    HOME_HIT_LOAD,
    HOME_HIT_MIXES,
    HOME_HIT_OPTIONS,
    HOME_HIT_SYNTHS,
    HOME_HIT_ABOUT,
    HOME_HIT_CONTROLS,
    HOME_HIT_BACK,
    HOME_HIT_UP,
    HOME_HIT_DOWN,
    HOME_HIT_DELETE,
    HOME_HIT_ONLINE,
    HOME_HIT_RELEASES,
    HOME_HIT_OLDER,
    HOME_HIT_NEWER,
    HOME_HIT_ROW,  // + the option, or the row of the list
} HomeHit;

#define SONG_CONFIRM_X 10
#define SONG_CONFIRM_Y 44
#define SONG_CONFIRM_W 184
#define SONG_CONFIRM_H 70

typedef enum {
    TAPE_HIT_NONE = -1,
    TAPE_HIT_REW,
    TAPE_HIT_PLAY,
    TAPE_HIT_REC,
    TAPE_HIT_LINK,
    TAPE_HIT_WINDOW,
    TAPE_HIT_SPEED,
    TAPE_HIT_TOOLS,
    TAPE_HIT_TRACK,  // + track index
    TAPE_HIT_MUTE = TAPE_HIT_TRACK + TAPE_TRACKS,  // + track index
} TapeHit;

typedef enum {
    SEQ_BTN_NONE = -1,
    SEQ_BTN_PLAY,
    SEQ_BTN_REC,
    SEQ_BTN_BPM_DOWN,
    SEQ_BTN_BPM_UP,
    SEQ_BTN_CLEAR,
    SEQ_BTN_DICE,
} SeqButton;

void ui_init(void);
void ui_exit(void);
#ifdef __3DS__
bool ui_mix_prepare(const AppState *app);
void ui_mix_cache_exit(void);
#endif

// Switch colour theme (wraps around). Rebuilds the patterns.
void ui_set_theme(int index);
int ui_theme_count(void);
const char *ui_theme_name(int index);

// Once per frame, before drawing: clears text, advances animation.
void ui_update(const AppState *app, const AudioStats *stats);

// Draw the top screen for one eye. eye is -1 (left) or +1 (right), already
// scaled by the 3D slider (0 = flat). Call once per eye.
void ui_draw_top(const AppState *app, const AudioStats *stats, const int16_t *scope, float eye);
void ui_draw_bottom(const AppState *app);
// The top screen without its stickers: the theme's scene, the waveform, the
// bursts, and what FX and PUNCH do to them. (The phone UI's visualiser.)
void ui_draw_scene(const AppState *app, const int16_t *scope, float eye);

// The big title, a letter `pitch` wide, centred on cx.
void ui_title(float cx, float y, float pitch, bool two_lines);

// Tell the visuals a key was struck (spawns a burst of motifs).
void ui_key_struck(int key, PlayMode mode);
// A smaller burst for a hit fired by the sequencer.
void ui_seq_struck(int key, bool drum);

// Hit tests in bottom-screen pixels. Return -1 / false when nothing is hit.
int ui_hit_slider(int x, int y);
int ui_hit_key(int x, int y);
bool ui_hit_menu(int x, int y);  // the SOUND page's MENU button
int ui_hit_sound_rows(int x, int y);  // the SOUND page's KEY / ARP rows: a SoundRowHit
int ui_hit_tab(int x, int y);  // a Page, or -1
SeqButton ui_hit_seq_button(int x, int y);
// row 0 is the synth row, rows 1..8 are drum lanes 0..7, SEQ_ROW_ACCENT accents.
// cells: how many the bar is drawn with (the synth and accent rows: always the steps)
bool ui_hit_seq_cell(const AppState *app, int x, int y, int cells, int *cell, int *row);
int ui_hit_seq_slot(int x, int y);  // 0..7, SEQ_HIT_SONG, SEQ_HIT_SWING or -1
float ui_swing_at(int x);           // swing strip position -> 0..SEQ_SWING_MAX
bool ui_hit_roll_toggle(int x, int y);
int ui_hit_roll_part(int x, int y);     // part 0..PARTS-1, or -1
int ui_hit_part_tab(int x, int y);      // SYNTH page part sticker, or -1
bool ui_hit_seq_part_chip(int x, int y);  // the grid's synth-row chip
bool ui_hit_roll_keys(int x, int y);
int ui_hit_groove(int x, int y);  // the pattern library: a GrooveHit (rows offset by index)
int ui_hit_quant(int x, int y);   // a QuantHit (the grids offset by index)
int ui_hit_arr(int x, int y);  // SONG sheet: an ArrHit
// Roll cell under (x, y): step 0..15 and row 0..ROLL_ROWS-1 counted up from
// the bottom. The clamped form always answers (for drags off the edge).
bool ui_roll_cell(int x, int y, int cells, int *cell, int *row);
void ui_roll_cell_clamped(int x, int y, int cells, int *cell, int *row);
int ui_hit_sound_tile(int x, int y, int page);  // the sound tapped on that page, or -1
int ui_hit_synth_extra(int x, int y);   // PRESETS / EDIT tiles: a SynHit
int ui_hit_edit(int x, int y);          // the EDIT view's header: an EditHit
// ENV: where the three handles are for these values (A peak, D/S, R end)...
void ui_env_handles(const float *p, float hx[3], float hy[3]);
// ...and the values a drag of handle h to (x, y) makes (writes into p[]).
void ui_env_drag(int h, int x, int y, float *p);
// FILT / LFO pad: normalised position (y is 0 at the bottom).
void ui_edit_pad_pos(int x, int y, float *nx, float *ny);
// The low row's / VOICE rows' horizontal slider value for a touch at x.
float ui_edit_slider(int x, int x0, int w);
bool ui_in_synth_pad(int x, int y);
bool ui_hit_synth_dice(int x, int y);
bool ui_hit_synth_rec(int x, int y);  // the SAMPLER's REC sticker
int ui_hit_sampler(int x, int y);       // the rest of the SAMPLER: an SmpHit
float ui_sampler_pos(int x);            // position along the take, 0..1
float ui_sampler_slider(int x, int m);  // slider m's value for a touch at x
int ui_hit_bank_cell(int x, int y);  // 0..127, or -1
int ui_hit_fx_sticker(int x, int y);  // an FxKind, FX_HIT_HOLD, or -1
bool ui_in_fx_pad(int x, int y);
int ui_hit_fx_auto(int x, int y);  // an automation step cell, or -1
int ui_hit_fx_mode(int x, int y);  // 0 PLAY, 1 PUNCH, or -1
bool ui_hit_punch_hold(int x, int y);
int ui_hit_punch_pad(int x, int y);   // a PunchKind, or -1
int ui_hit_punch_step(int x, int y);  // a cell of the step strip (0..15), or -1
bool ui_hit_songs_button(int x, int y);  // on the SOUND page
// MIX page: a MixHit (knobs offset by MixKnob), and the strip it is on.
int ui_hit_mix(int x, int y, int *strip);
bool ui_hit_mixdown(int x, int y);
int ui_hit_home(int x, int y);  // HOME, whichever view is up: a HomeHit
int ui_hit_songs(int x, int y, bool confirming);  // a SongHit (rows offset by index)
int ui_hit_tape(int x, int y);
// The open TOOLS sheet.
enum {
    TAPE_TOOL_NONE = -1,
    TAPE_TOOL_BOUNCE,  // open the bounce sheet
    TAPE_TOOL_LOOP,
    TAPE_TOOL_SLOT,    // plays with its pattern <-> with all
    TAPE_TOOL_SAMPLE,
    TAPE_TOOL_USE,     // + part
};
// ...and the BOUNCE sheet: what, onto which track, and how.
enum {
    BNC_HIT_NONE = -1,
    BNC_HIT_MERGE,
    BNC_HIT_REPLACE,
    BNC_HIT_GO,
    BNC_HIT_WHAT,  // + part 0..2, MIX_DRUMS, MIX_SHOTS, then everything
    BNC_HIT_ONTO = BNC_HIT_WHAT + MIX_STRIPS + 1,  // + track
};
int ui_hit_bounce(int x, int y);
int ui_hit_tape_tools(int x, int y);  // a TapeHit (tracks / mutes offset by index)
float ui_tape_speed_at(int x);  // speed strip position -> -2..2 (snaps to -1, 0, 1)
// The TAPE page shows REC armed and the speed knob from these.
void ui_tape_ui_state(bool armed, float speed);
// Normalised position on a pad (clamped; y is 0 at the bottom, 1 at the top).
void ui_synth_pad_pos(int x, int y, float *nx, float *ny);
void ui_fx_pad_pos(int x, int y, float *nx, float *ny);
// Slider value (0..1) for a touch at height y.
float ui_slider_value(int y);

// A PUNCH effect's creature, `s` its radius; `lit` = engaged, `t` = frames.
void ui_punch_icon(int k, float cx, float cy, float s, uint32_t col, bool lit, float t, const AppState *app);
