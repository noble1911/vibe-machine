// Sequenced bank, sampler and drum notes under the engine's render lock.
// See tests/bank_probe.c before changing the pinned AMY.
#pragma once

#include "amy.h"

// AMY's patches.c owns the mapping, voice allocation, stolen note-off,
// note-on delay, pedal state and ignore-note-off flags.
extern uint16_t *voice_to_base_osc;
extern uint8_t patches_voices_for_event(amy_event *e, uint16_t voices[]);

// Only the audio thread uses this scratch event. Submit it before starting
// another one. The caller may set a sampler preset and adjust the pitch.
static inline amy_event *vm_note_begin(uint8_t instrument, float pitch, float velocity) {
    static amy_event event;
    static bool initialized;
    if (!initialized) {
        amy_clear_event(&event);
        initialized = true;
    }
    event.synth = instrument;
    event.midi_note = pitch;
    event.velocity = velocity;
    AMY_UNSET(event.preset);
    return &event;
}

static inline void vm_note_submit(amy_event *e) {
    if (instrument_get_flags(e->synth) & SYNTH_FLAGS_NOTES_VIA_MIDI) {
        amy_event full = *e;
        AMY_UNSET(full.time);
        amy_add_event(&full);
        return;
    }
    e->time = amy_sysclock() + amy_global.latency_ms;
    if (AMY_IS_UNSET(e->time)) e->time++;
    uint16_t voices[MAX_VOICES_PER_INSTRUMENT];
    const int count = patches_voices_for_event(e, voices);
    if (!count) return;

    // Preserve amy_event_to_deltas_queue order on every oscillator.
    // A closed hat can release multiple open-hat voices with velocity
    // alone. A sampler slice includes the preset even on release.
    struct delta changes[3];
    int n = 0;
    if (AMY_IS_SET(e->preset))
        changes[n++] = (struct delta){.time = e->time, .param = PRESET, .data.i = e->preset};
    if (AMY_IS_SET(e->midi_note))
        changes[n++] = (struct delta){.time = e->time, .param = MIDI_NOTE, .data.f = e->midi_note};
    changes[n++] = (struct delta){.time = e->time, .param = VELOCITY, .data.f = e->velocity};
    amy_grab_lock();
    struct delta **link = &amy_global.delta_queue;
    while (*link && AMY_TIME_GEQ(e->time, (*link)->time)) link = &(*link)->next;
    for (int v = 0; v < count; ++v) {
        const uint16_t first = voice_to_base_osc[voices[v]];
        if (AMY_IS_UNSET(first)) continue;
        for (uint16_t osc = first; osc < AMY_OSCS && osc_to_voice[osc] == voices[v]; ++osc) {
            for (int i = 0; i < n; ++i) {
                changes[i].osc = osc;
                struct delta *item = delta_get(&changes[i]);
                if (!item) continue;
                item->next = *link;
                *link = item;
                link = &item->next;
                ++amy_global.delta_qsize;
            }
        }
    }
    amy_release_lock();
}
