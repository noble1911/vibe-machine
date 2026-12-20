// sounds.h -- the instruments you can pick on the SYNTH page.
//
// Two kinds:
//  * BANK   -- a range of AMY's built-in patches (Juno-6, DX7). The SYNTH
//              page shows them as a grid of patch dots.
//  * CUSTOM -- Vibe Machine's own voices, each an AMY patch string with two
//              "macro" controls driven by the XY creature pad.
// Pure data + string formatting: no 3DS dependencies, so the host probe
// (tests/) can load and check every sound.
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define SOUND_MACROS 2

typedef enum { SOUND_BANK, SOUND_CUSTOM } SoundKind;

typedef struct {
    const char *name;   // short, shouty: "PLUCK"
    const char *tag;    // four letters max, for the tiny SYNTH tiles
    const char *blurb;  // one line for the top screen
    uint8_t motif;      // MotifKind used as the sound's mascot
    SoundKind kind;
    int bank_first;     // BANK: first AMY patch number
    int bank_count;     // BANK: how many patches
    int voices;         // polyphony
    float level;        // AMY synth_level trim so every sound sits at a similar loudness
    const char *patch;  // CUSTOM: AMY patch string (wire commands, Z-separated)
    const char *macro_name[SOUND_MACROS];
    float macro_default[SOUND_MACROS];  // 0..1
} Sound;

int sound_count(void);  // (the 3DS leaves the last one, MY SYNTHS, out: what it costs there isn't known yet)
const Sound *sound_get(int index);

// Wire command that sets macro m of sound `index`, playing on AMY synth
// `synth`, to t (0..1). Returns false if the sound has no such macro.
bool sound_macro_wire(int index, int m, float t, int synth, char *out, size_t len);

// Index of the SAMPLER: each part plays its own take (sampler_preset()).
#define SOUND_SAMPLER 9  // (for files, which don't link the sounds themselves)
int sound_sampler_index(void);
// It used to be two sounds: MIC, with one take for the whole song, at the
// SAMPLER's place, and SAMPLE, a part's own, here. Files from then still say
// so (storage.c, presets.c), so the next new sound can't have this number.
#define SOUND_OLD_SAMPLE 20
// MY SYNTHS: each part plays its own crew of creatures (crew.h), which
// crewplay.c does, not AMY. It's number 20 here and 21 in the files.
#define SOUND_CREW 20
#define SOUND_CREW_FILE 21
int sound_crew_index(void);
static inline int sound_to_file(int sound) { return sound == SOUND_CREW ? SOUND_CREW_FILE : sound; }
static inline int sound_from_file(int n) { return n == SOUND_CREW_FILE ? SOUND_CREW : n == SOUND_OLD_SAMPLE ? SOUND_SAMPLER : n; }
// The SYNTH page shows the sounds in pages of SOUNDS_PER_PAGE tiles.
#define SOUNDS_PER_PAGE 11

// --- DRAW and EDIT --------------------------------------------------------
#include "synthedit.h"

// The DRAW sound plays one drawn cycle, looped: memory PCM preset
// DRAW_PRESET + part (each part draws its own).
#define DRAW_PRESET 220
int sound_draw_index(void);

// Where the EDIT page's controls start for a sound: its own envelope,
// filter and so on, as designed.
void sound_edit_defaults(int index, float out[ED_PARAMS]);

// Single pitch oscillator patches can slide without restarting their envelopes.
// AMY tracks the original MIDI key until the last target is released.
typedef struct {
    bool enabled, held;
    int original, target;
} SoundLegato;
bool sound_legato_enabled(int sound, const SynthEdit *edit);
typedef enum { LEGATO_NORMAL, LEGATO_PITCH, LEGATO_SKIP } LegatoAction;
LegatoAction sound_legato_event(SoundLegato *state, int *note, bool on);

// The edit's structure: what needs the patch reloaded to change (voice
// count, the extra LFO oscillator, unison). Two edits with the same key can
// be swapped live.
uint32_t sound_edit_key(int index, const SynthEdit *e);
// Voices a part gets: MONO is one; UNISON divides the sound's voices so the
// oscillator count (the CPU cost) never goes up.
int sound_edit_voices(int index, const SynthEdit *e);
// The patch string with the edit's structure folded in (voice-relative).
void sound_edit_patch(int index, const SynthEdit *e, char *out, size_t len);
// The edit's live commands for AMY synth `synth`: up to `max` wire messages
// of `width` chars each, written row by row into `out`. Returns the count.
int sound_edit_wire(int index, const SynthEdit *e, int synth, char *out, int width, int max);
// DX7's BRIGHT: the factor its modulators' levels are scaled by (1 = as
// designed). engine.c applies it: that needs the patch's own levels.
float sound_edit_bright(int index, const SynthEdit *e);
int sound_dx7_index(void);
// UNISON on a sound: 0 it can't (FM, KS, samples), 1 it can, 2 it's built in
// (SUPERSAW: DETUNE spreads its own five saws).
int sound_unison_kind(int index);
