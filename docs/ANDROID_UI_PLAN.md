# Android phone UI: plan of action

The working plan for giving Android its own interface. Each session starts
here, does the next unticked item, ticks it, and adds a line to the log at
the bottom. `docs/ANDROID_PORT.md` covers the port as it is (shim, audio,
build, CI); this file covers what comes next.

## Why

As of v0.2.2 the Android app is the 3DS app, scaled:

- **It wastes the screen.** The two 3DS screens have a fixed shape. Upright
  they fill about two thirds of a 20:9 phone; sideways they sit side by side
  with bands around them.
- **Its controls are 3DS workarounds.** L, R, SELECT, START, OCT and SND
  exist because the 3DS touchscreen reads one point, so chords come from
  holding L (`PLAY_CHORD`) and drums from holding R (`PLAY_DRUM`). A phone
  reads ten fingers: chords can be played directly, and those buttons
  mean nothing to someone who never held a 3DS.
- **It's sized for a stylus.** 320x240 targets, no scrolling, no
  text entry.

## Decisions

- **One repo, no fork.** The sound side (engine, seq, fx, tape, punch,
  mixer, sounds, storage, sampler: ~6k lines) stays shared, so a fix lands
  once and songs stay compatible between the 3DS and the phone. Only the
  front end differs.
- **The phone UI is C on the existing GLES shim, not Kotlin/Compose.** It
  reuses `shapes.c`, `motif.c` and `theme.c` (the Memphis look and the
  themes come for free, and CLAUDE.md's "draw with theme colours" holds),
  there's no JNI boundary for every control, and a page with no phone version
  yet can still show the 3DS page in a rect (the shim already does that).
  JNI only for what C can't do: the soft keyboard for names, haptics,
  permissions (mic).
- **No 3DS buttons in the phone UI.** Every action L/R/SELECT/START gave
  becomes a labelled control on the page that uses it. Gamepads and
  keyboards keep their 3DS mapping.
- **The 3DS build doesn't change behaviour.** Every step keeps `make`,
  `make -C tests` and the CI probes passing.

## Architecture

```
source/            shared C: engine, seq, fx, ... (unchanged)
source/core.c/.h   NEW: the app's state and actions, no drawing, no hid
source/main.c      3DS: buttons + stylus -> core actions; ui*.c draws
android/shim/      3ds.h / citro2d.h stand-ins, GLES, AAudio, lifecycle
android/phone/     NEW: phone UI: layout in dp, multi-touch, widgets,
                   pages; calls core actions; draws with shapes.c
```

`main.c` (4.4k lines) is where input handling and the app's logic are mixed
(`select_sound`, `change_patch`, `switch_part`, `set_key`, `set_arp`,
`start_pressed`, `save_song` / `load_song` / `new_song`, `mix_*`, `tape_*`,
`undo_*`, `punch_*`, `roll_*` ...). They act on `AppState` (`app.h`). Step 1
moves them, with `AppState`, into `core.c` so both front ends call the same
code.

## Steps

### 0. Release what we have

- [x] v0.2.2: landscape layout; "not responding" report on next launch.
- [ ] Get a screenshot of the ANR report from the phone, if the dialog shows
      again (tap **Close app**, reopen). Fix whatever it shows.

### 1. Split the logic out of main.c (`source/core.c`)

- [x] List every function in `main.c` as *action*, *3DS input* or *3DS view*.
      The list is now `core.h`: what's declared there is an action (grouped
      by what it acts on); everything left in `main.c` is 3DS input, the
      frame loop, or the story / demo / tuning builds.
- [x] Move `AppState` ownership and the actions into `core.c` / `core.h`,
      a group at a time (sound and parts; key and arp; transport; songs and
      autosave; mix; tape and recording; punch and FX automation; undo).
      Each group is one commit; the 3DS build is checked in Azahar after it.
- [x] `core.c` builds on a PC: a probe in `tests/` drives a few actions
      (pick a sound, play a note, save and load a song) and checks the state.
