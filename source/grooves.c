// grooves.c -- see grooves.h. All written for Vibe Machine: the rhythms each
// style is built on, not anybody's record.

#include "grooves.h"

#include <stddef.h>
#include <string.h>

// Drums: a string per lane, its first letter the lane (Kick Snare Hat Open
// Clap Rim Tom, Z the crash), then a character a step: x a hit, X an
// accented one (the whole step's). g is a ghost hit, t+ a triplet over two steps.
// Bars may be spaced out; a lane shorter
// than the longest repeats.
typedef struct {
    const char *name;
    const char *lane[6];
} Drums;
static const char kLanes[SEQ_LANES + 1] = "KSHOCRTZ";

// Notes: a character a step. 0..9 then a, b, c... a step of the scale,
// counted from the root `base` octaves from middle C (7 to the octave, in
// every scale); - holds the note before; . is a rest. With voices it's a
// chord on that step of the scale, kept close to middle C so that one chord
// leads into the next. `marks`: A an accent, s a slide into the next note.
typedef struct {
    const char *name, *sound;
    int8_t base;
    uint8_t voices;  // 1, 3 (triads) or 4 (sevenths)
    const char *notes, *marks;
} Line;

typedef struct {
    const char *name;
    uint8_t bpm, swing;  // how fast it usually goes; percent of SEQ_SWING_MAX
    uint8_t kit;         // the drum kit it's usually played on (drums.h)
    Drums drums[GROOVES_PER_KIND];
    Line line[GROOVE_KINDS - 1][GROOVES_PER_KIND];  // bass, keys, synth
} Genre;

enum { K808, K909, KLINN, KMR12, KTOKYO, KPOWER, KPERC };

