#pragma once
#include <stdbool.h>
#include <stdint.h>
#include "sampler.h"

// One network producer, one playback consumer. The caller serializes access
// to the queue. The history is written only as audio is sent to the DSP.
#define RADIO_QUEUE (SAMPLER_RATE * 2)
typedef struct {
    int16_t queue[RADIO_QUEUE], history[SAMPLER_MAX_FRAMES];
    int read, buffered, write, heard;
    bool playing;
} RadioAudio;

void radio_push(RadioAudio *a, const int16_t *mono, int count);
void radio_render(RadioAudio *a, int16_t *stereo, int frames);
int radio_copy(const RadioAudio *a, int16_t *dst, int count);

typedef struct {
    void *context;
    bool (*cancel)(void *);
    // False means the queue is full, retry after a short sleep.
    bool (*push)(void *, const int16_t *, int);
} RadioSink;

// Stream one direct HTTP MP3 URL until cancelled or disconnected.
const char *radio_stream(const char *url, RadioSink sink);