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

// All detuned copies use the same two pages. Locate them once when the
// sweep is steady, and keep interpolation in the oscillator's inner loop.
typedef struct {
    const int16_t *a;
    float blend;
} MorphPair;
static inline MorphPair morph_pair(const int16_t *level, float sweep) {
    const float at = (sweep > 0 ? sweep < 1 ? sweep : 1 : 0) * (MORPH_PAGES - 1);
    int page = (int)at;
    if (page > MORPH_PAGES - 2) page = MORPH_PAGES - 2;
    return (MorphPair){level + page * (MORPH_LEN + 1), at - page};
}
static inline float morph_sample(MorphPair pair, float p) {
    const float x = p * MORPH_LEN;
    int i = (int)x;
    if (i < 0) i = 0;
    if (i > MORPH_LEN - 1) i = MORPH_LEN - 1;
    const float v = x - i;
    const int16_t *a = pair.a + i, *b = a + MORPH_LEN + 1;
    const float y0 = a[0] + (a[1] - a[0]) * v, y1 = b[0] + (b[1] - b[0]) * v;
    return (y0 + (y1 - y0) * pair.blend) * (1.0f / MORPH_ONE);
}
