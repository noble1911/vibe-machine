// crewmorph.h -- MORPH's waves (crew.h): for each flavour a row of pages, each
// a slightly different wave, and SWEEP is the place in the row. They're worked
// out once, from which overtones each page has, so playing one is only looking
// it up. No 3DS or AMY here: tests/ builds it.
#pragma once

#include <stdbool.h>
#include <stdint.h>

#define MORPH_FLAVOURS 4
#define MORPH_PAGES 16
#define MORPH_LEN 1024    // samples in a turn
#define MORPH_LEVELS 9    // 256 overtones, 128, ... 1: the highest there's room for, so high notes don't whistle

// Makes the waves, the first time (about a megabyte). Not on the audio
// thread. False: no memory, and MORPH is silent.
bool morph_prepare(void);

// The waves for a note going `dt` of a turn each sample. NULL: not made yet.
const int16_t *morph_level(int flavour, float dt);
// Into one of those: p 0..1 round the turn, sweep 0..1 (past either end: that end).
float morph_at(const int16_t *level, float p, float sweep);

#define MORPH_ONE 8192.0f  // 1.0, in them
