# Vibe Perf V5 on 3DS, 20 December 2026

V5 missed **24 and 19 audio deadlines**, down from 48 in each [V4 run](../2026-12-20-3ds-v4/README.md). The heaviest stereo scene improved from 4.82 to 5.16 FPS in both trials. Keep the note and MIX changes for the next round of testing. The two main areas left to investigate are audio timing with live graphics and rendering the first block of a JUNO chord.

[Run 1](v5-001.csv) and [run 2](v5-002.csv) each completed all 29 scenarios with 1,536 timed blocks each. Both runs used 32,728 Hz, 128-frame blocks, the core 1 worker and a confirmed 65% allowance. The configuration and event group counts match V4. The CSV omits the console model. The executable on the SD card matched the [preflight build](../2026-12-20-host-v5/README.md) from `95f207d` with SHA-256 `11466d132a6bf6b5310e8c4c7a462cc795a271bfbb5544d9fc40ef2013a0db8b`.

## Audio deadlines

Across 89,088 timed blocks per build, misses fell from 96 (0.108%) to 43 (0.048%), a **55.2% reduction**. [V3.1](../2026-12-20-3ds-v3.1/README.md) recorded 410 on the same workloads. Every V5 scenario matched or improved on V4's two-run late count.

| Block group | Blocks per build | V4 late | V5 late |
|---|---:|---:|---:|
| At least one note start | 2,070 | 80 | 27 |
| Releases only | 578 | 2 | 3 |
| First event-free block after a note event | 2,648 | 1 | 0 |
| Other blocks | 83,792 | 13 | 13 |

V5 recorded zero worker stalls and no empty queue observations across 71,319 DSP callbacks and 60,827 refill checks. Minimum observed queue depth held at three buffers. All non-idle tests produced audio. A block over 3,911.02 microseconds can be absorbed by queued audio. These observations cannot determine whether a listener heard clicks.

### Note starts

Times are means in microseconds per attack block. Each triple-synth test had 26 attacks over the two runs.

| Scenario | V4 late | V5 late | V4 events | V5 events | V4 whole block | V5 whole block |
|---|---:|---:|---:|---:|---:|---:|
| Triple JUNO | 25 | 13 | 770.1 | 510.9 | 4,145.4 | 3,943.3 |
| Triple DX7 | 19 | 0 | 761.8 | 440.3 | 3,971.7 | 3,698.0 |

The event stage took 33.7% less time on JUNO starts and 42.2% less time on DX7 starts. Even the slowest triple DX7 block completed in 3,850.21 microseconds. All 13 remaining misses in the 23 static scenarios were JUNO attacks. Both triple-synth tests met every release deadline.

For JUNO, core 0 rendering averaged **2,843 microseconds on late starts versus 2,671 on timely starts**. Dispatch and AMY delta execution together took about 506 microseconds in each group. The next JUNO test should record the oscillator split and rendering time on each chord start. The current group means show an association and cannot identify which oscillator or scheduling event caused a miss.

### Cost between notes

Mean block time across all cases rose from 2,027.65 to 2,035.58 microseconds (**+0.39%**). In 27 of 29 scenarios, both V5 means exceeded both V4 means. Across the suite, core 0 rendering rose 8.2 microseconds on average while event handling fell 0.9. The largest mean increase was 28.4 microseconds in the single-part JUNO chord test, where rendering rose by 63.4 and worker wait fell by 33.8. V5 adds timing probes and changes the generated engine code. A controlled comparison with the same probes in both builds would help isolate the cost.

Both V5 p99 values exceeded both V4 values in six cases (`shots`, `tape4`, `sampler_8s`, `dx7_note`, `sweep` and `fx_ui`). The largest increase in the average of those per-run percentiles was 39.2 microseconds in `fx_ui`, which still reduced late blocks from six to one.

## Display

The MIX dial cache was available on **781 of 781** submitted frames. All six scenarios submitted more frames. FPS entries show the two runs separately. Bottom-screen times are wall milliseconds per frame, weighted by submitted frames, and include audio preemption.

| Scene | V4 FPS | V5 FPS | V4 bottom ms | V5 bottom ms | V4 late | V5 late |
|---|---:|---:|---:|---:|---:|---:|
| dry_ui | 15.30/15.30 | 18.63/18.96 | 30.9 | 21.4 | 0 | 0 |
| dry_3d | 11.65/11.65 | 13.48/13.48 | 29.4 | 18.6 | 0 | 0 |
| fx_ui | 9.48/9.48 | 11.81/11.81 | 53.6 | 32.4 | 6 | 1 |
| fx_3d | 6.82/6.65 | 8.15/8.15 | 54.2 | 35.1 | 5 | 3 |
| all_ui | 6.49/6.32 | 7.65/7.49 | 82.8 | 59.3 | 18 | 11 |
| all_3d | 4.82/4.82 | 5.16/5.16 | 81.0 | 56.8 | 22 | 15 |

In `all_3d` the bottom screen went from 81.0 to 56.8 ms, while the two top views together went from 108.0 to 117.0 ms. Each V5 run submitted 31 frames, up from 29, so the measured 7.1% FPS gain is only two extra frames per six-second window. The top views now occupy about twice the wall time of the bottom screen.