- [x] Android still runs the 3DS UI on top of it, unchanged.

Done when: `main.c` only maps 3DS input to core actions and draws; CI green.

### 2. The phone shell (`android/phone/`)

- [ ] Layout in dp from the window size and insets (status bar, gesture bar,
      cutout); upright and sideways.
- [ ] Multi-touch routing: each finger owns the control it went down on.
- [ ] Widgets drawn with `shapes.c` in theme colours: button, toggle,
      slider/knob, tabs, scrolling list, value stepper. Text at any size
      (the font atlas already scales).
- [ ] Tab bar: Play, Pattern, Sound, FX, Mix, Tape, Songs. A tab whose page
      isn't built yet shows the 3DS page, scaled to fit.
- [ ] A switch between the phone UI and the 3DS UI while both exist
      (setting, saved).

### 3. Play page (first thing to try on the phone)

- [ ] Full-screen pads in the song's key: two octaves, several fingers at
      once make a chord, sliding glides from pad to pad, lit while sounding.
      (Check the engine's voices per part for 10 fingers.)
- [ ] Top bar: play/stop, tempo, the part (1-3, drums), its sound's name
      (tap: a list; swipe: next/previous), octave - / +.
- [ ] Drum pads: one tap switches the pads to the kit (what holding R did).
- [ ] Chord pads as an option: one finger plays the key's chord (what
      holding L did), for people who want it.
- [ ] Release an APK (v0.3.0-beta) and get the user's feedback on a phone.

### 4. Pattern page
- [ ] Step grid per part and drum lane, 1/2/4 bars, scrolls; record live from
      the Play pads; piano roll for a part; repeat bar, clear, undo.

### 5. Sound page
- [ ] Sound browser (categories, search), macros as big sliders, EDIT
      layer, DRAW wave, the drum KIT editor; presets save/load.

### 6. FX and PUNCH
- [ ] The XY pad full width; FX automation cells; punch-in pads and steps.

### 7. Mix
- [ ] One channel strip per part + drums, scrolling sideways; fader, meter,
      DRIVE, CRUSH, ECHO, VERB, TONE, PAN, MUTE, SOLO; MIXDOWN.

### 8. Tape and sampling
- [ ] Tracks, speed strip, takes; WAV import; the microphone (RECORD_AUDIO
      permission via JNI, AAudio input; `mic_android.c` is a stub today).

### 9. Songs
- [ ] Song list, new / save / save as / load; the soft keyboard for names
      (JNI), replacing the shim's `swkbdInputText` stand-in.

### 10. Finish
- [ ] Remove the 3DS-page fallback and the UI switch once every page exists.
- [ ] Haptics on pads (optional), tablet layout check.
- [ ] README, TUTORIAL (an Android section with phone screenshots),
      ANDROID_PORT; release v0.3.0.

## Open questions

- Chord pads: the key's triads only, or 7ths too? (Ask when step 3 is up.)
- Does the top screen's content (sequencer view, part name, the scene)
  belong on the Play page, or is it dropped on phones?
- Keep the 3DS UI as an option forever (for gamepad players), or remove it?

## Log

- 2026-12-12: step 1 done: `source/core.c` (2.5k lines) split out of `main.c`;
  `tests/core_probe.c` drives it with the real engine. All five 3DS build
  variants and `make -C tests` pass.
- 2026-12-12: three fixes from the phone: every other tap was ignored (tabs,
  steps and buttons too; the real cause of the dropped notes), no sound after
  coming back to the app, and mixdowns now also go to Music/Vibe Machine.
- 2026-12-12: the 3DS UI's note keys take several fingers at once (fast
  playing dropped every other note). `adb emu event send` injects
  multi-finger touches on the emulator (`sendevent` is refused there).
- 2026-12-10: plan written. v0.2.2 released (landscape, ANR report). Phone
  UI to be C on the GLES shim, built on a `core.c` split out of `main.c`.
