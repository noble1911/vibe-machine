# Vibe Perf V7 preflight, 20 December 2026

The 3DS executable from `469f400` is 1,374,260 bytes. The working build, clean archive build and SD card copy all matched SHA-256 `62e840551bd0cfb8520aef304b342f45fb0e462db694ad11b40377feff34962d`. The regular 3DS app also built from that archive. See the [console procedure](../../PERF.md) and [V6 hardware reference](../2026-12-20-3ds-v6/README.md).

## Audio

The sequenced note shortcut and upstream AMY produced identical queue entries and PCM across the 256 bank patches and the new sampler and drum cases. The 3,685,852-byte comparison includes sampler slices sharing a pitch, retriggers, a two-voice open hat cut off by a closed hat, and drum hits following sampler notes. The dual-core checks matched all 384,000 samples with fixed and moving splits and after the one-block pipeline delay.

The first desktop suite run flagged SEA MONSTER in the relative loudness check. It measured 1,034 against a reference minimum of 1,345, just below 80% of that minimum. On five standalone reruns the reference minimum was 1,239 to 1,241 and SEA MONSTER measured 1,040 to 1,052. All five and a second full suite run passed. The normal host core probe compiles identical engine code for V6 and V7, verified by comparing preprocessor output. It excludes the sequenced note shortcut. The cause of the first variation is unresolved. No levels or thresholds changed.

The [desktop trials](measurements.csv) alternated which build ran first in ten Windows pairs. Each cell shows the median of ten run means in microseconds. Each scenario measured 1,536 blocks. The suite mean gives equal weight to all 23 scenarios. The sampler has one attack block per run, drums and the full mix have 49 each, and each triple synth has 13.

| Scenario | Timer | V6 | V7 | Change | Faster pairs |
|---|---|---:|---:|---:|---:|
| All scenarios | Whole block | 26.877 | 26.648 | -0.9% | 5/10 |
| Drums | Dispatch at attack | 2.950 | 1.770 | -40.0% | 10/10 |
| Drums | Whole attack block | 18.115 | 16.390 | -9.5% | 7/10 |
| Sampler | Dispatch at attack | 3.500 | 1.800 | -48.6% | 8/10 |
| Sampler | Whole attack block | 21.650 | 16.250 | -24.9% | 7/10 |
| Full mix | Dispatch at attack | 5.245 | 3.235 | -38.3% | 10/10 |
| Full mix | Whole attack block | 44.885 | 41.510 | -7.5% | 8/10 |
| Full mix | Whole block | 37.810 | 37.220 | -1.6% | 7/10 |
| Triple JUNO | Whole attack block | 32.850 | 35.810 | +9.0% | 3/10 |
| Triple DX7 | Whole attack block | 39.355 | 39.555 | +0.5% | 7/10 |

Dispatch improved in every full-mix pair. The overall suite result is mixed and the triple JUNO attack regression needs checking on hardware. In the full mix, both host and emulator measured 13 pitched attack blocks averaging nine note starts and 66 pending AMY deltas each. A further 36 rhythm blocks had 48 starts and 72 pending deltas in total. Compare the two groups separately on the console.

## Display

The isolated Azahar test used the same fixed waveform, drum and chord bursts, eye shifts and nine themes as V6. The [per-eye timings](top.csv) include 222 views per build. These means cover both eyes as separate observations over frames 18 through 109. They exclude audio, frame sync and the bottom screen.

| Layer | V6 ticks | V7 ticks | Change |
|---|---:|---:|---:|
| Backdrop | 197,117 | 139,940 | -29.01% |
| Scope | 62,667 | 62,667 | 0.00% |
| Bursts | 506,620 | 481,035 | -5.05% |
| Controls and overlays | 322,646 | 320,815 | -0.57% |
| Total per eye | 1,089,050 | 1,004,458 | -7.77% |

All 46 sampled top-screen views matched V6 byte for byte. Both MIX drawing paths matched the 14 reference scenes, including dragging, release, solo, mute and theme changes. A native geometry check also matched 24,855,840 bytes of triangle and line data for rings, blobs, striped and dotted triangles and squiggles at fixed and moving phases. That check used the shared drawing path. The emulator frames exercise the 3DS circle triangulation.

The complete Azahar run at a 200% speed limit finished all 29 scenarios. Every non-idle case produced a signal. There were no worker stalls, empty queue observations or late blocks. The minimum observed queue depth was three ready buffers and the MIX cache was available on all 1,954 frames. See the [two console runs](../2026-12-20-3ds-v7/README.md) for hardware performance. Neither test can establish audible playback quality.
