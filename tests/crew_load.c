// Stress MY SYNTHS at the console rate. Optional raw mono 8.23 output
// for comparing two builds. Optional final argument is an autosave or
// the diagnostic build's patches-NNN.csv (which includes unsaved rolls).
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "crewplay.h"
#include "storage.h"

#ifndef RATE
#define RATE 32728
#endif
enum { N = 128, HELD = 128, TAIL = 384 };
static FILE *dump;
static int count, bad;
static long ticks[2];
static void exercise(const Crew *c) {
    static const int notes[] = {48, 55, 60, 64};
    crewplay_set(0, NULL);
    for (int b = 0; b < 3; b++) {
        int32_t silence[2 * N] = {0};
        crewplay_mix(0, silence, N, 2, RATE);
    }
    if (!crewplay_prepare(0, c)) exit(2);
    crewplay_set(0, c);
    crewplay_tempo(112);
    crewplay_pad(0, 0, 0.5f);
    crewplay_pad(0, 1, 0.5f);
    int32_t buf[2 * N], peak = 0;
    for (int section = 0; section < 2; section++) {
        for (int k = 0; k < 4; k++) {
            if (section == 0) crewplay_on(0, notes[k], 0.8f, 1);
            else crewplay_off(0, notes[k]);
        }
        clock_t start = clock();
        for (int b = 0; b < (section ? TAIL : HELD); b++) {
            if (b % 4 == 0) {
                crewplay_pad(0, 0, (b % 64) / 63.0f);
                crewplay_pad(0, 1, 1.0f - (b % 48) / 47.0f);
            }
            memset(buf, 0, sizeof(buf));
            crewplay_mix(0, buf, N, 2, RATE);
            for (int j = 0; j < N; j++) {
                if (buf[j] != buf[j + N] || buf[j] < -6000000 || buf[j] > 6000000) bad = 1;
                else if (abs(buf[j]) > peak) peak = abs(buf[j]);
            }
            if (dump && fwrite(buf, sizeof(*buf), N, dump) != N) exit(2);
        }
        ticks[section] += clock() - start;
    }
    if (!peak) fprintf(stderr, "Silent patch %d\n", count), bad = 1;
    count++;
}
static void report(const char *label) {
    printf("%s: %d patches, CPU ms held %.2f, release %.2f\n", label, count,
           1000.0 * ticks[0] / CLOCKS_PER_SEC, 1000.0 * ticks[1] / CLOCKS_PER_SEC);
    count = ticks[0] = ticks[1] = 0;
}

static int replay(FILE *f) {
    char row[2 * CREW_PACK_MAX + 32];
    if (!fgets(row, sizeof(row), f) || strncmp(row, "patch,packed_hex", 16)) return 2;
    while (fgets(row, sizeof(row), f)) {
        const char *hex = strchr(row, ',');
        if (!hex) return 2;
        ++hex;
        const size_t n = strcspn(hex, "\r\n");
        if (!n || n % 2 || n > 2 * CREW_PACK_MAX || strspn(hex, "0123456789abcdef") != n) return 2;
        uint8_t bytes[CREW_PACK_MAX];
        for (size_t k = 0; k < n / 2; k++) {
            const char pair[] = {hex[2 * k], hex[2 * k + 1], 0};
            bytes[k] = (uint8_t)strtoul(pair, NULL, 16);
        }
        Crew c;
        if (crew_unpack(&c, bytes, (int)n / 2) != (int)n / 2 || crew_empty(&c)) return 2;
        exercise(&c);
    }
    if (!count || ferror(f)) return 2;
    report("diagnostic");
    return 0;
}

int main(int argc, char **argv) {
    Crew c = {0};
    if (argc > 1 && strcmp(argv[1], "-") && !(dump = fopen(argv[1], "wb"))) return 2;
    for (int i = 0; i < crew_stock_count(); i++) {
        crew_stock(i, &c);
        exercise(&c);
    }
    report("stock");
    for (int i = 0; i < 100; i++) {
        crew_surprise(&c, 0xa535a133u * (i + 1));
        exercise(&c);
    }
    report("dice");
    const char *ext = argc > 2 ? strrchr(argv[2], '.') : NULL;
    if (ext && !strcmp(ext, ".csv")) {
        FILE *f = fopen(argv[2], "r");
        if (!f) return 2;
        const int status = replay(f);
        fclose(f);
        if (status) return status;
    } else if (argc > 2) {
        static SaveState st;
        if (!storage_load(argv[2], &st) || (unsigned)st.part >= PARTS || crew_empty(&st.crew[st.part])) return 2;
        for (int i = 0; i < 20; ++i) exercise(&st.crew[st.part]);
        report("saved");
    }
    if (dump && fclose(dump)) return 2;
    return bad;
}