static const Genre kGenre[GROOVE_GENRES] = {
    {"HOUSE", 124, 8, K909,
     {
         {"FOUR TO THE FLOOR", {"KX...x...x...x...", "C....x.......x...", "O..x...x...x...x.", "Hx..xx..xx..xx..x"}},
         {"DEEP", {"KX...x...x...x... X...x...x...x..x", "C....x.......x...", "H..xx..xx..xx..xx", "O..x...x...x...x.", "R...x..x....x..x. ...x..x....x.x.."}},
         {"JACKIN", {"KX...x...x...x.x. X...x...x..xx.x.", "C....X.......X... ....X..x....X...", "Hx.xxx.xxx.xxx.xx", "O..x...x...x...x.", "T................ ..........x..x.."}},
         {"LOFT", {"KX...x...x...x... X...x...x...x...", "C....X.......X...", "H.x.g.x.x.x.g.x.x .x.x.x.g.x.xgx.x", "O..x...x...x...x.", "R...g.....x...g.. ...x...g.x.....x"}},
     },
     {
         {
             {"OFFBEAT", "REESE", -2, 1, "..0...0...0...0.", NULL},
             {"ROUND", "BOOM", -2, 1, "0..0..0...7.0... 0..0..0...4.5.6.", NULL},
             {"ORGAN BASS", "ORGAN", -2, 1, "0..0.0..7..0.0.. 3..3.3..4..4.6..", NULL},
             {"LIFT", "ORGAN", -2, 1, "..0-.07...2...4. ..3-.3a...5...4.", NULL},
         },
         {
             {"HOUSE PIANO", "E.PIANO", 0, 3, "0-.0..0-..0..0-. 5-.5..5-..4..4-.", "A..A..A...A..A.. A..A..A...A..A.."},
             {"DEEP CHORDS", "E.PIANO", 0, 4, "0..0.....0..0... 3..3.....3..4...", NULL},
             {"ORGAN STAB", "ORGAN", 0, 3, "..0..0....0..0.. ..5..5....4..4..", NULL},
             {"LOFT KEYS", "E.PIANO", 0, 4, ".0....0-...0..0. .3....3-...3..4.", NULL},
         },
         {
             {"FILTER HOOK", "PLUCK", 0, 1, "0.0.4..7..4.2... 0.0.4..7..9.7...", NULL},
             {"DREAMY PAD", "STRINGS", 0, 4, "0--------------- 3---------------", NULL},
             {"BELL RIFF", "BELL", 0, 1, "0..4..7...4..2.. 0..4..9...7..4..", NULL},
             {"CATCHLIGHT", "PLUCK", 0, 1, "7--.4....2..4... a--.7....5..8.6.", NULL},
         },
     }},
    {"TECHNO", 132, 0, K909,
     {
         {"DRIVING", {"KX...X...X...X...", "Hxxxxxxxxxxxxxxxx", "O..x...x...x...x.", "R...x..x....x..x.", "C............x..."}},
         {"WAREHOUSE", {"KX...X...X...X...", "O..x...x...x...x.", "Rx..x..x..x..x..x", "T......x......x.. ......x...x..x..", "C............x..."}},
         {"MINIMAL", {"Kx...x...x...x...", "C....x.......x...", "H..x...x...x..xx.", "R.......x..x..... .......x..x....x"}},
         {"PISTON", {"KX...X...X...X...", "T.x..g..x..x..g.. .x..g..x..x..gx.", "Hxxxxxxxgxxxxxxxg", "O......x.......x.", "C............x..."}},
     },
     {
         {
             {"ROLLING", "REESE", -2, 1, ".000.000.000.000 .000.000.000.047", NULL},
             {"ACID", "SQUELCH", -2, 1, "0.070.30.7.0270. 0.070.30.a.7540.", "A..s.....A.s.s.. A..s.....A.sss.."},
             {"HYPNO", "REESE", -2, 1, "0.00.00.0.00.00. 0.00.00.0.00.01.", NULL},
             {"UNDERPASS", "REESE", -2, 1, ".0-.0..0-.0..0-. .0-.0..0-.0..41.", NULL},
         },
         {
             {"DUB CHORD", "ORGAN", 0, 4, "...0.....0...... ...0.....0..0...", NULL},
             {"ECHO STAB", "E.PIANO", 0, 3, "0..0......0..... 0..0......1.....", "A..A......A..... A..A......A....."},
             {"SPIRAL", "MALLET", 0, 1, "0.7.3.7.0.7.4.7. 0.7.3.7.0.7.2.7.", NULL},
             {"PRESSURE", "ORGAN", 0, 3, "..0....0....0... .0....0....0...1", NULL},
         },
         {
             {"STEEL STABS", "FOLD", 0, 3, "..0...0...0..0.. ..0...0...0..1..", NULL},
             {"ARP UP", "PLUCK", 0, 1, "0247024702470247", "A...A...A...A..."},
             {"ACID LEAD", "SQUELCH", 0, 1, "0.73.0.a7.30.47. 0.73.0.b7.a0.43.", "A.s..A.s..A..s.. A.s..A.s..A..s.."},
             {"FIVE STEPS", "WAVY", 0, 1, "0.74.0.74.0.74.0 .74.0.74.0.74.01", NULL},
         },
     }},
    {"GRIME", 140, 0, K808,
     {
         {"COLD SNAP", {"KX.....x...x..... X.....x...x..x..", "C........X....... ........X.......", "Hx..x..x.x..x..x. x..x..x.x..x.xxx", "R...x......x....."}},
         {"TWO BAR RUN", {"KX..x..x...x..x.. X..x..x...x.x...", "S....X.......X... ....X.......X..g", "Hx.x.x.x.x.x.x.x. x.x.x.x.x.x.xxxx", "O................ ..............x."}},
         {"HALF STEP", {"KX.........x..x.. X..x......x.....", "C........X....... ........X.....x.", "Hx.xxx.x.x.xxx.x. x.xxx.x.x.x.xxxx", "O.............x.. ..............x.", "T................ ............x.x."}},
         {"STOP START", {"KX..x.......x.... X.....x..x......", "C........X....... ........X.......", "Hx..x..x...x..x.. x..x..x...x.....", "R.....g........x. ...x.......x...."}},
     },
     {
         {
             {"SQUARE SUB", "CHIP", -2, 1, "0--0--0---3-1-.. 0--0--0---6-4-..", "A.........A..... A.........A....."},
             {"COLD SLIDE", "SQUELCH", -2, 1, "0-----0---3---4. 0-----0---1-0-..", "A.....s...s..... A.....s...s....."},
             {"WOBBLE", "REESE", -2, 1, "0--..0--3-..1-.. 0--..0--6-..4-..", NULL},
             {"SQUARE CUT", "CHIP", -2, 1, "0-.0--.....1-... 0-----7..6--....", NULL},
         },
         {
             {"STRING STABS", "STRINGS", 0, 3, "0-.0-.0-..1-.... 0-.0-.0-..6-....", "A..A..A...A..... A..A..A...A....."},
             {"MIDNIGHT KEYS", "E.PIANO", 0, 1, "0..7..8.7...4... 0..7..8.a...7...", NULL},
             {"EAST BELLS", "MALLET", 0, 1, "0.2.4.7.4.2.0... 0.2.4.9.7.4.2...", NULL},
             {"COLD ROOM", "STRINGS", 0, 3, "0--........1-... ......0..6--....", NULL},
         },
         {
             {"BRASS HITS", "SUPERSAW", 0, 3, "0..0....0..1.... 0..0....6..4....", "A..A....A..A.... A..A....A..A...."},
             {"ICE LEAD", "CHIP", 0, 1, "0..3..2.0....... 0..3..4.7.4.....", "A..A..A.A....... A..A..A.A......."},
             {"WAR HORN", "FOLD", -1, 1, "0---..0-1---.... 0---..0-6---....", NULL},
             {"SIREN CALL", "FOLD", 0, 1, "7.7...8-7....... ...4..7..6-.....", NULL},
         },
     }},
    {"UK GARAGE", 132, 45, K909,
     {
         {"2-STEP", {"KX.........x..... X......x..x.....", "S....X.......X... ....X.......X...", "H..x..gx...x..gx. ..x..gx...x..g.x", "R.......x........ ...x.........x.."}},
         {"FOUR BY FOUR", {"KX...x...x...x..x X...x...x.x.x...", "C....x.......x...", "H..x..xx..x..x.x.", "O..x...x...x...x."}},
         {"SKIPPY", {"KX.....x...x..... X..x......x...x.", "S....X.......X... ....X.......X..g", "H..xg.x.x..xg.x.. ..xg.x.x.xg..xg.", "R......x..x...... ...x.....x......"}},
         {"SIDE STREET", {"KX......x..x..... X..x......x..x..", "S....X.......X... ....X..g....X...", "H..xg.x..gx.x..xg .gx..x.x.g.x..x.", "O......x......... ..........x.....", "R...x.....g...x.. ......x........g"}},
     },
     {
         {
             {"WARP", "REESE", -2, 1, "0-..0.3-..0-..6. 0-..0.3-..4-..2.", NULL},
             {"BUMPY", "BOOM", -2, 1, "0..0...0..3..0.. 0..0...0..6..4..", NULL},
             {"ORGAN LINE", "ORGAN", -2, 1, "0.0..7..0.0..4.. 3.3..a..4.4..2..", NULL},
             {"ELASTIC", "REESE", -2, 1, "0-....7...0--.2. 3--..a....4-.6..", NULL},
         },
         {
             {"CHOPPED KEYS", "E.PIANO", 0, 4, "0..0..0.....0... 5..5..4.....4...", NULL},
             {"SOUL ORGAN", "ORGAN", 0, 4, "..0..0....3..... ..0..0....4.....", NULL},
             {"VIBES", "MALLET", 0, 1, "0..2..4...7..4.. 5..4..2...4..2..", NULL},
             {"VELVET", "E.PIANO", 0, 4, "...0..0..0...0.. ...3..3..4....4.", NULL},
         },
         {
             {"VOX CHOP", "VOX", 0, 1, "0.0..4.4..2..0.. 0.0..7.4..2.....", NULL},
             {"PLUCK SKIP", "PLUCK", 0, 1, "0..4..7..4.2..4. 0..4..9..7.4..2.", NULL},
             {"SILK PAD", "STRINGS", 0, 4, "0-------5------- 3-------4-------", NULL},
             {"CUT GLASS", "VOX", 0, 1, ".7...4..2..4.... .a..7..5...6..8.", NULL},
         },
     }},
    {"BREAKBEAT", 130, 0, KPOWER,
     {
         {"BREAKS", {"KX..x......x..x.. X..x...x..x.....", "S....X..g....X..g ....X..g.g..X.x.", "Hx.x.x.x.x.x.x.x. x.x.x.x.x.x.x..."}},
         {"BIG BEAT", {"KX..x..x...x..... X..x..x...x...x.", "S....X.......X... ....X.......X.xx", "Hx.x.x.x.x.x.x.x.", "O..............x.", "ZX............... ................"}},
         {"CHOPPED UP", {"KX.x.......x..... X.x.......xx....", "S....X..g.g..X... ....X..g.g..X.xx", "Hx.x.x.xxx.x.x.x. x.x.x.xxx.x.....", "O................ .............x.."}},
         {"REWIND", {"KX..x..x..x....x. X.x....x..xx....", "S....X..g....X..g ....X.g..g..X.x.", "Hxxx.x.x.xxx.x.x. x.x.xxx.x.x.xxx.", "O.............x.. ...............x"}},
     },
     {
         {
             {"BIG RIFF", "SQUELCH", -2, 1, "0.0.3.0.4.3.0... 0.0.3.0.6.4.3...", "A...A...A....... A...A...A......."},
             {"RAVE BASS", "REESE", -2, 1, "0-..0-..0-3-4-.. 0-..0-..0-6-4-..", NULL},
             {"LOW SLUNG", "PLUCK", -2, 1, "0..0.0..3.4..0.. 0..0.0..7.6..4..", NULL},
             {"FUSE", "SQUELCH", -2, 1, "0..7-.0..4..2.0. 0.7-...6-.43..0.", NULL},
         },
         {
             {"RAVE PIANO", "E.PIANO", 0, 3, "0..0..0.0..0..0. 5..5..5.4..4..4.", "A..A..A.A..A..A. A..A..A.A..A..A."},
             {"HARDCORE ORGAN", "ORGAN", 0, 3, "0.0..0..0.0..... 6.6..6..3.3.....", NULL},
             {"FUNK CUT", "E.PIANO", 0, 1, "0..02.3..43...0. 0.0..23..6.4.32.", NULL},
             {"PIANO CUT", "E.PIANO", 0, 3, "0-.0...0..0...0. 0-.0...6..4..3..", NULL},
         },
         {
             {"RAVE STABS", "SUPERSAW", 0, 3, "0..0..0.....0... 6..6..0.....3...", "A..A..A.....A... A..A..A.....A..."},
             {"BIG SAW", "FOLD", -1, 1, "0--.0-3-..2-0-.. 0--.0-6-..4-2-..", NULL},
             {"ACID BREAK", "SQUELCH", 0, 1, "0.7-0.a.7.0-5.3. 0.7-0.a.b.a-7.4.", "A.s...A...s.A... A.s...A...s.A..."},
             {"RICOCHET", "SUPERSAW", 0, 1, "7..42...0-....4. 7..42..6..4..3..", NULL},
         },
     }},
    {"DRUM+BASS", 174, 0, KPOWER,
     {
         {"TWO STEP ROLL", {"KX.........x..... X.........x..x..", "S....X.......X... ....X..g....X..g", "Hx.x.x.xxx.x.x.x. x.x.x.x.x.xxx.x."}},
         {"JUNGLE", {"KX.x.......xx.... X.x.......x.....", "S....X..g.g..X..x ....X..g.g....X.", "Hx.x.x.x.x.x.x.x.", "O................ ..........x....."}},
         {"HALFTIME", {"KX.....x......... X..x......x.....", "S........X....... ........X......x", "Hx.x.x.xxx.x.x.x. x.x.xxx.x.x.x.xx"}},
         {"RUSH HOUR", {"KX.........x..... X......x..x.....", "S....X..g....X... ....X....g..X..g", "Hx.x.xxx.x.x.x.xx x.x.x.xxx.x.xxx.", "O......x......... ..............x."}},
     },
     {
         {
             {"JUNGLE SUB", "REESE", -2, 1, "0-----..0-3-2-.. 0-----..6---4---", NULL},
             {"ROLLER", "REESE", -2, 1, "0-0-..0-..3-0-.. 0-0-..0-..6-4-..", NULL},
             {"DEEP SUB", "BOOM", -2, 1, "0-----------..0- 3-------4-------", NULL},
             {"TUNNEL", "REESE", -2, 1, "0-------..7-4-.. 5----..5..4---6-", NULL},
         },
         {
             {"LIQUID", "E.PIANO", 0, 4, "0-----0---..5--- 3-----3---..4---", NULL},
             {"ATMOSPHERE", "VOX", 0, 3, "0--------------- 5---------------", NULL},
             {"TUMBLE", "MALLET", 0, 1, "0.2.4...7.4.2... 0.2.4...9.7.4...", NULL},
             {"BLUE HOUR", "E.PIANO", 0, 4, "0-------....0--- 5-----..5-4-----", NULL},
         },
         {
             {"STAB RUSH", "SUPERSAW", 0, 3, "0..0......0..... 3..3......4.....", NULL},
             {"SKY ARP", "PLUCK", 0, 1, "0.4.7.9.7.4.9.7. 5.7.9.c.9.7.c.9.", NULL},
             {"GLASS BELLS", "BELL", 0, 1, "7.....9.....4... 8.....6.....4...", NULL},
             {"AIR POCKET", "BELL", 0, 1, "..7-..9...b.7... ..c---..97..8-b-", NULL},
         },
     }},
    {"HIP HOP", 90, 30, KLINN,
     {
         {"BOOM BAP", {"KX......x..x..... X.x....x..x.....", "S....X.......X... ....X.......X..g", "Hx.x.x.x.x.x.x.x. x.x.x.x.x.x.x...", "O................ ..............x."}},
         {"DUSTY", {"KX..x......x.x... X..x...x..x.....", "S....X.......X...", "Hx.xxx.x.x.x.x.xx x.xxx.x.x.x.x.x."}},
         {"HEAD NOD", {"KX.......x.x..... X......xx.......", "C....X.......X...", "Hx...x...x...x..x x...x...x..xx...", "R..x...x...x...x. ..x...x...x....."}},
         {"VINYL DUST", {"KX.....x..x.....x X..x...x..x.....", "S....X..g....X... ....X.......X.g.", "Hx.xg..x.x.x..gx. x.x...xgx.x...x.", "O....x........... ............x..."}},
     },
     {
         {
             {"HEAVY", "BOOM", -2, 1, "0--..0-...2-3-.. 0--..0-...4-2-..", NULL},
             {"WALKING", "PLUCK", -2, 1, "0--.2--4--..5--. 7---5-.4--..2-.. 3--.5--7--..5--. 4--.3--2--.1--..", NULL},
             {"LAID BACK", "PLUCK", -2, 1, "0-...0..3-..2-.. 0-...0..4-..6-..", NULL},
             {"BACK POCKET", "BOOM", -2, 1, "0--...0..4--...2 3--5...3..4-..6.", NULL},
         },
         {
             {"LO-FI", "E.PIANO", 0, 4, "0-------..2----- 3-------..4-----", NULL},
             {"JAZZ", "E.PIANO", 0, 4, "0-----0-....0-.. 5-----5-....5-.. 1-----1-....1-.. 4-------4---....", NULL},
             {"SAMPLE FLIP", "E.PIANO", 0, 4, "0-----..0..3---- 2-----..2..4----", NULL},
             {"NEEDLE DROP", "E.PIANO", 0, 4, "0---..0..0-..... 3---...3..4---..", NULL},
         },
         {
             {"MELLOW PLUCK", "PLUCK", 0, 1, "0..2..4..2..0... 5..4..2...1.0...", NULL},
             {"VINYL STRINGS", "STRINGS", 0, 3, "0-------3------- 5-------4-------", NULL},
             {"WEST LEAD", "FOLD", 0, 1, "7---9-7-6---4--- 7---9-b-a---7---", NULL},
             {"LOW LIGHT", "WAVY", 0, 1, "....7--.4.....2. ...5..7..5.4----", NULL},
         },
     }},
    {"TRAP+DRILL", 140, 0, K808,
     {
         {"TRAP", {"KX.....x...x..... X..x......x...x.", "S........X....... ........X.......", "Hx.x.x.x.x.x.xt+g x.x.xxx.x.x.x.xx", "O................ ..............x."}},
         {"DRILL", {"KX.....x....x.... X..x......x.....", "C........X....... ........X.....X.", "Hx..x..x.x..x..x. x..x..x.x..xt+t+", "R...x............ .....x.........."}},
         {"SPARSE", {"KX.........x..... X.....x.........", "C........X.......", "Hx.x.x.x.x.x.x.x. x.x.xxxxx.x.x.xx", "O......x......... ..............x."}},
         {"ICE ROLL", {"KX......x...x.... X....x....x.x...", "C........X....... ........X.......", "Hx.xxx.x.x.t+x.x. x.x.xxt+x.x.t+t+", "O......x......... ....x...........", "R...g..........x. ...........g...."}},
     },
     {
         {
             {"808", "BOOM", -2, 1, "0-----0-..0----- 5-----5-..4---7-", "A.........s..... A.........s....."},
             {"808 GLIDE", "BOOM", -2, 1, "0-----3---0---7- 0-----5---4---1-", "s.....s...s..... s.....s...s....."},
             {"LOW RUMBLE", "BOOM", -2, 1, "0---------0-0--- 6---------4-4---", NULL},
             {"DROP STEP", "BOOM", -2, 1, "0------7-..0--4- 5----0--..4-7-1-", "...........s.... ..........s.s..."},
         },
         {
             {"DARK KEYS", "E.PIANO", 0, 1, "0.4.7.4.8.4.7.4. 0.4.7.4.a.4.8.7.", NULL},
             {"DRAMA", "E.PIANO", 0, 3, "0-----------0--- 5-----------5--- 2-----------2--- 4-----------4---", "A............... A............... A............... A..............."},
             {"MUSIC BOX", "MALLET", 0, 1, "7...9...7.4.2... 7...9...a.9.7...", NULL},
             {"FROST", "MALLET", 0, 1, "7...4..7......4. 5....7....4.7.8.", NULL},
         },
         {
             {"BELL LOOP", "BELL", 0, 1, "0...7...8.7.4... 0...7...a.8.7...", NULL},
             {"CHOIR", "VOX", 0, 3, "0-------4------- 5-------3-------", NULL},
             {"PLUCK HOOK", "PLUCK", 0, 1, "0..0..3..2..0... 0..0..7..4..2...", NULL},
             {"NIGHT CHOIR", "VOX", 0, 3, "0-----.....0---- 5-------..4-----", NULL},
         },
     }},
    {"DISCO+FUNK", 114, 0, KLINN,
     {
         {"DISCO", {"KX...x...x...x...", "S....x.......x...", "Hxx..xx..xx..xx..", "O..x...x...x...x."}},
         {"FUNK", {"KX.x....x..x..... X.x....x..x...x.", "S....X..g.g..X..x ....X..g.g..X...", "Hxgxgxgxgxgxgxgxg xgxgxgxgxgxgxg..", "O................ ..............x."}},
         {"TIGHT POCKET", {"KX..x..x...x..x.. X..x..x..x....x.", "S....X..g.g..X... ....X..g.g..X..x", "Hx.xxx.xxx.xxx.xx", "R..x.....x.....x."}},
         {"MIRROR BALL", {"KX...x...x...x...", "S....X..g....X... ....X.......X..g", "Hxg.xxg.xxg.xxg.x", "O..x...x...x...x.", "Tx............... .............xx."}},
     },
     {
         {
             {"OCTAVES", "PLUCK", -2, 1, "0.7.0.7.0.7.0.7. 5.c.5.c.5.c.5.c. 3.a.3.a.3.a.3.a. 4.b.4.b.4.b.4.b.", NULL},
             {"FUNKY", "SQUELCH", -2, 1, "0..0..7.6.4..60. 0..0..7...2.3.4.", "A.....A......... A.....A........."},
             {"SLAP", "SQUELCH", -2, 1, "0.07..0.0..7.6.. 0.07..0.3..4.6..", "A..A.........A.. A..A............"},
             {"STRUT", "PLUCK", -2, 1, "0.7..04.7..0.24. 3.a..35.a..34.6.", NULL},
         },
         {
             {"DISCO KEYS", "E.PIANO", 0, 3, "..0..0....0..0.. ..3..3....4..4..", NULL},
             {"SOUL STABS", "ORGAN", 0, 3, "0..0......3..4.. 0..0......1..4..", "A.........A..... A.........A....."},
             {"GOSPEL", "ORGAN", 0, 3, "0---3-0-....4--- 0---3---4---0---", NULL},
             {"SILK CUT", "E.PIANO", 0, 4, "..0..0.....0.... ..3..3........4.", NULL},
         },
         {
             {"STRING RISE", "STRINGS", 0, 3, "0-------1------- 2-------4-------", NULL},
             {"HORN SECTION", "SUPERSAW", 0, 3, "0.0..0....0..... 3.3..3....4.....", "A.A..A....A..... A.A..A....A....."},
             {"CLAV RIFF", "PLUCK", 0, 1, "0.02.04..0.2.0.. 0.02.07..4.2.0..", NULL},
             {"BRASS ANSWER", "SUPERSAW", 0, 3, "0-....0.0-...... 3-....3.3-..4.4.", NULL},
         },
     }},
    {"REGGAE+LATIN", 94, 0, KLINN,
     {
         {"ONE DROP", {"K........X.......", "R........x.......", "Hx.x.x.x.x.x.x.x.", "O................ ..............x.", "T................ ............x..."}},
         {"REGGAETON", {"KX...x...x...x...", "S...X..X....X..X.", "Hx.x.x.x.x.x.x.x."}},
         {"BOSSA", {"KX..xx..xx..xx..x x..xx..xx..xx..x", "Rx..x..x...x..x.. ..x..x..x..x..x.", "Hx.x.x.x.x.x.x.x. x.x.x.x.x.x.x.x."}},
         {"ROCKERS", {"KX.......x....... X.....x.x.......", "R........X....... ........X.......", "H..xg..x...xg..x. ..x...xg..x...x.", "O......x......... ..............x.", "T................ ............xx.."}},
     },
     {
         {
             {"DUB", "BOOM", -2, 1, "0-..0-..4-2-.... ....0-2-4-..2-..", NULL},
             {"STEPPER", "BOOM", -2, 1, "0-0-..2-4-..2-.. 0-0-..4-3-..1-..", NULL},
             {"TUMBAO", "PLUCK", -2, 1, "0.....4---7-..0- ......4---7-..3-", NULL},
             {"DUB RETURN", "BOOM", -2, 1, "0---..4-7--...4. ..3-..5-7---5-..", NULL},
         },
         {
             {"REGGAE SKANK", "ORGAN", 0, 3, "..0...0...0...0. ..3...3...4...4.", NULL},
             {"BUBBLE", "ORGAN", 0, 3, ".00..00..00..00. .33..33..44..44.", NULL},
             {"MONTUNO", "E.PIANO", 0, 1, "0.47.2.47.0.47.4 1.58.3.58.4.6b.8", NULL},
             {"UPSTROKE", "ORGAN", 0, 3, "..0...0...0...00 ..3...3...3...3.", NULL},
         },
         {
             {"DUB LEAD", "WAVY", 0, 1, "0-2-4---2-0-.... 0-2-4---6-4-....", NULL},
             {"STEEL PAN", "MALLET", 0, 1, "0.2.4.4.7.4.2.0. 3.5.7.7.5.4.2.1.", NULL},
             {"SUNNY PLUCK", "PLUCK", 0, 1, "0..4..7.4..2..4. 3..5..a.4..6..b.", NULL},
             {"ISLAND ECHO", "MALLET", 0, 1, "....7--.4-..2... ....5--.3-..0...", NULL},
         },
     }},
    {"SYNTHWAVE", 104, 0, KTOKYO,
     {
         {"RETRO", {"KX...x...X...x...", "S....X.......X...", "Hx.x.x.x.x.x.x.x.", "T................ ............xxxx"}},
         {"ELECTRO", {"KX.....x...x..... X.....x...x..x..", "C....X.......X... ....X.......X...", "Hx.xxx.xxx.xxx.xx x.xxx.xxx.xxx.xx", "T................ .............x.x"}},
         {"NIGHT RIDE", {"KX.....x.x....... X.....x.x.....x.", "S....X.......X...", "Hxxxxxxxxxxxxxxxx", "O..............x.", "ZX............... ................"}},
         {"AFTER DARK", {"KX...x...X...x... X...x...X..xx...", "S....X.......X...", "Hx.x.x.x.x.x.x.x.", "O..x.......x..... ..x.......x.....", "T................ .............xxx"}},
     },
     {
         {
             {"SYNTHWAVE", "REESE", -2, 1, "0.0.0.0.0.0.0.0. 5.5.5.5.5.5.5.5. 3.3.3.3.3.3.3.3. 4.4.4.4.4.4.4.6.", "A...A...A...A... A...A...A...A... A...A...A...A... A...A...A...A..."},
             {"ENGINE", "REESE", -2, 1, "000000000000000- 555555554444444-", "A...A...A...A... A...A...A...A..."},
             {"ARCADE", "CHIP", -2, 1, "0.7.0.7.0.7.0.7. 3.a.3.a.4.b.4.b.", NULL},
             {"TAIL LIGHTS", "REESE", -2, 1, "0.070.070.070.47 5.5c5.5c4.4b4.6b", NULL},
         },
         {
             {"POP", "E.PIANO", 0, 3, "0-----0-----0--- 5-----5-----5--- 3-----3-----3--- 4-----4-----4---", NULL},
             {"NEON CHORDS", "STRINGS", 0, 3, "0---..0---..0--- 5---..5---..4---", NULL},
             {"BROKEN CHORDS", "E.PIANO", -1, 1, "0.4.7.9.b.9.7.4. 5.9.c.e.g.e.c.9. 3.7.a.c.e.c.a.7. 4.8.b.d.f.d.b.8.", NULL},
             {"SUNSET", "STRINGS", 0, 3, "0-----------0--- 5-------4-------", NULL},
         },
         {
             {"NIGHT DRIVE", "PLUCK", 0, 1, "0.4.7.4.2.4.7.9. 5.7.9.7.5.7.9.c. 3.5.7.5.3.5.7.a. 4.6.8.6.4.6.8.b.", NULL},
             {"CHIP RUN", "CHIP", 0, 1, "0.4.7.4.9.7.4.2. 0.4.7.4.b.9.7.4.", NULL},
             {"LEAD HOOK", "FOLD", 0, 1, "7--.7.6-4---..2. 4--.4.3-2---....", "A.......A....... A.......A......."},
             {"OVERPASS", "WAVY", 0, 1, "7---9.b-..9.7--- c---9.7-8---6-4-", NULL},
         },
     }},
    {"CHILL", 80, 25, KMR12,
     {
         {"SLOW BEAT", {"KX......x..x..... X......x.x......", "S....x.......x... ....x.......x..x", "Hx.x.x.x.x.x.x.x. x.x.x.x.x.xxx.x."}},
         {"HALF AWAKE", {"KX.......x.....x. X.......x.......", "R....x.......x... ....x.......x...", "H..x...x...x...x. ..x...x...x.x.x."}},
         {"HEARTBEAT", {"Kx..x............ x..x......x.....", "R........x.......", "O................ ............x..."}},
         {"SLOW TIDE", {"KX.........x..... X......x........", "R....x.......x... ....x.......x...", "H..x...g...x...g. ..x...g...x..g..", "T................ ...............g"}},
     },
     {
         {
             {"LONG NOTES", "BOOM", -2, 1, "0--------------- 5--------------- 3--------------- 4---------------", NULL},
             {"SLEEPY", "PLUCK", -2, 1, "0-----4-7-----.. 3-----7-4-----..", NULL},
             {"DRIFT", "BOOM", -2, 1, "0-------..0-2--- 3-------..4-6---", NULL},
             {"EASY NOW", "BOOM", -2, 1, "0------...2-.... 3------4--......", NULL},
         },
         {
             {"BALLAD", "E.PIANO", 0, 3, "0-------0------- 5-------5------- 3-------3------- 4-------4---4---", NULL},
             {"LULLABY", "MALLET", 0, 1, "0...2...4...2... 5...4...2-1-.... 3...1...6...1... 2...1...0-------", NULL},
             {"RAIN", "E.PIANO", 0, 4, "0-------4------- 2-------5-------", NULL},
             {"SOFT FOCUS", "E.PIANO", 0, 4, "0---------2---.. 3------4------..", NULL},
         },
         {
             {"WARM PAD", "STRINGS", 0, 3, "0--------------- 5--------------- 3--------------- 4---------------", NULL},
             {"ARP WAVE", "BELL", 0, 1, "0.2.4.7.9.7.4.2.", NULL},
             {"CALL + ANSWER", "PLUCK", 0, 1, "0.2.4---....7.5. 4---2---0---....", NULL},
             {"FIREFLY", "BELL", 0, 1, "..7---..4.....2. ..5---....4---..", NULL},
         },
     }},
};

