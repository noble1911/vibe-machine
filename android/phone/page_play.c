// page_play.c -- pads: as many as fit, in the song's key, each finger its
// own note. Also the one-row strip of them other pages borrow.

#define FILE_ID 2
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "motif.h"
#include "phone.h"
#include "shapes.h"
#include "ui.h"

#define GAP 6.0f
#define NO_PAD (-1000)

// ------------------------------------------------------ what's sounding

// Pitches the sequencer has just played on this part light their pads too.
static uint8_t s_flash[128];
static void follow(void) {
    static uint32_t fired;
    static unsigned seen;
    if (seen == g_tick) return;
    seen = g_tick;
    for (int i = 0; i < 128; i++)
        if (s_flash[i]) s_flash[i]--;
    if (!g_app.seq.playing || g_app.seq.fired == fired) return;
    fired = g_app.seq.fired;
    if ((g_app.seq.muted >> g_app.part) & 1u) return;
    int p[8];
    const int n = seq_notes_at(&g_app.pattern, g_app.part, g_app.seq.step, p, 8);
    for (int i = 0; i < n && i < 8; i++) s_flash[p[i] & 127] = 8;
}
static bool sounding(int pitch) {
    return pitch >= 0 && pitch < 128 && (s_flash[pitch] || ((g_app.live_pitch[pitch >> 3] >> (pitch & 7)) & 1u));
}

// ------------------------------------------------------------- the pads

static int s_pad[FINGERS];  // the pad each finger is on (a degree, or a drum lane)

static int scale_len(void) { return music_degree(MUSIC_ROOT + music_root() + 12); }

static void play(int finger, int degree) {
    int notes[MUSIC_MAX_NOTES], n = 1;
    if (g_phone.chords) {
        music_chord_notes(degree, notes);
        n = 3;
    } else {
        notes[0] = music_degree_note(degree);
    }
    for (int i = 0; i < n; i++) {  // off the end of the keyboard: nothing there
        if (notes[i] < 12 || notes[i] > 120) {
            source_release(SOURCE_FINGER(finger));
            return;
        }
    }
    const int key = music_key_of_pitch(notes[0]);
    source_play(SOURCE_FINGER(finger), key < 0 ? 0 : key, n == 3 ? PLAY_CHORD : PLAY_NOTE, notes, n);
}

static R pad_cell(R r, int cols, int rows, int c, int up) {
    const float w = r.w / cols, h = r.h / rows;
    return rect(r.x + c * w, r.y + (rows - 1 - up) * h, w, h);
}

// Each pad's shape (none of them round, or you couldn't see it turn): it turns slowly, spins while its note sounds, and winds
// down again after.
#define SHAPES 64
static struct {
    float angle, speed;
} s_shape[SHAPES];
static void pad_shape(int n, uint8_t kind, float cx, float cy, float size, uint32_t face, uint32_t lit_rgb, bool on) {
    const Theme *t = ui_theme();
    n &= SHAPES - 1;
    const float idle = n & 1 ? -0.012f : 0.012f;
    if (on) s_shape[n].speed = 0.16f;
    else s_shape[n].speed += (idle - s_shape[n].speed) * 0.04f;
    s_shape[n].angle += s_shape[n].speed;
    Motif m = {.x = cx, .y = cy, .angle = n * 0.7f + s_shape[n].angle, .size = size, .kind = kind, .seed = (uint32_t)n * 977u};
    m.rgb = on ? lit_rgb : rgb_lerp(face, ink_on(t, face), 0.4f);  // (opaque: its pieces overlap)
    motif_draw(&m, 0, on ? 1.2f : 1.0f + 0.06f * ui_bump(), 0xFF, t->ink, on ? 3 : 0);
}

