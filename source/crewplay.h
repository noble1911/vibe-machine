// crewplay.h -- plays the synths of crew.h: any creature into any other,
// loops and all, which AMY's oscillators can't do. So this makes the sound
// itself, a whole crew for every note, and engine.c adds it to the part's
// mixer strip before the strip's own effects (as mixer.c does the SHOTS).
//
// No 3DS code and no locks here (engine.c has the lock): tests/ builds it.
// The same saved graphs play on Android and 3DS.
#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "crew.h"

#define CREW_PARTS 3

// The original 3DS and its host-side regression target only.
#if defined(__3DS__) && !defined(VM_CREW_REFERENCE) && !defined(VM_CREW_HANDHELD)
#define VM_CREW_HANDHELD
#endif
#ifdef VM_CREW_HANDHELD
// Once per audio block under the engine lock. Returns the gain of the
// extra detuned oscillators (1 at normal load).
float crewplay_budget(float load);
// Called under the same lock. A shared echo on its own needs no extra help.
bool crewplay_voiced(void);
#endif

// The echoes' memory, for crewplay_set(). Not under the lock: it allocates.
// False on allocation failure. Missing echoes pass dry audio.
bool crewplay_prepare(int part, const Crew *c);
// The part's synth from here on. Notes go on playing: only who's new starts
// afresh. NULL: none (its notes are cut off).
void crewplay_set(int part, const Crew *c);
bool crewplay_has(int part);
// Thread-safe. Each target is picked up at the next block boundary.
void crewplay_pad(int part, int way, float v);  // the XY pad, 0..1: across (0), up (1)
void crewplay_bend(float semitones);            // every part
void crewplay_tempo(float bpm);                 // for the ones that keep time

void crewplay_on(int part, int note, float velocity, int wait);  // `wait` blocks from now
void crewplay_off(int part, int note);

// Audio thread: add `len` frames to a bus, both channels (one after the
// other), in AMY's 8.23 at the strips' headroom. False: silent.
bool crewplay_mix(int part, int32_t *bus, int len, int channels, int rate);

// For the screen, from any thread: activity across voices and the newest note's controls.
typedef struct {
    bool playing;
    float loud[CREW_MAX];  // what it's putting out, 0..1
    float at[CREW_MAX];    // control, step, FILTER dial offset or ECHO return level
} CrewWatch;
void crewplay_watch(int part, CrewWatch *w);

#ifdef VM_GAP_LOG
// The playable diagnostic records the actual running patch, even for
// dice rolls that never reach the song's autosave. Audio thread only.
void gap_note_crew(int part, const Crew *c, unsigned revision, unsigned voices, unsigned held, const float pad[2]);
void gap_crew_time(uint32_t ticks, bool live_budget);
void gap_crew_reduced(void);
void gap_crew_trimmed(void);
#endif
