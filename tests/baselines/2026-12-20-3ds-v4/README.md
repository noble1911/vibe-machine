# Vibe Perf V4 on 3DS, 20 December 2026

[First complete run](v4-001.csv) and [second complete run](v4-003.csv) each covered 29 scenarios. The intervening file v4-002.csv contained only the header and was excluded. Each run used the core 1 worker with the same 65% allowance, 32,728 Hz sample rate and 128-frame blocks as [V3.1](../2026-12-20-3ds-v3.1/README.md). The CSV does not identify the console model. The card's V4 executable matched the [tested build](../2026-12-20-host-v4/README.md) from commit `3864b2f` with SHA-256 `4bc1c99f9343d92e26080df86626bf823e209773cbdecc0c9dc24d88e8d8712e`.

## Audio

Late blocks fell from 203 and 207 to 48 and 48. Across 89,088 blocks per build, that is 410 to 96 (0.460% to 0.108%), a 76.6% reduction. Mean and 99th-percentile block times improved in all 29 scenarios in each paired comparison. V4 recorded zero worker stalls and no empty queue observations across 71,320 DSP callbacks and 60,923 refill checks. The minimum observed queue depth was three buffers in both builds. A missed 3.911 ms deadline can be absorbed by queued audio. These samples cannot establish whether any clicks were audible.

| V4 block group | Blocks | Late | Late share within group |
|---|---:|---:|---:|
| At least one note start | 2,070 | 80 | 3.865% |
| Releases only | 578 | 2 | 0.346% |
| First event-free block after a note event | 2,648 | 1 | 0.038% |
| Other blocks | 83,792 | 13 | 0.016% |

All 44 late triple-synth blocks coincided with note starts. Of 26 such blocks for each synth, 25 were late for JUNO and 19 for DX7. None of the 48 release-only blocks for those two tests ran late. V3.1 had no event labels, so we cannot assign its misses to individual groups.

| Scenario | Mean at note start | Mean steady | Event handling at start | Event handling steady | Core 0 render at start | Core 0 render steady |
|---|---:|---:|---:|---:|---:|---:|
| juno_three | 4145.4 | 2852.0 | 770.1 | 31.2 | 2743.9 | 2164.8 |
| dx7_three | 3971.7 | 3067.2 | 761.8 | 31.9 | 2617.3 | 2353.7 |
| mix_all | 3465.0 | 3114.7 | 332.0 | 33.1 | 1102.8 | 1041.7 |
| all_3d | 3527.5 | 3154.7 | 328.6 | 33.0 | 1136.0 | 1050.2 |

Times above are microseconds per block, weighted by each group's block count. For the next experiment, separate note dispatch, AMY delta execution and first-block oscillator rendering. Both event handling and rendering take longer on chord starts. The group means cannot establish which stage pushed an individual block over budget.

## Effects and display

The five scenarios that had slower desktop medians (mix, crush, tone, echo and sweep) all ran faster overall on the console. The extra block time for SWEEP above the dry mix with shots fell from 257 to 150 microseconds. Echo's incremental cost stayed near 36?37 microseconds. The gains include shared engine changes.

All six visual scenarios submitted more frames. The heaviest stereo scene still produced only 4.82 frames per second in both runs. The MIX page took about 81 ms of wall time per frame and the two top views together took about 108 ms. These intervals include audio preemption. Compare each screen's drawing work in a separate test before attributing the delay to graphics alone.

| Scene | V3.1 FPS | V4 FPS | V4 left ms | V4 right ms | V4 bottom ms |
|---|---:|---:|---:|---:|---:|
| dry_ui | 12.64/12.64 | 15.30/15.30 | 19.0 | 0.0 | 30.9 |
| dry_3d | 8.48/8.48 | 11.65/11.65 | 19.1 | 19.3 | 29.4 |
| fx_ui | 6.50/6.65 | 9.48/9.48 | 32.7 | 0.0 | 53.6 |
| fx_3d | 4.82/4.82 | 6.82/6.65 | 38.2 | 35.6 | 54.1 |
| all_ui | 3.83/3.83 | 6.49/6.32 | 53.2 | 0.0 | 82.8 |
| all_3d | 2.83/2.66 | 4.82/4.82 | 58.1 | 50.0 | 81.0 |

## All scenarios

Times are in microseconds. Means combine the two runs with equal weight. Paired entries show each run in order. V4 adds timing probes, and the results measure the combined changes. See [test procedure and timing definitions](../../PERF.md).

