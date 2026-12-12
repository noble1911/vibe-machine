// grooves.c -- see grooves.h. All written for Vibe Machine.

#include "grooves.h"

#include <stddef.h>
#include <string.h>

// Drums: a string per lane, its first letter the lane (Kick Snare Hat Open
// Clap Rim Tom, Z the crash), then a character a step: x a hit, X an
// accented one (the whole step's). Bars may be spaced out.
typedef struct {
    const char *name;
    const char *lane[6];
} Drums;
static const char kLanes[SEQ_LANES + 1] = "KSHOCRTZ";

static const Drums kDrums[GROOVES_PER_KIND] = {
    {"HOUSE", {"KX...x...x...x...", "C....x.......x...", "O..x...x...x...x.", "Hx..xx..xx..xx..x"}},
    {"TECHNO", {"KX...X...X...X...", "Hxxxxxxxxxxxxxxxx", "O..x...x...x...x.", "R...x..x....x..x.", "C............x..."}},
    {"DISCO", {"KX...x...x...x...", "S....x.......x...", "Hxx..xx..xx..xx..", "O..x...x...x...x."}},
    {"BOOM BAP", {"KX......x..x..... X.x....x..x.....", "S....X.......X... ....X.......X..x", "Hx.x.x.x.x.x.x.x. x.x.x.x.x.x.x...", "O................ ..............x."}},
    {"TRAP", {"KX.....x...x..... X..x......x...x.", "S........X....... ........X.......", "Hx.x.x.x.x.x.xxxx x.x.xxx.x.x.x.xx", "O................ ..............x."}},
    {"BREAKS", {"KX..x......x..x.. X..x...x..x.....", "S....X..x....X..x ....X..x.x..X.x.", "Hx.x.x.x.x.x.x.x. x.x.x.x.x.x.x..."}},
    {"DRUM+BASS", {"KX.........x..... X.........x..x..", "S....X.......X... ....X..x....X..x", "Hx.x.x.xxx.x.x.x. x.x.x.x.x.xxx.x."}},
    {"ELECTRO", {"KX.....x...x..... X.....x...x..x..", "C....X.......X... ....X.......X...", "Hx.xxx.xxx.xxx.xx x.xxx.xxx.xxx.xx", "T................ .............x.x"}},
    {"REGGAETON", {"KX...x...x...x...", "S...X..X....X..X.", "Hx.x.x.x.x.x.x.x."}},
    {"FUNK", {"KX.x....x..x..... X.x....x..x...x.", "S....X..x.x..X..x ....X..x.x..X...", "Hxxxxxxxxxxxxxxxx xxxxxxxxxxxxxx..", "O................ ..............x."}},
    {"2-STEP", {"KX.........x..... X......x..x.....", "S....X.......X... ....X.......X...", "H..x..xx...x..xx. ..x..xx...x..x.x", "R.......x........ ...x.........x.."}},
    {"BOSSA", {"KX..xx..xx..xx..x x..xx..xx..xx..x", "Rx..x..x...x..x.. ..x..x..x..x..x.", "Hx.x.x.x.x.x.x.x. x.x.x.x.x.x.x.x."}},
};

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

static const Line kBass[GROOVES_PER_KIND] = {
    {"OFFBEAT", "REESE", -2, 1, "..0...0...0...0.", NULL},
    {"ROLLING", "REESE", -2, 1, ".000.000.000.000 .000.000.000.047", NULL},
    {"ACID", "SQUELCH", -2, 1, "0.070.30.7.0270. 0.070.30.a.7540.", "A..s....A..s.s.. A..s....A..sss.."},
    {"OCTAVES", "BOOM", -2, 1, "0.7.0.7.0.7.0.7. 5.c.5.c.5.c.5.c. 3.a.3.a.3.a.3.a. 4.b.4.b.4.b.4.b.", NULL},
    {"FUNKY", "SQUELCH", -2, 1, "0..0..7.6.4..60. 0..0..7...2.3.4.", "A.....A......... A.....A........."},
    {"DEEP SUB", "BOOM", -2, 1, "0-----------..0- 3-------4-------", NULL},
    {"WALKING", "PLUCK", -2, 1, "0---2---4---5--- 7---5---4---2--- 3---5---7---5--- 4---3---2---1---", NULL},
    {"DUB", "BOOM", -2, 1, "0-..0-..4-2-.... ....0-2-4-..2-..", NULL},
    {"HIP HOP", "BOOM", -2, 1, "0--..0-...2-3-.. 0--..0-...4-2-..", NULL},
    {"808", "BOOM", -2, 1, "0-----0-..0----- 5-----5-..4-----", "A.........s..... A.........s....."},
    {"SYNTHWAVE", "SQUELCH", -2, 1, "0.0.0.0.0.0.0.0. 5.5.5.5.5.5.5.5. 3.3.3.3.3.3.3.3. 4.4.4.4.4.4.4.6.", "A...A...A...A... A...A...A...A... A...A...A...A... A...A...A...A..."},
    {"JUNGLE", "REESE", -2, 1, "0-----..0-3-2-.. 0-----..6---4---", NULL},
};

