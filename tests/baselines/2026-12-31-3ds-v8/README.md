# V8 playable test on 3DS, 31 December 2026

The tester saw the top-screen gap count increase and reported that playback
sounded OK. The card's V8 build matched the [recorded SHA-256](../../PERF.md).
Both runs played at 112 BPM. The saved song uses JUNO A76, DX7 B.DRM-SNAR
and the 808 kit. Only the timing logs are included here.

| Run | Seconds | Blocks | Mean budget used | Slowest block | Late blocks | DSP callbacks | Minimum ready at refill |
|---|---:|---:|---:|---:|---:|---:|---:|
| [1](gaps-001.csv) | 2.44 | 624 | 62.11% | 105.68% | 4 | 500 | 3 |
| [2](gaps-002.csv) | 63.84 | 16,324 | 65.36% | 127.83% | 92 | 13,060 | 3 |

Each block represents 128 frames at 32,728 Hz. Means are weighted by block
count. Both runs recorded zero dry callbacks, empty refill snapshots, worker
stalls and all-zero audio blocks. A block can exceed its 3.91 ms budget and
still finish while the DSP plays buffered audio. The observations cannot
rule out every short interruption at the speakers.

V8 increments the display when one pass refills all four buffers in sequence.
Each refill takes time. Buffer 2 can finish while buffer 1 is refilled, and
so on, with other buffers still playing or queued. The display count itself
was absent from these files. The CSV's `late` column counts slow blocks.
