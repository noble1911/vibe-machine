# Studio 3 on the original 3DS

The tester heard occasional distortion as the UI slowed to about 11 FPS
during the [Studio 3 run](gaps-001.csv), build 9b93b43. They reported an
improvement over [Studio 2](../2026-12-31-3ds-studio2/README.md). The runs
have different lengths and note sequences. Studio 3 recorded 39,311 blocks
and 5,828 late blocks. Every refill snapshot had at least two buffers ready.
There were zero dry callbacks, empty queue transitions or worker stalls.

## Playing over the 112 BPM loop

IDs 1 and 3 matched the fifth patch in the previous test. ID 2 matched
the first. Each row groups windows by the maximum number of held keys.
The average costs are weighted by blocks. FPS is total submitted frames
divided by measured wall time. The loop alone excludes all custom voices
and echo returns.

| Patch | Held | Blocks | Total / budget | Custom / budget | Late blocks | FPS |
|---|---:|---:|---:|---:|---:|---:|
| None | 0 | 7,192 | 65.5% | 0.4% | 45 | 23.9 |
| 01 | 1 | 4,608 | 81.6% | 15.7% | 812 | 21.2 |
| 01 | 2 | 3,456 | 92.2% | 26.9% | 1,320 | 15.1 |
| 05 | 1 | 5,504 | 83.4% | 17.3% | 1,153 | 20.7 |
| 05 | 2 | 4,608 | 93.8% | 28.0% | 2,038 | 15.0 |
| 05 | 3 | 768 | 103.1% | 39.8% | 338 | 11.8 |

During the two takes the renderer took about 2.98 seconds longer than
the duration of the audio it produced. Individual windows include queue
refills and waits. Compare whole takes using the sum of wall_ms minus
the sum of blocks times 128,000 / 32,728. The queue status alone cannot
explain the audible result. The log has no recording of the speakers.

## Studio 4 preflight

In Azahar, a temporary script swept both XY axes, played successive
notes and added a second and third held key on patches 01 and 05, first
solo and twice over the same loop. Both runs fed a fixed 96% load into
the unison safeguard to exercise the mode used in the busiest console
windows. The worker scheduler used measured timing. The interactive
build uses measured load throughout.

| Azahar | Blocks | Pad changes | Custom / budget | Total / budget | Late | FPS |
|---|---:|---:|---:|---:|---:|---:|
| [Studio 3](azahar-before.csv) | 8,848 | 1,418 | 7.06% | 30.61% | 0 | 59.7 |
| [Studio 4](azahar-after.csv) | 8,852 | 1,413 | 5.88% | 29.48% | 0 | 59.7 |

The higher worker ceiling was available for 4,462 dispatched blocks.
Azahar's per-core timing differs from the console's. Check the actual
core loads, waits, frame rate, audio duration and distortion on hardware.

The host comparison rendered 11 stock patches, 100 seeded rolls and five
captured patches through both handheld renderers. Simulated pressure rose
during the held chord and fell before release. All 7,602,176 mono bus
samples matched. Song data, patches, PCM and scripted ROMs remain private.
