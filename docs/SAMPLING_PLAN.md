# Sampling priorities

## Next test on the original 3DS

Run [Vibe Perf](../tests/PERF.md) with the existing 65% core 1 request.
Keep the CSV and console model as the baseline before changing audio
processing. The current suite includes the eight-second sampler chord
(`sampler_8s`). Compare repeat runs on the same console.

## 1. Make radio easy to use on 3DS and Android

- Give the 3DS test build a distinct Homebrew Launcher title. Keep RADIO
  visible when CHOP is active, alongside access to KIT.
- Make the path from GRAB to playing a take or assigning it to a SHOTS
  pad clear. Make the SEQ shot lanes easier to find.
- Check tuning, reconnecting, cancelling and grabbing 1, 2, 4 or 8 seconds
  on hardware. Preserve the previous take on cancel or failure.
- Bring the same capture workflow to Android. Keep radio exclusive on
  3DS so the synth and stream decoder do not compete during playback.

## 2. Time stretching on both platforms

Let a user fit a trimmed sampler take or SHOTS pad to beats or bars at
the song tempo while preserving pitch. Keep TUNE independent. Start by
testing an offline render with preview, apply and revert, retaining the
original for repeat edits. Check duration, pitch, transients, memory and
processing time on an original 3DS and on Android. Decide how to handle
targets beyond eight seconds before committing to a storage format.

## 3. Sampler note looping on Android and 3DS

- [ ] Add a LOOP on/off control for each sampler take. With LOOP off,
  play the trimmed region once at most. With LOOP on, wrap from END to
  START while the note is held. Respect note release for both live keys
  and sequenced notes. This should work without tempo sync.
- [ ] Check short and sustained notes, loop clicks and song reloads.
  Decide whether CHOP should loop the selected slice.

## Later ideas

Chromatic playback for a selected SHOTS pad, tempo-synced looping,
source BPM entry or tap tempo, and independent pitch shifting. Use the
hardware baseline to guide future engine optimisation.
