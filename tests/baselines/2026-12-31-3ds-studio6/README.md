# Studio 6 on the original 3DS

The [hardware log](gaps-001.csv) came from a4aba13 with ROLL 05 at 112 BPM.
The tester played on SYNTH, the wiring board and the large XY pad. They
heard slight distortion on a held D chord with the pad and found the board
slowest. Studio 6 recorded neither view nor note pitch. Its log cannot
assign a single incident to a screen, note or pad position.

Over 32,214 logged blocks and 34,360 callbacks there were 96 late blocks,
no dry or queued-only callbacks, no reported DSP drops or worker stalls
and at least three buffers ready at each measured refill. All blocks with
the song playing contained audio.

| Song | Held | Blocks | Mean load | Late blocks | FPS | Lowest FPS |
|---|---:|---:|---:|---:|---:|---:|
| Off | 1 | 4,032 | 55.6% | 0 | 32.9 | 17.87 |
| Off | 3 | 7,200 | 60.1% | 13 | 48.8 | 17.97 |
| On | 1 | 4,800 | 65.4% | 5 | 32.8 | 17.82 |
| On | 3 | 6,240 | 70.6% | 71 | 27.1 | 18.07 |

Held keys are window maxima. Load uses block counts and FPS uses total
frames over total elapsed time. With three held keys over the song,
1.14% of blocks finished late versus 24.74% in
[Studio 5](../2026-12-31-3ds-studio5/README.md). The takes differed.
Studio 6 uses 24,546 Hz and 96 blocks per full window. Both versions
cover about 501 ms per full window.

## Output peaks

With three held keys and pad movement over the song, 23 of 25 windows
peaked at 31,204. Among all 33 pad-movement windows over the song, 27
reached that value. None of the 23 solo sweeps did. The linked tape
stage maps a full-scale engine sample to 31,204 with no recorded tape
playing. Studio 6 only measured the final peak.

The BEND oscillator can produce an asymmetric waveform. Several voices
and two echoes can build up a DC offset before the part's soft clipper.
In a separate host replay of a D chord and XY sweep at the saved volume,
the mean custom part output before bus gain changed from -0.667 to -0.002
with a per-part DC blocker. Hard-clipped stereo channel samples at the
engine output fell from 6,364 to 15 in 2,000 blocks. The sweep was scripted.

## Studio 7 preflight

Both Azahar trials used the Studio 7 counters and the same saved graph.
The script held the first scale chord in the saved octave for about
4.8 seconds in each view, sweeping both axes, once solo and once over
the loop. Timing depends on frame submissions. The control used the
Studio 6 custom renderer. Neither run had late blocks or dry callbacks.

| Renderer | Song blocks | Full-scale samples with song | Solo full-scale samples |
|---|---:|---:|---:|
| [Studio 6](azahar-before.csv) | 3,053 | 6,481 | 0 |
| [Studio 7](azahar-after.csv) | 3,050 | 10 | 0 |

Counts include both channels before tape. They measure samples, which
can cluster into a single transient. They cannot identify what the tester
heard. Compare single-view windows on hardware before changing animations.
The archived CSVs contain only numeric diagnostics.
