// Host test: gcc -O2 -DRADIO_TEST -Isource tests/radio_probe.c source/radio_stream.c -lm -o tests/build/radio_probe
#include "radio_stream.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static RadioAudio a;
static int16_t clip[SAMPLER_MAX_FRAMES], out[1024];
static int received;

static bool stop(void *ctx) { return received >= SAMPLER_MAX_FRAMES + SAMPLER_RATE; }
static bool push(void *ctx, const int16_t *samples, int n) {
    radio_push(&a, samples, n);
    received += n;
    while (a.buffered > 256 && (a.playing || a.buffered >= SAMPLER_RATE / 2))
        radio_render(&a, out, 512);
    return true;
}

int main(int argc, char **argv) {
    for (int i = 0; i < SAMPLER_RATE + 1; i++) clip[i] = i;
    radio_push(&a, clip, SAMPLER_RATE+1);
    for (int i = 0; i < 375; i++) radio_render_rate(&a, out, 128, 48000);
    assert(a.heard == SAMPLER_RATE && a.buffered == 1 && a.phase == 0);
    assert(!memcmp(a.history, clip, SAMPLER_RATE * sizeof(*clip)));
    memset(&a, 0, sizeof(a));
    // Invalid station entries must fail before trying to use the network.
    RadioSink sink = {NULL, stop, push};
    assert(!strcmp(radio_stream("https://example.com/live", sink), "HTTP MP3 only"));
    assert(!strcmp(radio_stream("http://example.com", sink), "Invalid address"));
    assert(!strcmp(radio_stream("http://example.com/live\r\n", sink), "HTTP MP3 only"));
    assert(radio_copy(&a, clip, SAMPLER_MAX_FRAMES) == 0);
    int16_t buf[256];
    for (int k = 0; k < 2 * SAMPLER_MAX_FRAMES / 256 + 8; k++) {
        for (int i = 0; i < 256; i++) buf[i] = (int16_t)(k * 256 + i);
        push(NULL, buf, 256);
        assert(a.heard <= SAMPLER_MAX_FRAMES);
        if (k == 3) {  // Below the startup threshold, GRAB is still empty.
            radio_render(&a, out, 512);
            assert(!a.playing && !a.heard && a.buffered == 1024);
        }
        if (k == 33) {  // Just started, a short take only contains audio already played.
            int n = radio_copy(&a, clip, SAMPLER_MAX_FRAMES);
            assert(n > 0 && n < SAMPLER_RATE && n == received - a.buffered);
            assert(clip[0] == 0 && clip[n - 1] == n - 1);
        }
    }
    assert(a.heard == 8 * SAMPLER_RATE);
    for (int sec = 1; sec <= 8; sec *= 2) {
        int n = radio_copy(&a, clip, sec * SAMPLER_RATE);
        assert(n == sec * SAMPLER_RATE);
        for (int i = 0; i < n; ++i) assert(clip[i] == (int16_t)(received - a.buffered - n + i));
    }
    radio_render(&a, out, 512);
    assert(!a.playing && !out[0] && !out[1023]);
    int last = radio_copy(&a, clip, SAMPLER_RATE);
    assert(last == SAMPLER_RATE && clip[last - 1] == (int16_t)(received - a.buffered - 1));
    puts("URLs, startup, short grabs, wraparound and starvation OK");
    for (int i = 1; i < argc; ++i) {
        memset(&a, 0, sizeof(a));
        received = 0;
        const char *msg = radio_stream(argv[i], (RadioSink){NULL, stop, push});
        int n = radio_copy(&a, clip, SAMPLER_MAX_FRAMES);
        int peak = 0;
        for (int j = 0; j < n; j++) if (abs(clip[j]) > peak) peak = abs(clip[j]);
        printf("%s: %s, %d frames, peak %d\n", argv[i], msg, n, peak);
        if (n != SAMPLER_MAX_FRAMES || peak == 0) return 1;
    }
    return 0;
}