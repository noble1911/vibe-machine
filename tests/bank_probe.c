// Compare AMY's original event path with the bank-note shortcut in
// independent processes. Compare queue order as well as the rendered PCM.
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "amy_bank_note.h"
#include "sampler.h"

static void play(int fast, int pitch, float velocity) {
    if (fast) {
        vm_note_submit(vm_note_begin(1, pitch, velocity));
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

static void pcm_note(int fast, int synth, float pitch, float vel, int preset) {
    amy_event full = amy_default_event();
    amy_event *e = fast ? vm_note_begin(synth, pitch, vel) : &full;
    if (!fast) {
        e->synth = synth;
        e->midi_note = pitch;
        e->velocity = vel;
    }
    if (preset >= 0) e->preset = preset;
    if (fast) vm_note_submit(e);
    else amy_add_event(e);
}

// Sustained JUNO pulse and saw chains plus all four DX7 voices.
// Compare the tails too, well past the first 8 blocks of an attack.
static void chord_checks(int fast, FILE *out) {
    for (int i = 0; i < 2; ++i) {
        amy_event e = amy_default_event();
        e.synth = 1 + i;
        e.patch_number = i ? 245 : 53;
        e.num_voices = i ? 4 : 6;
        amy_add_event(&e);
    }
    amy_simple_fill_buffer();
    const int pitch[] = {48, 60, 72, 79};
    for (int chord = 0; chord < 5; ++chord) {
        for (int i = 0; i < 4; i++) {
            play(fast, pitch[i] + chord, 0.62f);
            pcm_note(fast, 2, pitch[i] - 2, 0.62f, -1);
        }
        for (int i = 0; i < 12; i++) snapshot(out);
        for (int i = 0; i < 4; i++) {
            play(fast, pitch[i] + chord, 0);
            pcm_note(fast, 2, pitch[i] - 2, 0, -1);
        }
        for (int i = 0; i < 4; i++) snapshot(out);
    }
    for (int i = 0; i < 32; ++i) snapshot(out);
}

static void pcm_checks(int fast, FILE *out) {
    for (int s = 2; s <= 4; ++s) {
        char wire[48];
        snprintf(wire, sizeof(wire), "i%div2uv0w7", s);
        amy_add_message(wire);
        snprintf(wire, sizeof(wire), "i%dv0p%d", s, SAMPLER_PRESET);
        amy_add_message(wire);
    }
    for (int k = 0; k < 3; ++k) {
        int16_t *pcm = pcm_load(SAMPLER_PRESET + k, 8192, SAMPLER_RATE, 1, 60, 0, 0);
        assert(pcm);
        for (int i = 0; i < 8192; ++i) pcm[i] = ((i * (k + 1)) % 128 - 64) * 80;
    }
    amy_simple_fill_buffer();
    // Two slices share a pitch but get distinct voices. The following
    // drum events must not inherit either slice's preset.
    pcm_note(fast, 2, 60, .7f, SAMPLER_PRESET + 1);
    pcm_note(fast, 2, 60, .6f, SAMPLER_PRESET + 2);
    pcm_note(fast, 3, 58, .8f, -1);
    pcm_note(fast, 3, 62, .6f, -1);
    assert(amy_global.delta_qsize == 10);
    snapshot(out);
    pcm_note(fast, 3, AMY_UNSET_FLOAT, 0, -1);  // choke both open hats
    pcm_note(fast, 4, 65, .5f, -1);
    pcm_note(fast, 2, 60, 0, SAMPLER_PRESET + 2);
    pcm_note(fast, 2, 60, .9f, SAMPLER_PRESET + 2);
    assert(amy_global.delta_qsize == 10);
    snapshot(out);
    pcm_note(fast, 2, 60, 0, SAMPLER_PRESET + 1);
    pcm_note(fast, 2, 60, 0, SAMPLER_PRESET + 2);
    pcm_note(fast, 2, 55, .6f, SAMPLER_PRESET);
    assert(amy_global.delta_qsize == 9);
    snapshot(out);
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
    pcm_checks(fast, out);
    chord_checks(fast, out);
    amy_stop();
    return fclose(out) != 0;
}
