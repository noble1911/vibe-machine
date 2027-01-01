# Vibe Machine tutorial

A tour of everything Vibe Machine does, page by page, and then a few
recipes to get you making things. It takes about twenty minutes with the
3DS in your hands.

**From nothing to a finished song in ten steps:** jump to
[the walkthrough](#from-nothing-to-a-finished-song), or watch it happen in
the [demo video](media/zero-to-song.mp4). The
[feature tour](media/feature-tour.mp4) shows every feature, one at a time.

**On Android** the sounds, the sequencer, the effects and the songs are the
same, but the controls are the phone's own. Start with
[On Android](#on-android), which says where everything is; the rest of this
guide tells you what each thing does.

**Contents:**
[First sound](#1-your-first-sound) ·
[The screens](#2-finding-your-way-around) ·
[Playing](#3-playing-keys-chords-and-drums) ·
[SOUND](#4-the-sound-page) ·
[SEQ](#5-the-seq-page-making-beats) ·
[Parts](#6-parts-three-instruments-at-once) ·
[SYNTH](#7-the-synth-page-choosing-and-shaping-sounds) ·
[MY SYNTHS on 3DS](#my-synths-on-3ds) ·
[Sampler](#8-the-sampler) ·
[Radio and time stretch](#radio-and-time-stretch) ·
[Shots](#shots-one-shots-and-vocals) ·
[MIX](#9-the-mix-page-balancing-the-parts) ·
[FX](#10-the-fx-page-performance-effects) ·
[TAPE](#11-the-tape-page-recording-tracks) ·
[SONGS](#12-songs-saving-your-work) ·
[Looks](#13-themes-and-3d) ·
[Recipes](#14-recipes) ·
[Troubleshooting](#15-troubleshooting) ·
[On Android](#on-android)

---

## From nothing to a finished song

[![The ten steps, as played by the story build](media/zero-to-song.gif)](media/zero-to-song.mp4)

*(Click for the full video with sound. It's the app playing itself: `make
STORY=1` runs exactly these steps through the real touchscreen code.)*

The whole journey, in the order you'd do it. Each step links to the part of
this tutorial that explains it in depth.

1. **Drums.** SOUND → SONGS → **NEW** (hold) for an empty song. Then go to
   **SEQ**. Tap kicks on the first drum lane, under the thin accent row
   (steps 1, 5, 9, 13), and press **START**. Add claps (5 and 13), and
   **drag** to paint pairs of hats (3 and 4, 7 and 8...), with an open hat on
   the first of each pair and a few rims. Then slide **SWING** up.
   ([The SEQ page](#5-the-seq-page-making-beats))
2. **Bass.** Part **1** is a **JUNO** in a new song; on **SYNTH**, pick its
   second patch, Brass Swell. On SEQ, tap **GRID** (it becomes **ROLL**) and
   tap four low Cs between the kicks (3, 7, 11, 15). Drag right as you place
   one to make it longer. ([Piano roll](#the-piano-roll))
3. **Chords.** In the roll's header tap part **2**, a **PLUCK**. Put four notes
   on the same step (G, B, C, E): that's a chord. Repeat it on steps 4, 10
   and 13. ([Parts](#6-parts-three-instruments-at-once))
4. **A second bar.** **Hold BAR**: the pattern is now two bars, and the new
   one starts as a copy. Tap **BAR** to see it, and move its chords: A, C, E, F, then
   G, B, D, F to lead back. An extra kick on the last step turns it round.
5. **Mix.** **MIX** page: **SOLO** each part to check it on its own, then
   everything together. ([MIX](#9-the-mix-page-balancing-the-parts))
6. **A variation.** On SEQ, **hold B** to copy pattern A into it (B plays
   next), then change it: a fill at the end, and a crash at the start.
7. **Movement.** Turn on **●** (record) on SEQ, go to **FX**, pick
   **SWEEP** and drag across the pad as it plays: the filter sweep is now
   part of pattern B. Turn ● off. ([Recording FX moves](#recording-fx-moves-automation))
8. **Arrange.** **Hold SONG**. Tap **+**, pick **A** and drop the
   drums with **D** (an intro); then A, B×2 (tap the row again), A, B. Leave
   the end on **ENDS**. ([The SONG sheet](#the-song-sheet-arranging))
9. **Save.** SOUND → SONGS → **SAVE AS**, and give it a name.
   ([Songs](#12-songs-saving-your-work))
10. **Mix it down.** MIX → **MIXDOWN**. The song plays from the top and is
    recorded, as you hear it, to `sdmc:/3ds/vibe-machine/mixes/<NAME>.wav`
   (stereo, 24,546 Hz on 3DS).
    It stops by itself at the end. Copy the file off the SD card: done.
    ([MIXDOWN](#mixdown-your-song-as-a-wav))

**Going further:** record your voice into the
[sampler](#8-the-sampler) and **CHOP** it into slices; layer
performances on the [tape](#11-the-tape-page-recording-tracks); play the FX
live during the mixdown. Hold ✕ on SEQ to **undo** your last pattern edits.

---

## 1. Your first sound

Start Vibe Machine and tap **CONTINUE** (the [main menu](#the-main-menu) is
where it opens). Press **A**: you'll hear a note and see a burst of
triangles fly up the top screen. Now press **START**: the starter beat
(kick, snare, hats) plays. Press **START** again to stop it.

That's the whole loop: **keys make notes, START runs the beat**, and the
touchscreen shapes everything.

In the Azahar emulator, the 3DS buttons are on your keyboard (see
*Emulation → Configure → Controls*) and the mouse is the stylus.

## 2. Finding your way around

**Top screen** (look, don't touch):

- The title, and under it the **song name** sticker (`*` = unsaved changes).
- The **mode sticker**: NOTE / CHORD / DRUMS, the octave, and which pattern
  slot is playing (`A>` means song mode is chaining patterns).
- **Recording badges** under the CPU meter, on every page: **REC** (red,
  blinking) while the sequencer is recording, **REC ARMED** when ● is on
  but nothing's playing yet; **TAPE 1 REC / ARMED** for the tape; and
  **MIXDOWN** during a mixdown.
- The **CPU meter**: how hard the 3DS is working on sound. **CPUx2** means
  both of the 3DS's processor cores are sharing the work (the usual case).
  If it reaches the red end, the sound can break up. Fewer notes ringing at
  once or bouncing a part to tape can help. The **gaps** counter
  counts each time the audio queue runs dry during playback. Older builds
  can count a busy refill even when you still hear uninterrupted sound.
- The scene: a live waveform, layers of triangles that swell with the music,
  and a burst of shapes for every note.
- The **step strip**: 16 stickers, one bar; the playing step jumps up.
  With a 2- or 4-bar pattern it shows the bar that's playing (or, when
  stopped, the bar on the bottom screen), and a thin row of segments above
  it, one per bar, lights the one it's on.
- The **patch card**: the current sound and its settings, the tape counter,
  and a reminder of the buttons.

On 3DS, hold **L + R** and tap **SELECT** to hide or
restore the top-screen controls. They return while you edit a synth in
MY SYNTHS, arm a recording or mix down.

**Bottom screen** (touch):

- Six **tabs** along the top: **SOUND** (sliders icon), **SEQ** (grid),
  **SYNTH** (wave), **MIX** (faders), **FX** (bolt), **TAPE** (cassette).
- The page itself in the middle.
- The **eight keys** along the bottom, on every page, so you can always play.

### The main menu

The app opens on its menu, over the scene of the theme you last picked. The
keys play here too.

- **CONTINUE**: back to what you were working on, just as you left it.
- **NEW SONG**: a blank one. Hold it if this one has changes you haven't saved.
- **LOAD SONG**: the [SONGS page](#12-songs-saving-your-work).
- **YOUR MIXES**: the songs you've [mixed down](#mixdown-your-song-as-a-wav).
  Tap one to hear it, tap it again to stop. **DELETE** (hold) removes the one
  you tapped last. Open [ONLINE SONGS](#online-songs) here to download
  editable songs or share one of your saves.
- **OPTIONS**: the app's own settings, below.
- **MY SYNTHS** opens the [synth editor](#my-synths-on-3ds).
- **CONTROLS** opens the [3DS button guide](#remap-3ds-controls) and lets you change your layout.
- **ABOUT** shows the version you have and links to **WHAT'S NEW** and the website.

From v0.7.0, tap the **version number** at the bottom of the main menu to see
[the release notes](changes.html) offline. **NEW** disappears when you open
the notes for this version. **PREVIOUS VERSION** goes back in time and
**NEXT VERSION** goes forward. On 3DS you can also use Left and Right
on the D-pad and press B to return to the menu.

**MENU** on the SOUND page brings you back here.

**OPTIONS** belong to the app, not the song, so they stay as they are whatever
you load. Tap the left or right of a setting to step through it:

| Option | What it does |
|---|---|
| **THEME** | The nine looks ([section 13](#13-themes-and-3d)) |
| **METRONOME** | **OFF**, **WHEN RECORDING** or **ALWAYS** (while the sequencer plays). Only you hear it: it's never in a recording, the tape or a mixdown |
| **COUNT-IN** | **1 BAR**: press play with ● on and you get four beats (the top screen counts 4, 3, 2, 1) before the pattern starts |
| **MOTION** | **CALM** keeps the backgrounds still. What you play still throws shapes |
| **OPEN ON** | **THIS MENU**, or **MY SONG** to start straight where you left off |

### Remap 3DS controls

![The 3DS button guide highlighting Circle Pad Up and OCT +](images/3ds-controls.png)

Open **SOUND → MENU → CONTROLS**. Press a button or move the Circle Pad
to see what it does. You can try every input here without playing notes,
starting the sequencer or quitting. **PLAY**, **SEQ** and **SAMPLE** show
the shortcuts for performing, editing patterns, radio and time stretch.

To put octave up on **A**, for example, tap **MAP → OCT +** and press
**A**. You can also tap the tile assigned to **A**. Check the two changes
and tap **SWAP**. With the original layout, **A** now raises the octave
and Circle Pad Up plays key 7. Tap **CANCEL** to leave the layout unchanged.

- **D** means D-pad. **PAD** means Circle Pad. If you move a pitch bend
  direction to a button, pressing it bends a full two semitones.
- Shortcuts follow the action. Moving **PLAY** also moves hold-to-quit.
  Keep buttons you need to press together off opposite directions of one pad.
- Your layout applies to every song. The app saves it in `options.cfg`
  when playback stops or you exit normally. **RESET → RESET** restores
  the 16 default assignments and leaves the rest of your settings alone.

The button names in this manual use the default layout.

## 3. Playing: keys, chords and drums

The eight keys are a C major scale. The D-pad plays the low four, the face
buttons the high four, each cluster read **left, down, right, up**:

| D-pad ← | D-pad ↓ | D-pad → | D-pad ↑ | Y | B | A | X |
|---|---|---|---|---|---|---|---|
| C | D | E | F | G | A | B | C (up an octave) |

You can also tap the keys on the touchscreen, and slide across them to
glide from note to note.

- **Hold L** for **chords**: each key plays the chord built on its note
  (C, Dm, Em, F, G, Am, Bdim, C). The key labels change to show them.
- **Hold R** for **drums**: KICK, SNARE, HAT, OPEN (hat), CLAP, RIM, TOM,
  CRASH.
- **Circle pad up / down** changes the octave (−3 to +3). On SOUND, tap
  **OCT +** or **OCT −** beside the sliders. The number between them is
  the current shift. The **1 OCT / 2 OCT** control in the ARP row sets
  the arpeggiator's range separately.
- **Pitch bend:** hold **SELECT** and push the **circle pad** left or right
  to bend everything that's playing down or up (two semitones at full
  tilt). Let go and it springs back. (A quick tap of SELECT, without
  bending, still picks the next sound; holding it never does. The drums
  don't bend.)

## 4. The SOUND page

![SOUND page](images/sound.png)

- Four sliders, dragged up and down:
  - **TONE**: tilts the sound dark (down) or bright (up). 50 is neutral.
  - **ECHO**: how much echo (each MIX strip's ECHO knob decides how much of
    that part goes into it, e.g. none of the drums).
  - **VERB**: how much reverb (likewise per strip).
  - **VOL**: master volume.
  These four work on the whole mix. To change one part, use its strip on
  the [MIX page](#9-the-mix-page-balancing-the-parts).
- **KEY** (under the sliders): the song's **key**. Tap the left or right
  half of the note to go down or up a semitone, and of the scale to step
  through **MAJOR, MINOR, DORIAN, MIXOLYDIAN, HARMONIC MIN, MAJOR PENTA,
  MINOR PENTA, BLUES**. The 8 keys then play that scale from its root
  (shorter scales carry on into the next octave), chords are built from it
  (the keys show their names: Am, Bdim, F…), the piano roll's scale view
  shows only its notes, and the dice and the
  [ready-made patterns](#ready-made-patterns) stay in it. Notes you've already
  written stay as they are, except a chopped SAMPLER part's: those pick
  slices, so they move to the same steps of the new scale and a break you
  programmed keeps playing the same slices.
- **ARP**: the **arpeggiator**. Tap **ARP** to turn it on; then whatever you
  hold on the keys (a note, or a chord with **L**) is played one note at a
  time. The stickers after it set the order (**UP, DOWN, UP-DN, RAND**),
  the speed (**1/8, 1/16, 1/32**, locked to the tempo) and the range (**1**
  or **2 OCT**). With the sequencer recording (●), the notes it plays go
  into the pattern, so you can hold a chord for a bar and get an arpeggio
  written for you. At 1/32 the notes between the steps go in too, as
  half-width notes starting halfway through their step on the piano roll.
  The top screen's mode sticker says **ARP** while it's on.
- **MENU**: the [main menu](#the-main-menu), with your mixes, the themes and
  the options.
- **SONGS** (the floppy disk): the song browser
  ([section 12](#12-songs-saving-your-work)).

## 5. The SEQ page: making beats

![SEQ page](images/seq.png)

The grid is one bar of 16 steps. From the top:

1. **The synth row**: the melody, labelled with the lowest note on each step.
   A small dot means a chord, and a bar shows a longer note holding. For
   full control of melodies, use the **piano roll** (below).
2. **The accent row**: a thin row of small triangles. Accented steps hit
   harder.
3. **Eight drum lanes**, in key order: kick, snare, hat, open hat, clap,
   rim, tom, crash. The coloured chips on the left show which lane is which.

### Programming a beat

- **Tap a cell** to switch it on or off.
- **Drag along a row** to paint: if you started on an empty cell you paint
  hits in, if you started on a full one you erase.
- **Synth row cells** use **the last note or chord you played**. Play a key
  (or hold L and play a chord), then tap synth cells to place it.

### The top row

| Sticker | Does |
|---|---|
| **RIFFS** | Open or close the [riff library](#ready-made-patterns) |
| ▶ / ■ | Play / stop (same as START) |
| ● | **Tap**: arm live recording (blinks when armed). **Hold**: open [QUANTIZE](#quantize), what your playing lands on |
| − 112 + | Tempo, 40–240 BPM. Hold − or + to scroll |
| ✕ | **Tap**: clear the current pattern (in the piano roll, only the current part's notes). **Hold**: **undo** the last pattern edit: a painted stroke, a piano-roll note, a live take, a bar-length change, a clear, a dice roll or a slot copy. Hold again to go further back (up to 8 edits); hold with **L** to redo |
| Dice | Tap to roll a fresh groove into the current pattern. Hold to open or close **RIFFS**. |

**3DS editing shortcuts**

- Hold **L** and tap the bar counter (for example **1/2**) to zoom in.
  Tap it again without L to step through the first and second halves
  (**a**, **b**) of each bar. The grid, piano roll and SHOTS lanes follow
  the playhead while recording. **L + tap** again restores whole bars.
- Hold **L** and tap the die or **✕** to roll or clear just the current synth
  part. Hold **R** instead for the drums. Keep the tap short so you leave
  the long-press shortcuts for the pattern library and undo/redo alone.

### Recording live

Arm **●**, press **START**, and play: notes land on the nearest step (or
whatever [QUANTIZE](#quantize) says), as you heard it (the sound still on its way to the speaker is allowed for, so
on-time playing stays on time at fast tempos too). Hold
**R** while recording to record drums, **L** for chords. Hits you play just
before a step are snapped onto it and not played twice.

The keys along the bottom flash with the beat to show what they'd play.
On the grid they flash for the drums too (each drum lane is a key); in the
piano roll, and on the other pages, they flash only for the **current
part's** notes, so the drums don't get in the way of playing a melody.
Hold **R** and they show the drums again.

Playing to nothing? Turn on the **METRONOME** and the **COUNT-IN** in the
[options](#the-main-menu). A note you play just ahead of the first beat, while
it's still counting, goes on the first step.

### Quantize

**Hold ●** for about half a second and the QUANTIZE sheet opens over the
grid. The seven stickers are the grid that live playing lands on, and the song
remembers which one you picked:

| | What you play and draw lands on |
|---|---|
| **OFF** | Nothing: it plays back exactly as you played it, early and late notes and all |
| **1/32** | 32nd notes, for fast rolls |
| **1/16T** | 16th-note triplets |
| **1/16** | 16th notes, one step of the grid (how it starts out) |
| **1/8T** | 8th-note triplets, for a swung, rolling feel |
| **1/8** | 8th notes |
| **1/4** | The beat |

The same grid is there when you draw. On **1/32** the drum lanes and the piano
roll have 32 cells to a bar, on **1/16T** 24, and on **1/8T** 12, so you can tap
in rolls and triplets as well as record them. The other settings show the usual
16 steps. (The grid's synth row and its accents always go by the step: use the
roll for faster notes.) Hits between the cells are drawn where they fall.

**TIDY PART 1**, **TIDY DRUMS** and **TIDY SHOTS** move what's in the pattern
already onto the grid you've picked. So you can record with it OFF, hear it
back, and tidy it afterwards if it needs it; hold **✕** to undo. **X** closes
the sheet.

### Patterns and songs

Along the bottom:

- **A–H**: eight pattern slots. **Tap** one to switch to it. While playing,
  the switch waits for the end of the bar (the slot blinks while it's
  queued). **Hold** a slot to **copy** the current pattern into it, the
  quick way to make a variation.
- **SONG**: **tap** to turn song mode on. With no arrangement, it plays
  every filled slot in order (A, B, C, …), one bar each, and loops.
  **Hold** it to open the **SONG sheet** (below) and arrange a real song.
  The top screen says **SONG MODE** while it's on. **To go back to your
  patterns, tap one of A–H**, or tap **SONG** again.
- **GRID / ROLL / SHOT**: what the page shows, and a tap goes to the next: the
  grid, the [piano roll](#the-piano-roll), and the
  [SHOTS' lanes](#shots-one-shots-and-vocals).
- **BAR** (`1/2`): patterns can be **1, 2 or 4 bars** long. **Hold** BAR to
  change the current pattern's length: 1 → 2 → 4 → 1. Growing a pattern
  copies what's there into the new bars, ready for you to vary; shrinking
  only hides the extra bars (grow it again and they're back). The grid and
  the roll show **one bar at a time**: **tap** BAR for the next one. The
  dots under it show which bar is playing. While you **record live**, the
  screen follows the playhead from bar to bar, so you can play a long
  melody straight in.
- **SW**: swing. Drag from 0% to 50%. It lengthens the on-beat 16ths and
  shortens the off-beat ones, for a shuffle.

### The SONG sheet: arranging

**Hold SONG** (about half a second) and the grid becomes the **SONG
sheet**: your song as a row of stickers, played left to right, top to
bottom. Each sticker is a pattern slot and how many bars it plays.

- **Tap +** to add a sticker. It starts as the slot you're on, for 1 bar.
- **Tap a sticker** to pick it (it gets an outline). **Tap it again** to
  repeat it: ×1 → ×2 → ×4 → ×8 bars.
- Pick a sticker and use the **Circle Pad** left
  or right to move it. Up and down change its length one bar at a time
  from 1 to 8 bars.
- With a sticker picked, **tap a slot A–H** along the bottom to make it
  play that pattern.
- With a sticker picked, the chips in the header are **who plays in it**:
  parts **1 2 3**, the drums **D**, the [shots](#shots-one-shots-and-vocals) **S**, and each [tape track](#11-the-tape-page-recording-tracks)
  with something on it, **T1** to **T4**. Tap one to take it out (it's struck
  through) or put it back: for an intro without drums, or a breakdown with
  just the bass from the tape. On the stickers, a dot is a part that's out and
  a line is a tape track that's in.
- **DEL** removes the picked sticker.
- **ENDS / LOOPS** (top left): what happens after the last one. **ENDS** stops
  there, the tape too, and lets the last notes ring: what you want for a
  finished song (and a mixdown).
- The header shows the song's length in bars and minutes.

Press **START** and the song plays from the first sticker. The playing one
stands out and fills up as it goes, and the top screen shows **ROW 3/8**, the
time, and how far through the song you are.

**Back to your patterns:** **X** (or hold **SONG** again) closes the sheet and
leaves the song on; then tap any of **A–H** and you're on that pattern, with
play playing just that. Up to 32 stickers × 8 bars: 256 bars.

A typical pop shape with three patterns (A verse, B chorus, C a variation):
`A×4 (drums dropped)`, `A×4`, `B×4`, `A×4`, `B×4`, `C×2`, `B×4`, with ENDS.

### The piano roll

Tap **GRID** (bottom row) and it becomes **ROLL**: it swaps the grid for a **piano roll** of the same
pattern: pitches up the side, steps across. Drums stay on the grid; this is
where melodies, chords and long notes live.

- **Tap an empty spot** to add a note. You hear it as it lands. **Keep
  dragging right** as you place it to make it longer.
- **Drag a note** to move it in time or pitch.
- **Drag a note's last cell** to change its length. Notes can run past the
  end of the bar (a small arrow shows it) and hold over into the next.
- **Tap a note** (without dragging) to remove it.
- **Hold L and tap a note** to change how hard it plays: normal → **loud**
  (a bar along its top) → **soft** (washed out) → normal. Accents still
  push a step's notes up to loud.
- **Hold R and tap a note** to make it **slide** (a little ramp off its
  end): it holds on into the next note. On a sound set to **MONO** with some
  **GLIDE** (SYNTH → EDIT → VOICE), the pitch slides from one note to the
  next: the acid bass trick. Tap again to turn it off.
- **Drag the keyboard strip** on the left to scroll up and down. Tap it to
  hear a pitch.
- **C / #** (top-left) switches between **C major** rows (every row is in
  key) and **chromatic** rows (every semitone). Notes outside the scale show
  a `#` in scale view.
- New notes take the length of the last note you stretched.
- **Notes you play light up.** Hold a key (or tap the keyboard strip) and
  its row glows in the part's colour, with the key on the strip filled in.
  If the note is off-screen, the roll scrolls to it, so changing octave
  brings you to the right place.

Notes you record live keep the length you held them for, and the grid's
synth row shows them too (a bar runs through the steps a long note holds).

### The dice

The dice don't roll pure noise. Kicks favour the downbeats, snares land on 2
and 4, hats fill in, accents fall on the beat, and the synth line plays a
short motif in a pentatonic scale. Roll until something grabs you, then
edit it.

### Ready-made patterns

![The 3DS riff browser with the Keys filter selected for Part 2](images/3ds-riffs.png)

Tap **RIFFS** on SEQ (3DS) or PATTERN (Android). On 3DS, holding the dice
still works. Keep the sequencer playing to hear each change in the song.
The 3DS top screen highlights the track you're changing and lists each
instrument and riff. On Android, the same details appear on the track buttons.

1. Choose a destination. **DRUMS** shows beats and replaces only the drum
   grid. **PART 1**, **PART 2** and **PART 3** each take a melody or chords.
   Use **TYPE** to browse **BASS**, **KEYS** or **SYNTH** for any of those
   three parts. Changing the filter keeps your destination selected.
2. Tap the genre name to pick a style, or use the arrows to step through
   styles. **ALL GENRES** lets you page through a category. **PRESETS**
   has 192 riffs across 12 styles, with four choices per category.
3. Compare the notes or drum hits shown on each card. Tap a riff to load it
   into the indicated track in the current pattern.
   Try **UK GARAGE** with **SIDE STREET** on drums, **ELASTIC** on part 1,
   **VELVET** on part 2 and **CUT GLASS** on part 3.
4. Tap **UNDO** to restore the previous notes or hits. On 3DS, **DONE**
   returns to SEQ. While RIFFS is open, tapping the dice or Clear changes
   just the selected track.

The styles are **HOUSE, TECHNO, GRIME, UK GARAGE, BREAKBEAT, DRUM+BASS,
HIP HOP, TRAP+DRILL, DISCO+FUNK, REGGAE+LATIN, SYNTHWAVE** and **CHILL**.

Presets follow the key and scale on SOUND. To change existing notes after a
key change, pick the preset again. Tap **SET 132 BPM** in UK Garage to take
its tempo and swing. Each genre shows its own tempo. Tap **SOUND OFF** or
**KIT OFF** to switch it to **ON** and load the suggested sound or kit
with the next preset. **YOUR KIT** means your custom kit stays in place. Undo
restores the pattern and leaves the sound, kit and tempo as they are.

A shorter riff repeats to fit. A longer one extends the pattern and repeats
the other tracks. If the result would exceed 128 notes, the pattern stays
unchanged. After loading, edit the notes or hits as usual.

Riff names follow Undo and Redo during the session. Songs store the music
without the original riff names. After an edit or reopening a song, the
overview shows **YOUR NOTES** or **YOUR BEAT** for tracks with music.

#### Saving and loading your own riffs

1. Tap **SAVE RIFF** while the pattern you want is active. This captures
   that pattern even if playback moves on while you're naming it.
2. Choose **DRUMS** or a numbered part. For a part, pick its category.
   Tap **GENRE** to change the tag or choose **NO GENRE**.
3. Tap **NAME AND SAVE**. Reusing a name asks before replacing the file.
4. In any song, open **MY RIFFS**, choose the destination and tap the saved
   riff. For melodies, **ALL** shows all three categories. A melody saved
   from one part can load onto any other part.

Personal riffs keep the pitches you played, lengths, velocity, slides and
timing. Beats keep ghost hits, rolls and accents. The destination supplies
its sound or kit. Tempo, samples, effects and the other tracks stay in the
song. Riffs are local to this installation and are never published by
saving a song. On 3DS they live in `/3ds/vibe-machine/riffs/` on the SD card.

## 6. Parts: three instruments at once

Vibe Machine has **three instrument parts** plus the drums. Each part has
its **own sound** (with its own patch and macros) and its **own notes** in
every pattern, so you can have, say, a SQUELCH bass on part 1, JUNO chords
on part 2 and a BELL lead on part 3, all playing together. They start as
**JUNO**, **PLUCK** and **BELL**.

- **Picking a part:** on SYNTH, tap one of the three part stickers along
  the top ("1 JUNO", "2 PLUK", "3 BELL"). On SEQ, tap the numbered chip at
  the left of the synth row (it cycles), or the 1 / 2 / 3 pickers in the
  piano roll's header.
- **Whatever part is picked** is the one the keys play, the SYNTH page
  shapes, the grid's synth row and the piano roll edit, and live recording
  records into. The top screen's patch card says which part you're on.
- In the piano roll, the **other parts' notes show faintly**, so you can
  write a bass line under your chords.
- **Muting:** hold a part sticker on the SYNTH page for about ⅔ of a second
  and it's struck through and silent. Hold again to unmute. (Or use
  **MUTE** on the [MIX page](#9-the-mix-page-balancing-the-parts), which
  also has levels and effects for each part.)
- **The SEQ dice** rolls new drums and new notes for the current part only;
  the other parts keep theirs.

## 7. The SYNTH page: choosing and shaping sounds

![SYNTH page with the BELL creature](images/synth-creature.png)

The **sound tiles** on the left give you **20 built-in choices** across two
pages, plus **MINE** for your own synths. Tap **1/2 ▶** to turn the page. A dot means
the sound playing is on the other page. Tap a tile to switch sound;
**SELECT** cycles through them all too. Along the bottom: **EDIT** opens the
sound's insides (see [EDIT](#edit-shaping-any-sound)), **KIT** the drum kit
(see [the drum kit](#the-drum-kit)), **SHOTS** the one-shot pads (see
[SHOTS](#shots-one-shots-and-vocals)) and the **floppy** your saved sounds
(PRESETS).

### MY SYNTHS on 3DS

Pick a part, open page 2 of **SYNTH**, tap **MINE** and choose **EDIT**.
You can keep the sequencer running while you edit. The **MY SYNTHS** shortcut
on the main menu opens a part already using a custom synth if there is
one. Otherwise it switches the current part to MINE. Save your song first
if you want to keep its original sound.

![The 3DS board with NEON GROWL wired up](images/3ds-studio.png)
![Editing the eight steps of a STEPPER on 3DS](images/3ds-studio-stepper.png)

Try a filter you can play with the stylus.

1. Tap **NEW**. Hold a D-pad direction or a face button. You should hear
   the **WAVE** that's already connected to the **SPEAKER**. Hold **L**
   too for a chord.
2. Choose **+ ADD → FILTER**. Drag the WAVE's **OUT** to the FILTER's
   **IN**, then the FILTER's **OUT** to the SPEAKER's **IN**. You can also
   tap the two sockets in either order.
3. Open **WIRES**, pick the original WAVE → SPEAKER wire and tap **CUT**.
   Now the whole sound goes through the filter. If you pick the wrong
   wire, go **BACK** and tap **UNDO**.
4. Wire the PAD's **X** to the FILTER's **IN**. Open **XY PAD** and drag
   left and right while holding a note. To change how much it moves the
   filter, tap that wire or select it in **WIRES** and drag **AMOUNT**.
5. Choose **BACK → SAVE** to name the synth, then **DONE** to return to
   the smaller pad on SYNTH. Save the song too if you want to keep the
   new part in this arrangement.

Tap a creature to change its sound or remove it. Try **STEPPER** for a
repeating movement. Draw across its eight bars, switch between **HOPS**
and **SLIDES**, and use **SYNC** to follow the tempo. A **B** socket is a
bend input. On SPEAKER, **ONE NOTE** lets notes glide into each other.
Drag a creature to move it or swap places with another. Opening a phone
patch fits the creatures to a 4 × 3 board. Moving one saves that layout.

**DICE** builds a surprise synth. **UNDO** and **REDO** work on whole
gestures. **LIST** lets you try eleven stock sounds and your saved ones.
**COPY** makes a library copy. You can rename or delete your own entries.
Songs keep their own synths, so deleting a library entry leaves the sound
in the song. The 3DS stores your library in `sdmc:/3ds/vibe-machine/synths/`
as `.vsy` files.

On the original 3DS, a busy patch can make the wiring board draw more
slowly. Tap **XY PAD** for a larger playing surface. Under load, the synth
can fade extra detuned layers and shorten older releases. The saved patch
stays the same.

### The creature pad

For Vibe Machine's own sounds, the right side is the **creature pad**. Drag
the mascot around: **left–right is the first macro, up–down the second**.
The crosshairs show where it is, and its eyes follow your stylus. The
**dice** in the corner throws it somewhere random.

| Sound | What it is | X (left → right) | Y (down → up) |
|---|---|---|---|
| **PLUCK** | Plucked strings that ring | DECAY: short → long ring | PICK: where it's plucked, warm → twangy |
| **SQUELCH** | Acid pulse bass with a resonant filter | CUTOFF: dark → bright | RESO: smooth → squelchy |
| **BELL** | FM chimes | RATIO: changes the bell's character, in steps | SHINE: pure → shimmery and metallic |
| **BREEZE** | Pitched, whistling wind (filtered noise) | WHISTLE: breathy → whistly | SHIFT: low → high whistle |
| **SUPERSAW** | Five detuned saws, huge chords | SPREAD: tight → wide and lush | CUTOFF: muffled → bright |
| **FOLD** | Wavefolded, crunchy lead | FOLD: soft → snarling | CRUSH: clean → bitcrushed |
| **WAVY** | Slowly morphing wavetables | MORPH: where in the table | TABLE: which of five tables |
| **SAMPLER** | Your voice, or any sample, on the keys ([section 8](#8-the-sampler)) | DECAY: short chops → plays to the end | TONE: dark → bright |
| **DRAW** | A wave you draw yourself (see below) | — the pad is the drawing | |

**Page 2:**

| Sound | What it is | X (left → right) | Y (down → up) |
|---|---|---|---|
| **CHIP** | 8-bit pulse, like an old game cartridge | DUTY: thin → hollow → square, in the classic steps | VIBRATO: none → wobbly |
| **BOOM** | 808 bass: a sine that drops into the note | DROP: a little → a long dive | DRIVE: clean → growly |
| **ORGAN** | Drawbar organ with a rotating speaker | DRAWBARS: flute → full organ | WOBBLE: slow → fast speaker |
| **VOX** | A sung choir vowel | VOWEL: ooh → oh → aah → eh → eeh | VIBRATO |
| **REESE** | Two saws beating against each other: a drum & bass growl | DETUNE: close → wide | CUTOFF: dark → bright |
| **STRINGS** | A slow, lush string section | SPREAD: one → ensemble | ATTACK: quick → slow swell |
| **MALLET** | Marimba, kalimba, wood blocks | TONE: wood → metal | DECAY: short → ringing |
| **E.PIANO** | A soft electric-piano tine | BARK: mellow → biting | TINE: changes the tine's character, in steps |
| **ZAP** | Lasers, pew-pews, sci-fi toms | SWEEP: a blip → a dive | LENGTH: short → long |

### The Juno and DX7 banks

![The DX7 patch dots](images/synth-bank.png)

**JUNO** (128 vintage poly patches) and **DX7** (128 glassy FM patches)
show their patches as a 16 × 8 grid of **dots**. **Tap a dot** to load it,
or **slide across** them to audition. The patch name appears on the top
screen. The **circle pad ← →** steps through patches, and the **dice** picks
a random one.

### DRAW: a wave you draw yourself

![The DRAW canvas](images/synth-draw.png)

Pick **DRAW** and the pad becomes a canvas. **Drag across it** to draw one
cycle of a wave, left to right; the thick line is what you hear (smoothed,
centred and levelled), and it changes while a note is still sounding. The
four stickers at the top start you from a **SIN**e, **SAW**, **SQR**are or
**TRI**angle. Each part keeps its own drawing, and it's saved with the song.
Smooth curves sound soft; sharp corners and steps sound buzzy and bright.

### EDIT: shaping any sound

![EDIT: the envelope, drawn](images/synth-edit.png) ![EDIT: the LFO pad](images/synth-lfo.png)

Tap **EDIT** and the pad shows four tabs. Every control starts where the
sound itself is (nothing changes until you touch it), and **RESET** puts the
sound back as designed. EDIT is kept per part, saved with the song, and
stays when you step through a bank's patches, so you can try the same
shaping on another patch. A sound you haven't used on this part yet starts
as designed; one you have comes back as you left it (its patch, macros and
EDIT, until you load a song or start a new one), so stepping to another
sound by accident costs nothing.

- **ENV**: the volume envelope, drawn. Drag the three handles: the first is
  the **attack** (left: instant, right: a slow swell), the second sets the
  **decay** (across) and **sustain** level (up and down), the last the
  **release** after you let go.
- **FILT**: the **filter**. Across the pad is the **cutoff** (dark → bright),
  up it is the **resonance** (smooth → whistling). **ENV AMOUNT** underneath
  makes the cutoff follow the envelope: right of the middle opens up as the
  note starts, left closes. Sounds without a filter get one when you touch
  this.
- **LFO**: a wobble. Across is its **speed**, up its **depth**; the stickers
  underneath pick what it moves: **PITCH** (vibrato), **FILTER** (wah),
  **VOLUME** (tremolo) or **PAN** (left to right).
- **VOICE**:
  - **MONO / POLY**: MONO plays one note at a time, and with **GLIDE** each
    note slides to the next (great for basses and leads; see *slide* on the
    piano roll).
  - **x1 x2 x3**: **unison**, two or three copies of every note, spread
    apart by **DETUNE**: thicker and wider. To keep the 3DS from running out
    of breath, the sound gets fewer voices as you add copies (a 4-voice
    sound at x2 plays two notes at once). The FM, KS and sample sounds
    (DX7, BELL, PLUCK, BREEZE, SAMPLER) can't do unison.
  - **BRIGHT**: on the **DX7**, how hard its FM modulators hit: dull and
    round at the left, glassy and cutting at the right. On the filtered
    sounds it moves the cutoff.
  - **MUTATE** nudges everything a little at random: tap it a few times to
    wander away from where you are.
  - **A** and **B** store the sound as it is now (EDIT and the creature
    pad's macros). Once both are stored, **MORPH** slides smoothly between
    them, which is fun with the sequencer playing.

On the **JUNO**, ENV also moves its filter's envelope (as on the real
thing), and the LFO is the patch's own.

### PRESETS: saving your sounds

Tap **PRESET** to open your saved sounds. **SAVE AS** keeps the part's sound
as it is now (the sound, patch, macros, EDIT and DRAW wave) under a name;
**LOAD** puts a saved one on the part you're playing; hold **DELETE** to
remove one; **BACK** returns to SYNTH. They're small files in
`3ds/vibe-machine/presets/`, so you can copy them between SD cards.

## 8. The sampler

The **SAMPLER** plays a sample: your voice, a sound you tapped into the
microphone, a bar of the tape, or a WAV from the library. Tap the
**SMPL** tile on **SYNTH** and the pad becomes a **sample editor**.

**Each part has its own**: its own recording, start, end and chop. So part 1
can be a chopped vocal while part 2 hums the bass and part 3 beatboxes; pick
the part first, then record.

**Getting a sample in:**

- **REC**: hold it and sing, beatbox or tap something into the 3DS
  microphone, for up to 8 seconds. Let go and the take is tidied up
  (silence trimmed, level evened out).
- **From the tape**: on the TAPE page, put the playhead in a bar and tap
  **TOOLS** → **SAVE BAR**. That bar of the picked track goes into the sample
  library ("TAPE 1 BAR 3"), and you can put it straight onto a part.
- **LIB** (the floppy): the **sample library**. Pick one and tap **LOAD**.
- **From another part**: the library's first rows are the other parts'
  samples ("PART 1'S SAMPLE"). **LOAD** copies one to this part, with its
  handles and CHOP, to take somewhere else.

**Editing it:**

- The take's waveform fills the editor. Drag the **S** (start) and **E**
  (end) handles to choose the part that plays; the rest dims.
- **CHOP** cuts that part into **4** or **8** slices (tap again for 8,
  again for off). The cuts go **on the hits**: just before the strongest
  attacks (drum hits, syllables), each on a zero crossing so it doesn't
  click. A sound with no clear hits is cut evenly. The notice says which
  ("CUT AT THE HITS" / "EVEN SLICES").
- **Drag any cut** by its little grip under the waveform to move it; it
  stops at its neighbours, and snaps to the nearest zero crossing when you
  let go. Dragging S or E over the cuts pushes them along.
- Chopped, **each key plays one slice** at its own pitch: the first key
  (C, in C major) plays slice 1, the next slice 2, and so on up the keys,
  in any key. A one-bar drum loop chopped into 8 gives you its hits to
  rearrange on the grid or the piano roll; changing the song's key later
  doesn't rearrange them.
- **▶KIT** (top left, when chopped) puts the slices onto the **drum lanes**:
  slice 1 on KICK, 2 on SNARE, and so on (see [KIT](#the-drum-kit)).
- Not chopped, the part plays **pitched across the keys**: C is the
  original pitch, the others go up the scale. Hold **L** for chords.
- **Tap the waveform** to hear that slice (or the whole part). Slices
  light up as they play.
- **DECAY**: how long each note lasts while held, from a tight chop to the
  whole slice. **TONE**: dark to bright.

**The library** (LIB): **SAVE AS** saves the part between the handles
under a name; **LOAD** puts a saved sample on this part; **DELETE** (hold)
removes one; **BACK** returns to the editor. Samples are ordinary WAV files
in `sdmc:/3ds/vibe-machine/samples/`, so you can copy your own in from a
computer. Use a 16-bit mono or stereo WAV. The sampler imports up to
eight seconds at sample rates up to 48 kHz. Higher rates shorten that limit.

Each part's sample, its handles and CHOP are saved with your song. Until you
record or load one, the SAMPLER plays a cartoon "boing".

Up to v0.3.4 there were two sounds: MIC, with one sample for the whole song,
and SAMPLE. Songs from then still open and sound the same: every part that was
on MIC gets its own copy of that sample, and SAMPLE's are on the SAMPLER.

The SAMPLER plays a sample across the keys. To just drop one in (a line of a
vocal, a shout, a riser), don't spend a part on it: that's what the SHOTS are
for.

### Radio and time stretch

Heard a break you want to play? **GRAB** looks back from the moment you
tap it. Save your current take in **LIB** first. Opening Radio or the
stretch tool stops playback, so finish recording or bouncing first.

1. On 3DS, choose **SYNTH → SMPL → RADIO**. On Android, choose
   **SOUND → SAMPLER → RADIO**. Use the arrows to tune and **FAV** to
   remember a station. Give the station a few seconds to fill the buffer.
2. Pick **1**, **2**, **4** or **8 seconds**. Tap **GRAB** (3DS **A**)
   just after the phrase. It replaces the part's take with up to that
   much audio from the current station. **EXIT** (3DS **B**) leaves the
   take alone.
3. Drag **S** and **E** to trim the phrase. Choose **STRETCH** on the
   3DS sampler or **FIT** on Android. Choose one or two beats, or one,
   two or four bars. A dash means the result would exceed eight seconds.
4. **Preview** (3DS **X**) lets you hear the loop at its original pitch.
   At 120 BPM one bar lasts two seconds. Try a length close to your
   original to keep drum hits sharp. Cancel keeps your original take.
   **Apply** (3DS **A**) replaces it, resets the trim and updates the
   chop points. If you change tempo later, fit the loop again.

For a one-shot, load the take onto a **SHOTS** pad from the sample
library. **FIT** on a pad resets its tuning when you apply the change.

Radio uses unencrypted HTTP. Stations can go offline or vary by region.
If a station goes quiet, try another or press **Y** on 3DS to retry.
On 3DS a custom `sdmc:/3ds/vibe-machine/radio.txt` replaces the built-in list.

### SHOTS: one-shots and vocals

The **SHOTS** are a track of their own, beside the three parts and the drums:
**eight pads**, each with one sample that plays **once, to its end**, as it was
recorded. Put one on a step and that's it: there's no note to hold, no part
used up, and the pattern shows it as long as it sounds.

**Putting a sample on a pad.** On **SYNTH**, tap **SHOTS** (bottom row). The
pad area shows the eight pads, and **the eight keys play them**, buttons too.
Tap a pad to pick it, then:

- **REC**: hold it and sing or speak, for up to **8 seconds** (four bars at
  120 BPM). Let go, and the silence around it is trimmed.
- **LIB**: the same [sample library](#8-the-sampler) as the SAMPLER's: your own
  WAVs, bars of the tape, and the parts' samples.
- **SPLIT**: one long take in **2**, **4** or **8** pieces, cut at the gaps. The
  first stays on this pad and the rest go on empty ones, so a verse becomes a
  line a pad, to move about separately.
- **NAME** it, or hold **WIPE** to empty the pad.
- Drag **S** and **E** under the waveform to choose what plays, and tap the
  waveform to hear it. It says how many bars that lasts at this tempo.
- **TUNE** (±12 semitones; higher is faster too) and **LEVEL**.
- **CUTS OTHERS**: starting this one stops the one that's playing, so two lines
  never talk over each other. Tap it for **PLAYS OVER**: for shouts, risers and
  harmonies on top.

**Putting it in the pattern.** On **SEQ**, tap **GRID** / **ROLL** until it says
**SHOT**. Each pad has a lane:

- **Tap a lane** and the sample starts on that step. The block is as long as it
  sounds; a dark edge means another one cuts it off there.
- **Tap a block** to take it away, **drag** it to move it.
- **Tap a lane's number** to hear it. Tapping an empty lane takes you to its pad.
- A long one plays on into the next bar; with a longer pattern, **BAR** shows
  you the rest. One that's longer than the whole pattern is cut off when it
  comes round again.
- Or **record** it: **●**, then play the pads with the keys.
- **✕** empties the lanes only; hold it to undo.

They have a strip on [MIX](#9-the-mix-page-balancing-the-parts) (with some echo
and reverb to start with), a chip **S** on the
[SONG sheet](#the-song-sheet-arranging), and can be
[bounced](#bounce-turn-a-part-into-audio) to the tape. They're saved with the
song, as `shot1.wav`…`shot8.wav` in its folder.

**A vocal, start to finish:** record the verse onto pad 1, **SPLIT** it into 4,
make the pattern 4 bars long (hold **BAR**), and tap each line into its lane
where it should start.

### The drum kit

![The KIT view](images/kit.png)

Tap **KIT** (under the sound tiles) and the pad shows the drums.

- **◀ name ▶** at the top steps through the **seven kits**: TR-808, TR-909,
  Linn 9000, MR-12, Tokyo Synthetics, Power and Percussion. The beat
  carries on in the new kit straight away.
- The **eight lanes** (KICK … CRASH) show what each plays. **Tap a lane**
  to pick it and hear it; lanes light up as they're hit.
- **Build your own kit** from the picked lane's row underneath:
  - **◀ sample ▶** steps through all **155 drum samples**, from every kit
    (hold to run through them). Any lane can play anything: a 909 kick
    with Linn hats and a conga for a tom.
  - **SMPL** puts the SAMPLER's sample (what's between its S and E handles)
    on the lane: record a clap, a knock or a beatbox snare, or load a WAV
    first. It's the sample of the part you were on or, if that has none, the
    first part's that does.
  - **TUNE** (±24 semitones) and **LEVEL** (0–200%).
  - A changed kit says **(YOURS)**; a dot marks the lanes you changed.
    Stepping to another kit starts again from that kit.
- The closed **HAT** cuts off a ringing **OPEN** hat, as on a real drum
  machine.

The kit is saved with your song, including lanes playing your own samples
(as `drum1.wav`…`drum8.wav` in the song's folder).

## 9. The MIX page: balancing the parts

The MIX page (the faders icon) has a **channel strip** for each part, one
for the drums and one for the [shots](#shots-one-shots-and-vocals). Every part plays through its own strip, so you can turn
the bass down, crush the drums or push the lead to one side without
touching anything else.

A strip, top to bottom:

- **Name sticker**: the part and its sound ("2 PLUK"), DRUMS or SHOTS. Tap a
  part's sticker and the keys play that part. A small triangle marks the
  part you're on.
- **Fader** (left): the strip's level. The little ticks are where it
  starts; the top is about 5 dB louder. Drag the cap up or down. The
  **meter** inside the fader lights up as the part plays, and the top two
  segments run hot.
- **Six knobs**, in three rows: DRV CRSH / ECHO VERB / TONE PAN. Drag up to
  turn one up, down to turn it down. Its value shows underneath while you
  turn it.

  | Knob | Does |
  |---|---|
  | **DRV** (drive) | Soft clipping: warm, then fuzzy. It's levelled, so it gets dirtier rather than much louder. |
  | **CRSH** (crush) | Fewer bits and a lower sample rate: gritty, then a broken toy. |
  | **ECHO** | How much of this strip goes into the echo (a *send*): turn it down for drums, up for a lead. |
  | **VERB** | How much goes into the reverb. |
  | **TONE** | Dark ← middle → bright, like the SOUND page's TONE but for this strip only. |
  | **PAN** | Left ← centre → right. Clearest on headphones. |

  TONE and PAN click into the middle as you pass it.
- **Double-tap** a knob or fader to put it back where it started.
- **MUTE** silences the strip. **SOLO** silences every strip that isn't
  soloed (solo several to hear just those). Silenced strips fade back.

Good to know:

- MUTE here and holding a part sticker on the SYNTH page are the same
  switch: either one turns it on or off. The drums and the shots can only be
  muted here.
- There's **one echo and one reverb** for the whole song: each strip's ECHO
  and VERB knobs choose how much of that strip goes into them, and the
  SOUND page's ECHO and VERB sliders set how loud they come back. A new
  song starts with the drums out of the echo and only a little in the
  reverb; everything else fully in. TONE and VOL on the SOUND page work on
  the whole mix, and the FX page's effects come after that, on everything.
- The mixer is saved with the song.

### MIXDOWN: your song as a WAV

**MIXDOWN** (top right of the MIX page) records the finished song to a
stereo WAV file, at full quality:

1. Tap **MIXDOWN**. The song starts from the top (with the tape, if SEQ
   LINK is on) and everything you hear is recorded: the parts, the mixer,
   the tape, and anything you play or do on the FX page while it runs. The
   sticker and the top screen show **MIXDOWN 0:12** as it goes.
2. With an arrangement that **ENDS** (the [SONG sheet](#the-song-sheet-arranging)),
   it ends by itself when the song does, plus three seconds so the echo
   and reverb ring out (**TAIL**). Otherwise press **START** or tap the
   sticker to stop; tap again during TAIL to finish at once.
3. The file is `sdmc:/3ds/vibe-machine/mixes/<SONG NAME>.wav` (or
   `UNTITLED.wav`), replaced each time you mix that song. Copy it off the SD
   card and share it. To hear it here, look in **YOUR MIXES** on the
   [main menu](#the-main-menu).

The stereo WAV uses the engine's sample rate. On 3DS this is 24,546 Hz
from v0.6.0 onwards. This leaves more time to play chords while editing
a synth. High notes and cymbals can sound softer than in v0.5.3.
Android records at 48 kHz.

**On Android** (10 and later) each mix is also copied to **Music/Vibe
Machine** on the phone: open it from your Files or music app and share it.
A message says when it's there. Mixing the same song again adds a numbered
copy there instead of replacing the last one.

## 10. The FX page: performance effects

![FX page with STUTTER](images/fx-stutter.png)

The FX page has two views, picked with the stickers at the right of the tab
row: **PLAY**, four effects on an XY pad (below), and **PUNCH**, sixteen
punch-in effects on pads ([PUNCH](#punch-sixteen-punch-in-effects)). Both
work on the whole mix, and you can use them together: a dot on the PUNCH
sticker means punch-ins are running while you're on PLAY.

### PLAY: the XY pad

Pick an effect on the left, then **touch the pad**: the effect is on while
your stylus is down, and X and Y shape it. The pad's background shows what
the axes do.

| Effect | X | Y | Top screen |
|---|---|---|---|
| **CRUSH** | Sample rate: smooth → chunky | Bits: clean → lo-fi | Pixelates |
| **SWEEP** | Left: low-pass (dark). Middle: off. Right: high-pass (thin) | Resonance | Darkens / flashes |
| **STUTTER** | Repeat length: 1/2 to 1/32 note, locked to the tempo | Gate: full → choppy | Freezes and glitches |
| **TAPE** | How fast the tape stops: quick → slow | Wobble | Slows down and dims |

- **HOLD**: when it's on, effects **stay on** after you lift the stylus,
  so you can stack them. Tap a held effect's sticker again to drop it, or
  turn HOLD off to drop them all.
- A dot on a sticker means that effect is running.

### Recording FX moves (automation)

Your bitcrusher sweep can be part of the pattern:

1. On SEQ, turn on **●** (record) and press **START**.
2. Go to **FX** and play the pad: **REC MOVES** shows in its corner, and
   every step you hold the pad over remembers the effect and where your
   stylus was. A strip of 16 cells along the bottom of the pad shows which
   steps have a move, in the effect's colour.
3. Turn ● off. From now on that pattern plays your moves back by itself:
   the effect comes on at those steps and goes off at the first step
   without one. Touch the pad at any time to take over.
4. **Tap a cell** in the strip to erase that step's move. ✕ on the grid
   clears the moves along with everything else in the pattern.

Moves belong to the pattern (slot), so a chorus slot can have its own
filter sweep, and they're saved with the song.

![CRUSH pixelating the top screen](images/fx-crush.png)

### PUNCH: sixteen punch-in effects

![PUNCH: LOOP 1/8 held, the top screen circling along](images/punch.png)

Tap **PUNCH** in the tab row. **Hold a pad**: its effect is on; **let go**:
it's off. Everything lands on the beat: an effect comes in (and goes out) on
the next 1/16 of the sequencer, and every repeat is a note value at the
song's tempo, so it can't fall out of time. A pad waiting for its 16th
flashes its border; a pad that's on drops down and lights up. With the
sequencer stopped there's no beat to wait for, so it starts at once.

| Pad | What it does | Top screen |
|---|---|---|
| **1/4**, **1/8**, **1/16**, **1/32** | Beat repeat: what plays from the 16th you hit, repeated every 1/4 … 1/32 note | The scene loops with it, flashing on every repeat |
| **TRIPLET** | Repeats in threes against the beat (1/8-note triplets) | Loops too |
| **SHUFFLE** | The last bar's sixteen 16ths, replayed in a new order (on-beats stay on-beats, the downbeat stays first), then that new bar again | A row of cards shows which 16th of the old bar is playing |
| **REVERSE** | The last beat, backwards | Runs backwards |
| **SCRATCH** | The record pulled back and pushed forward under your hand, twice a beat | Wobbles with the record |
| **OCT UP**, **OCT DN** | The whole mix an octave up (2×) or down (½×), kept in time | Runs at double / half speed |
| **RISER** | Pitch and a high-pass filter climb over a bar: the build before a drop | A tide of light rises |
| **LO-FI** | Wobbly old tape, a small dull speaker, dust and crackle | Warm, dusty and scan-lined |
| **GATE** | Chops the sound to a rhythm locked to the bar (x.xx .xx. x.xx .x.x) | The lights go out with it |
| **KILL LO**, **KILL HI** | DJ kills: the bass gone, or the top gone | The lower / upper half dims |
| **DUB** | Throws what's playing into a dotted-1/8 echo that bounces left and right and **keeps ringing after you let go** | Ripples, until the echo dies |

- **Slide** across the pads without lifting: each takes over on the next
  16th. Slide from **1/4** along to **1/32** for a roll that speeds up.
- A **quick tap** still plays one 16th.
- **Several at once**: with **HOLD** (in the tab row) on, a tap leaves a
  pad on (it gets a pin) and a second tap lets it go, so you can stack
  them; turn HOLD off to let go of them all. Held pads and the one under
  your stylus combine in a fixed order: one repeater (the shortest loop
  wins; then TRIPLET, SCRATCH, REVERSE, SHUFFLE) → OCT / RISER → LO-FI →
  KILL LO → KILL HI → GATE → DUB. So LOOP 1/16 + GATE gates the loop, and
  DUB catches everything before it.
- Every change fades over a few milliseconds, so nothing clicks.

**Putting punch-ins on steps.** The pad you touched last has a folded
corner, and the strip of 16 cells under the grid is the bar (the one on
screen on SEQ): cells in that pad's colour are the steps it's on. **Tap a
cell** to put it on that step, or take it off. Small marks in a cell are
other pads' steps; the pips on a pad count its steps in this bar. While
the pattern plays, each step turns its effects on for exactly that step
(two steps of 1/16 in a row: one stuttered 16th repeated). Or record them:
with **●** on and the sequencer playing, every step you hold a pad through
goes into the pattern (**REC** shows by the strip). Your stylus always
plays on top of what's sequenced.

Punch-ins belong to the pattern (slot), like FX moves, and are saved with
the song. ✕ on SEQ clears them along with the rest of the pattern.

![PUNCH steps: REVERSE (the folded-corner pad) on steps 12 and 13 in its colour, LOOP 1/16's steps as small marks, the top screen looping along](images/punch-steps.png)

## 11. The TAPE page: recording tracks

![TAPE page](images/tape.png)

A four-track tape, 60 seconds long, measured in **bars**. There are two ways
to put something on it:

- **[Bounce](#bounce-turn-a-part-into-audio)** a part: the pattern plays once
  by itself and comes back as audio, in the same place.
- **[Record](#recording-a-track)** yourself playing, on top of whatever's
  going.

(For recording a sound to play on the keys, use the **SAMPLER**:
[section 8](#8-the-sampler).)

Next to each track's number is **what's on it**: **EMPTY**, **PART 1**, **D+2**
(the drums and part 2; the shots are **S**), **ALL** or **TAKE** (something you played).

### Bounce: turn a part into audio

It frees the part to do something else, saves CPU, and gives you audio to
scratch, reverse and sample.

1. Tap **TOOLS**, then **A PART ONTO THE TAPE...**
2. **WHAT**: any mix of part **1**, **2**, **3**, the drums (**DR**) and the shots (**SH**); each button is
   in or out (parts 1 and 2 with no drums, say). Or **ALL** of it.
3. **ONTO**: the tape track. A bar under **T1** to **T4** means there's
   something on it already (the tracks on the left say what). Pick one of those
   and you can choose: **MERGE** adds the new part to it, and **REPLACE** puts
   the new part there instead.
4. Tap **RECORD ONTO TAPE 2** (or **REC**).

Everything stops and goes quiet, the pattern plays **once**, only what you're
bouncing, and then it stops and waits for the last note, its echo and its
reverb to die away: that **tail** is recorded too, and rings on over the loop as
it would have live. A bar shows how far it's got. Tap it to cancel, and the tape
is as it was.

From then on, press **START** and the part comes **from the tape**, looping with
its pattern, and the live part is off. It goes with the pattern it came
from: play pattern B and that track is silent, and B's own part is live. (**WITH
PATTERN A** in TOOLS is that; tap it for **WITH ALL PATTERNS**.) If your song has
rows, the ones with that pattern change over to the tape by themselves.

To hear the part live again, **M**ute the track, or wipe it. Nothing in the
pattern was changed.

**ALL** takes everything you hear, the other tape tracks and the FX page
included, and mutes the other tracks, since they're in it now. The tape is mono,
so pan isn't kept.

### Recording a track

1. **Tap a track sticker** (1–4) to choose which track records. It turns
   coloured.
2. Tap **●** to arm recording.
3. Tap **▶**. With **SEQ LINK** on (the default), the sequencer starts at
   the same moment, so your take lines up with the beat.
4. Play. The other tracks play back while you record, so you can layer. What's
   recorded is everything that's live: your playing and the pattern's live
   parts, but not the other tape tracks and not the FX page. To get just your
   playing, mute the rest on [MIX](#9-the-mix-page-balancing-the-parts).
5. Tap **■** to stop. The tape is saved when it stops (in the background:
   you can carry on playing while it writes). A take that reaches
   the end of the tape (60 seconds) stops there by itself, as does one when the
   song ends (after its tail); one on a track that [loops](#a-track-can-loop)
   stops once it has been round, and plays.

The window shows all four tracks scrolling past the playhead (red while
recording), with a numbered line at each bar and a tick at each beat. The
counter reads bar and beat: **5.2** is the second beat of bar 5.

### The tape in a song

On the [SONG sheet](#the-song-sheet-arranging), each row says which tape tracks
play in it, with its chips **T1** to **T4**, the same as it does for the parts.
Each row starts its loops from their first bar. When the song is over the tape
stops with it.

### A track can loop

**TOOLS** → the second row's first button is the picked track's loop: **NO
LOOP** runs the whole tape; tap for the pattern's length, then twice that, and
so on up to 16 bars. The track repeats its first 1, 2, 4, 8 or 16 bars while the
others run on, and a thick line marks where it goes round. A bounce sets this
for you.

Set a loop on an **empty** track before recording and the take ends itself: it
goes round once from where you came in, then plays.

### A bar as a sample

**TOOLS** → **SAVE BAR** saves the bar under the playhead on the picked track to
your samples, named after where it came from. **>1**, **>2** and **>3** next to
it then put it on that part: its sound becomes the SAMPLER, playing that bar from any
key.

### Changing the tempo

The tape remembers the tempo it was recorded at. With **SEQ LINK** on, it
speeds up and slows down with the song and stays on the beat. It works like a
record: faster is also **higher**, slower is **lower**. A few BPM either way is
hardly heard; for a big change, change the tempo and bounce again, with
**REPLACE**.
Wipe all four tracks and the tape takes the song's tempo afresh.

### Building a song layer by layer

1. **TOOLS** → bounce the drums (**DR**) onto track 1. They loop from the tape now.
2. Bounce part **1**, the bass, onto track 2 (or parts **1** and **2** together), or **MERGE** it with the drums on
   track 1 to save a track.
3. Record yourself playing a melody over them onto track 3. Now you're free to
   change the patterns and sounds without losing what you made, or to scratch,
   reverse and slow the tape.
4. On the SONG sheet, pick which of those tracks play in each row: just **T1**
   for the intro, all of them for the chorus.

### Playing with the tape

- **⏮** rewinds to the start.
- **Drag the tape window** to **scratch**: the tape moves with your stylus,
  and stops under your finger when you hold still.
- **The speed strip**: from **REV ×2** through **REV** and **STOP** to
  **×1** and **×2**. It snaps at reverse, stop and normal speed. Reverse
  anything you've recorded!
- **M** on a track mutes it.
- **Hold a track sticker** for about a second to **wipe** it. A bar fills
  while you hold.
- **SEQ LINK** on: **START** plays the tape from the top along with the
  beat (and stops it), so your taped layers always play along, at the song's
  tempo. Scratched away from the beat, it falls back in at the next bar. Off:
  the tape and sequencer start and stop independently, and the tape keeps its
  own tempo.

## 12. Songs: saving your work

![SONGS page](images/songs.png)

Open it from **SONGS** (the floppy disk) on the SOUND page.

- **SAVE AS** asks for a name on the 3DS keyboard and suggests a random one
  (*NEON GECKO 7*, *TURBO LLAMA 78*, …). If another song already has that
  name, you're asked to **hold** to replace it.
- **SAVE** saves over the current song. Only what changed is rewritten.
- **LOAD** opens the selected song. If you have unsaved changes, you have to
  hold it, so you can't lose work by accident.
- **DELETE** and **NEW** (a blank song) always need a hold.

A song keeps **everything**: all eight patterns, song mode, swing, tempo,
each part's sound and macros, the mixer, the sliders, the FX
settings, **all four tape tracks and each part's sample**.

The top screen shows the song's name, with `*` while there are unsaved
changes. Separately, whatever you're doing is autosaved as you go, so
you'll find it again next time you start, even without saving.

### Online Songs

![Run It Back in the 3DS online library](images/3ds-online.png)

Open **Main Menu → Your Mixes → Online Songs** on either platform. You'll
need an internet connection. You can use the library without an account.

1. **Download a song.** Select **Run It Back** and tap **Download**.
   Open **Load Song** to find your copy. You can edit the patterns, sounds
   and recorded audio. If the name already exists, the new copy gets a
   number so you keep both.
2. **Share one project.** Save your song first. For an older project, save
   it again in the current version. Tap **Pick a saved song to upload**,
   select it and choose **Review Upload**. Check the song folder for
   private recordings and samples you don't have permission to share.
   **The upload includes unused takes.** Tap **Publish** to make this
   project public after automatic file checks. Your other songs, personal
   riff library and stereo mixdowns stay local.
3. **Take it down.** On the device you used to publish, select the entry
   marked **Yours** and confirm **Unpublish**. Deleting a local song
   leaves the online entry in place. People who downloaded it keep their copies.

Keep your removal keys private. When moving to another 3DS SD card, copy
`/3ds/vibe-machine/.share-keys/` with your saves. Uninstalling the Android
app or clearing its data can remove the keys.

## 13. Themes and 3D

SOUND → **MENU** → **OPTIONS** → **THEME** steps through nine looks: **Prism**,
**Graph Paper**, **Midnight**, **Teal Pop**, **Lime Rave**, **Grape Soda**,
**Leopard**, **Sunshine** and the **Vapor Sunset**, with its striped sun
and neon grid.

Push up the **3D slider**: the back layers of triangles sink into the
screen, the waveform floats in the middle, and the bursts from your notes
fly out at you.

## 14. Recipes

**Bass, chords and lead**
1. SYNTH → part **1** → SQUELCH. SEQ → ROLL: draw a bass line in the low
   rows.
2. Part **2** → JUNO: draw long chords (stretch them across 4 steps). The
   bass shows faintly underneath.
3. Part **3** → BELL: a few high notes on top. Mute parts by holding their
   stickers to hear each layer alone.

**A beat in two minutes**
1. SEQ → tap the dice until you like the drums.
2. Play a key you like, then tap a few synth-row cells.
3. Drag SWING to about 20%. Press START.

**Build a song**
1. Make pattern **A**. Hold **B** to copy A into it, then change B a little:
   drop the kick, add a crash.
2. Hold **C**, roll the dice for a fill, and keep what you like.
3. Turn **SONG** on: A → B → C → A … Tap a slot to go back to one of them.

**Tape a performance**
1. TAPE → TOOLS → bounce the drums onto track 1.
2. Pick track 2 → ● → ▶ (the beat starts with it) and play a melody over it.
3. ■, then play it all back and go to FX: STUTTER and SWEEP work on the tape
   too. MIXDOWN keeps that as a WAV.
4. Drag the speed strip to **REV** and listen to it backwards.

**Your voice as an instrument**
1. SYNTH → SMPL → hold REC and sing "ooh" for a second.
2. Hold L and play chords, a choir of you.
3. Drag the mascot right to start each note mid-word for a stuttery feel.

**Make room in the mix**
1. MIX → pull the bass strip's fader down a little until the chords sit on
   top of it.
2. Turn the drums' **CRSH** up a third of the way for a dusty beat, and
   the lead's **DRV** up for bite.
3. Pan the chords a little left and the lead a little right. SOLO the
   bass to check it on its own, then SOLO again to bring everything back.

**Wobble on demand**
1. FX → TAPE, HOLD on, touch the pad near the right ("slow stop") and high
   (wobble): the whole mix drops like a dying cassette.
2. Tap TAPE again to let it spin back up.

**A drop**
1. FX → PUNCH. Over the last bar before the chorus, hold **RISER**.
2. Just before the one, slide to **1/8**, then on along to **1/32**.
3. Let go on the one, and hit **DUB** on the last beat of the chorus so it
   echoes into the next bar.
4. To keep it, record it: ● on, START, and do it again.

## 15. Troubleshooting

- **"NO AUDIO: DSP firmware missing"**: the 3DS needs `dspfirm.cdc` in
  `sdmc:/3ds/`. Run the DSP1 homebrew once. In Azahar, run
  `sh tools/azahar-sd-setup.sh` instead.
- **REC says N/A**: the microphone service didn't start. Restart the app.
- **The CPU meter is high or there are gaps**: JUNO and DX7 are the heavy
  sounds, and long notes that ring over each other (strings, pads with a
  slow release) pile up. Two JUNO parts with a lighter third are
  comfortable on an original 3DS; three, or a DX7 playing chords, can
  break up. Use a lighter sound on one part, shorter releases, or fewer
  notes at once, or bounce a part to tape.
- **Where are my files?** In `sdmc:/3ds/vibe-machine/`. Songs are folders
  in `songs/`, saved patterns are in `riffs/` and exported WAVs are in
  `mixes/`. Back up the whole folder, including `.share-keys/` if you publish.
- **Where is my download?** Open **Load Song**. A [downloaded project](#online-songs)
  appears alongside your saves. If you already had a song by that name,
  look for a number at the end of the new copy's name.

## On Android

![The PLAY, PATTERN, SOUND and FX tabs on a phone](images/phone.png)

The app opens on the [main menu](#the-main-menu). **OPTIONS** there has all nine
themes to tap, and two settings the 3DS doesn't: **LAYOUT** and **KEEP SCREEN
ON**.

There are no 3DS buttons here: what they did has a button of its own on the
page that uses it. Along the top, always there: play / stop, record and the
tempo (- and +), standing on the **stage**: the 3DS's top screen, which dances
to what you play, FX and PUNCH included. On it is the sound you're on, as a
creature: it hops to its own notes, watches your finger, and sleeps while its
part is muted (the others have creatures too: look for them on the mixer, the
tape and the main menu). On PLAY and SOUND the stage is bigger, with the sound's name and
the arrows to change it. Tags on it have the song's name, and say when a song's
rows, the tape or a mixdown are running.

Under those is the **beat strip**, on every page, so you always know where you
are: **BAR 2/4** is the bar that's playing out of the pattern's bars (with a
block for each), then come the bar's four numbered beats of four steps. Steps
with something on them are coloured, the beat you're on is bright, and the
playing step jumps up. The label turns to the record colour when ● is on, and
says whether it's waiting for play or recording; with the COUNT-IN on, it counts
you in.

Along the bottom, the seven tabs. Most pages also have the five tracks, the
three parts, the DRUMS and the [SHOTS](#shots-one-shots-and-vocals); the one you pick stays picked from tab to tab.
Turn the phone sideways and everything rearranges to fit.

**Playing to people?** Tap the stage and it fills the screen, sideways,
and the phone stays awake. Touch it to throw shapes about; that also brings up
play / stop and close for a moment. Back closes it too.

![The visualiser filling the screen](images/phone-stage.png)

- **PLAY**: pads in the song's key. Every finger is a note, so a chord is
  just several fingers. **CHORDS** makes each pad a whole chord (what holding
  L does on the 3DS). **- OCTAVE +** moves the pads, the key's button opens
  the key, the scale and the ARP, and the arrows step through sounds. On the
  DRUMS track the pads are the kit, and on SHOTS they're your samples. Touch ●
  and play to record.
- **PATTERN**: the drum grid, a part's piano roll, or the SHOTS' lanes (tap: it
  starts there; tap it again: gone; drag: it moves). Tap to add a note or
  take it away; drag right as you add one to make it longer. The pads along the
  bottom play the track, so you can record here too: ●, then play, and the grid
  follows the bars as you go (sideways, the pads come up when ● is on, in place
  of the tools for single notes). **LOUD** and
  **SLIDE** change what a tap on a note does. **IN KEY** shows only the key's
  notes; tap it for all of them. **ZOOM** shows half a bar, with bigger
  steps, and the small picture of the pattern above takes you anywhere in
  it. **A** to **H** are the patterns: hold one to copy the pattern you're on
  into it. **1 BAR** goes to 2 and 4 bars. The arrows undo and redo, the die
  writes something new for this track and ✕ empties it (both can be undone).
  **RIFFS** opens the [riff library](#ready-made-patterns). Choose **DRUMS**
  for beats or a numbered part for melodies. Each track shows its instrument
  and current riff. Filter by **BASS**, **KEYS** or **SYNTH** and tap the
  genre to browse. **SAVE RIFF** stores a track for reuse in **MY RIFFS**.
  **GRID 1/16** is [QUANTIZE](#quantize): the grid that what you record and draw lands on, down
  to 1/32 and triplets, and a button to tidy what's there already.
  What's lit is what the pattern has; nothing is until you pick one.
  **SONG...** arranges the patterns into a song: **+** adds a row; tap a row to
  choose its pattern, how many times it plays, and which parts **and tape
  tracks** play in it. **PLAY PLAYS** says whether play plays the song or the
  pattern you're on. While it's the song, the button reads **SONG ON**, and a
  tap on any of **A** to **H** takes you back to that pattern.
- **SOUND**: pick a sound and drag on its pad (or scroll its patches, or
  draw its wave), with a row of keys under it to hear what you're doing.
  **SHAPE**, **FILTER**, **LFO** and **VOICE** are the 3DS's
  [EDIT](#edit-shaping-any-sound) sheets. **SAVED** keeps sounds and
  brings them back. **SAMPLER** and **DRAW** take the whole page, to leave room for
  the wave: **SOUNDS** there has the other sounds. Each part has a
  [sample](#8-the-sampler) of its own, and **SAMPLES** there can copy another part's. The first
  time you touch RECORD, Android asks to let the app use the microphone;
  allow it and touch RECORD again. On the DRUMS track this is the kit, and on
  SHOTS the eight pads: **RECORD** or pick from **SAMPLES**, **SPLIT...** a long take
  over several, and touch its name to change it. **MY SYNTHS** is the one you
  [wire up yourself](#my-synths-wire-up-your-own).

  ![A vocal in pieces on the SHOTS track](images/phone-shots.png)

- **FX**: **PAD** is the XY pad, **PUNCH** the sixteen punch-in effects;
  hold several at once, and play the keys under them too. **HOLD** keeps them on when you let go.
- **MIX**: faders, MUTE and SOLO, and sliders for the track you pick.
  MIXDOWN is at the top, and the WAV lands in the phone's **Music/Vibe
  Machine**.
- **TAPE**: the [four-track](#11-the-tape-page-recording-tracks). Drag the tape
  to scrub. Under each track's number is what's on it, and which pattern it goes
  with. **BOUNCE...** records any mix of the parts, the drums and the shots, or everything: tap
  each one in or out, pick the tape track, and if there's something on it already, **MERGE** or **REPLACE**. It
  plays the pattern once, waits for the tail, and stops.
  **BAR > SAMPLE** saves the bar under the playhead and offers it to a part; **1:
  NO LOOP** sets how many bars the picked track loops, and **1: PATTERN A ONLY**
  whether it plays with every pattern. **WITH THE BEAT** is the 3DS's SEQ LINK.
- **SONGS**: save, load, start another, and delete. Names are typed on the
  keyboard that appears. Your samples and saved sounds are here too, and
  [ONLINE SONGS](#online-songs) lets you share the selected save or
  download a project. **MAIN MENU** goes back to the menu.

### MY SYNTHS: wire up your own

On Android, **MY SYNTHS** is with the other sounds (and on the main menu). It's a synth
that's a crew of creatures with wires between them. Its page on **SOUND** shows
them playing over their pad, with **LIST** for the ones you have and **EDIT**
for the studio, where you wire them up.

![The studio, and MY SYNTHS on the SOUND page](images/phone-synths.png)

One rule covers it all: **what goes IN comes OUT changed, and a creature only
touches what its OUT is wired to.**

- **MAKE SOUND**: WAVE, NOISE, SHAPER and MORPH. They have a **BEND** where the rest
  have an IN: what you wire to it bends their sound.
- **MORPH** has a whole row of waves in it, and its **SWEEP** knob slides from
  one end to the other. **VOICE** goes from OO through AH to EE, **GLASS** climbs from
  soft to icy, **GROWL** from dull to snarling, and **ORGAN** pulls out
  one drawbar after another. It's at its best moving: wire a WOBBLE to it and it
  talks, a PUFF and each note opens up, a STEPPER and it jumps along in time, or
  the PAD and it's under your finger.
- **CHANGE IT**: FILTER, CRUNCH and ECHO change the sound you feed them. With
  none they're asleep.
- **MOVE THINGS**: WOBBLE goes round and round, PUFF goes once for each note,
  STEPPER plays its eight bars (draw them with a finger). Wire one to
  somebody's IN and it moves them. Feed it a sound and it passes that on,
  moved: WAVE → PUFF → SPEAKER is a note that swells and dies away. An OUT with
  points moves things; a round one has sound in it.
- The **PAD** is your finger on the pad on the SOUND page, and has two OUTs,
  **ACROSS** and **UP**. Whatever you wire them to is what the pad does.
- Nothing is heard until it gets to the **SPEAKER**.

To build one: drag a creature up from the bottom (or tap it). Pull a wire from
an OUT to an IN, or from an IN back to an OUT; who it fits stays in colour. Drag
a wire up or down for more or less of it, and tap it to snip it. The knob under
a creature is its main one; **tap the creature** for its flavours and the rest:
a SHAPE for PUFF, FAT for WAVE, SHAPER and MORPH, and **KEEP THE SONG'S TIME** for
WOBBLE, STEPPER and ECHO. Tap the SPEAKER for CHORDS or ONE NOTE, and GLIDE.
Carry a creature down to the bottom to bin it. The arrows undo and redo, and
the die makes one nobody asked for.

The **LIST** has your synths and eleven ready-made ones: tap one to play it.
**SAVE THIS** keeps the one you're on, for every song. A song has its own copy of the
synths it uses, one for each part, so changing or deleting one in the list never changes a song.
SHAPE, FILTER, LFO and VOICE aren't there for these: the creatures do all that.

Back closes whatever is open; twice in a row, it goes to the main menu, and
twice there leaves the app.

**Rather have the 3DS's two screens?** Main menu → **OPTIONS** → **LAYOUT**. Its buttons
(L, R, SELECT, START, and OCT and SND for the circle pad) sit under the
screens, or beside them when the phone is sideways, and the rest of this
guide applies as it's written. **PHONE UI**, on the top screen, brings you
back.

**A gamepad or keyboard** plays in both: D-pad and Y B A X are the first
eight notes, L makes chords, R drums, and START plays (on a keyboard: arrows,
A Z X S, Q, W and Enter).

If Android ever says Vibe Machine isn't responding, choose **Close app**: the
next time it starts it shows what went wrong (a tap hides it), and keeps a
copy in its `vibe-machine` folder.

