# Vibe Perf V7 on 3DS, 20 December 2026

V7 missed **two and six deadlines** in [run 1](v7-001.csv) and [run 2](v7-002.csv). The combined count fell from 17 on [V6](../2026-12-20-3ds-v6/README.md) to eight across 89,088 measured blocks, a **52.9% reduction**. The main improvement was at note starts. Seven misses remained during sustained playback with the graphics active. Keep V7 for hands-on app testing.

The executable on the SD card matched the [preflight build](../2026-12-20-host-v7/README.md) from `469f400` with SHA-256 `62e840551bd0cfb8520aef304b342f45fb0e462db694ad11b40377feff34962d`. The V6 files on the card matched the archive. All four runs completed the same 29 scenarios at 32,728 Hz with 128 frames per block, a 3,911.02 us deadline, 1,536 timed blocks per scenario and a core 1 worker with a 65% allowance. The files omit the console model.

## Audio

Every non-idle case produced a signal. V7 had no worker stalls or observed empty queues across 71,313 DSP callbacks and 62,158 refill checks. At least three buffers were ready at every refill check. The legacy `dsp_gaps` diagnostic recorded 23 staggered refill flags, up from 19. A flag can occur while queued audio is still playing. Neither deadline misses nor sampled queue depth establish whether any glitches were audible.

The mean across all scenarios was almost unchanged at 1,968.56 us versus 1,968.95 us. The average of the two per-run p99 values fell in 20 of 29 scenarios. The longest block fell from 4,444.00 to 4,025.39 us. For context, the same workload recorded 410 misses on [V3.1](../2026-12-20-3ds-v3.1/README.md), 96 on [V4](../2026-12-20-3ds-v4/README.md) and 43 on [V5](../2026-12-20-3ds-v5/README.md). Timing probes vary by version.

| Group | Blocks per build | V6 late | V7 late |
|---|---:|---:|---:|
| At least one note start | 2,070 | 15 | 1 |
| Releases only | 578 | 0 | 0 |
| First event-free block after a note event | 2,648 | 0 | 0 |
| Other blocks | 83,792 | 2 | 7 |

### Note starts

V7 met every deadline in the 23 static scenarios. Triple JUNO attack time fell 0.6% on the console despite the 9% increase in desktop trials. Its whole-scenario mean rose 0.5%. The slowest triple JUNO and triple DX7 blocks left 198 and 99 us to spare respectively.

Times below are microseconds per block with at least one start, averaged across the two runs. The sampler has only one such block per run.

| Scenario | Blocks | V6 late | V7 late | V6 dispatch | V7 dispatch | V6 whole block | V7 whole block |
|---|---:|---:|---:|---:|---:|---:|---:|
| drums | 98 | 0 | 0 | 136.22 | 61.88 | 1058.65 | 983.38 |
| sampler_8s | 2 | 0 | 0 | 192.88 | 75.38 | 1154.78 | 1037.71 |
| juno_three | 26 | 0 | 0 | 190.68 | 198.06 | 3403.44 | 3383.90 |
| dx7_three | 26 | 1 | 0 | 213.86 | 220.24 | 3695.53 | 3657.31 |
| mix_all | 98 | 1 | 0 | 213.50 | 109.22 | 3379.73 | 3260.69 |
| fx_3d | 98 | 2 | 1 | 203.53 | 104.72 | 3110.82 | 2988.99 |
| all_ui | 98 | 3 | 0 | 226.00 | 109.41 | 3420.10 | 3314.10 |
| all_3d | 98 | 8 | 0 | 240.69 | 109.31 | 3483.81 | 3328.34 |

The heaviest stereo scene, `all_3d`, went from eight late starts to zero in 98 attack blocks. Average dispatch time fell 54.6%, and the entire attack block took 4.5% less time. Even the slowest attack finished 191 us before the deadline.

Across all scenarios the only late attack occurred in run 2 of `fx_3d`. It ran 36 us over budget. That block started nine sounds including pitched notes. It spent 553 us on dispatch, 254 us applying AMY changes and 1,413 us rendering on core 0. No rhythm-only attack missed a deadline.

