# Vibe Machine: notes for contributors and agents

A 3DS homebrew synth / groovebox. C11, devkitARM + libctru + citro2d, with
the AMY synth library as a pinned git submodule.

## Build and run

```sh
make                       # -> vibe-machine.3dsx (needs devkitPro 3ds-dev)
make clean
sh tools/azahar-sd-setup.sh   # once: emulator-only DSP placeholder
open -a /path/to/Azahar.app vibe-machine.3dsx
```

CI: `.github/workflows/build.yml` builds in `devkitpro/devkitarm` and
uploads `vibe-machine.3dsx` as an artifact; `v*` tags publish a release.

## Target hardware: original 3DS

- ARM11 at 268 MHz. Audio CPU is the constraint, not graphics. Design every
  feature for the original model; the New 3DS is a bonus, not the target.
- About 64 MB of app memory.
- The touchscreen is resistive and reports **one** point. No multi-touch
  chords: chords come from buttons (hold L).
- The DSP mixes 24 hardware channels. Plain sample playback (drums, tape)
  should eventually use extra ndsp channels instead of CPU.

## Hardware performance baseline (14 December 2026)

Start with [the original-console runs](tests/baselines/2026-12-14-3ds-v2/README.md),
[the code review](tests/AUDIO_REVIEW_V2.md) and [reproduction steps](tests/PERF.md).
Build with `make -C tests perf-3ds`. The standalone V3 harness uses production
audio code and the MIX renderer. Its timing probes are excluded from normal
builds. Keep core 1 at 65% when comparing. The dry, FX and full MIX page tests
averaged 12.4, 3.49 and 1.4 submitted frames/s respectively. No empty queue
was observed in either run. The old staggered gap counter can overcount.
Drive added 574 us/block across all strips. The full mix nearly consumes
the 3.911 ms budget once submission and metering are included. Prioritise
measuring those paths before changing the synth. Keep emulator and host
results separate from hardware. V1 and V2 CSVs are under tests/baselines/.
V3 tests fixed-point drive and batching of held crush samples with the same
score. It separates DSP flush from queue handoff. The [two V3 runs](tests/baselines/2026-12-14-3ds-v3/README.md)
cut the added drive and crush costs by 68% and 80%. Full MIX rose to 3.83
FPS. Triple Juno and DX7 still missed 25 deadlines per run each. V2 and V3
drew a false firmware alert during graphics tests, fixed in V3.1.

## Threading rules

- `engine.c` is the **only** file that calls AMY. Everything goes through
  its functions, which take one `LightLock`.
- The audio thread (`audio_out.c`) runs on the app core at a higher priority
  than the UI. Never block it on the UI, the filesystem or the network.
- ndsp's callback only signals an event; the refill happens on our thread.
- The sequencer clock (`seq_advance`) runs on the audio thread once per AMY
  block (128 samples, ~3.91 ms on 3DS), so steps follow the sample clock. It must
  never call into UI code; the UI polls `seq_status()` / `seq_snapshot()`
  once per frame instead.

## Conventions

- `core.c` holds the app's state (`g_app`, `app.h`) and everything you can do
  to it; `main.c` is the 3DS front end (buttons, stylus, both screens) and
  `android/phone/` the phone's. An action belongs in `core.c`, with neither
  input nor drawing in it, so both can call it. `tests/core_probe.c` drives it
  on a PC.
- Keep logic that doesn't touch hardware (like `music.c`) free of 3DS and
  AMY includes, so it can be unit-tested on a PC later.
- After bumping the AMY submodule, run `python3 tools/gen_patch_names.py`
  and commit the regenerated `source/patch_names.h`.
- AMY's sample rate is fixed at 44.1 kHz upstream; ndsp resamples to the
  DSP's native ~32.7 kHz. Rendering at 32.7 kHz would save about 25% CPU,
  but needs an upstream change to AMY (`AMY_SAMPLE_RATE` cannot currently be
  overridden).
- LOAD numbers from Azahar are not real-hardware numbers.
- Visual style is loud 90s Memphis with switchable themes (`theme.c`).
  Draw with `shapes.c` / `motif.c` and theme colours, never hard-coded
  ones (the Vapor Sunset scene is the one exception). The top screen is
  stereoscopic; give every new layer a depth in `ui_top.c` (positive =
  behind the screen).