// Degrees `first`... from the bottom left, along each row and then up.
static void note_pads(int id, R r, int cols, int rows, int first) {
    static const uint8_t kMotif[7] = {MO_TRI, MO_CROSS, MO_BOLT, MO_SQUIGGLE, MO_TRI_STRIPED, MO_TRI_OUTLINE, MO_ZIGZAG};
    const Theme *t = ui_theme();
    follow();
    Finger *f;
    while ((f = claim(id, r))) s_pad[f - g_fingers] = NO_PAD;
    bool down[64] = {false};
    for (int i = 0; i < FINGERS; i++) {
        f = &g_fingers[i];
        if (!f->on || f->owner != id) continue;
        if (f->up) {
            source_release(SOURCE_FINGER(i));
            continue;
        }
        // Sliding plays what it slides onto. (Off the pads' edge, the nearest
        // one holds: a thumb drifts.)
        int c = (int)((f->x - r.x) / (r.w / cols)), up = rows - 1 - (int)floorf((f->y - r.y) / (r.h / rows));
        c = c < 0 ? 0 : c >= cols ? cols - 1 : c;
        up = up < 0 ? 0 : up >= rows ? rows - 1 : up;
        const int n = up * cols + c;
        if (n < 64) down[n] = true;
        if (s_pad[i] == first + n) continue;
        s_pad[i] = first + n;
        play(i, first + n);
        const R cell = pad_cell(r, cols, rows, c, up);
        burst(cell.x + cell.w / 2, cell.y + cell.h / 2, g_phone.chords ? 6 : 4, 15);
    }
    const int oct = scale_len();
    for (int n = 0; n < cols * rows; n++) {
        const int degree = first + n, pitch = music_degree_note(degree), in = ((degree % oct) + oct) % oct;
        const R cell = pad_cell(r, cols, rows, n % cols, n / cols), p = {cell.x, cell.y, cell.w - 4, cell.h - 4};
        const bool on = (n < 64 && down[n]) || (!g_phone.chords && sounding(pitch));
        // A colour each, as on the 3DS's keys, the first one only for the key's
        // root. A pad that sounds turns into a white card.
        const uint32_t i = in == 0 ? 0 : 1 + (in - 1) % (THEME_PALETTE - 1), own = hue(i), face = on ? t->card : t->pal[i];
        card(p, face, on);
        const u32 ink = opaque(ink_on(t, face));
        const float d = on ? 2 : 0, cx = p.x + (p.w - 3) / 2 + d, cy = p.y + (p.h - 3) / 2 + d, s = fminf(p.w, p.h);
        if (p.h > 70 && p.w > 50) {
            pad_shape(n, kMotif[in % 7], cx, cy + s * 0.1f, s * 0.26f, face, own, on);
            text(p.x + 9 + d, p.y + 17 + d, 18, ink, LEFT, p.w - 14, g_phone.chords ? music_chord_label(degree) : music_note_name(pitch));
        } else {
            const bool room = p.h > 44;
            if (room) pad_shape(n, kMotif[in % 7], cx, p.y + p.h * 0.64f + d, s * 0.21f, face, own, on);
            text(cx, room ? p.y + 13 + d : cy, room ? 12 : 14, ink, CENTER, p.w - 8, g_phone.chords ? music_chord_label(degree) : music_note_name(pitch));
        }
    }
}

static const uint8_t kDrumMotif[DRUM_LANES] = {MO_TRI_OUTLINE, MO_TRI_STRIPED, MO_CROSS, MO_SQUIGGLE, MO_BOLT, MO_ZIGZAG, MO_TRI, MO_DOTS};
int drum_motif(int lane) { return kDrumMotif[lane]; }
void drum_shape(int lane, float x, float y, float size, uint32_t rgb) {
    const float hit = g_app.drum_flash[lane] > 0 ? 1 : 0;
    const Motif m = {.x = x, .y = y, .angle = (kDrumMotif[lane] == MO_TRI || kDrumMotif[lane] == MO_TRI_OUTLINE || kDrumMotif[lane] == MO_TRI_STRIPED ? -1.5708f : 0.2f) + hit * 0.5f,
                     .size = size, .kind = kDrumMotif[lane], .rgb = rgb, .seed = (uint32_t)lane * 977u};
    motif_draw(&m, 0, 1 + 0.25f * hit, 0xFF, ui_theme()->ink, 0);
}

