// crew.h -- MY SYNTHS: a synth you wire up yourself, out of creatures.
//
// A creature makes a sound (WAVE, NOISE, SHAPER, MORPH), changes one (FILTER, CRUNCH,
// ECHO) or moves things (WOBBLE, PUFF, STEPPER, and the PAD: the finger on the
// XY pad). A wire runs from one's OUT to another's IN. One rule covers it all:
// what goes IN comes OUT changed, and a creature touches only what its OUT is
// wired to.
//  * Something that moves things, fed a sound, passes that sound on, moved.
//    With nothing in, it moves whatever it's wired to: its knob, more or less.
//  * The ones that make a sound have a BEND where the rest have an IN: what
//    goes in there bends their own sound, and doesn't come out.
//
// This file is the synth as a document: what's in it, what may be wired to
// what, the files, the ready-made ones. crewplay.h plays it.
// No 3DS or AMY here: tests/ builds it.
#pragma once

#include <stdbool.h>
#include <stdint.h>

#define CREW_MAX 12    // creatures, with the SPEAKER and the PAD
#define CREW_WIRES 24
#define CREW_KNOBS 4
#define CREW_STEPS 8
#define CREW_ECHOES 2  // (each wants memory of its own, for every note)
#define CREW_NAME 16

// (In the files: never renumber them.)
typedef enum { CR_NONE, CR_SPEAKER, CR_PAD, CR_WAVE, CR_NOISE, CR_SHAPER, CR_FILTER, CR_CRUNCH, CR_ECHO, CR_WOBBLE, CR_PUFF, CR_STEPPER, CR_MORPH, CR_KINDS } CrewKind;

// The knobs, knob 0 first (the one on the creature itself).
enum { WAVE_PITCH, WAVE_TUNE, WAVE_FAT };
enum { SHAPER_SHAPE, SHAPER_PITCH, SHAPER_TUNE, SHAPER_FAT };
enum { MORPH_SWEEP, MORPH_PITCH, MORPH_TUNE, MORPH_FAT };  // (where SHAPER's are: crewplay.c counts on it)
enum { FILTER_CUT, FILTER_SHARP, FILTER_FOLLOW };
enum { CRUNCH_HOW, CRUNCH_MIX };
enum { ECHO_TIME, ECHO_REPEATS, ECHO_MIX };
enum { WOBBLE_SPEED, WOBBLE_FADE };
enum { PUFF_DECAY, PUFF_ATTACK, PUFF_SUSTAIN, PUFF_RELEASE };
enum { SPEAKER_LOUD, SPEAKER_GLIDE };

typedef struct {
    uint8_t kind;     // CrewKind; CR_NONE: nobody in this slot
    uint8_t flavour;  // which of its kind's
    uint8_t lock;     // its speed keeps the song's time (WOBBLE, STEPPER, ECHO)
    uint8_t spare;
    float x, y;       // where it stands, 0..1 across and down the studio
    float knob[CREW_KNOBS];
    uint8_t step[CREW_STEPS];  // STEPPER's bars
} CrewOne;

typedef struct {
    uint8_t from, port, to, spare;  // slots; port: the PAD's OUT (0 across, 1 up)
    float amount;                   // 0..1
} CrewWire;

// (No padding in any of these: states are compared with memcmp.)
#define CREW_SPEAKER 0  // always in slot 0...
#define CREW_PAD 1      // ...and the PAD in slot 1
typedef struct {
    char name[20];      // CREW_NAME and a terminator
    CrewOne one[CREW_MAX];
    CrewWire wire[CREW_WIRES];
    int32_t wires;
} Crew;

// --------------------------------------------------------------- the kinds
typedef enum { CREW_MAKES, CREW_CHANGES, CREW_MOVES, CREW_HEARS } CrewJob;
CrewJob crew_job(int kind);
const char *crew_kind_name(int kind);               // "WOBBLE"
int crew_flavours(int kind);                        // 0: it has only the one
const char *crew_flavour_name(int kind, int f);     // "SQUARE"
int crew_knobs(int kind);
const char *crew_knob_name(int kind, int k);        // "SPEED"
void crew_knob_value(const CrewOne *o, int k, char *out, int len);  // "2.4 HZ", "1/8"
bool crew_can_lock(int kind);
static inline bool crew_has_in(int kind) { return kind != CR_PAD && kind != CR_NONE; }
static inline bool crew_has_out(int kind) { return kind != CR_SPEAKER && kind != CR_NONE; }
// What its knobs mean in real units (crewplay.c plays them, crew_knob_value() shows them).
int crew_pitch_steps(float v);          // semitones: WAVE's, SHAPER's and MORPH's PITCH
float crew_cut_hz(float v);
float crew_puff_secs(float v);
float crew_echo_secs(float v);
float crew_wobble_hz(float v);
float crew_step_hz(float v);
float crew_lock_beats(int kind, float v, const char **name);  // locked: how many beats it takes (a turn, a step, an echo)

// --------------------------------------------------------------- the synth
void crew_blank(Crew *c);   // the SPEAKER and the PAD, and a WAVE wired up so a key plays
bool crew_empty(const Crew *c);
void crew_clamp(Crew *c);   // sanitise (after loading)
int crew_count(const Crew *c);
// A new one, in a free slot (with its kind's own settings). -1: full, or enough of those.
int crew_add(Crew *c, int kind, float x, float y);
void crew_remove(Crew *c, int slot);  // and its wires. (Not the SPEAKER or the PAD.)

// Which slots have a sound: bit n. The rest of the CHANGES kind (and the
// SPEAKER) are asleep; a MOVES one that has one passes it on.
uint16_t crew_fed(const Crew *c);
// What a wire from `from` carries: a sound, or a movement.
bool crew_carries_sound(const Crew *c, uint16_t fed, int from);
// What it would do: "OPENS", "GOES THROUGH"... NULL: it doesn't fit.
const char *crew_says(const Crew *c, int from, int to);
// Returns the wire (there already: that one), or -1.
int crew_connect(Crew *c, int from, int port, int to, float amount);
int crew_find_wire(const Crew *c, int from, int port, int to);
void crew_cut(Crew *c, int wire);
// What the pad's way (0 across, 1 up) moves, for its label: "FILTER", "FILTER
// +1" with more than one, or "NOTHING YET".
void crew_pad_label(const Crew *c, int port, char *out, int len);

void crew_spread(Crew *c);  // they stand as they do, over all the room there is
void crew_surprise(Crew *c, uint32_t seed);  // anything goes (but it always makes a sound)

// ----------------------------------------------------------- ready-made ones
int crew_stock_count(void);
const char *crew_stock_name(int i);
void crew_stock(int i, Crew *c);

// --------------------------------------------------------------- the files
#define CREW_PACK_MAX 800
int crew_pack(const Crew *c, uint8_t *out, int max);       // bytes, 0: no room
int crew_unpack(Crew *c, const uint8_t *in, int n);        // bytes it took, 0: damaged
bool crew_save(const char *path, const Crew *c);
bool crew_load_file(const char *path, Crew *c);            // false if missing / damaged
