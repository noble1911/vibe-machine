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
  and there's no JNI boundary for every control. JNI only for what C can't
  do: permissions (mic), haptics, a file picker.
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

- [x] Layout in dp from the window size and insets; upright and sideways.
- [x] Multi-touch routing: each finger owns the control it went down on.
- [x] Widgets drawn with `shapes.c` in theme colours.
- [x] Tab bar: Play, Pattern, Sound, FX, Mix, Tape, Songs.
- [x] A saved switch between the phone UI and the 3DS UI (SONGS > 3DS LAYOUT;
      PHONE UI on the 3DS UI's top screen).

### 3. Play page

- [x] Full-screen pads in the song's key, every finger its own note.
- [x] Top bar, tracks, sound stepper, octave.
- [x] Drum pads: pick the DRUMS track.
- [x] Chord pads as an option (CHORDS).
- [x] The top screen's scene in the visualiser, and full screen for performing.
- [ ] Release an APK (v0.3.0-beta) and get the user's feedback on a phone.

### 4. Pattern page
- [x] Drum grid, piano roll, 1/2/4 bars, zoom, live recording, dice, clear,
      undo, patterns A-H, the song's arrangement.

### 5. Sound page
- [x] Sound tiles and pads, the EDIT layer, DRAW, the sampler, the drum kit,
      saved sounds.
- [ ] Search or categories in the long patch lists (JUNO and DX7).

### 6. FX and PUNCH
- [x] The XY pad full width; automation steps; punch pads (several at once)
      and steps.

### 7. Mix
- [x] Strips, the picked strip's effects as sliders, MIXDOWN.

### 8. Tape and sampling
- [x] The tape page.
- [x] The microphone. Tried on the emulator only, whose microphone is silent:
      check a real recording on a phone.
- [ ] WAV import from the phone's storage (a file picker through JNI).

### 9. Songs
- [x] Save, save as, load, new, delete; names typed on our own keyboard.

### 10. Finish
- [ ] Haptics on pads (optional), tablet layout check, a phone with a 90 or
      120 Hz screen.
- [x] README, TUTORIAL, ANDROID_PORT.
- [ ] Release v0.3.0.

## Open questions

- Chord pads: the key's triads only, or 7ths too? (Triads for now.)
- The 3DS UI stays as an option for now. Remove it later?

## Log

- 2026-12-13: from the user: a vocal one-shot costs a whole part, and is hard to
  put down. The SHOTS are a fifth track on both: `source/shots.c` plays them
  outside AMY and mixes them into bus `MIX_SHOTS`; the actions are `shot_*()` in
  `core.c`, the phone's page `page_shots.c`, the 3DS's `draw_lanes()` and
  `draw_shots_view()`. Not measured on a 3DS yet.
- 2026-12-13: from the user: "you can't have 2" MIC sounds. MIC (one take for
  the song) and SAMPLE (one a part, but no editor) are now the SAMPLER: a take,
  START / END and CHOP for each part, and the library lists the other parts'
  to copy. Older songs convert as they load (`load_takes()`, `share_take()`).
- 2026-12-13: the bounce takes any mix of parts and drums (3DS too):
  `bounce_src` is a set of bits, and `bounce_pick()` switches one.
- 2026-12-13: from the user: chopping was impossible, the take had no room under
  the sounds (and none at all once chopped). MIC and DRAW have the whole page;
  the sounds are on a sheet there.
- 2026-12-12: the charm, finished: creatures on FX, the mixer's faders, the tape's
  playhead, the songs, HOME, the kit and the full-screen stage; shapes on the
  drum rows; tags and a line in place of the panels' boxes, so the confetti
  shows; pages slide in; a bundled round font (Fredoka). The picked track looks
  over the top of every sheet.

- 2026-12-12: the 3DS's charm, first half, after comparing the two side by side:
  the scene runs behind the whole top bar (`show()`), taller on PLAY and SOUND,
  and the sounds' mascots are on it, the track buttons and the sound list
  (`creature.c`). If the user likes it, next: shapes on the drum rows and icons
  on the FX, lighter panels, a rounder bundled font, small touches.
- 2026-12-12: from the user's test of v0.3.1-beta, on both front ends: a riff is
  lit only if it's what the pattern has (`groove_here`); a bounce plays the
  pattern once, records the tail and stops, onto a track you pick, MERGE or
  REPLACE (no per-track source any more); a tape track goes with its pattern
  (`TapeLabel`), and a song's rows pick the tape tracks like the parts; the tape
  stops when the song ends (`SeqClock.over`); the song has a sheet of its own with
  its progress, and tapping a pattern goes back to it.
- 2026-12-12: HOME (`page_home.c`; the 3DS's is `ui_home.c`): continue, new,
  load, your mixes, options, about. The theme and the layout moved there from
  SONGS; metronome, count-in, calm backgrounds and keep screen on are new.
  Options are the app's (`options.cfg`), so a song no longer brings its theme.
- 2026-12-12: sliders and faders have the 3DS's patterned fills. The drum grid
  and the roll draw at 1/32 and in triplets when GRID is set to them.
- 2026-12-12: QUANTIZE (`seq_set_quantize`, `quantize_track`) and the ready-made
  patterns by genre, twelve of each in twelve genres, on both. Hits can now
  start part way into a step (`late`). On PATTERN: GRID 1/16, and RIFFS.
- 2026-12-12: the tape counts in bars and follows the tempo; one-tap BOUNCE,
  loops, and BAR TO SAMPLE (`page_tape.c`; the 3DS's TOOLS sheet).
- 2026-12-12: from the user's test of v0.3.0-beta: where the music is was
  missing, so `beats()` puts the bar, the four beats and the steps under the
  transport on every page (and on the stage while recording), and PATTERN has
  pads to record with. Rows ran together, so controls are grouped in labelled
  panels (`section()`), and the transport and the tabs sit on bands.
- 2026-12-12: ready-made patterns (`source/grooves.c`, `groove_pick`) on both:
  RIFFS on the PATTERN page, hold the SEQ dice on the 3DS. Built in and
  original; reading the user's own .mid files isn't built.
- 2026-12-12: colours checked on every page in all nine themes. Actions are in
  full colour, switches that are off are plain cards with a coloured corner
  (they were all a pale tint), and a theme's white never marks what's picked.
- 2026-12-12: from the user's first look: the pads have the 3DS keys' colours
  and turning shapes again; the visualiser is the 3DS's top screen
  (`ui_draw_scene`) and fills the screen when tapped; the key strip is the same
  on every page that has it (`pads_strip` cuts it off the page first).
- 2026-12-12: steps 2 to 9 built: every page is the phone's own, so there was
  never a need to show a 3DS page in a tab. Names use a keyboard drawn in C,
  not Android's (no JNI, and it matches). Three parts and DRUMS are one list
  of "tracks" across the pages. Back must be pressed twice to leave, because a
  finger sliding off a pad at the edge is Android's back gesture. Checked on
  the emulator, upright and sideways, and with 20,000 random touches. Next: the
  user tries it on a phone.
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
