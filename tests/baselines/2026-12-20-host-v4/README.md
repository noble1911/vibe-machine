# Vibe Perf V4 preflight, 20 December 2026

The [two completed hardware runs](../2026-12-20-3ds-v4/README.md) now provide the console results for this build.

The console build came from `3864b2f`. Its SHA-256 is `4bc1c99f9343d92e26080df86626bf823e209773cbdecc0c9dc24d88e8d8712e`. A clean rebuild from the committed sources with the default build directory produced an identical binary. It requests the same 65% core 1 allowance as the [V3.1 hardware reference](../2026-12-20-3ds-v3.1/README.md).

## Paired desktop measurements

Both builds used the V4 harness from `3864b2f` with GCC 15.3.0 on Windows under MSYS2. The control used the source, Android shim and AMY preparation script from v0.5.3. Both used the pinned AMY submodule. Ten pairs each ran all 23 host scenarios, alternating which build ran first. The desktop sink runs at full speed without the console's DSP, UI or CPU quota.

The [per-run measurements](measurements.csv) are in execution order. For each triple-synth scenario, average the attack and release event times weighted by their respective block counts within each run, then take the median across runs. Whole-block timings include the rest of the audio engine. Small differences in these threaded tests can come from scheduling.

Median microseconds per block, with event timing restricted to the 25 blocks containing note events.

| Measurement | v0.5.3 control | V4 | Change |
|---|---:|---:|---:|
| Triple JUNO event handling | 22.153 | 7.237 | −67.3% |
| Triple DX7 event handling | 29.436 | 7.686 | −73.9% |
| Triple JUNO whole block | 24.345 | 23.075 | −5.2% |
| Triple DX7 whole block | 26.840 | 25.620 | −4.5% |
| Idle whole block | 4.165 | 3.685 | −11.5% |
| Full mix worker merge | 0.520 | 0.270 | −48.1% |
| Full mix whole block | 24.315 | 22.805 | −6.2% |
| SWEEP master FX stage | 0.950 | 0.895 | −5.8% |
| SWEEP whole block | 20.050 | 20.370 | +1.6% |
| Echo whole block | 19.920 | 20.795 | +4.4% |

Five of the 23 whole-block medians increased. Echo was the largest increase and was slower in seven pairs. SWEEP was slower in five. The other increases were mix, crush and tone (under 1.5% each). Check these against both hardware runs before deciding whether to keep the changes.

## Emulator check

Azahar 2127.1.1 completed all 29 scenarios with V4 and the original V3.1 executable in the same isolated profile. Both produced nonzero meter levels in every non-idle scenario and submitted frames in all six visual tests. The 21 identical meter readings included both triple synths. The largest absolute difference was 0.00561 for SWEEP. The meter is sampled every 64 blocks and cannot establish sample equality.

Neither emulator run recorded any late blocks or an empty queue. V3.1 missed 203 and 207 deadlines on the physical console, so emulator timings do not establish hardware performance.

## Correctness checks

- The bank comparison rendered all 256 patches in independent processes with the reference and batched note paths. It checked ordered event data and PCM including releases, retriggers, stolen voices, a queued future event and note delays. The two 3,673,088-byte outputs matched.
- The dual-core probe compared 384,000 samples with a single-core reference. Both moving the split and alternating worker and solo blocks matched, allowing for one block of pipeline latency.
- Comparing the release and V4 FX code with the same stereo input gave identical output at 32,728, 44,100 and 48,000 Hz. Each rate covered 1,956,750 frames in variable block sizes with overlapping effects, fades, full-scale inputs and history wraps.
- The shape comparison captured the vertices and colours of 607,388 triangles from circles, rings and blobs over 80 detail settings. The bytes matched the release.
- One Windows core probe run failed the relative loudness check for SEA MONSTER. Its RMS was 1,040 in both builds, but the quietest reference in that run measured 1,354 instead of about 1,239. Three more paired runs passed with the original thresholds, as did the full local suite and [CI](https://github.com/noble1911/vibe-machine/actions/runs/50670398065). The live threaded test has some run-to-run variation.

## What to check next

Run [the console procedure](../../PERF.md) twice. Pay particular attention to the 13 attack and 12 release blocks per triple-synth test. That count matches the 25 late blocks on V3.1 hardware. V3.1 did not label those late blocks, so the cause is still a hypothesis. Inspect the follow and steady groups as well as empty-buffer observations, audio quality and two-eye frame rate.