| V7 attack group | Blocks | Late | Mean block us | Mean dispatch us | Mean AMY apply us |
|---|---:|---:|---:|---:|---:|
| mix_all rhythm | 72 | 0 | 3204.1 | 82.8 | 41.7 |
| mix_all pitched | 26 | 0 | 3417.4 | 182.2 | 186.4 |
| fx_3d rhythm | 72 | 0 | 2908.1 | 69.7 | 38.2 |
| fx_3d pitched | 26 | 1 | 3212.9 | 201.7 | 196.8 |
| all_ui rhythm | 72 | 0 | 3246.2 | 83.1 | 42.0 |
| all_ui pitched | 26 | 0 | 3502.2 | 182.3 | 186.0 |
| all_3d rhythm | 72 | 0 | 3256.6 | 82.6 | 40.2 |
| all_3d pitched | 26 | 0 | 3527.0 | 183.4 | 191.5 |

### Remaining misses

Steady blocks accounted for two misses in `all_ui` and five in `all_3d`, up from one each on V6. In full stereo the five late steady blocks averaged 1,410 us of core 0 rendering, compared with about 988 us for timely steady blocks. Estimated core 0 oscillator weights averaged 14.0 and 12.9 respectively. These comparisons use count-weighted totals and subtract the late contributions. They do not identify which UI activity, scheduling delay or synth workload caused a specific miss.

## Graphics

The MIX cache was available on all 953 frames. Times are wall milliseconds weighted by submitted frames, including audio preemption. Top time includes both views for stereo. FPS pairs follow run order.

| Scene | V6 FPS | V7 FPS | V6 top ms | V7 top ms | V6 bottom ms | V7 bottom ms | V6 late | V7 late |
|---|---:|---:|---:|---:|---:|---:|---:|---:|
| dry_ui | 21.62/21.29 | 22.48/21.96 | 15.9 | 15.1 | 15.3 | 14.8 | 0 | 0 |
| dry_3d | 15.97/15.97 | 16.30/16.30 | 30.0 | 28.1 | 15.9 | 16.2 | 0 | 0 |
| fx_ui | 13.97/13.64 | 13.81/13.82 | 25.4 | 25.3 | 28.4 | 28.1 | 0 | 0 |
| fx_3d | 9.82/10.15 | 9.98/10.15 | 51.7 | 49.9 | 29.5 | 31.0 | 2 | 1 |
| all_ui | 9.65/9.65 | 9.98/9.82 | 41.5 | 38.0 | 40.9 | 41.8 | 4 | 2 |
| all_3d | 6.82/6.82 | 6.99/6.99 | 87.9 | 81.9 | 37.9 | 41.1 | 9 | 5 |

The full stereo test submitted 42 frames per run, up from 41. Burst drawing fell from 41.7 to 33.4 ms and the backdrop from 14.5 to 11.6 ms per frame. Scope and overlay time rose by a combined 5.1 ms. Bottom-screen time also rose by 3.2 ms. At 6.99 FPS there are still about 143 ms between submissions.

## Playable test

Use the regular app to check the things the scripted run leaves out. Play a dense loop with drums, chords, sampler slices, tape and effects. While it plays, drag MIX controls, switch patches, play live keys and compare the 3D slider down and up. Listen for clicks, dropped hits and stuck notes. Save and reopen a test song.

The locally prepared `Vibe-Machine-V7-Test.3dsx` uses the same source at `469f400` with the launcher title **Vibe Machine V7 Test**, no tuning or benchmark flags and a separate storage root `sdmc:/3ds/vibe-machine-v7-test`. It starts with its own library. Its RomFS matches the normal app build. SHA-256 is `1af4297f752efdb4a6988ad9453908065a216461d744c9c1c67dd05b26d3c038`. The two runs above used the benchmark. A hands-on test of this app build is pending.

## All scenarios

Mean times in microseconds combine both runs equally. The p99 and late columns give each run separately. See the [comparison command](../../PERF.md).

