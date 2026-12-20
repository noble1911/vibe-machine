// Plain JUNO and DX7 notes from the sequencer, under the engine's render
// lock. No MIDI output or parameter changes. All other events go through
// amy_add_event. See tests/bank_probe.c before changing the pinned AMY.
#pragma once

#include "amy.h"

// AMY's patches.c owns the mapping, voice allocation, stolen note-off,
// note-on delay, pedal state and ignore-note-off flags.
extern uint16_t *voice_to_base_osc;
extern uint8_t patches_voices_for_event(amy_event *e, uint16_t voices[]);

static inline void vm_bank_note(uint8_t instrument, int pitch, float velocity) {
    if (instrument_get_flags(instrument) & SYNTH_FLAGS_NOTES_VIA_MIDI) {
        amy_event full = amy_default_event();
        full.synth = instrument;
        full.midi_note = pitch;
        full.velocity = velocity;
        amy_add_event(&full);
        return;
    }
    // The audio thread is the sole caller. Only time, synth, note and
    // velocity change for these pitched events. Keep the large envelope
    // and coefficient arrays at their initial defaults between notes.
    static amy_event event;
    static bool initialized;
    if (!initialized) {
        amy_clear_event(&event);
        initialized = true;
    }
    amy_event *e = &event;
    e->synth = instrument;
    e->midi_note = pitch;
    e->velocity = velocity;
    e->time = amy_sysclock() + amy_global.latency_ms;
    if (AMY_IS_UNSET(e->time)) e->time++;
    uint16_t voices[MAX_VOICES_PER_INSTRUMENT];
    if (!patches_voices_for_event(e, voices)) return;

    // A pitched note, including a release, selects exactly one voice.
    // All of its oscillators get pitch then velocity at the same time.
    // Walk the sorted queue once per note instead of once per parameter
    // per oscillator. Insert after existing ties, before any future event.
    const uint16_t first = voice_to_base_osc[voices[0]];
    if (AMY_IS_UNSET(first)) return;
    amy_grab_lock();
    struct delta **link = &amy_global.delta_queue;
    while (*link && AMY_TIME_GEQ(e->time, (*link)->time)) link = &(*link)->next;
    for (uint16_t osc = first; osc < AMY_OSCS && osc_to_voice[osc] == voices[0]; ++osc) {
        struct delta d = {.time = e->time, .osc = osc, .param = MIDI_NOTE, .data.f = e->midi_note};
        for (int i = 0; i < 2; ++i) {
            struct delta *item = delta_get(&d);
            if (!item) break;
            item->next = *link;
            *link = item;
            link = &item->next;
            ++amy_global.delta_qsize;
            d.param = VELOCITY;
            d.data.f = e->velocity;
        }
    }
    amy_release_lock();
}
