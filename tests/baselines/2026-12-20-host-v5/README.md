# Vibe Perf V5 preflight, 20 December 2026

Console executable from `95f207d`, SHA-256 `11466d132a6bf6b5310e8c4c7a462cc795a271bfbb5544d9fc40ef2013a0db8b`. A second build from a clean archive of that commit produced the same bytes. [CI](https://github.com/noble1911/vibe-machine/actions/runs/50678281347) passed the host probes, 3DS, CIA and Android jobs. Use the [V4 hardware runs](../2026-12-20-3ds-v4/README.md) as the console reference.

## Note handling

The bank probe compares upstream AMY with the generated dual-core build and fast sequencer path. The ordered event data and PCM matched byte for byte across all 256 patches, including note steals, delayed notes and retriggers. The dual-core comparison also matched all 384,000 samples after accounting for the pipeline delay.

The [desktop measurements](measurements.csv) cover ten alternating V4 and V5 pairs on Windows with GCC 15.3.0 under MSYS2. The audio comparison used the V5 event timers before the graphics cache counter was added. Each test averages event handling over 13 attack and 12 release blocks, weighted by count. The table shows the median across runs in microseconds. Whole-block means cover all 1,536 timed blocks in a scenario.

| Scenario | Measurement | V4 | V5 | Change | Faster pairs |
|---|---|---:|---:|---:|---:|
| Triple JUNO | Event handling on note blocks | 7.078 | 6.118 | −13.6% | 10/10 |
| Triple DX7 | Event handling on note blocks | 7.553 | 5.881 | −22.1% | 10/10 |
| Triple JUNO | Whole block | 22.87 | 23.25 | +1.7% | 3/10 |
| Triple DX7 | Whole block | 25.35 | 25.21 | −0.6% | 7/10 |

Both event paths took less time in every pair. The host sink runs without a DSP quota or graphics, and the whole-block results were mixed. Check the actual 3DS for missed deadlines and queue depth in both runs.

## MIX page

An isolated Azahar test rendered 14 fixed scenes with the same controls and background. The cached output matched the V4 bottom framebuffer pixel for pixel for all nine themes, two drag positions, release, solo and mute. Forcing texture allocation to fail also produced the V4 images. Median wall time to draw the bottom page after warm-up fell from 1,868,830 to 1,199,889 emulated ticks (35.8%). This test excludes audio preemption and frame sync.

The first frame after each scene change also matched. The full Azahar run completed 29 scenarios with the cache available for all 1,563 measured MIX frames. The emulator has a separate SD profile and its CSV is excluded from the hardware results.

For [the console test](../../PERF.md), check the cache frame counts as well as the bottom-screen time, submitted FPS and late blocks. The benchmark keeps the controls stationary. A separate hands-on check with the real app is still needed before release.
