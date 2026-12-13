// shots.c -- see shots.h.

#include "shots.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#define VOICES (SHOT_PADS + 4)  // one a pad, and a few fading out
#define POS_BITS 14             // positions in the sample: 18.14
#define FADE 64                 // frames: in at START, out at END, so neither clicks
#define BUS_GAIN 0.2f           // the strips' headroom (mixer.h's MIX_HEADROOM)...
#define SHOT_LOUD 3.2f          // ...and how loud a pad is next to the drums

typedef struct {
    const int16_t *data;  // NULL: free
    uint32_t pos, end;
    uint32_t first;
    float tune;           // playing speed
    int32_t gain;         // 16.16, int16 -> 8.23 is << 8
    int age;              // frames played
    int wait;
    bool over, cut;       // cut: gone after this block
    uint8_t pad;
} Voice;

static struct {
    ShotPad set;
    int16_t *data;
    int frames;
} s_pad[SHOT_PADS];
static Voice s_voice[VOICES];
static volatile float s_at[SHOT_PADS];
static bool s_at_ready;

void shot_pad_default(ShotPad *p) {
    memset(p, 0, sizeof(*p));  // (padding too: states are compared with memcmp)
    p->end = 1.0f;
    p->level = 0.8f;
}

void shot_pad_clamp(ShotPad *p) {
    ShotPad d;
    shot_pad_default(&d);
    if (!(p->start >= 0.0f && p->end <= 1.0f && p->end - p->start >= 0.001f)) p->start = d.start, p->end = d.end;  // NaN fails too
    if (!(p->level >= 0.0f && p->level <= 1.0f)) p->level = d.level;
    if (p->tune < -SHOT_TUNE_MAX || p->tune > SHOT_TUNE_MAX) p->tune = 0;
    p->over = p->over != 0;
    memset(p->spare, 0, sizeof(p->spare));
    int n = 0;
    while (n < SHOT_NAME_MAX && p->name[n] >= ' ' && p->name[n] <= '~') n++;
    memset(p->name + n, 0, sizeof(p->name) - (size_t)n);
}

static float speed_of(const ShotPad *p) { return exp2f(p->tune / 12.0f); }

float shot_pad_secs(const ShotPad *p, int frames) { return frames * (p->end - p->start) / SAMPLER_RATE / speed_of(p); }

int16_t *shots_swap(int pad, int16_t *data, int frames) {
    if (pad < 0 || pad >= SHOT_PADS) return data;
    int16_t *was = s_pad[pad].data;
    for (int v = 0; v < VOICES; v++)  // nothing may go on reading it
        if (s_voice[v].data && s_voice[v].pad == pad) s_voice[v].data = NULL;
    s_at[pad] = -1.0f;
    s_pad[pad].data = frames > 0 ? data : NULL;
    s_pad[pad].frames = data ? frames : 0;
    return was;
}

const int16_t *shots_data(int pad, int *frames) {
    const bool ok = pad >= 0 && pad < SHOT_PADS;
    if (frames) *frames = ok ? s_pad[pad].frames : 0;
    return ok ? s_pad[pad].data : NULL;
}

void shots_set(int pad, const ShotPad *p) {
    if (pad < 0 || pad >= SHOT_PADS) return;
    s_pad[pad].set = *p;
    shot_pad_clamp(&s_pad[pad].set);
}

void shots_stop(void) {
    for (int v = 0; v < VOICES; v++) s_voice[v].cut = true;
}

void shots_play(int pad, float velocity, int wait) {
    if (pad < 0 || pad >= SHOT_PADS || !s_pad[pad].data) return;
    const ShotPad *p = &s_pad[pad].set;
    const int frames = s_pad[pad].frames;
    Voice *to = NULL;
    for (int i = 0; i < VOICES; i++) {
        Voice *v = &s_voice[i];
        if (!v->data) {
            if (!to) to = v;
            continue;
        }
        if (v->pad == pad || (!v->over && !p->over)) {
            if (v->wait) v->data = NULL;  // (it hadn't begun)
            else v->cut = true;
            if (!v->data && !to) to = v;
        }
    }
    for (int i = 0; i < VOICES && !to; i++)  // full: one that's on its way out
        if (s_voice[i].cut) to = &s_voice[i];
    if (!to) return;
    const uint32_t first = (uint32_t)(p->start * (frames - 1)), last = (uint32_t)(p->end * (frames - 1));  // (a frame short: it reads one ahead)
    if (last <= first) return;
    *to = (Voice){.data = s_pad[pad].data, .pos = first << POS_BITS, .end = last << POS_BITS, .first = first << POS_BITS, .tune = speed_of(p),
                  .gain = (int32_t)(65536.0f * BUS_GAIN * SHOT_LOUD * p->level * p->level / 0.64f * velocity), .wait = wait, .over = p->over, .pad = (uint8_t)pad};
}

// One voice's block. `o` per channel: the same in both (the strip pans).
static void mix_voice(Voice *v, int32_t *bus, int len, int channels, int rate) {
    const int16_t *d = v->data;
    const uint32_t step = (uint32_t)(v->tune * SAMPLER_RATE * (1 << POS_BITS) / rate + 0.5f);
    uint32_t pos = v->pos;
    const int32_t g = v->gain;
    int32_t *const l = bus, *const r = channels > 1 ? bus + len : NULL;
    int n = len;
    const uint32_t left = (v->end - pos) / step;  // frames to go
    if ((uint32_t)n > left) n = (int)left;
    const bool plain = !v->cut && v->age >= FADE && left >= (uint32_t)(len + FADE);
    for (int i = 0; i < n; i++) {
        const int16_t *p = d + (pos >> POS_BITS);
        const int32_t f = (int32_t)(pos & ((1u << POS_BITS) - 1));
        int32_t x = p[0] + (((p[1] - p[0]) * f) >> POS_BITS);
        if (!plain) {
            int32_t e = FADE;
            if (v->age + i < e) e = v->age + i;
            if (left - (uint32_t)i < (uint32_t)e) e = (int32_t)(left - (uint32_t)i);
            x = x * e / FADE;
            if (v->cut) x = x * (len - i) / len;
        }
        const int32_t y = (int32_t)(((int64_t)x * g) >> 8);
        l[i] += y;
        if (r) r[i] += y;
        pos += step;
    }
    v->pos = pos;
    v->age += n;
    if (v->cut || n < len) v->data = NULL;
}

bool shots_mix(int32_t *bus, int len, int channels, int rate) {
    bool any = false;
    float at[SHOT_PADS];
    for (int k = 0; k < SHOT_PADS; k++) at[k] = -1.0f;
    for (int i = 0; i < VOICES; i++) {
        Voice *v = &s_voice[i];
        if (!v->data) continue;
        if (v->wait > 0) {
            v->wait--;
            continue;
        }
        any = true;
        mix_voice(v, bus, len, channels, rate);
        if (v->data) at[v->pad] = (float)(v->pos - v->first) / (float)(v->end - v->first);
    }
    for (int k = 0; k < SHOT_PADS; k++) s_at[k] = at[k];
    s_at_ready = true;
    return any;
}

float shots_at(int pad) { return s_at_ready && pad >= 0 && pad < SHOT_PADS ? s_at[pad] : -1.0f; }
