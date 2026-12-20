// Compare AMY's original event path with the bank-note shortcut in
// independent processes. Compare queue order as well as the rendered PCM.
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "amy_bank_note.h"

static void play(int fast, int pitch, float velocity) {
    if (fast) {
        vm_bank_note(1, pitch, velocity);
        return;
    }
    amy_event e = amy_default_event();
    e.synth = 1;
    e.midi_note = pitch;
    e.velocity = velocity;
    amy_add_event(&e);
}

static void snapshot(FILE *out) {
    unsigned n = 0;
    for (struct delta *d = amy_global.delta_queue; d; d = d->next) {
        uint32_t entry[] = {d->osc, d->time, d->param, d->data.i};
        if (fwrite(entry, sizeof(entry), 1, out) != 1) abort();
        ++n;
    }
    assert(n == amy_global.delta_qsize);
    if (fwrite(&n, sizeof(n), 1, out) != 1) abort();
    for (int i = 0; i < 8; ++i) {
        const int16_t *pcm = amy_simple_fill_buffer();
        if (fwrite(pcm, sizeof(*pcm) * AMY_NCHANS * AMY_BLOCK_SIZE, 1, out) != 1) abort();
    }
}

int main(int argc, char **argv) {
    if (argc != 3) return 2;
    const int fast = !strcmp(argv[1], "fast");
    FILE *out = fopen(argv[2], "wb");
    if (!out) return 1;
    amy_config_t config = amy_default_config();
    config.audio = AMY_AUDIO_IS_NONE;
    config.midi = AMY_MIDI_IS_NONE;
    config.platform.multicore = config.platform.multithread = 0;
    config.features.startup_bleep = config.features.default_synths = 0;
    amy_start(config);
    for (int patch = 0; patch < 256; ++patch) {
        amy_event e = amy_default_event();
        e.synth = 1;
        e.patch_number = patch;
        e.num_voices = 3;
        e.synth_delay_ms = patch % 3;
        e.synth_flags = SYNTH_FLAGS_NO_NOTE_WARNINGS;
        amy_add_event(&e);
        amy_simple_fill_buffer();
        // Include a future delta ahead of which the notes must be inserted.
        e = amy_default_event();
        e.time = amy_sysclock() + 15;
        e.pitch_bend = 0.01f;
        amy_add_event(&e);
        play(fast, 48, 0.8f);
        play(fast, 52, 0.75f);
        play(fast, 55, 0.65f);
        snapshot(out);
        play(fast, 60, 0.7f);  // steal one voice
        play(fast, 52, 0);
        play(fast, 52, 0.5f);
        snapshot(out);
        play(fast, 48, 0);
        play(fast, 52, 0);
        play(fast, 55, 0);
        play(fast, 60, 0);
        snapshot(out);
    }
    amy_stop();
    return fclose(out) != 0;
}
