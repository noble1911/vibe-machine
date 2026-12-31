# Studio 1 on the original 3DS

The tester heard electronic stuttering while trying several dice rolls.
Dragging the XY pad made it worse, both with the loop running and when
playing live. The [hardware log](gaps-001.csv) is from 9470b64, with
the 112 BPM JUNO A76 / DX7 DRM-SNAR / 808 song. The last autosave also
contained a custom part. Studio 1 did not record patch changes or individual
key presses, so the autosave cannot identify the offending rolls.

| Sequencer take | Blocks | Late blocks | Dry callbacks | Queue outages in take | Cumulative outages at end |
|---|---:|---:|---:|---:|---:|
| 1 | 90,832 | 4,753 | 38 | 34 | 34 |
| 2 | 9,540 | 1,149 | 0 | 0 | 449 |

The first 600 windows averaged 65.23% of the block budget. In the worst
window the audio thread needed 166.82%, with mixdown alone taking 112.15%.
The first take had no all-zero PCM blocks or worker stalls. The next take
started with the cumulative counter at 449. The 415 additional transitions
were outside the measured playback windows. The old log cannot distinguish
playing live, patch changes and idle time in that interval.

## Studio 2 checks before hardware

The host load probe rendered four simultaneous notes with XY changes every
four blocks at 32,728 Hz. It covered 11 stock patches, 100 seeded dice rolls
and 20 repeats of the final autosaved synth. The 8,585,216 mono bus samples
were byte-identical to Studio 1. The host suite separately checks a delayed
repeat and a parallel route after one envelope closes.

Azahar ran the actual application with a temporary input script. It alternated
the sequencer on and off while playing four keys and moving both pad axes.
Each run started with the saved synth and loaded the same 11 seeded rolls.
The before run used Studio 1 rendering with the additional timing probes.
The packed patch records matched across all three runs. Each phase used a
timer, so the number of frames, pad changes and blocks varied. Means below
weight each row by its block count.

| Azahar run | Blocks | Pad changes | Mean custom synth cost | Mean whole block | Late blocks | Queue outages |
|---|---:|---:|---:|---:|---:|---:|
| [Before](azahar-before.csv) | 6,288 | 527 | 31.43% | 49.49% | 9 | 0 |
| [After](azahar-after.csv) | 6,232 | 634 | 17.32% | 36.22% | 0 | 0 |
| [After, startup logging adjusted](azahar-check.csv) | 6,147 | 633 | 17.56% | 36.56% | 0 | 0 |

The emulated CPU budget differs from hardware. These figures compare the
two renderers and exercise the diagnostic. Only a real console run can
confirm whether the stutter is resolved. The song, captured graphs and
raw PCM are excluded from version control.
