// phone.h -- the phone's own interface: what the shim calls (top), and
// what its pages share (below). It's the same app as on the 3DS (core.h,
// and everything under it) with another front end.
#pragma once

#include <stdbool.h>
#include <stdint.h>

// ------------------------------------------------- for main.c and the shim
bool phone_on(void);       // the phone UI is showing (not the 3DS's two screens)
void phone_set(bool on);   // ...switch (remembered)
void phone_frame(void);    // one frame of it: input, drawing, the lot
bool phone_back(void);     // Android's back button; false: leave the app

// -------------------------------------------------------- for the pages
#include "widgets.h"

typedef enum { TAB_PLAY, TAB_PATTERN, TAB_SOUND, TAB_FX, TAB_MIX, TAB_TAPE, TAB_SONGS, TABS } Tab;

// The track being worked on: a part, the drums, or the shots. Play, Pattern and Sound
// all follow it.
#define TRACKS (PARTS + 2)
#define DRUMS PARTS
#define SHOTS (PARTS + 1)
typedef struct {
    Tab tab;
    int track;
    bool wide;         // landscape
    bool chords;       // Play: a pad is a chord
    R show;            // PLAY and SOUND, upright: the foot of the stage, where the sound's name and arrows go (else w is 0)
    float bottom;      // dp under the page that belong to the system's gesture bar
} Phone;
extern Phone g_phone;
void pick_track(int track);
void song_open(void);  // the SONG sheet (page_pattern.c)
void go_tab(Tab tab);

void page_play(R r);
void page_pattern(R r);
void page_sound(R r);
void page_fx(R r);
void page_mix(R r);
void page_tape(R r);
void page_songs(R r);
void page_home(R r, float w, float h);  // ...the whole screen: r is its safe part, w x h all of it
// The sounds' mascots (creature.c). `lively`: the one that's picked.
void creatures_step(void);  // once a frame
void creature(int sound, float x, float y, float size, uint32_t rgb, bool lively);
void track_creature(int track, float x, float y, float size, uint32_t rgb);  // ...a track's: hops to its notes, asleep when muted
void critter(int kind, int seed, float x, float y, float size, uint32_t rgb, float energy, bool asleep);  // ...any MotifKind, energy 0..1
int track_motif(int track);
bool creature_blink(int seed);
void creature_look(float x, float y, int seed, float *lx, float *ly);  // where its eyes go, -1..1
void snore(float x, float y, float size, uint32_t rgb);
void band(float x, float w, float feet, float size);  // all the tracks' in a row
void nobody(R r, const char *why);  // an empty list: one asleep, and what would fill it
void drum_shape(int lane, float x, float y, float size, uint32_t rgb);  // the lane's shape, on its pad and wherever it's named (page_play.c)
int drum_motif(int lane);
int track_sound(int track);  // -1: the drums, -2: the shots
void phone_scene(R r);  // the theme's scene and the waveform, filling r
bool phone_awake(void);  // KEEP SCREEN ON
void phone_set_awake(bool on);

// The SHOTS track (page_shots.c): what PLAY, PATTERN and SOUND show for it.
void shots_strip(R r);
void shots_pads(R r);
void shots_grid(R r, int first, int n);
void shots_overview(R i);
void shots_sound(R r);

// MY SYNTHS. The creatures (crewdraw.c):
uint32_t crew_rgb(int kind);
uint32_t crew_hue(int i);   // hue(), but never one that's lost in the dark
uint32_t crew_floor(void);
const CrewWatch *crew_live(void);  // the current part's, as they play
enum { CREW_AWAKE, CREW_ASLEEP, CREW_PALE };  // (pale: not one of those you could wire this to)
void crew_one(const CrewOne *o, float x, float y, float r, float loud, float at, int look);
void crew_place(R f, float r, float x, float y, float *px, float *py);  // where in f the one at x, y (0..1) stands
float wire_activity(const CrewWatch *w, int from);
void crew_picture(const Crew *c, R f, bool live);
void wire_draw(const float (*pt)[2], int n, u32 c, float w, float buzz, float rate);
// ...the studio you wire them up in, over the whole screen, and the list (page_studio.c):
void studio_open(void);
void studio_close(void);
bool studio_shown(void);
void page_studio(R r);
void synths_sheet(void);
void synth_step(int d);  // the next one in it
bool env_shape(int id, R r, uint32_t face, float v[4]);  // attack, decay, sustain, release: drag its corners (page_sound.c)

// The row of track stickers: in the top bar when there's room (landscape),
// else off the top of *r.
void track_row(R *r);
// One row of pads in the key (or the drums), to hear what you're doing: off
// the bottom of *r, before anything else takes a side of it, so it's the same
// on every page.
void pads_strip(R *r);
const char *sound_name(void);  // the current part's sound: "Juno A11 Brass Set 1", "PLUCK"
void key_name(char *out, size_t len);

// Sheets over the page. One at a time; a tap outside closes it.
typedef void (*SheetFn)(R r);
void sheet_open(SheetFn draw, float w, float h, const char *title);
void sheet_close(void);
bool sheet_shown(void);
// The library, as a sheet: WAVs, and the other parts' takes (LOAD puts one on
// the current part's SAMPLER, or on the picked SHOTS pad), or saved sounds (to
// the current part).
typedef enum { LIB_SAMPLES, LIB_SOUNDS, LIB_SHOT } LibKind;
void library_open(LibKind kind);
void ask(const char *question, const char *yes, void (*fn)(void));
void ask_text(const char *title, const char *initial, void (*done)(const char *text));
