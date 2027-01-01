# Android port

The phone's own interface is in `android/phone/`;
[ANDROID_UI_PLAN.md](ANDROID_UI_PLAN.md) tracks it across sessions.

## Status

Working: the phone UI (every page, portrait and landscape), the 3DS UI with
its button strip as an option, gamepads and keyboards, sound (AAudio, 48 kHz,
two-core AMY), the microphone, the sequencer, tape, FX, saving and loading
(autosave, songs; a save as the app goes into the background), every theme.
Release APKs are signed with the project key.

In v0.7.0, [Online Songs](TUTORIAL.md#online-songs) in Your Mixes shares
editable projects with other Android and 3DS users. [My Riffs](TUTORIAL.md#ready-made-patterns)
on PATTERN keeps individual parts and beats on this device. Tap the
version on the main menu to read the release history offline.

Not yet: importing a WAV from the phone's storage (files must be put in the
app's folder over USB), haptics, and the 3D slider (one eye only). In the 3DS
UI a new song still takes the suggested name.

The phone UI: `main.c`'s loop calls `phone_frame()` instead of its own frame
while `phone_on()`. It's immediate mode: a widget (`widgets.h`) draws itself
and returns what the fingers did to it in one call. A finger belongs to the
control it went down on until it lifts; while a sheet is up, only the sheet
gets fingers. A control's `ID(i)` comes from its file's `FILE_ID` and its line,
so each page needs a `FILE_ID` of its own. Pages call `core.c` and draw with
`shapes.c`, in units of dp. Which UI, and the Play page's settings, are kept
in `vibe-machine/phone.cfg`.

Frame rate: `gfx_gles.c` holds the loop to 60 fps on 90 and 120 Hz screens
(`pace()`), because `core.c` counts frames, as it does on the 3DS.

The microphone: `mic_android.c` opens an AAudio input stream and resamples it
to `SAMPLER_RATE`. The permission is asked for through JNI the first time.

Latency: Android builds `audio_out.c` with 24 one-block (128-frame) wave
buffers, and the shim hands a played buffer back only while the queue is
under a target of one AAudio burst plus two blocks (at least 384 frames).
On a phone with 96 to 240-frame bursts that is 8 to 10 ms queued, plus
AAudio's own two bursts. Underruns go to the log
(`adb logcat -s VibeMachine`).

"Not responding" reports, with no cable: after Android closes the app for
an ANR, the next launch reads the system's record of it
(`ApplicationExitInfo`, Android 11 and later, through JNI in
`anr_report.c`), saves the whole thread dump as
`vibe-machine/anr-<time>.txt` and shows the reason and the top frames of
Android's `main` thread and of ours over the screens, once. Our threads are
named for it: `vm-ui` (main.c's loop) and `vm-thread<n>`. Android only
counts key events toward an input ANR here: a touch the loop is slow to
take never raised one in testing, a key (a gamepad's, a keyboard's) did.

Leaving and coming back: the stream is closed in the background and a new one
opened on return. Phones can drop a paused stream without saying so, which
left the app silent. A stream that stops calling back for a second is
reopened too, and an open that fails is tried again twice a second
(`ndsp_android_service`).

Mixdowns: `main.c` writes them in the app's own folder, which Android 11 and
later hide even from file managers. `mixes_android.c` copies each one to the
shared `Music/Vibe Machine` through MediaStore (Android 10 and later, no
permission), after a mixdown and at launch for any not copied yet
(`mixes/.in-music` lists those that have been).

Files: `android/shim/` (`3ds.h`, `citro2d.h`, and `sys.c` locks, threads
and clock; `gfx_gles.c` drawing and text; `ndsp_aaudio.c` sound;
`platform.c` lifecycle, layout, input and the button strip; `anr_report.c`;
`mixes_android.c`; `mic_android.c`),
`android/phone/` (`phone.c` the shell, tabs and sheets; `widgets.c`; a
`page_*.c` per tab),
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
| hid: keys, touch, circle pad | `main.c` | multi-touch: bottom-screen touches become the stylus; a button strip gives L/R, the circle pad's four directions, SELECT/START; physical gamepads and keyboards map to every key |
| `romfs:/drums.bin` | `engine.c` | packed as an APK asset, extracted to app storage on first run |
| `sdmc:/3ds/vibe-machine` | `storage.h`, `main.c` | app-specific external storage (`/Android/data/<pkg>/files`), so songs and WAVs can be reached over USB |
| mic | `mic.c` | AAudio input, with the RECORD_AUDIO runtime permission |
| 3D slider, right-eye target | `main.c` | slider reads 0; only the left eye is drawn |

The shim lives in `android/` and provides headers named `3ds.h` and
`citro2d.h` on the Android include path only, so `source/` changes are kept
to a handful of `#ifdef __ANDROID__` lines (paths, the main loop's entry,
the sample rate).

`main()` stays the app's loop: `android_main` (NativeActivity, no Java)
starts it on its own thread; `aptMainLoop()` pumps Android events, blocks
while the app is in the background and returns false on destroy.
`C3D_FrameEnd` swaps the EGL buffers.

## Screen layout (the 3DS UI)

Portrait, both screens at the phone's full width (so the bottom screen,
the one you play, is 25% bigger than the top), stacked low where thumbs
reach, then one strip of buttons: L, R, OCT- OCT+ and <SND SND> (the
circle pad's directions: SELECT with <SND / SND> bends, as SELECT + circle
pad does on the 3DS), SELECT, START. The bottom screen's own eight keys
stand in for the D-pad and A/B/X/Y; gamepads and keyboards still have
them. A phone too short for both screens shrinks the top one first.
Touches on the bottom screen map back to its 320x240 coordinates. Unlike
the 3DS, Android multi-touch lets you hold a button and touch the screen at
once. Every finger on a note key plays: the shim turns it into that key's
button (`ROLE_KEY` in `platform.c`), and each button holds its own note in
`main.c`. A second finger on a key that's already down strikes it again.
Everywhere else on the bottom screen one finger at a time is the stylus, so
a slider can be dragged while keys play. (v0.2.0 had a full 3DS button pad instead; it took half the screen.)

Portrait leaves about a third of a 20:9 phone empty: the screens are as
wide as the phone already. Turned sideways (the app follows the phone,
`fullUser`, so the rotation lock holds), the screens sit side by side: the
top one, then the bottom one as tall as the phone (the same 3.375x as in
portrait on a 1080x2400 phone; more on a wider one), the top one at least
half its scale. The buttons go in a column at each edge: L, OCT+, OCT-,
SELECT on the left, R, <SND, SND>, START on the right. Each button's touch
area tiles its column, so there are no dead gaps. Rotating doesn't restart
anything (the manifest's `configChanges`); `layout()` reads the window's
size every frame.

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
6. Mic via AAudio input (done). Later: gamepad polish, performance.
