# Vibe Perf V3.1 on 3DS, 20 December 2026

[First run](v3-003.csv) and [second run](v3-004.csv) each completed 29 scenarios with the core 1 worker at 65%. The console model is absent from the files. V3.1 removes a false firmware alert during graphics tests and keeps the V3 CSV format. The V3.1 executable on the card matched the local build (SHA-256 9798007d9fbf1337f7bf7fac538becddee9288e7c5e387b0fec13932c17ed39d).

Across both runs, 410 of 89,088 blocks took longer than 3.911 ms, compared with 415 in [V3](../2026-12-14-3ds-v3/) and 1,275 in [V2](../2026-12-14-3ds-v2/). No worker stalls or empty queue observations across 71,321 callbacks and all refill checks. Minimum observed queue depth was three buffers. This cannot rule out audible glitches.

The eight-second sampler met every deadline. Triple JUNO and DX7 each missed 25 deadlines per run. Check touch response and listen for breakup during dense mixes in the actual app. The scripted two-eye scene with tape and effects submitted under three frames per second. The benchmark excludes radio, SD streaming, actual touch input and saving.

Means are microseconds per block averaged across two runs. Paired counts and frame rates show the two runs separately. See the [test procedure](../../PERF.md).

| Scenario | V2 mean | V3 mean | V3.1 mean | V3.1 p99 | V3 late | V3.1 late | V3.1 fps |
|---|---:|---:|---:|---:|---:|---:|---:|
| idle | 778.3 | 760.1 | 762.4 | 850.06/857.91 | 0/0 | 0/0 | - |
| drums | 1040.2 | 1020.8 | 1022.2 | 1242.26/1234.46 | 0/0 | 0/0 | - |
| shots | 1197.4 | 1179.1 | 1182.1 | 1350.62/1360.45 | 0/0 | 0/0 | - |
| tape4 | 1384.8 | 1368.6 | 1368.1 | 1529.26/1528.43 | 0/0 | 0/0 | - |
| sampler_8s | 1134.6 | 1119.3 | 1123.0 | 1266.61/1268.43 | 0/0 | 0/0 | - |
| juno_note | 1373.9 | 1359.6 | 1361.3 | 1564.06/1562.86 | 0/0 | 0/0 | - |
| juno_chord | 1743.7 | 1725.5 | 1726.5 | 2124.52/2120.62 | 0/0 | 0/0 | - |
| juno_three | 3020.8 | 2999.3 | 3001.7 | 4236.97/4272.18 | 25/25 | 25/25 | - |
| dx7_note | 1330.0 | 1317.3 | 1317.9 | 1535.21/1553.69 | 0/0 | 0/0 | - |
| dx7_chord | 1694.9 | 1677.1 | 1674.8 | 2234.13/2244.27 | 0/0 | 0/0 | - |
| dx7_three | 3211.3 | 3185.7 | 3184.7 | 5145.49/5244.53 | 25/25 | 25/25 | - |
| mix | 1977.2 | 1960.5 | 1961.2 | 2733.75/2670.63 | 0/0 | 0/0 | - |
| mix_shots | 2081.2 | 2073.1 | 2073.4 | 2878.36/2892.61 | 0/0 | 0/0 | - |
| mix_fx | 3353.0 | 2965.6 | 2967.8 | 3791.12/3772.25 | 13/13 | 13/13 | - |
| mix_all | 3697.6 | 3318.3 | 3320.7 | 4154.61/4137.54 | 25/24 | 24/24 | - |
| no_sends | 2016.5 | 2005.5 | 2004.6 | 2917.70/2922.63 | 0/0 | 0/0 | - |
| drive | 2655.2 | 2256.1 | 2256.4 | 3078.86/3100.71 | 0/0 | 0/0 | - |
| crush | 2537.3 | 2165.9 | 2163.9 | 3000.00/2983.20 | 0/0 | 0/0 | - |
| tone | 2205.7 | 2202.6 | 2203.2 | 3065.77/3007.59 | 0/0 | 0/0 | - |
| echo | 2115.9 | 2109.6 | 2109.3 | 2901.94/2917.92 | 0/0 | 0/0 | - |
| reverb | 2313.1 | 2308.9 | 2307.0 | 3144.14/3133.86 | 0/0 | 0/0 | - |
| sweep | 2337.8 | 2331.7 | 2330.8 | 3156.15/3153.71 | 0/0 | 0/0 | - |
| dry_repeat | 2078.4 | 2072.2 | 2072.9 | 2937.68/2897.48 | 0/0 | 0/0 | - |
| dry_ui | 2162.8 | 2144.1 | 2142.5 | 3203.36/3247.53 | 0/0 | 2/2 | 12.64/12.64 |
| dry_3d | 2144.0 | 2131.5 | 2125.8 | 3214.84/3144.78 | 1/1 | 1/1 | 8.48/8.48 |
| fx_ui | 3386.5 | 3001.5 | 3002.1 | 3868.09/3859.95 | 15/14 | 13/15 | 6.50/6.65 |
| fx_3d | 3386.0 | 3000.6 | 3004.5 | 4090.47/4022.77 | 14/15 | 16/16 | 4.82/4.82 |
| all_ui | 3716.9 | 3343.4 | 3342.9 | 4152.14/4135.27 | 43/40 | 38/38 | 3.83/3.83 |
| all_3d | 3715.1 | 3347.3 | 3347.7 | 4183.08/4283.84 | 45/52 | 46/48 | 2.83/2.66 |
