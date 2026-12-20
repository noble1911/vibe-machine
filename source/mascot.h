// Eye timing shared by the 3DS and phone. No per-tile animation state.
#pragma once
#include <stdbool.h>
#include <math.h>

// Stable across redraws and independent of the song's random generator.
static unsigned mascot_hash(unsigned n) {
    n ^= n >> 16;
    n *= 0x7feb352du;
    n ^= n >> 15;
    return n;
}

static inline bool mascot_blink(unsigned tick, int seed) {
    const unsigned t = tick + (unsigned)seed * 37u;
    const unsigned h = mascot_hash(t / 200 + (unsigned)seed * 219u);
    const int age = (int)(t % 200) - (int)(h % 108) - 34;
    return (age >= 0 && age < 5) || ((h & 7) == 1 && age >= 12 && age < 16);
}

static inline void mascot_look(unsigned tick, int seed, float *lx, float *ly) {
    const unsigned t = tick + (unsigned)seed * 17u;
    const unsigned index = t / 82 + (unsigned)seed * 311u;
    const unsigned a = mascot_hash(index - 1), b = mascot_hash(index);
    float u = fminf(1, (t % 82) / 6.0f);
    u *= u * (3 - 2 * u);
    *lx = ((1 - u) * (a & 255) + u * (b & 255) - 127.5f) / 164;
    *ly = ((1 - u) * ((a >> 8) & 255) + u * ((b >> 8) & 255) - 127.5f) / 266;
}
