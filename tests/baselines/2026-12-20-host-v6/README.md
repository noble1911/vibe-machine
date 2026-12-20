# Vibe Perf V6 preflight, 20 December 2026

The 3DS executable from `31c4f88` is 1,372,868 bytes. A clean build and the copy on the SD card matched SHA-256 `d5c19a6873469ea221128d94d31e44dc25c601adcf5eb2739b9d6aacce5db7dd`. The regular 3DS app also built from the clean archive. See the [console procedure](../../PERF.md) and [V5 hardware reference](../2026-12-20-3ds-v5/README.md).

## Audio

The host test suite passed. The queued data and PCM from all 256 patches matched upstream AMY byte for byte, including delayed notes, steals and retriggers. The dual-core probe matched all 384,000 samples for fixed and moving splits and for the pipeline after its one-block delay.

The [desktop trials](measurements.csv) alternated the order of V5 and V6 in ten pairs under Windows with MSYS2 GCC 15.3. Each row here gives the median of the ten run means in microseconds. Each run measured 1,536 blocks per scenario. The suite mean weights all 23 scenarios equally. The attack measurements cover 13 note starts in each triple-synth run.

| Scenario | Timer | V5 | V6 | Change | Faster pairs |
|---|---|---:|---:|---:|---:|
| All scenarios | Whole block | 27.896 | 27.229 | -2.4% | 10/10 |
| Triple JUNO | Whole block | 40.140 | 37.405 | -6.8% | 9/10 |
| Triple JUNO | Core 0 render at attack | 6.725 | 4.410 | -34.4% | 10/10 |
| Triple JUNO | Core 0 render in steady blocks | 18.260 | 15.775 | -13.6% | 10/10 |
| Triple JUNO | Whole attack block | 34.190 | 36.735 | +7.4% | 3/10 |
| Triple DX7 | Whole block | 41.205 | 41.905 | +1.7% | 5/10 |
| Triple DX7 | Whole attack block | 40.070 | 40.485 | +1.0% | 5/10 |
| Full mix | Whole block | 41.095 | 39.435 | -4.0% | 8/10 |

JUNO rendering on core 0 took less time in every pair. The overall JUNO attack block took longer in seven pairs and DX7 results were mixed. The host worker runs without the console's CPU allowance or DSP scheduling. Check whole attack blocks, oscillator weights, stalls and late counts on hardware before drawing conclusions.

## Display

An isolated Azahar test drove the scene clock with a fixed waveform, alternating eye shifts, drum and chord bursts, and all nine themes. The [per-eye timings](top.csv) are in emulated system ticks. The table averages both eyes as separate observations over frames 18 through 109, after the initial burst build-up. The test excludes audio, frame sync and bottom-screen drawing.

| Layer | V5 ticks | V6 ticks | Change |
|---|---:|---:|---:|
| Backdrop | 214,460 | 197,117 | -8.1% |
| Scope | 62,667 | 62,667 | 0.0% |
| Bursts | 634,468 | 506,620 | -20.2% |
| Controls and overlays | 476,182 | 322,646 | -32.2% |
| Total per eye | 1,387,777 | 1,089,050 | -21.5% |

All 46 captured eye views matched the reference framebuffer byte for byte. Both drawing paths for the MIX page matched the existing 14 reference scenes, including theme changes, dragging, release, solo and mute. These comparisons cover the sampled frames only.

The complete Azahar test passed all 29 scenarios with zero empty queue observations, zero worker stalls and the MIX cache available on 1,872 of 1,872 frames. The report validated the per-core weight totals and top layer sums. The emulator ran with a 200% speed limit. Its frame rates and deadlines are excluded from console comparisons.
