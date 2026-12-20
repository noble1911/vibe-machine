# Vibe Perf V6 on 3DS, 20 December 2026

V6 missed **10 and 7 deadlines**, down from 24 and 19 on [V5](../2026-12-20-3ds-v5/README.md). Triple JUNO met every deadline. The heaviest stereo mix submitted **6.82 FPS** in each run, up from 5.16. Keep the V6 changes and check dense note starts with both screens active in the regular app.

[Run 1](v6-001.csv) and [run 2](v6-002.csv) each completed all 29 scenarios at 32,728 Hz and 128 frames per block. The worker ran on core 1 with the same 65% allowance as V5. The event group counts, 1,536 timed blocks per case and 3,911.02 microsecond deadline all matched. The CSV omits the console model. The executable on the SD card matched the [preflight build](../2026-12-20-host-v6/README.md) from `31c4f88` with SHA-256 `d5c19a6873469ea221128d94d31e44dc25c601adcf5eb2739b9d6aacce5db7dd`.

## Audio

Late blocks fell from 43 to 17 per 89,088 timed blocks (0.048% to 0.019%), a **60.5% reduction**. The same workloads recorded 96 misses on [V4](../2026-12-20-3ds-v4/README.md) and 410 on [V3.1](../2026-12-20-3ds-v3.1/README.md). Each build has different timing probes.

Both V6 means were lower than both V5 means in every scenario. The overall mean fell 3.27%, from 2,035.58 to 1,968.95 microseconds, reversing V5's small increase. The average of the two per-run p99 values improved in 28 of 29 cases. Idle rose by 2.7 microseconds.

Every non-idle case produced audio. Both runs had zero worker stalls, zero empty queue observations across 71,318 DSP callbacks and 62,203 refill checks, and a minimum observed depth of three ready buffers. Queued audio can cover a late block. The measurements cannot establish whether any glitches were audible.

| Block group | Blocks per build | V5 late | V6 late |
|---|---:|---:|---:|
| At least one note start | 2,070 | 27 | 15 |
| Releases only | 578 | 3 | 0 |
| First event-free block after a note event | 2,648 | 0 | 0 |
| Other blocks | 83,792 | 13 | 2 |

### Note starts

Each row covers both runs. Times are microseconds per block containing at least one note start.

| Scenario | Starts | V5 late | V6 late | V5 mean | V6 mean | V5 core 0 render | V6 core 0 render |
|---|---:|---:|---:|---:|---:|---:|---:|
| juno_three | 26 | 13 | 0 | 3943.3 | 3403.4 | 2756.8 | 2242.0 |
| dx7_three | 26 | 0 | 1 | 3698.0 | 3695.5 | 2636.4 | 2640.2 |
| mix_all | 98 | 0 | 1 | 3431.4 | 3379.7 | 1107.0 | 1046.3 |
| fx_3d | 98 | 3 | 2 | 3159.6 | 3110.8 | 1118.6 | 1077.3 |
| all_ui | 98 | 6 | 3 | 3473.4 | 3420.1 | 1127.9 | 1060.5 |
| all_3d | 98 | 4 | 8 | 3489.8 | 3483.8 | 1137.8 | 1077.7 |

Triple JUNO's average attack time fell 13.7%. Core 0 rendering accounted for about 515 of the 540 microseconds saved per start. The slowest block was 3,734.23 microseconds, leaving 176.79 microseconds before the deadline. The desktop result for the whole attack block had been mixed.

Two static cases went from zero misses to one each. Triple DX7 exceeded the deadline by 135 microseconds in run 2. Its late attack spent 2,918 microseconds rendering on core 0, compared with 2,629 on timely starts. The estimated oscillator weights were 48 and 24 on the two cores in both groups. The static full mix exceeded the deadline by 45 microseconds in run 1, with higher dispatch, AMY execution and rendering times. Both cases improved their mean and p99. One miss in each case warrants monitoring over more sessions.

