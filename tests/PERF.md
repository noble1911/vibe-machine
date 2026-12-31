# 3DS playback and performance tests

## Studio 7 playable test

The [Studio 7 hardware run](baselines/2026-12-31-3ds-studio7/README.md)
compares all three views solo and over a song. The
[Studio 6 run and Studio 7 preflight](baselines/2026-12-31-3ds-studio6/README.md)
cover the earlier clipping problem. In a clean checkout with the pinned
AMY and drums ready, build the interactive diagnostic with its own save folder.

```sh
echo '#define STORAGE_DIR "sdmc:/3ds/vibe-machine-studio-7"' > test-dir.h
make -j8 STUDIO_LIVE=1 APP_TITLE="Vibe Machine Studio 7" EXTRA="-DVM_GAP_LOG -include ../test-dir.h"
```

Clean the build before changing profiles. Omitting `STUDIO_LIVE=1` restores
the normal 32,728 Hz rate and release policy. The trial runs the mixer and
WAV capture at 24,546 Hz with 384 frames per buffer instead of 512.
Each of four buffers still covers 15.64 ms. The 128-frame block now covers
5.215 ms. Timing windows span 96 blocks, about 501 ms as before.

1. Start **Vibe Machine Studio 7**, continue the copied song and select
   part 3 on SYNTH. Keep the same VOL as the Studio 6 take. Hold a low D
   chord, sweep both pad axes and repeat one octave higher. Listen for
   breakup and changes to the body of the sound, solo and over the song.
2. Hold the same chord for several seconds on the main SYNTH page, the
   EDIT wiring board and its large XY PAD. Compare FPS and responsiveness
   while the song plays. Hold START to exit normally.
3. Compare **playing** 0 and 1 in `gaps-NNN.csv`. Up to 2,048 windows
   are retained, skipping silent idle windows. **crew_pct** is the time
   inside the custom synth as a percentage of a whole audio block. It
   is included in **mix_pct**. **voices** includes releases. **held** counts
   notes still down. Both are window maxima. **pad_moves** counts blocks
   with a changed pad target on a sounding custom part.
4. **patch1** through **patch3** identify the most recent graph heard on
   each custom part in that window. **mixed_patches** flags a transition.
   Check adjacent windows before assigning a spike. The matching
   `patches-NNN.csv` holds the last 128 graphs without names, including
   unsaved rolls. Both files are written only on exit. The playable build
   has no automatic performance script.
5. **wall_ms**, **frames**, **fps** and **max_frame_ms** measure actual
   frame submissions during each window. The longest interval is counted
   when its frame arrives, which can be in the following window. The HUD
   uses the last window of at least 250 ms. **reduced_blocks** counts
   blocks with an active custom voice and the overload safeguard engaged,
   even if a particular patch has no extra detuned layers to remove.
6. **live_budget_blocks** counts dispatched blocks where the worker could
   take more bank voices. A higher ceiling only changes the split if work
   would otherwise exceed the old ceiling. Check **core1_pct** and
   **max_wait_pct**. **queued_only** counts callbacks with a queued buffer
   but none seen playing. **dsp_dropped** is the change in libctru's
   dropped sound frame counter. Compare elapsed wall time with the audio
   duration across each complete take. Report any audible distortion
   even if every queue counter stays at zero.
7. Check **rate_hz** and **blocks_per_buffer** before comparing runs.
   **trimmed_releases** counts individual notes whose releases were
   shortened by the load control. Compare both tone and stability with
   Studio 6, especially sustained chords.
8. **synth_frames**, **board_frames**, **xy_frames** and **other_frames**
   count frame submissions by view. Their sum is **frames**. Compare
   single-view windows with the same held count and playback state.
   **master_peak** and **full_scale_samples** measure the engine output
   before tape, performance effects and click. The count includes both
   stereo channels. **peak** still measures the final output. A linked
   tape can soften a full-scale input even without recorded tracks.

