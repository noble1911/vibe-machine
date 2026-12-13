// shots.h -- the SHOTS track: eight pads, each a sample that plays once, from
// its START to its END: a line of a vocal, a shout, a riser. They're placed on
// the pattern like drum hits (seq.h) and have a mixer strip of their own.
//
// A little sample player of its own, not AMY: a one-shot needs no filter or
// envelope, so a voice costs about a tenth of one of AMY's. mixer.c has it
// write into the strip's bus before the strip runs, so the strip's effects,
// the sends, the meters and the tape all work on it.
//
// No 3DS code and no locks here (engine.c has the lock): tests/ builds it.
#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "sampler.h"

#define SHOT_PADS 8
#define SHOT_SECONDS 8
#define SHOT_MAX_FRAMES (SAMPLER_RATE * SHOT_SECONDS)
#define SHOT_NAME_MAX 11
#define SHOT_TUNE_MAX 12  // semitones either way

typedef struct ShotPad {
    char name[SHOT_NAME_MAX + 1];
    float start, end;  // 0..1, start < end: how much of it plays
    float level;       // 0..1
    int8_t tune;       // semitones (faster or slower, like a record)
    uint8_t over;      // plays over the other pads, rather than cutting them off
    uint8_t spare[2];
} ShotPad;

void shot_pad_default(ShotPad *p);
void shot_pad_clamp(ShotPad *p);  // sanitise (after loading)
// How long it plays for, of a sample `frames` long.
float shot_pad_secs(const ShotPad *p, int frames);

// A pad's sample, which shots.c keeps (malloc'd: it's freed when the next one
// replaces it). Swap under the lock, and free what it gives back outside it.
int16_t *shots_swap(int pad, int16_t *data, int frames);
const int16_t *shots_data(int pad, int *frames);  // NULL: nothing on it
void shots_set(int pad, const ShotPad *p);        // its settings, from the next hit on

// From the top, at `velocity`, `wait` blocks from now. What it cuts off fades
// out in a block: itself, and unless it plays `over`, every pad that doesn't.
void shots_play(int pad, float velocity, int wait);
void shots_stop(void);  // all of them (they fade)

// Audio thread: add `len` frames of them to a bus, both channels (one after
// the other), in AMY's 8.23 at the strips' headroom. False: all silent.
bool shots_mix(int32_t *bus, int len, int channels, int rate);

float shots_at(int pad);  // how far through it's playing, 0..1, or -1 (any thread: for the screen)
