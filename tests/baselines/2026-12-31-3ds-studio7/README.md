# Studio 7 on the original 3DS

**Pass for integrated playing and editing with ROLL 05.** The tester heard
no distortion and felt no lag on SYNTH, the wiring board or the large XY
pad. They visited all three solo, paused, then visited all three again
over the same 112 BPM JUNO, DX7 and 808 loop. The [hardware log](gaps-001.csv)
comes from b36950a with `STUDIO_LIVE=1` and `VM_GAP_LOG`. The patch matched
the earlier capture. Only numeric diagnostics are archived.

## Audio

- 23,421 blocks and 24,982 DSP callbacks. Every window had a minimum of
  three buffers ready at refill. No dry or queued-only callbacks, reported
  DSP drops, worker stalls or silent blocks during song playback.
- 66 blocks (0.28%) exceeded the 5.215 ms deadline, five solo and 61 with
  the song. The queue absorbed these overruns.
- No full-scale samples solo. With the song playing, 14 of 2,469,120
  channel samples reached full scale before tape, in four windows. These
  counts do not measure audible glitches.
- During three-key XY sweeps over the loop, the final peak reached 31,204
  in 1 of 16 windows. [Studio 6](../2026-12-31-3ds-studio6/README.md)
  reached the same value in 23 of 25. This is a comparison of the final
  peak in two different performances. Only Studio 7 counted full-scale
  samples directly before the linked tape stage.

## Three-key windows by view

FPS is total submitted frames divided by total wall time. Each row uses
single-view windows with a maximum of three held keys, so the deliberate
7.42-second pause with no voices, transitions and shutdown are excluded.
The largest number of sounding voices includes releases.

| View | Solo FPS | Song FPS | Song seconds | Song late blocks | Peak voices with song |
|---|---:|---:|---:|---:|---:|
| SYNTH | 29.5 | 27.0 | 9.01 | 4 / 1,728 | 3 |
| Wiring board | 28.1 | 19.3 | 11.02 | 42 / 2,112 | 8 |
| Large XY pad | 57.5 | 33.1 | 3.51 | 12 / 672 | 6 |

The board was slowest during playback. Its lowest three-key window was
14.02 FPS. Fifteen of 22 board windows included more than three voices,
compared with none of 18 on SYNTH. The board also draws more animated
objects. This test cannot separate the cost of drawing them from playing
the extra voices. Keep the animations intact unless a matched workload
shows a reason to change them.

## Build scope

The tested profile uses a 24,546 Hz mix, 12,273 Hz custom voices, a DC
blocker per custom part and three blocks per DSP buffer. A clean
`make STUDIO_LIVE=1` build without the diagnostic also compiled and
returned 24,546 Hz from `engine_sample_rate()`. Only the diagnostic ran on
the console in this test. The default 32,728 Hz build uses different
settings. This result applies to the tested patch and loop.