| Scenario | V3.1 mean | V4 mean | Change | V3.1 p99 | V4 p99 | V3.1 late | V4 late |
|---|---:|---:|---:|---:|---:|---:|---:|
| idle | 762.4 | 616.9 | -19.1% | 850.06/857.91 | 708.73/707.89 | 0/0 | 0/0 |
| drums | 1022.2 | 908.3 | -11.1% | 1242.26/1234.46 | 1114.76/1119.23 | 0/0 | 0/0 |
| shots | 1182.1 | 1022.2 | -13.5% | 1350.62/1360.45 | 1130.36/1131.89 | 0/0 | 0/0 |
| tape4 | 1368.1 | 1218.0 | -11.0% | 1529.26/1528.43 | 1361.63/1362.38 | 0/0 | 0/0 |
| sampler_8s | 1123.0 | 1004.7 | -10.5% | 1266.61/1268.43 | 1117.16/1125.34 | 0/0 | 0/0 |
| juno_note | 1361.3 | 1226.5 | -9.9% | 1564.06/1562.86 | 1410.72/1409.43 | 0/0 | 0/0 |
| juno_chord | 1726.5 | 1547.2 | -10.4% | 2124.52/2120.62 | 1869.57/1871.49 | 0/0 | 0/0 |
| juno_three | 3001.7 | 2867.0 | -4.5% | 4236.97/4272.18 | 3640.33/3615.35 | 25/25 | 12/13 |
| dx7_note | 1317.9 | 1172.8 | -11.0% | 1535.21/1553.69 | 1350.76/1349.74 | 0/0 | 0/0 |
| dx7_chord | 1674.8 | 1561.8 | -6.8% | 2234.13/2244.27 | 1796.09/1813.88 | 0/0 | 0/0 |
| dx7_three | 3184.7 | 3082.6 | -3.2% | 5145.49/5244.53 | 3844.37/3833.30 | 25/25 | 10/9 |
| mix | 1961.2 | 1876.0 | -4.3% | 2733.75/2670.63 | 2438.78/2478.00 | 0/0 | 0/0 |
| mix_shots | 2073.4 | 1990.3 | -4.0% | 2878.36/2892.61 | 2446.28/2522.95 | 0/0 | 0/0 |
| mix_fx | 2967.8 | 2781.5 | -6.3% | 3791.12/3772.25 | 3239.30/3212.10 | 13/13 | 0/0 |
| mix_all | 3320.7 | 3128.3 | -5.8% | 4154.61/4137.54 | 3577.23/3580.85 | 24/24 | 0/1 |
| no_sends | 2004.6 | 1920.0 | -4.2% | 2917.70/2922.63 | 2516.86/2505.07 | 0/0 | 0/0 |
| drive | 2256.4 | 2173.3 | -3.7% | 3078.86/3100.71 | 2608.75/2549.76 | 0/0 | 0/0 |
| crush | 2163.9 | 2087.1 | -3.5% | 3000.00/2983.20 | 2524.02/2575.78 | 0/0 | 0/0 |
| tone | 2203.2 | 2123.6 | -3.6% | 3065.77/3007.59 | 2715.20/2688.29 | 0/0 | 0/0 |
| echo | 2109.3 | 2026.9 | -3.9% | 2901.94/2917.92 | 2524.17/2444.32 | 0/0 | 0/0 |
| reverb | 2307.0 | 2229.4 | -3.4% | 3144.14/3133.86 | 2778.21/2740.57 | 0/0 | 0/0 |
| sweep | 2330.8 | 2140.0 | -8.2% | 3156.15/3153.71 | 2498.67/2523.13 | 0/0 | 0/0 |
| dry_repeat | 2072.9 | 1991.7 | -3.9% | 2937.68/2897.48 | 2595.09/2612.83 | 0/0 | 0/0 |
| dry_ui | 2142.5 | 2053.2 | -4.2% | 3203.36/3247.53 | 2811.01/2800.92 | 2/2 | 0/0 |
| dry_3d | 2125.8 | 2055.1 | -3.3% | 3214.84/3144.78 | 2922.70/2809.09 | 1/1 | 0/0 |
| fx_ui | 3002.1 | 2828.7 | -5.8% | 3868.09/3859.95 | 3483.18/3482.80 | 13/15 | 2/4 |
| fx_3d | 3004.5 | 2835.1 | -5.6% | 4090.47/4022.77 | 3540.34/3556.66 | 16/16 | 4/1 |
| all_ui | 3342.9 | 3164.2 | -5.3% | 4152.14/4135.27 | 3861.36/3866.91 | 38/38 | 9/9 |
| all_3d | 3347.7 | 3169.2 | -5.3% | 4183.08/4283.84 | 3897.12/3875.43 | 46/48 | 11/11 |
