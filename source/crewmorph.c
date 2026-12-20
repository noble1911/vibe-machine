// crewmorph.c -- see crewmorph.h.

#include "crewmorph.h"

#include <math.h>
#include <stdlib.h>

#define ROW (MORPH_LEN + 1)  // (the first sample again at the end, to slide to)
#define LEVEL (MORPH_PAGES * ROW)
#define TONES (1 << (MORPH_LEVELS - 1))

static int16_t *s_waves;

static float bump(float x, float at, float wide) {
    const float d = (x - at) / wide;
    return expf(-d * d);
}

// How much of overtone h (1: the note itself) a page has; t 0..1 along the row.
static float tone(int flavour, int h, float t) {
    const float f = (float)h;
    switch (flavour) {
        case 0: {  // VOICE: OO, OH, AH, EH, EE: a mouth's two resonances, for a note around 130 Hz
            static const float kMouth[5][2] = {{2.3f, 6.2f}, {3.6f, 7.2f}, {5.8f, 9.0f}, {4.2f, 14.5f}, {2.2f, 18.5f}};
            const float at = t * 4;
            const int i = at >= 4 ? 3 : (int)at;
            const float u = at - i;
            const float a = kMouth[i][0] + (kMouth[i + 1][0] - kMouth[i][0]) * u, b = kMouth[i][1] + (kMouth[i + 1][1] - kMouth[i][1]) * u;
            return 0.22f / f + bump(f, a, 1.3f) + 0.6f * bump(f, b, 1.9f) + 0.14f * bump(f, 23, 3.5f);
        }
        case 1: {  // GLASS: the note, and a few thin ones that climb away from it
            const float c = 2.0f + 26.0f * t * t;
            return (h == 1 ? 1.0f : 0) + 0.75f * bump(f, c, 0.75f) + 0.4f * bump(f, c * 1.5f + 1, 0.8f) * t + 0.25f * bump(f, c * 2.2f + 2, 0.9f) * t;
        }
        case 2: {  // GROWL: a saw with teeth: a comb closing up, and a snarl on its way up through it
            const float comb = 0.5f + 0.5f * cosf(f * t * 2.6f), c = 1.5f + 34.0f * t * t;
            return (0.15f + 0.85f * comb * comb) / f * (t < 0.08f && h > 8 ? t / 0.08f : 1.0f) + (0.2f + 0.35f * t) * bump(f, c, 1.5f + 3.0f * t);
        }
        default: {  // ORGAN: one drawbar after another
            static const uint8_t kBar[9] = {1, 2, 3, 4, 6, 8, 12, 16, 24};
            for (int i = 0; i < 9; i++)
                if (kBar[i] == h) {
                    const float in = t * 8 - i + 1;
                    return (in <= 0 ? 0 : in >= 1 ? 1 : in) * (i ? 0.8f : 1.0f);
                }
            return 0;
        }
    }
}

bool morph_prepare(void) {
    if (s_waves) return true;
    int16_t *all = malloc(sizeof(int16_t) * MORPH_FLAVOURS * MORPH_LEVELS * LEVEL);
    float *sine = malloc(sizeof(float) * MORPH_LEN);
    if (!all || !sine) {
        free(all);
        free(sine);
        return false;
    }
    for (int i = 0; i < MORPH_LEN; i++) sine[i] = sinf(6.2831853f * i / MORPH_LEN);
    for (int f = 0; f < MORPH_FLAVOURS; f++)
        for (int page = 0; page < MORPH_PAGES; page++) {
            float amp[TONES + 1], power = 0, sum[MORPH_LEN / 2 + 1] = {0};
            for (int h = 1; h <= TONES; h++) amp[h] = tone(f, h, page / (float)(MORPH_PAGES - 1));
            for (int level = MORPH_LEVELS - 1, h = 1; level >= 0; level--) {
                for (; h <= TONES >> level; h++) {
                    if (amp[h] < 1e-5f) continue;
                    power += amp[h] * amp[h] * 0.5f;
                    for (int i = 0; i <= MORPH_LEN / 2; i++) sum[i] += amp[h] * sine[(i * h) & (MORPH_LEN - 1)];
                }
                // Every page as loud as the rest (and as a saw), up the keys too, where it has fewer of them.
                const float g = 0.6f / sqrtf(power) * MORPH_ONE;
                int16_t *row = all + (f * MORPH_LEVELS + level) * LEVEL + page * ROW;
                for (int i = 0; i <= MORPH_LEN / 2; i++) {  // (sines: the second half is the first backwards, upside down)
                    const float y = fminf(32767, fmaxf(-32767, sum[i] * g));
                    row[i] = (int16_t)lrintf(y);
                    row[MORPH_LEN - i] = (int16_t)-row[i];
                }
            }
        }
    free(sine);
    s_waves = all;
    return true;
}

const int16_t *morph_level(int flavour, float dt) {
    if (!s_waves || flavour < 0 || flavour >= MORPH_FLAVOURS) return NULL;
    int level = 0;
    while (level < MORPH_LEVELS - 1 && (float)(TONES >> level) * dt > 0.5f) level++;
    return s_waves + (flavour * MORPH_LEVELS + level) * LEVEL;
}

float morph_at(const int16_t *level, float p, float sweep) {
    const float at = (sweep > 0 ? sweep < 1 ? sweep : 1 : 0) * (MORPH_PAGES - 1), x = p * MORPH_LEN;
    int page = (int)at, i = (int)x;
    if (page > MORPH_PAGES - 2) page = MORPH_PAGES - 2;
    if (i < 0) i = 0;
    if (i > MORPH_LEN - 1) i = MORPH_LEN - 1;
    const float u = at - page, v = x - i;
    const int16_t *a = level + page * ROW + i, *b = a + ROW;
    const float y0 = a[0] + (a[1] - a[0]) * v, y1 = b[0] + (b[1] - b[0]) * v;
    return (y0 + (y1 - y0) * u) * (1.0f / MORPH_ONE);
}
