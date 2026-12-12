// click.h -- the metronome: a tick on every beat, a higher one on the bar,
// and the count before a recording starts. Only you hear it: audio_out.c
// adds it after the tape and the mixdown have had theirs. Pure logic.
#pragma once

#include <stdint.h>

#include "seq.h"

typedef enum { CLICK_OFF, CLICK_RECORDING, CLICK_ALWAYS, CLICK_MODES } ClickMode;

void click_set(int mode);  // UI thread
// Audio thread: this block's beat, if it has one (`c`: the clock whose notes
// are in it), and what's left of the last.
void click_block(int16_t *io, int frames, int rate, const SeqClock *c);
