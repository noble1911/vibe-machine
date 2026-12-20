# Vibe Perf V2 hardware results

Both runs completed all 29 scenarios with a 65% core 1 allowance and no recovered worker jobs. The console model is not recorded in the CSV. The verified executable SHA-256 was `e7defdb8df43709a925389f6ae746db9e62a13b277f5f7c9e1c1181572574451`. [Run 1](v2-001.csv) and [run 2](v2-002.csv) each measured 1,536 blocks per case.

## What limited the full mix

The full mix submitted only 8 and 9 normal frames and 5 stereo frames per run over roughly six seconds. This is consistent with the high-priority audio thread leaving little time to draw. These are measured frame submissions in the scripted MIX benchmark. Real song editing, input and file activity were outside the test.

Across 71,357 recorded callbacks, neither run reported an empty queue. The minimum depth before any refill pass was two buffers. The older staggered counter still flagged 96 / 96 passes in the stereo full mix. Refill flags and block overruns do not count audible dropouts. A brief gap between observations remains possible.

Block budget is 3,911 microseconds. The subtotal adds the meter/scope time and a quarter of the per-buffer cache flush and submit time to the timed block. These are elapsed times including possible waits. The subtotal estimates timing pressure and excludes some overhead. It is not a CPU utilisation measurement.

| Scenario | Block us | Meter us | Submit us per block | Subtotal us | Late blocks, runs 1 / 2 | FPS, runs 1 / 2 |
|---|---:|---:|---:|---:|---:|---:|
| dry_repeat | 2078.4 | 28.2 | 217.7 | 2324.3 | 0 / 0 | static |
| dry_ui | 2162.8 | 28.9 | 230.2 | 2421.9 | 1 / 1 | 12.49 / 12.31 |
| dry_3d | 2144.0 | 29.2 | 251.9 | 2425.1 | 3 / 2 | 8.48 / 8.48 |
| mix_fx | 3353.0 | 28.4 | 234.1 | 3615.5 | 24 / 24 | static |
| fx_ui | 3386.5 | 28.8 | 265.6 | 3680.9 | 41 / 42 | 3.49 / 3.49 |
| fx_3d | 3386.0 | 28.6 | 245.2 | 3659.8 | 42 / 45 | 2.66 / 2.50 |
| mix_all | 3697.6 | 29.1 | 178.6 | 3905.3 | 148 / 146 | static |
| all_ui | 3716.9 | 28.5 | 186.5 | 3931.9 | 167 / 168 | 1.33 / 1.48 |
| all_3d | 3715.1 | 28.8 | 185.8 | 3929.7 | 160 / 161 | 0.83 / 0.83 |

## Isolated controls

Changes from mix_shots in microseconds per block, averaged over both runs. Each effect was applied separately across the same arrangement. The mixer hook is included in mixdown. Crush was absent from the combined effects test.

| Control | Total change | Hook change | FX stage change | Budget points |
|---|---:|---:|---:|---:|
| drive | +574.0 | +571.7 | +0.1 | +14.68 |
| crush | +456.1 | +435.5 | +0.1 | +11.66 |
| sweep | +256.6 | -10.4 | +275.0 | +6.56 |
| reverb | +231.9 | -4.7 | +0.1 | +5.93 |
| tone | +124.5 | +2.6 | -0.1 | +3.18 |
| echo | +34.7 | +3.4 | -0.1 | +0.89 |
| no_sends | -64.7 | -76.2 | +0.1 | -1.65 |
| dry_repeat | -2.8 | +2.0 | +0.0 | -0.07 |
| mix_fx | +1271.8 | +591.4 | +269.7 | +32.52 |

## Fixed work

Idle means an empty running sequence. The stage timers are in microseconds per block. Some locks and bookkeeping fall between timers.

| Stage | Mean us |
|---|---:|
| wait | 29.7 |
| merge | 99.9 |
| events | 28.0 |
| split | 55.7 |
| render0 | 205.0 |
| mixdown | 280.2 |
| transport_tape | 31.5 |
| punch | 16.5 |
| fx | 9.5 |
| tail | 5.2 |

## Comparison with the original runs

V2 adds timing probes. Small differences can include instrumentation and scheduler noise. The graphics cases have no V1 equivalent.

| Scenario | V1 mean us | V2 mean us | V2 late blocks, runs 1 / 2 |
|---|---:|---:|---:|
| idle | 755.3 | 778.3 | 0 / 0 |
| drums | 1008.9 | 1040.2 | 0 / 0 |
| shots | 1157.1 | 1197.4 | 0 / 0 |
| tape4 | 1359.9 | 1384.8 | 0 / 0 |
| sampler_8s | 1101.9 | 1134.6 | 0 / 0 |
| juno_note | 1338.1 | 1373.9 | 0 / 0 |
| juno_chord | 1700.7 | 1743.7 | 0 / 0 |
| juno_three | 2958.7 | 3020.8 | 25 / 25 |
| dx7_note | 1296.9 | 1330.0 | 0 / 0 |
| dx7_chord | 1652.3 | 1694.9 | 0 / 0 |
| dx7_three | 3142.4 | 3211.3 | 25 / 25 |
| mix | 1933.7 | 1977.2 | 0 / 0 |
| mix_shots | 2034.6 | 2081.2 | 0 / 0 |
| mix_fx | 3295.3 | 3353.0 | 24 / 24 |
| mix_all | 3664.6 | 3697.6 | 148 / 146 |

## Recommended next experiment

Keep the core allowance and score fixed. Profile the cache flush and queue handoff separately. On the drive/crush path, test skipping the mono tape copy when the keep mask is clear. Then isolate a drive-only implementation. Compare p99 timing, queue observations and submitted frames against these runs. Check sample output, isolated strip recording and tape bounce for regressions. The complete drive delta includes the sound effect itself, so it is an upper bound on the cost in this arrangement, not a savings prediction.
