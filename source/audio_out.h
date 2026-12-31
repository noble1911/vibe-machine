// audio_out.h -- streams engine blocks to the 3DS DSP through ndsp.
#pragma once

#include <stdbool.h>
#include <stdint.h>

#define SCOPE_POINTS 256

typedef struct {
    float load;       // smoothed time a block takes (sequencer, synth, tape, FX, capture) / real time (0..1+)
    float load_peak;  // worst block in the last second
    float level;      // smoothed output peak (0..1)
    uint32_t blocks;  // blocks rendered since start
    uint32_t late;    // 3DS: transitions to an empty queue seen by the DSP callback
#ifdef VM_GAP_LOG
    unsigned fps;
#endif
} AudioStats;
#ifdef VM_GAP_LOG
typedef enum { VIEW_OTHER, VIEW_SYNTH, VIEW_BOARD, VIEW_XY, VIEW_COUNT } AudioView;
void audio_out_frame(AudioView view);  // after submitting both screens
#endif

// The app can keep running silently if audio startup fails.
bool audio_out_init(void);
const char *audio_out_error(void);  // startup diagnostic, empty after success
void audio_out_exit(void);

AudioStats audio_out_stats(void);

// The audio thread's schedule since the last call (for the perf log):
// how often the DSP's frame callback came and the longest wait between
// two; how often the thread woke and the longest wait; how many buffers it
// refilled per pass (filled[4]: four or more, possibly across DSP frames), the longest it
// spent refilling, and handing a buffer to the DSP.
typedef struct {
    uint32_t callbacks, callback_gap_us;
    uint32_t wakes, wake_gap_us;
    uint32_t filled[5];
    uint32_t fill_us, queue_us;
} AudioDiag;
AudioDiag audio_out_diag(void);
// Copies the most recent output (mono, SCOPE_POINTS samples) for drawing.
void audio_out_scope(int16_t out[SCOPE_POINTS]);

// The mixdown: while capturing, every block that goes to the speakers is
// also copied into a ring (about 3 s); the main thread drains it into a WAV.
// If the ring fills (the SD card too slow), blocks are dropped and counted,
// never waited for.
void audio_out_capture(bool on);
int audio_out_capture_read(int16_t *out, int max_frames);  // interleaved stereo; returns frames
uint32_t audio_out_capture_dropped(void);  // frames dropped since capture started