static const Line kKeys[GROOVES_PER_KIND] = {
    {"HOUSE PIANO", "E.PIANO", 0, 3, "0..0..0...0..0.. 5..5..5...4..4..", "A..A..A...A..A.. A..A..A...A..A.."},
    {"BALLAD", "E.PIANO", 0, 3, "0-------0------- 4-------4------- 5-------5------- 3-------3---4---", NULL},
    {"POP", "E.PIANO", 0, 3, "0-----0-----0--- 5-----5-----5--- 3-----3-----3--- 4-----4-----4---", NULL},
    {"JAZZ", "E.PIANO", 0, 4, "1-----1-....1-.. 4-----4-....4-.. 0-----0-....0-.. 5-------5---....", NULL},
    {"LO-FI", "E.PIANO", 0, 4, "3-------..2----- 1-------..0-----", NULL},
    {"GOSPEL", "ORGAN", 0, 3, "0---3-0-....4-3- 0---3---4---0---", NULL},
    {"REGGAE SKANK", "ORGAN", 0, 3, "..0...0...0...0. ..3...3...4...4.", NULL},
    {"SOUL STABS", "ORGAN", 0, 4, "0..0......3..4.. 0..0......1..4..", "A.........A..... A.........A....."},
    {"BROKEN CHORDS", "E.PIANO", -1, 1, "0.4.7.9.b.9.7.4. 5.9.c.e.g.e.c.9. 3.7.a.c.e.c.a.7. 4.8.b.d.f.d.b.8.", NULL},
    {"LULLABY", "MALLET", 0, 1, "4...2...0...2... 4...4...5-4-.... 3...1...6...1... 2...1...0-------", NULL},
    {"DISCO KEYS", "E.PIANO", 0, 4, "..0..0....0..0.. ..3..3....4..4..", NULL},
    {"DRAMA", "E.PIANO", 0, 3, "5-----------5--- 3-----------3--- 0-----------0--- 4-----------4---", "A............... A............... A............... A..............."},
};

static const Line kSynth[GROOVES_PER_KIND] = {
    {"ARP UP", "PLUCK", 0, 1, "0247024702470247", "A...A...A...A..."},
    {"ARP WAVE", "BELL", 0, 1, "0.2.4.7.9.7.4.2.", NULL},
    {"TRANCE STABS", "SUPERSAW", 0, 3, "0..0..0..0..0.0. 5..5..5..4..4.4.", NULL},
    {"WARM PAD", "STRINGS", 0, 3, "0--------------- 5--------------- 3--------------- 4---------------", NULL},
    {"CHIP RUN", "CHIP", 0, 1, "0.4.7.4.9.7.4.2. 0.4.7.4.b.9.7.4.", NULL},
    {"NIGHT DRIVE", "PLUCK", 0, 1, "0.4.7.4.2.4.7.9. 5.7.9.7.5.7.9.c. 3.5.7.5.3.5.7.a. 4.6.8.6.4.6.8.b.", NULL},
    {"RAVE STABS", "SUPERSAW", 0, 3, "0..0..0.....0... 6..6..0.....3...", "A..A..A.....A... A..A..A.....A..."},
    {"LEAD HOOK", "FOLD", 0, 1, "7--.7.6-4---..2. 4--.4.3-2---....", "A.......A....... A.......A......."},
    {"GLASS BELLS", "BELL", 0, 1, "9.....7.....4... 8.....6.....4...", NULL},
    {"CALL + ANSWER", "FOLD", 0, 1, "0.2.4---....7.5. 4---2---0---....", NULL},
    {"MELLOW PLUCK", "PLUCK", 0, 1, "4..2..0..2..4... 5..4..2...1.0...", NULL},
    {"CHOIR", "VOX", 0, 3, "0-------4------- 5-------3-------", NULL},
};

static const Line *line(int kind, int i) {
    return (kind == GROOVE_BASS ? kBass : kind == GROOVE_KEYS ? kKeys : kSynth) + i;
}

const char *groove_kind_name(int kind) {
    static const char *const kNames[GROOVE_KINDS] = {"DRUMS", "BASS", "KEYS", "SYNTH"};
    return kNames[kind];
}
const char *groove_name(int kind, int i) { return kind == GROOVE_DRUMS ? kDrums[i].name : line(kind, i)->name; }
const char *groove_sound(int kind, int i) { return kind == GROOVE_DRUMS ? NULL : line(kind, i)->sound; }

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

void groove_make(int kind, int i, SeqPattern *out) {
    memset(out, 0, sizeof(*out));
    int len = 0;
    if (kind == GROOVE_DRUMS) {
        for (int l = 0; l < 6 && kDrums[i].lane[l]; l++) {
            const char *c = kDrums[i].lane[l];
            const int lane = (int)(strchr(kLanes, *c) - kLanes);
            int s = 0;
            while (*++c) {
                if (*c == ' ') continue;
                if (*c != '.') out->drums[s] |= (uint8_t)(1u << lane);
                if (*c == 'X') out->accents |= 1ull << s;
                s++;
            }
            if (s > len) len = s;
        }
        out->len = (uint8_t)len;
        return;
    }
    const Line *g = line(kind, i);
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
        const int vel = (int)((mark == 'A' ? SEQ_VEL_SYNTH_ACCENT : s % 4 == 0 ? SEQ_VEL_SYNTH + 0.06f : SEQ_VEL_SYNTH) * 255);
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