- `make DEMO=1` builds a silent attract mode that cycles themes, handy for
  screenshots in Azahar. Never ship it.
- Never use citro2d's ellipse/circle primitive: it does not render in
  Azahar at any size. `sh_circle()` draws triangle fans; use it.
- New synth engines go in `sounds.c` as AMY patch strings. Run
  `make -C tests`: the probe fails if a sound is silent or a macro has no
  audible effect. AMY evaluates `mod0`/`mod1` once per block, so use
  `ALGO` operators (not mod-source FM) for audio-rate FM.
- `fx.c`, `punch.c`, `tape.c`, `dice.c`, `grooves.c`, `storage.c`, `sampler.c`, `shots.c`, `wav.c`, `click.c`, `mixes.c`, `crew.c`, `crewplay.c`, `crewmorph.c` and `seq.c`
  must keep building on a PC (seq.c switches its lock on `__3DS__`):
  `make -C tests` runs probes for all of them. Timing changes to the
  sequencer must keep `tests/seq_probe` passing.
- MY SYNTHS (`crew.c`, `crewstock.c`, `crewplay.c`, `crewmorph.c`; `tests/crew_probe`) isn't
  AMY's: `crewplay_mix()` adds it to the part's bus in `engine_render_block()`.
  One rule: what goes IN comes OUT changed, and a creature touches only what its
  OUT is wired to. It's sound 20 in memory and 21 in files. `sound_count()`
  hides it on the 3DS until its cost is measured there and it has a screen.
  Its phone UI is `crewdraw.c` and `page_studio.c`.
- `docs/TUTORIAL.md` is the user guide and `README.md` the overview: when
  a control, label or page changes, update them in the same commit.
  Screenshots in `docs/images/` come from `make DEMO=1` runs in Azahar.
- Android (`android/`, see `docs/ANDROID_PORT.md`) builds the same
  `source/` against `android/shim`, which provides `3ds.h` and `citro2d.h`
  on Android's include path only. A new libctru or citro2d call in
  `source/` needs a shim version too, or the Android build breaks (CI's
  `android` job). The phone's UI is `android/phone/`: immediate mode, theme
  colours only and always through `hue()` (never white on a white card), buttons
  `OFF` / `ON` for switches and `ACT` for actions, each group of controls under a `section()` tag (no box behind it: the confetti shows), lists that can be empty say so with `nobody()`, creatures from `creature.c`, one `FILE_ID` per file, and no 3DS buttons. Keep `#ifdef __ANDROID__` in `source/` to a minimum. Its font is `android/assets/font.ttf` (Fredoka, ASCII only: OFL, text beside it). The
  release signing key is in the repo secrets (`VM_KEYSTORE_*`); never
  commit a keystore.
- The website is `docs/` on main (GitHub Pages: merging publishes it). `index.html`
  is the landing page, with `assets/home.css` and `home.js` (the creatures as SVG,
  the scenes that step as you scroll, the band's loop in `media/band/`, the app's
  themes); `site.css` is shared with the manual. It must still read without
  JavaScript and stay still under `prefers-reduced-motion`. `?at=band,3` opens a
  scene at a step, for screenshots.
- Original visual design only: no copying another product's graphics,
  characters or names.

## Radio and sample fitting (v0.5.2-beta)

- See README for both UI paths. `source/radio.c` owns exclusive playback.
  `source/radio_stream.c` decodes on a worker. Android adds MediaCodec for
  the two AAC feeds. The shared list in `romfs/radio.txt` uses direct HTTP
  MP3. Check candidates with `make -C tests radio STATIONS=http://host/path`.
- Keep the 16,364 Hz history in source frames. The 3DS and Android output
  rates differ. History advances only for PCM handed to playback.
- FIT renders the current trim via `sampler_stretch` in `source/sampler.c`.
  Preview uses a temporary clip and Apply commits through core.c. Keep WSOLA
  and network work off the synth audio path.
- `make -C tests all radio` checks duration, pitch, wrap and rate conversion.
  On device, switch stations, grab eight seconds, preview, cancel, apply,
  then load that part onto SHOTS.
