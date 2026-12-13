// shots_probe -- the SHOTS track's player (shots.c) on its own: it plays from
// START to END at its pitch, cuts off what it should, and never clicks.
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "shots.h"

#define RATE 32728
#define LEN 128

static int s_fail;
#define CHECK(ok, ...) do { const bool o_ = (ok); printf("%-4s ", o_ ? "ok" : "FAIL"); printf(__VA_ARGS__); printf("\n"); s_fail += !o_; } while (0)

static int32_t s_out[RATE * 10];

static int play_blocks(int blocks) {  // returns how many frames until it was silent for good; right must equal left
    int last = 0;
    for (int b = 0; b < blocks; b++) {
        int32_t bus[2 * LEN];
        memset(bus, 0, sizeof(bus));
        shots_mix(bus, LEN, 2, RATE);
        if (memcmp(bus, bus + LEN, sizeof(int32_t) * LEN)) s_fail++, printf("FAIL the channels differ\n");
        memcpy(s_out + b * LEN, bus, sizeof(int32_t) * LEN);
        for (int i = 0; i < LEN; i++)
            if (bus[i]) last = b * LEN + i + 1;
    }
    return last;
}
static int32_t jump(int n) {  // the biggest step between two samples
    int32_t m = 0;
    for (int i = 1; i < n; i++) m = abs(s_out[i] - s_out[i - 1]) > m ? abs(s_out[i] - s_out[i - 1]) : m;
    return m;
}
static double pitch(int from, int n) {  // by its zero crossings
    int c = 0;
    for (int i = from + 1; i < from + n; i++) c += (s_out[i] >= 0) != (s_out[i - 1] >= 0);
    return c * 0.5 * RATE / n;
}
static void load(int pad, float secs, float hz, float amp) {
    const int n = (int)(secs * SAMPLER_RATE);
    int16_t *d = malloc((size_t)n * 2);
    for (int i = 0; i < n; i++) d[i] = (int16_t)(amp * 32767 * cosf(i * 6.28318f * hz / SAMPLER_RATE));  // (a cosine: it starts and ends loud)
    free(shots_swap(pad, d, n));
}

int main(void) {
    ShotPad p;
    shot_pad_default(&p);
    for (int k = 0; k < SHOT_PADS; k++) shots_set(k, &p);
    shots_play(0, 1, 0);
    CHECK(play_blocks(4) == 0 && shots_at(0) < 0, "an empty pad plays nothing");

    load(0, 1.0f, 200, 0.9f);
    shots_play(0, 1, 1);
    int n = play_blocks(RATE * 2 / LEN);
    CHECK(abs(n - LEN - RATE) < 40, "a second of sample is a second long, a block from now (%d frames)", n);
    CHECK(fabs(pitch(4000, 20000) - 200) < 1, "...at its pitch (%.1f Hz)", pitch(4000, 20000));
    const int32_t smooth = jump(n + 10);
    CHECK(s_out[LEN] == 0 && smooth < (1 << 23) * 0.64f * 0.9f * 0.06f, "...and neither end clicks (biggest step %.4f)", smooth / 8388608.0);

    p.tune = 12;
    p.start = 0.25f, p.end = 0.75f;
    shots_set(0, &p);
    shots_play(0, 1, 0);
    play_blocks(8);
    CHECK(fabsf(shots_at(0) - 8 * LEN / (RATE * 0.25f)) < 0.01f, "where it is, for the screen (%.2f)", shots_at(0));
    n = play_blocks(RATE / LEN) + 8 * LEN;
    CHECK(abs(n - RATE / 4) < 40 && shots_at(0) < 0, "the middle half, an octave up: a quarter of a second (%d)", n);
    CHECK(fabsf(shot_pad_secs(&p, SAMPLER_RATE) - 0.25f) < 0.001f, "...as it says");

    shot_pad_default(&p);
    for (int k = 0; k < SHOT_PADS; k++) {
        load(k, 3.0f, 100 + 50 * k, 0.5f);
        p.over = k >= 4;
        shots_set(k, &p);
    }
    shots_play(0, 1, 0), play_blocks(20);
    shots_play(1, 1, 0), play_blocks(2);
    CHECK(shots_at(0) < 0 && shots_at(1) >= 0, "the next pad cuts it off");
    shots_play(4, 1, 0), shots_play(5, 1, 0), play_blocks(2);
    CHECK(shots_at(1) >= 0 && shots_at(4) >= 0 && shots_at(5) >= 0, "...unless it plays over the others");
    const float before = shots_at(4);
    play_blocks(10);
    shots_play(4, 1, 0), play_blocks(3);
    CHECK(shots_at(4) < before + 0.01f && shots_at(5) > before, "the same pad again starts again");
    shots_stop(), play_blocks(1);
    CHECK(play_blocks(4) == 0, "stop: silence");

    for (int k = 0; k < SHOT_PADS; k++) p.over = 1, shots_set(k, &p);
    for (int r = 0; r < 40; r++) shots_play(r % SHOT_PADS, 1, 1);  // (far more than there are voices)
    play_blocks(3);
    int on = 0;
    for (int k = 0; k < SHOT_PADS; k++) on += shots_at(k) >= 0;
    CHECK(on == SHOT_PADS, "all eight at once (%d)", on);
    free(shots_swap(3, NULL, 0));
    play_blocks(2);
    CHECK(shots_at(3) < 0 && shots_at(2) >= 0 && !shots_data(3, &n) && n == 0, "taking one's sample away stops just that one");
    shots_stop(), play_blocks(2);

    // The edges: one frame, two; START and END almost together.
    for (int frames = 1; frames < 4; frames++) {
        int16_t *d = calloc((size_t)frames, 2);
        free(shots_swap(0, d, frames));
        shots_play(0, 1, 0), play_blocks(2);
        CHECK(shots_at(0) < 0, "a %d-frame sample is over at once", frames);
    }
    p.start = NAN, p.end = 4, p.level = -1, p.tune = 99, p.over = 7;
    memset(p.name, 'x', sizeof(p.name));
    shot_pad_clamp(&p);
    CHECK(p.start == 0 && p.end == 1 && p.level == 0.8f && p.tune == 0 && p.over == 1 && strlen(p.name) == SHOT_NAME_MAX, "nonsense from a file is put right");

    printf(s_fail ? "\n%d FAILED\n" : "\nall shots checks OK\n", s_fail);
    return s_fail != 0;
}
