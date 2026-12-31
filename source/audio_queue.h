// One observation per ndsp callback. The DSP callback owns ready and is
// the only writer of gaps. Readers never need to lock the audio thread.
#pragma once
#include <3ds.h>

typedef struct {
    bool ready;
    uint32_t gaps;
} AudioQueueMeter;

static inline void audio_queue_sample(AudioQueueMeter *meter, const ndspWaveBuf *bufs, int count) {
    // Read all statuses before doing any work that could span a DSP frame.
    for (int i = 0; i < count; ++i) {
        const u8 status = bufs[i].status;
        if (status == NDSP_WBUF_PLAYING || status == NDSP_WBUF_QUEUED) {
            meter->ready = true;
            return;
        }
    }
    // Startup silence and further callbacks during the same outage don't count.
    if (meter->ready) __atomic_fetch_add(&meter->gaps, 1, __ATOMIC_RELAXED);
    meter->ready = false;
}

static inline uint32_t audio_queue_gaps(const AudioQueueMeter *meter) {
    return __atomic_load_n(&meter->gaps, __ATOMIC_RELAXED);
}
