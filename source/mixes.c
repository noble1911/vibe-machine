// mixes.c -- see mixes.h.

#include "mixes.h"

#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#define RING (1 << 16)  // frames: over a second, so a slow card doesn't show
#define CHUNK 4096      // frames read at once

typedef struct {
    FILE *f;
    int rate, channels;
    uint32_t frames;
} Wav;

static uint32_t le32(const uint8_t *p) { return p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }

// Up to the first sample. (A 16-bit PCM file; false: it isn't.)
static bool wav_open(Wav *w, const char *path) {
    memset(w, 0, sizeof(*w));
    w->f = fopen(path, "rb");
    if (!w->f) return false;
    uint8_t h[16];
    if (fread(h, 1, 12, w->f) == 12 && !memcmp(h, "RIFF", 4) && !memcmp(h + 8, "WAVE", 4))
        while (fread(h, 1, 8, w->f) == 8) {
            const uint32_t len = le32(h + 4);
            if (!memcmp(h, "data", 4)) {
                if (!w->channels) break;
                w->frames = len / (2u * (uint32_t)w->channels);
                return true;
            }
            uint32_t skip = len + (len & 1);
            if (!memcmp(h, "fmt ", 4)) {
                if (len < 16 || fread(h, 1, 16, w->f) != 16) break;
                w->channels = h[2];
                w->rate = (int)le32(h + 4);
                if (h[0] != 1 || h[14] != 16 || w->channels < 1 || w->channels > 2 || w->rate < 4000) break;
                skip -= 16;
            }
            if (fseek(w->f, (long)skip, SEEK_CUR)) break;
        }
    fclose(w->f);
    w->f = NULL;
    return false;
}

static int by_name(const void *a, const void *b) { return strcasecmp(((const MixFile *)a)->name, ((const MixFile *)b)->name); }

int mixes_list(const char *dir, MixFile *out, int max) {
    DIR *d = opendir(dir);
    if (!d) return 0;
    int n = 0;
    struct dirent *e;
    while (n < max && (e = readdir(d)) != NULL) {
        const size_t len = strlen(e->d_name);
        if (e->d_name[0] == '.' || len < 5 || len - 4 > MIX_NAME_MAX || strcasecmp(e->d_name + len - 4, ".wav")) continue;
        char path[320];
        snprintf(path, sizeof(path), "%.60s/%s", dir, e->d_name);
        Wav w;
        if (!wav_open(&w, path)) continue;
        fclose(w.f);
        memcpy(out[n].name, e->d_name, len - 4);
        out[n].name[len - 4] = 0;
        out[n++].secs = (int)(w.frames / (uint32_t)w.rate);
    }
    closedir(d);
    qsort(out, (size_t)n, sizeof(*out), by_name);
    return n;
}

// ------------------------------------------------------------ the player ----

static Wav s_wav;         // UI thread
static uint32_t s_to_read;
static int16_t *s_ring;   // stereo
static uint32_t s_w, s_r;  // frames written, and read, ever
static bool s_on;         // the audio thread may take from the ring
static bool s_busy;       // ...and is doing
static bool s_all;        // the file is all in the ring
static double s_at;       // audio thread: between frames, when the rates differ
static int s_rate;
static uint32_t s_played;

void mix_stop(void) {
    __atomic_store_n(&s_on, false, __ATOMIC_SEQ_CST);
    while (__atomic_load_n(&s_busy, __ATOMIC_SEQ_CST)) {}  // (a block's copying at most)
    if (s_wav.f) fclose(s_wav.f);
    s_wav.f = NULL;
    free(s_ring);
    s_ring = NULL;
}

void mix_fill(void) {
    if (!s_wav.f || !s_ring) return;
    static int16_t buf[CHUNK * 2];
    while (s_to_read > 0 && RING - (s_w - __atomic_load_n(&s_r, __ATOMIC_ACQUIRE)) >= CHUNK) {
        const uint32_t want = s_to_read < CHUNK ? s_to_read : CHUNK;
        const uint32_t n = (uint32_t)fread(buf, 2u * (size_t)s_wav.channels, want, s_wav.f);
        for (uint32_t i = 0; i < n; i++) {
            int16_t *to = &s_ring[((s_w + i) % RING) * 2];
            to[0] = s_wav.channels == 2 ? buf[2 * i] : buf[i];
            to[1] = s_wav.channels == 2 ? buf[2 * i + 1] : buf[i];
        }
        __atomic_store_n(&s_w, s_w + n, __ATOMIC_RELEASE);
        s_to_read = n < want ? 0 : s_to_read - n;  // (cut short: that's all there is)
    }
    if (!s_to_read) __atomic_store_n(&s_all, true, __ATOMIC_RELEASE);
    if (s_all && !__atomic_load_n(&s_on, __ATOMIC_ACQUIRE)) mix_stop();  // it's been played
}

bool mix_play(const char *path) {
    mix_stop();
    if (!wav_open(&s_wav, path)) return false;
    s_ring = malloc(RING * 2 * sizeof(int16_t));
    if (!s_ring) {
        mix_stop();
        return false;
    }
    s_to_read = s_wav.frames;
    s_w = s_r = s_played = 0;
    s_at = 0.0;
    s_rate = s_wav.rate;
    s_all = false;
    mix_fill();
    __atomic_store_n(&s_on, true, __ATOMIC_SEQ_CST);
    return true;
}

MixStatus mix_status(void) {
    MixStatus st = {__atomic_load_n(&s_on, __ATOMIC_ACQUIRE), 0, 0};
    if (st.playing && s_wav.rate) {
        st.secs = (float)__atomic_load_n(&s_played, __ATOMIC_RELAXED) / s_wav.rate;
        st.length = (float)s_wav.frames / s_wav.rate;
    }
    return st;
}

void mix_play_block(int16_t *io, int frames, int rate) {
    __atomic_store_n(&s_busy, true, __ATOMIC_SEQ_CST);
    if (__atomic_load_n(&s_on, __ATOMIC_SEQ_CST)) {
        const bool all = __atomic_load_n(&s_all, __ATOMIC_ACQUIRE);  // (before how much: then it's really the end)
        const uint32_t have = __atomic_load_n(&s_w, __ATOMIC_ACQUIRE) - s_r;
        const double step = (double)s_rate / rate;
        uint32_t used = 0;
        bool dry = false;
        for (int i = 0; i < frames; i++) {
            if (used + 1 >= have) {  // (it needs the next frame too)
                dry = true;
                break;
            }
            const int16_t *a = &s_ring[((s_r + used) % RING) * 2], *b = &s_ring[((s_r + used + 1) % RING) * 2];
            for (int ch = 0; ch < 2; ch++) {
                const int v = io[2 * i + ch] + (int)(a[ch] + (b[ch] - a[ch]) * s_at);
                io[2 * i + ch] = (int16_t)(v > 32767 ? 32767 : v < -32768 ? -32768 : v);
            }
            s_at += step;
            const uint32_t whole = (uint32_t)s_at;
            used += whole;
            s_at -= whole;
        }
        if (used > have) used = have;
        __atomic_store_n(&s_r, s_r + used, __ATOMIC_RELEASE);
        __atomic_store_n(&s_played, s_played + used, __ATOMIC_RELAXED);
        if (dry && all) __atomic_store_n(&s_on, false, __ATOMIC_SEQ_CST);
    }
    __atomic_store_n(&s_busy, false, __ATOMIC_SEQ_CST);
}