static int kind_of(int i) { return i / GROOVES_PER_KIND; }
static const Line *line(int genre, int i) { return &kGenre[genre].line[kind_of(i) - 1][i % GROOVES_PER_KIND]; }

const char *groove_genre_name(int genre) { return kGenre[genre].name; }
int groove_bpm(int genre) { return kGenre[genre].bpm; }
float groove_swing(int genre) { return kGenre[genre].swing / 100.0f * SEQ_SWING_MAX; }
int groove_kit(int genre) { return kGenre[genre].kit; }
GrooveKind groove_kind(int i) { return (GrooveKind)kind_of(i); }
const char *groove_kind_name(int kind) {
    static const char *const kNames[GROOVE_KINDS] = {"DRUMS", "BASS", "KEYS", "SYNTH"};
    return kNames[kind];
}
const char *groove_name(int genre, int i) {
    return kind_of(i) == GROOVE_DRUMS ? kGenre[genre].drums[i].name : line(genre, i)->name;
}
const char *groove_sound(int genre, int i) { return kind_of(i) == GROOVE_DRUMS ? NULL : line(genre, i)->sound; }

// The pitch of a step counted seven to the octave. The scales with fewer
// notes take it from the major or minor scale they're cut from, moved to
// the nearest note they have.
static int pitch_of(int degree) {
    static const uint8_t kMajor[7] = {0, 2, 4, 5, 7, 9, 11}, kMinor[7] = {0, 2, 3, 5, 7, 8, 10};
    const int root = MUSIC_ROOT + music_root();
    if (music_degree(root + 12) == 7) return music_degree_note(degree);
    const int oct = degree >= 0 ? degree / 7 : -((6 - degree) / 7), d = degree - oct * 7;
    const int want = root + oct * 12 + (music_in_scale(root + 3) ? kMinor : kMajor)[d];
    for (int off = 0; off < 6; off++) {
        if (music_in_scale(want - off)) return want - off;
        if (music_in_scale(want + off)) return want + off;
    }
    return want;
}

