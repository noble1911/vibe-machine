# Vibe Perf V3

## Audio warning in older builds

V2 and the first V3 build skipped the app audio flag when drawing MIX.
A firmware warning over the live scene in the final six tests was a UI bug.
V3.1 sets the flag after audio startup succeeds and reports startup failures
separately. The score and CSV format are unchanged. Label the build when
comparing visual tests because drawing the warning itself adds work.

## Run on the console

1. Open **Vibe Perf V3** in Homebrew Launcher. Leave the lid open and the volume low. The executable is `/3ds/Vibe-Perf-V3.3dsx` and uses the usual `/3ds/dspfirm.cdc`.
2. Allow about four minutes for 29 tests. The first 23 show a static progress card. The last six draw both screens automatically. Leave the 3D slider down if preferred. The two-eye tests submit both views regardless of slider setting.
3. Wait for **Finished** and press **START**. During a run START stops early and preserves completed rows. A second run on the same console helps identify noise.
4. Retrieve `/3ds/vibe-perf/v3-001.csv` and subsequent numbered files. V3 leaves previous CSVs in place. Record console model and build alongside the CSV. The console and Azahar both report platform `3ds`.

The harness never starts the song manager, loads projects or saves to the music library. It uses the built-in 808 kit and generated test audio. The app requests the same 65% allowance for core 1 and keeps adaptive oscillator balancing enabled. The CSV ends with the system's response and worker selection.

## Build and analyse

From the synths-beta worktree with devkitPro installed, run these commands.

```sh
make -C tests perf-3ds
make -C tests perf
python tests/perf_report.py v3-001.csv
python tests/perf_report.py v3-002.csv --baseline v3-001.csv
python tests/perf_report.py v3-001.csv --baseline tests/baselines/2026-12-14-3ds-v2/v2-001.csv
```

The console output is `tests/build/perf3/vibe-perf.3dsx`. The host target runs 23 cases without graphics and writes `tests/build/perf3/host.csv`. Archive it before rerunning. This native sink drains as fast as possible, with no simulated DSP queue, device CPU quotas or realistic display scheduling. Compare host runs to host runs. Treat emulator measurements as functional checks. Compare the same hardware against both [V2 runs](baselines/2026-12-14-3ds-v2/README.md). The V2 binary was built at the original performance baseline. V3 preserves all 29 scores and adds one clock read per submitted buffer.

## V3 mixer experiment

The first console test build copied to the SD card has SHA-256 `97660845ba55ec070e490c4c2f58d8b5b29a67f89b07fea38ed805c7e343ab8e`. Keep its CSVs with that identifier when comparing builds.

- DRIVE alone with no isolated recording uses the cubic knee in fixed point on 3DS. The AMY bus uses 23 fractional bits. The 400-block stereo comparison in `mix_probe` measured a maximum difference of five bus units from the float reference. The recording path retains the floating point curve.
- CRUSH computes the curve and send values once per held value and carries the remaining frames across blocks. The reference comparison requires exact output, including when DRIVE is also enabled. Both paths respect the tape copy mask.
- Compare `drive` and `crush` against `mix_shots` within each run, then compare those differences with V2. Inspect p99, late blocks, queue observations and submitted FPS in the full mixes. Check `dry_repeat`, Juno and DX7 for regressions. See the [V3 hardware comparison](baselines/2026-12-14-3ds-v3/README.md) for both runs.
- `flush_us` measures DSP cache flush and `handoff_us` measures the subsequent queue call. Both are means per four-block buffer. Their sum is `submit_us` before rounding. Divide by four for per-block cost.

## Score

Every case runs at 120 BPM and 32,728 Hz. Each 128-frame block has 3.911 ms. The audio thread discards 512 warm-up blocks, then times 1,536 blocks (about six seconds) and stops playback before CSV output. Rows are flushed separately.

- V1 controls include an empty running pattern, drums, four overlapping SHOTS, four tape tracks and a three-note sampler chord held across an eight-second take. The Juno and DX7 cases progress from one note to three parts playing chords every beat. Juno uses patches 10, 0 and 10. DX7 uses 128, 142 and 128.
- `mix` combines two notes per part on Juno, DX7 and sampler with drums. `mix_shots` adds SHOTS. `mix_fx` adds drive, tone, echo, reverb and sweep together. `mix_all` adds four tape tracks.
- V2 and V3 use `mix_shots` as the control. `no_sends` zeros strip sends while returns remain at zero. `drive` and `crush` set one strip control to 0.4 on every strip. `tone` sets each strip to 0.65. `echo` and `reverb` set one return to 0.15 and 0.25 respectively. `sweep` automates only the master sweep. `dry_repeat` repeats the control after those tests to expose drift. Crush is a separate test and was never in the combined FX case.
- On 3DS, `dry_ui`, `fx_ui` and `all_ui` replay the dry, effects and tape mixes using the real scope, animated top scene, note bursts and MIX page. The corresponding `_3d` tests add the right-eye draw. These exercise rendering with scripted state. They exclude user input, project saves, SD streaming and other app pages.

## Reading the CSV

- `mean_us`, percentiles and `over_budget` cover the studio block through the click. `elapsed_ms` times the entire measured window. `ui_frames` counts submitted frames during that window, with up to one frame of boundary uncertainty. `ui_fps` includes any display starvation.
- `wait_us` covers the prior worker job or clearing its unused output. `merge_us` times combining the two cores. `events_us` includes the clock, safe point, sequencer and deltas. `split_us` times work estimation and handoff. `render0_us` is core 0 oscillator rendering. `core1_us` is a pipelined estimate and overlaps core 0. Do not add the two core columns.
- `mixdown_us` includes the mixer hook, so subtract `mixer_hook_us` to estimate work outside that hook. The hook includes SHOTS and routing. `transport_tape_us` includes clocks, copy and tape playback. `punch_us` and `fx_us` include history maintenance. `tail_us` covers tape recording, captures, mix playback and click. Minor timing overhead and locks are outside these subdivisions.
- `stats_us` covers the meter and scope outside the block timer. `submit_us` and `submit_max_us` cover cache flush and submission per **four-block wave buffer**. `refill_max_us` includes every buffer filled on one wake. `wake_gap_max_us` includes time spent rendering.
- `dry_edges` counts transitions into no queued or playing buffer observed by the DSP callback. `dry_callbacks` counts every callback in that state. `pre_empty` counts empty snapshots at the start of audio thread passes among `pre_checks`, with minimum depth `min_ready`. These are sampled indicators. Brief interruptions can escape observation and the file cannot confirm clicks heard at the speakers. `dsp_gaps` retains V1's staggered refill flag for diagnosis only. `worker_stalls` counts jobs reclaimed before the worker started. Unavailable host fields are -1.

See [the mixer and effects review](AUDIO_REVIEW_V2.md) for the hardware baseline and proposed experiments.