### Stereo mix

The six live scenes accounted for 15 of 17 misses, down from 30 of 43 on V5. In the heaviest scene, `all_3d`, total misses fell from 15 to 9, yet **late starts increased from 4 to 8** of 98. The increase was present in both trials (3 to 5 and 1 to 3). Release misses fell from three to zero and other misses from eight to one.

| V6 full stereo mix | Timely starts (90) | Late starts (8) |
|---|---:|---:|
| Sequencer dispatch (us) | 218.6 | 489.7 |
| AMY delta execution (us) | 72.7 | 180.0 |
| Core 0 render (us) | 1059.0 | 1287.6 |
| Core 0 oscillator weight | 14.0 | 14.0 |
| Core 1 oscillator weight | 16.1 | 16.4 |

These means use count-weighted totals from each run, subtracting late contributions to estimate the timely group. The core 0 weight was the same in both groups. Dispatch, AMY execution and rendering all took longer on late starts. A useful next test would time each stage against the number of notes and pending events at that step. Current measurements cannot distinguish denser chord steps from scheduling delays or attribute a miss to one drawing call.

## Graphics

All six scenes submitted more frames in both runs. The MIX cache was available on 934 of 934 measured frames. Paired FPS entries show each run separately. Times are wall milliseconds per frame weighted by submitted frames and include audio preemption. The top time sums both views when stereo is enabled.

| Scene | V5 FPS | V6 FPS | V5 top ms | V6 top ms | V5 bottom ms | V6 bottom ms | V5 late | V6 late |
|---|---:|---:|---:|---:|---:|---:|---:|---:|
| dry_ui | 18.63/18.96 | 21.62/21.29 | 17.9 | 15.9 | 21.4 | 15.3 | 0 | 0 |
| dry_3d | 13.48/13.48 | 15.97/15.97 | 38.7 | 30.0 | 18.6 | 15.9 | 0 | 0 |
| fx_ui | 11.81/11.81 | 13.97/13.64 | 32.0 | 25.4 | 32.4 | 28.4 | 1 | 0 |
| fx_3d | 8.15/8.15 | 9.82/10.15 | 68.8 | 51.7 | 35.1 | 29.5 | 3 | 2 |
| all_ui | 7.65/7.49 | 9.65/9.65 | 53.7 | 41.5 | 59.3 | 40.9 | 11 | 4 |
| all_3d | 5.16/5.16 | 6.82/6.82 | 117.0 | 87.9 | 56.8 | 37.9 | 15 | 9 |

The full stereo mix submitted 41 frames per trial, up from 31, for a 32.2% FPS gain. At 6.82 FPS this is still roughly 147 ms between submissions. Note bursts were the largest top-screen layer at 41.7 ms across both eyes, about 47% of top time. Controls and other overlays took 27.8 ms, the backdrop 14.5 ms and the waveform 4.0 ms. The scripted test excludes actual touch input, saving and SD streaming.

## All scenarios

Times are microseconds per block. Means combine the two runs with equal weight. Percentiles and late counts show each run separately. See the [test procedure and comparison command](../../PERF.md).

