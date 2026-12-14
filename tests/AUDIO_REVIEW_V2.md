# 3DS mixer, effects and fixed processing review

## What the two hardware runs establish

Each audio block has **3,911 microseconds**. Adding the combined effects to the same arrangement costs **1,261 microseconds**, or 32.2% of the block budget. Just under half of that increase occurs inside Vibe Machine's mixer hook. Keep the measured 65% core 1 allowance while investigating this. Both runs started a worker and recorded zero recovered worker jobs.

The table averages the [two V1 hardware runs](baselines/2026-12-14-3ds-audio/README.md). Times are microseconds per block, rounded independently. The hook is part of mixdown. The three columns after total partition elapsed time without summing concurrent core work.

| Workload | Total | Mixer hook | Rest of mixdown | Outside mixdown |
|---|---:|---:|---:|---:|
| Empty running pattern | 755 | 101 | 174 | 480 |
| Triple Juno | 2,959 | 195 | 228 | 2,536 |
| Triple DX7 | 3,142 | 205 | 257 | 2,680 |
| Mixed parts, drums and SHOTS | 2,035 | 388 | 285 | 1,362 |
| Same with effects | 3,295 | 977 | 702 | 1,616 |
| Same with effects and tape | 3,665 | 977 | 712 | 1,975 |

The last row leaves only **246 microseconds** on average before the block deadline. It exceeded the deadline 93 times across 3,072 measured blocks. Scope and level metering, DSP submission and the normal graphics workload are outside the V1 block timer. The repeated three-part synth cases have a different profile. Their mixer hooks cost about 0.2 ms and they still miss deadlines. Improving the mixer alone may not solve those peaks.

## Findings and experiments

1. **Drive and crush.** In [mixer.c](../source/mixer.c), ordinary strips use fixed-point gain, pan and sends. Either drive or crush switches the whole active strip to floating point. That path always writes the tape's mono copy, even when the keep mask is clear. Drive clamps and applies a cubic knee per sample. Crush also quantises with division and rounding. Compare V2 `drive` and `crush` individually against `mix_shots`. The first low-risk optimisation to evaluate is gating mono writes on the keep mask, with a regression test for isolated strip recording and bounce. V1 combined effects enabled drive and left crush off.
2. **Effect sends.** Normal parts send at full strength even when the engine sets the return levels to zero. SHOTS has unequal sends, which can require a second accumulation buffer. The master hook copies the dry send so return processing can subtract it later. Compare `no_sends` with `mix_shots` and verify sound levels match. If the difference is material, test bypassing unused sends with explicit coverage for return automation, effect wake-up and tails. Return silence and empty input are distinct conditions.
3. **EQ and global effects.** AMY processes non-flat tone on each bus before the hook. Echo and reverb have separate return buses, and the hook already sleeps unfed tails after a quiet period. The master sweep runs later in [fx.c](../source/fx.c). Compare `tone`, `echo`, `reverb` and `sweep`. Look at mixdown minus hook as well as the dedicated master FX timer. Scheduling, shared work and altered signal levels prevent single-effect deltas from being strictly additive.
4. **Idle and fixed work.** The idle test runs an empty sequence with the pipeline active. About 480 microseconds of its 755 are outside mixdown. [engine.c](../source/engine.c) clears unused worker output, merges bus buffers and calls [amy_split_point_n](../source/amy_split.c) to count work and again to choose the split. AMY also clears bus buffers inside rendering. V2 separates waiting/clearing, merge, event processing, split and render. Investigate reuse of the count and avoiding a redundant merge only if measurements support it. Test transitions between single-core and dual-core blocks for stale audio.
5. **History maintenance.** Even with no active effect, [punch.c](../source/punch.c) writes two stereo histories and [fx.c](../source/fx.c) writes a third. These allow immediate capture of past audio. If costly, evaluate contiguous copies split at ring boundaries. Disabling the histories would break retrospective effects.
6. **Deadline diagnosis.** The legacy gap counter checks each buffer after any earlier buffer refills in the same pass. Four expensive refills can consume nearly an entire queue. A large wake interval can include that work. V2 adds snapshots before refilling and at DSP callbacks, distinct empty transitions, callback counts, and submission and refill timing. Compare these with p99 block times and the graphics cases. Confirm audible interruptions separately.

## Decision rule

Compare repeat runs on the same device. Use the gap between `dry_repeat` and `mix_shots` to gauge drift. Prioritise changes that lower p99 or empty-queue observations beyond that variation, retain correct sound and preserve recording. No production DSP algorithm or CPU quota was changed in V2. See [V2 instructions](PERF.md) for the score and timer boundaries.
