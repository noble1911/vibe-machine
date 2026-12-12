// tape.h -- a 4-track tape recorder.
//
// The tape plays all unmuted tracks back on top of the live sound, then
// the performance FX run over the lot, then the armed track records from its
// source: ALL is whatever you hear (live, the other tracks and the FX: a
// bounce); a source of 0..TAPE_SOURCES-1 is one MIX strip on its own (parts
// 1-3, drums), before the master's echo, reverb and FX. A take stops at the
// end of the tape rather than wrapping over its own start. It runs on the
// audio thread's sample clock, like the sequencer, so the two stay locked.
//
// Tracks are mono, TAPE_RATE Hz, TAPE_SECONDS long; the tape loops at the
// end. Speed can be anything from -2 (reverse, double speed) to +2, and the
// UI can scrub (scratch) it. Recording always runs at speed 1.
//
// The tape knows its tempo: the one it was recorded at (while every track is
// empty, the sequencer's). Following the sequencer (tape_follow), it runs
// faster or slower as the tempo changes, like a record (the pitch moves with
// it), and is put back on the beat at a bar line if it has strayed. A track
// can loop its first 1..16 bars instead of running the whole tape; a take on
// a looping track goes once round and then plays. tape_bounce() records one
// pass of a pattern onto a track like that, starting on its first step.
//
// No 3DS dependencies: tests/ exercises it on the build machine.
#pragma once

#include <stdbool.h>
#include <stdint.h>

#define TAPE_TRACKS 4
#define TAPE_SOURCES 4    // MIX strips (mixer.h's MIX_STRIPS)
#define TAPE_SRC_ALL (-1)
#define TAPE_RATE 22050
#define TAPE_SECONDS 60
#define TAPE_FRAMES (TAPE_RATE * TAPE_SECONDS)
#define TAPE_PEAK_BLOCK 256  // frames per entry in the drawing overview
#define TAPE_PEAKS (TAPE_FRAMES / TAPE_PEAK_BLOCK)
#define TAPE_LOOP_MAX 16  // bars

typedef struct {
    bool ok;          // tape memory allocated
    bool playing;
    bool recording;   // armed track is being written
    bool scrubbing;
    int track;        // armed track
    float seconds;    // head position
    float speed;      // current speed (scrub included)
    bool muted[TAPE_TRACKS];
    float level[TAPE_TRACKS];  // playback meters, 0..1
    bool used[TAPE_TRACKS];    // has anything been recorded
    int source[TAPE_TRACKS];   // TAPE_SRC_ALL or a MIX strip
    uint32_t ends;             // bumps each time a take reaches the end of the tape
    int bpm;                   // the tempo it was recorded at
    float bar;                 // a bar of it, in seconds of tape
    float length;              // where it starts again, in seconds
    int loop[TAPE_TRACKS];     // bars the track loops, 0 = the whole tape
    uint32_t takes;            // bumps each time a take on a looping track has gone round
    int bounce;                // 0, TAPE_BOUNCE_WAIT or TAPE_BOUNCE_REC
} TapeStatus;
enum { TAPE_BOUNCE_WAIT = 1, TAPE_BOUNCE_REC };

bool tape_init(void);
void tape_exit(void);

// --- UI thread -----------------------------------------------------------
void tape_play(bool on);
void tape_record(bool on);  // arms recording; it writes while playing
void tape_select(int track);
void tape_rewind(void);
void tape_set_speed(float speed);  // -2..2, used while playing (not recording)
// While active, `speed` replaces the transport (the tape moves even when
// stopped): the scratch gesture.
void tape_scrub(bool active, float speed);
void tape_mute(int track, bool muted);
void tape_set_source(int track, int source);  // TAPE_SRC_ALL or 0..TAPE_SOURCES-1
void tape_clear(int track);  // (and it runs the whole tape again)
void tape_follow(bool on);   // with the sequencer: its tempo, its bar lines
void tape_set_bpm(int bpm);  // the tempo of what's on it (after loading tracks)
// Loop the track's first `bars` (1, 2, 4... TAPE_LOOP_MAX), or 0: the whole
// tape. A loop longer than the tape plays as the whole tape.
void tape_set_loop(int track, int bars);
// Record `track` for exactly one pass of a pattern `bars` long, from when its
// first step next comes round (after `skip` more of them), then loop it.
// `alone`: the other tracks are muted as it starts to play. The tape must be
// playing, following the sequencer, at speed 1.
void tape_bounce(int track, int bars, int skip, bool alone);
void tape_bounce_cancel(void);  // (what it recorded so far stays)
TapeStatus tape_status(void);
// Peak level (0..1) of track `track` around the overview block `block` of
// the tape (a looping track repeats).
float tape_peak(int track, int block);

// Saving and loading (with the tape stopped; a save may run on its own
// thread, see tape_mark_saved_at). A track is dirty
// once it has been recorded over or wiped since it was last saved/loaded.
bool tape_dirty(int track);
// The MIX strips some track is set to record on its own (bit k: strip k).
unsigned tape_strip_sources(void);
const int16_t *tape_track_data(int track, int *frames);  // frames = recorded length
void tape_mark_saved(int track);
// The same, for the version `generation` (tape_track_generation() read
// before the data was): if it has been recorded on since, it stays dirty.
// Safe from a thread saving in the background.
void tape_mark_saved_at(int track, uint32_t generation);
void tape_set_dirty(int track);  // force a re-save (after loading a song's tapes)
void tape_load_track(int track, const int16_t *data, int frames);
// Bumps whenever any track is recorded on, wiped or loaded (for "unsaved").
uint32_t tape_generation(void);
// Per-track version of the same counter.
uint32_t tape_track_generation(int track);

// The tape frame `track` plays at `seconds` along the tape (its loop folded in).
int tape_track_frame(int track, float seconds);

// --- audio thread --------------------------------------------------------
// Per block, in this order (audio_out.c runs the FX in between):
// 0. What the sequencer did: its tempo, whether it runs, the step it fired
//    (if any) and the pattern's length in bars.
void tape_clock(int bpm, bool playing, bool fired, int step, int bars);
// 1. Adds the tape playback to io (interleaved stereo int16 at `rate` Hz,
//    the live mix) and moves the tape.
void tape_play_block(int16_t *io, int frames, int rate);
// 2. Records the armed track's source for the same block: io as it finally
//    sounds, or one of `strips` (TAPE_SOURCES mono blocks of `frames`, full
//    scale +-1.0, one per MIX strip; may be NULL).
void tape_record_block(const int16_t *io, const float *const *strips, int frames);
// Both, with nothing in between (tests).
void tape_process(int16_t *io, const float *const *strips, int frames, int rate);
