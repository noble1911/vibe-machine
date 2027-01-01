# Vibe Machine on the original 3DS

Vibe Machine v0.7.0 brings [Online Songs](TUTORIAL.md#online-songs) and
[My Riffs](TUTORIAL.md#ready-made-patterns) to both 3DS packages and Android.
The shortcuts below use the [default 3DS controls](TUTORIAL.md#remap-3ds-controls).
See [MY SYNTHS on 3DS](TUTORIAL.md#my-synths-on-3ds) for a first patch.

## What carries over from Android

| Area | 3DS v0.7.0 |
|---|---|
| Online Songs | Open Your Mixes → Online Songs on either platform. Download an editable project or publish a saved song. Unpublish from the device that shared it. |
| Riffs | Tap RIFFS in SEQ on 3DS or PATTERN on Android. Both have 192 presets, local single-track saves and pattern previews. The 3DS top screen shows each track's instrument and riff. Android shows them on the track buttons. |
| What's New | Tap the version on the main menu of either device for offline notes. On 3DS, Left and Right also change the displayed version. |
| MY SYNTHS | The earlier 3DS build hid the final sound tile. The synth player, song data and library were already shared. The new MINE tile and main-menu shortcut open a native stylus editor. |
| Patch editing | Same 11 starting patches, 12 creatures including speaker and pad, 24 wires, two echoes, flavours, macros, sync and step values. Tap or drag between sockets. Use the numbered WIRES list for overlapping cables. |
| Patch layout | The phone lets you place creatures freely. The 320 × 240 screen fits them to 12 distinct positions. Opening or playing a phone patch keeps the stored positions. Dragging a creature writes the grid layout and can be undone. |
| Songs and library | Same .vsy synth and .vms song formats. The saved custom sound ID remains 21. Older SAMPLE files still use 20. Each part has its own copy of a custom patch. A stock sound can be copied into the user's library. |
| Playing | Physical D-pad and Y B A X give eight keys while the stylus edits. L plays chords, R plays drums. Android offers 16 touch pads and simultaneous touches. On 3DS, HOLD latches effects while the stylus moves to another pad. |
| Patterns | Existing roll tools, swing, quantize, riffs and SHOTS lanes gain half-bar zoom. L and R target the current synth and drums for dice and clear. Tap the bar counter to advance through halves. Android has a touch overview for direct seeking. |
| Arranging | Each row retains its mute mask and pattern when moved. With a SONG row selected, the Circle Pad moves it left/right and adjusts its length up/down in single bars. |
| Visuals | L + R + SELECT toggles the top-screen visualiser. Recording and editor status take precedence. Android rotation, keep-awake settings and touch gestures on the stage belong to the phone layout. |
| Audio and files | Both have the sampler, radio, time stretch, shots, mixer, FX and four tape tracks for bounce-down. 3DS radio decodes MP3. Android also uses its platform AAC decoder. 3DS mixes at 24,546 Hz to the SD card. Android mixes at 48 kHz and can export to Music. |

## Audio on the original 3DS

MY SYNTHS stays available during playback. A half-band filter brings each
custom part up to the mixer rate. An eligible final echo is shared across
the notes of a part. Modulated and intermediate delays keep their individual
state.

Under sustained load the 3DS fades extra FAT oscillators and may shorten
an older released note while a key is down. This changes playback without
editing the patch. The top screen uses a simpler background and scope
while editing or playing a custom sound under load. Stage mode keeps its
full scene.

Studio 4 lets the second core take more bank voices when a custom synth
is active. It keeps the same system CPU allowance and backs off after a
slow handoff under load. Studio 5 speeds up DX7 operators without feedback
and reuses the MIX texture for inactive sound tiles during playback on the
custom XY pad. The background there switches to a plain gradient. The
selected mascot, keys and pad remain live. See the [Studio 4 hardware
results and Studio 5 emulator comparison](../tests/baselines/2026-12-31-3ds-studio4/README.md).

[Studio 5 hardware results](../tests/baselines/2026-12-31-3ds-studio5/README.md)
showed overload with both repeated single notes and sustained chords.
The audio configuration introduced in Studio 6 runs the mixer and WAV capture at
24,546 Hz and custom voices at 12,273 Hz. The DSP resamples the output.
The high end may sound softer across the mix. Each buffer covers the same
duration. When measured load exceeds 78% and more than three custom voices
overlap, the engine can fade the oldest released note every two blocks
while a key is down. This leaves held notes and shared echoes intact.
Android retains its 48 kHz rate.

In the [Studio 6 hardware test](../tests/baselines/2026-12-31-3ds-studio6/README.md)
the DSP queue stayed supplied through all three screens. Sustained BEND
chords could still drive the mix into clipping. Studio 7 removes DC from
each custom part before the output soft clipper. It keeps the Studio 6
render rate and voice budget. The diagnostic counts frame submissions by
view and measures full-scale samples before the tape stage.

The [Studio 7 hardware run](../tests/baselines/2026-12-31-3ds-studio7/README.md)
passed the ROLL 05 playback check across all three views. The tester heard
no distortion and reported no lag. With three keys over the song, the
wiring board averaged 19.3 FPS, SYNTH 27.0 and the large XY pad 33.1.
The board also had more overlapping releases than SYNTH. The result
supports keeping the editor available during playback.

A clean `make` uses the Studio 7 audio settings without diagnostic logging.
For a comparison with the older 32,728 Hz profile, use `make STUDIO_LIVE=0`.
Run `make clean` before switching profiles.

## Verification

- `make -C tests all` exercises the graph, editing gestures and endpoints,
  save/replace/delete, older songs, macros, zoom and audio queue transitions.
  The dual-core comparison checks 384,000 samples against one core.
- `make -C tests perf-3ds` builds the console benchmark. Android's
  `:app:assembleDebug` compiles the phone and classic layouts with the
  shared creature renderer.
- Azahar ran the 3DS editor at native resolution. The guide images are
  captures of the lower screen. A separate instrumented run played each
  stock patch in order with the board open, four simultaneous sequenced
  notes and drums at 120 BPM for about 1.7 seconds per patch.
  The [emulator trace](../tests/baselines/2026-12-31-azahar-studio/stock.csv)
  has 4,700 blocks, 3,759 callbacks, at least three buffers ready at
  refill, zero late blocks, zero dry callbacks and zero all-zero blocks.
  Emulator timing cannot predict the original console's CPU headroom.
- The [earlier V8 hardware trace](../tests/baselines/2026-12-31-3ds-v8/README.md)
  covers JUNO, DX7 and drums. The new counter increments once each time
  the DSP queue goes from ready to empty. Slow blocks and passes that fill
  all four buffers are tracked separately.

## Repeating the Studio 7 hardware test

1. Start **Vibe Machine Studio 7**. Its saves and logs go to
   `sdmc:/3ds/vibe-machine-studio-7/`. Keep a named copy of the original
   song for comparison.
2. Choose **CONTINUE** and run the saved JUNO / DX7 / 808 loop for a minute.
   Play rapid single notes followed by sustained chords on the custom
   part, with and without pad sweeps. Listen for breaks in the drums
   and changes to the tone. Check FPS and the top-screen counter.
3. Stop, select part 3 and choose **SYNTH → page 2 → MINE → LIST**. Try
   NEON GROWL and BIG SUNSET. Press START to run the loop again. Hold
   keys and change a filter or wire amount while it plays. Check the
   response of the stylus, audio and the animated creatures.
4. Save a synth, exit by holding START, then reopen it and compare the
   sound and wiring. Review the new `gaps-*.csv` files for dry callbacks,
   late blocks, slow frames and silent runs before deciding on a public build.