Use `make -C tests build/crew_live_load` and run
`tests/build/crew_live_load - path/to/patches-001.csv` to exercise captured
graphs at the trial rate. Use `build/crew_handheld_load` for the normal
3DS rate and `build/crew_load` for the full-rate reference. These host
tests apply no CPU pressure by default.
Replace the dash with a filename to dump raw mono 8.23 bus
samples for comparisons. An autosave with a custom part selected also
works in place of the CSV. This plays a standard chord and XY sweep,
independent of the tester's actual notes.

## V8 playable test (2026-12-21)

A V7 user reported whole-mix dropouts during sequencer playback. The affected
112 BPM loop combines JUNO A76 Dark Synth Piano, DX7 B.DRM-SNAR and the 808
kit. The last step is particularly busy, with releases carrying across the
bar. V7's full-mix benchmark used two notes per synth. Its timing results
do not establish whether this loop plays continuously on the console.

1. Launch **Vibe Machine V8 Test** (`/3ds/Vibe-Machine-V8-Test.3dsx`). It uses
   its own `/3ds/vibe-machine-v8-test/` folder with a copy of the V7 save.
2. Tap **START** to play the unchanged loop for 30–60 seconds. Note any
   whole-mix gaps and whether they repeat at the same point in the bar.
3. Hold **START** until the app exits. The log is written after audio shutdown
   to `/3ds/vibe-machine-v8-test/gaps-001.csv` or the next free number.

Each row covers up to 128 audio blocks (about half a second). The ring keeps
the last 1,024 rows. A new `take` starts on each play. Compare `late` with
`dry_callbacks`, `dry_edges` (transitions to empty), `min_ready` and
`empty_refills` to check whether a slow block actually drained the DSP queue.
Check `silent_blocks` and `longest_silent_run` for silence in the rendered
mix itself. Rests can produce silent blocks. `stalls_total` is cumulative.

In an isolated single-core Azahar replay of 2,200 blocks, V8 reduced mean
synth rendering time by 10.3% and total measured time by 7.3% relative to V7.
All 1,126,400 bytes of stereo PCM matched. A separate automated app run
covered stop, restart and exit during playback. Its 2,815 blocks had no late
blocks, silent blocks or empty queues. The [V8 hardware runs](baselines/2026-12-31-3ds-v8/README.md)
subsequently showed no observed queue starvation even when the old UI count rose.
The song and captured audio are excluded from the repository.

To reproduce the diagnostic build, start in a fresh checkout of `d22f36b`
with the pinned AMY submodule, devkitPro and `romfs/drums.bin` ready.
Run these commands in that checkout only to keep the test flags isolated.

```sh
echo '#define STORAGE_DIR "sdmc:/3ds/vibe-machine-v8-test"' > test-dir.h
make -j8 APP_TITLE="Vibe Machine V8 Test" EXTRA="-DVM_GAP_LOG -include ../test-dir.h"
```

The deployed 3DSX has SHA-256 `e291de5be4cbf3e8edfac2802e2b2dcfdcb67abce521ff19b5b74ca42298104f`.
AMY embeds source paths, so different build directories can change the hash.

### Checking the corrected counter

V9 uses the same DSP queue transition for the 3DS display and the playable
log. Repeat the V8 procedure with the V9 test folder and build title.
`gaps_total` is the running top-screen count including time outside playback.
`dry_edges` counts transitions in each playback window. `legacy_refills`
counts passes that replaced all four buffers while playing. It can rise
even if the DSP always had audio ready. The standalone V7 benchmark keeps
that last measurement in its historical `dsp_gaps` column.

## Vibe Perf V7 benchmark

The [V7 hardware results](baselines/2026-12-20-3ds-v7/README.md) show eight late blocks in 89,088, down from 17 on [V6](baselines/2026-12-20-3ds-v6/README.md). Only one of 2,070 blocks with note starts ran late. The full stereo mix reached 6.99 FPS and met every note-start deadline. All seven other misses occurred during sustained playback in the full live mixes.

## Audio warning in older builds

V2 and the first V3 build skipped the app audio flag when drawing MIX.
A firmware warning over the live scene in the final six tests was a UI bug.
V3.1 sets the flag after audio startup succeeds and reports startup failures
separately. The score and CSV format are unchanged. Label the build when
comparing visual tests because drawing the warning itself adds work.

