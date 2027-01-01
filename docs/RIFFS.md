# Riff library review

Open [the riff guide](TUTORIAL.md#ready-made-patterns) for the controls.

The library has 12 genres with four beats, four basslines, four keyboard
patterns and four synth lines each. The fourth choice in each category is
a new two-bar set. Try the four choices in the same row together. Tap the
genre tempo and enable the suggested sounds to hear the intended groove.

| Genre | BPM | Drums | Bass | Keys | Synth | What to listen for |
| --- | ---: | --- | --- | --- | --- | --- |
| House | 124 | Loft | Lift | Loft Keys | Catchlight | Four kicks to the bar, open hats and syncopated organ bass |
| Techno | 132 | Piston | Underpass | Pressure | Five Steps | Straight kick, displaced toms and a five-step figure against the pulse |
| Grime | 140 | Stop Start | Square Cut | Cold Room | Siren Call | Sparse half-time claps and rests between short square bass phrases |
| UK Garage | 132 | Side Street | Elastic | Velvet | Cut Glass | Swung two-step kicks, quiet hat pickups, clipped chords and a vocal reply |
| Breakbeat | 130 | Rewind | Fuse | Piano Cut | Ricochet | Broken kicks, ghost snares and chopped piano answering the bass |
| Drum+Bass | 174 | Rush Hour | Tunnel | Blue Hour | Air Pocket | Fast rolling hats over held bass and slower chord movement |
| Hip Hop | 90 | Vinyl Dust | Back Pocket | Needle Drop | Low Light | Swung ghost hits, bass pickups and short electric piano phrases |
| Trap+Drill | 140 | Ice Roll | Drop Step | Frost | Night Choir | Half-time clap, hat triplets and bass glides |
| Disco+Funk | 114 | Mirror Ball | Strut | Silk Cut | Brass Answer | Offbeat hats, octave jumps and a brass response in the gaps |
| Reggae+Latin | 94 | Rockers | Dub Return | Upstroke | Island Echo | Rockers beat with offbeat organ, deep bass and a mallet reply |
| Synthwave | 104 | After Dark | Tail Lights | Sunset | Overpass | Electronic backbeat, pulsing octaves and sustained chords |
| Chill | 80 | Slow Tide | Easy Now | Soft Focus | Firefly | Sparse rim taps, space around the bass and soft bell accents |

## Checks for future changes

- Render the four tracks together for each preset position with the game
  engine, stock sounds and genre tempo. The host needs the app's
  `romfs/drums.bin` available at `romfs:/drums.bin` from the test directory.
  Without it the extra drum kits use the wrong samples.
- Listen for the bass against the kick, room for drum transients under
  sustained chords, and abrupt level changes on the lead. This review
  covered 48 four-track renders. The long vocal chords and bright bell
  lines needed less velocity.
- `tests/logic_probe.c` checks every preset in every root and scale and
  calculates the note count for all 3,072 combinations within each genre
  on an empty pattern. Include repeats up to the longest track. Several
  disco and synthwave combinations originally exceeded 128 notes.
- `tests/core_probe.c` checks track selection, saved timing, naming,
  duplicate protection, undo, invalid files and the full-pattern guard.
  Cross-genre combinations or an existing four-bar song can still exceed
  the note limit. A rejected load leaves the pattern untouched.

## Personal riffs

Each file under `riffs/` holds one drum pattern or one part, with its
category and optional genre. The app keeps up to 256 named entries on
each installation. The browser reads these files on first use. Song
uploads exclude this folder. Keep the current genre order stable because
files store the genre index. The same file format works on 3DS and Android.
