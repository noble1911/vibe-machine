// Host-only ndsp sink. Run the production render thread as fast as it can
// fill buffers. There is no actual playback or simulated device timing.
#include <3ds.h>
static ndspCallback wake;
static void *arg;
Result ndspInit(void) { return 0; }
void ndspExit(void) {}
void ndspSetOutputMode(ndspOutputMode mode) {}
void ndspSetCallback(ndspCallback cb, void *data) { wake = cb; arg = data; }
void ndspChnReset(int id) {}
void ndspChnSetInterp(int id, ndspInterpType type) {}
void ndspChnSetRate(int id, float rate) {}
void ndspChnSetFormat(int id, u16 format) {}
void ndspChnSetMix(int id, float mix[12]) {}
void ndspChnWaveBufAdd(int id, ndspWaveBuf *buf) {
    buf->status = NDSP_WBUF_DONE;
    wake(arg);
}
u32 ndspChnGetSamplePos(int id) { return 0; }