## Run on the console

1. Open **Vibe Perf V7** in Homebrew Launcher. Leave the lid open and the volume low. The executable is `/3ds/Vibe-Perf-V7.3dsx` and uses the usual `/3ds/dspfirm.cdc`.
2. Allow about four minutes for 29 tests. The first 23 show a static progress card. The last six draw both screens automatically. Leave the 3D slider down if preferred. The two-eye tests submit both views regardless of slider setting.
3. Wait for **Finished** and press **START**. During a run START stops early and preserves completed rows. Repeat once on the same console. Note any audible breakup and the test name.
4. Retrieve `/3ds/vibe-perf/v7-001.csv` and `v7-002.csv` or the next numbered files. V7 leaves previous CSVs in place. Record console model and build alongside the CSV. The console and Azahar both report platform `3ds`. Keep their results separate.

The harness never starts the song manager, loads projects or saves to the music library. It uses the built-in 808 kit and generated test audio. The app requests the same 65% allowance for core 1 and keeps adaptive oscillator balancing enabled. The CSV ends with the system's response and worker selection.

## Build and analyse

From the project root on `perf/3ds-v7` with devkitPro installed, run these commands.

```sh
make -C tests perf-3ds
make -C tests perf
python tests/perf_report.py v7-001.csv
python tests/perf_report.py v7-002.csv --baseline v7-001.csv
```

The console output is `tests/build/perf7/vibe-perf.3dsx`. The host target runs 23 cases without graphics and writes `tests/build/perf7/host.csv`. Archive it before rerunning. This native sink drains as fast as possible, with no simulated DSP queue, device CPU quotas or realistic display scheduling. Compare host runs to host runs. Treat emulator measurements as functional checks.

### Compare two runs per build

Run this command to reproduce the archived V6 and V7 comparison. For a new pair from the same console, replace the first two paths with the new CSV files.

```sh
python tests/perf_pair.py tests/baselines/2026-12-20-3ds-v7/v7-001.csv tests/baselines/2026-12-20-3ds-v7/v7-002.csv --baseline tests/baselines/2026-12-20-3ds-v6/v6-001.csv tests/baselines/2026-12-20-3ds-v6/v6-002.csv
```

The report requires four distinct, complete captures from suites V3 to V7. It checks the audio configuration, worker report and available event counts. Verify the device and executable separately. The CSV cannot distinguish Azahar from hardware or V3 from V3.1.

Each pair of values follows the file order above. The report flags any increase in combined late blocks per scenario and per event group where available. It flags slower mean, p99, bottom-screen time or FPS when both new measurements are worse than both old ones. Check the size of each change and listen for breakup. Two trials can still reflect scheduling noise. For individual stage details, use `perf_report.py` with one file.

Run `python -m unittest discover -s tests -p test_perf_pair.py` to check the report against the archived V3.1 through V7 results and synthetic V5, V6 and V7 inputs.

## V7 experiments

V7 keeps the score, timing window and CPU settings from V6. The [preflight](baselines/2026-12-20-host-v7/README.md) covers desktop and emulator checks. On the same console, compare against 10 and 7 late blocks, at least three ready buffers and no stalls or empty queue observations. Listen for breakup. In the full stereo mix, V6 had eight late attack blocks out of 98 and ran at 6.82 FPS. Check whether triple JUNO still meets every deadline.

- Sequenced drums and sampler notes use the same short path as bank instruments. Compare dispatch time in `drums`, `sampler_8s`, `mix_all` and the live mixes. The sampler starts just once per timed run.
- Each attack block belongs to one subgroup. `pitched` includes at least one positive note-on for a part, including the sampler, and may also include drums or shots. `rhythm` contains only drum or shot starts. Releases may occur in either. In the full mix, 13 pitched blocks start nine sounds each and 36 rhythm blocks account for the other 48 starts.
- Each subgroup records block and late counts, total positive note-on callbacks (`starts`) and total pending AMY parameter changes just before application (`queued`). Pending changes include any scheduled for the future. DSP buffer depth is a separate measurement. Both reports divide these totals by the block count. The subgroup times are means in microseconds per block for the whole block, dispatch, parameter application and core 0 rendering. Empty subgroups contain zeros.
- Compare backdrop and burst times across the six live scenes. V7 reuses curve samples and ring vertices, simplifies patterned triangles and draws small circles with fewer triangles. The number, size and lifetime of the bursts are unchanged.

