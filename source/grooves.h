// grooves.h -- a library of ready-made patterns, by genre: in each, three
// drum patterns, three basslines, three sets of keys and three synth lines.
// The notes are written as steps of the scale, not as pitches, so every one
// comes out in the song's key, and starts on its root (or a chord with the
// root in it). Pure logic (tests/ checks it).
#pragma once

#include "seq.h"

typedef enum { GROOVE_DRUMS, GROOVE_BASS, GROOVE_KEYS, GROOVE_SYNTH, GROOVE_KINDS } GrooveKind;
#define GROOVE_GENRES 12
#define GROOVES_PER_KIND 3
#define GROOVES (GROOVE_KINDS * GROOVES_PER_KIND)  // in a genre: the drums, then the basslines...

const char *groove_genre_name(int genre);
int groove_bpm(int genre);      // how it usually goes: its tempo...
float groove_swing(int genre);  // ...its swing (as seq_set_swing)...
int groove_kit(int genre);      // ...and its drum kit (drums.h)
GrooveKind groove_kind(int i);
const char *groove_kind_name(int kind);
const char *groove_name(int genre, int i);
// The sound it was written for ("BOOM"), or NULL for drums.
const char *groove_sound(int genre, int i);
// The pattern in the song's key: 1, 2 or 4 bars of drums, or of notes (part 0).
void groove_make(int genre, int i, SeqPattern *out);