| Scenario | V6 mean | V7 mean | Change | V6 p99 | V7 p99 | V6 late | V7 late |
|---|---:|---:|---:|---:|---:|---:|---:|
| idle | 615.9 | 620.8 | +0.78% | 709.47/709.18 | 731.63/705.93 | 0/0 | 0/0 |
| drums | 904.7 | 909.5 | +0.54% | 1127.13/1103.29 | 1095.05/1096.71 | 0/0 | 0/0 |
| shots | 1020.4 | 1026.0 | +0.55% | 1125.59/1131.32 | 1137.74/1137.26 | 0/0 | 0/0 |
| tape4 | 1216.9 | 1222.3 | +0.44% | 1362.37/1362.65 | 1372.61/1373.47 | 0/0 | 0/0 |
| sampler_8s | 999.7 | 1007.6 | +0.78% | 1136.74/1130.24 | 1142.19/1133.56 | 0/0 | 0/0 |
| juno_note | 1155.8 | 1161.2 | +0.47% | 1357.75/1345.07 | 1358.20/1355.93 | 0/0 | 0/0 |
| juno_chord | 1379.1 | 1333.9 | -3.28% | 1768.31/1734.60 | 1752.75/1770.22 | 0/0 | 0/0 |
| juno_three | 2456.2 | 2468.8 | +0.51% | 3085.63/3062.72 | 3068.57/3066.24 | 0/0 | 0/0 |
| dx7_note | 1170.8 | 1168.7 | -0.18% | 1355.08/1359.38 | 1363.15/1347.03 | 0/0 | 0/0 |
| dx7_chord | 1558.3 | 1554.9 | -0.22% | 1777.24/1776.80 | 1763.41/1766.23 | 0/0 | 0/0 |
| dx7_three | 3085.5 | 3063.8 | -0.70% | 3519.91/3555.96 | 3568.13/3524.35 | 0/1 | 0/0 |
| mix | 1814.2 | 1811.1 | -0.17% | 2217.42/2204.42 | 2182.22/2186.21 | 0/0 | 0/0 |
| mix_shots | 1935.1 | 1931.2 | -0.20% | 2390.33/2313.22 | 2265.77/2232.56 | 0/0 | 0/0 |
| mix_fx | 2713.9 | 2712.4 | -0.05% | 3057.44/3064.57 | 2974.11/2988.60 | 0/0 | 0/0 |
| mix_all | 3067.7 | 3067.1 | -0.02% | 3427.24/3473.48 | 3343.28/3340.71 | 1/0 | 0/0 |
| no_sends | 1859.1 | 1858.9 | -0.01% | 2291.04/2287.39 | 2198.09/2199.92 | 0/0 | 0/0 |
| drive | 2119.2 | 2118.8 | -0.02% | 2416.83/2422.89 | 2383.21/2384.41 | 0/0 | 0/0 |
| crush | 2030.9 | 2026.2 | -0.23% | 2343.01/2379.89 | 2296.48/2288.63 | 0/0 | 0/0 |
| tone | 2065.1 | 2064.6 | -0.03% | 2399.39/2398.39 | 2342.81/2335.54 | 0/0 | 0/0 |
| echo | 1973.3 | 1970.6 | -0.14% | 2308.14/2462.91 | 2266.26/2252.79 | 0/0 | 0/0 |
| reverb | 2175.9 | 2173.1 | -0.13% | 2535.49/2564.44 | 2437.75/2436.24 | 0/0 | 0/0 |
| sweep | 2086.5 | 2084.0 | -0.12% | 2447.96/2435.66 | 2364.16/2359.96 | 0/0 | 0/0 |
| dry_repeat | 1934.1 | 1931.0 | -0.16% | 2291.35/2258.39 | 2231.74/2222.54 | 0/0 | 0/0 |
| dry_ui | 2001.5 | 2012.7 | +0.56% | 2669.58/2617.27 | 2646.99/2626.42 | 0/0 | 0/0 |
| dry_3d | 2000.2 | 2009.3 | +0.45% | 2675.54/2638.40 | 2630.31/2655.87 | 0/0 | 0/0 |
| fx_ui | 2772.5 | 2772.9 | +0.01% | 3416.80/3407.61 | 3420.87/3449.53 | 0/0 | 0/0 |
| fx_3d | 2775.3 | 2783.1 | +0.28% | 3434.74/3535.15 | 3418.60/3422.47 | 0/2 | 0/1 |
| all_ui | 3102.6 | 3107.8 | +0.17% | 3737.50/3726.69 | 3724.88/3709.36 | 3/1 | 1/1 |
| all_3d | 3108.9 | 3116.0 | +0.23% | 3781.23/3735.31 | 3752.31/3774.84 | 6/3 | 1/4 |