## V6 experiments

V6 keeps the V5 score, timing window, worker allowance and audio settings. The [V6 preflight](baselines/2026-12-20-host-v6/README.md) identifies the build and covers desktop and emulator checks. Compare both console runs with V5's 24 and 19 late blocks, minimum observed queue depth of three, zero stalls and zero empty queue observations. Check for breakup by ear.

- AMY skips the empty mix for oscillators already rendered in a chain when no external render hook is installed. A stationary centre pan uses the same fixed-point gain for both channels. Compare the triple JUNO attack and steady rendering costs, late counts and overall means. Check that triple DX7 and the static full mix still meet every deadline.
- Each group's `weight0` and `weight1` are **sums** of AMY's estimated oscillator costs on each core over the group. The corresponding `late_weight0` and `late_weight1` cover only its late blocks. Subtract the late sums and divide by the on-time count to get a mean for timely blocks. The reports do this for attacks and show a dash when a group is empty. Weights estimate rendering work for scheduling. The stage timers measure elapsed time.
- The 3DS caches text layouts, groups title draws, skips off-screen bursts and draws tiny circular caps with fewer triangles. The graphics tests measure `ui_backdrop_ms`, `ui_scope_ms`, `ui_bursts_ms` and `ui_overlay_ms` per submitted frame, summed over the enabled eyes. Overlay includes HUD, effects, cards and remaining top-screen setup. The four fields divide up left plus right wall time and include audio preemption. They are -1 without frames. Compare full stereo against V5's 5.16 FPS and 15 late blocks across two runs.

## V5 experiments

V5 keeps the [V4 hardware workloads](baselines/2026-12-20-3ds-v4/README.md), CPU request and audio settings. The two complete V4 runs recorded **48 late blocks each**, including 44 across both triple-synth scenarios over two runs. All 44 coincided with note starts. The V5 benchmark is separate from the installed app. The [preflight results](baselines/2026-12-20-host-v5/README.md) identify the build and cover the audio and MIX screen checks.

- Plain bank notes reuse a default event on the audio thread. The generated AMY copy skips the unrelated parameter checks between its pitch and velocity handlers. Compare triple JUNO and DX7 late attacks, attack times, release times, p99 and level. Confirm queue depth, stalls and any audible issues.
- Within each event group, `dispatch_us` measures the app's sequencer callback and brightness updates. `apply_us` covers AMY's sequencer and due deltas. Both are included in `events_us`, which also covers clock and lock work. The `late_dispatch_us`, `late_apply_us` and `late_render0_us` columns average **only** that group's late blocks. A zero with no late blocks has no timing significance.
- The MIX page renders idle dial faces into a 128 ? 128 texture. The grabbed dial, labels, faders, meters and animated backdrop are still live. If the texture or depth buffer cannot be allocated the original drawing code remains in use. In each visual scenario compare `ui_cache_frames` with `ui_frames`, then compare `ui_bottom_ms` and submitted FPS with V4. The bottom-screen time includes preparation of the texture. The full stereo mix on V4 submitted 4.82 FPS in each run.
- V5 adds timer reads. Compare both passes against V4 before attributing a change to the code. Hardware validation of the real app should also include moving a dial through its range, releasing it, changing themes, and switching in and out of MIX.

## V4 experiments

The [two complete V4 hardware runs](baselines/2026-12-20-3ds-v4/README.md) are `v4-001.csv` and `v4-003.csv`. The intervening file had no data rows.

All 29 console scenarios, the rate, the buffer sizes and the CPU request match [V3.1](baselines/2026-12-20-3ds-v3.1/README.md). The probes add some overhead. Compare both runs before attributing small differences to a change. See the [V4 preflight checks](baselines/2026-12-20-host-v4/README.md) for the build identifier and desktop results.

