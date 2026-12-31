// amy_split.c -- see amy_split.h.

#include "amy_split.h"

#include "amy.h"

static int voice_of(uint16_t osc) {
    if (!osc_to_voice || AMY_IS_UNSET(osc_to_voice[osc])) return -1;
    return osc_to_voice[osc];
}

// What an oscillator costs to render, in "plain oscillators": an FM voice's
// ALGO osc renders its six operators (it measures about as heavy as eight
// plain ones), a unison cluster renders each of its copies; anything not
// sounding costs nothing.
int amy_split_weight(uint16_t o) {
    if (synth[o] == NULL || synth[o]->status != SYNTH_AUDIBLE) return 0;
    if (synth[o]->wave == ALGO) return 8;
    return synth[o]->unison_count > 1 ? synth[o]->unison_count : 1;
}
int amy_split_total(void) {
    int total = 0;
    for (uint16_t o = 0; o < AMY_OSCS; o++) total += amy_split_weight(o);
    return total;
}

uint16_t amy_split_with_total(float core1_share, int total, int *core0_oscs, int *core1_oscs) {
    int seen = total;
    uint16_t split = AMY_OSCS;
    if (total > 0 && core1_share > 0) {
        const int core0 = (int)(total * (1.0f - core1_share) + 0.5f);
        seen = 0;
        for (uint16_t o = 0; o < AMY_OSCS; o++) {
            if (seen >= core0) {
                // Move on to the start of the next voice (or to a free osc).
                while (o < AMY_OSCS && o > 0 && voice_of(o) >= 0 && voice_of(o) == voice_of(o - 1))
                    seen += amy_split_weight(o++);
                if (seen < total) split = o;  // Never dispatch an empty worker job.
                break;
            }
            seen += amy_split_weight(o);
        }
    }
    if (core0_oscs) *core0_oscs = seen;
    if (core1_oscs) *core1_oscs = total - seen;
    return split;
}

uint16_t amy_split_point_n(float core1_share, int *core0_oscs, int *core1_oscs) {
    return amy_split_with_total(core1_share, amy_split_total(), core0_oscs, core1_oscs);
}

uint16_t amy_split_point(float core1_share) { return amy_split_point_n(core1_share, NULL, NULL); }
