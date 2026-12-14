# Vibe Perf V2

## Run on the console

1. Open **Vibe Perf V2** in Homebrew Launcher. Leave the lid open and the volume low. The executable is `/3ds/Vibe-Perf-V2.3dsx` and uses the usual `/3ds/dspfirm.cdc`.
2. Allow about four minutes for 29 tests. The first 23 show a static progress card. The last six draw both screens automatically. Leave the 3D slider down if preferred. The two-eye tests submit both views regardless of slider setting.
3. Wait for **Finished** and press **START**. During a run START stops early and preserves completed rows. A second run on the same console helps identify noise.
4. Retrieve `/3ds/vibe-perf/v2-001.csv` and subsequent numbered files. V2 leaves V1's `runNNN.csv` files in place. Record console model and build alongside the CSV. The console and Azahar both report platform `3ds`.

The harness never starts the song manager, loads projects or saves to the music library. It uses the built-in 808 kit and generated test audio. The app requests the same 65% allowance for core 1 and keeps adaptive oscillator balancing enabled. The CSV ends with the system's response and worker selection.

## Build and analyse

From the synths-beta worktree with devkitPro installed, run these commands.

```sh
make -C tests perf-3ds
make -C tests perf
python tests/perf_report.py v2-001.csv
python tests/perf_report.py v2-002.csv --baseline v2-001.csv
python tests/perf_report.py v2-001.csv --baseline tests/baselines/2026-12-14-3ds-audio/run001.csv
```

The console output is `tests/build/perf2/vibe-perf.3dsx`. The host target runs 23 cases without graphics and writes `tests/build/perf2/host.csv`. Archive it before rerunning. This native sink drains as fast as possible, with no simulated DSP queue, device CPU quotas or realistic display scheduling. Compare host runs to host runs. Treat emulator measurements as functional checks. For physical V1 to V2 comparisons the report aligns the first 15 workloads, with extra timing overhead in V2. Use V2 against V2 when evaluating small changes.

## Score

Every case runs at 120 BPM and 32,728 Hz. Each 128-frame block has 3.911 ms. The audio thread discards 512 warm-up blocks, then times 1,536 blocks (about six seconds) and stops playback before CSV output. Rows are flushed separately.

- V1 controls include an empty running pattern, drums, four overlapping SHOTS, four tape tracks and a three-note sampler chord held across an eight-second take. The Juno and DX7 cases progress from one note to three parts playing chords every beat. Juno uses patches 10, 0 and 10. DX7 uses 128, 142 and 128.
- `mix` combines two notes per part on Juno, DX7 and sampler with drums. `mix_shots` adds SHOTS. `mix_fx` adds drive, tone, echo, reverb and sweep together. `mix_all` adds four tape tracks.
- V2 uses `mix_shots` as the control. `no_sends` zeros strip sends while returns remain at zero. `drive` and `crush` set one strip control to 0.4 on every strip. `tone` sets each strip to 0.65. `echo` and `reverb` set one return to 0.15 and 0.25 respectively. `sweep` automates only the master sweep. `dry_repeat` repeats the control after those tests to expose drift. Crush is a separate test and was never in the combined FX case.
- On 3DS, `dry_ui`, `fx_ui` and `all_ui` replay the dry, effects and tape mixes using the real scope, animated top scene, note bursts and MIX page. The corresponding `_3d` tests add the right-eye draw. These exercise rendering with scripted state. They exclude user input, project saves, SD streaming and other app pages.

## Reading the CSV

- `mean_us`, percentiles and `over_budget` cover the studio block through the click. `elapsed_ms` times the entire measured window. `ui_frames` counts submitted frames during that window, with up to one frame of boundary uncertainty. `ui_fps` includes any display starvation.
- `wait_us` covers the prior worker job or clearing its unused output. `merge_us` times combining the two cores. `events_us` includes the clock, safe point, sequencer and deltas. `split_us` times work estimation and handoff. `render0_us` is core 0 oscillator rendering. `core1_us` is a pipelined estimate and overlaps core 0. Do not add the two core columns.
- `mixdown_us` includes the mixer hook, so subtract `mixer_hook_us` to estimate work outside that hook. The hook includes SHOTS and routing. `transport_tape_us` includes clocks, copy and tape playback. `punch_us` and `fx_us` include history maintenance. `tail_us` covers tape recording, captures, mix playback and click. Minor timing overhead and locks are outside these subdivisions.
- `stats_us` covers the meter and scope outside the block timer. `submit_us` and `submit_max_us` cover cache flush and submission per **four-block wave buffer**. `refill_max_us` includes every buffer filled on one wake. `wake_gap_max_us` includes time spent rendering.
- `dry_edges` counts transitions into no queued or playing buffer observed by the DSP callback. `dry_callbacks` counts every callback in that state. `pre_empty` counts empty snapshots at the start of audio thread passes among `pre_checks`, with minimum depth `min_ready`. These are sampled indicators. Brief interruptions can escape observation and the file cannot confirm clicks heard at the speakers. `dsp_gaps` retains V1's staggered refill flag for diagnosis only. `worker_stalls` counts jobs reclaimed before the worker started. Unavailable host fields are -1.

See [the mixer and effects review](AUDIO_REVIEW_V2.md) for the hardware baseline and proposed experiments.
