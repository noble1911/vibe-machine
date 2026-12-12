// mixes.h -- your mixes (MIXDOWN's WAVs): a list of them, and a player. The
// UI thread reads the file into a ring a little at a time; the audio thread
// only takes from the ring, so it never waits for the SD card. Plain stdio
// (tests/ runs it on a PC).
#pragma once

#include <stdbool.h>
#include <stdint.h>

#define MIX_NAME_MAX 40
#define MIXES_MAX 128
typedef struct {
    char name[MIX_NAME_MAX + 1];  // the file's, without ".wav"
    int secs;
} MixFile;
// The WAVs in `dir`, by name. Returns how many (up to max).
int mixes_list(const char *dir, MixFile *out, int max);

// --- UI thread -----------------------------------------------------------
bool mix_play(const char *path);  // from the start, instead of any that's playing
void mix_stop(void);
void mix_fill(void);  // every frame: reads ahead
typedef struct {
    bool playing;
    float secs, length;
} MixStatus;
MixStatus mix_status(void);

// --- audio thread ----------------------------------------------------------
void mix_play_block(int16_t *io, int frames, int rate);  // adds it