| Scenario | V5 mean | V6 mean | Change | V5 p99 | V6 p99 | V5 late | V6 late |
|---|---:|---:|---:|---:|---:|---:|---:|
| idle | 619.4 | 615.9 | -0.56% | 701.36/711.87 | 709.47/709.18 | 0/0 | 0/0 |
| drums | 914.6 | 904.7 | -1.08% | 1132.57/1117.41 | 1127.13/1103.29 | 0/0 | 0/0 |
| shots | 1026.6 | 1020.4 | -0.60% | 1134.69/1137.80 | 1125.59/1131.32 | 0/0 | 0/0 |
| tape4 | 1224.8 | 1216.9 | -0.65% | 1377.11/1370.59 | 1362.37/1362.65 | 0/0 | 0/0 |
| sampler_8s | 1011.5 | 999.7 | -1.16% | 1149.79/1142.98 | 1136.74/1130.24 | 0/0 | 0/0 |
| juno_note | 1229.2 | 1155.8 | -5.97% | 1413.84/1408.48 | 1357.75/1345.07 | 0/0 | 0/0 |
| juno_chord | 1575.6 | 1379.1 | -12.47% | 1857.22/1860.31 | 1768.31/1734.60 | 0/0 | 0/0 |
| juno_three | 2861.1 | 2456.2 | -14.15% | 3621.43/3634.24 | 3085.63/3062.72 | 6/7 | 0/0 |
| dx7_note | 1184.5 | 1170.8 | -1.15% | 1357.61/1364.86 | 1355.08/1359.38 | 0/0 | 0/0 |
| dx7_chord | 1573.1 | 1558.3 | -0.94% | 1784.23/1781.31 | 1777.24/1776.80 | 0/0 | 0/0 |
| dx7_three | 3096.1 | 3085.5 | -0.34% | 3533.16/3569.06 | 3519.91/3555.96 | 0/0 | 0/1 |
| mix | 1880.3 | 1814.2 | -3.52% | 2382.64/2445.69 | 2217.42/2204.42 | 0/0 | 0/0 |
| mix_shots | 1997.0 | 1935.1 | -3.10% | 2471.10/2427.64 | 2390.33/2313.22 | 0/0 | 0/0 |
| mix_fx | 2788.5 | 2713.9 | -2.68% | 3120.49/3149.39 | 3057.44/3064.57 | 0/0 | 0/0 |
| mix_all | 3133.1 | 3067.7 | -2.09% | 3523.00/3512.01 | 3427.24/3473.48 | 0/0 | 1/0 |
| no_sends | 1927.6 | 1859.1 | -3.55% | 2467.81/2426.29 | 2291.04/2287.39 | 0/0 | 0/0 |
| drive | 2177.3 | 2119.2 | -2.67% | 2540.49/2539.38 | 2416.83/2422.89 | 0/0 | 0/0 |
| crush | 2094.2 | 2030.9 | -3.02% | 2499.97/2458.76 | 2343.01/2379.89 | 0/0 | 0/0 |
| tone | 2128.3 | 2065.1 | -2.97% | 2665.76/2642.05 | 2399.39/2398.39 | 0/0 | 0/0 |
| echo | 2034.9 | 1973.3 | -3.02% | 2487.46/2533.20 | 2308.14/2462.91 | 0/0 | 0/0 |
| reverb | 2236.2 | 2175.9 | -2.70% | 2734.55/2634.64 | 2535.49/2564.44 | 0/0 | 0/0 |
| sweep | 2145.9 | 2086.5 | -2.77% | 2554.83/2531.70 | 2447.96/2435.66 | 0/0 | 0/0 |
| dry_repeat | 1998.7 | 1934.1 | -3.23% | 2455.18/2514.92 | 2291.35/2258.39 | 0/0 | 0/0 |
| dry_ui | 2072.1 | 2001.5 | -3.41% | 2734.46/2777.36 | 2669.58/2617.27 | 0/0 | 0/0 |
| dry_3d | 2071.1 | 2000.2 | -3.42% | 2803.52/2759.63 | 2675.54/2638.40 | 0/0 | 0/0 |
| fx_ui | 2837.6 | 2772.5 | -2.29% | 3512.41/3532.06 | 3416.80/3407.61 | 0/1 | 0/0 |
| fx_3d | 2846.4 | 2775.3 | -2.50% | 3550.93/3541.98 | 3434.74/3535.15 | 2/1 | 0/2 |
| all_ui | 3169.8 | 3102.6 | -2.12% | 3821.96/3801.57 | 3737.50/3726.69 | 7/4 | 3/1 |
| all_3d | 3176.4 | 3108.9 | -2.12% | 3843.28/3832.88 | 3781.23/3735.31 | 9/6 | 6/3 |
