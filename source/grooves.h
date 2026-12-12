// grooves.h -- a library of ready-made patterns: drums, basslines, keys and
// synth lines. The notes are written as steps of the scale, not as pitches,
// so every one comes out in the song's key, and starts on its root (or a
// chord with the root in it). Pure logic (tests/ checks it).
#pragma once

#include "seq.h"

typedef enum { GROOVE_DRUMS, GROOVE_BASS, GROOVE_KEYS, GROOVE_SYNTH, GROOVE_KINDS } GrooveKind;
#define GROOVES_PER_KIND 12

const char *groove_kind_name(int kind);
const char *groove_name(int kind, int i);
// The sound it was written for ("BOOM"), or NULL for drums.
const char *groove_sound(int kind, int i);
// The pattern in the song's key: 1, 2 or 4 bars of drums, or of notes (part 0).
void groove_make(int kind, int i, SeqPattern *out);
