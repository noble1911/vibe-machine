# Studio 5 on the original 3DS

The tester heard distortion and saw slowdowns with both single notes
and chords. The [hardware log](gaps-001.csv) from 8b21baa contains 11,103
blocks. Of those, 875 finished late. The sole captured graph matched
ROLL 05. All windows with held keys also had the 112 BPM loop playing.

| Keys held | Blocks | Mean load | Custom synth | Late blocks | Queued only | FPS | Lowest FPS |
|---|---:|---:|---:|---:|---:|---:|---:|
| 1 | 3,712 | 78.4% | 22.5% | 174 | 6 | 19.9 | 5.77 |
| 3 | 2,688 | 87.8% | 32.3% | 665 | 38 | 13.4 | 5.61 |

Held keys and sounding voices are separate maxima over each window.
Costs are weighted by block count and FPS uses total frames over wall
time. The two single-key windows with queued-only callbacks both reached
six sounding voices without pad movement. They account for 105 late
blocks. The busiest chord window reached 104.5% load and 115 late blocks
with only three sounding voices. Shortening releases alone cannot cover
that case.

Across the log, 44 callbacks saw buffers queued with none marked playing.
There were no dry callbacks, reported DSP drops or worker stalls. These
counts cannot locate individual audible glitches. The
[Studio 4 test](../2026-12-31-3ds-studio4/README.md) had a higher fraction
of late blocks for both groups but used a different playing sequence.

## Studio 6 preflight

An Azahar script played the same patch once solo and six times over the
song. Both runs moved the XY pad and built up to three held notes. Each
rendered 7,740 logged blocks at 24,546 Hz with three blocks per buffer.
Each averaged 59.7 FPS with no late blocks, dry or queued-only callbacks
or silent blocks during song playback.

- [Measured load](azahar-live.csv) used five single notes about 250 ms
  apart. Mean load was 25.47%. No releases were shortened.
- [Rapid taps](azahar-rapid.csv) used six single notes about 63 ms apart.
  The script supplied 81% load to the custom voice budget to exercise the
  release safeguard. It shortened 21 releases, all in single-key windows.
  The actual measured mean was 25.41%.

The playable build measures load. It contains no script or private patches.
Emulator timings cannot establish the console's headroom. Compare the
two key counts again on hardware and listen for changes to bright sounds
and release lengths.

The host probes checked tuning, delay timing, stacked releases, held
chords, tape pitch, eight bars at 112 BPM and all five captured rolls.
The 256-patch FM comparison matched the reference at the same trial rate.
Only numeric timing rows are included here.
