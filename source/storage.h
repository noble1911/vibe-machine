// storage.h -- save and restore the whole instrument state as one small
// binary file. Plain stdio: on the 3DS the path is on the SD card
// ("sdmc:/3ds/vibe-machine/state.vms"); tests/ round-trips it on the host.
#pragma once

#include "crew.h"
#include "drawwave.h"
#include "drums.h"
#include "synthedit.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "engine.h"
#include "fx.h"
#include "mixer.h"
#include "sampler.h"
#include "seq.h"
#include "shots.h"
#include "sounds.h"
#include "tape.h"

#if defined(STORAGE_DIR)  // (tests/core_probe: its own folder)
#elif defined(VM_STORY)
#define STORAGE_DIR "sdmc:/3ds/vibe-machine-story"  // the scripted demo never touches your files
#elif defined(__ANDROID__)
#define STORAGE_DIR "vibe-machine"  // in the app's own folder on the phone (the working directory: android/shim/platform.c)
#else
#define STORAGE_DIR "sdmc:/3ds/vibe-machine"
#endif
#define STORAGE_PATH STORAGE_DIR "/state.vms"

typedef struct {
    char name[17];  // the song this state belongs to ("" = unnamed)
    bool unsaved;   // the song had changes not yet saved to its folder (autosave only)
    uint8_t tape_changed;  // bit t: tape track t changed since the song was loaded/saved
    bool mic_changed;      // a part's SAMPLER take changed since then
    int theme;
    struct {
        int sound;   // -1 = not set (older files): use the part's default
        int patch;
        float macro[SOUND_MACROS];
        PartEdit pe;    // the SYNTH page's EDIT layer, A/B snapshots, MORPH
        DrawWave wave;  // the DRAW sound's wave
        SampleEdit take;  // the SAMPLER's START / END / CHOP
    } parts[PARTS];
    Crew crew[PARTS];  // each part's own synth, for MY SYNTHS (nothing in it: it never had one)
    bool has_edit;   // pe / wave were in the file (version 16); else use defaults (not saved)
    ShotPad shot[SHOT_PADS];  // the SHOTS track's pads (their samples are files beside this one)
    DrumKit kit;     // the drum kit (version 17; older songs: the TR-808)
    int part;        // part being played / edited
    uint8_t muted;   // bit n = part n muted; bit PARTS = the drums, PARTS + 1 = the shots
    MixStrip mix[MIX_STRIPS];  // the MIX page (older files: defaults)
    uint8_t solo;    // bit n = strip n soloed
    int8_t tape_source[TAPE_TRACKS];  // older builds: what a track records (-1 all, or a strip)
    // Older songs had one take for every part (mic.wav, with this edit) and a
    // SAMPLE sound with a part's own (part1..3.wav). Loading one gives every
    // part the shared edit, makes SAMPLE the SAMPLER, and says so here.
    bool takes_shared;  // (not saved)
    uint8_t takes_own;  // ...bit n: part n was on SAMPLE (not saved)
    SeqArrangement arr;      // the SONG sheet
    uint8_t tape_muted;      // bit t = tape track t muted
    int tape_bpm;                    // the tempo the tape was recorded at (0: nothing on it, or an older song)
    uint8_t tape_loop[TAPE_TRACKS];  // bars each track loops, 0 = the whole tape
    uint8_t tape_tail[TAPE_TRACKS];  // the loop its tail comes after (tape_set_tail)
    TapeLabel tape_on[TAPE_TRACKS];  // what's on it
    int quantize;                    // a SeqQuantize
    uint8_t key_root, key_scale;  // the song's key
    SeqArp arp;
    bool old_mic_macros;     // loaded from before the SAMPLER's first macro became DECAY (not saved)
    float params[PARAM_COUNT];
    int octave;
    int bpm;
    SeqPattern slots[SEQ_SLOTS];
    int slot;     // pattern being played / edited
    bool song;
    float swing;
    float fx_x[FX_COUNT], fx_y[FX_COUNT];
} SaveState;

bool storage_save(const char *path, const SaveState *st);
// Returns false (and leaves *st untouched) if the file is missing, from a
// different version, or damaged.
bool storage_load(const char *path, SaveState *st);
// Current, canonical save only. Never follow .bak or .new for network data.
bool storage_load_shared(const char *path, SaveState *st);
// data must have room for a maximum-sized VIBE file.
bool storage_export_shared(const char *path, const char *name, unsigned char *data, size_t n);

// Small files written so that losing power never loses them: the new
// contents go to <path>.new, the old file becomes <path>.bak, and the new
// one takes its place (the SD card's rename won't replace a file). Some
// complete copy is always on the card; storage_read_newest() loads the
// first of path, .new, .bak that `load` accepts (checksummed formats only).
#define STORAGE_PATH_MAX 192
bool storage_write_file(const char *path, const void *data, size_t n);
bool storage_read_newest(const char *path, bool (*load)(const char *path, void *out), void *out);
bool storage_exists(const char *path);  // any of the three
void storage_remove(const char *path);  // all three
