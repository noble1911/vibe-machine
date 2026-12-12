// click.c -- see click.h.

#include "click.h"

#include <math.h>

static volatile int s_mode;
static float s_phase, s_step, s_amp;  // the tick ringing now (audio thread)

void click_set(int mode) { s_mode = mode >= 0 && mode < CLICK_MODES ? mode : CLICK_OFF; }

void click_block(int16_t *io, int frames, int rate, const SeqClock *c) {
    const bool count = c->count > 0;
    const bool beat = count ? c->counted : c->fired && c->step % 4 == 0;
    const int mode = s_mode;
    if (beat && (count || mode == CLICK_ALWAYS || (mode == CLICK_RECORDING && c->recording))) {
        const bool bar = count ? c->count == 4 : c->step % SEQ_STEPS == 0;
        s_phase = 0.0f;
        s_step = 6.2832f * (bar ? 1760.0f : 1175.0f) / rate;
        s_amp = bar ? 9000.0f : 6500.0f;
    }
    if (s_amp < 20.0f) return;
    const float fall = 1.0f - 110.0f / rate;  // gone in about 50 ms
    for (int i = 0; i < frames; i++) {
        const int v = (int)(sinf(s_phase) * s_amp);
        s_phase += s_step;
        s_amp *= fall;
        for (int ch = 0; ch < 2; ch++) {
            const int s = io[2 * i + ch] + v;
            io[2 * i + ch] = (int16_t)(s > 32767 ? 32767 : s < -32768 ? -32768 : s);
        }
    }
    if (s_phase > 6.2832f) s_phase = fmodf(s_phase, 6.2832f);
}