- Each triple-synth scenario missed 25 deadlines in each V3.1 run. V4 queues plain bank notes in one pass per note. Compare `juno_three` and `dx7_three` p99, late counts and `events_us`. A block with a note start counts as `attack` even with simultaneous releases. The other groups are releases alone, the first event-free block immediately after either kind (`follow`), and all remaining blocks (`steady`). Check waits in the follow group because rendering is pipelined.
- V4 reuses the weighted oscillator count, skips empty worker jobs and merges only buses used by the worker. Check `split_us`, `wait_us` and `merge_us` in idle, single notes and full mixes.
- SWEEP reuses filter coefficients and writes the output to history in spans when fully engaged alone. Compare `sweep` against `mix_shots`, then check `mix_fx` and `mix_all`. The `reverb_us` timer measures the unmodified reverb routine inside `mixdown_us`. It includes zero-cost blocks in its average.
- The renderer reuses circle geometry and text layout for shadows. Compare submitted FPS and p99 audio cost in all six visual tests. `ui_update_ms`, `ui_sync_ms`, `ui_left_ms`, `ui_right_ms`, `ui_bottom_ms` and `ui_submit_ms` are wall time per submitted frame, including interruptions for audio. Sync includes waiting for the previous frame. A slow section can reflect scheduling as well as drawing cost.
- Check the queue observations, worker stalls, level and audible behaviour before accepting any performance gain. A late block can be absorbed by the buffered audio.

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
- V2 through V7 use `mix_shots` as the control. `no_sends` zeros strip sends while returns remain at zero. `drive` and `crush` set one strip control to 0.4 on every strip. `tone` sets each strip to 0.65. `echo` and `reverb` set one return to 0.15 and 0.25 respectively. `sweep` automates only the master sweep. `dry_repeat` repeats the control after those tests to expose drift. Crush is a separate test and was never in the combined FX case.
- On 3DS, `dry_ui`, `fx_ui` and `all_ui` replay the dry, effects and tape mixes using the real scope, animated top scene, note bursts and MIX page. The corresponding `_3d` tests add the right-eye draw. These exercise rendering with scripted state. They exclude user input, project saves, SD streaming and other app pages.

## Reading the CSV

- `mean_us`, percentiles and `over_budget` cover the studio block through the click. `elapsed_ms` times the entire measured window. `ui_frames` counts submitted frames during that window, with up to one frame of boundary uncertainty. `ui_fps` includes any display starvation.
- `wait_us` covers the prior worker job or clearing its unused output. `merge_us` times combining the two cores. `events_us` includes the clock, safe point, sequencer and deltas. `split_us` times work estimation and handoff. `render0_us` is core 0 oscillator rendering. `core1_us` is a pipelined estimate and overlaps core 0. Do not add the two core columns.
- `mixdown_us` includes the mixer hook, so subtract `mixer_hook_us` to estimate work outside that hook. The hook includes SHOTS and routing. `transport_tape_us` includes clocks, copy and tape playback. `punch_us` and `fx_us` include history maintenance. `tail_us` covers tape recording, captures, mix playback and click. Minor timing overhead and locks are outside these subdivisions.
- `stats_us` covers the meter and scope outside the block timer. `submit_us` and `submit_max_us` cover cache flush and submission per **four-block wave buffer**. `refill_max_us` includes every buffer filled on one wake. `wake_gap_max_us` includes time spent rendering.
- `dry_edges` counts transitions into no queued or playing buffer observed by the DSP callback. `dry_callbacks` counts every callback in that state. `pre_empty` counts empty snapshots at the start of audio thread passes among `pre_checks`, with minimum depth `min_ready`. These are sampled indicators. Brief interruptions can escape observation and the file cannot confirm clicks heard at the speakers. `dsp_gaps` retains V1's staggered refill flag for diagnosis only. `worker_stalls` counts jobs reclaimed before the worker started. Unavailable host fields are -1.

See [the mixer and effects review](AUDIO_REVIEW_V2.md) for the hardware baseline and proposed experiments.