static void drum_pads(int id, R r, int cols, int rows) {
    const Theme *t = ui_theme();
    Finger *f;
    while ((f = claim(id, r))) {
        const int i = (int)(f - g_fingers), c = (int)((f->x - r.x) / (r.w / cols)), up = rows - 1 - (int)((f->y - r.y) / (r.h / rows));
        const int lane = up * cols + c;
        int note[MUSIC_MAX_NOTES];
        if (lane < 0 || lane >= DRUM_LANES || !music_key_notes(lane, PLAY_DRUM, 0, note)) continue;
        source_play(SOURCE_FINGER(i), lane, PLAY_DRUM, note, 1);
        const R cell = pad_cell(r, cols, rows, c, up);
        burst(cell.x + cell.w / 2, cell.y + cell.h / 2, 7, 19);
    }
    for (int i = 0; i < FINGERS; i++)
        if (g_fingers[i].on && g_fingers[i].owner == id && g_fingers[i].up) source_release(SOURCE_FINGER(i));
    for (int lane = 0; lane < DRUM_LANES && lane < cols * rows; lane++) {
        const R cell = pad_cell(r, cols, rows, lane % cols, lane / cols), p = {cell.x, cell.y, cell.w - 4, cell.h - 4};
        const bool on = g_app.drum_flash[lane] > 0;
        const uint32_t i = (lane + lane / 2) % THEME_PALETTE, own = hue(i), face = on ? t->card : t->pal[i];
        card(p, face, on);
        const u32 ink = opaque(ink_on(t, face));
        const float d = on ? 2 : 0, cx = p.x + (p.w - 3) / 2 + d, cy = p.y + (p.h - 3) / 2 + d, s = fminf(p.w, p.h);
        if (p.h > 70) {
            pad_shape(lane, kDrumMotif[lane], cx, cy + s * 0.04f, s * 0.27f, face, own, on);
            text(p.x + 9 + d, p.y + 17 + d, 16, ink, LEFT, p.w - 14, drum_lane_name(lane));
            text(p.x + 9 + d, p.y + p.h - 16 + d, 11, ink, LEFT, p.w - 18, drum_lane_sample_name(&g_app.kit, lane));
        } else {
            const bool room = p.h > 44;
            if (room) pad_shape(lane, kDrumMotif[lane], cx, p.y + p.h * 0.64f + d, s * 0.21f, face, own, on);
            text(cx, room ? p.y + 13 + d : cy, room ? 11 : 13, ink, CENTER, p.w - 8, drum_lane_name(lane));
        }
    }
}

void pads_strip(R *page) {
    const R r = section_bottom(page, g_phone.wide ? 50 : 60, NULL);
    if (g_phone.track == SHOTS) shots_strip(r);
    else if (g_phone.track == DRUMS) drum_pads(ID(0), r, DRUM_LANES, 1);
    else note_pads(ID(0), r, r.w > 600 ? 15 : 8, 1, scale_len() * g_app.octave);
}

// -------------------------------------------------- KEY, SCALE and the ARP

static void key_sheet(R r) {
    const Theme *t = ui_theme();
    const u32 on_bg = opaque(t->on_bg);
    const float h = fminf(44, (r.h - 60) / 8);
    text(r.x + 2, r.y + 8, 12, on_bg, LEFT, 0, "KEY");
    cut_top(&r, 18, 0);
    R roots = cut_top(&r, h * 2 + 5, 8);
    for (int k = 0; k < 12; k++)
        if (button(ID(k), col(row(roots, 2, k / 6, 5), 6, k % 6, 5), hue(1), g_app.key_root == k, music_root_name(k)))
            change_key(k, g_app.key_scale);
    R scales = cut_top(&r, h * 4 + 15, 10);
    for (int k = 0; k < MUSIC_SCALES; k++)
        if (button(ID(k), col(row(scales, 4, k / 2, 5), 2, k % 2, 5), hue(3), g_app.key_scale == k, music_scale_name(k)))
            change_key(g_app.key_root, k);
    text(r.x + 2, r.y + 6, 12, on_bg, LEFT, r.w, "ARPEGGIATOR: PLAYS THE NOTES YOU HOLD, ONE BY ONE");
    cut_top(&r, 18, 0);
    static const char *const kMode[ARP_MODES] = {"UP", "DOWN", "UP-DOWN", "RANDOM"};
    static const char *const kRate[ARP_RATES] = {"1/8", "1/16", "1/32"};
    const R arp = cut_top(&r, h, 0);
    if (button(ID(0), col(arp, 4, 0, 5), hue(0), g_app.arp.on, g_app.arp.on ? "ON" : "OFF")) sound_row(SND_HIT_ARP_ON);
    if (button(ID(1), col(arp, 4, 1, 5), hue(2), ACT, kMode[g_app.arp.mode])) sound_row(SND_HIT_ARP_MODE);
    if (button(ID(2), col(arp, 4, 2, 5), hue(2), ACT, kRate[g_app.arp.rate])) sound_row(SND_HIT_ARP_RATE);
    if (button(ID(3), col(arp, 4, 3, 5), hue(2), ACT, g_app.arp.octaves == 2 ? "2 OCT" : "1 OCT")) sound_row(SND_HIT_ARP_OCT);
}

