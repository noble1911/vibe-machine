# Studio 4 on the original 3DS

The [hardware log](gaps-001.csv) came from ef44b26. The tester reported
less distortion and a dip to 4–5 FPS. The only captured custom patch
matched ROLL 05. There were 19,208 logged blocks with 2,063 late blocks,
zero dry callbacks, zero reported DSP frame drops and zero worker stalls.

## ROLL 05 with the 112 BPM loop

Windows are grouped by their maximum number of held keys. Released notes
can still take time. Average costs are weighted by block count. FPS uses
total frames divided by total elapsed time in the selected windows.

| Held | Blocks | Total / budget | Custom / budget | Core 1 / budget | Late | Queued only | FPS | Lowest FPS |
|---|---:|---:|---:|---:|---:|---:|---:|---:|
| 1 | 3,200 | 78.1% | 19.2% | 46.0% | 242 | 18 | 19.7 | 5.42 |
| 2 | 1,792 | 84.2% | 25.1% | 50.8% | 267 | 10 | 19.6 | 5.77 |
| 3 | 3,456 | 92.3% | 33.7% | 49.4% | 1,401 | 108 | 13.7 | 3.72 |
| 6 | 128 | 95.8% | 35.3% | 54.5% | 70 | 8 | 14.8 | 14.80 |

The slowest playback window held three keys, had up to six voices,
a 354 ms frame and 88 late blocks. Another three-key window averaged
3.99 FPS with just three late audio blocks. A slow frame alone cannot
establish a dropout. With three keys and the sequencer stopped the UI
averaged 31.3 FPS.

The song took 41.582 seconds to produce 40.534 seconds of audio. Across
8,506 callbacks during playback there were 144 with a queued buffer but
none marked playing. These observations span 29 windows. They do not count
distinct audible glitches. The [Studio 3 comparison](../2026-12-31-3ds-studio3/README.md)
used different playing sequences and did not log that condition.

## Studio 5 preflight

A temporary Azahar script played the captured patch once solo and six
times over the loop. Each pass swept both pad axes and progressed from
single notes to a three-key chord. Both renderers received simulated 96%
load for the unison safeguard. The interactive build measures real load.

| Azahar | Blocks | Pad changes | Total / budget | Custom / budget | Late | FPS |
|---|---:|---:|---:|---:|---:|---:|
| [Studio 4](azahar-before.csv) | 10,328 | 1,655 | 33.16% | 6.38% | 0 | 59.7 |
| [FM change](azahar-fm.csv) | 10,324 | 1,661 | 31.65% | 6.38% | 0 | 59.7 |
| [Studio 5](azahar-after.csv) | 10,324 | 1,657 | 31.69% | 6.38% | 1 | 59.7 |

The slowest Studio 5 block reached 100.02% of budget. All three runs
recorded zero dry or queued-only callbacks. Azahar was already close to
60 FPS. Only hardware can establish the UI benefit. Separate screen
captures checked both tile pages and a round trip through MIX.

The host bank comparison covered all 256 patches, note stealing, retriggers
and sustained JUNO and DX7 chords. Reference and optimized output matched
byte for byte. The timing logs exclude patch files, song data and PCM.
