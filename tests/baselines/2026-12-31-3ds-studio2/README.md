# Studio 2 on the original 3DS

The [console log](gaps-001.csv) came from bbe5550. The tester reported
robotic crackling across the whole mix and a sharp drop in frame rate
while playing MY SYNTHS, especially with two keys over the 112 BPM
JUNO / DX7 / 808 loop. Both symptoms cleared on release. Studio 2 did
not measure frame rate. It captured five distinct custom graphs.

Across 73,007 logged blocks, 19,210 missed their 3.91 ms budget. There
were 251 transitions to an empty DSP queue, 250 during playback. No
worker stall was recorded. The worst window averaged 184.3% of budget.
The higher priority audio thread shares a core with the UI. Sustained
audio work near the deadline leaves little time for a frame even when
the buffer queue survives.

Each row below pools windows with a single part 3 patch and the indicated
maximum number of keys held. Releases can add more voices. Averages
weight each window by its block count. The loop alone has no custom
voices or patch ID.

| Sequencer | Patch | Held | Blocks | Total time / budget | Custom synth / budget | Late | Queue outages |
|---|---|---:|---:|---:|---:|---:|---:|
| On | None | 0 | 27,096 | 64.6% | 0.2% | 102 | 0 |
| Off | 1 | 1 | 3,196 | 86.2% | 60.7% | 305 | 0 |
| Off | 1 | 2 | 1,152 | 99.8% | 74.4% | 670 | 0 |
| On | 1 | 1 | 4,352 | 119.7% | 56.9% | 3,460 | 14 |
| On | 1 | 2 | 2,304 | 142.7% | 78.4% | 2,173 | 95 |
| Off | 5 | 2 | 1,024 | 119.1% | 93.7% | 965 | 0 |
| On | 5 | 2 | 1,024 | 161.7% | 99.1% | 1,024 | 117 |

## Studio 3 preflight

Azahar ran all five captured graphs in order, first solo and then over
the same song. A temporary script played five successive keys, added a
second held key, swept both pad axes and released both keys. Note events
were scheduled by audio block and delivered on UI frames, so the exact
counts vary. The Studio 2 comparison includes the new frame timer.

| Azahar | Blocks | Pad changes | Custom time / budget | Total time / budget | Late | Queue outages | FPS | Longest frame |
|---|---:|---:|---:|---:|---:|---:|---:|---:|
| [Studio 2](azahar-before.csv) | 11,064 | 1,448 | 16.49% | 36.00% | 12 | 0 | 57.4 | 42.66 ms |
| [Studio 3](azahar-after.csv) | 11,056 | 1,527 | 6.05% | 26.53% | 0 | 0 | 59.7 | 24.18 ms |

The emulator did not reach the overload threshold in the comparison.
The host probe separately drives overload and recovery while checking
held pitch, unison and release. A full-rate host comparison across 11
stock patches, 100 seeded rolls and the five captured graphs matched
Studio 2 byte for byte (7,602,176 mono samples). Console MY SYNTHS
intentionally uses a lower internal rate. Check timbre as well as speed.

A real Studio 3 run is needed to assess crackling, frame timing and
how often the safeguard activates. The song, captured graphs, raw PCM
and temporary replay code are excluded from version control.