// -------------------------------------------------------------- the page

// < the sound's name >: steps through sounds (a bank's patches), and the
// name opens SOUND. The drums: the kit.
static void sound_stepper(R r) {
    const Theme *t = ui_theme();
    const bool drums = g_phone.track == DRUMS, bank = sound_get(g_app.sound)->kind == SOUND_BANK;
    const uint32_t face = track_rgb(g_phone.track);
    int d = 0;
    if (icon_button(ID(0), cut_left(&r, 44, 2), face, ACT, IC_LEFT)) d = -1;
    if (icon_button(ID(1), cut_right(&r, 44, 2), face, ACT, IC_RIGHT)) d = 1;
    if (button(ID(2), r, t->card, ACT, drums ? drum_kit_name(g_app.kit.kit) : sound_name())) go_tab(TAB_SOUND);
    if (!d) return;
    if (drums) kit_change(d);
    else if (bank) change_patch(g_app.patch + d);
    else if (g_app.sound == sound_crew_index()) synth_step(d);
    else select_sound(g_app.sound + d);
}

static void octave_stepper(R r) {
    const Theme *t = ui_theme();
    if (icon_button_now(ID(0), cut_left(&r, 40, 2), hue(3), ACT, IC_MINUS) && g_app.octave > MUSIC_OCTAVE_MIN) g_app.octave--;
    if (icon_button_now(ID(1), cut_right(&r, 40, 2), hue(3), ACT, IC_PLUS) && g_app.octave < MUSIC_OCTAVE_MAX) g_app.octave++;
    card(r, t->card, false);
    const u32 ink = opaque(ink_on(t, t->card));
    textf(r.x + r.w / 2 - 1.5f, r.y + r.h * 0.36f, 14, ink, CENTER, r.w - 6, "%+d", g_app.octave);
    text(r.x + r.w / 2 - 1.5f, r.y + r.h * 0.7f, 8.5f, ink, CENTER, r.w - 6, "OCTAVE");
}

void page_play(R r) {
    const Theme *t = ui_theme();
    const bool drums = g_phone.track == DRUMS;
    track_row(&r);
    if (g_phone.track == SHOTS) {
        shots_pads(r);
        return;
    }
    char key[24];
    key_name(key, sizeof(key));
    if (g_phone.wide) {
        R c = section(&r, 40, NULL);
        if (drums) {
            sound_stepper(c);
        } else {
            sound_stepper(cut_left(&c, c.w * 0.4f, 14));
            octave_stepper(cut_left(&c, 138, GAP));
            if (button(ID(0), col(c, 2, 0, GAP), hue(0), g_phone.chords, "CHORDS")) g_phone.chords = !g_phone.chords;
            if (button(ID(1), col(c, 2, 1, GAP), hue(g_app.arp.on ? 0 : 2), g_app.arp.on ? ON : ACT, key)) sheet_open(key_sheet, 420, 380, "KEY AND ARP");
        }
    } else {
        sound_stepper(g_phone.show);
        if (!drums) {
            R c = section(&r, 40, "PADS");
            octave_stepper(cut_left(&c, 138, GAP));
            if (button(ID(2), cut_left(&c, c.w * 0.42f, GAP), hue(0), g_phone.chords, "CHORDS")) g_phone.chords = !g_phone.chords;
            if (button(ID(3), c, hue(g_app.arp.on ? 0 : 2), g_app.arp.on ? ON : ACT, key)) sheet_open(key_sheet, 420, 380, "KEY AND ARP");
        }
    }
    if (drums) {
        if (g_phone.wide) drum_pads(ID(4), r, 4, 2);
        else drum_pads(ID(5), r, 2, 4);
        return;
    }
    // A row per octave when a pad can be wide enough for a finger, so the
    // key's root always sits on the left; else four to a row.
    const int oct = scale_len();
    const int cols = r.w / oct >= 62 ? oct : 4;
    int rows = (int)(r.h / (g_phone.wide ? 92 : 104) + 0.5f);
    rows = rows < 1 ? 1 : rows > 7 ? 7 : rows;
    note_pads(ID(6), r, cols, rows, oct * (g_app.octave - (cols * rows > oct * 2 ? 1 : 0)));
}