static void add(SeqPattern *p, int step, int pitch, int vel, int flags) {
    for (int i = p->count - 1; i >= 0 && p->notes[i].step == step; i--)
        if (p->notes[i].pitch == pitch) return;  // (two of a chord's notes moved to the same one)
    if (p->count < SEQ_NOTES)
        p->notes[p->count++] = (SeqRollNote){(uint8_t)step, (uint8_t)pitch, 1, (uint8_t)vel, 0, (uint8_t)flags};
}

void groove_make(int genre, int i, SeqPattern *out) {
    memset(out, 0, sizeof(*out));
    int len = 0;
    if (kind_of(i) == GROOVE_DRUMS) {
        const Drums *d = &kGenre[genre].drums[i];
        for (int pass = 0; pass < 2; pass++)  // how long it is, then the hits
            for (int l = 0; l < 6 && d->lane[l]; l++) {
                const int lane = (int)(strchr(kLanes, d->lane[l][0]) - kLanes);
                char hits[SEQ_STEPS_MAX];
                int n = 0;
                for (const char *c = d->lane[l] + 1; *c && n < SEQ_STEPS_MAX; c++)
                    if (*c != ' ') hits[n++] = *c;
                if (!pass) {
                    if (n > len) len = n;
                    continue;
                }
                for (int s = 0; s < len; s++) {
                    if (hits[s % n] != '.') out->drums[s] |= (uint8_t)(1u << lane);
                    // Three hits over 32 substeps, rounded to 0, 11, 21.
                    if (hits[s % n] == 't') out->again[s] |= 11u << (4 * lane);
                    if (hits[s % n] == '+') out->late[s] |= 5u << (4 * lane);
                    if (hits[s % n] == 'g') out->ghost[s] |= 1u << lane;
                    if (hits[s % n] == 'X') out->accents |= 1ull << s;
                }
            }
        // Let the open hat ring until the next closed stroke.
        for (int s = 0; s < len; s++)
            if (out->drums[s] & (1u << 3)) {
                out->drums[s] &= ~(1u << 2);
                out->ghost[s] &= ~(1u << 2);
                out->late[s] &= ~(15u << 8);
                out->again[s] &= ~(15u << 8);
            }
        out->len = (uint8_t)len;
        return;
    }
    const Line *g = line(genre, i);
    // Leave space for the beat under sustained vocal chords and bright
    // bell attacks. Scale only these presets, never the player's patch.
    const float gain = g->voices > 1 && !strcmp(g->sound, "VOX") ? 0.58f :
                       !strcmp(g->sound, "BELL") ? 0.75f : 1.0f;
    const char *m = g->marks;
    for (const char *c = g->notes; *c; c++) {
        const char mark = m ? *m++ : '.';  // (spaced like the notes)
        if (*c == ' ') continue;
        const int s = len++;
        if (*c == '.') continue;
        if (*c == '-') {
            for (int k = out->count - 1, from = k < 0 ? 0 : out->notes[k].step; k >= 0 && out->notes[k].step == from; k--)
                out->notes[k].len = (uint8_t)(s - from + 1);
            continue;
        }
        const int degree = *c <= '9' ? *c - '0' : *c - 'a' + 10;
        const int vel = (int)((mark == 'A' ? SEQ_VEL_SYNTH_ACCENT : s % 4 == 0 ? SEQ_VEL_SYNTH + 0.06f : SEQ_VEL_SYNTH) * gain * 255);
        for (int v = 0; v < g->voices; v++) {
            int pitch = pitch_of(degree + v * 2) + g->base * 12;
            if (g->voices > 1) {  // the inversion that sits between G and F#
                while (pitch > MUSIC_ROOT + 6) pitch -= 12;
                while (pitch < MUSIC_ROOT - 5) pitch += 12;
            }
            add(out, s, pitch, vel, mark == 's' ? SEQ_NOTE_SLIDE : 0);
        }
    }
    out->len = (uint8_t)len;
}
