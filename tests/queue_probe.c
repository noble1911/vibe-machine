// A four-buffer refill can replace each buffer in turn without the DSP
// ever being short of samples. Exercise the production callback meter.
#include <assert.h>
#include <stdio.h>
#include "audio_queue.h"

int main(void) {
    AudioQueueMeter meter = {0};
    ndspWaveBuf buf[4] = {0};
    audio_queue_sample(&meter, buf, 4);
    assert(!meter.ready && audio_queue_gaps(&meter) == 0);

    for (int i = 0; i < 4; ++i) buf[i].status = NDSP_WBUF_QUEUED;
    for (int i = 0; i < 4; ++i) {
        buf[i].status = NDSP_WBUF_DONE;
        buf[(i + 1) % 4].status = NDSP_WBUF_PLAYING;
        audio_queue_sample(&meter, buf, 4);
        assert(meter.ready && audio_queue_gaps(&meter) == 0);
        buf[i].status = NDSP_WBUF_QUEUED;
    }
    for (int i = 0; i < 4; ++i) buf[i].status = NDSP_WBUF_DONE;
    for (int i = 0; i < 8; ++i) audio_queue_sample(&meter, buf, 4);
    assert(!meter.ready && audio_queue_gaps(&meter) == 1);

    buf[3].status = NDSP_WBUF_QUEUED;
    audio_queue_sample(&meter, buf, 4);
    assert(meter.ready && audio_queue_gaps(&meter) == 1);
    buf[3].status = NDSP_WBUF_PLAYING;
    audio_queue_sample(&meter, buf, 4);
    assert(meter.ready && audio_queue_gaps(&meter) == 1);
    buf[3].status = NDSP_WBUF_DONE;
    audio_queue_sample(&meter, buf, 4);
    assert(!meter.ready && audio_queue_gaps(&meter) == 2);
    puts("queue meter: startup, rolling refills, sustained outage and recovery OK");
    return 0;
}
