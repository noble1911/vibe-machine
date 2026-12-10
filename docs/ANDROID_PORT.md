# Android port

## Status

Working: both screens (portrait), touch, the on-screen pad, gamepads and
keyboards, sound (AAudio, 48 kHz, two-core AMY), the sequencer, tape,
FX, saving and loading (autosave, songs; a save as the app goes into the
background), every theme. Release APKs are signed with the project key.

Not yet: the microphone (needs RECORD_AUDIO and AAudio input), typing a
song's name (the shim's `swkbdInputText` takes the suggested name),
landscape, and the 3D slider (one eye only). Audio latency is about
2048 frames of queue (`audio_out.c`'s four wave buffers) plus AAudio's
two bursts; smaller buffers on Android are a later tuning step.

Files: `android/shim/` (`3ds.h`, `citro2d.h`, and `sys.c` locks, threads
and clock; `gfx_gles.c` drawing and text; `ndsp_aaudio.c` sound;
`platform.c` lifecycle, layout, input and the pad; `mic_android.c`),
`android/app/` (Gradle, CMake, manifest, icons).

## The plan

## Approach: same C, a thin platform layer

The app is ~14k lines of C. Everything that matters (AMY, the sequencer,
FX, tape, storage, sounds) is already portable and builds on a PC for the
probes. What ties it to the 3DS is a small API surface:

| 3DS API | Uses | Android replacement |
|---|---|---|
| citro2d: rectangle, triangle, line, text, scene/target | ~15 calls in `shapes.c`, `ui*.c`, `main.c` | GLES 2 batched triangle renderer, text through stb_truetype + a font atlas |
| `LightLock`, `LightEvent`, `threadCreate`, `svcSleepThread`, `svcGetSystemTick` | engine, audio, seq | pthreads, `clock_gettime` (ticks scaled to `SYSCLOCK_ARM11`) |
| ndsp (wave buffers + frame callback) | `audio_out.c` | a small ndsp emulation on AAudio: the AAudio callback consumes queued wave buffers and fires the ndsp callback, so `audio_out.c` keeps its design (callback signals, our thread refills) |
| hid: keys, touch, circle pad | `main.c` | multi-touch: bottom-screen touches become the stylus; an on-screen pad gives D-pad, A/B/X/Y, L/R, START/SELECT; physical gamepads and keyboards map to the same keys |
| `romfs:/drums.bin` | `engine.c` | packed as an APK asset, extracted to app storage on first run |
| `sdmc:/3ds/vibe-machine` | `storage.h`, `main.c` | app-specific external storage (`/Android/data/<pkg>/files`), so songs and WAVs can be reached over USB |
| mic | `mic.c` | stubbed in the first version (needs the RECORD_AUDIO runtime permission: later, AAudio input) |
| 3D slider, right-eye target | `main.c` | slider reads 0; only the left eye is drawn |

The shim lives in `android/` and provides headers named `3ds.h` and
`citro2d.h` on the Android include path only, so `source/` changes are kept
to a handful of `#ifdef __ANDROID__` lines (paths, the main loop's entry,
the sample rate).

`main()` stays the app's loop: `android_main` (NativeActivity, no Java)
starts it on its own thread; `aptMainLoop()` pumps Android events, blocks
while the app is in the background and returns false on destroy.
`C3D_FrameEnd` swaps the EGL buffers.

## Screen layout

Portrait: the top screen (400x240) scaled to the phone's width, the
bottom screen (320x240) under it at the same scale, then the button pad.
Touches on the bottom screen map back to its 320x240 coordinates. Unlike
the 3DS, Android multi-touch lets you hold a button and touch the screen at
once. Landscape (screens side by side, pad on the edges) comes later.

## Audio

AMY renders at 48 kHz on Android (`VM_AMY_SAMPLE_RATE=48000`), the native
rate of nearly all phones, so nothing is resampled. AAudio low-latency
mode, 128-frame blocks as on the 3DS. Code that hard-codes 44100 gets
audited.

## Build

- `android/`: a Gradle project (AGP 8, CMake, NativeActivity,
  `hasCode=false`), min SDK 26 (AAudio), target SDK 35, `arm64-v8a` and
  `armeabi-v7a` (plus `x86_64` for the emulator).
- CMake compiles `source/*.c` (except the 3DS-only files it replaces), a
  dual-core AMY copy made by `tools/amy-dualcore.sh`, and the shim.
- `romfs/drums.bin` (from `tools/make-drums.sh`) goes in as an asset.

Local toolchain (Windows), all on D: (C: and E: are nearly full):
`D:\android\sdk` (cmdline-tools, platform-tools, platform 35,
build-tools, NDK, CMake), `D:\android\gradle` (`GRADLE_USER_HOME`),
`D:\android\avd` (`ANDROID_AVD_HOME`, if an emulator is used). The JDK
already installed (Corretto 21) is enough.

## CI and release

A new `android` job in `.github/workflows/build.yml` on `ubuntu-latest`
(SDK and NDK are preinstalled) builds `vibe-machine.apk`. A release
keystore lives in repository secrets so every release is signed by the
same key (Android refuses an update signed by another key). The tagged
release step moves into its own job that waits for the CIA and the APK and
publishes both with the 3DS files.

## Milestones

1. Shim compiles: the app links for Android.
2. Draws: both screens and the pad in portrait, touch works.
3. Sounds: AAudio out, sequencer plays.
4. Storage: save/load, songs, WAV export to app storage.
5. CI builds a signed APK; release with the 3DS artifacts.
6. Later: mic via AAudio input, landscape, gamepad polish, performance.
