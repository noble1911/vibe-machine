// tape.h -- a 4-track tape recorder.
//
// The tape plays all unmuted tracks back on top of the live sound, then the
// performance FX run over the lot. The armed track records what is played
// live: the synths and drums with their echo and reverb, not the other
// tracks, nor the FX that will go over it again when it plays. A take stops
// at the end of the tape rather than wrapping over its own start. It runs on
// the audio thread's sample clock, like the sequencer, so the two stay locked.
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
// a looping track goes once round and then plays.
//
// A bounce records one pass of a pattern, from its first step, and then what
// rings on after it (its tail) until that has died away. It goes into memory
// of its own, so nothing on the tape changes until tape_bounce_keep() puts it
// on a track: instead of what's there, or mixed with it. The track loops the
// pass; the tail is kept after it, and sounds over the next time round, or on
// its own when the track stops at the end of one. So it is what the pattern
// sounded like, first time, every time and last time.
//
// In a song, each row says which tracks play in it (tape_row). Loops start
// with the row. When the song is over the tape stops with it.
//
// No 3DS dependencies: tests/ exercises it on the build machine.
#pragma once

#include <stdbool.h>
#include <stdint.h>

#define TAPE_TRACKS 4
#define TAPE_RATE 22050
#define TAPE_SECONDS 60
#define TAPE_FRAMES (TAPE_RATE * TAPE_SECONDS)
#define TAPE_PEAK_BLOCK 256  // frames per entry in the drawing overview
#define TAPE_PEAKS (TAPE_FRAMES / TAPE_PEAK_BLOCK)
#define TAPE_LOOP_MAX 16  // bars
#define TAPE_TAIL_SECONDS 6    // the longest tail a bounce keeps
#define TAPE_BOUNCE_SECONDS (24 + TAPE_TAIL_SECONDS)  // (four bars at the slowest tempo, and that)

// What's on a tape track: the parts bounced onto it (bit n = part n, bit
// MIX_DRUMS = the drums, MIX_SHOTS = the shots) and the pattern it plays with, in their place.
#define TAPE_SRC_ALL (-1)   // (older songs' files: a track recorded everything)
#define TAPE_ANY_SLOT 0xFF  // it plays with every pattern
#define TAPE_HAS_MIX 0x40   // in `parts`: everything, with the FX
#define TAPE_HAS_TAKE 0x80  // ...something you recorded
typedef struct {
    uint8_t parts, slot;
    uint8_t live;  // of those parts, the ones you've unmuted: they play live as well
} TapeLabel;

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
    uint32_t ends;             // bumps each time a take reaches the end of the tape
    int bpm;                   // the tempo it was recorded at
    float bar;                 // a bar of it, in seconds of tape
    float length;              // where it starts again, in seconds
    int loop[TAPE_TRACKS];     // bars the track loops, 0 = the whole tape
    uint32_t takes;            // bumps each time a take on a looping track has gone round
    uint32_t overs;            // bumps each time a take ends with the song
    int tail[TAPE_TRACKS];     // the loop (bars) there's a tail after, 0 = none
    int bounce;                // 0 (also: it was cut short), or TAPE_BOUNCE_*
    float bounce_at;           // 0..1: how far through the pattern it is
    bool quiet;                // the live sound (and any tail) has died away
} TapeStatus;
enum { TAPE_BOUNCE_WAIT = 1, TAPE_BOUNCE_REC, TAPE_BOUNCE_TAIL, TAPE_BOUNCE_DONE };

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
void tape_clear(int track);  // (and it runs the whole tape again)
void tape_follow(bool on);   // with the sequencer: its tempo, its bar lines
void tape_set_bpm(int bpm);  // the tempo of what's on it (after loading tracks)
// Loop the track's first `bars` (1, 2, 4... TAPE_LOOP_MAX), or 0: the whole
// tape. A loop longer than the tape plays as the whole tape.
void tape_set_loop(int track, int bars);
void tape_set_tail(int track, int bars);  // (after loading: what follows its first `bars` is their tail)
// Record one pass of a pattern `bars` long, from when the sequencer next
// fires its first step, and its tail. `mix`: everything you hear, the tape and
// the FX too; else just what's live. `bpm`: the tempo it will be kept at (a
// tape with other things on it has one: tape_status().bpm).
void tape_bounce(int bars, bool mix, int bpm);
void tape_bounce_cancel(void);  // (or done with: the tape is as it was)
// Once it is TAPE_BOUNCE_DONE, with the tape stopped: onto `track`, in place
// of what's there or (`merge`) together with it, as the two would sound. The
// track then loops the longer of the two. False: no memory for the merge.
bool tape_bounce_keep(int track, bool merge);
TapeStatus tape_status(void);
// Peak level (0..1) of track `track` around the overview block `block` of
// the tape (a looping track repeats).
float tape_peak(int track, int block);

// Saving and loading (with the tape stopped; a save may run on its own
// thread, see tape_mark_saved_at). A track is dirty
// once it has been recorded over or wiped since it was last saved/loaded.
bool tape_dirty(int track);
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
//    Then the song's row: tracks silent in it (bit t), and whether it starts
//    in this block (TAPE_ROW_TOP: from the top of the song again).
enum { TAPE_ROW_SAME, TAPE_ROW_START, TAPE_ROW_TOP };
void tape_row(uint8_t silent, int start);
//    And if the song played to its end in this block: the tape stops, and
//    tails ring out. A take goes on until what it records has too.
void tape_song_over(void);
// 1. Adds the tape playback to io (interleaved stereo int16 at `rate` Hz,
//    the live mix) and moves the tape.
void tape_play_block(int16_t *io, int frames, int rate);
// 2. Records the same block, as it was before the tape was added; a bounce of
//    the mix takes io, as it finally sounds.
void tape_record_block(const int16_t *io, int frames);
// Both, with nothing in between (tests).
void tape_process(int16_t *io, int frames, int rate);
