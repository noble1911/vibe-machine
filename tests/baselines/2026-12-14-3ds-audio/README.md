# 3DS audio baseline, 14 December 2026

Both runs used the eight-second sampler build of Vibe Perf. SHA-256 of the executable on the card was `c40e69d01b3d5c2c499e8fd7e78fadd7ed7d42f2c633ea2bea2c2fef2e20d283`. The logs do not identify the console model.

The system reported 65% for core 1 and the worker started there in both runs. No worker stalls were counted. Each scenario measured 1,536 blocks after warm-up, with a 3.911 ms budget for 128 frames at 32,728 Hz. The normal graphics workload was absent.

Times are in milliseconds. The mean combines both runs. Paired counts are run 1 / run 2. The last column counts refill passes where every buffer was found free or done when inspected. The checks are staggered across the refill pass, so a count cannot establish an audible dropout.

| Scenario | Mean | Budget used | p99 run 1 | p99 run 2 | Late blocks | Refill flags |
|---|---:|---:|---:|---:|---:|---:|
| idle | 0.755 | 19.3% | 0.838 | 0.852 | 0 / 0 | 0 / 0 |
| drums | 1.009 | 25.8% | 1.220 | 1.227 | 0 / 0 | 0 / 0 |
| shots | 1.157 | 29.6% | 1.333 | 1.293 | 0 / 0 | 0 / 0 |
| tape4 | 1.360 | 34.8% | 1.506 | 1.512 | 0 / 0 | 0 / 0 |
| sampler_8s | 1.102 | 28.2% | 1.262 | 1.240 | 0 / 0 | 0 / 0 |
| juno_note | 1.338 | 34.2% | 1.536 | 1.541 | 0 / 0 | 0 / 0 |
| juno_chord | 1.701 | 43.5% | 2.089 | 2.105 | 0 / 0 | 0 / 0 |
| juno_three | 2.959 | 75.7% | 4.224 | 4.194 | 24 / 25 | 3 / 4 |
| dx7_note | 1.297 | 33.2% | 1.523 | 1.518 | 0 / 0 | 0 / 0 |
| dx7_chord | 1.652 | 42.2% | 2.172 | 2.198 | 0 / 0 | 0 / 0 |
| dx7_three | 3.142 | 80.3% | 5.078 | 5.070 | 25 / 25 | 2 / 1 |
| mix | 1.934 | 49.4% | 2.694 | 2.795 | 0 / 0 | 0 / 0 |
| mix_shots | 2.035 | 52.0% | 2.807 | 2.838 | 0 / 0 | 0 / 0 |
| mix_fx | 3.295 | 84.3% | 4.101 | 4.111 | 23 / 24 | 5 / 2 |
| mix_all | 3.665 | 93.7% | 4.400 | 4.445 | 47 / 46 | 94 / 96 |

## Next measurements

Adding the combined effects settings to mix_shots cost 1.261 ms per block on average. About 0.588 ms of that increase was inside the mixer hook, which is already included in mixdown. Adding four tape tracks cost a further 0.369 ms. These comparisons include scheduling and workload interactions.

Measure queue depth at a consistent instant before refill, and time the DSP submission separately. Compare the same musical workload with the normal UI enabled. Isolate drive, tone, echo, reverb and sweep individually before attributing the cost to a particular effect. Keep the 65% setting fixed for those comparisons.
