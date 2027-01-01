# Vibe Machine video guide

The [homepage player](https://noble1911.github.io/vibe-machine/#watch) has three demos. Select a chapter under a film to play that section. Each title below links to the film, and each time jumps to the corresponding point on the published video.

| Looking for | Film | Duration | Footage |
| --- | --- | --- | --- |
| Custom synths, sampling, SHOTS, bounce, 3DS shortcuts or Android | [Studio tour](#studio-tour) | 1:40 | v0.6.0 |
| A song built from an empty pattern, including automation and export | [From nothing to a song](#from-nothing-to-a-song) | 2:31 | Original TURBO PALM session |
| Bank patches, sound design, kits, FX, tape performance or mixer controls | [Classic controls](#classic-controls) | 4:46 | Original 3DS layout |

**What's changed in v0.7.0?** The three films predate [Online Songs](TUTORIAL.md#online-songs) and [My Riffs](TUTORIAL.md#ready-made-patterns). Use the new RIFFS button on SEQ (3DS) or PATTERN (Android). To remix the website demo, open Your Mixes → Online Songs and download Run It Back.

The films also predate MENU → CONTROLS and the OCT + / OCT − buttons above MENU on SOUND. The shortcuts shown use the default layout. See [3DS controls](TUTORIAL.md#remap-3ds-controls) for current screenshots and remapping instructions.

The films cover the main creative workflows. For installation, backups, file transfer, radio setup, hardware performance and individual settings, use the [manual](TUTORIAL.md). For differences between devices, see the [3DS comparison](3DS_PARITY.md).

## Meet the band

[Build the beat](https://noble1911.github.io/vibe-machine/?at=band,1) or [hear all five parts](https://noble1911.github.io/vibe-machine/?at=band,6). Tap **Hear it** to start the audio.

The interactive demo plays **Run It Back**, an original UK garage track in F minor at 132 BPM. It loops the four bars of pattern F followed by the four bars of pattern D. The five solo renders in `media/band/run-it-back/` come from Vibe Machine’s mixer. Scrolling brings in the drums, BUMP SUB, electric piano, LATE BELL and SHOTS. The spoken sample was generated with OpenAI Sound and cut into pads.

The grid shows two bars at a time. The four pages for each part in `assets/home.js` follow the same notes as the audio. Each audio file includes 150 ms of extra sound at either end for looping. The 3DS HOME Menu preview in `cia/banner.wav` uses the opening of pattern F with a short release. The older tutorial film below still demonstrates TURBO PALM.

## Studio tour

[Play the film](media/studio-tour.mp4) · [Exact chapter times](media/studio-tour.vtt)

The first 84 seconds use the v0.6.0 3DS interface, sequencer and synth engine in a scripted desktop build at 24,546 Hz. The yellow ring marks selected touches. This is an edited demonstration with cuts between operations. It does not measure physical hardware performance. The radio screen uses an offline input recorded in the same session, with no external broadcast.

The last 16 seconds use the v0.6.0 APK in an Android emulator. The 3DS arrangement continues as the backing track across the Android clips. The separate desktop capture and Android recording are distinct from the original STORY builds below.

| Start | Chapter | On screen |
| --- | --- | --- |
| [0:00](https://noble1911.github.io/vibe-machine/media/studio-tour.mp4#t=0) | MY SYNTHS and the patch list | Open MY SYNTHS from the main menu and choose NEON GROWL from LIST. |
| [0:04](https://noble1911.github.io/vibe-machine/media/studio-tour.mp4#t=4) | Wire up NEON GROWL | Connect WOBBLE and the X control of PAD to FILTER on the patch board. |
| [0:10](https://noble1911.github.io/vibe-machine/media/studio-tour.mp4#t=10) | Play the XY pad | Move the large XY pad while the pattern plays. |
| [0:14](https://noble1911.github.io/vibe-machine/media/studio-tour.mp4#t=14) | Draw a STEPPER pattern | Edit the eight STEPPER bars in ROBOT LUNCH with tempo sync on. |
| [0:18](https://noble1911.github.io/vibe-machine/media/studio-tour.mp4#t=18) | DICE, undo and save | Roll a new synth, undo the change and save the edited patch as ROBOT DASH. |
| [0:22](https://noble1911.github.io/vibe-machine/media/studio-tour.mp4#t=22) | Your library and the MINE pad | Find the saved sound in LIST and play it on the MINE pad. |
| [0:26](https://noble1911.github.io/vibe-machine/media/studio-tour.mp4#t=26) | Browse ready-made patterns | Browse HOUSE and UK GARAGE drum patterns with the sequencer running. This clip predates the track selector and My Riffs. |
| [0:30](https://noble1911.github.io/vibe-machine/media/studio-tour.mp4#t=30) | Zoom into half a bar | Switch to half-bar steps and flip between halves. |
| [0:32](https://noble1911.github.io/vibe-machine/media/studio-tour.mp4#t=32) | Roll and clear the drums | Roll the drums with R and DICE, then clear the drums with R and the cross. The synth notes stay in place. |
| [0:34](https://noble1911.github.io/vibe-machine/media/studio-tour.mp4#t=34) | Quantize and live recording | Choose 1/32 on the quantize sheet and record a note in the piano roll. |
| [0:38](https://noble1911.github.io/vibe-machine/media/studio-tour.mp4#t=38) | Radio sampling | Select two seconds of history and use GRAB. The input is an offline loop from this session. |
| [0:42](https://noble1911.github.io/vibe-machine/media/studio-tour.mp4#t=42) | Time stretch | Fit two seconds to two beats at 120 BPM. Preview the one-second result and apply it. |
| [0:46](https://noble1911.github.io/vibe-machine/media/studio-tour.mp4#t=46) | Chop a sample | Chop the fitted take and audition slices. |
| [0:50](https://noble1911.github.io/vibe-machine/media/studio-tour.mp4#t=50) | Split a take across SHOTS | Split a separate two-second take of the original loop across four pads. |
| [0:54](https://noble1911.github.io/vibe-machine/media/studio-tour.mp4#t=54) | Sequence the shot lanes | Place the pads on separate lanes, then play the result. |
| [0:58](https://noble1911.github.io/vibe-machine/media/studio-tour.mp4#t=58) | Mix five parts | Move the level and pan of the SHOTS strip alongside the synths and drums. |
| [1:02](https://noble1911.github.io/vibe-machine/media/studio-tour.mp4#t=62) | Bounce drums to tape | Bounce the drums to track 1. The waveform appears after the pass and its tail finish. |
| [1:08](https://noble1911.github.io/vibe-machine/media/studio-tour.mp4#t=68) | Loop and sample a bar | Loop a track and save a bar to the sample library. |
| [1:12](https://noble1911.github.io/vibe-machine/media/studio-tour.mp4#t=72) | Move and resize song rows | Move the selected row earlier in the sequence, then extend it to four bars. |
| [1:16](https://noble1911.github.io/vibe-machine/media/studio-tour.mp4#t=76) | Full-screen visualiser | Show the full visualiser, then restore the controls. |
| [1:20](https://noble1911.github.io/vibe-machine/media/studio-tour.mp4#t=80) | Save a song | Find the saved ROBOT DASH song in the browser. |
| [1:24](https://noble1911.github.io/vibe-machine/media/studio-tour.mp4#t=84) | Android pads and patterns | Switch from the sixteen PLAY pads to the drum pattern and zoom in. |
| [1:28](https://noble1911.github.io/vibe-machine/media/studio-tour.mp4#t=88) | Android studio and XY pad | See NEON GROWL on the phone board and move its XY pad. |
| [1:32](https://noble1911.github.io/vibe-machine/media/studio-tour.mp4#t=92) | Android FX and mixer | Sweep across the FX pad, then ride a fader. |
| [1:36](https://noble1911.github.io/vibe-machine/media/studio-tour.mp4#t=96) | Android landscape stage | Watch the band in the full-screen landscape visualiser. |

## From nothing to a song

[Play the film](media/zero-to-song.mp4) · [Exact chapter times](media/zero-to-song.vtt)

Original 3DS story recording of **TURBO PALM** from [4c3f3bc](https://github.com/noble1911/vibe-machine/commit/4c3f3bc). Use this for the musical sequence of operations. The controls reflect the earlier layout. The long playback near the end is the song being exported in real time.

| Start | Chapter |
| --- | --- |
| [0:00](https://noble1911.github.io/vibe-machine/media/zero-to-song.mp4#t=0) | TURBO PALM |
| [0:02](https://noble1911.github.io/vibe-machine/media/zero-to-song.mp4#t=2.67) | Program drums and swing |
| [0:17](https://noble1911.github.io/vibe-machine/media/zero-to-song.mp4#t=17.54) | Choose a JUNO bass and place notes |
| [0:27](https://noble1911.github.io/vibe-machine/media/zero-to-song.mp4#t=27.14) | Add PLUCK chords |
| [0:38](https://noble1911.github.io/vibe-machine/media/zero-to-song.mp4#t=38.8) | Copy and vary the second bar |
| [0:57](https://noble1911.github.io/vibe-machine/media/zero-to-song.mp4#t=57.2) | Solo parts and balance the mix |
| [1:12](https://noble1911.github.io/vibe-machine/media/zero-to-song.mp4#t=72.2) | Copy a pattern to slot B |
| [1:25](https://noble1911.github.io/vibe-machine/media/zero-to-song.mp4#t=85.67) | Record a filter sweep |
| [1:37](https://noble1911.github.io/vibe-machine/media/zero-to-song.mp4#t=97.2) | Arrange song rows |
| [1:47](https://noble1911.github.io/vibe-machine/media/zero-to-song.mp4#t=107) | Save the song |
| [1:52](https://noble1911.github.io/vibe-machine/media/zero-to-song.mp4#t=112.87) | Mix down to a stereo WAV |
| [2:27](https://noble1911.github.io/vibe-machine/media/zero-to-song.mp4#t=147.14) | Find the finished mix |

## Classic controls

[Play the film](media/feature-tour.mp4) · [Exact chapter times](media/feature-tour.vtt)

The 3DS tour from [3ca3570](https://github.com/noble1911/vibe-machine/commit/3ca3570) starts at the first playable example in this edition. Times below refer to the published cut, with the old 2.2-second title removed. The tape chapter demonstrates live recording and scrubbing. For bouncing individual parts, see **Studio tour at 1:02**. The original sampler predates the current per-part layout and SHOTS.

| Start | Chapter |
| --- | --- |
| [0:00](https://noble1911.github.io/vibe-machine/media/feature-tour.mp4#t=0) | Keys, chords and drum buttons |
| [0:07](https://noble1911.github.io/vibe-machine/media/feature-tour.mp4#t=7.6) | Key and arpeggiator |
| [0:18](https://noble1911.github.io/vibe-machine/media/feature-tour.mp4#t=18.8) | Colour themes |
| [0:20](https://noble1911.github.io/vibe-machine/media/feature-tour.mp4#t=20.8) | Step sequencer, accents and swing |
| [0:35](https://noble1911.github.io/vibe-machine/media/feature-tour.mp4#t=35.54) | Pattern length |
| [0:37](https://noble1911.github.io/vibe-machine/media/feature-tour.mp4#t=37.47) | Sounds and creature pads |
| [1:00](https://noble1911.github.io/vibe-machine/media/feature-tour.mp4#t=60.74) | JUNO and DX7 banks |
| [1:06](https://noble1911.github.io/vibe-machine/media/feature-tour.mp4#t=66.8) | Envelope, filter and LFO |
| [1:27](https://noble1911.github.io/vibe-machine/media/feature-tour.mp4#t=87.94) | Unison, mutation and A/B morph |
| [1:38](https://noble1911.github.io/vibe-machine/media/feature-tour.mp4#t=98.6) | Save a preset and edit DX7 brightness |
| [1:46](https://noble1911.github.io/vibe-machine/media/feature-tour.mp4#t=106.87) | Draw a wave and bend pitch |
| [1:58](https://noble1911.github.io/vibe-machine/media/feature-tour.mp4#t=118) | Mono and glide |
| [2:03](https://noble1911.github.io/vibe-machine/media/feature-tour.mp4#t=123) | Piano roll, slides and chords |
| [2:25](https://noble1911.github.io/vibe-machine/media/feature-tour.mp4#t=145.67) | Trim, chop and send to a kit |
| [2:33](https://noble1911.github.io/vibe-machine/media/feature-tour.mp4#t=153.34) | Drum kits, samples and tuning |
| [2:52](https://noble1911.github.io/vibe-machine/media/feature-tour.mp4#t=172.2) | Crush, sweep, stutter and tape stop |
| [3:01](https://noble1911.github.io/vibe-machine/media/feature-tour.mp4#t=181.6) | Punch pads and beat effects |
| [3:29](https://noble1911.github.io/vibe-machine/media/feature-tour.mp4#t=209.07) | Stack and sequence punch effects |
| [3:49](https://noble1911.github.io/vibe-machine/media/feature-tour.mp4#t=229.14) | Mixer and sends |
| [3:57](https://noble1911.github.io/vibe-machine/media/feature-tour.mp4#t=237.94) | Record and scrub tape |
| [4:13](https://noble1911.github.io/vibe-machine/media/feature-tour.mp4#t=253.6) | Arrange the patterns |
| [4:22](https://noble1911.github.io/vibe-machine/media/feature-tour.mp4#t=262.34) | Save and mix down |

## Updating the films

1. Compare the changes in the release with the chapters above. Check the actual controls and capture the new workflow on the relevant platform. Mark older footage with its original layout. Keep the song walkthrough intact when its steps still apply.
2. Keep a cue list during capture. Record the source build, device or simulator, audio source, visible action and final start time after editing. The classic recordings use the [STORY capture process](../README.md#building) and [make-video.sh](../tools/make-video.sh). The studio tour uses a separate host capture and Android screen recording.
3. Save the web MP4 and its matching WebVTT file under [media](media/). Each cue runs from its chapter start to the following one, with the last ending at the end of the film. These are navigation cues. The website reads the menus directly from them. Embed the same chapters in the MP4 for players that support them.
4. Update the tables, the poster, the duration and any quick links in [index.html](index.html). Check the README and manual links. The 3DS scene uses **neon-growl.png** for the top screen and **3ds-studio.png** for the lower one. The Android editor uses **phone-editor.png**.
5. Verify the finished files with audio, including jumps between clips. Test each dropdown and quick link on the site and spot-check the published page after deployment. Confirm the films wait for a click to load and that playing one pauses the others.
