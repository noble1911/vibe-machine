# Vibe Machine

**A pocket synth, drum machine and sampler for Nintendo 3DS homebrew and Android.**

[Get Vibe Machine](https://noble1911.github.io/vibe-machine/#get-it) ·
[Watch the 1:40 studio tour](https://noble1911.github.io/vibe-machine/#watch) ·
[Manual](https://noble1911.github.io/vibe-machine/manual.html) ·
[Discussions](https://github.com/noble1911/vibe-machine/discussions)

**New in v0.7.0** · [Download and remix Run It Back](docs/TUTORIAL.md#online-songs),
share an editable song, or [save a riff](docs/TUTORIAL.md#ready-made-patterns)
for your next track. Both features are on 3DS and Android.

## Build your own synth

**MY SYNTHS is on 3DS and Android.** Pick one of 11 patches or
roll the dice. Drag a wire from WOBBLE to FILTER, play a chord and move
the XY pad while the sequencer runs. Save your patch to the library and
save the song to keep its own copy. Both platforms read the same synth
and song files.

[![The NEON GROWL patch on 3DS](docs/images/3ds-studio.png)](https://noble1911.github.io/vibe-machine/#watch)

- **3DS** — open [MY SYNTHS](docs/TUTORIAL.md#my-synths-on-3ds) from the main menu, or pick a part and tap **SYNTH → page 2 → MINE → EDIT**. Save your song first if you want to keep the current sound.
- **Android** — open [MY SYNTHS](docs/TUTORIAL.md#my-synths-wire-up-your-own) from the main menu, or choose it on **SOUND** and tap **EDIT**.

## Make a beat

Play three instrument parts alongside drums and eight SHOTS pads. Start with
20 built-in sounds, including the Juno-6 and DX7 banks, or load a synth you
made. Browse 192 riffs in 12 styles, save your own beats and melodies, draw notes in the piano roll
or record live. Build a kit from 155 drum samples or your own recordings.

Grab a loop from the radio, fit it to the tempo and chop it across the keys.
Bounce a part to one of four tape tracks, then reuse that part. Chain eight
pattern slots into a song and export a stereo WAV.

![Vibe Machine: the sequencer, the song browser, the DX7 patch dots and the PLUCK creature pad, in four of its nine themes](docs/images/hero.png)

## From nothing to a finished song

[![Vibe Machine making a song from nothing: drums, bass, chords, a second bar, mix, variation, a recorded filter sweep, arrangement, save and mixdown](docs/media/zero-to-song.gif)](docs/media/zero-to-song.mp4)

**[▶ Watch the full video, with sound](docs/media/zero-to-song.mp4)** (2½
minutes). That's the app playing itself: the story build (`make STORY=1`)
taps and drags through the real touchscreen code, and ends with the song
mixed down to a WAV. The ten steps are written out in the
[tutorial](docs/TUTORIAL.md#from-nothing-to-a-finished-song).

**[Watch the v0.6.0 studio tour](https://noble1911.github.io/vibe-machine/#watch)** for the synth maker, radio sampling, time stretch, SHOTS, tape bounce and the Android controls.
The **[classic 3DS tour](docs/media/feature-tour.mp4)** covers the earlier layout, including wave drawing, drum kits and punch effects.
The [video guide](docs/VIDEOS.md) lists the chapters, versions and recording methods for all three films.

> **New here? Read the [tutorial](docs/TUTORIAL.md).** It walks through
> every screen and has recipes for your first beat, your first tape track
> and sampling your own voice.

## What's in it

| | |
|---|---|
| ![SOUND page](docs/images/sound.png) | **SOUND**: tone, echo, reverb and volume; the song's **key** (any root, major, minor, modes, pentatonics, blues); the **arpeggiator** (up, down, up-down, random; 1/8 to 1/32; 1–2 octaves; records into patterns); the SONGS browser, and the **main menu**: continue, start or load a song, open MY SYNTHS, play back your mixes and change the options (nine colour themes, metronome, count-in). |
| ![SEQ page](docs/images/seq.png) | **SEQ**: a 16-step sequencer with a synth row, accents and eight drum lanes, plus a **piano roll** for melodies, chords and long notes, and lanes for the SHOTS. Eight pattern slots (A–H) of 1, 2 or 4 bars each, arranged into a song. Swing, live recording with **quantize** (1/4 to 1/32, triplets, or off; the grid and the roll draw at 1/32 and triplets too), a dice that rolls new grooves, and 192 [**riffs**](docs/TUTORIAL.md#ready-made-patterns) across 12 genres that fit the song’s key. Tap **RIFFS** to choose drums or a part, preview each pattern, filter by genre and save your own riffs. |
| ![SYNTH creature pad](docs/images/synth-creature.png) | **SYNTH** has 20 built-in choices across two pages. Tap **MINE** on page 2 for your own synths. Drag the mascot around the pad to play its two macros. **DRAW** lets you draw the wave itself. On a built-in sound, use **EDIT** to draw its envelope, play its filter and LFO on XY pads, make it MONO with GLIDE, stack unison, brighten a DX7, MUTATE it, store A and B and MORPH between them. **PRESET** saves and loads your sounds. |
| ![MY SYNTHS on the 3DS](docs/images/3ds-studio.png) | **MY SYNTHS** lets you wire creatures together with the stylus. Play with the buttons while you edit, drag on the large XY pad and save your patch for another song. |
| ![SYNTH EDIT, drawing the envelope](docs/images/synth-edit.png) | **EDIT**: drag the envelope's handles; FILT and LFO are XY pads (here the LFO's speed and depth, wobbling the filter); VOICE has MONO, GLIDE, UNISON, BRIGHT, MUTATE and A/B MORPH. |
| ![SYNTH DRAW](docs/images/synth-draw.png) | **DRAW**: draw one cycle of a wave with the stylus and play it on the keys. It changes while the note sounds. |
| ![The KIT view](docs/images/kit.png) | **KIT**: seven drum kits (TR-808, TR-909, Linn 9000, MR-12, Tokyo Synthetics, Power, Percussion). Build your own: any of the 155 drum samples (or your own) on any lane, tuned and levelled. The closed hat chokes the open one. |
| ![The sampler, chopped](docs/images/sampler-chop.png) | **SAMPLER**: a sample for each part, from the microphone, radio, tape or a WAV. CHOP cuts at the hits (drag any cut; they snap to zero crossings), each key plays a slice, and **▶KIT** puts the slices on the drum lanes. **SHOTS** are for what plays once: eight pads of up to 8 seconds each, on a track of their own, so a vocal doesn't use up a part. SPLIT cuts a take into lines, a pad each; on SEQ each pad has a lane, with blocks as long as they sound. |
| ![SYNTH patch dots](docs/images/synth-bank.png) | The **Juno-6** and **DX7** banks: 128 patches each, as dots to tap or slide across. |
| ![SONG sheet](docs/images/song-sheet.png) | **SONG sheet**: arrange patterns into a song: rows of slots, repeated ×1–8, with the parts, shots and tape tracks that play in each, for intros and breakdowns, and an ending. |
| ![MIX page](docs/images/mix.png) | **MIX**: a channel strip for each part, the drums and the shots: fader, LED meter, DRIVE, CRUSH, ECHO and VERB sends, TONE and PAN knobs, MUTE and SOLO. **MIXDOWN** records the finished song to a stereo WAV. |
| ![FX page, STUTTER](docs/images/fx-stutter.png) | **FX → PLAY**: CRUSH, SWEEP, STUTTER and TAPE (a tape stop), played on an XY pad. HOLD lets them stack. |
| ![FX page, PUNCH: LOOP 1/8 held](docs/images/punch.png) | **FX → PUNCH**: sixteen punch-in effects, each with its own little mascot. Hold a pad and it comes in on the next 16th: LOOP 1/4 to 1/32, TRIPLET, SHUFFLE (the last bar's 16ths in a new order), REVERSE, SCRATCH, OCTAVE UP / DOWN, RISER, LO-FI, GATE, KILL LO / HI, and DUB, an echo throw that rings on after you let go. Slide across them for rolls; HOLD stacks them. |
| ![PUNCH-ins on steps](docs/images/punch-steps.png) | Put punch-ins on steps with the strip under the pads (or record them live): the pattern plays them, exactly on their 16ths, and they're saved with the song. |
| ![FX automation playing a recorded sweep](docs/images/fx-auto.png) | Record your FX moves into a pattern and it plays them back: the strip along the pad shows which steps have one. |
| ![FX page, CRUSH with the top screen pixelating](docs/images/fx-crush.png) | The top screen reacts to the effects: it pixelates, freezes, glitches and slows down with the tape. |
| ![TAPE page](docs/images/tape.png) | **TAPE**: four 60-second tracks. Bounce any mix of parts, drums and shots, or everything: the pattern plays once, its tail rings out, and it loops from the tape in its place, on its own track or merged with what's there. Or record yourself playing. A song's rows pick which tracks play. Scratch the tape, play it in reverse, vary its speed; it follows the song's tempo, like a record. |
| ![SONGS page](docs/images/songs.png) | **SONGS**: save, load and manage named songs, with tapes and samples included. |

## Quick start

1. **Get the app** from the [latest release](../../releases/latest).
   Choose `vibe-machine.3dsx` for the Homebrew Launcher, `vibe-machine.cia`
   for the HOME Menu or `vibe-machine.apk` for Android. On 3DS you can
   also search **Universal-Updater** for **Vibe Machine**.
   Back up `sdmc:/3ds/vibe-machine/` before updating on 3DS. On Android,
   install the APK over your existing app without uninstalling it.
2. **Run it:**
   - **3DS with custom firmware (Luma3DS):** copy the `.3dsx` to
     `sdmc:/3ds/` and start it from the Homebrew Launcher, or install the
     `.cia` with **FBI** and start it from the HOME Menu like any other
     app. No PC needed: in FBI choose **Remote Install → Scan QR Code**
     and scan the code on the [website](https://noble1911.github.io/vibe-machine/#fbi)
     (or this one), which fetches the latest `.cia`.

     <img src="docs/images/install-cia.svg" width="160" alt="QR code that installs the latest Vibe Machine CIA with FBI">

     For sound, run the **DSP1** homebrew once to dump your console's
     DSP firmware.
   - **Azahar emulator:** run `sh tools/azahar-sd-setup.sh` once (it gives
     Azahar's DSP emulation the file it expects), then File → Load File (the
     `.3dsx`), or File → Install CIA.
   - **Android (8.0 or newer):** download `vibe-machine.apk` from the
     release onto the phone and open it (allow installs from your browser or
     file manager when Android asks). It has an interface made for phones:
     pads you play with all your fingers, and a tab each for patterns,
     sounds, FX, the mixer, the tape and your songs, upright or sideways.
     The tutorial's [On Android](docs/TUTORIAL.md#on-android) says where
     everything is. Prefer the 3DS's two screens and its buttons? SONGS →
     **3DS LAYOUT**. How it's built: [docs/ANDROID_PORT.md](docs/ANDROID_PORT.md).

     ![Vibe Machine on a phone: the pads, the piano roll, the sounds and the FX pad](docs/images/phone.png)

3. **Play:** D-pad and Y B A X are the keys. Press **START** and the
   starter beat plays. Then follow the [tutorial](docs/TUTORIAL.md).

## Controls at a glance

On 3DS, open [MENU → CONTROLS](docs/TUTORIAL.md#remap-3ds-controls)
to check a button, see shortcuts or swap any of the 16 inputs. The guide
follows your layout. **RESET** brings back the defaults below.

| Input | Does |
|---|---|
| D-pad ← ↓ → ↑, Y B A X | Eight keys, C major: C D E F, then G A B C |
| hold **L** / hold **R** | Chords / drums on those keys |
| Circle pad ↑ ↓ or **OCT + / OCT −** on SOUND | Octave (−3 to +3) |
| Circle pad ← → | Previous / next patch in a bank, or sound |
| **SELECT** | Tap: next sound (each part remembers how you left each sound). **Hold SELECT + circle pad ← →**: pitch bend |
| hold **R** + tap a roll note | Slide into the next note (with MONO + GLIDE) |
| hold **L** + tap a roll note | Cycle its velocity |
| **L** + tap the bar counter | Zoom into half a bar. Tap the counter to advance. |
| **L** or **R** + tap the die or clear | Target the current synth or the drums respectively |
| Circle Pad with a SONG row selected | Left or right moves the row. Up or down changes its length. |
| **L + R + SELECT** | Toggle the full-screen visualiser |
| **START** | Play / stop the sequencer. **Hold** to quit |
| Touchscreen | Everything else: six tabs (sliders, steps, wave, faders, bolt, cassette) and the keys along the bottom |
| 3D slider | The top-screen scene in real stereoscopic depth |

The [tutorial](docs/TUTORIAL.md) explains every page in detail.

## Radio sampling and time stretch

Open **SOUND > SAMPLER > RADIO** on Android or **SYNTH > SMPL > RADIO**
on 3DS. The 3DS shortcut **L + REC** also works. Finish recording or
bouncing first. Both tools stop the transport. Save the current take in
**LIB** first if you want to keep it.

1. Use the arrows to tune in. **FAV** saves a station. On 3DS use **X**
   for next favourite, **R** for random and **Y** to retry.
2. Choose **1**, **2**, **4** or **8 seconds**. Tap **GRAB** (3DS **A**) just
   after the bit you want. It replaces the take with the last audio heard,
   up to the amount available since tuning in. **EXIT** (3DS **B**) cancels.
3. Trim to the loop, then tap **FIT** (**STRETCH** in the 3DS sampler).
   Choose 1 or 2 beats, or 1, 2 or 4 bars at the song tempo. A dash means
   the result would exceed eight seconds. **Preview** (3DS **X**) renders
   offline at the original pitch. Try another length or cancel to keep the
   original. **Apply** (3DS **A**) replaces the sample with the fitted region,
   resets trim and recalculates any chops. Large changes can blur attacks.
   Changing BPM later does not re-stretch the sample.
4. For a one-shot, pick a **SHOTS** pad, open **SAMPLES** or **LIB** and load
   the part's sample. **FIT** works on the selected pad too and resets its
   tune on apply. On 3DS, cycle the sequencer view through GRID and ROLL
   to SHOT to place hits.

The [25 shared presets](romfs/radio.txt) include KISS UK, BBC World Service,
Flex FM and Subtle Radio. Android also decodes Rinse FM and Kool FM via
its AAC decoder. Station availability varies by region and network.
Audio streams travel over unencrypted HTTP. The app contacts the station
when you tune in. Radio does not need microphone access.

On 3DS a custom `sdmc:/3ds/vibe-machine/radio.txt` overrides the presets.
Each line is `Name|Genre|http://host/path` with up to 20 characters for
the name, 18 for the genre and 48 stations per file. Use direct HTTP MP3
streams. Redirects, HTTPS, playlists, chunked responses and interleaved
station metadata are unsupported. Favourites are stored by URL in
`radio-favourites.txt` beside the custom list.

Run `make -C tests radio` for offline buffer checks. Pass
`STATIONS="http://icecast.radiofrance.fr/fipjazz-midfi.mp3"` to test a
live stream too. For the separate on-console audio benchmark, see
[Vibe Perf](tests/PERF.md).

## What's new

Tap the version number on the main menu or open **About → What's New**
to browse [release highlights](https://noble1911.github.io/vibe-machine/changes.html)
offline. The **New** badge clears when you open the notes.

## Sharing songs

Open **Main Menu → Your Mixes → Online Songs** on 3DS or Android.

- Choose a track and select **Download**. Open it in **Load Song**. You get
  an editable project and its recorded audio. A matching local name gets a
  suffix such as `-2`. Your current project stays open.
- To share, save first. Choose **Pick a saved song to upload**, select
  just one song, then **Review Upload → Publish**. You can also select
  a song in **Songs** and use its **Online Songs** shortcut. Browsing and
  saving locally never publish anything. Re-save older projects in the
  current version first.
- A published save is public. The file checks run automatically. Check
  private recordings and rights to samples, including unused takes, before
  publishing. A mixdown WAV is a separate file and stays on your device.
- To take a song down, select a row marked **Yours** and confirm
  **Unpublish**. Your device keeps a private removal key outside the song.
  On 3DS keep `sdmc:/3ds/vibe-machine/.share-keys/` when changing cards.
  Clearing Android app data or uninstalling can lose the keys. Downloaded
  copies stay on people's devices. Deleting a local copy leaves the online
  entry alone.

The [song service notes](sharing/README.md) cover deployment, reporting a
song by its number, removal and testing.

## Saving

- **Named songs** go in `sdmc:/3ds/vibe-machine/songs/<NAME>/`: `song.vms`
  (all 8 patterns, song mode, swing, tempo, each part's sound and macros,
  the mixer, sliders, FX) plus `tape1.wav`…`tape4.wav` and the parts' samples, `part1.wav`…`part3.wav`.
- **Autosave:** whatever you're working on is also saved as you go, and is
  there again next time you start.
- **Mixdowns** (MIX → MIXDOWN) go in `sdmc:/3ds/vibe-machine/mixes/`:
  the whole song in stereo at 24,546 Hz on 3DS. This leaves more CPU time for live synths. Bright sounds can be softer than in v0.5.3.
- **Options** (theme, metronome, count-in…) are the app's, not a song's:
  `options.cfg`.
- **Samples** live in `sdmc:/3ds/vibe-machine/samples/`; copy your own WAVs
  in there too.
- **Drum lanes** playing your own sample keep it as `drum1.wav`…`drum8.wav`
  in the song's folder, and the SHOTS pads theirs as `shot1.wav`…`shot8.wav`.
- **Sounds** you save from SYNTH → PRESET go in
  `sdmc:/3ds/vibe-machine/presets/` as small `.vmp` files.
- **Your own synths** on both platforms are in
  `synths/` as `.vsy` files. A song keeps its own copy of the ones it plays.
- The WAVs are ordinary files: copy them off the SD card into any audio
  editor.
- **On Android** the same folders are in the app's own folder,
  `Android/data/io.github.noble1911.vibemachine/files/vibe-machine/`
  (reach it from a computer over USB: phones hide it, and uninstalling the
  app deletes it). Mixdowns are at 48 kHz and are also copied to the
  phone's **Music/Vibe Machine** folder (Android 10 and later), where any
  file or music app finds them. Going to the home screen saves straight
  away.
- Song, autosave and preset files are written safely: the new one goes to
  `<file>.new`, the old one steps aside as `<file>.bak`, and only then does
  the new one take its place. Losing power mid-save leaves a complete copy,
  and loading falls back to it.

## Building

Requires [devkitPro](https://devkitpro.org/wiki/Getting_Started) with the
3DS packages, and python3 (the first build packs AMY's drum kits into
`romfs/drums.bin` with `tools/make-drums.sh`):

```sh
sudo dkp-pacman -S 3ds-dev 3ds-curl
git clone --recursive https://github.com/noble1911/vibe-machine.git
cd vibe-machine
make            # -> vibe-machine.3dsx
make cia        # -> vibe-machine.cia too (needs makerom and bannertool: MAKEROM=, BANNERTOOL=)
make DEMO=1     # a silent attract mode that tours every page (for screenshots)
make STORY=1    # plays the zero-to-song story by itself (an end-to-end UI test)
make STORY=1 TOUR=1  # the feature tour instead
```

### Android

The Android app is the same C code built against a small shim
(`android/shim`) that stands in for libctru and citro2d: OpenGL ES for
drawing, AAudio for sound, Android touch and input for hid. The phone's
interface is in `android/phone`, on top of the same `source/core.c` as the
3DS's. It needs JDK 17
or newer, Python 3, the Android SDK with NDK 28.2 and CMake 3.22.1, and the drum kits
built first:

```sh
sh tools/make-drums.sh third_party/amy romfs/drums.bin
cd android
./gradlew assembleDebug    # -> app/build/outputs/apk/debug/app-debug.apk
```

(Point Gradle at the SDK with `ANDROID_HOME` or `android/local.properties`.)
CI builds a release APK signed with the project's key, and tagged builds
publish it alongside the 3DS files.

To capture the song walkthrough, run `make STORY=1 RECORD=1`. Open the build
in Azahar until `sdmc:/3ds/vibe-machine-story/record/done` appears, then run
`sh tools/make-video.sh <that folder> docs/media`. For the classic controls, add `TOUR=1` and run
`sh tools/make-video.sh <that folder> docs/media feature-tour`. See the [video guide](docs/VIDEOS.md) for the separate studio capture and chapter files. `tests/build/inspect_song`
prints what a saved song holds (`make -C tests build/inspect_song`).

### Updating release notes

Edit [docs/_data/releases.json](docs/_data/releases.json) once for the two
apps and the website. Put the newest numeric version first and set
`"preview": true` until it ships. Remove the flag for the stable release.
Use a short title (up to 24 characters) and one to four highlights (up
to 42 characters each) in printable ASCII to fit the 3DS display.
The builds use Python 3 to validate and embed the entries. GitHub Pages
renders the same data in [changes.html](docs/changes.html).

### Tests

The audio can't be listened to in CI, so it's measured instead.
`make -C tests` builds the synth engine (AMY) natively on your computer and
runs these probes:

| Probe | Checks |
|---|---|
| sound | Every sound makes a note, at a matched level, and both of its macros audibly change it; chopped samples play the right slice on each key; EDIT: an untouched edit changes nothing, CUTOFF darkens, a slow ATTACK swells, the LFO wobbles, MONO plays one note, UNISON still sounds on fewer voices, GLIDE slides, DRAW plays in tune and bends two semitones; every sound survives a full edit; every lane of all seven drum kits plays, TUNE and LEVEL work, a lane plays your own sample, the closed hat chokes the open one |
| fx | Bypass is bit-exact; sweep darkens and brightens; crush quantises; stutter repeats at exactly the tempo-synced length; tape stops and recovers. PUNCH: bypass is bit-exact (and again once DUB has rung out); a press, a quick tap or a sequenced step engages exactly on the next 1/16 (at once when stopped); every LOOP and TRIPLET repeats at exactly its note length, held past the ring's length; REVERSE is the last beat backwards, sample for sample; SHUFFLE permutes the bar's 16ths and repeats the new bar exactly; SCRATCH repeats every beat; OCTAVE UP / DOWN play at 2× / ½×; RISER climbs; GATE opens and shuts on its 16ths; the kills cut what they should; LO-FI dulls and crackles; DUB echoes a dotted 1/8 later, ping-pong; effects combine in order; none of the sixteen clicks going in or out |
| seq | 16ths land on time, to the sample; sequenced PUNCH-ins reach the audio thread on their step; swing gaps are right; accents hit harder; a queued pattern switches on the bar line; a count-in lasts exactly a bar; song mode chains the right slots; piano-roll notes hold for their length (over the bar line too), chords sound together, live notes keep the length you held and land where they were heard, on whichever QUANTIZE grid you picked, or just as played; a 1/32 arpeggio records every note; slides survive copying; a crowded step never leaves a note hanging; muted parts and drums stay silent; shots start on their step, late ones late, stop when you stop, and follow their pattern into new bars and onto the QUANTIZE grid |
| tape | Playback at pitch, an octave up at 2×, reverse, mute, wipe; a save marks the version it read, so recording on meanwhile keeps the track unsaved; a bounce waits for silence, records exactly one pass and then its tail, replaces or merges, and loops without a click; cancelled, it leaves the tape as it was; a song's end stops the tape and lets the tails ring; the tape keeps up with a new tempo, doesn't drift, and finds the beat again after a scratch |
| logic | Save files (their safe writing: a cut-off save always leaves one that loads; and older ones still loading), WAV files, dice grooves (always in key), the ready-made patterns in every key and scale, microphone take tidying, sample START/END and slices, resampling, CHOP cuts (uneven, kept in order, pushed by START, auto-cut at the hits, zero-crossing snap; chopped notes keep their slices when the key changes), drum kits, EDIT morph and mutate, drawn waves, presets |
| crew | MY SYNTHS: a creature only touches what its OUT is wired to; pitch, envelopes, glide and the song's time; every knob and flavour is heard; MORPH is in tune, as loud and free of clicks all along its SWEEP, and doesn't whistle up high; the ready-made ones and 300 surprises all sound and all end; thousands of changes under held notes; damaged files |
| shots | One-shots at pitch and level, TUNE, START/END, one cutting another off without a click or playing over it, a pad's sample swapped while it plays |
| mixes | Your mixes listed with their lengths; one plays back to its end at the right speed, and stops |
| core | The app's actions with the real engine and no screen: ten fingers, sounds and parts, bounces, songs saved and loaded, the main menu, its options kept and left alone by songs |
| songs | Song names, listing (sorted, hundreds of songs), save, load, overwrite, delete; the sample library's listing |
| dual | AMY's oscillators split between two threads at a voice boundary render exactly (bit for bit) what one thread does, however the split moves; the pipeline (one core rendering the next block while the other mixes this one) renders the same, one block later |
| mix | Each part reaches only its own strip; level, mute and pan are exact; DRIVE squares the wave off and CRUSH steps it while the level stays within a few dB; another strip's effects leave a part bit-for-bit alone; the master echo still reaches every part |

CI builds the app in the `devkitpro/devkitarm` container and runs every
probe on each push ([workflow](.github/workflows/build.yml)). Pushing a
`v*` tag publishes a release.

## How it's put together

| Path | What |
|---|---|
| `source/main.c` | Frame loop; buttons and touch → notes, sequencer, tape, songs |
| `source/engine.c` | Thread-safe wrapper around AMY, as a two-core pipeline: core 1 renders the next block's oscillators while core 0 mixes the current one down and runs the effects (`amy_split.c` shares the oscillators out) |
| `source/audio_out.c` | Audio thread: sequencer clock → AMY (parts → mixer → master) → tape playback → PUNCH → FX → tape recording → DSP |
| `source/sounds.c` | The synth engines: AMY patch strings + two macros each, and how EDIT reaches into each one |
| `source/synthedit.c`, `drawwave.c`, `presets.c` | The EDIT layer (values, morph, mutate), DRAW waves, saved sounds |
| `source/seq.c` | Sequencer: slots, song, swing, accents; clock runs on the audio thread |
| `source/mixer.c` | MIX strips: one AMY bus per part, DRIVE / CRUSH / level / pan in AMY's bus hook, summed into a master bus |
| `source/drums.c`, `drum_kits.h` | The drum kits and your own; `drum_kits.h` is generated from AMY's kits by `tools/gen-drums.py` |
| `source/fx.c`, `punch.c`, `tape.c` | Performance FX (the XY pad), the PUNCH-in effects, and the 4-track tape |
| `source/mic.c`, `sampler.c`, `samples.c` | Microphone capture; take tidying, START/END, CHOP slices, resampling; the sample library |
| `source/songs.c`, `storage.c`, `wav.c` | Named songs, the save format, WAV files |
| `source/share*.c`, `sharing/` | Online library, HTTPS, song packaging, server and file checks |
| `source/shots.c` | The SHOTS pads: a little one-shot player outside AMY, mixed into a strip of its own |
| `source/crew.c`, `crewstock.c`, `crewplay.c`, `crewmorph.c` | MY SYNTHS graph, ready-made sounds, player and MORPH waves shared by Android and 3DS |
| `source/studio.c`, `ui_studio.c`, `crewface.c` | Stylus controls and editor for the two-screen layout, with creature drawing shared with Android. See the [3DS comparison and checks](docs/3DS_PARITY.md). |
| `source/click.c`, `mixes.c` | The metronome and count-in; playing back your mixes |
| `source/core.c` | The app's state and everything you can do to it, for both the 3DS and the phone |
| `source/dice.c` | Weighted random grooves |
| `source/riffs.c` | Shared riff browser, filters and local single-track saves |
| `source/grooves.c` | The ready-made patterns, written as scale steps so they fit any key |
| `source/ui*.c`, `shapes.c`, `motif.c`, `theme.c` | Both screens, the Memphis drawing kit, the nine themes |
| `source/main.c` (`VM_STORY`) | The scripted story: fake stylus and buttons through the real handlers |
| `tools/` | `make-video.sh` (story recording to MP4), `record-window.swift` (one-window screen recorder) |
| `tests/` | Host probes (above) |
| `third_party/amy` | [AMY](https://github.com/shorepine/amy), pinned as a git submodule |

## Credits and licence

Vibe Machine is MIT licensed (see [LICENSE](LICENSE)). Its sound comes from
[AMY](https://github.com/shorepine/amy) by Brian Whitman and contributors,
also MIT; see [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).

This is an independent homebrew project, not affiliated with or endorsed by
Nintendo or any synthesizer maker. Juno and DX7 patch names refer to the
factory patches AMY recreates.
