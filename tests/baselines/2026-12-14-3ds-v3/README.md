# Vibe Perf V3 console results

[Run 1](v3-001.csv) and [run 2](v3-002.csv) were captured on 14 December 2026 with build `4107e74`, SHA-256 `97660845ba55ec070e490c4c2f58d8b5b29a67f89b07fea38ed805c7e343ab8e`. Both completed all 29 scenarios with the core 1 worker running at the requested 65% allowance, 128 frames per block and 32,728 Hz. Every non-idle scenario had a nonzero measured level. The console model is not in the CSV.

## Comparison with [V2](../2026-12-14-3ds-v2/README.md)

Times in microseconds are averages of the two runs, including the two per-run p99 values. Each run measured 1,536 blocks per scenario. Late counts and submitted frames per second are shown separately for each run. The block deadline is 3,911 us.

| Scenario | V2 mean | V3 mean | V2 p99 | V3 p99 | V2 late | V3 late | V2 FPS | V3 FPS |
|---|---:|---:|---:|---:|---:|---:|---:|---:|
| idle | 778.3 | 760.1 | 877.0 | 857.1 | 0/0 | 0/0 | - | - |
| drums | 1040.2 | 1020.8 | 1267.2 | 1243.6 | 0/0 | 0/0 | - | - |
| shots | 1197.4 | 1179.1 | 1375.3 | 1344.8 | 0/0 | 0/0 | - | - |
| tape4 | 1384.8 | 1368.6 | 1535.0 | 1525.8 | 0/0 | 0/0 | - | - |
| sampler_8s | 1134.6 | 1119.3 | 1292.1 | 1266.3 | 0/0 | 0/0 | - | - |
| juno_note | 1373.9 | 1359.6 | 1584.8 | 1566.9 | 0/0 | 0/0 | - | - |
| juno_chord | 1743.7 | 1725.5 | 2140.8 | 2126.0 | 0/0 | 0/0 | - | - |
| juno_three | 3020.8 | 2999.3 | 4315.3 | 4287.3 | 25/25 | 25/25 | - | - |
| dx7_note | 1330.0 | 1317.3 | 1546.5 | 1550.0 | 0/0 | 0/0 | - | - |
| dx7_chord | 1694.9 | 1677.1 | 2229.2 | 2220.0 | 0/0 | 0/0 | - | - |
| dx7_three | 3211.3 | 3185.7 | 5202.7 | 5220.1 | 25/25 | 25/25 | - | - |
| mix | 1977.2 | 1960.5 | 2758.9 | 2706.5 | 0/0 | 0/0 | - | - |
| mix_shots | 2081.2 | 2073.1 | 2966.3 | 2898.5 | 0/0 | 0/0 | - | - |
| mix_fx | 3353.0 | 2965.6 | 4204.8 | 3824.2 | 24/24 | 13/13 | - | - |
| mix_all | 3697.6 | 3318.3 | 4200.8 | 4165.9 | 148/146 | 25/24 | - | - |
| no_sends | 2016.5 | 2005.5 | 2820.1 | 2818.8 | 0/0 | 0/0 | - | - |
| drive | 2655.2 | 2256.1 | 3445.9 | 3123.0 | 0/0 | 0/0 | - | - |
| crush | 2537.3 | 2165.9 | 3345.6 | 3000.4 | 0/0 | 0/0 | - | - |
| tone | 2205.7 | 2202.6 | 3093.5 | 3031.5 | 0/0 | 0/0 | - | - |
| echo | 2115.9 | 2109.6 | 2955.1 | 2914.9 | 0/0 | 0/0 | - | - |
| reverb | 2313.1 | 2308.9 | 3146.2 | 3140.4 | 0/0 | 0/0 | - | - |
| sweep | 2337.8 | 2331.7 | 3170.9 | 3160.4 | 0/0 | 0/0 | - | - |
| dry_repeat | 2078.4 | 2072.2 | 2912.9 | 2899.7 | 0/0 | 0/0 | - | - |
| dry_ui | 2162.8 | 2144.1 | 3238.2 | 3213.8 | 1/1 | 0/0 | 12.49/12.31 | 12.47/12.31 |
| dry_3d | 2144.0 | 2131.5 | 3248.5 | 3196.2 | 3/2 | 1/1 | 8.48/8.48 | 8.32/8.32 |
| fx_ui | 3386.5 | 3001.5 | 4203.9 | 3836.8 | 41/42 | 15/14 | 3.49/3.49 | 6.49/6.49 |
| fx_3d | 3386.0 | 3000.6 | 4291.3 | 3861.6 | 42/45 | 14/15 | 2.66/2.5 | 4.66/4.66 |
| all_ui | 3716.9 | 3343.4 | 4512.7 | 4168.5 | 167/168 | 43/40 | 1.33/1.48 | 3.83/3.83 |
| all_3d | 3715.1 | 3347.3 | 4481.9 | 4282.9 | 160/161 | 45/52 | 0.83/0.83 | 2.66/2.66 |

## Findings

- Subtracting the matching `mix_shots` control in each suite, DRIVE fell from 574.0 to 183.0 us per block (68% less) and CRUSH from 456.1 to 92.8 us (80% less). CRUSH is absent from the combined mix tests, so its saving cannot be added to the DRIVE saving there.
- In `all_ui` the two runs together had 83 late blocks out of 3,072, down from 335. The mean including metering and a quarter of the four-block submission cost fell from 3,931.9 to 3,606.8 us. This leaves about 304 us on average, though p99 still exceeds the block deadline. The displayed frame rate remains low.
- V3 observed no empty queue across 71,321 DSP callbacks or before any refill pass. The minimum queue depth at those checks was three buffers. No worker jobs were reclaimed. Late block counts cannot establish audible dropout counts.
- Both V2 and this V3 build drew a spurious firmware alert during graphics cases. The harness skipped initialising the display's audio status. V3.1 corrects the flag, which also removes the cost of drawing the alert. Identify that build separately in future graphics comparisons.
- Triple Juno and DX7 still missed 25 deadlines per run each. Examine event processing, voice rendering and worker waits on those specific blocks. For effects-heavy arrangements the next candidates are sweep (+258.6 us) and reverb (+235.8 us), measured individually against `mix_shots`.

## DSP submission

Mean elapsed microseconds per four-block buffer. The cache flush dominates. These timings include waits, so they cannot be read as CPU consumption. V3 adds a clock read between the calls.

| Scenario | Cache flush | Queue handoff | Total per block |
|---|---:|---:|---:|
| idle | 807.94 | 3.68 | 202.91 |
| mix_shots | 880.17 | 3.65 | 220.96 |
| mix_fx | 853.10 | 3.74 | 214.21 |
| mix_all | 833.76 | 3.54 | 209.33 |
| all_ui | 933.19 | 4.14 | 234.33 |
| all_3d | 975.88 | 4.13 | 245.00 |

See [the score and measurement procedure](../../PERF.md). To inspect one pair from the repository root, run the following command and repeat with the second files.

```sh
python tests/perf_report.py tests/baselines/2026-12-14-3ds-v3/v3-001.csv --baseline tests/baselines/2026-12-14-3ds-v2/v2-001.csv
```
