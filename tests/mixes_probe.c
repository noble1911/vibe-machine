// mixes_probe -- your mixes: listed, and played back from the file through
// the ring (mixes.c) without a gap, at their own speed, to the end.
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#include "mixes.h"
#include "wav.h"

#define BLOCK 128
static int fails;
static void check(int ok, const char *what) {
    printf("%-58s %s\n", what, ok ? "ok" : "FAIL");
    fails += !ok;
}

static void write_mix(const char *path, int rate, int secs) {  // left: a 440 Hz sine, right: silence
    WavStream w;
    wav_stream_open(&w, path, rate, 2);
    for (int i = 0; i < rate * secs; i++) {
        const int16_t f[2] = {(int16_t)(12000 * sin(6.283185307 * 440 * i / rate)), 0};
        wav_stream_write(&w, f, 1);
    }
    wav_stream_close(&w);
}

// Plays `path` through blocks at `rate`; frames until it ended.
static long play(const char *path, int rate, int *cycles, double *jump, int *right) {
    long n = 0;
    int16_t last = 0;
    *cycles = *right = 0;
    *jump = 0;
    if (!mix_play(path)) return -1;
    while (mix_status().playing && n < 60L * rate) {
        int16_t out[BLOCK * 2] = {0};
        mix_play_block(out, BLOCK, rate);
        if ((n / BLOCK) % 6 == 0) mix_fill();  // (a frame of the screen)
        for (int i = 0; i < BLOCK; i++) {
            if (last < 0 && out[2 * i] >= 0) ++*cycles;
            if (mix_status().playing && abs(out[2 * i] - last) > *jump) *jump = abs(out[2 * i] - last);
            last = out[2 * i];
            *right |= out[2 * i + 1];
        }
        n += BLOCK;
    }
    mix_fill();
    return n;
}

int main(void) {
    mkdir("build", 0777);
    mkdir("build/mixes", 0777);
    write_mix("build/mixes/NEON GECKO.wav", 32728, 5);
    write_mix("build/mixes/a phone's.wav", 48000, 3);
    FILE *f = fopen("build/mixes/broken.wav", "wb");
    fputs("RIFF, or not", f);
    fclose(f);
    f = fopen("build/mixes/.in-music", "wb");
    fclose(f);
    MixFile m[8];
    const int n = mixes_list("build/mixes", m, 8);
    check(n == 2 && !strcmp(m[0].name, "a phone's") && !strcmp(m[1].name, "NEON GECKO") && m[0].secs == 3 && m[1].secs == 5,
          "the mixes are listed, with how long they are");
    check(mixes_list("build/nowhere", m, 8) == 0, "...and none, before the first");
    int cycles, right;
    double jump;
    long len = play("build/mixes/NEON GECKO.wav", 32728, &cycles, &jump, &right);
    check(labs(len - 5 * 32728) <= 2 * BLOCK && abs(cycles - 2200) <= 2 && jump < 1100 && !right, "one plays to its end, without a gap");
    if (jump >= 1100) printf("  jump %.0f\n", jump);
    len = play("build/mixes/a phone's.wav", 32728, &cycles, &jump, &right);
    check(labs(len - 3 * 32728) <= 2 * BLOCK && abs(cycles - 1320) <= 2, "one at another rate plays at the right speed");
    mix_play("build/mixes/NEON GECKO.wav");
    mix_stop();
    int16_t out[BLOCK * 2] = {0};
    mix_play_block(out, BLOCK, 32728);
    check(!mix_status().playing && !out[2] && !out[40], "stopped is stopped");
    check(!mix_play("build/mixes/broken.wav") && !mix_play("build/mixes/none.wav"), "what isn't a WAV isn't played");
    printf(fails ? "\n%d mixes problem(s)\n" : "\nall mixes OK\n", fails);
    return fails ? 1 : 0;
}