The six live scenes accounted for **30 of 43** V5 misses, down from 51 of 96 on V4. The corresponding static mixes (`dry_repeat`, `mix_fx` and `mix_all`) had none on V5. The next graphics experiment should compare the same mix and camera with individual top-screen layers enabled and disabled. Measure late audio blocks alongside FPS. These workloads associate misses with visual activity but cannot locate the responsible drawing calls. The harness also excludes actual touch input, saving and streaming.

## All scenarios

All timing columns are in microseconds. The two runs have equal block counts. Means combine both runs. Percentiles and late counts show each run separately. See the [comparison command and timer definitions](../../PERF.md).

| Scenario | V4 mean | V5 mean | Change | V4 p99 | V5 p99 | V4 late | V5 late |
|---|---:|---:|---:|---:|---:|---:|---:|
| idle | 616.9 | 619.4 | +0.41% | 708.73/707.89 | 701.36/711.87 | 0/0 | 0/0 |
| drums | 908.3 | 914.6 | +0.69% | 1114.76/1119.23 | 1132.57/1117.41 | 0/0 | 0/0 |
| shots | 1022.2 | 1026.6 | +0.43% | 1130.36/1131.89 | 1134.69/1137.80 | 0/0 | 0/0 |
| tape4 | 1218.0 | 1224.8 | +0.56% | 1361.63/1362.38 | 1377.11/1370.59 | 0/0 | 0/0 |
| sampler_8s | 1004.7 | 1011.5 | +0.67% | 1117.16/1125.34 | 1149.79/1142.98 | 0/0 | 0/0 |
| juno_note | 1226.5 | 1229.2 | +0.22% | 1410.72/1409.43 | 1413.84/1408.48 | 0/0 | 0/0 |
| juno_chord | 1547.2 | 1575.6 | +1.83% | 1869.57/1871.49 | 1857.22/1860.31 | 0/0 | 0/0 |
| juno_three | 2867.0 | 2861.1 | -0.20% | 3640.33/3615.35 | 3621.43/3634.24 | 12/13 | 6/7 |
| dx7_note | 1172.8 | 1184.5 | +0.99% | 1350.76/1349.74 | 1357.61/1364.86 | 0/0 | 0/0 |
| dx7_chord | 1561.8 | 1573.1 | +0.72% | 1796.09/1813.88 | 1784.23/1781.31 | 0/0 | 0/0 |
| dx7_three | 3082.6 | 3096.1 | +0.44% | 3844.37/3833.30 | 3533.16/3569.06 | 10/9 | 0/0 |
| mix | 1876.0 | 1880.3 | +0.23% | 2438.78/2478.00 | 2382.64/2445.69 | 0/0 | 0/0 |
| mix_shots | 1990.3 | 1997.0 | +0.34% | 2446.28/2522.95 | 2471.10/2427.64 | 0/0 | 0/0 |
| mix_fx | 2781.5 | 2788.5 | +0.25% | 3239.30/3212.10 | 3120.49/3149.39 | 0/0 | 0/0 |
| mix_all | 3128.3 | 3133.1 | +0.15% | 3577.23/3580.85 | 3523.00/3512.01 | 0/1 | 0/0 |
| no_sends | 1920.0 | 1927.6 | +0.39% | 2516.86/2505.07 | 2467.81/2426.29 | 0/0 | 0/0 |
| drive | 2173.3 | 2177.3 | +0.18% | 2608.75/2549.76 | 2540.49/2539.38 | 0/0 | 0/0 |
| crush | 2087.1 | 2094.2 | +0.34% | 2524.02/2575.78 | 2499.97/2458.76 | 0/0 | 0/0 |
| tone | 2123.6 | 2128.3 | +0.22% | 2715.20/2688.29 | 2665.76/2642.05 | 0/0 | 0/0 |
| echo | 2026.9 | 2034.9 | +0.39% | 2524.17/2444.32 | 2487.46/2533.20 | 0/0 | 0/0 |
| reverb | 2229.4 | 2236.2 | +0.31% | 2778.21/2740.57 | 2734.55/2634.64 | 0/0 | 0/0 |
| sweep | 2140.0 | 2145.9 | +0.28% | 2498.67/2523.13 | 2554.83/2531.70 | 0/0 | 0/0 |
| dry_repeat | 1991.7 | 1998.7 | +0.35% | 2595.09/2612.83 | 2455.18/2514.92 | 0/0 | 0/0 |
| dry_ui | 2053.2 | 2072.1 | +0.92% | 2811.01/2800.92 | 2734.46/2777.36 | 0/0 | 0/0 |
| dry_3d | 2055.1 | 2071.1 | +0.78% | 2922.70/2809.09 | 2803.52/2759.63 | 0/0 | 0/0 |
| fx_ui | 2828.7 | 2837.6 | +0.31% | 3483.18/3482.80 | 3512.41/3532.06 | 2/4 | 0/1 |
| fx_3d | 2835.1 | 2846.4 | +0.40% | 3540.34/3556.66 | 3550.93/3541.98 | 4/1 | 2/1 |
| all_ui | 3164.2 | 3169.8 | +0.18% | 3861.36/3866.91 | 3821.96/3801.57 | 9/9 | 7/4 |
| all_3d | 3169.2 | 3176.4 | +0.23% | 3897.12/3875.43 | 3843.28/3832.88 | 11/11 | 9/6 |
