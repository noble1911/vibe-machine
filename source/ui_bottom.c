// ui_bottom.c -- the touchscreen.
//
// Both pages share a drifting Memphis pattern backdrop, a tab row and the
// eight keys along the bottom (each with its own motif; pressed keys drop
// onto their shadow).
//  * SOUND: sticker-card sliders with pattern fills and the MENU button.
//  * SEQ:   transport stickers and the 16-step grid -- a synth row above
//           eight drum lanes. Cells under the playhead pop up off the card.

#include <math.h>
#include <stdio.h>
#include <string.h>

#include "core.h"
#include "share.h"
#include "controls.h"
#include "riffs.h"
#include "mascot.h"
#include "motif.h"
#include "tape.h"
#include "shapes.h"
#include "sounds.h"
#include "studio.h"
#include "ui.h"
#include "ui_bottom.h"
#include "ui_style.h"

#define BG_MOTIFS 22

static Motif s_bg[BG_MOTIFS];
// Mirrors of tape UI settings that TapeStatus doesn't carry.
static bool s_tape_armed_ui;
static float s_tape_speed_ui = 1.0f;

void ui_tape_ui_state(bool armed, float speed) {
    s_tape_armed_ui = armed;
    s_tape_speed_ui = speed;
}
static unsigned s_frame;
static bool s_live_pad;

#ifndef __3DS__
static const char *const kButtonHints[MUSIC_KEYS] = {"<", "v", ">", "^", "Y", "B", "A", "X"};
#endif
static const uint8_t kKeyMotif[MUSIC_KEYS] = {MO_TRI,         MO_RING,   MO_BOLT,   MO_SQUIGGLE,
                                              MO_TRI_STRIPED, MO_CIRCLE, MO_ZIGZAG, MO_TRI_DOTTED};
static const FillPattern kSliderFill[PARAM_COUNT] = {PAT_STRIPES, PAT_DOTS, PAT_ZIGZAG, PAT_CHECK};
static const char *const kNoteNames[12] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};

void ui_bottom_theme_changed(void) {
    const Theme *t = ui_theme();
    Rng rng = {0xC1A55u ^ (uint32_t)(ui_theme_index() * 104729 + 7)};
    for (int i = 0; i < BG_MOTIFS; i++) {
        bool spot = t->spots && rng_f(&rng) < 0.75f;
        s_bg[i] = motif_random(&rng, t, rng_f(&rng) * BOTTOM_W, rng_f(&rng) * BOTTOM_H, spot ? 13.0f : 6.0f,
                               spot ? 22.0f : 12.0f, spot ? MO_BIT(MO_SPOT) : (MO_ALL & ~MO_BIT(MO_SPOT)));
        s_bg[i].vx *= 0.5f;
        s_bg[i].vy *= 0.5f;
    }
}

// Recent stylus positions on the FX pad, drawn as a fading motif trail.
#define TRAIL 14
static float s_trail_x[TRAIL], s_trail_y[TRAIL];
static int s_trail_len;

void ui_bottom_update(const AppState *app) {
    s_frame = app->frame;
#ifdef __3DS__
    s_live_pad = app->page == PAGE_SYNTH && app->sound == SOUND_CREW &&
                 app->seq.playing && g_studio.page == ST_CLOSED &&
                 !app->edit_view && !app->kit_view && !app->shots_view;
#endif
    if (app->page == PAGE_FX && app->pad_touch) {
        for (int i = TRAIL - 1; i > 0; i--) {
            s_trail_x[i] = s_trail_x[i - 1];
            s_trail_y[i] = s_trail_y[i - 1];
        }
        s_trail_x[0] = app->pad_x;
        s_trail_y[0] = app->pad_y;
        if (s_trail_len < TRAIL) s_trail_len++;
    } else if (s_trail_len > 0 && (s_frame & 1)) {
        s_trail_len--;  // the trail shrinks away after you lift off
    }
    for (int i = 0; i < BG_MOTIFS && !app->opt.calm && !s_live_pad; i++) motif_step(&s_bg[i], BOTTOM_W, BOTTOM_H);
}

uint32_t colourful(const Theme *t, int i) {
    uint32_t picks[THEME_PALETTE];
    int n = 0;
    for (int k = 0; k < THEME_PALETTE; k++) {
        float l = rgb_luma(t->pal[k]);
        if (l > 0.12f && l < 0.9f) picks[n++] = t->pal[k];
    }
    return n ? picks[i % n] : t->pal[i % THEME_PALETTE];
}

// Each part has a colour, used wherever it appears.
static uint32_t part_rgb(const Theme *t, int part) { return t->pal[(part * 2 + 1) % THEME_PALETTE]; }

void sticker(float x, float y, float w, float h, uint32_t face, bool down, const char *label) {
    const Theme *t = ui_theme();
    float o = down ? 2.0f : 0.0f;
    sh_card(x + o, y + o, w, h, rgba(face, 0xFF), rgba(t->ink, 0xFF), down ? 0.0f : 2.0f);
    if (label) ui_text(x + o + w / 2, y + o + 0.5f, 0.42f, rgba(ink_on(t, face), 0xFF), C2D_AlignCenter, "%s", label);
}

// ------------------------------------------------------------- tabs ----

// Icon tabs: sliders, step grid, waveform, lightning.
static void draw_tabs(const AppState *app) {
    const Theme *t = ui_theme();
    for (int i = 0; i < PAGE_COUNT; i++) {
        const bool on = app->page == (Page)i;
        const float x = TAB_X0 + i * TAB_PITCH;
        const uint32_t face = on ? t->pal[i % THEME_PALETTE] : t->card;
        sticker(x, TAB_Y, TAB_W, TAB_H, face, !on, 0);
        const float o = on ? 0.0f : 2.0f, cx = x + TAB_W / 2.0f + o, cy = TAB_Y + TAB_H / 2.0f + o;
        const u32 ink = rgba(ink_on(t, face), 0xFF);
        switch (i) {
            case PAGE_SOUND:
                for (int b = 0; b < 3; b++) {
                    float h = 5.0f + ((b * 5 + 3) % 7);
                    sh_rect(cx - 7 + b * 5.5f, cy + 6 - h, 3, h, ink);
                }
                break;
            case PAGE_SEQ:
                for (int b = 0; b < 4; b++) sh_rect(cx - 6 + (b & 1) * 7, cy - 6 + (b >> 1) * 7, 5, 5, ink);
                break;
            case PAGE_SYNTH: sh_squiggle(cx, cy, 14, 3.5f, 0, 2.0f, s_frame * 0.1f, ink); break;
            case PAGE_MIX:  // three faders at different heights
                for (int b = 0; b < 3; b++) {
                    const float lx = cx - 5 + b * 5, ky = cy - 4 + ((b * 7 + 2) % 9);
                    sh_rect(lx - 0.75f, cy - 6, 1.5f, 12, ink);
                    sh_rect(lx - 2, ky - 1.5f, 4, 3, ink);
                }
                break;
            case PAGE_FX: sh_bolt(cx, cy, 15, 0.25f, ink); break;
            default:  // TAPE: a little cassette
                sh_rect(cx - 8, cy - 5, 16, 10, ink);
                sh_circle(cx - 3.5f, cy - 0.5f, 2.2f, rgba(face, 0xFF));
                sh_circle(cx + 3.5f, cy - 0.5f, 2.2f, rgba(face, 0xFF));
                break;
        }
    }
}

// --------------------------------------------------------- MIX page ----

#define PI_F 3.14159265f

// A knob's value as an angle (screen coordinates, y down): 0 at the bottom
// left, round over the top, 1 at the bottom right.
static float knob_angle(float v) { return PI_F * 0.75f + v * PI_F * 1.5f; }

// A thick arc between radii r0 and r1, from angle a0 to a1.
static void arc(float cx, float cy, float r0, float r1, float a0, float a1, u32 c) {
    if (a1 < a0) {
        float s = a0;
        a0 = a1;
        a1 = s;
    }
    const int n = (int)((a1 - a0) / 0.2f) + 1;
    for (int i = 0; i < n; i++) {
        const float b0 = a0 + (a1 - a0) * i / n, b1 = a0 + (a1 - a0) * (i + 1) / n;
        const float c0 = cosf(b0), s0 = sinf(b0), c1 = cosf(b1), s1 = sinf(b1);
        sh_quad(cx + c0 * r0, cy + s0 * r0, cx + c0 * r1, cy + s0 * r1, cx + c1 * r1, cy + s1 * r1, cx + c1 * r0,
                cy + s1 * r0, c);
    }
}

static int mix_sound(const AppState *app, int k) { return k == app->part ? app->sound : app->parts[k].sound; }

// The colour a strip goes by: the part's colour, and the next one for the drums.
static uint32_t strip_rgb(const Theme *t, int k) { return part_rgb(t, k); }

static bool strip_audible(const AppState *app, int k) {
    if ((app->seq.muted >> k) & 1u) return false;
    return app->mix_solo == 0 || ((app->mix_solo >> k) & 1u);
}

static const char *const kKnobShort[MIX_KNOBS] = {"DRV", "CRSH", "TONE", "PAN", "ECHO", "VERB"};

static void knob_face(int i, float v, float cx, float cy, float r, uint32_t col) {
    const Theme *t = ui_theme();
    const bool centred = i == MIX_TONE || i == MIX_PAN;
    arc(cx, cy, r + 1.0f, r + 3.0f, knob_angle(0.0f), knob_angle(1.0f), rgba(t->ink, 0x28));  // the track
    if (centred || v > 0.01f) arc(cx, cy, r + 1.0f, r + 3.0f, knob_angle(centred ? 0.5f : 0.0f), knob_angle(v), rgba(col, 0xFF));
    sh_circle(cx + 1.5f, cy + 1.5f, r, rgba(t->ink, 0xFF));  // hard shadow
    sh_circle(cx, cy, r, rgba(t->card, 0xFF));
    sh_ring(cx, cy, r, 1.5f, rgba(t->ink, 0xFF));
    const float a = knob_angle(v);
    sh_bar(cx + cosf(a) * r * 0.45f, cy + sinf(a) * r * 0.45f, r * 0.9f, 2.5f, a, rgba(t->ink, 0xFF));
}

#ifdef __3DS__
// Each idle knob fits in 20x20 pixels. Draw its original triangles once
// into an unfiltered texture. Keep the moving backdrop, meters, labels
// and the enlarged knob under the stylus live.
enum { KNOB_CELL = 20, KNOB_TEX = 128 };
_Static_assert(MIX_KNOBS * KNOB_CELL <= KNOB_TEX && MIX_STRIPS * KNOB_CELL <= KNOB_TEX, "knob atlas size");
static struct {
    C3D_Tex texture;
    C3D_RenderTarget *target;
    const Theme *theme;
    float value[MIX_STRIPS][MIX_KNOBS];
    bool attempted;
    bool tiles;
    int page;
} s_knobs;

// MIX and SYNTH never draw together. Use the existing texture for the
// inactive instrument tiles during live custom playing. Keep the selected
// mascot, keys, XY pad, part tabs and all touch feedback live.
enum { TILE_OFFSET = SYN_TILE_Y0 - 4 };
_Static_assert(SYN_EDIT_Y - TILE_OFFSET <= KNOB_TEX && SYN_PAD_X <= KNOB_TEX, "tile cache size");
static void draw_instruments(const AppState *app, bool cache, bool selected_only);

void ui_mix_cache_exit(void) {
    if (s_knobs.target) {
        C3D_RenderTargetDelete(s_knobs.target);
        C3D_TexDelete(&s_knobs.texture);
    }
    memset(&s_knobs, 0, sizeof(s_knobs));
}

// Called after FrameBegin, before either screen. If VRAM is tight the
// ordinary vector path remains available for the whole session.
bool ui_mix_prepare(const AppState *app) {
    if (app->page != PAGE_MIX && !s_live_pad) return false;
    if (!s_knobs.attempted) {
        s_knobs.attempted = true;
        if (!C3D_TexInitVRAM(&s_knobs.texture, KNOB_TEX, KNOB_TEX, GPU_RGBA8)) return false;
        C3D_TexSetFilter(&s_knobs.texture, GPU_NEAREST, GPU_NEAREST);
        s_knobs.target = C3D_RenderTargetCreateFromTex(&s_knobs.texture, GPU_TEXFACE_2D, 0, GPU_RB_DEPTH16);
        if (!s_knobs.target) C3D_TexDelete(&s_knobs.texture);
    }
    if (!s_knobs.target) return false;
    const Theme *t = ui_theme();
    if (s_live_pad) {
        if (s_knobs.tiles && s_knobs.theme == t && s_knobs.page == app->syn_page) return true;
        C2D_TargetClear(s_knobs.target, 0);
        C2D_SceneBegin(s_knobs.target);
        C2D_SceneSize(KNOB_TEX, KNOB_TEX, true);
        draw_instruments(app, true, false);
        C2D_Flush();
        s_knobs.tiles = true;
        s_knobs.theme = t;
        s_knobs.page = app->syn_page;
        return true;
    }
    bool dirty = s_knobs.tiles || s_knobs.theme != t;
    s_knobs.tiles = false;
    for (int k = 0; k < MIX_STRIPS && !dirty; k++)
        for (int i = 0; i < MIX_KNOBS; i++) {
            if (app->mix_strip == k && app->mix_grab == MIX_GRAB_KNOB + i) continue;
            if (app->mix[k].knob[i] != s_knobs.value[k][i]) dirty = true;
        }
    if (!dirty) return true;

    C2D_TargetClear(s_knobs.target, 0);
    C2D_SceneBegin(s_knobs.target);
    // Match the screen's quarter turn so pixels exactly on the ends of
    // a diagonal arc land on the same side of the GPU's edge rule.
    C2D_SceneSize(KNOB_TEX, KNOB_TEX, true);
    // Store the track's straight colour and alpha. Blend it over the
    // animated background just once, when drawing the cached face.
    C3D_AlphaBlend(GPU_BLEND_ADD, GPU_BLEND_ADD, GPU_ONE, GPU_ZERO, GPU_ONE, GPU_ZERO);
    for (int k = 0; k < MIX_STRIPS; k++) {
        for (int i = 0; i < MIX_KNOBS; i++) {
            s_knobs.value[k][i] = app->mix[k].knob[i];
            knob_face(i, s_knobs.value[k][i], (i + 0.5f) * KNOB_CELL, (k + 0.5f) * KNOB_CELL,
                      MIX_KNOB_R, strip_rgb(t, k));
        }
    }
    C2D_Flush();
    C3D_AlphaBlend(GPU_BLEND_ADD, GPU_BLEND_ADD, GPU_SRC_ALPHA, GPU_ONE_MINUS_SRC_ALPHA,
                   GPU_SRC_ALPHA, GPU_ONE_MINUS_SRC_ALPHA);
    s_knobs.theme = t;
    return true;
}

static bool cached_knob(int k, int i, float v, float cx, float cy) {
    if (s_knobs.tiles || s_knobs.theme != ui_theme() || s_knobs.value[k][i] != v) return false;
    const float step = (float)KNOB_CELL / KNOB_TEX;
    // The tilted target is rotated clockwise. Tex3DS uses a counter-
    // clockwise tile, so flip both axes to recover the original image.
    const Tex3DS_SubTexture tile = {KNOB_CELL, KNOB_CELL, 1 - (i + 1) * step, 1 - (k + 1) * step,
                                    1 - i * step, 1 - k * step};
    return C2D_DrawImageAt((C2D_Image){&s_knobs.texture, &tile}, cx - KNOB_CELL / 2, cy - KNOB_CELL / 2,
                           0.5f, NULL, -1, -1);
}
#endif

static void draw_knob(const AppState *app, int k, int i, float cx, float cy, uint32_t col) {
    const Theme *t = ui_theme();
    const float v = app->mix[k].knob[i];
    const bool grabbed = app->mix_strip == k && app->mix_grab == MIX_GRAB_KNOB + i;
    const float r = MIX_KNOB_R + (grabbed ? 1.5f : 0.0f);
#ifdef __3DS__
    if (grabbed || !cached_knob(k, i, v, cx, cy))
#endif
        knob_face(i, v, cx, cy, r, col);
    char text[16];
    if (!grabbed)
        snprintf(text, sizeof(text), "%s", kKnobShort[i]);
    else if (i == MIX_TONE)
        snprintf(text, sizeof(text), "%+d", (int)lroundf((v - 0.5f) * 100.0f));
    else if (i == MIX_PAN) {
        const int p = (int)lroundf((v - 0.5f) * 100.0f);
        if (p == 0)
            snprintf(text, sizeof(text), "C");
        else
            snprintf(text, sizeof(text), "%c%d", p < 0 ? 'L' : 'R', p < 0 ? -p : p);
    } else
        snprintf(text, sizeof(text), "%d", (int)lroundf(v * 100.0f));
    ui_text(cx, cy + r + 1.5f, grabbed ? 0.36f : 0.3f, rgba(ink_on(t, t->bg_b), 0xFF), C2D_AlignCenter, "%s", text);
}

// The fader: an LED meter in the slot, a unity mark, and the cap.
static void draw_fader(const AppState *app, int k, float x, uint32_t col) {
    const Theme *t = ui_theme();
    const u32 ink = rgba(t->ink, 0xFF);
    const float fx = x + MIX_FADER_DX, w = MIX_FADER_W, y0 = MIX_FADER_Y, h = MIX_FADER_H;
    sh_card(fx, y0, w, h, rgba(t->card, 0xFF), ink, 2);
    const float top = y0 + 5, bottom = y0 + h - 5, span = bottom - top;
    const int segs = 13;
    const float seg = span / segs;
    const int lit = (int)(app->mix_meter[k] * segs + 0.5f);
    for (int s = 0; s < segs; s++) {
        const uint32_t c = s >= segs - 2 ? t->pal[0] : col;  // the top two run hot
        sh_rect(fx + w / 2.0f - 4, bottom - (s + 1) * seg + 1, 8, seg - 1.5f, rgba(s < lit ? c : t->ink, s < lit ? 0xFF : 0x14));
    }
    const float uy = bottom - MIX_LEVEL_UNITY * span;  // 0 dB
    sh_rect(fx + 2, uy - 0.75f, 4, 1.5f, ink);
    sh_rect(fx + w - 6, uy - 0.75f, 4, 1.5f, ink);
    const bool grabbed = app->mix_strip == k && app->mix_grab == MIX_GRAB_FADER;
    const float cy = bottom - app->mix[k].level * span, ch = grabbed ? 12.0f : 10.0f;
    sh_card(fx - 2, cy - ch / 2, w + 4, ch, rgba(col, 0xFF), ink, grabbed ? 0.0f : 2.0f);
    sh_rect(fx + 1, cy - 0.75f, w - 2, 1.5f, rgba(ink_on(t, col), 0xFF));
}

static void draw_mix_page(const AppState *app) {
    const Theme *t = ui_theme();
    {   // MIXDOWN: record the whole song to a WAV
        const bool on = app->mixdown != 0;
        const uint32_t f = on ? (((s_frame / 15) & 1) ? t->pal[0] : t->card) : colourful(t, 0);
        sticker(MIXDOWN_X, TAB_Y, MIXDOWN_W, TAB_H, f, on, 0);
        const float o = on ? 2.0f : 0.0f;
        const u32 c = rgba(ink_on(t, f), 0xFF);
        if (on) {
            const int s = (int)app->mixdown_secs;
            sh_rect(MIXDOWN_X + 7 + o, TAB_Y + 5 + o, 8, 8, c);  // stop square
            ui_text(MIXDOWN_X + 54 + o, TAB_Y + 1 + o, 0.42f, c, C2D_AlignCenter, "%s %d:%02d",
                    app->mixdown == 2 ? "TAIL" : "REC", s / 60, s % 60);
        } else {
            sh_circle(MIXDOWN_X + 11, TAB_Y + 9, 4.5f, rgba(t->pal[0] == f ? t->ink : t->pal[0], 0xFF));
            ui_text(MIXDOWN_X + 54, TAB_Y + 1, 0.42f, c, C2D_AlignCenter, "MIXDOWN");
        }
    }
    for (int k = 0; k < MIX_STRIPS; k++) {
        const float x = MIX_X0 + k * MIX_PITCH;
        const uint32_t col = strip_rgb(t, k);
        // Name sticker: the part and its sound (tap to play that part).
        sticker(x, MIX_HEAD_Y, MIX_W, MIX_HEAD_H, col, false, 0);
        const u32 on_col = rgba(ink_on(t, col), 0xFF);
        const bool on_tape = part_on_tape(k) >= 0;
        const float tx = x + MIX_W / 2.0f - (on_tape ? 6 : 0);  // make room for the cassette
        if (k < PARTS) {
            const bool cur = k == app->part;
            if (cur) sh_tri(x + 6, MIX_HEAD_Y + MIX_HEAD_H / 2.0f, 4, 0, on_col);  // the part you're playing
            ui_text(tx + (cur ? 3 : 0), MIX_HEAD_Y + 1.5f, 0.36f, on_col, C2D_AlignCenter, "%d %s", k + 1,
                    sound_get(mix_sound(app, k))->tag);
        } else {
            ui_text(tx, MIX_HEAD_Y + 1.5f, 0.36f, on_col, C2D_AlignCenter, "%s", strip_name(k));
        }
        if (on_tape) {  // this strip is on tape: a little cassette
            const float qx = x + MIX_W - 9, qy = MIX_HEAD_Y + MIX_HEAD_H / 2.0f;
            sh_rect(qx - 6, qy - 4, 12, 8, on_col);
            sh_rect(qx - 4, qy - 2, 2, 2, rgba(col, 0xFF));
            sh_rect(qx + 2, qy - 2, 2, 2, rgba(col, 0xFF));
        }
        draw_fader(app, k, x, col);
        for (int i = 0; i < MIX_KNOBS; i++)
            draw_knob(app, k, i, x + MIX_KNOB_X(i), MIX_KNOB_Y(i), col);
        if (!strip_audible(app, k))  // silenced (muted, or someone else soloed): fade it back
            sh_rect(x - 1, MIX_HEAD_Y + MIX_HEAD_H + 3, MIX_W + 2, MIX_BTN_Y - MIX_HEAD_Y - MIX_HEAD_H - 6,
                    rgba(t->bg_a, 0x90));
        const bool muted = (app->seq.muted >> k) & 1u, solo = (app->mix_solo >> k) & 1u;
        sticker(x + MIX_MUTE_DX, MIX_BTN_Y, MIX_BTN_W, MIX_BTN_H, muted ? t->pal[0] : t->card, muted, 0);
        sticker(x + MIX_SOLO_DX, MIX_BTN_Y, MIX_BTN_W, MIX_BTN_H, solo ? colourful(t, 3) : t->card, solo, 0);
        ui_text(x + MIX_MUTE_DX + MIX_BTN_W / 2.0f + (muted ? 2 : 0), MIX_BTN_Y + (muted ? 4 : 2), 0.34f, rgba(ink_on(t, muted ? t->pal[0] : t->card), 0xFF), C2D_AlignCenter, "MUTE");
        ui_text(x + MIX_SOLO_DX + MIX_BTN_W / 2.0f + (solo ? 2 : 0), MIX_BTN_Y + (solo ? 4 : 2), 0.34f, rgba(ink_on(t, solo ? colourful(t, 3) : t->card), 0xFF), C2D_AlignCenter, "SOLO");
    }
}

// ------------------------------------------------------- SOUND page ----

static float slider_x(int i) { return SLIDER_X0 + i * (SLIDER_W + SLIDER_GAP); }

static void draw_slider(const AppState *app, int i) {
    const Theme *t = ui_theme();
    const float x = slider_x(i), v = app->params[i];
    const uint32_t col = colourful(t, i);
    const u32 ink = rgba(t->ink, 0xFF);

    sticker(x, SLIDER_LABEL_Y, SLIDER_W, 16, col, false, engine_param_name((EngineParam)i));

    sh_card(x, SLIDER_Y0, SLIDER_W, SLIDER_H, rgba(t->card, 0xFF), ink, 3);
    const float ix = x + 2, iw = SLIDER_W - 4, iy = SLIDER_Y0 + 2, ih = SLIDER_H - 4, fill = v * ih;
    sh_rect_pattern(ix, iy + ih - fill, iw, fill, rgba(col, 0xFF), kSliderFill[i], rgba(t->ink, 0x50));
    const float ly = iy + ih - fill;
    sh_rect(ix, ly - 1, iw, 2, ink);

    // Triangle pointer in the gutter, bigger while dragged.
    float r = app->active_slider == i ? 8.0f : 6.0f;
    sh_tri(x + SLIDER_W + 8, ly + 2, r, 3.14159f, ink);
    sh_tri(x + SLIDER_W + 6, ly, r, 3.14159f, rgba(col, 0xFF));

    sh_card(x + SLIDER_W / 2.0f - 15, SLIDER_Y0 + SLIDER_H + 5, 30, 15, rgba(t->card, 0xFF), ink, 2);
    ui_text(x + SLIDER_W / 2.0f, SLIDER_Y0 + SLIDER_H + 5, 0.4f, rgba(ink_on(t, t->card), 0xFF), C2D_AlignCenter,
            "%d", (int)(v * 100.0f + 0.5f));
}

static void draw_menu_button(const AppState *app) {
    const Theme *t = ui_theme();
#ifdef __3DS__
    const float cx = MENU_X + MENU_W / 2.0f;
    const u32 ink = rgba(ink_on(t, t->card), 255);
    sh_card(MENU_X, OCT_UP_Y + OCT_H + 5, MENU_W, 16, rgba(t->card, 255), rgba(t->ink, 255), 2);
    ui_text(cx, OCT_UP_Y + OCT_H + 5, .44f, ink, C2D_AlignCenter, "%+d", app->octave);
    for (int i = 0; i < 2; i++) {
        const int y = i ? OCT_DOWN_Y : OCT_UP_Y;
        const bool limit = i ? app->octave == MUSIC_OCTAVE_MIN : app->octave == MUSIC_OCTAVE_MAX;
        const uint32_t face = limit ? t->card : t->pal[1];
        sticker(MENU_X, y, MENU_W, OCT_H, face, false, NULL);
        const u32 fg = rgba(ink_on(t, face), limit ? 120 : 255);
        ui_text(MENU_X + 6, y + 5, .43f, fg, 0, "OCT");
        sh_rect(MENU_X + 36, y + 11, 10, 2, fg);
        if (!i) sh_rect(MENU_X + 40, y + 7, 2, 10, fg);
    }
    sticker(MENU_X, MENU_Y, MENU_W, MENU_H, t->pal[0], false, NULL);
    ui_text(cx, MENU_Y + 5, .42f, rgba(ink_on(t, t->pal[0]), 255), C2D_AlignCenter, "MENU");
#else
    (void)app;
    sh_card(MENU_X, MENU_Y, MENU_W, MENU_H, rgba(t->card, 0xFF), rgba(t->ink, 0xFF), 3);
    // A tiny Memphis composition in this theme's colours.
    const float cx = MENU_X + MENU_W / 2.0f, cy = MENU_Y + MENU_H / 2.0f;
    sh_tri(cx - 11, cy - 8, 10, -1.5708f + s_frame * 0.01f, rgba(t->pal[0], 0xFF));
    sh_circle(cx + 12, cy - 11, 5.5f, rgba(t->pal[1], 0xFF));
    sh_bolt(cx + 11, cy + 8, 16, 0.35f, rgba(t->pal[2], 0xFF));
    sh_squiggle(cx - 9, cy + 11, 18, 3, 0, 2.2f, s_frame * 0.08f, rgba(t->pal[3], 0xFF));
    sh_circle(cx + 1, cy + 1, 2.5f, rgba(t->pal[4], 0xFF));
    sticker(MENU_X, MENU_Y + MENU_H + 7, MENU_W, 16, t->pal[0], false, "MENU");
#endif
}

static void draw_songs_button(void) {
    const Theme *t = ui_theme();
    sticker(SONGS_BTN_X, SONGS_BTN_Y, SONGS_BTN_W, SONGS_BTN_H, t->pal[2], false, 0);
    sh_floppy(SONGS_BTN_X + 4, SONGS_BTN_Y + 4, 14, rgba(t->pal[4], 0xFF), rgba(t->card, 0xFF), rgba(t->ink, 0xFF));
    ui_text(SONGS_BTN_X + 34, SONGS_BTN_Y + 3, 0.36f, rgba(ink_on(t, t->pal[2]), 0xFF), C2D_AlignCenter, "SONGS");
}

// The KEY row (root, scale) and the ARP row (on, mode, rate, octaves).
static void draw_sound_rows(const AppState *app) {
    const Theme *t = ui_theme();
    // KEY: the root, with arrows either side (tap a half to go down / up).
    const uint32_t kf = colourful(t, 3);
    sticker(ROW_X0, KEYROW_Y, ROOT_W, ROW_H, kf, false, 0);
    const u32 kc = rgba(ink_on(t, kf), 0xFF);
    sh_tri(ROW_X0 + 6, KEYROW_Y + ROW_H / 2.0f, 3.5f, 3.14159f, kc);
    sh_tri(ROW_X0 + ROOT_W - 6, KEYROW_Y + ROW_H / 2.0f, 3.5f, 0, kc);
    ui_text(ROW_X0 + ROOT_W / 2.0f, KEYROW_Y + 0.5f, 0.42f, kc, C2D_AlignCenter, "%s", music_root_name(app->key_root));
    const uint32_t sf = colourful(t, 1);
    sticker(SCALE_X, KEYROW_Y, SCALE_W, ROW_H, sf, false, 0);
    const u32 sc = rgba(ink_on(t, sf), 0xFF);
    sh_tri(SCALE_X + 7, KEYROW_Y + ROW_H / 2.0f, 3.5f, 3.14159f, sc);
    sh_tri(SCALE_X + SCALE_W - 7, KEYROW_Y + ROW_H / 2.0f, 3.5f, 0, sc);
    ui_text(SCALE_X + SCALE_W / 2.0f, KEYROW_Y + 0.5f, 0.42f, sc, C2D_AlignCenter, "%s %s", music_root_name(app->key_root),
            music_scale_name(app->key_scale));
    // ARP: on/off, then its settings (dimmed while it's off).
    static const char *const modes[ARP_MODES] = {"UP", "DOWN", "UP-DN", "RAND"};
    static const char *const rates[ARP_RATES] = {"1/8", "1/16", "1/32"};
    char oct[8];
    snprintf(oct, sizeof(oct), "%d OCT", app->arp.octaves);
    const char *labels[4] = {"ARP", modes[app->arp.mode % ARP_MODES], rates[app->arp.rate % ARP_RATES], oct};
    for (int i = 0; i < 4; i++) {
        const float x = ROW_X0 + i * ARP_PITCH;
        const uint32_t f = i == 0 ? (app->arp.on ? t->pal[0] : t->card) : app->arp.on ? colourful(t, 2 + i) : t->card;
        sticker(x, ARPROW_Y, ARP_W, ROW_H, f, i == 0 && app->arp.on, 0);
        const float o = i == 0 && app->arp.on ? 2.0f : 0.0f;
        ui_text(x + ARP_W / 2.0f + o, ARPROW_Y + 0.5f + o, 0.4f, rgba(ink_on(t, f), i == 0 || app->arp.on ? 0xFF : 0x70),
                C2D_AlignCenter, "%s", labels[i]);
    }
}

static void draw_sound_page(const AppState *app) {
    for (int i = 0; i < PARAM_COUNT; i++) draw_slider(app, i);
    draw_sound_rows(app);
    draw_menu_button(app);
    draw_songs_button();
}

// --------------------------------------------------------- SONGS page ----

#ifdef VM_SHARE
static void online_button(int x, int y, int w, int h, int color, bool enabled, const char *label) {
    const Theme *t = ui_theme();
    enabled = enabled && !g_share.busy;
    uint32_t face = enabled && color >= 0 ? colourful(t, color) : t->card;
    sticker(x, y, w, h, face, false, 0);
    float size = h <= 21 ? 0.38f : 0.42f;
    if (strlen(label) > 42) size = 0.33f;
    ui_text(x + w / 2, y + h / 2 - 8, size,
            rgba(ink_on(t, face), enabled ? 255 : 130), C2D_AlignCenter, "%s", label);
}

static void online_draw(void) {
    const Theme *t = ui_theme();
    const ShareView *v = &g_share;
    const u32 ink = rgba(ink_on(t, t->card), 255);
    char buf[80];
    if (v->removing) {
        const SharedSong *song = &v->rows[v->selected];
        sh_card(8, 16, 304, 108, rgba(t->card, 255), rgba(t->ink, 255), 4);
        ui_text(160, 26, 0.47f, ink, C2D_AlignCenter, "REMOVE ONLINE COPY?");
        ui_text(160, 50, 0.51f, ink, C2D_AlignCenter, "#%d   %s", song->id, song->title);
        ui_text(160, 85, 0.4f, ink, C2D_AlignCenter, "Saved and downloaded copies will stay.");
        online_button(8, 134, 140, 34, -1, true, "CANCEL");
        online_button(172, 134, 140, 34, 0, true, "UNPUBLISH");
        return;
    }
    if (v->confirm) {
        sh_card(8, 14, 304, 143, rgba(t->card, 255), rgba(t->ink, 255), 4);
        ui_text(160, 23, 0.47f, ink, C2D_AlignCenter, "PUBLISH SAVED SONG?");
        ui_text(160, 48, 0.58f, ink, C2D_AlignCenter, "%s", v->local);
        ui_text(160, 84, 0.42f, ink, C2D_AlignCenter, "Anyone can download this save,");
        ui_text(160, 103, 0.42f, ink, C2D_AlignCenter, "including recordings, samples and tapes.");
        ui_text(160, 131, 0.38f, ink, C2D_AlignCenter, "Only publish sounds you have permission to share.");
        online_button(8, 166, 140, 34, -1, true, "CANCEL");
        online_button(172, 166, 140, 34, 0, true, "PUBLISH");
        ui_text(160, 212, 0.38f, rgba(ink_on(t, t->bg_b), 255), C2D_AlignCenter, "Only this saved song will be shared.");
        return;
    }
    online_button(5, 3, 66, 22, 0, true, "BACK");
    if (v->picking) {
        ui_text(180, 5, 0.45f, rgba(ink_on(t, t->bg_a), 255), C2D_AlignCenter, "YOUR SAVED SONGS");
        for (int i = 0; i < share_pick_count(); i++) {
            int k = v->pick_offset + i;
            online_button(6, 32 + i * 28, 307, 24, k == v->pick_index ? 1 : -1, true, g_app.songs[k].name);
        }
        online_button(6, 178, 146, 23, 1, true, "REVIEW UPLOAD");
        online_button(160, 178, 78, 23, 2, v->pick_offset > 0, "PREV");
        online_button(246, 178, 67, 23, 2, v->pick_offset + SHARE_ROWS < g_app.song_count, "NEXT");
        ui_text(160, 212, 0.38f, rgba(ink_on(t, t->bg_b), 255), C2D_AlignCenter, "Only the selected save can be published.");
        return;
    }
    ui_text(158, 5, 0.45f, rgba(ink_on(t, t->bg_a), 255), C2D_AlignCenter, "ONLINE SONGS");
    online_button(244, 3, 70, 22, 3, true, "REFRESH");
    for (int i = 0; i < v->count; i++) {
        share_row_label(i, buf, sizeof(buf));
        online_button(6, 32 + i * 24, 307, 21, i == v->selected ? 1 : -1, true, buf);
    }
    if (!v->count) {
        sh_floppy(143, 63, 34, rgba(t->pal[1], 255), rgba(t->card, 255), rgba(t->ink, 255));
    }
    sh_card(6, 153, 307, 19, rgba(t->card, 255), rgba(t->ink, 255), 2);
    ui_text(160, 154, 0.39f, ink, C2D_AlignCenter, "%s", v->status);
    online_button(6, 178, 67, 23, 2, v->offset > 0, "PREV");
    if (share_mine()) {
        online_button(80, 178, 60, 23, 1, true, "GET");
        online_button(147, 178, 92, 23, 0, true, "UNPUBLISH");
    } else online_button(80, 178, 159, 23, 1, v->selected >= 0, "DOWNLOAD");
    online_button(246, 178, 67, 23, 2, v->more, "NEXT");
    bool enabled = share_upload_label(buf, sizeof(buf));
    online_button(6, 207, 307, 26, 4, enabled, buf);
}
#endif

static void draw_songs_page(const AppState *app) {
    const Theme *t = ui_theme();
    const u32 ink = rgba(t->ink, 0xFF);
    const bool smp = app->lib_samples;
#ifdef VM_SHARE
    if (!smp && !app->confirm_name[0]) online_button(214, 2, 102, 18, 4, true, "ONLINE SONGS");
#endif
    if (app->song_count == 0) {
        sh_card(SONG_LIST_X, SONG_LIST_Y0, SONG_LIST_W, SONG_ROWS * SONG_ROW_PITCH - 4, rgba(t->card, 0xFF), ink, 3);
        sh_floppy(SONG_LIST_X + SONG_LIST_W / 2.0f - 14, SONG_LIST_Y0 + 22, 28, rgba(t->pal[1], 0xFF), rgba(t->card, 0xFF), ink);
        ui_text(SONG_LIST_X + SONG_LIST_W / 2.0f, SONG_LIST_Y0 + 60, 0.45f, rgba(ink_on(t, t->card), 0xFF), C2D_AlignCenter,
                app->lib_presets ? "no sounds saved yet" : smp ? "no samples yet" : "no songs yet");
        ui_text(SONG_LIST_X + SONG_LIST_W / 2.0f, SONG_LIST_Y0 + 78, 0.36f, rgba(ink_on(t, t->card), 0xA0), C2D_AlignCenter,
                app->lib_presets ? "SAVE AS keeps this part's sound" : app->lib_shot ? "SAVE AS keeps the pad's sample" : smp ? "SAVE AS keeps this part's sample"
                                                                           : "tap SAVE AS to keep this one");
        if (smp && !app->lib_presets)
            ui_text(SONG_LIST_X + SONG_LIST_W / 2.0f, SONG_LIST_Y0 + 94, 0.32f, rgba(ink_on(t, t->card), 0xA0),
                    C2D_AlignCenter, "or copy WAVs to 3ds/vibe-machine/samples");
    }
    for (int r = 0; r < SONG_ROWS; r++) {
        int i = app->song_scroll + r;
        if (i >= app->song_count) break;
        const SongInfo *s = &app->songs[i];
        const bool sel = i == app->song_sel, cur = !smp && strcmp(s->name, app->song_name) == 0;
        const float y = SONG_LIST_Y0 + r * SONG_ROW_PITCH;
        const uint32_t face = sel ? t->pal[i % THEME_PALETTE] : t->card;
        sticker(SONG_LIST_X, y, SONG_LIST_W, SONG_ROW_H, face, false, 0);
        if (smp)  // a sample: a little waveform
            for (int b = 0; b < 5; b++) {
                float hh = 3.0f + ((b * 7 + i * 3) % 9);
                sh_rect(SONG_LIST_X + 5 + b * 3, y + SONG_ROW_H / 2.0f - hh / 2, 2, hh, rgba(t->pal[(i + 1) % THEME_PALETTE], 0xFF));
            }
        else
            sh_floppy(SONG_LIST_X + 4, y + 4, 14, rgba(t->pal[(i + 1) % THEME_PALETTE], 0xFF), rgba(t->card, 0xFF), ink);
        const uint32_t txt = ink_on(t, face);
        ui_text(SONG_LIST_X + 24, y + 3, 0.42f, rgba(txt, 0xFF), 0, "%s%s", s->name, cur ? " <" : "");
        if (s->bpm >= 0 && !smp)
            ui_text(SONG_LIST_X + SONG_LIST_W - 5, y + 5, 0.32f, rgba(txt, 0xB0), C2D_AlignRight, "%d BPM  %dP", s->bpm, s->patterns);
    }
    // Scroll stickers (dimmed at either end).
    const bool up = app->song_scroll > 0, down = app->song_scroll + SONG_ROWS < app->song_count;
    sticker(SONG_SCROLL_X, SONG_LIST_Y0, SONG_SCROLL_W, SONG_SCROLL_H, up ? t->pal[3] : t->card, false, 0);
    sh_tri(SONG_SCROLL_X + SONG_SCROLL_W / 2.0f, SONG_LIST_Y0 + SONG_SCROLL_H / 2.0f, 6, -1.5708f, rgba(t->ink, up ? 0xFF : 0x40));
    const float dy = SONG_LIST_Y0 + SONG_SCROLL_H + 4;
    sticker(SONG_SCROLL_X, dy, SONG_SCROLL_W, SONG_SCROLL_H, down ? t->pal[3] : t->card, false, 0);
    sh_tri(SONG_SCROLL_X + SONG_SCROLL_W / 2.0f, dy + SONG_SCROLL_H / 2.0f, 6, 1.5708f, rgba(t->ink, down ? 0xFF : 0x40));

    if (app->confirm_name[0]) {  // SAVE AS would replace an existing song
        sh_card(SONG_CONFIRM_X, SONG_CONFIRM_Y, SONG_CONFIRM_W, SONG_CONFIRM_H, rgba(t->pal[0], 0xFF), ink, 4);
        const u32 txt = rgba(ink_on(t, t->pal[0]), 0xFF);
        ui_text(SONG_CONFIRM_X + SONG_CONFIRM_W / 2.0f, SONG_CONFIRM_Y + 6, 0.45f, txt, C2D_AlignCenter, "REPLACE");
        ui_text(SONG_CONFIRM_X + SONG_CONFIRM_W / 2.0f, SONG_CONFIRM_Y + 22, 0.5f, txt, C2D_AlignCenter, "%s?", app->confirm_name);
        ui_text(SONG_CONFIRM_X + SONG_CONFIRM_W / 2.0f, SONG_CONFIRM_Y + 42, 0.36f, txt, C2D_AlignCenter, "hold to replace");
        if (app->song_hold == SONG_HIT_CONFIRM && app->song_hold_t > 0.0f)
            sh_rect(SONG_CONFIRM_X + 3, SONG_CONFIRM_Y + SONG_CONFIRM_H - 7, (SONG_CONFIRM_W - 6) * app->song_hold_t, 4, txt);
    }

    // Buttons. DELETE and NEW (and LOAD over unsaved changes) are held:
    // a bar fills across the sticker while you hold.
    static const char *const labels[] = {"SAVE AS", "SAVE", "LOAD", "DELETE", "NEW"};
    static const char *const smp_labels[] = {"SAVE AS", NULL, "LOAD", "DELETE", "BACK"};
    const bool has_sel = app->song_sel >= 0 && app->song_sel < app->song_count;
    if (smp)
        ui_text(SONG_BTN_X + SONG_BTN_W / 2.0f, SONG_BTN_Y0 + SONG_BTN_PITCH + 4, 0.4f, rgba(ink_on(t, t->bg_b), 0xFF),
                C2D_AlignCenter, app->lib_presets ? "SOUNDS" : "SAMPLES");
    if (app->lib_shot)  // (it goes onto a pad)
        ui_text(SONG_BTN_X + SONG_BTN_W / 2.0f, SONG_BTN_Y0 + SONG_BTN_PITCH + 14, 0.32f, rgba(ink_on(t, t->bg_b), 0xFF), C2D_AlignCenter, "FOR PAD %d", app->shot_sel + 1);
    for (int b = 0; b < 5; b++) {
        const float y = SONG_BTN_Y0 + b * SONG_BTN_PITCH;
        if (smp && !smp_labels[b]) continue;
        bool enabled = b == 0 || b == 4 || (b == 1) || ((b == 2 || b == 3) && has_sel);
        // colourful(): never a black or white face, whatever the theme.
        uint32_t face = !enabled ? t->card : colourful(t, b);
        sticker(SONG_BTN_X, y, SONG_BTN_W, SONG_BTN_H, face, false, 0);
        bool hold = smp ? b == 3 : (b == 3 || b == 4 || (b == 2 && app->song_dirty));
        ui_text(SONG_BTN_X + SONG_BTN_W / 2.0f, y + 2, 0.42f, rgba(ink_on(t, face), enabled ? 0xFF : 0x50), C2D_AlignCenter,
                "%s%s", smp ? smp_labels[b] : labels[b], hold && enabled ? " (hold)" : "");
        if (app->song_hold == b && app->song_hold_t > 0.0f)
            sh_rect(SONG_BTN_X + 2, y + SONG_BTN_H - 5, (SONG_BTN_W - 4) * app->song_hold_t, 3, rgba(ink_on(t, face), 0xFF));
    }
}

// --------------------------------------------------------- SEQ page ----

// A die sticker (five pips) that wobbles now and then to invite a tap.
static void draw_die(float x, float y, float w, uint32_t face) {
    const Theme *t = ui_theme();
    sticker(x, y, w, w > TAB_H ? TAB_H : w, face, false, 0);
    const float cx = x + w / 2.0f, cy = y + TAB_H / 2.0f, d = 4.0f;
    const float wob = ((s_frame / 7) % 40 == 0) ? 1.0f : 0.0f;
    const u32 pip = rgba(ink_on(t, face), 0xFF);
    const float px[5] = {-d, d, 0, -d, d}, py[5] = {-d, -d, 0, d, d};
    for (int i = 0; i < 5; i++) sh_circle(cx + px[i] + wob, cy + py[i] - wob, 1.5f, pip);
}

static void draw_transport(const AppState *app) {
    const Theme *t = ui_theme();
    const int offset = app->groove_view ? 2 : 0;
    const uint32_t riff = colourful(t, 1);
    sticker(SEQ_RIFF_X, TAB_Y, SEQ_RIFF_W, TAB_H, riff, app->groove_view, NULL);
    ui_text(SEQ_RIFF_X + SEQ_RIFF_W / 2.0f + offset, TAB_Y + 2 + offset, 0.36f,
            rgba(ink_on(t, riff), 0xFF), C2D_AlignCenter, "RIFFS");
    const SeqStatus *st = &app->seq;
    const u32 ink = rgba(t->ink, 0xFF);

    // Play / stop.
    uint32_t face = st->playing ? t->pal[3] : t->card;
    sticker(SEQ_PLAY_X, TAB_Y, SEQ_BTN_W, TAB_H, face, false, 0);
    float cx = SEQ_PLAY_X + SEQ_BTN_W / 2.0f, cy = TAB_Y + TAB_H / 2.0f;
    u32 icon = rgba(ink_on(t, face), 0xFF);
    if (st->playing)
        sh_rect(cx - 5, cy - 5, 10, 10, icon);
    else
        sh_tri(cx + 1, cy, 7, 0.0f, icon);

    // Record: blinks while armed.
    bool blink = st->recording && ((s_frame / 15) & 1);
    face = st->recording ? (blink ? t->pal[0] : t->card) : t->card;
    sticker(SEQ_REC_X, TAB_Y, SEQ_BTN_W, TAB_H, face, false, 0);
    cx = SEQ_REC_X + SEQ_BTN_W / 2.0f;
    sh_circle(cx, cy, 5.5f, st->recording ? rgba(blink ? ink_on(t, face) : t->pal[0], 0xFF) : ink);

    // Tempo.
    sticker(SEQ_BPM_DOWN_X, TAB_Y, SEQ_BPM_BTN_W, TAB_H, t->pal[1], false, 0);
    sh_rect(SEQ_BPM_DOWN_X + 4, cy - 1.5f, SEQ_BPM_BTN_W - 8, 3, rgba(ink_on(t, t->pal[1]), 0xFF));
    sh_card(SEQ_BPM_VALUE_X, TAB_Y, SEQ_BPM_VALUE_W, TAB_H, rgba(t->card, 0xFF), ink, 2);
    ui_text(SEQ_BPM_VALUE_X + SEQ_BPM_VALUE_W / 2.0f, TAB_Y + 0.5f, 0.42f, rgba(ink_on(t, t->card), 0xFF), C2D_AlignCenter, "%d",
            st->bpm);
    sticker(SEQ_BPM_UP_X, TAB_Y, SEQ_BPM_BTN_W, TAB_H, t->pal[1], false, 0);
    u32 plus = rgba(ink_on(t, t->pal[1]), 0xFF);
    sh_rect(SEQ_BPM_UP_X + 4, cy - 1.5f, SEQ_BPM_BTN_W - 8, 3, plus);
    sh_rect(SEQ_BPM_UP_X + SEQ_BPM_BTN_W / 2.0f - 1.5f, cy - 4, 3, 8, plus);

    // Clear: a cross. Dice: five pips.
    sticker(SEQ_CLEAR_X, TAB_Y, SEQ_CLEAR_W, TAB_H, t->card, false, 0);
    if (app->clear_hold_t > 0.0f)  // hold: undo
        sh_rect(SEQ_CLEAR_X + 1, TAB_Y + TAB_H - 3, (SEQ_CLEAR_W - 2) * (app->clear_hold_t > 1 ? 1 : app->clear_hold_t), 3,
                rgba(t->pal[0], 0xFF));
    sh_bar(SEQ_CLEAR_X + SEQ_CLEAR_W / 2.0f, cy, 12, 3, 0.785f, rgba(t->pal[0], 0xFF));
    sh_bar(SEQ_CLEAR_X + SEQ_CLEAR_W / 2.0f, cy, 12, 3, -0.785f, rgba(t->pal[0], 0xFF));
    draw_die(SEQ_DICE_X, TAB_Y, SEQ_DICE_W, t->pal[3]);
    if (app->rec_hold > 0)  // hold: QUANTIZE
        sh_rect(SEQ_REC_X + 1, TAB_Y + TAB_H - 3, (SEQ_BTN_W - 2) * app->rec_hold / 30.0f, 3, rgba(t->pal[0], 0xFF));
    if (app->dice_hold > 0)  // hold: the pattern library
        sh_rect(SEQ_DICE_X + 1, TAB_Y + TAB_H - 3, (SEQ_DICE_W - 2) * app->dice_hold / 30.0f, 3, rgba(t->pal[0], 0xFF));
}

// Is a note that started before `step` still held through it?
static bool synth_held(const SeqPattern *p, int part, int step) {
    for (int i = 0; i < p->count; i++)
        if (p->notes[i].part == part && p->notes[i].step < step && p->notes[i].step + p->notes[i].len > step) return true;
    return false;
}

static void draw_grid(const AppState *app) {
    const Theme *t = ui_theme();
    const SeqPattern *p = &app->pattern;
    const SeqStatus *st = &app->seq;
    const int shown = visible_cells(app, SEQ_STEPS);
    const float step_w = (float)(SEQ_STEPS * SEQ_CELL_W) / shown;
    const int off = visible_start(app, SEQ_STEPS);  // first visible step
    const u32 ink = rgba(t->ink, 0xFF);
    const float top = SEQ_SYNTH_Y - 3, bottom = SEQ_DRUM_Y + SEQ_LANES * SEQ_DRUM_PITCH + 1;

    sh_card(2, top, BOTTOM_W - 4, bottom - top, rgba(t->card, 0xFF), ink, 3);

    // Beat shading (every other group of four) and the playhead column.
    for (int s = 0; s < shown; s++) {
        float x = SEQ_GRID_X + s * step_w;
        if ((s / 4) & 1) sh_rect(x, top + 2, step_w, bottom - top - 4, rgba(t->ink, 0x12));
        if (st->playing && off + s == st->step) sh_rect(x, top + 2, step_w, bottom - top - 4, rgba(t->pal[0], 0x55));
    }

    // Row chips on the left: a squiggle for the synth, key motifs for drums.
    // The synth row belongs to the current part: its chip shows which (tap
    // to cycle).
    const uint32_t pc = part_rgb(t, app->part);
    sh_card(5, SEQ_SYNTH_Y, 15, SEQ_SYNTH_H, rgba(pc, 0xFF), ink, 1.5f);
    ui_text(12.5f, SEQ_SYNTH_Y - 0.5f, 0.42f, rgba(ink_on(t, pc), 0xFF), C2D_AlignCenter, "%d", app->part + 1);
    for (int lane = 0; lane < SEQ_LANES; lane++) {
        uint32_t face = t->pal[lane % THEME_PALETTE];
        float y = SEQ_DRUM_Y + lane * SEQ_DRUM_PITCH;
        sh_card(5, y, 15, SEQ_DRUM_H, rgba(face, 0xFF), ink, 0);
        Motif m = {0};
        m.kind = kKeyMotif[lane];
        m.x = 12.5f;
        m.y = y + SEQ_DRUM_H / 2.0f;
        m.size = 4.0f;
        m.angle = -1.5708f;
        m.rgb = ink_on(t, face);
        motif_draw(&m, 0, 1.0f, 0xFF, t->ink, 0);
    }

    // The cells you can tap: a dot in each (the hits cover theirs).
    const int cells = visible_cells(app, grid_cells());
    const float cw = (float)(SEQ_STEPS * SEQ_CELL_W) / cells, dot = cells > SEQ_STEPS ? 2 : 3;
    for (int lane = 0; lane < SEQ_LANES; lane++)
        for (int c = 0; c < cells; c++)
            sh_rect(SEQ_GRID_X + (c + 0.5f) * cw - dot / 2, SEQ_DRUM_Y + lane * SEQ_DRUM_PITCH + SEQ_DRUM_H / 2.0f - dot / 2, dot, dot,
                    rgba(t->ink, 0x40));

    for (int c = 0; c < shown; c++) {
        const int s = off + c;  // the pattern's step in this column
        const float x = SEQ_GRID_X + c * step_w;
        const bool head = st->playing && s == st->step;
        const float pop = head ? -2.0f : 0.0f;  // cells under the playhead lift off

        // Accent row: a small triangle that stands up on accented steps.
        if ((p->accents >> s) & 1ull)
            sh_tri(x + step_w / 2.0f, SEQ_ACC_Y + SEQ_ACC_H / 2.0f + 0.5f, 4.5f, -1.5708f, rgba(t->pal[0], 0xFF));
        else
            sh_rect(x + step_w / 2.0f - 3, SEQ_ACC_Y + SEQ_ACC_H / 2.0f, 6, 1, rgba(t->ink, 0x30));

        int pitches[8];
        int count = seq_notes_at(p, app->part, s, pitches, 8);
        if (count) {
            int low = pitches[0];
            for (int i = 1; i < count && i < 8; i++) low = pitches[i] < low ? pitches[i] : low;
            uint32_t face = colourful(t, 1);
            sh_card(x + 1 + pop, SEQ_SYNTH_Y + pop, step_w - 2, SEQ_SYNTH_H, rgba(face, 0xFF), ink, head ? 3 : 1.5f);
            ui_text(x + step_w / 2.0f + pop, SEQ_SYNTH_Y + 1.5f + pop, 0.34f, rgba(ink_on(t, face), 0xFF),
                    C2D_AlignCenter, "%s", kNoteNames[low % 12]);
            if (count > 1) sh_circle(x + step_w - 4 + pop, SEQ_SYNTH_Y + 3 + pop, 1.6f, ink);
        } else if (synth_held(p, app->part, s)) {  // a longer note started earlier is still sounding here
            sh_rect(x, SEQ_SYNTH_Y + SEQ_SYNTH_H / 2.0f - 1.5f, step_w, 3, rgba(colourful(t, 1), 0xFF));
        } else {
            sh_rect(x + 2, SEQ_SYNTH_Y + 2, step_w - 4, SEQ_SYNTH_H - 4, rgba(t->ink, 0x18));
        }

        for (int lane = 0; lane < SEQ_LANES; lane++) {
            float y = SEQ_DRUM_Y + lane * SEQ_DRUM_PITCH;
            int at[2], width[2];
            const int hits = drum_marks(s, lane, at, width);
            for (int k = 0; k < hits; k++)
                sh_card(x + 1 + pop + at[k] * step_w / 16.0f, y + pop, width[k] * step_w / 16.0f - 2, SEQ_DRUM_H,
                        rgba(t->pal[lane % THEME_PALETTE], 0xFF), ink, head ? 3 : 1.5f);
        }
    }
}

// Slot stickers A..H (filled ones are coloured; the playing one stands up;
// a queued one blinks), SONG, and the SWING strip.
static void draw_slots(const AppState *app) {
    const Theme *t = ui_theme();
    const SeqStatus *st = &app->seq;
    for (int i = 0; i < SEQ_SLOTS; i++) {
        const float x = SEQ_SLOT_X0 + i * SEQ_SLOT_PITCH;
        const bool cur = st->slot == i, used = (st->used >> i) & 1u;
        const bool queued = st->queued == i && ((s_frame / 8) & 1);
        uint32_t face = cur || queued ? t->pal[i % THEME_PALETTE] : used ? rgb_lerp(t->card, t->pal[i % THEME_PALETTE], 0.35f) : t->card;
        char label[2] = {(char)('A' + i), 0};
        sticker(x, SEQ_SLOT_Y, SEQ_SLOT_W, SEQ_SLOT_H, face, !cur, label);
        if (app->slot_hold == i && app->slot_hold_t > 0.0f)  // hold to copy here
            sh_rect(x + 1, SEQ_SLOT_Y + SEQ_SLOT_H - 3, (SEQ_SLOT_W - 2) * app->slot_hold_t, 3, rgba(ink_on(t, face), 0xFF));
    }
    sticker(SEQ_SONG_X, SEQ_SLOT_Y, SEQ_SONG_W, SEQ_SLOT_H, st->song ? t->pal[3] : t->card, !st->song, "SONG");
    if (app->song_btn_hold > 0)  // hold: open / close the SONG sheet
        sh_rect(SEQ_SONG_X + 1, SEQ_SLOT_Y + SEQ_SLOT_H - 3, (SEQ_SONG_W - 2) * app->song_btn_hold / 30.0f, 3,
                rgba(ink_on(t, st->song ? t->pal[3] : t->card), 0xFF));
    {   // GRID, ROLL or SHOTS: the one that's up
        const bool two = app->roll_view || app->lanes_view;
        const uint32_t f = app->lanes_view ? t->pal[4] : two ? t->pal[1] : t->card;
        const float o = two ? 0 : 2;
        sticker(SEQ_ROLL_X, SEQ_SLOT_Y, SEQ_ROLL_W, SEQ_SLOT_H, f, !two, 0);
        ui_text(SEQ_ROLL_X + SEQ_ROLL_W / 2.0f + o, SEQ_SLOT_Y + 1 + o, 0.36f, rgba(ink_on(t, f), 0xFF), C2D_AlignCenter, app->lanes_view ? "SHOT" : two ? "ROLL" : "GRID");
    }

    {   // BAR: which bar is on screen, of how many (tap: next; hold: length)
        const int bars = seq_bars(&app->pattern), playing_bar = st->playing ? st->step / SEQ_STEPS : -1;
        const uint32_t f = bars > 1 ? colourful(t, 2) : t->card;
        sticker(SEQ_BAR_X, SEQ_SLOT_Y, SEQ_BAR_W, SEQ_SLOT_H, f, false, 0);
        const u32 c = rgba(ink_on(t, f), 0xFF);
        ui_text(SEQ_BAR_X + SEQ_BAR_W / 2.0f, SEQ_SLOT_Y + 0.5f, app->seq_zoom ? 0.33f : 0.38f, c, C2D_AlignCenter,
                "%d%s/%d", app->bar_page + 1, app->seq_zoom ? (app->seq_second ? "b" : "a") : "", bars);
        for (int b = 0; b < bars; b++)  // one dot a bar; the playing one lit
            sh_rect(SEQ_BAR_X + SEQ_BAR_W / 2.0f - bars * 2.5f + b * 5 + 0.5f, SEQ_SLOT_Y + SEQ_SLOT_H - 4, 3, 2,
                    rgba(b == playing_bar ? t->pal[0] : t->ink, b == playing_bar ? 0xFF : 0x60));
        if (app->bar_hold > 0)
            sh_rect(SEQ_BAR_X + 1, SEQ_SLOT_Y + SEQ_SLOT_H - 2, (SEQ_BAR_W - 2) * app->bar_hold / 30.0f, 2, c);
    }

    sh_card(SEQ_SWING_X, SEQ_SLOT_Y, SEQ_SWING_W, SEQ_SLOT_H, rgba(t->card, 0xFF), rgba(t->ink, 0xFF), 2);
    float fill = (SEQ_SWING_W - 4) * st->swing / SEQ_SWING_MAX;
    sh_rect_pattern(SEQ_SWING_X + 2, SEQ_SLOT_Y + 2, fill, SEQ_SLOT_H - 4, rgba(t->pal[2], 0xFF), PAT_ZIGZAG,
                    rgba(t->ink, 0x40));
    ui_text(SEQ_SWING_X + SEQ_SWING_W / 2.0f, SEQ_SLOT_Y + 1, 0.38f, rgba(ink_on(t, t->card), 0xFF), C2D_AlignCenter,
            "SW %d%%", (int)(st->swing / SEQ_SWING_MAX * 100.0f + 0.5f));
}

// The piano roll: pitches up the side, steps across, notes as sticker bars
// as long as they sound.
static void draw_roll(const AppState *app) {
    const Theme *t = ui_theme();
    const SeqPattern *p = &app->pattern;
    const SeqStatus *st = &app->seq;
    const u32 ink = rgba(t->ink, 0xFF);
    const bool chrom = app->roll_chromatic;
    const float gx = ROLL_X0, gy = ROLL_Y0, gw = SEQ_STEPS * ROLL_CELL_W, gh = ROLL_ROWS * ROLL_ROW_H;
    const int rows = music_roll_rows(chrom);

    sh_card(2, ROLL_TOGGLE_Y - 2, BOTTOM_W - 4, gy + gh + 3 - (ROLL_TOGGLE_Y - 2), rgba(t->card, 0xFF), ink, 3);

    // Scale / chromatic toggle.
    uint32_t tf = chrom ? t->pal[0] : t->pal[1];
    sh_card(ROLL_TOGGLE_X, ROLL_TOGGLE_Y, ROLL_TOGGLE_W, ROLL_TOGGLE_H, rgba(tf, 0xFF), ink, 0);
    ui_text(ROLL_TOGGLE_X + ROLL_TOGGLE_W / 2.0f, ROLL_TOGGLE_Y - 1.5f, 0.34f, rgba(ink_on(t, tf), 0xFF), C2D_AlignCenter,
            chrom ? "#" : "C");
    for (int k = 0; k < PARTS; k++) {  // which part the roll edits
        const bool on = app->part == k, muted = (st->muted >> k) & 1u;
        const uint32_t f = on ? part_rgb(t, k) : t->card;
        const float px = ROLL_PART_X0 + k * ROLL_PART_PITCH;
        sh_card(px, ROLL_TOGGLE_Y, ROLL_PART_W, ROLL_TOGGLE_H, rgba(f, 0xFF), ink, on ? 1.5f : 0.0f);
        ui_text(px + ROLL_PART_W / 2.0f, ROLL_TOGGLE_Y - 1.5f, 0.34f, rgba(ink_on(t, f), muted ? 0x60 : 0xFF), C2D_AlignCenter,
                "%d", k + 1);
    }
    ui_text(ROLL_PART_X0 + PARTS * ROLL_PART_PITCH + 4, ROLL_TOGGLE_Y - 1, 0.32f, rgba(ink_on(t, t->card), 0x90), 0,
            "%s  |  tap add/remove, drag move/stretch", chrom ? "CHROMATIC" : "C MAJOR");

    // Rows: shading, and the keyboard strip with C labels.
    for (int r = 0; r < ROLL_ROWS; r++) {
        int abs_row = app->roll_scroll + r;
        if (abs_row >= rows) break;
        int pitch = music_roll_pitch(abs_row, chrom);
        float y = gy + (ROLL_ROWS - 1 - r) * ROLL_ROW_H;
        bool sharp = !music_in_scale(pitch);
        bool live = (app->live_pitch[pitch >> 3] >> (pitch & 7)) & 1u;
        if (r & 1) sh_rect(gx, y, gw, ROLL_ROW_H, rgba(t->ink, 0x0C));
        if (live) sh_rect(gx, y, gw, ROLL_ROW_H, rgba(part_rgb(t, app->part), 0x40));  // the row you're playing
        if (pitch % 12 == 0) sh_rect(gx, y + ROLL_ROW_H - 1, gw, 1, rgba(t->ink, 0x50));
        sh_rect(ROLL_KEYS_X, y, ROLL_KEYS_W, ROLL_ROW_H - 1,
                live ? rgba(part_rgb(t, app->part), 0xFF) : rgba(sharp ? t->ink : 0xFFFFFF, 0xFF));
        sh_rect(ROLL_KEYS_X, y + ROLL_ROW_H - 1, ROLL_KEYS_W, 1, rgba(t->ink, 0x60));
        if (pitch % 12 == 0)
            ui_text(ROLL_KEYS_X + 1, y - 2, 0.28f, rgba(t->ink, 0xFF), 0, "%s", music_note_name(pitch));
    }
    // Beat shading and the playhead.
    const int shown = visible_cells(app, SEQ_STEPS);
    const float step_w = (float)(SEQ_STEPS * ROLL_CELL_W) / shown;
    const int off = visible_start(app, SEQ_STEPS);  // first visible step
    for (int s2 = 0; s2 < shown; s2++) {
        float x = gx + s2 * step_w;
        if ((s2 / 4) & 1) sh_rect(x, gy, step_w, gh, rgba(t->ink, 0x0E));
        if (st->playing && off + s2 == st->step) sh_rect(x, gy, step_w, gh, rgba(t->pal[0], 0x40));
    }
    const int cells = visible_cells(app, grid_cells());  // (QUANTIZE's)
    for (int c = 0; c < cells; c++) sh_rect(gx + c * gw / cells, gy, 1, gh, rgba(t->ink, c % (grid_cells() / 4) == 0 ? 0x40 : 0x14));
    // Other parts' notes, faintly, to write against.
    for (int i = 0; i < p->count; i++) {
        const SeqRollNote *n = &p->notes[i];
        if (n->part == app->part) continue;
        int r = music_roll_row(n->pitch, chrom) - app->roll_scroll;
        if (r < 0 || r >= ROLL_ROWS) continue;
        if (n->step + n->len <= off || n->step >= off + shown) continue;  // not in this bar
        float x = gx + (n->step - off) * step_w + 1, y = gy + (ROLL_ROWS - 1 - r) * ROLL_ROW_H;
        const int late = seq_note_late(n->flags);  // starts part way into its step
        x += late * step_w / 16.0f;
        float w = (roll_note_end(n) - n->step * SEQ_SUB - late) * step_w / 16.0f - 2;
        if (x < gx) {
            w -= gx - x;
            x = gx;
        }
        if (x + w > gx + gw) w = gx + gw - x;
        sh_rect(x, y + 2, w, ROLL_ROW_H - 5, rgba(part_rgb(t, n->part), 0x55));
    }
    // This part's notes.
    for (int i = 0; i < p->count; i++) {
        const SeqRollNote *n = &p->notes[i];
        if (n->part != app->part) continue;
        int r = music_roll_row(n->pitch, chrom) - app->roll_scroll;
        if (r < 0 || r >= ROLL_ROWS) continue;
        if (n->step + n->len <= off || n->step >= off + shown) continue;  // not in this bar
        float x = gx + (n->step - off) * step_w + 1, y = gy + (ROLL_ROWS - 1 - r) * ROLL_ROW_H;
        const int late = seq_note_late(n->flags);  // starts part way into its step
        x += late * step_w / 16.0f;
        float w = (roll_note_end(n) - n->step * SEQ_SUB - late) * step_w / 16.0f - 2;
        if (x < gx) {  // started in an earlier bar
            w -= gx - x;
            x = gx;
        }
        bool over = x + w > gx + gw;  // runs past the bar: clip and mark it
        if (over) w = gx + gw - x;
        bool sounding = st->playing && st->step >= n->step && st->step < n->step + n->len;
        bool active = app->roll_active == i;
        uint32_t face = t->pal[(n->pitch / 12) % THEME_PALETTE];
        float lift = sounding ? -1.0f : 0.0f;
        sh_card(x + lift, y + lift, w, ROLL_ROW_H - 1, rgba(face, 0xFF), ink, active ? 2.5f : sounding ? 2.0f : 1.0f);
        if (over) sh_tri(gx + gw - 3, y + ROLL_ROW_H / 2.0f - 0.5f, 3, 0.0f, rgba(ink_on(t, face), 0xFF));
        if (!chrom && !music_in_scale(n->pitch))  // shown on the row below its pitch
            ui_text(x + 2 + lift, y - 2.5f + lift, 0.26f, rgba(ink_on(t, face), 0xFF), 0, "#");
        if (n->vel < 120)  // soft: washed out
            sh_rect(x + lift + 2, y + lift + 2, w - 4, ROLL_ROW_H - 5, rgba(t->card, 0x90));
        else if (n->vel > 200)  // loud: a bar along the top
            sh_rect(x + lift + 2, y + lift + 1.5f, w - 4, 1.5f, rgba(ink_on(t, face), 0xFF));
        if (n->flags & SEQ_NOTE_SLIDE)  // slides into the next note: a ramp off its end
            sh_quad(x + w - 1 + lift, y + ROLL_ROW_H - 2 + lift, x + w + 5 + lift, y + lift, x + w + 7 + lift, y + lift,
                    x + w + 1 + lift, y + ROLL_ROW_H - 2 + lift, ink);
    }
    // Scroll hints at the strip's ends.
    if (app->roll_scroll + ROLL_ROWS < rows) sh_tri(ROLL_KEYS_X + ROLL_KEYS_W / 2.0f, gy - 2, 3, -1.5708f, rgba(t->pal[2], 0xFF));
    if (app->roll_scroll > 0) sh_tri(ROLL_KEYS_X + ROLL_KEYS_W / 2.0f, gy + gh + 1, 3, 1.5708f, rgba(t->pal[2], 0xFF));
}

// The SONG sheet: the arrangement as stickers, the playing one filling up.
static void draw_arr(const AppState *app) {
    const Theme *t = ui_theme();
    const SeqArrangement *a = &app->arr;
    const u32 ink = rgba(t->ink, 0xFF);
    const bool sel_ok = app->arr_sel >= 0 && app->arr_sel < a->count;
    // Header: what happens at the end, where it is (or how long it is), who
    // plays in the picked row, DEL, and the way back.
    sticker(ARR_END_X, ARR_HEAD_Y, ARR_END_W, ARR_HEAD_H, a->loop ? t->pal[1] : t->pal[0], false,
            a->loop ? "LOOPS" : "ENDS");
    SongPos pos;
    const bool going = song_pos(&pos);
    const int now = (int)pos.secs, all = (int)(pos.total + 0.5f);
    const u32 on_bg = rgba(t->on_bg, 0xFF);
    const float tx = ARR_END_X + ARR_END_W + 5;
    if (going) ui_text(tx, ARR_HEAD_Y + 1, 0.36f, on_bg, 0, "%d:%02d/%d:%02d", now / 60, now % 60, all / 60, all % 60);
    else if (sel_ok) ui_text(tx, ARR_HEAD_Y + 1, 0.36f, on_bg, 0, "%d:%02d", all / 60, all % 60);
    else if (a->count) ui_text(tx, ARR_HEAD_Y + 1, 0.36f, on_bg, 0, "%d BARS, %d:%02d. tap a row to change it", pos.bars, all / 60, all % 60);
    if (sel_ok) {
        const uint16_t m = a->rows[app->arr_sel].mutes;
        for (int k = 0; k < ARR_WHO; k++) {
            const int tape = k - SEQ_ARR_TAPE;
            if (tape >= 0 && !app->tape.used[tape]) continue;
            const bool off = (m >> k) & 1u;
            const uint32_t f = off ? t->card : tape >= 0 ? t->pal[tape % THEME_PALETTE] : part_rgb(t, k);
            const char part[2] = {k < PARTS ? (char)('1' + k) : k == MIX_DRUMS ? 'D' : 'S', 0}, track[3] = {'T', (char)('1' + tape), 0};
            const float mx = ARR_MUTE_X0 + k * ARR_MUTE_PITCH;
            sticker(mx, ARR_HEAD_Y, ARR_MUTE_W, ARR_HEAD_H, f, off, 0);
            ui_text(mx + ARR_MUTE_W / 2.0f + (off ? 2 : 0), ARR_HEAD_Y + (off ? 3 : 1), tape >= 0 ? 0.33f : 0.4f, rgba(ink_on(t, f), 0xFF), C2D_AlignCenter, "%s",
                    tape >= 0 ? track : part);
            if (off) sh_rect(mx + 4, ARR_HEAD_Y + ARR_HEAD_H / 2.0f + 2, ARR_MUTE_W - 5, 1.5f, ink);  // struck out
        }
        sticker(ARR_DEL_X, ARR_HEAD_Y, ARR_DEL_W, ARR_HEAD_H, t->card, false, "DEL");
    } else if (a->count == 0) {
        ui_text(ARR_MUTE_X0 + 70, ARR_HEAD_Y + 1, 0.34f, on_bg, C2D_AlignCenter,
                "tap + to add a row");
    }
    sticker(GRV_CLOSE_X, ARR_HEAD_Y, GRV_CLOSE_W, ARR_HEAD_H, t->pal[0], false, "X");
    // The rows.
    for (int i = 0; i <= a->count && i < SEQ_ARR_ROWS; i++) {
        const float x = ARR_X0 + (i % ARR_COLS) * ARR_PITCH_X, y = ARR_Y0 + (i / ARR_COLS) * ARR_PITCH_Y;
        if (i == a->count) {  // the next free sticker: add a row
            sh_card(x, y, ARR_CELL_W, ARR_CELL_H, rgba(t->card, 0x90), rgba(t->ink, 0x80), 0);
            ui_text(x + ARR_CELL_W / 2.0f, y + 1, 0.55f, rgba(ink_on(t, t->card), 0xC0), C2D_AlignCenter, "+");
            break;
        }
        const SeqArrRow *r = &a->rows[i];
        const uint32_t face = t->pal[r->slot % THEME_PALETTE];
        const bool sel = i == app->arr_sel, playing = i == app->seq.arr_row;
        sticker(x, y, ARR_CELL_W, ARR_CELL_H, app->seq.arr_row >= 0 && !playing ? rgb_lerp(face, t->card, 0.45f) : face, false, 0);  // (the playing one stands out)
        if (playing) {  // fills as the row plays through its repeats
            const float f = (app->seq.arr_rep + (app->seq.step + 1) / (float)seq_len(&app->pattern)) / r->reps;
            sh_rect(x + 1, y + ARR_CELL_H - 5, (ARR_CELL_W - 2) * (f > 1 ? 1 : f), 4, rgba(ink_on(t, face), 0xFF));
        }
        const u32 txt = rgba(ink_on(t, face), 0xFF);
        ui_text(x + 4, y + 1, 0.5f, txt, 0, "%c", 'A' + r->slot);
        if (r->reps > 1) ui_text(x + ARR_CELL_W - 3, y + 3, 0.36f, txt, C2D_AlignRight, "x%d", r->reps);
        if (playing) sh_tri(x + 19, y + 7, 4, 0.0f, txt);
        for (int k = 0; k < MIX_STRIPS && !playing; k++)  // tiny dots: the parts dropped out of this row
            if ((r->mutes >> k) & 1u) sh_rect(x + 4 + k * 5, y + ARR_CELL_H - 8, 3, 3, rgba(t->ink, 0xC0));
        for (int k = 0; k < TAPE_TRACKS && !playing; k++)  // ...and lines: the tape's tracks that play in it
            if (app->tape.used[k] && !((r->mutes >> (SEQ_ARR_TAPE + k)) & 1u)) sh_rect(x + 4 + k * 7, y + ARR_CELL_H - 4, 6, 1.5f, txt);
        if (sel) {  // the picked row: a thick outline and a corner triangle
            const float ox = x - 3, oy = y - 3, ow = ARR_CELL_W + 6, oh = ARR_CELL_H + 6;
            sh_rect(ox, oy, ow, 2, ink);
            sh_rect(ox, oy + oh - 2, ow, 2, ink);
            sh_rect(ox, oy, 2, oh, ink);
            sh_rect(ox + ow - 2, oy, 2, oh, ink);
            sh_tri(x + ARR_CELL_W - 4, y + 4, 4, 1.5708f, ink);
        }
    }
}

// The library of ready-made patterns.
// The same cached dots are drawn on the 3DS and in the native phone sheet.
void ui_riff_preview(const RiffPreview *m, float x, float y, float w, float h, uint32_t colour) {
    const Theme *t = ui_theme();
    const uint32_t base = rgb_luma(t->ink) < 0.3f ? t->ink : 0x171334;
    const uint32_t bright = rgb_luma(colour) < 0.45f ? rgb_lerp(colour, 0xFFFFFF, 0.42f) : colour;
    const float dx = w / m->width, dy = h / RIFF_ROWS;
    sh_rect(x, y, w, h, rgba(base, 0xFF));
    for (int s = 0; s < m->width; s++) {
        const float x0 = x + roundf(dx * s), x1 = x + roundf(dx * (s + 1));
        if (s % 4 == 0) sh_rect(x0, y, 1, h, rgba(0xFFFFFF, s % 16 == 0 ? 0x55 : 0x25));
        for (int k = 0; k < RIFF_ROWS; k++) {
            if (!(m->dots[s] & (1 << k))) continue;
            const float y0 = y + roundf(dy * (RIFF_ROWS - 1 - k));
            const bool sustain = s + 1 < m->width && (m->held[s + 1] & (1 << k));
            sh_rect(x0, y0, fmaxf(1, x1 - x0 - (sustain ? 0 : 1)), fmaxf(1, floorf(dy)), rgba(bright, 0xFF));
        }
    }
}

static void draw_grooves(void) {
    const Theme *t = ui_theme();
    sh_rect(0, RIFF_Y, BOTTOM_W, BOTTOM_H - RIFF_Y, rgba(t->bg_a, 0xE0));
    RiffLayout layout;
    riffs_layout(&layout, true);
    for (int i = 0; i < layout.count; i++) {
        const RiffCell *b = &layout.cells[i];
        const bool label = b->action == RF_LABEL;
        const bool filter = b->action >= RF_KIND && b->action < RF_PICK;
        const bool accent = b->selected || b->action == RF_NAME || b->action == RF_SAVE ||
                            b->action == RF_REPLACE || b->action == RF_CLOSE || b->action == RF_BACK;
        const uint32_t hue = label ? t->on_bg : colourful(t, b->colour);
        const uint32_t face = accent ? hue : t->card;
        const uint32_t ink = label ? t->on_bg : ink_on(t, face);
        const float o = b->selected && !filter ? 2 : 0, x = b->x + o, y = RIFF_Y + b->y + o;
        const float cx = x + b->w / 2.0f, cy = y + b->h / 2.0f;
        if (filter) {
            // A flat strip for category filters, raised stickers for destinations.
            sh_rect(x, y, b->w, b->h, rgba(b->selected ? hue : t->on_bg, b->selected ? 0xFF : 0x16));
            if (b->selected) sh_rect(x, y + b->h - 2, b->w, 2, rgba(ink, 0xFF));
            ui_fit_label(cx, cy - 1, b->w - 4, 0.38f, rgba(b->selected ? ink : t->on_bg, 0xFF), C2D_AlignCenter, b->label);
            continue;
        }
        if (!label) sticker(b->x, RIFF_Y + b->y, b->w, b->h, face, b->selected, NULL);
        if (b->preview) {
            const float meta = fminf(67, 5 + strlen(b->detail) * 5.3f);
            ui_fit_label(x + 5, y + 8, b->w - 12 - meta, 0.4f, rgba(ink, 0xFF), 0, b->label);
            ui_fit_label(x + b->w - 5, y + 8, meta, 0.32f, rgba(ink, 0xD8), C2D_AlignRight, b->detail);
            ui_riff_preview(b->preview, x + 4, y + 16, b->w - 8, 14, hue);
        } else if (b->detail[0]) {
            if (!b->selected) sh_rect(x + 3, y + 3, 3, b->h - 6, rgba(hue, 0xFF));
            ui_fit_label(cx + 1, y + 8, b->w - 12, 0.4f, rgba(ink, 0xFF), C2D_AlignCenter, b->label);
            ui_fit_label(cx + 1, y + 22, b->w - 12, 0.35f, rgba(ink, 0xE8), C2D_AlignCenter, b->detail);
        } else {
            ui_fit_label(cx, cy, b->w - 6, label ? 0.37f : 0.41f, rgba(ink, 0xFF), C2D_AlignCenter, b->label);
        }
    }
}

static void draw_quant(const AppState *app) {
    const Theme *t = ui_theme();
    static const char *const kWhat[SEQ_Q_COUNT] = {"exactly as you play it",          "32nd notes: fast rolls",  "16th triplets",
                                                   "16th notes: a step of the grid", "8th triplets: a swung feel", "8th notes", "on the beat"};
    const int q = seq_quantize();
    const u32 on_bg = rgba(t->on_bg, 0xFF);
    ui_text(QNT_X0 + 2, GRV_HEAD_Y, 0.42f, on_bg, 0, "QUANTIZE: THE GRID FOR WHAT YOU PLAY AND DRAW");
    sticker(GRV_CLOSE_X, GRV_HEAD_Y, GRV_CLOSE_W, GRV_HEAD_H, t->pal[0], false, "X");
    for (int k = 0; k < SEQ_Q_COUNT; k++)
        sticker(QNT_X0 + k * QNT_PITCH, QNT_Y, QNT_W, QNT_H, k == q ? colourful(t, 1) : t->card, k == q, quantize_name(k));
    ui_text(QNT_X0 + 2, QNT_Y + QNT_H + 5, 0.45f, on_bg, 0, "%s", kWhat[q]);
    char label[16];
    snprintf(label, sizeof(label), "TIDY PART %c", (char)('1' + app->part));
    const char *const what[3] = {label, "TIDY DRUMS", "TIDY SHOTS"};
    ui_text(QNT_X0 + 2, QNT_TIDY_Y - 14, 0.4f, on_bg, 0, "What's there already, onto the grid now:");
    for (int k = 0; k < 3; k++)
        sticker(QNT_X0 + k * QNT_TIDY_PITCH, QNT_TIDY_Y, QNT_TIDY_W, QNT_TIDY_H, q ? part_rgb(t, k ? PARTS + k - 1 : app->part) : t->card, false, what[k]);
}

// ----------------------------------------------------------- SHOTS ----

static uint32_t shot_rgb(const Theme *t, int k) { return colourful(t, k + k / 2); }

// Pad k's waveform, from a to b of its sample (0..1).
static void draw_shot_wave(const AppState *app, int k, float a, float b, float x, float y, float w, float h, u32 c) {
    for (float i = 0; i < w; i += 2) {
        const float at = a + (b - a) * i / w, v = app->shot_wave[k][(int)(at * (SAMPLER_OVERVIEW - 0.01f))] * h;
        sh_rect(x + i, y + (h - (v < 1 ? 1 : v)) / 2, 1, v < 1 ? 1 : v, c);
    }
}

// The SHOTS track: a lane for each pad, what's on it as long as it sounds.
static void draw_lanes(const AppState *app) {
    const Theme *t = ui_theme();
    const SeqStatus *st = &app->seq;
    const u32 ink = rgba(t->ink, 0xFF);
    const int shown = visible_cells(app, SEQ_STEPS);
    const float step_w = (float)(SEQ_STEPS * SEQ_CELL_W) / shown;
    const int off = visible_start(app, SEQ_STEPS), len = seq_len(&app->pattern);
    const float top = LANE_Y - 3, h = SHOT_PADS * LANE_PITCH + 4, right = SEQ_GRID_X + SEQ_STEPS * SEQ_CELL_W;
    sh_card(2, top, BOTTOM_W - 4, h, rgba(t->card, 0xFF), ink, 3);
    for (int s = 0; s < shown; s++) {
        const float x = SEQ_GRID_X + s * step_w;
        if ((s / 4) & 1) sh_rect(x, top + 2, step_w, h - 4, rgba(t->ink, 0x12));
        if (st->playing && off + s == st->step) sh_rect(x, top + 2, step_w, h - 4, rgba(t->pal[0], 0x55));
    }
    for (int k = 0; k < SHOT_PADS; k++) {
        const float y = LANE_Y + k * LANE_PITCH;
        const uint32_t col = shot_rgb(t, k), face = shot_full(k) ? col : t->card;
        const bool on = app->shot_now[k] >= 0.0f;
        sh_card(5, y, 15, LANE_H - 1, rgba(face, 0xFF), ink, app->shot_sel == k ? 0 : 1.5f);
        if (app->shot_sel == k) sh_rect(5, y + LANE_H - 3, 15, 2, ink);  // (the one picked)
        ui_text(12.5f, y - 1, 0.4f, rgba(ink_on(t, face), 0xFF), C2D_AlignCenter, "%d", k + 1);
        if (!shot_full(k)) {
            ui_text(SEQ_GRID_X + 4, y, 0.34f, rgba(ink_on(t, t->card), 0x80), 0, "empty: tap to put a sample on it");
            continue;
        }
        for (int s = 0; s < shown; s++)
            sh_rect(SEQ_GRID_X + (s + 0.5f) * step_w - 1.5f, y + LANE_H / 2.0f - 1.5f, 3, 3, rgba(t->ink, 0x30));
        const ShotPad *p = &app->shot[k];
        const float all = shot_length(k);
        bool any = false;
        for (int s = 0; s < len; s++) {
            const int start = shot_starts(s, k);
            if (start < 0) continue;
            const float steps = shot_sounds(k, start), at = (float)start / SEQ_SUB - off;
            if (at + steps <= 0 || at >= shown) continue;
            any = true;
            float x0 = SEQ_GRID_X + at * step_w + 1, x1 = x0 + steps * step_w - 2;
            const bool cut = steps < all - 0.05f && x1 <= right;
            if (x1 < x0 + 7) x1 = x0 + 7;
            const float l = x0 < SEQ_GRID_X ? SEQ_GRID_X : x0, r = x1 > right ? right : x1;
            const bool now = on && st->playing && st->step >= s && st->step < s + steps;
            const uint32_t f = now ? rgb_lerp(col, 0xFFFFFF, 0.45f) : col;
            sh_card(l, y, r - l, LANE_H - 1, rgba(f, 0xFF), ink, now ? 2.5f : 1.5f);
            // The name if there's room for it, then the waveform.
            float in = l + 3;
            const int letters = (int)strlen(p->name);
            if (r - l > letters * 6 + 8) {
                ui_text(in, y, 0.32f, rgba(ink_on(t, f), 0xFF), 0, "%s", p->name);
                in += letters * 6 + 3;
            }
            const float w0 = x0 + 2, span = steps * step_w - 5;  // (all of it, on screen or not)
            if (r - 3 > in && span > 4) {
                const float per = (p->end - p->start) * steps / all / span;
                draw_shot_wave(app, k, p->start + (in - w0) * per, p->start + (r - 3 - w0) * per, in, y + 2, r - 3 - in, LANE_H - 5, rgba(ink_on(t, f), 0xA0));
            }
            if (cut) sh_rect(r - 3, y + 1, 3, LANE_H - 3, ink);  // another one cuts it off here
        }
        if (!any) ui_text(SEQ_GRID_X + 4, y, 0.34f, rgba(ink_on(t, t->card), 0xA0), 0, "%s", p->name);
    }
}

static void draw_shots_view(const AppState *app) {
    const Theme *t = ui_theme();
    const u32 ink = rgba(t->ink, 0xFF);
    const int sel = app->shot_sel;
    const ShotPad *p = &app->shot[sel];
    const bool full = shot_full(sel);
    const uint32_t col = shot_rgb(t, sel);
    // REC, LIB, SPLIT, NAME, WIPE.
    static const char *const kBtn[6] = {"REC", "LIB", "SPLIT", "NAME", "WIPE", "FIT"};
    for (int b = 0; b < 6; b++) {
        const float x = SHT_BTN_X0 + b * SHT_BTN_PITCH;
        const bool can = b == 0 ? app->mic_ok : b == 1 || full, down = b == 0 ? app->mic_rec : b == 2 && app->shot_splitting;
        const uint32_t f = !can ? t->card : b == 0 ? (app->mic_rec && ((s_frame / 8) & 1) ? t->card : t->pal[0]) : colourful(t, b);
        sticker(x, SHT_HEAD_Y, SHT_BTN_W, SHT_HEAD_H, f, down, 0);
        const float o = down ? 2 : 0;
        ui_text(x + SHT_BTN_W / 2.0f + o, SHT_HEAD_Y + 0.5f + o, 0.34f, rgba(ink_on(t, f), can ? 0xFF : 0x60), C2D_AlignCenter, "%s", b == 0 && !app->mic_ok ? "N/A" : kBtn[b]);
        if (b == 4 && app->shot_wipe_t > 0) sh_rect(x + 1, SHT_HEAD_Y + SHT_HEAD_H - 3, (SHT_BTN_W - 2) * app->shot_wipe_t, 3, rgba(ink_on(t, f), 0xFF));
    }
    // The pads, and the key that plays each.
    for (int k = 0; k < SHOT_PADS; k++) {
        const float x = SHT_PAD_X0 + k % 4 * SHT_PAD_PITCH_X, y = SHT_PAD_Y0 + k / 4 * SHT_PAD_PITCH_Y;
        const bool on = k == sel, hit = app->shot_now[k] >= 0;
        const uint32_t pal = shot_rgb(t, k), f = !shot_full(k) ? t->card : hit ? rgb_lerp(pal, 0xFFFFFF, 0.5f) : on ? pal : rgb_lerp(t->card, pal, 0.35f);
        sh_card(x, y, SHT_PAD_W, SHT_PAD_H, rgba(f, 0xFF), ink, on ? 0 : 2);
        if (on) sh_rect(x, y + SHT_PAD_H - 2, SHT_PAD_W, 2, ink);
        ui_text(x + SHT_PAD_W / 2.0f, y + 1, 0.3f, rgba(ink_on(t, f), shot_full(k) ? 0xFF : 0x70), C2D_AlignCenter, "%.8s", shot_full(k) ? app->shot[k].name : "EMPTY");
        if (hit) sh_rect(x + 2, y + SHT_PAD_H - 4, (SHT_PAD_W - 4) * app->shot_now[k], 2, ink);
    }
    // The sample; or what to do about there being none.
    const float x0 = SHT_WAVE_X, y0 = SHT_WAVE_Y, w = SHT_WAVE_W, h = SHT_WAVE_H;
    sh_card(x0 - 2, y0 - 2, w + 4, h + 4, rgba(t->bg_a, 0xFF), ink, 0);
    const u32 on_bg = rgba(ink_on(t, t->bg_a), 0xFF);
    if (app->mic_rec) {
        ui_text(x0 + w / 2, y0 + 3, 0.42f, on_bg, C2D_AlignCenter, "LISTENING: %.1f OF %d SECONDS", app->mic_secs, SHOT_SECONDS);
        sh_rect(x0 + 8, y0 + 21, w - 16, 8, rgba(t->ink, 0x30));
        sh_rect(x0 + 8, y0 + 21, (w - 16) * (app->mic_level > 1 ? 1 : app->mic_level), 8, rgba(t->pal[0], 0xFF));
        return;
    }
    if (!full) {
        ui_text(x0 + w / 2, y0 + 3, 0.42f, on_bg, C2D_AlignCenter, "PAD %d IS EMPTY", sel + 1);
        ui_text(x0 + w / 2, y0 + 19, 0.34f, on_bg, C2D_AlignCenter, "hold REC and make a noise, or LIB");
        return;
    }
    if (app->shot_splitting) {
        ui_text(x0 + 3, y0 + 10, 0.34f, on_bg, 0, "CUT INTO");
        for (int i = 0; i < 3; i++) {
            const char n[2] = {"248"[i], 0};
            sticker(x0 + 58 + i * 44, y0 + 8, 38, 18, colourful(t, 1 + i), false, n);
        }
        ui_text(x0 + w / 2, y0 + h + 2, 0.32f, rgba(ink_on(t, t->card), 0xFF), C2D_AlignCenter, "a piece here, the rest on empty pads");
    } else {
        const float sx = x0 + p->start * w, ex = x0 + p->end * w, at = app->shot_now[sel];
        sh_rect(sx, y0, ex - sx, h, rgba(col, 0x60));
        draw_shot_wave(app, sel, 0, 1, x0, y0 + 2, w, h - 4, rgba(ink_on(t, t->bg_a), 0xE0));
        sh_rect(x0, y0, sx - x0, h, rgba(t->bg_a, 0xA0));
        sh_rect(ex, y0, x0 + w - ex, h, rgba(t->bg_a, 0xA0));
        if (at >= 0) sh_rect(sx + (ex - sx) * at, y0 - 1, 2, h + 2, rgba(t->pal[0], 0xFF));
        for (int e = 0; e < 2; e++) {
            const float hx = e ? ex : sx;
            const bool grab = app->shot_grab == 1 + e;
            const uint32_t c = e ? t->pal[0] : t->pal[3];
            const float gw = grab ? 18 : 15, gx = e ? hx - gw : hx;  // grips point inwards
            sh_rect(hx - 1, y0 - 2, 2, h + 4, rgba(c, 0xFF));
            sh_card(gx, y0 + h + 2, gw, SHT_GRIP_H, rgba(c, 0xFF), ink, grab ? 0 : 1.5f);
            ui_text(gx + gw / 2, y0 + h + 1, 0.32f, rgba(ink_on(t, c), 0xFF), C2D_AlignCenter, e ? "E" : "S");
        }
        const float steps = shot_length(sel);
        if (ex - sx > 130)
            ui_text((sx + ex) / 2, y0 + h + 2, 0.32f, rgba(ink_on(t, t->card), 0xFF), C2D_AlignCenter, "%.1fs = %.2g BAR%s", steps * 15 / app->seq.bpm, steps / SEQ_STEPS,
                    steps > SEQ_STEPS ? "S" : "");
    }
    // TUNE, LEVEL, and whether it cuts the others off.
    for (int s = 0; s < 2; s++) {
        const float x = s ? SHT_LEVEL_X : SHT_TUNE_X, v = s ? p->level : 0.5f + p->tune / (2.0f * SHOT_TUNE_MAX), iw = SHT_SLIDER_W - 3;
        const uint32_t c = colourful(t, 1 + s);
        const u32 txt = rgba(ink_on(t, t->card), 0xFF);
        sh_card(x, SHT_LOW_Y, SHT_SLIDER_W, SHT_LOW_H, rgba(t->card, 0xFF), ink, app->shot_grab == 3 + s ? 0 : 1.5f);
        const float a = s ? 0 : fminf(0.5f, v), b = s ? v : fmaxf(0.5f, v);  // (TUNE fills from the middle)
        sh_rect(x + 1.5f + iw * a, SHT_LOW_Y + 1.5f, iw * (b - a), SHT_LOW_H - 3, rgba(c, 0xFF));
        if (!s) sh_rect(x + SHT_SLIDER_W / 2.0f - 0.5f, SHT_LOW_Y + 1, 1, SHT_LOW_H - 2, rgba(t->ink, 0x80));
        ui_text(x + 4, SHT_LOW_Y - 0.5f, 0.3f, txt, 0, s ? "LEVEL" : "TUNE");
        if (s) ui_text(x + SHT_SLIDER_W - 3, SHT_LOW_Y - 0.5f, 0.3f, txt, C2D_AlignRight, "%d%%", (int)(p->level * 100 + 0.5f));
        else ui_text(x + SHT_SLIDER_W - 3, SHT_LOW_Y - 0.5f, 0.3f, txt, C2D_AlignRight, "%+d", p->tune);
    }
    const uint32_t of = p->over ? t->card : colourful(t, 3);
    sticker(SHT_OVER_X, SHT_LOW_Y, SHT_OVER_W, SHT_LOW_H, of, false, 0);
    ui_text(SHT_OVER_X + SHT_OVER_W / 2.0f, SHT_LOW_Y - 0.5f, 0.3f, rgba(ink_on(t, of), 0xFF), C2D_AlignCenter, p->over ? "PLAYS OVER" : "CUTS OTHERS");
}

static void draw_seq_page(const AppState *app) {
    draw_transport(app);
    if (app->groove_view) {
        draw_grooves();
        return;
    }
    if (app->quant_view)
        draw_quant(app);
    else if (app->arr_view)
        draw_arr(app);
    else if (app->roll_view)
        draw_roll(app);
    else if (app->lanes_view)
        draw_lanes(app);
    else
        draw_grid(app);
    draw_slots(app);
}

// ------------------------------------------------------- SYNTH page ----

// A sound's mascot: its motif with googly eyes, squishing on every note.
static void draw_mascot(int sound, float x, float y, float size, float look_x, float look_y, uint32_t rgb, bool still) {
    const Theme *t = ui_theme();
    const Sound *s = sound_get(sound);
    float squish = still ? 1.0f : 1.0f + ui_bump() * 0.25f;
    Motif m = {0};
    m.kind = s->motif;
    m.x = x;
    m.y = y;
    m.size = size * squish;
    m.angle = -1.5708f + sinf(s_frame * 0.05f + sound) * 0.15f;
    m.rgb = rgb;
    m.seed = (uint32_t)sound * 31u + 7u;
    motif_draw(&m, 0, 1.0f, 0xFF, t->ink, 2.0f);
    bool blink = !still && mascot_blink(s_frame, sound);
    sh_eyes(x, y - size * 0.05f, size * 0.22f, look_x, look_y, blink, rgba(t->ink, 0xFF));
}

static void draw_instruments(const AppState *app, bool cache, bool selected_only) {
    const Theme *t = ui_theme();
    const int page = app->syn_page;
    for (int slot = 0; slot < SOUNDS_PER_PAGE; slot++) {
        const int i = page * SOUNDS_PER_PAGE + slot;
        if (i >= sound_count()) break;
        const bool on = app->sound == i;
        if ((cache && on) || (selected_only && !on)) continue;
        const float x = SYN_TILE_X0 + (slot % SYN_TILE_COLS) * SYN_TILE_PITCH_X;
        const float y = (cache ? 4 : SYN_TILE_Y0) + (slot / SYN_TILE_COLS) * SYN_TILE_PITCH_Y;
        const uint32_t face = on ? t->pal[i % THEME_PALETTE] : t->card;
        sh_card(x, y, SYN_TILE_W, SYN_TILE_H, rgba(face, 0xFF), rgba(t->ink, 0xFF), on ? 3.0f : 1.5f);
        uint32_t body = on ? t->card : t->pal[i % THEME_PALETTE];
        float bob = on ? sinf(s_frame * 0.15f) * 1.2f : 0.0f;
        draw_mascot(i, x + 10, y + SYN_TILE_H / 2.0f + bob, on ? 6.5f : 5.5f, 0, 0, body, cache);
        ui_text(x + 32, y + 1.5f, 0.34f, rgba(ink_on(t, face), 0xFF), C2D_AlignCenter, "%s", sound_get(i)->tag);
    }
}

static void draw_sound_tiles(const AppState *app) {
    const Theme *t = ui_theme();
    const int page = app->syn_page;
    bool cached = false;
#ifdef __3DS__
    if (s_live_pad && s_knobs.tiles && s_knobs.theme == t && s_knobs.page == page) {
        const Tex3DS_SubTexture tile = {KNOB_TEX, KNOB_TEX, 0, 0, 1, 1};
        cached = C2D_DrawImageAt((C2D_Image){&s_knobs.texture, &tile}, 0, TILE_OFFSET, 0.5f, NULL, -1, -1);
    }
#endif
    draw_instruments(app, false, cached);
    // The PAGE tile: which page, and an arrow to the next. A dot if the
    // sound playing is on the other page.
    {
        const float x = SYN_TILE_X0 + (SYN_PAGE_SLOT % SYN_TILE_COLS) * SYN_TILE_PITCH_X;
        const float y = SYN_TILE_Y0 + (SYN_PAGE_SLOT / SYN_TILE_COLS) * SYN_TILE_PITCH_Y;
        const uint32_t f = colourful(t, 1);
        sticker(x, y, SYN_TILE_W, SYN_TILE_H, f, false, 0);
        const u32 c = rgba(ink_on(t, f), 0xFF);
        ui_text(x + 20, y + 1.5f, 0.34f, c, C2D_AlignCenter, "%d/%d", page + 1, ui_sound_pages());
        sh_tri(x + SYN_TILE_W - 9, y + SYN_TILE_H / 2.0f, 4.5f, 0.0f, c);
        if (app->sound / SOUNDS_PER_PAGE != page) sh_rect(x + 3, y + 3, 3, 3, c);
    }
    // EDIT | KIT | SHOTS | PRESET along the bottom.
    const PartEdit *pe = &app->parts[app->part].pe;
    const uint32_t ef = app->edit_view ? t->pal[0] : colourful(t, 2);
    sticker(SYN_TILE_X0, SYN_EDIT_Y, SYN_EDIT_W, SYN_TILE_H, ef, app->edit_view, 0);
    const float o = app->edit_view ? 2.0f : 0.0f;
    ui_text(SYN_TILE_X0 + SYN_EDIT_W / 2.0f + o, SYN_EDIT_Y + 2 + o, 0.3f, rgba(ink_on(t, ef), 0xFF), C2D_AlignCenter,
            pe->cur.set ? "EDIT*" : "EDIT");
    const uint32_t kf = app->kit_view ? t->pal[0] : colourful(t, 3);
    sticker(SYN_KIT_X, SYN_EDIT_Y, SYN_KIT_W, SYN_TILE_H, kf, app->kit_view, 0);
    const float ko = app->kit_view ? 2.0f : 0.0f;
    ui_text(SYN_KIT_X + SYN_KIT_W / 2.0f + ko, SYN_EDIT_Y + 2 + ko, 0.3f, rgba(ink_on(t, kf), 0xFF), C2D_AlignCenter,
            app->kit.edited ? "KIT*" : "KIT");
    const uint32_t sf = app->shots_view ? t->pal[0] : part_rgb(t, MIX_SHOTS);
    const float so = app->shots_view ? 2.0f : 0.0f;
    sticker(SYN_SHOTS_X, SYN_EDIT_Y, SYN_SHOTS_W, SYN_TILE_H, sf, app->shots_view, 0);
    ui_text(SYN_SHOTS_X + SYN_SHOTS_W / 2.0f + so, SYN_EDIT_Y + 2 + so, 0.3f, rgba(ink_on(t, sf), 0xFF), C2D_AlignCenter, "SHOTS");
    const uint32_t pf = colourful(t, 4);
    sticker(SYN_PRESET_X, SYN_EDIT_Y, SYN_PRESET_W, SYN_TILE_H, pf, false, 0);
    sh_floppy(SYN_PRESET_X + SYN_PRESET_W / 2.0f - 6, SYN_EDIT_Y + 2.5f, 12, rgba(t->pal[1], 0xFF), rgba(t->card, 0xFF),
              rgba(t->ink, 0xFF));
}

// ------------------------------------------------------------- KIT ----

static void kit_arrow(float x, float y, float h, bool left, uint32_t col) {
    const Theme *t = ui_theme();
    sticker(x, y, KIT_ARROW_W, h, col, false, 0);
    sh_tri(x + KIT_ARROW_W / 2.0f, y + h / 2.0f, 4.5f, left ? 3.14159f : 0.0f, rgba(ink_on(t, col), 0xFF));
}

static void draw_kit_view(const AppState *app) {
    const Theme *t = ui_theme();
    const DrumKit *k = &app->kit;
    // The kit.
    kit_arrow(KIT_PREV_X, KIT_HEAD_Y, KIT_HEAD_H, true, colourful(t, 1));
    kit_arrow(KIT_NEXT_X, KIT_HEAD_Y, KIT_HEAD_H, false, colourful(t, 1));
    const uint32_t nf = colourful(t, 4);
    sh_card(KIT_NAME_X, KIT_HEAD_Y, KIT_NAME_W, KIT_HEAD_H, rgba(nf, 0xFF), rgba(t->ink, 0xFF), 1.5f);
    ui_text(KIT_NAME_X + KIT_NAME_W / 2.0f, KIT_HEAD_Y + 1, 0.4f, rgba(ink_on(t, nf), 0xFF), C2D_AlignCenter, "%s%s",
            drum_kit_name(k->kit), k->edited ? " (YOURS)" : "");
    // The lanes: the picked one stands out; a lane being hit flashes.
    for (int l = 0; l < DRUM_LANES; l++) {
        const float x = KIT_LANE_X0 + (l % 2) * KIT_LANE_PITCH_X, y = KIT_LANE_Y0 + (l / 2) * KIT_LANE_PITCH_Y;
        const bool on = app->kit_lane == l, hit = app->drum_flash[l] > 0;
        const uint32_t face = hit ? t->pal[0] : on ? part_rgb(t, l % PARTS) : t->card;
        sh_card(x, y, KIT_LANE_W, KIT_LANE_H, rgba(face, 0xFF), rgba(t->ink, 0xFF), on ? 2.5f : 1.0f);
        const u32 c = rgba(ink_on(t, face), 0xFF);
        ui_text(x + 4, y + 1, 0.32f, c, 0, "%s", drum_lane_name(l));
        ui_text(x + KIT_LANE_W - 4, y + 1, 0.3f, rgba(ink_on(t, face), 0xB0), C2D_AlignRight, "%.11s",
                drum_lane_sample_name(k, l));
        if ((k->edited >> l) & 1u) sh_rect(x + 2, y + KIT_LANE_H - 3, 4, 2, c);  // changed from the stock kit
    }
    // The picked lane: its sample, SMPL, TUNE and LEVEL.
    const int l = app->kit_lane;
    kit_arrow(KIT_PREV_X, KIT_SMP_Y, KIT_SMP_H, true, colourful(t, 2));
    kit_arrow(KIT_SNEXT_X, KIT_SMP_Y, KIT_SMP_H, false, colourful(t, 2));
    sh_card(KIT_SNAME_X, KIT_SMP_Y, KIT_SNAME_W, KIT_SMP_H, rgba(t->card, 0xFF), rgba(t->ink, 0xFF), 1.0f);
    const u32 ic = rgba(ink_on(t, t->card), 0xFF);
    ui_text(KIT_SNAME_X + 3, KIT_SMP_Y + 0.5f, 0.3f, ic, 0, "%s", drum_lane_sample_name(k, l));
    ui_text(KIT_SNAME_X + KIT_SNAME_W - 3, KIT_SMP_Y + 0.5f, 0.26f, rgba(ink_on(t, t->card), 0x90), C2D_AlignRight, "%.10s",
            drum_lane_bank_name(k, l));
    sticker(KIT_MIC_X, KIT_SMP_Y, KIT_MIC_W, KIT_SMP_H, colourful(t, 0), false, 0);
    ui_text(KIT_MIC_X + KIT_MIC_W / 2.0f, KIT_SMP_Y + 0.5f, 0.32f, rgba(ink_on(t, colourful(t, 0)), 0xFF), C2D_AlignCenter,
            "SMPL");
    for (int s = 0; s < 2; s++) {
        const float x = s ? KIT_LEVEL_X : KIT_TUNE_X;
        const float v = s ? k->lane[l].level / (float)DRUM_LEVEL_MAX : (k->lane[l].tune + DRUM_TUNE_MAX) / (2.0f * DRUM_TUNE_MAX);
        const uint32_t col = colourful(t, 1 + s);
        sh_card(x, KIT_SLIDER_Y, KIT_SLIDER_W, KIT_SLIDER_H, rgba(t->card, 0xFF), rgba(t->ink, 0xFF),
                app->kit_grab == 1 + s ? 0 : 1.5f);
        if (s) {
            sh_rect(x + 1.5f, KIT_SLIDER_Y + 1.5f, (KIT_SLIDER_W - 3) * v, KIT_SLIDER_H - 3, rgba(col, 0xFF));
        } else {  // TUNE fills from the middle
            const float mid = x + KIT_SLIDER_W / 2.0f, end = x + 1.5f + (KIT_SLIDER_W - 3) * v;
            sh_rect(mid < end ? mid : end, KIT_SLIDER_Y + 1.5f, fabsf(end - mid), KIT_SLIDER_H - 3, rgba(col, 0xFF));
            sh_rect(mid - 0.5f, KIT_SLIDER_Y + 1, 1, KIT_SLIDER_H - 2, rgba(t->ink, 0x80));
        }
        ui_text(x + 4, KIT_SLIDER_Y - 0.5f, 0.3f, ic, 0, s ? "LEVEL" : "TUNE");
        if (s)
            ui_text(x + KIT_SLIDER_W - 4, KIT_SLIDER_Y - 0.5f, 0.3f, ic, C2D_AlignRight, "%d%%", k->lane[l].level);
        else
            ui_text(x + KIT_SLIDER_W - 4, KIT_SLIDER_Y - 0.5f, 0.3f, ic, C2D_AlignRight, "%+d", k->lane[l].tune);
    }
}

static void draw_bank_grid(const AppState *app, const Sound *s) {
    const Theme *t = ui_theme();
    const int cur = app->patch - s->bank_first;
    ui_text(SYN_PAD_X + 6, SYN_PAD_Y + 2, 0.4f, rgba(ink_on(t, t->card), 0xFF), 0, "%s  %d PATCHES", s->name, s->bank_count);
    ui_text(SYN_DICE_X - 4, SYN_PAD_Y + 2, 0.36f, rgba(ink_on(t, t->card), 0x90), C2D_AlignRight, "tap a dot");
    for (int i = 0; i < s->bank_count && i < BANK_COLS * BANK_ROWS; i++) {
        float cx = BANK_X0 + (i % BANK_COLS) * BANK_CELL_W + BANK_CELL_W / 2.0f;
        float cy = BANK_Y0 + (i / BANK_COLS) * BANK_CELL_H + BANK_CELL_H / 2.0f;
        uint32_t col = t->pal[(i / BANK_COLS) % THEME_PALETTE];
        if (i == cur) {
            float r = 6.0f + ui_bump() * 2.0f;
            sh_circle(cx + 1.5f, cy + 1.5f, r, rgba(t->ink, 0xFF));
            sh_circle(cx, cy, r, rgba(col, 0xFF));
            sh_ring(cx, cy, r + 0.5f, 1.5f, rgba(t->ink, 0xFF));
        } else {
            sh_circle(cx, cy, 2.6f, rgba(col, 0xD0));
        }
    }
}

// The slice (0..slices-1) any live note is playing, as a bit mask; with
// CHOP off, bit 0 means "the region is sounding".
static unsigned live_slices(const AppState *app) {
    unsigned m = 0;
    const int slices = app->sample_edit[app->part].slices;
    for (int p = 0; p < 128; p++)
        if ((app->live_pitch[p >> 3] >> (p & 7)) & 1u)
            m |= 1u << (slices ? sampler_slice_of_pitch(p, slices) : 0);
    return m;
}

// SAMPLER: the part's take, START..END bright and the rest dimmed,
// slice lines when chopped, and handles to drag.
static void draw_sampler(const AppState *app, const Sound *s) {
    const Theme *t = ui_theme();
    const u32 ink = rgba(t->ink, 0xFF);
    const uint32_t lab = ink_on(t, t->card);
    const SampleEdit *e = &app->sample_edit[app->part];
    if (e->slices) {  // chopped: the slices can go onto the drum lanes
        sticker(SMP_TOKIT_X, SYN_DICE_Y, SMP_TOKIT_W, 16, colourful(t, 3), false, 0);
        sh_tri(SMP_TOKIT_X + 8, SYN_DICE_Y + 8, 4, 0.0f, rgba(ink_on(t, colourful(t, 3)), 0xFF));
        ui_text(SMP_TOKIT_X + 27, SYN_DICE_Y, 0.36f, rgba(ink_on(t, colourful(t, 3)), 0xFF), C2D_AlignCenter, "KIT");
    } else {
        ui_text(SYN_PAD_X + 6, SYN_PAD_Y + 2, 0.34f, rgba(lab, 0xFF), 0, "SMPL");
    }
    for (int i = 0; i < 2; i++) {
        uint32_t c = colourful(t, i + 1);
        sticker(117 + i * 98, 49, 92, 16, c, false, 0);
        ui_text(163 + i * 98, 49, .35f, rgba(ink_on(t, c), 255), C2D_AlignCenter, "%s", i ? "STRETCH" : "RADIO");
    }

    // CHOP, LIB, REC.
    const uint32_t cf = e->slices ? colourful(t, 2) : t->card;
    sticker(SMP_CHOP_X, SYN_DICE_Y, SMP_CHOP_W, 16, cf, false, 0);
    ui_text(SMP_CHOP_X + SMP_CHOP_W / 2.0f, SYN_DICE_Y, 0.36f, rgba(ink_on(t, cf), 0xFF), C2D_AlignCenter,
            e->slices ? "CHOP %d" : "CHOP", e->slices);
    sticker(SMP_LIB_X, SYN_DICE_Y, SMP_LIB_W, 16, colourful(t, 4), false, 0);
    sh_floppy(SMP_LIB_X + 3, SYN_DICE_Y + 3, 10, rgba(t->pal[1], 0xFF), rgba(t->card, 0xFF), ink);
    ui_text(SMP_LIB_X + 28, SYN_DICE_Y, 0.36f, rgba(ink_on(t, colourful(t, 4)), 0xFF), C2D_AlignCenter, "LIB");
    uint32_t face = app->mic_rec ? (((s_frame / 8) & 1) ? t->pal[0] : t->card) : t->card;
    sticker(SYN_REC_X, SYN_DICE_Y, SYN_REC_W, 16, face, app->mic_rec, 0);
    float o = app->mic_rec ? 2.0f : 0.0f;
#ifdef __3DS__
    if (app->mode == PLAY_CHORD && !app->mic_rec) {
        ui_text(SYN_REC_X + 19, SYN_DICE_Y, 0.32f, rgba(ink_on(t, face), 0xFF), C2D_AlignCenter, "RADIO");
    } else
#endif
    {
        sh_circle(SYN_REC_X + 8 + o, SYN_DICE_Y + 8 + o, 4.0f, rgba(app->mic_ok ? t->pal[0] : t->ink, 0xFF));
        ui_text(SYN_REC_X + 24 + o, SYN_DICE_Y + o, 0.36f, rgba(ink_on(t, face), 0xFF), C2D_AlignCenter,
            app->mic_ok ? "REC" : "N/A");
    }

    // The take.
    const float x0 = SMP_WAVE_X, y0 = SMP_WAVE_Y, w = SMP_WAVE_W, h = SMP_WAVE_H, mid = y0 + h / 2.0f;
    sh_card(x0 - 2, y0 - 2, w + 4, h + 4, rgba(t->bg_a, 0xFF), ink, 0);
    const float sx = x0 + e->start * w, ex = x0 + e->end * w;
    const unsigned lit = live_slices(app);
    const int n = e->slices ? e->slices : 1;
    for (int k = 0; k < n; k++) {  // each slice gets a tint; lit while it plays
        const float a = x0 + sampler_bound(e, k) * w, b = x0 + sampler_bound(e, k + 1) * w;
        const bool on = ((lit >> k) & 1u) || (app->smp_flash_frames > 0 && (app->smp_flash == k || app->smp_flash < 0));
        sh_rect(a, y0, b - a, h, rgba(e->slices ? t->pal[k % THEME_PALETTE] : t->pal[2], on ? 0x90 : (k & 1) ? 0x30 : 0x48));
        if (e->slices && k > 0) sh_rect(a - 0.5f, y0, 1, h, rgba(t->ink, 0xA0));
        if (e->slices) ui_text((a + b) / 2.0f, y0 + 1, 0.3f, rgba(t->ink, 0xC0), C2D_AlignCenter, "%d", k + 1);
    }
    const float bw = w / SAMPLER_OVERVIEW;
    for (int i = 0; i < SAMPLER_OVERVIEW; i++) {
        const float a = app->take_overview[app->part][i] * (h / 2.0f - 3.0f), bx = x0 + i * bw;
        const bool in = bx + bw > sx && bx < ex;
        sh_rect(bx, mid - a, bw * 0.75f, 2 * a + 1, rgba(t->ink, in ? 0xE0 : 0x40));
    }
    // CHOP's cuts: a grip each under the take (drag to move a cut).
    for (int k = 0; k + 1 < e->slices; k++) {
        const float cx = x0 + e->cut[k] * w;
        const bool grabbed = app->smp_grab == SMP_GRAB_CUT + k;
        const uint32_t c = t->pal[(k + 1) % THEME_PALETTE];
        if (grabbed) sh_rect(cx - 1, y0 - 2, 2, h + 4, rgba(t->ink, 0xFF));
        const float gw = grabbed ? 11 : 8;
        sh_card(cx - gw / 2, y0 + h + 2, gw, SMP_GRIP_H, rgba(c, 0xFF), ink, grabbed ? 0 : 1.5f);
    }
    // Handles: a line through the take and a grip underneath.
    for (int hnd = 0; hnd < 2; hnd++) {
        const float hx = hnd ? ex : sx;
        const bool grabbed = app->smp_grab == 1 + hnd;
        const uint32_t c = hnd ? t->pal[0] : t->pal[3];
        sh_rect(hx - 1, y0 - 2, 2, h + 4, rgba(c, 0xFF));
        const float gw = grabbed ? 18 : 15, gx = hnd ? hx - gw : hx;  // grips point inwards
        sh_card(gx, y0 + h + 2, gw, SMP_GRIP_H, rgba(c, 0xFF), ink, grabbed ? 0 : 1.5f);
        ui_text(gx + gw / 2.0f, y0 + h + 1.5f, 0.32f, rgba(ink_on(t, c), 0xFF), C2D_AlignCenter, hnd ? "E" : "S");
    }
    // DECAY and TONE.
    for (int m = 0; m < 2; m++) {
        const float bx = SMP_SLIDER_X0 + m * SMP_SLIDER_PITCH, v = app->macro[m];
        const uint32_t col = colourful(t, m);
        sh_card(bx, SMP_SLIDER_Y, SMP_SLIDER_W, SMP_SLIDER_H, rgba(t->card, 0xFF), ink, app->smp_grab == 3 + m ? 0 : 2);
        sh_rect(bx + 1.5f, SMP_SLIDER_Y + 1.5f, (SMP_SLIDER_W - 3) * v, SMP_SLIDER_H - 3, rgba(col, 0xFF));
        ui_text(bx + 4, SMP_SLIDER_Y + 0.5f, 0.34f, rgba(ink_on(t, v > 0.35f ? col : t->card), 0xFF), 0, "%s",
                s->macro_name[m]);
        ui_text(bx + SMP_SLIDER_W - 4, SMP_SLIDER_Y + 0.5f, 0.34f, rgba(lab, 0xFF), C2D_AlignRight, "%d",
                (int)(v * 100.0f + 0.5f));
    }
}

static void draw_creature_pad(const AppState *app, const Sound *s) {
    if (app->sound == sound_sampler_index()) {
        draw_sampler(app, s);
        return;
    }
    const Theme *t = ui_theme();
    const u32 ink = rgba(t->ink, 0xFF);
    const float x0 = SYN_PAD_X + 8, y0 = SYN_PAD_Y + 20, w = SYN_PAD_W - 16, h = SYN_PAD_H - 28;
    sh_grid(x0, y0, w, h, 13, rgba(t->ink, 0x16));
    ui_text(SYN_PAD_X + 6, SYN_PAD_Y + 2, 0.4f, rgba(ink_on(t, t->card), 0xFF), 0, "%s", s->name);
    ui_text(SYN_DICE_X - 4, SYN_PAD_Y + 3, 0.32f, rgba(ink_on(t, t->card), 0x90), C2D_AlignRight, "%s", s->blurb);

    const float cx = x0 + app->macro[0] * w, cy = y0 + (1.0f - app->macro[1]) * h;
    // Crosshair to the axes, as dashed lines in the axis colours.
    for (float yy = cy + 6; yy < y0 + h; yy += 6) sh_rect(cx - 0.75f, yy, 1.5f, 3, rgba(t->pal[0], 0xC0));
    for (float xx = x0; xx < cx - 6; xx += 6) sh_rect(xx, cy - 0.75f, 3, 1.5f, rgba(t->pal[1], 0xC0));

    // Axis labels with little arrow triangles.
    uint32_t lab = ink_on(t, t->card);
    ui_text(x0 + w - 8, y0 + h - 1, 0.36f, rgba(lab, 0xFF), C2D_AlignRight, "%s %d", s->macro_name[0],
            (int)(app->macro[0] * 100.0f + 0.5f));
    sh_tri(x0 + w - 3, y0 + h + 5, 4, 0.0f, rgba(t->pal[0], 0xFF));
    sh_tri(x0 + 4, y0 + 3, 4, -1.5708f, rgba(t->pal[1], 0xFF));
    ui_text(x0 + 10, y0 - 3, 0.36f, rgba(lab, 0xFF), 0, "%s %d", s->macro_name[1], (int)(app->macro[1] * 100.0f + 0.5f));

    // The pad follows the stylus. A little eye drag gives quick sweeps weight.
    static float last_x, last_y;
    static unsigned last_frame;
    static int last_sound = -1;
    float lx = 0, ly = 0;
    if (!app->pad_touch) mascot_look(s_frame, app->sound, &lx, &ly);
    else if (last_sound == app->sound && s_frame - last_frame == 1) {
        const float dx = last_x - cx, dy = cy - last_y;
        const float span = fmaxf(10, sqrtf(dx * dx + dy * dy));
        lx = dx / span;
        ly = dy / span;
    }
    last_x = cx;
    last_y = cy;
    last_frame = s_frame;
    last_sound = app->sound;
    draw_mascot(app->sound, cx, cy, app->pad_touch ? 17.0f : 15.0f, lx, ly, t->pal[(app->sound + 1) % THEME_PALETTE], false);
    (void)ink;
}

// DRAW: the wave you drew, as you hear it (smoothed, centred, levelled),
// over the raw points; drag across to redraw it.
static void draw_drawpad(const AppState *app, const Sound *s) {
    const Theme *t = ui_theme();
    const float x0 = SYN_PAD_X + 8, y0 = SYN_PAD_Y + 20, w = SYN_PAD_W - 16, h = SYN_PAD_H - 28;
    sh_grid(x0, y0, w, h, 13, rgba(t->ink, 0x16));
    sh_rect(x0, y0 + h / 2.0f - 0.5f, w, 1, rgba(t->ink, 0x50));  // zero
    ui_text(SYN_PAD_X + 6, SYN_PAD_Y + 2, 0.4f, rgba(ink_on(t, t->card), 0xFF), 0, "%s", s->name);
    static const char *const shapes[4] = {"SIN", "SAW", "SQR", "TRI"};
    for (int i = 0; i < 4; i++) {
        const float cx = DRAW_CHIP_X + i * DRAW_CHIP_PITCH;
        sh_card(cx, DRAW_CHIP_Y, DRAW_CHIP_W, DRAW_CHIP_H, rgba(colourful(t, i), 0xFF), rgba(t->ink, 0xFF), 1.5f);
        ui_text(cx + DRAW_CHIP_W / 2.0f, DRAW_CHIP_Y + 0.5f, 0.3f, rgba(ink_on(t, colourful(t, i)), 0xFF), C2D_AlignCenter, "%s",
                shapes[i]);
    }
    const DrawWave *wv = &app->parts[app->part].wave;
    for (int i = 0; i < DRAW_POINTS; i++) {  // the points you drew
        const float px = x0 + w * i / (DRAW_POINTS - 1.0f), py = y0 + h * (0.5f - wv->pt[i] / 254.0f);
        sh_rect(px - 1, py - 1, 2, 2, rgba(t->ink, 0x50));
    }
    static int16_t cyc[DRAW_CYCLE];
    draw_render(wv, cyc);
    const uint32_t col = part_rgb(t, app->part);
    float lx = x0, ly = y0 + h * (0.5f - cyc[0] / 65536.0f);
    for (int i = 2; i <= DRAW_CYCLE; i += 2) {  // what plays
        const float nx = x0 + w * i / (float)DRAW_CYCLE, ny = y0 + h * (0.5f - cyc[i % DRAW_CYCLE] / 65536.0f);
        const float dx = nx - lx, dy = ny - ly;
        sh_bar((lx + nx) / 2, (ly + ny) / 2, sqrtf(dx * dx + dy * dy) + 1.0f, 3, atan2f(dy, dx), rgba(col, 0xFF));
        lx = nx;
        ly = ny;
    }
    if (!app->pad_touch)
        ui_text(x0 + w / 2.0f, y0 + h - 12, 0.34f, rgba(ink_on(t, t->card), 0x90), C2D_AlignCenter, "draw a wave with the stylus");
}

// Part stickers in the tab row: tap to pick, hold to mute.
static void draw_part_tabs(const AppState *app) {
    const Theme *t = ui_theme();
    for (int k = 0; k < PARTS; k++) {
        const bool on = app->part == k, muted = (app->seq.muted >> k) & 1u;
        const int sound = on ? app->sound : app->parts[k].sound;
        const uint32_t face = on ? part_rgb(t, k) : t->card;
        const float x = PART_TAB_X0 + k * PART_TAB_PITCH;
        char label[16];
        snprintf(label, sizeof(label), "%d %s", k + 1, sound_get(sound)->tag);
        sticker(x, TAB_Y, PART_TAB_W, TAB_H, face, !on, label);
        if (muted) {  // muted: struck through
            float o = on ? 0.0f : 2.0f;
            sh_rect(x + 4 + o, TAB_Y + TAB_H / 2.0f + o, PART_TAB_W - 8, 2, rgba(t->pal[0], 0xFF));
        }
        if (app->part_hold == k && app->part_hold_t > 0.0f)
            sh_rect(x + 2, TAB_Y + TAB_H - 4, (PART_TAB_W - 4) * app->part_hold_t, 2.5f, rgba(ink_on(t, face), 0xFF));
    }
}

// ------------------------------------------------------------ EDIT ----

// A horizontal slider in a sticker: label on the left, value on the right.
static void edit_slider(float x, float y, float w, float v, const char *label, const char *value, bool set, bool bipolar,
                        uint32_t col) {
    const Theme *t = ui_theme();
    sh_card(x, y, w, ED_ROW_H, rgba(t->card, 0xFF), rgba(t->ink, 0xFF), 1.5f);
    const float ix = x + 2, iw = w - 4;
    if (bipolar) {  // fills from the middle
        const float mid = ix + iw / 2.0f, end = ix + iw * v;
        sh_rect(mid < end ? mid : end, y + 2, fabsf(end - mid), ED_ROW_H - 4, rgba(col, set ? 0xFF : 0x60));
        sh_rect(mid - 0.5f, y + 2, 1, ED_ROW_H - 4, rgba(t->ink, 0x80));
    } else {
        sh_rect(ix, y + 2, iw * v, ED_ROW_H - 4, rgba(col, set ? 0xFF : 0x60));
    }
    const u32 c = rgba(ink_on(t, t->card), 0xFF);
    ui_text(x + 4, y + 0.5f, 0.32f, c, 0, "%s", label);
    ui_text(x + w - 4, y + 0.5f, 0.32f, c, C2D_AlignRight, "%s", value);
}

static void edit_chip(float x, float y, float w, const char *label, bool on, uint32_t col) {
    const Theme *t = ui_theme();
    sticker(x, y, w, ED_ROW_H, on ? col : t->card, on, 0);
    const float o = on ? 2.0f : 0.0f;
    ui_text(x + w / 2.0f + o, y + 0.5f + o, 0.32f, rgba(ink_on(t, on ? col : t->card), 0xFF), C2D_AlignCenter, "%s", label);
}

// An XY pad with a ball, the axis names and values.
static void edit_xy(const SynthEdit *e, EditParam px, EditParam py, uint32_t col) {
    const Theme *t = ui_theme();
    const float x0 = ED_BODY_X, y0 = ED_BODY_Y, w = ED_BODY_W, h = ED_PAD_H;
    sh_card(x0, y0, w, h, rgba(t->bg_a, 0xFF), rgba(t->ink, 0xFF), 0);
    sh_grid(x0 + 2, y0 + 2, w - 4, h - 4, 12, rgba(t->ink, 0x18));
    const bool set = ((e->set >> px) & 1u) || ((e->set >> py) & 1u);
    const float bx = x0 + 6 + e->p[px] * (w - 12), by = y0 + 6 + (1.0f - e->p[py]) * (h - 12);
    for (float yy = by + 5; yy < y0 + h - 2; yy += 5) sh_rect(bx - 0.5f, yy, 1, 2.5f, rgba(col, 0xA0));
    sh_circle(bx + 1.5f, by + 1.5f, 6, rgba(t->ink, 0xFF));
    sh_circle(bx, by, 6, rgba(col, set ? 0xFF : 0x80));
    char a[16], b[16];
    edit_label(px, e->p[px], a, sizeof(a));
    edit_label(py, e->p[py], b, sizeof(b));
    const u32 c = rgba(ink_on(t, t->bg_a), 0xFF);
    ui_text(x0 + w - 4, y0 + h - 13, 0.32f, c, C2D_AlignRight, "%s %s", edit_param_name(px), a);
    ui_text(x0 + 4, y0 + 2, 0.32f, c, 0, "%s %s", edit_param_name(py), b);
}

static void draw_edit_view(const AppState *app) {
    const Theme *t = ui_theme();
    const PartEdit *pe = &app->parts[app->part].pe;
    const SynthEdit *e = &pe->cur;
    static const char *const tabs[EDP_PAGES] = {"ENV", "FILT", "LFO", "VOICE"};
    for (int i = 0; i < EDP_PAGES; i++) {
        const bool on = app->edit_page == i;
        const uint32_t f = on ? t->pal[(i + 1) % THEME_PALETTE] : t->card;
        sticker(ED_TAB_X0 + i * ED_TAB_PITCH, ED_TAB_Y, ED_TAB_W, ED_TAB_H, f, !on, tabs[i]);
    }
    sticker(ED_RESET_X, ED_TAB_Y, ED_RESET_W, ED_TAB_H, e->set ? colourful(t, 0) : t->card, false, "RESET");
    const uint32_t col = part_rgb(t, app->part);
    char v[16], w2[16];
    switch (app->edit_page) {
        case EDP_ENV: {
            float hx[3], hy[3];
            ui_env_handles(e->p, hx, hy);
            const float gx = ED_ENV_X, gy = ED_ENV_Y, gh = ED_ENV_H, bottom = gy + gh;
            sh_card(ED_BODY_X, ED_BODY_Y, ED_BODY_W, ED_ENV_H + 12, rgba(t->bg_a, 0xFF), rgba(t->ink, 0xFF), 0);
            sh_grid(ED_BODY_X + 2, ED_BODY_Y + 2, ED_BODY_W - 4, ED_ENV_H + 8, 12, rgba(t->ink, 0x18));
            const float sx = ED_ENV_X + ED_ENV_W * (0.28f + 0.24f + 0.14f);  // the end of the sustain plateau
            const float px[5] = {gx, hx[0], hx[1], sx, hx[2]}, py[5] = {bottom, hy[0], hy[1], hy[1], bottom};
            for (int i = 0; i < 4; i++) {  // the shape, as a fat line, filled faintly underneath
                const float dx = px[i + 1] - px[i], dy = py[i + 1] - py[i], len = sqrtf(dx * dx + dy * dy);
                sh_quad(px[i], py[i], px[i + 1], py[i + 1], px[i + 1], bottom, px[i], bottom, rgba(col, 0x40));
                if (len > 0.5f) sh_bar((px[i] + px[i + 1]) / 2, (py[i] + py[i + 1]) / 2, len, 3, atan2f(dy, dx), rgba(col, 0xFF));
            }
            static const EditParam hp[3] = {ED_ATTACK, ED_DECAY, ED_RELEASE};
            for (int h = 0; h < 3; h++) {
                const bool grab = app->edit_grab == h, set = (e->set >> hp[h]) & 1u;
                sh_circle(hx[h] + 1.5f, hy[h] + 1.5f, grab ? 7 : 5.5f, rgba(t->ink, 0xFF));
                sh_circle(hx[h], hy[h], grab ? 7 : 5.5f, rgba(set ? t->pal[0] : t->card, 0xFF));
            }
            // The four values underneath.
            static const EditParam vals[4] = {ED_ATTACK, ED_DECAY, ED_SUSTAIN, ED_RELEASE};
            static const char *const nm[4] = {"A", "D", "S", "R"};
            for (int i = 0; i < 4; i++) {
                edit_label(vals[i], e->p[vals[i]], v, sizeof(v));
                const bool set = (e->set >> vals[i]) & 1u;
                ui_text(ED_BODY_X + 24 + i * 48, ED_LOW_Y + 2, 0.32f, rgba(ink_on(t, t->card), set ? 0xFF : 0x90),
                        C2D_AlignCenter, "%s %s", nm[i], v);
            }
            break;
        }
        case EDP_FILTER:
            edit_xy(e, ED_CUTOFF, ED_RESO, col);
            edit_label(ED_FENV, e->p[ED_FENV], v, sizeof(v));
            edit_slider(ED_BODY_X, ED_LOW_Y, ED_BODY_W, e->p[ED_FENV], "ENV AMOUNT", v, (e->set >> ED_FENV) & 1u, true, col);
            break;
        case EDP_LFO:
            edit_xy(e, ED_LFO_RATE, ED_LFO_DEPTH, col);
            for (int i = 0; i < LFO_TARGETS; i++)
                edit_chip(ED_BODY_X + i * 48, ED_LOW_Y, 46, lfo_target_name(i), e->lfo_target == i, col);
            break;
        default: {  // VOICE
            const float y0 = ED_ROW_Y0, cw = ED_SLIDER_X - ED_BODY_X - 4;
            edit_chip(ED_BODY_X, y0, cw, e->mono ? "MONO" : "POLY", e->mono, col);
            edit_label(ED_GLIDE, e->p[ED_GLIDE], v, sizeof(v));
            edit_slider(ED_SLIDER_X, y0, ED_SLIDER_W, e->p[ED_GLIDE], "GLIDE", v, (e->set >> ED_GLIDE) & 1u, false, col);
            const int uk = sound_unison_kind(app->sound);
            if (uk == 1) {
                for (int u = 0; u < UNISON_MAX; u++) {
                    char lab[8];
                    snprintf(lab, sizeof(lab), "x%d", u + 1);
                    edit_chip(ED_BODY_X + u * (ED_CHIP_W + 3), y0 + ED_ROW_PITCH, ED_CHIP_W, lab, e->unison == u + 1, col);
                }
            } else {  // no unison chips: say why
                edit_chip(ED_BODY_X, y0 + ED_ROW_PITCH, cw, uk ? "x5 BUILT IN" : "NO UNISON", uk == 2, col);
            }
            edit_label(ED_DETUNE, e->p[ED_DETUNE], v, sizeof(v));
            edit_slider(ED_SLIDER_X, y0 + ED_ROW_PITCH, ED_SLIDER_W, e->p[ED_DETUNE], "DETUNE", v, (e->set >> ED_DETUNE) & 1u,
                        false, col);
            edit_label(ED_BRIGHT, e->p[ED_BRIGHT], v, sizeof(v));
            edit_slider(ED_BODY_X, y0 + 2 * ED_ROW_PITCH, ED_BODY_W, e->p[ED_BRIGHT], "BRIGHT", v, (e->set >> ED_BRIGHT) & 1u,
                        true, col);
            edit_chip(ED_BODY_X, y0 + 3 * ED_ROW_PITCH, cw, "MUTATE", false, colourful(t, 3));
            ui_text(ED_SLIDER_X + 4, y0 + 3 * ED_ROW_PITCH + 0.5f, 0.32f, rgba(ink_on(t, t->card), 0x90), 0, "nudge it all a little");
            for (int sn = 0; sn < 2; sn++)
                edit_chip(ED_BODY_X + sn * 37, y0 + 4 * ED_ROW_PITCH, 34, sn ? "B" : "A", (pe->snaps >> sn) & 1u, colourful(t, 1));
            snprintf(w2, sizeof(w2), "%d%%", (int)(pe->morph * 100 + 0.5f));
            edit_slider(ED_SLIDER_X, y0 + 4 * ED_ROW_PITCH, ED_SLIDER_W, pe->morph, "MORPH", w2, pe->snaps == 3, false, col);
            break;
        }
    }
}

static void draw_synth_page(const AppState *app) {
    const Theme *t = ui_theme();
    const Sound *s = sound_get(app->sound);
    draw_part_tabs(app);
    draw_sound_tiles(app);
    sh_card(SYN_PAD_X, SYN_PAD_Y, SYN_PAD_W, SYN_PAD_H, rgba(t->card, 0xFF), rgba(t->ink, 0xFF), 3);
    if (app->edit_view) {
        draw_edit_view(app);
        return;
    }
    if (app->kit_view) {
        draw_kit_view(app);
        return;
    }
    if (app->shots_view) {
        draw_shots_view(app);
        return;
    }
    if (s->kind == SOUND_BANK)
        draw_bank_grid(app, s);
    else if (app->sound == sound_draw_index())
        draw_drawpad(app, s);
    else if (app->sound == SOUND_CREW)
        ui_studio_pad();
    else
        draw_creature_pad(app, s);
    draw_die(SYN_DICE_X, SYN_DICE_Y, SYN_DICE_W, t->pal[3]);
}

// ---------------------------------------------------------- FX page ----

static const uint8_t kFxMotif[FX_COUNT] = {MO_DOTS, MO_SQUIGGLE, MO_ZIGZAG, MO_RING};

static void draw_fx_stickers(const AppState *app) {
    const Theme *t = ui_theme();
    for (int i = 0; i < FX_COUNT; i++) {
        const bool sel = app->fx_sel == i, live = app->fx.on[i];
        const float y = FX_STICK_Y0 + i * FX_STICK_PITCH;
        const uint32_t face = sel ? t->pal[(i + 1) % THEME_PALETTE] : t->card;
        sticker(FX_STICK_X, y, FX_STICK_W, FX_STICK_H, face, false, 0);
        Motif m = {0};
        m.kind = kFxMotif[i];
        m.x = FX_STICK_X + 13;
        m.y = y + FX_STICK_H / 2.0f;
        m.size = 6.5f;
        m.angle = live ? s_frame * 0.2f : 0.0f;
        m.rgb = sel ? ink_on(t, face) : t->pal[(i + 1) % THEME_PALETTE];
        motif_draw(&m, 0, 1.0f, 0xFF, t->ink, 0);
        ui_text(FX_STICK_X + 25, y + 3, 0.4f, rgba(ink_on(t, face), 0xFF), 0, "%s", fx_name((FxKind)i));
        if (live) sh_circle(FX_STICK_X + FX_STICK_W - 7, y + 6, 3.0f + ((s_frame >> 3) & 1), rgba(t->pal[0], 0xFF));
    }
    uint32_t hold_face = app->fx_hold ? t->pal[0] : t->card;
    sticker(FX_STICK_X, FX_HOLD_Y, FX_STICK_W, FX_HOLD_H, hold_face, app->fx_hold, app->fx_hold ? "HOLD: ON" : "HOLD");
}

// Each effect gets its own pad backdrop that explains its axes.
static void draw_fx_backdrop(FxKind k) {
    const Theme *t = ui_theme();
    const float x = FX_PAD_X + 2, y = FX_PAD_Y + 2, w = FX_PAD_W - 4, h = FX_PAD_H - 4;
    const uint32_t lab = ink_on(t, t->card);
    switch (k) {
        case FX_CRUSH:  // pixels get chunkier to the right, coarser upwards
            for (int gy = 0; gy < 8; gy++)
                for (int gx = 0; gx < 14; gx++)
                    if ((gx + gy) & 1) sh_rect(x + gx * w / 14, y + gy * h / 8, w / 14, h / 8, rgba(t->pal[gx % THEME_PALETTE], 0x16 + gx * 2));
            ui_text(x + 4, y + h - 13, 0.34f, rgba(lab, 0xA0), 0, "smooth");
            ui_text(x + w - 4, y + h - 13, 0.34f, rgba(lab, 0xA0), C2D_AlignRight, "chunky");
            break;
        case FX_SWEEP:  // dark low-pass on the left, bright high-pass on the right
            C2D_DrawRectangle(x, y, 0.5f, w / 2, h, rgba(t->ink, 0x50), rgba(t->ink, 0x00), rgba(t->ink, 0x50), rgba(t->ink, 0x00));
            C2D_DrawRectangle(x + w / 2, y, 0.5f, w / 2, h, rgba(t->pal[1], 0x00), rgba(t->pal[1], 0x60), rgba(t->pal[1], 0x00), rgba(t->pal[1], 0x60));
            sh_rect(x + w * 0.48f, y, w * 0.04f, h, rgba(t->ink, 0x18));
            ui_text(x + 4, y + h - 13, 0.34f, rgba(lab, 0xC0), 0, "LOW");
            ui_text(x + w - 4, y + h - 13, 0.34f, rgba(lab, 0xC0), C2D_AlignRight, "HIGH");
            ui_text(x + w / 2, y + h - 13, 0.3f, rgba(lab, 0x80), C2D_AlignCenter, "off");
            break;
        case FX_STUTTER: {  // five tempo zones
            static const char *const zones[] = {"1/2", "1/4", "1/8", "1/16", "1/32"};
            for (int z = 0; z < 5; z++) {
                if (z & 1) sh_rect(x + z * w / 5, y, w / 5, h, rgba(t->pal[2], 0x28));
                ui_text(x + (z + 0.5f) * w / 5, y + h - 13, 0.34f, rgba(lab, 0xB0), C2D_AlignCenter, "%s", zones[z]);
            }
            break;
        }
        default:  // TAPE: two reels
            sh_ring(x + w * 0.3f, y + h * 0.45f, 26, 4, rgba(t->ink, 0x1C));
            sh_ring(x + w * 0.7f, y + h * 0.45f, 26, 4, rgba(t->ink, 0x1C));
            ui_text(x + 4, y + h - 13, 0.34f, rgba(lab, 0xA0), 0, "quick stop");
            ui_text(x + w - 4, y + h - 13, 0.34f, rgba(lab, 0xA0), C2D_AlignRight, "slow stop");
            break;
    }
    ui_text(x + 4, y + 1, 0.34f, rgba(lab, 0xB0), 0, "%s", fx_axis_name(k, 1));
}

static void draw_fx_pad(const AppState *app) {
    const Theme *t = ui_theme();
    const FxKind k = (FxKind)app->fx_sel;
    sh_card(FX_PAD_X, FX_PAD_Y, FX_PAD_W, FX_PAD_H, rgba(t->card, 0xFF), rgba(t->ink, 0xFF), 3);
    draw_fx_backdrop(k);

    const float m = 8.0f, iw = FX_PAD_W - 2 * m, ih = FX_PAD_H - 2 * m;
    Motif mo = {0};
    mo.kind = kFxMotif[k];
    mo.seed = 99u;
    // Trail of fading motifs behind the stylus.
    for (int i = s_trail_len - 1; i >= 1; i--) {
        mo.x = FX_PAD_X + m + s_trail_x[i] * iw;
        mo.y = FX_PAD_Y + m + (1.0f - s_trail_y[i]) * ih;
        mo.size = 9.0f - i * 0.5f;
        mo.angle = s_frame * 0.1f + i;
        mo.rgb = t->pal[i % THEME_PALETTE];
        motif_draw(&mo, 0, 1.0f, (uint8_t)(220 - i * 14), t->ink, 0);
    }
    // The cursor: where the effect sits now (live or held).
    if (app->fx.on[k] || app->pad_touch) {
        float px = app->pad_touch ? app->pad_x : app->fx_x[k], py = app->pad_touch ? app->pad_y : app->fx_y[k];
        mo.x = FX_PAD_X + m + px * iw;
        mo.y = FX_PAD_Y + m + (1.0f - py) * ih;
        mo.size = 15.0f + ui_bump() * 4.0f;
        mo.angle = s_frame * 0.08f;
        mo.rgb = t->pal[(k + 1) % THEME_PALETTE];
        motif_draw(&mo, 0, 1.0f, 0xFF, t->ink, 3.0f);
    } else {
        ui_text(FX_PAD_X + FX_PAD_W / 2.0f, FX_PAD_Y + FX_PAD_H / 2.0f - 8, 0.45f, rgba(ink_on(t, t->card), 0x90),
                C2D_AlignCenter, "touch to %s", fx_name(k));
    }
}

// FX automation: what each step of the pattern does to the FX, along the
// bottom of the pad.
static void draw_fx_auto(const AppState *app) {
    const Theme *t = ui_theme();
    const SeqPattern *p = &app->pattern;
    bool any = false;
    const int off = app->bar_page * SEQ_STEPS;  // the bar on screen
    for (int s = 0; s < SEQ_STEPS_MAX; s++) any |= p->fx[s] != 0;
    if (!any && !app->seq.recording) return;
    for (int c = 0; c < SEQ_STEPS; c++) {
        const int s = off + c;
        const float x = FX_AUTO_X0 + c * FX_AUTO_PITCH;
        const int k1 = p->fx[s];
        const bool now = app->seq.playing && app->seq.step == s;
        sh_rect(x + 0.5f, FX_AUTO_Y, FX_AUTO_PITCH - 1.5f, FX_AUTO_H,
                k1 ? rgba(t->pal[k1 % THEME_PALETTE], 0xFF) : rgba(t->ink, (s & 3) == 0 ? 0x30 : 0x18));
        if (now) sh_rect(x + 0.5f, FX_AUTO_Y - 3, FX_AUTO_PITCH - 1.5f, 2, rgba(t->ink, 0xFF));
    }
    if (app->seq.recording && app->seq.playing)
        ui_text(FX_PAD_X + FX_PAD_W - 6, FX_PAD_Y + 4, 0.34f, rgba(t->pal[0], 0xFF), C2D_AlignRight, "REC MOVES");
}

// ------------------------------------------------------------- PUNCH ----

// Each pad's mascot: a little googly-eyed creature for what it does. `lit`
// = engaged (it moves); `t` drives the motion.
void ui_punch_icon(int k, float cx, float cy, float s, uint32_t col, bool lit, float t, const AppState *app) {
    const Theme *th = ui_theme();
    const u32 c = rgba(col, 0xFF), ink = rgba(th->ink, 0xFF), card = rgba(th->card, 0xFF);
    const bool blink = ((s_frame + k * 23) % 170) < 5;
    const float bob = lit ? sinf(t * 0.35f) : 0.0f;
    switch (k) {
        case PUNCH_LOOP4:
        case PUNCH_LOOP8:
        case PUNCH_LOOP16:
        case PUNCH_LOOP32: {  // a ring with 1, 2, 4 or 8 beads running round it
            const int beads = 1 << (k - PUNCH_LOOP4);
            const float spin = lit ? t * 0.12f * (float)beads : -1.5708f;
            sh_ring(cx + 1, cy + 1, s, 2.5f, ink);
            sh_ring(cx, cy, s, 2.5f, c);
            for (int b = 0; b < beads; b++) {
                const float a = spin + 6.2831853f * b / beads;
                sh_circle(cx + cosf(a) * s, cy + sinf(a) * s, beads > 4 ? 1.6f : 2.2f, ink);
            }
            sh_eyes(cx, cy, s * 0.32f, lit ? cosf(spin) : 0.0f, lit ? -sinf(spin) : 0.0f, blink, ink);
            break;
        }
        case PUNCH_TRIPLET:  // three triangles hopping in turn
            for (int i = 0; i < 3; i++) {
                const float hop = lit && ((int)(t / 4.0f) % 3) == i ? -3.0f : 0.0f;
                const float r = i == 1 ? s * 0.62f : s * 0.45f;
                sh_tri(cx + (i - 1) * s * 0.9f + 1, cy + hop + 1, r, -1.5708f, ink);
                sh_tri(cx + (i - 1) * s * 0.9f, cy + hop, r, -1.5708f, c);
            }
            sh_eyes(cx, cy + 1 + (lit && ((int)(t / 4.0f) % 3) == 1 ? -3.0f : 0.0f), s * 0.18f, 0, 0, blink, ink);
            break;
        case PUNCH_SHUFFLE: {  // two cards swapping places
            const float sw = lit ? sinf(t * 0.25f) : 0.6f;
            for (int i = 0; i < 2; i++) {
                const float dx = (i ? sw : -sw) * s * 0.45f, dy = i ? -2.0f : 2.0f;
                sh_card(cx + dx - s * 0.45f, cy + dy - s * 0.6f, s * 0.9f, s * 1.2f, i ? c : card, ink, 1.5f);
            }
            sh_eyes(cx + sw * s * 0.45f, cy - 3, s * 0.16f, -sw, 0, blink, ink);
            break;
        }
        case PUNCH_REVERSE: {  // a rewind arrow, running backwards
            const float run = lit ? -fmodf(t * 0.6f, 4.0f) : 0.0f;
            sh_tri(cx - s * 0.1f + run + 1, cy + 1, s * 0.8f, 3.14159f, ink);
            sh_tri(cx - s * 0.1f + run, cy, s * 0.8f, 3.14159f, c);
            sh_tri(cx + s * 0.55f + run, cy, s * 0.55f, 3.14159f, c);
            sh_eyes(cx - s * 0.05f + run, cy, s * 0.17f, -1, 0, blink, ink);
            break;
        }
        case PUNCH_SCRATCH: {  // a record under a tone arm, rocking
            const float rock = lit ? app->punch.scratch * 0.7f : 0.0f;
            sh_circle(cx + 1, cy + 1, s, ink);
            sh_circle(cx, cy, s, ink);
            sh_ring(cx, cy, s * 0.7f, 0.8f, rgba(th->card, 0x50));
            sh_circle(cx, cy, s * 0.48f, c);
            sh_bar(cx + cosf(rock - 0.8f) * s * 0.9f, cy + sinf(rock - 0.8f) * s * 0.9f, s * 0.9f, 2.0f, rock + 0.8f,
                   rgba(th->card, 0xFF));
            sh_eyes(cx, cy, s * 0.17f, rock, 0, blink, ink);
            break;
        }
        case PUNCH_OCT_UP:
        case PUNCH_OCT_DOWN: {  // a triangle pointing (and bobbing) up or down
            const bool up = k == PUNCH_OCT_UP;
            const float y = cy + (up ? -1.0f : 1.0f) * fabsf(bob) * 3.0f;
            sh_tri(cx + 1, y + 1, s, up ? -1.5708f : 1.5708f, ink);
            sh_tri(cx, y, s, up ? -1.5708f : 1.5708f, c);
            sh_eyes(cx, y + (up ? 2.0f : -2.0f), s * 0.2f, 0, up ? 1.0f : -1.0f, blink, ink);
            break;
        }
        case PUNCH_RISER: {  // a staircase growing as it climbs
            const float grow = lit ? 0.6f + 0.4f * app->punch.riser : 0.6f;
            for (int i = 0; i < 3; i++) {
                const float h = s * (0.6f + 0.55f * i) * grow * 1.3f, x = cx - s + i * s * 0.75f;
                sh_rect(x + 1, cy + s - h + 1, s * 0.6f, h, ink);
                sh_rect(x, cy + s - h, s * 0.6f, h, c);
            }
            sh_eyes(cx + s * 0.8f, cy + s - s * 1.65f * grow * 1.3f - 3, s * 0.16f, 0.5f, 1, blink, ink);
            break;
        }
        case PUNCH_LOFI:  // a sleepy squiggle and its dust
            sh_squiggle(cx + 1, cy + 3, s * 2.0f, s * 0.35f, 0, 3.0f, lit ? t * 0.08f : 0.0f, ink);
            sh_squiggle(cx, cy + 2, s * 2.0f, s * 0.35f, 0, 3.0f, lit ? t * 0.08f : 0.0f, c);
            if (lit) sh_speckles(cx - s, cy - s, 2 * s, 2 * s, 5, s_frame / 3u, ink);
            sh_eyes(cx, cy - 3, s * 0.18f, 0, -0.6f, blink || ((s_frame / 40) & 1), ink);
            break;
        case PUNCH_GATE: {  // a picket fence, its gaps opening with the gate
            const float open = lit ? app->punch.gate : 1.0f;
            for (int i = 0; i < 4; i++) {
                const bool on = (PUNCH_GATE_PATTERN >> (i * 4)) & 1u;
                const float h = s * 1.6f * (on ? open : 0.35f + 0.25f * open), x = cx - s + i * s * 0.6f;
                sh_rect(x + 1, cy + s * 0.8f - h + 1, s * 0.38f, h, ink);
                sh_rect(x, cy + s * 0.8f - h, s * 0.38f, h, c);
            }
            sh_eyes(cx, cy - s * 0.2f, s * 0.18f, 0, 0, blink, ink);
            break;
        }
        case PUNCH_KILL_LOW:
        case PUNCH_KILL_HIGH: {  // a fat blob (lows) or a bolt (highs), slashed through
            const bool low = k == PUNCH_KILL_LOW;
            if (low) {
                sh_blob(cx + 1, cy + 3, s * 0.85f, 77u, ink);
                sh_blob(cx, cy + 2, s * 0.85f, 77u, c);
            } else {
                sh_bolt(cx + 1, cy + 1, s * 1.9f, 0.2f, ink);
                sh_bolt(cx, cy, s * 1.9f, 0.2f, c);
            }
            sh_eyes(cx, cy + (low ? 1.0f : -1.0f), s * 0.18f, 0, low ? -1.0f : 1.0f, blink, ink);
            sh_bar(cx, cy, s * 2.3f, lit ? 3.5f : 2.5f, -0.7f + (lit ? bob * 0.1f : 0.0f), ink);
            break;
        }
        default: {  // DUB: ripples spreading from a blob
            const float e = app->punch.echo;
            for (int i = 2; i >= 0; i--) {
                const float r = s * (0.55f + 0.3f * i) + (lit || e > 0.01f ? fmodf(t * 0.25f, s * 0.3f) : 0.0f);
                sh_ring(cx, cy, r, 1.5f, rgba(col, (uint8_t)(0xFF - i * 0x50)));
            }
            sh_circle(cx + 1, cy + 1, s * 0.45f, ink);
            sh_circle(cx, cy, s * 0.45f, c);
            sh_eyes(cx, cy, s * 0.16f, 0, 0, blink, ink);
            break;
        }
    }
}

static void draw_punch_page(const AppState *app) {
    const Theme *t = ui_theme();
    const uint16_t on = app->punch.active, want = app->punch.want;
    const SeqPattern *p = &app->pattern;
    const int off = app->bar_page * SEQ_STEPS;
    for (int k = 0; k < PUNCH_COUNT; k++) {
        const bool lit = on & PUNCH_BIT(k), waiting = (want & PUNCH_BIT(k)) && !lit;
        const bool latched = app->punch_latched & PUNCH_BIT(k);
        const uint32_t col = colourful(t, k * 3 + k / 4);
        const float o = lit ? 2.0f : 0.0f;  // engaged: pressed down onto its shadow
        const float x = PUNCH_X0 + (k % PUNCH_COLS) * PUNCH_PITCH_X + o, y = PUNCH_Y0 + (k / PUNCH_COLS) * PUNCH_PITCH_Y + o;
        const uint32_t face = lit ? col : t->card;
        // Waiting for its 16th: the border flashes.
        const uint32_t edge = waiting && ((s_frame >> 2) & 1) ? col : t->ink;
        sh_card(x, y, PUNCH_PAD_W, PUNCH_PAD_H, rgba(face, 0xFF), rgba(edge, 0xFF), lit ? 0.0f : 2.0f);
        if (lit) sh_rect(x + 2, y + 2, PUNCH_PAD_W - 4, 3, rgba(0xFFFFFF, (uint8_t)(0x40 + ui_bump() * 0x80)));
        ui_punch_icon(k, x + 14, y + PUNCH_PAD_H / 2.0f, 8.0f, lit ? t->card : col, lit, (float)s_frame, app);
        const uint32_t tc = ink_on(t, face);
        const char *label = punch_label((PunchKind)k);  // (the long ones a size down, to fit)
        ui_text(x + 26, y + 4, strlen(label) > 6 ? 0.36f : 0.4f, rgba(tc, 0xFF), 0, "%s", label);
        // How many steps of the bar on screen it's sequenced on, as pips.
        int steps = 0;
        for (int c = 0; c < SEQ_STEPS; c++) steps += (p->punch[off + c] & PUNCH_BIT(k)) != 0;
        for (int i = 0; i < steps && i < 6; i++) sh_rect(x + 28 + i * 5, y + PUNCH_PAD_H - 7, 3, 3, rgba(tc, 0xC0));
        if (latched) {  // left on by HOLD: a pin
            sh_circle(x + PUNCH_PAD_W - 7, y + PUNCH_PAD_H - 7, 3.5f, rgba(t->ink, 0xFF));
            sh_circle(x + PUNCH_PAD_W - 7, y + PUNCH_PAD_H - 7, 2.0f, rgba(t->pal[0], 0xFF));
        }
        if (app->punch_sel == k)  // the strip below shows this pad: a dog-ear
            sh_quad(x + PUNCH_PAD_W - 11, y + 2, x + PUNCH_PAD_W - 2, y + 2, x + PUNCH_PAD_W - 2, y + 11, x + PUNCH_PAD_W - 2,
                    y + 11, rgba(t->ink, 0xFF));
    }

    // The bar's 16 steps: the selected pad's in its colour (tap to toggle),
    // the others' as small marks.
    const int sel = app->punch_sel;
    const uint32_t scol = colourful(t, sel * 3 + sel / 4);
    for (int c = 0; c < SEQ_STEPS; c++) {
        const int st = off + c;
        const float x = PUNCH_STRIP_X0 + c * PUNCH_STRIP_PITCH;
        const uint16_t m = p->punch[st];
        const bool mine = m & PUNCH_BIT(sel), now = app->seq.playing && app->seq.step == st;
        sh_card(x + 0.5f, PUNCH_STRIP_Y, PUNCH_STRIP_PITCH - 2.0f, PUNCH_STRIP_H, rgba(mine ? scol : t->card, 0xFF),
                rgba(t->ink, 0xFF), now ? 0.0f : 1.5f);
        int marks = 0;
        for (int k = 0; k < PUNCH_COUNT && marks < 3; k++)
            if ((m & PUNCH_BIT(k)) && k != sel)
                sh_rect(x + 3 + marks++ * 4.5f, PUNCH_STRIP_Y + 4, 3, 3, rgba(colourful(t, k * 3 + k / 4), 0xFF));
        if ((c & 3) == 0) sh_rect(x + 0.5f, PUNCH_STRIP_Y + PUNCH_STRIP_H, PUNCH_STRIP_PITCH - 2.0f, 1.5f, rgba(t->ink, 0xFF));
        if (now) sh_tri(x + PUNCH_STRIP_PITCH / 2 - 1, PUNCH_STRIP_Y - 3, 3.0f, 1.5708f, rgba(t->ink, 0xFF));
    }
    if (app->seq.recording && app->seq.playing)
        ui_text(PUNCH_STRIP_X0 + 2, PUNCH_STRIP_Y - 1, 0.32f, rgba(t->pal[0], 0xFF), 0, "REC");
}

// The tab row: PLAY / PUNCH, and PUNCH's HOLD.
static void draw_fx_modes(const AppState *app) {
    const Theme *t = ui_theme();
    static const char *const names[2] = {"PLAY", "PUNCH"};
    for (int i = 0; i < 2; i++) {
        const bool sel = app->fx_punch == (i == 1);
        const uint32_t face = sel ? colourful(t, i + 3) : t->card;
        sticker(FX_MODE_X0 + i * FX_MODE_PITCH, TAB_Y, FX_MODE_W, TAB_H, face, !sel, names[i]);
    }
    // PUNCH-ins running while you're on PLAY: a dot on its sticker.
    if (!app->fx_punch && app->punch.active)
        sh_circle(FX_MODE_X0 + FX_MODE_PITCH + FX_MODE_W - 4, TAB_Y + 4, 3.0f + ((s_frame >> 3) & 1), rgba(t->pal[0], 0xFF));
    if (app->fx_punch) {
        const uint32_t face = app->punch_hold ? t->pal[0] : t->card;
        sticker(PUNCH_HOLD_X, TAB_Y, PUNCH_HOLD_W, TAB_H, face, app->punch_hold, app->punch_hold ? "HOLD: ON" : "HOLD");
    }
}

static void draw_fx_page(const AppState *app) {
    draw_fx_modes(app);
    if (app->fx_punch) {
        draw_punch_page(app);
        return;
    }
    draw_fx_stickers(app);
    draw_fx_pad(app);
    draw_fx_auto(app);
}

// -------------------------------------------------------- TAPE page ----

// A tape reel: a ring with three spokes, turning with the tape.
static void draw_reel(float x, float y, float r, float angle, uint32_t rgb) {
    const Theme *t = ui_theme();
    sh_ring(x, y, r, 2.5f, rgba(t->ink, 0xFF));
    for (int i = 0; i < 3; i++) sh_bar(x, y, r * 1.6f, 2.0f, angle + i * 2.094f, rgba(rgb, 0xFF));
    sh_circle(x, y, r * 0.3f, rgba(t->ink, 0xFF));
}

static void draw_tape_tracks(const AppState *app) {
    const Theme *t = ui_theme();
    const TapeStatus *tp = &app->tape;
    for (int k = 0; k < TAPE_TRACKS; k++) {
        const float y = TAPE_TRK_Y0 + k * TAPE_TRK_PITCH;
        const bool armed = tp->track == k;
        const uint32_t face = armed ? t->pal[k % THEME_PALETTE] : t->card;
        sticker(TAPE_TRK_X, y, TAPE_TRK_W, TAPE_TRK_H, face, false, 0);
        const uint32_t ink = ink_on(t, face);
        ui_text(TAPE_TRK_X + 4, y + 3, 0.45f, rgba(ink, 0xFF), 0, "%d", k + 1);
        // What's on it.
        const TapeLabel *l = &app->tape_on[k];
        const int parts = l->parts & ((1 << MIX_STRIPS) - 1);
        const bool all = l->parts & TAPE_HAS_MIX;
        int one = -1, n = 0;
        for (int p = 0; p < MIX_STRIPS; p++)
            if ((parts >> p) & 1) one = p, n++;
        const uint32_t sface = !tp->used[k] || n != 1 || all ? t->card : strip_rgb(t, one);
        const u32 stext = rgba(ink_on(t, sface), tp->used[k] ? 0xFF : 0x70);
        const float sx = TAPE_TRK_X + TAPE_SRC_DX, scx = sx + TAPE_SRC_W / 2.0f;
        sh_card(sx, y + 3, TAPE_SRC_W, 13, rgba(sface, 0xFF), rgba(t->ink, tp->used[k] ? 0xFF : 0x60), 0);
        char what[12] = "";
        if (n > 1 && !all) {  // "D+1+2"
            int c = 0;
            if ((parts >> MIX_DRUMS) & 1) what[c++] = 'D';
            if ((parts >> MIX_SHOTS) & 1) {
                if (c) what[c++] = '+';
                what[c++] = 'S';
            }
            for (int p = 0; p < PARTS; p++)
                if ((parts >> p) & 1) {
                    if (c) what[c++] = '+';
                    what[c++] = (char)('1' + p);
                }
            what[c] = 0;
        }
        ui_text(scx, y + 3.5f, 0.32f, stext, C2D_AlignCenter, "%s",
                !tp->used[k] ? "EMPTY" : all ? "ALL" : n > 1 ? what : n ? strip_name(one) : "TAKE");
        // Level meter along the bottom (dim while empty), and a "recording" dot.
        float lv = tp->level[k] * TAPE_SRC_W;
        sh_rect(sx, y + 18, TAPE_SRC_W, 3, rgba(t->ink, tp->used[k] ? 0x30 : 0x12));
        sh_rect(sx, y + 18, lv > TAPE_SRC_W ? TAPE_SRC_W : lv, 3, rgba(armed ? ink : t->pal[k % THEME_PALETTE], 0xFF));
        if (armed && tp->recording) sh_circle(TAPE_TRK_X + 7, y + 18, 2.5f, rgba(t->pal[0], 0xFF));
        // Mute stamp.
        const float mx = TAPE_TRK_X + TAPE_TRK_W - TAPE_MUTE_W;
        sh_rect(mx, y + 2, 1, TAPE_TRK_H - 4, rgba(t->ink, 0x60));
        ui_text(mx + TAPE_MUTE_W / 2.0f, y + 3, 0.42f, rgba(tp->muted[k] ? t->pal[0] : ink, tp->muted[k] ? 0xFF : 0x70),
                C2D_AlignCenter, "M");
        // Hold-to-wipe progress: a bar that fills across the sticker.
        if (app->tape_hold_track == k && app->tape_hold > 0.0f)
            sh_rect(TAPE_TRK_X + 2, y + TAPE_TRK_H - 5, (TAPE_TRK_W - 4) * app->tape_hold, 3, rgba(ink_on(t, face), 0xFF));
    }
    uint32_t lf = app->tape_link ? t->pal[3] : t->card;
    sticker(TAPE_TRK_X, TAPE_LINK_Y, TAPE_TRK_W, TAPE_LINK_H, lf, false, app->tape_link ? "SEQ LINK" : "NO LINK");
}

// TOOLS: the sheet over the window.
static void draw_tape_tools(const AppState *app) {
    const Theme *t = ui_theme();
    const TapeStatus *tp = &app->tape;
    sh_card(TAPE_WIN_X, TAPE_WIN_Y, TAPE_WIN_W, TAPE_WIN_H, rgba(t->card, 0xFF), rgba(t->ink, 0xFF), 3);
    const u32 ink = rgba(ink_on(t, t->card), 0xFF);
    const float y0 = TAPE_TOOL_Y, y1 = y0 + TAPE_TOOL_ROW, y2 = y1 + TAPE_TOOL_ROW, two = TAPE_TOOL_PITCH + TAPE_TOOL_W;
    const int k = tp->track, loop = tp->loop[k], slot = app->tape_on[k].slot;
    char label[24];
    snprintf(label, sizeof(label), "TAPE %d", k + 1);
    ui_text(TAPE_WIN_X + 5, y0 + 4, 0.36f, ink, 0, "BOUNCE");
    ui_text(TAPE_WIN_X + 5, y1 + 4, 0.36f, ink, 0, "%s", label);
    ui_text(TAPE_WIN_X + 5, y2 + 4, 0.36f, ink, 0, "SAMPLE");
    sticker(TAPE_TOOL_X, y0, 4 * TAPE_TOOL_PITCH + TAPE_TOOL_W, TAPE_TOOL_H, t->pal[0], false, "A PART ONTO THE TAPE...");
    if (loop) snprintf(label, sizeof(label), "LOOPS %d BAR%s", loop, loop > 1 ? "S" : "");
    else snprintf(label, sizeof(label), "NO LOOP");
    sticker(TAPE_TOOL_X, y1, two, TAPE_TOOL_H, loop ? t->pal[k % THEME_PALETTE] : t->card, loop > 0, 0);
    ui_text(TAPE_TOOL_X + two / 2 + (loop ? 2 : 0), y1 + (loop ? 5 : 3), 0.34f, rgba(ink_on(t, loop ? t->pal[k % THEME_PALETTE] : t->card), 0xFF), C2D_AlignCenter, "%s", label);
    const bool only = tp->used[k] && slot != TAPE_ANY_SLOT;
    if (only) snprintf(label, sizeof(label), "WITH PATTERN %c", 'A' + slot);
    else snprintf(label, sizeof(label), tp->used[k] ? "WITH ALL PATTERNS" : "EMPTY");
    const uint32_t f = only ? t->pal[slot % THEME_PALETTE] : t->card;
    sticker(TAPE_TOOL_X + 2 * TAPE_TOOL_PITCH, y1, 2 * TAPE_TOOL_PITCH + TAPE_TOOL_W, TAPE_TOOL_H, f, false, 0);
    ui_text(TAPE_TOOL_X + 2 * TAPE_TOOL_PITCH + (2 * TAPE_TOOL_PITCH + TAPE_TOOL_W) / 2.0f, y1 + 3, 0.34f, rgba(ink_on(t, f), 0xFF), C2D_AlignCenter, "%s", label);
    sticker(TAPE_TOOL_X, y2, two, TAPE_TOOL_H, colourful(t, 1), false, "SAVE BAR");
    if (!app->tape_sample[0]) {
        ui_text(TAPE_TOOL_X + 2 * TAPE_TOOL_PITCH, y2 + 4, 0.3f, ink, 0, "the bar under the line");
        return;
    }
    for (int p = 0; p < PARTS; p++) {  // ...and onto a part
        const char n[3] = {'>', (char)('1' + p), 0};
        sticker(TAPE_TOOL_X + (2 + p) * TAPE_TOOL_PITCH, y2, TAPE_TOOL_W, TAPE_TOOL_H, part_rgb(t, p), false, n);
    }
}

// BOUNCE: what, onto which track, and what happens to what's on that.
static void draw_bounce(const AppState *app) {
    const Theme *t = ui_theme();
    const TapeStatus *tp = &app->tape;
    sh_card(TAPE_WIN_X, TAPE_WIN_Y, TAPE_WIN_W, TAPE_WIN_H, rgba(t->card, 0xFF), rgba(t->ink, 0xFF), 3);
    const u32 ink = rgba(ink_on(t, t->card), 0xFF);
    const int src = app->bounce_src, track = app->bounce_track;
    float at;
    const BounceState st = bounce_state(&at);
    if (st != BOUNCE_OFF) {
        const float cx = TAPE_WIN_X + TAPE_WIN_W / 2.0f;
        char what[40];
        bounce_name(src, what, sizeof(what));
        ui_text(cx, TAPE_WIN_Y + 8, strlen(what) > 12 ? 0.4f : 0.5f, ink, C2D_AlignCenter, "%s  >  TAPE %d", what, track + 1);
        ui_text(cx, TAPE_WIN_Y + 27, 0.38f, ink, C2D_AlignCenter, "%s",
                st == BOUNCE_READY ? "waiting for silence..." : st == BOUNCE_REC ? "recording the pattern, once" : "...and what rings on after it");
        const float w = TAPE_WIN_W - 40;
        sh_rect(TAPE_WIN_X + 20, TAPE_WIN_Y + 45, w, 8, rgba(t->ink, 0x30));
        sh_rect(TAPE_WIN_X + 20, TAPE_WIN_Y + 45, w * at, 8, rgba(st == BOUNCE_TAIL && ((s_frame / 10) & 1) ? t->ink : t->pal[0], 0xFF));
        ui_text(cx, TAPE_WIN_Y + 59, 0.36f, ink, C2D_AlignCenter, "tap to cancel");
        return;
    }
    const float y0 = TAPE_TOOL_Y, y1 = y0 + TAPE_TOOL_ROW, y2 = y1 + TAPE_TOOL_ROW;
    ui_text(TAPE_WIN_X + 5, y0 + 4, 0.36f, ink, 0, "WHAT");
    ui_text(TAPE_WIN_X + 5, y1 + 4, 0.36f, ink, 0, "ONTO");
    for (int k = 0; k <= MIX_STRIPS; k++) {
        static const char *const kName[] = {"1", "2", "3", "DR", "SH", "ALL"};
        const int what = k < MIX_STRIPS ? 1 << k : TAPE_HAS_MIX;  // (any of the parts together, or everything)
        const uint32_t rgb = k < MIX_STRIPS ? strip_rgb(t, k) : colourful(t, k);
        const bool on = src & what;
        const float x = TAPE_TOOL_X + k * BNC_WHAT_PITCH;
        sticker(x, y0, BNC_WHAT_W, TAPE_TOOL_H, on ? rgb : t->card, on, kName[k]);
        if (!on && !bounce_empty(what)) sh_rect(x + 3, y0 + TAPE_TOOL_H - 4, BNC_WHAT_W - 6, 2, rgba(rgb, 0xFF));
    }
    for (int k = 0; k < TAPE_TRACKS; k++) {
        const char n[3] = {'T', (char)('1' + k), 0};
        const bool on = track == k;
        const float x = TAPE_TOOL_X + k * TAPE_TOOL_PITCH;
        sticker(x, y1, TAPE_TOOL_W, TAPE_TOOL_H, on ? t->pal[k % THEME_PALETTE] : t->card, on, n);
        if (!on && tp->used[k]) sh_rect(x + 3, y1 + TAPE_TOOL_H - 4, TAPE_TOOL_W - 6, 2, rgba(t->pal[k % THEME_PALETTE], 0xFF));
    }
    char label[24];
    if (!tp->used[track]) {
        snprintf(label, sizeof(label), "RECORD ONTO TAPE %c", '1' + track);
        ui_text(TAPE_WIN_X + 5, y2 + 4, 0.36f, ink, 0, "EMPTY");
        sticker(TAPE_TOOL_X, y2, BNC_GO_X + BNC_GO_W - TAPE_TOOL_X, TAPE_TOOL_H, t->pal[0], false, label);
        return;
    }
    const bool merge = app->bounce_merge;
    ui_text(TAPE_WIN_X + 5, y2 + 4, 0.3f, ink, 0, "IT'S USED:");
    sticker(TAPE_TOOL_X, y2, BNC_MERGE_W, TAPE_TOOL_H, merge ? colourful(t, 3) : t->card, merge, "MERGE");
    sticker(BNC_REPLACE_X, y2, BNC_REPLACE_W, TAPE_TOOL_H, merge ? t->card : colourful(t, 1), !merge, "REPLACE");
    sticker(BNC_GO_X, y2, BNC_GO_W, TAPE_TOOL_H, t->pal[0], false, "REC");
}

static void draw_tape_window(const AppState *app) {
    const Theme *t = ui_theme();
    const TapeStatus *tp = &app->tape;
    const float x0 = TAPE_WIN_X, y0 = TAPE_WIN_Y, w = TAPE_WIN_W, h = TAPE_WIN_H;
    sh_card(x0, y0, w, h, rgba(t->card, 0xFF), rgba(t->ink, 0xFF), 3);
    if (!tp->ok) {
        ui_text(x0 + w / 2, y0 + h / 2 - 8, 0.45f, rgba(ink_on(t, t->card), 0xFF), C2D_AlignCenter, "no memory for tape");
        return;
    }
    const float lane_h = (h - 6) / TAPE_TRACKS, bar = tp->bar > 0 ? tp->bar : 2, px_per_s = w / (TAPE_WIN_BARS * bar);
    for (int k = 0; k < TAPE_TRACKS; k++) {
        const float mid = y0 + 3 + lane_h * (k + 0.5f);
        if (tp->track == k) sh_rect(x0 + 2, mid - lane_h / 2, w - 4, lane_h, rgba(t->pal[k % THEME_PALETTE], 0x22));
        const uint8_t a = tp->muted[k] ? 0x40 : 0xE0;
        // The lanes scroll past a fixed playhead in the middle.
        for (float px = 3; px < w - 3; px += 2) {
            float secs = tp->seconds + (px - w / 2) / px_per_s;
            if (secs < 0 || secs >= tp->length) continue;
            int block = (int)(secs * TAPE_RATE / TAPE_PEAK_BLOCK);
            float pk = tape_peak(k, block) * (lane_h / 2 - 1);
            if (pk >= 0.5f) sh_rect(x0 + px, mid - pk, 1.5f, pk * 2, rgba(t->pal[k % THEME_PALETTE], a));
        }
        sh_rect(x0 + 3, mid, w - 6, 1, rgba(t->ink, 0x18));
    }
    // The beats, the bars (numbered), where the picked track's loop goes round; and the playhead.
    const int here = (int)(tp->seconds / bar * 4), loop = tp->loop[tp->track];
    for (int q = here - 9; q <= here + 9; q++) {
        const float px = w / 2 + (q * bar / 4 - tp->seconds) * px_per_s;
        if (q < 0 || px < 2 || px > w - 3 || q * bar / 4 > tp->length + 0.01f) continue;
        if (q % 4) {
            sh_rect(x0 + px, y0 + 2, 1, 3, rgba(t->ink, 0x80));
            continue;
        }
        const bool round = loop && (q / 4) % loop == 0;
        sh_rect(x0 + px, y0 + 2, round ? 2 : 1, h - 5, rgba(t->ink, round ? 0xC0 : 0x40));
        if (px < w - 16) ui_text(x0 + px + 3, y0 + 1, 0.3f, rgba(ink_on(t, t->card), 0xFF), 0, "%d", q / 4 + 1);
    }
    sh_rect(x0 + w / 2 - 1, y0 + 2, 2, h - 4, rgba(tp->recording ? t->pal[0] : t->ink, 0xFF));
    sh_tri(x0 + w / 2, y0 + 5, 4, 1.5708f, rgba(tp->recording ? t->pal[0] : t->ink, 0xFF));
}

static void draw_tape_transport(const AppState *app) {
    const Theme *t = ui_theme();
    const TapeStatus *tp = &app->tape;
    const float cy = TAPE_BTN_Y + TAPE_BTN_H / 2.0f;

    sticker(TAPE_REW_X, TAPE_BTN_Y, TAPE_BTN_W, TAPE_BTN_H, t->card, false, 0);
    u32 ic = rgba(ink_on(t, t->card), 0xFF);
    sh_rect(TAPE_REW_X + 7, cy - 5, 2.5f, 10, ic);
    sh_tri(TAPE_REW_X + 15, cy, 5, 3.14159f, ic);
    sh_tri(TAPE_REW_X + 23, cy, 5, 3.14159f, ic);

    uint32_t pf = tp->playing ? t->pal[3] : t->card;
    sticker(TAPE_PLAY_X, TAPE_BTN_Y, TAPE_BTN_W, TAPE_BTN_H, pf, false, 0);
    ic = rgba(ink_on(t, pf), 0xFF);
    if (tp->playing)
        sh_rect(TAPE_PLAY_X + TAPE_BTN_W / 2.0f - 5, cy - 5, 10, 10, ic);
    else
        sh_tri(TAPE_PLAY_X + TAPE_BTN_W / 2.0f + 1, cy, 7, 0.0f, ic);

    const bool armed = app->tape.recording || s_tape_armed_ui;
    uint32_t rf = armed ? (tp->recording && ((s_frame / 12) & 1) ? t->pal[0] : t->card) : t->card;
    sticker(TAPE_REC_X, TAPE_BTN_Y, TAPE_BTN_W, TAPE_BTN_H, rf, armed, 0);
    // The dot flips to ink when the blinking face is the dot's own colour.
    sh_circle(TAPE_REC_X + TAPE_BTN_W / 2.0f + (armed ? 2 : 0), cy + (armed ? 2 : 0), 5.5f,
              rgba(armed ? (rf == t->pal[0] ? t->ink : t->pal[0]) : t->ink, 0xFF));

    // Counter, with two reels that turn at the tape's speed.
    sh_card(TAPE_TIME_X, TAPE_BTN_Y, TAPE_TIME_W, TAPE_BTN_H, rgba(t->card, 0xFF), rgba(t->ink, 0xFF), 2);
    int bar, beat;
    tape_where(&bar, &beat);
    ui_text(TAPE_TIME_X + 24, TAPE_BTN_Y + 3, 0.42f, rgba(ink_on(t, t->card), 0xFF), C2D_AlignCenter, "%d.%d", bar, beat);
    static float reel;
    reel += tp->speed * 0.12f;
    draw_reel(TAPE_TIME_X + TAPE_TIME_W - 30, cy, 8, reel, t->pal[1]);
    draw_reel(TAPE_TIME_X + TAPE_TIME_W - 11, cy, 8, reel * 0.8f, t->pal[2]);

    sticker(TAPE_SMP_X, TAPE_BTN_Y, TAPE_SMP_W, TAPE_BTN_H, tp->bounce && ((s_frame / 12) & 1) ? t->card : colourful(t, 1), app->tape_tools, 0);
    ui_text(TAPE_SMP_X + TAPE_SMP_W / 2.0f + (app->tape_tools ? 2 : 0), TAPE_BTN_Y + (app->tape_tools ? 7 : 5), 0.36f,
            rgba(ink_on(t, colourful(t, 1)), 0xFF), C2D_AlignCenter, app->bounce_view ? "BACK" : "TOOLS");

    // Speed strip: reverse on the left, stop in the middle, normal at 3/4.
    const float sx = TAPE_WIN_X, sw = TAPE_WIN_W;
    sh_card(sx, TAPE_SPEED_Y, sw, TAPE_SPEED_H, rgba(t->card, 0xFF), rgba(t->ink, 0xFF), 2);
    C2D_DrawRectangle(sx + 2, TAPE_SPEED_Y + 2, 0.5f, sw / 2 - 2, TAPE_SPEED_H - 4, rgba(t->pal[0], 0x50),
                      rgba(t->pal[0], 0x00), rgba(t->pal[0], 0x50), rgba(t->pal[0], 0x00));
    C2D_DrawRectangle(sx + sw / 2, TAPE_SPEED_Y + 2, 0.5f, sw / 2 - 2, TAPE_SPEED_H - 4, rgba(t->pal[1], 0x00),
                      rgba(t->pal[1], 0x50), rgba(t->pal[1], 0x00), rgba(t->pal[1], 0x50));
    static const char *const marks[] = {"REV x2", "REV", "STOP", "x1", "x2"};
    for (int m = 0; m < 5; m++) {
        float mx = sx + 6 + (sw - 12) * m / 4.0f;
        sh_rect(mx - 0.5f, TAPE_SPEED_Y + 2, 1, 4, rgba(t->ink, 0x80));
        ui_text(mx + (m == 0 ? 14 : m == 4 ? -8 : 0), TAPE_SPEED_Y + 6, 0.3f, rgba(ink_on(t, t->card), 0x90),
                C2D_AlignCenter, "%s", marks[m]);
    }
    float knob = sx + 6 + (sw - 12) * (s_tape_speed_ui + 2.0f) / 4.0f;
    sh_tri(knob + 1.5f, TAPE_SPEED_Y + 3.5f, 6, 1.5708f, rgba(t->ink, 0xFF));
    sh_tri(knob, TAPE_SPEED_Y + 2, 6, 1.5708f, rgba(t->pal[2], 0xFF));
}

static void draw_tape_page(const AppState *app) {
    draw_tape_tracks(app);
    app->bounce_view ? draw_bounce(app) : app->tape_tools ? draw_tape_tools(app) : draw_tape_window(app);
    draw_tape_transport(app);
}

// ------------------------------------------------------------- keys ----

static void draw_key(const AppState *app, int k) {
    const Theme *t = ui_theme();
    const bool lit = app->key_lit[k], shots = shots_on_keys();
    const uint32_t face = t->pal[k % THEME_PALETTE];
    const float w = KEY_W - 5, h = KEYS_H - 3;
    const float x = k * KEY_W + 2 + (lit ? 3 : 0), y = KEYS_Y0 + (lit ? 3 : 0);

    // Pressed keys drop onto their shadow and turn into a white card.
    uint32_t key_face = lit ? t->card : face;
    sh_card(x, y, w, h, rgba(key_face, 0xFF), rgba(t->ink, 0xFF), lit ? 0 : 3);

    Motif m = {0};
    m.kind = kKeyMotif[k];
    m.x = x + w / 2;
    m.y = y + 34;
    m.size = lit ? 12.0f : 10.0f;
    m.angle = lit ? s_frame * 0.12f : -1.5708f;
    m.rgb = lit ? face : ink_on(t, face);
    m.seed = (uint32_t)k * 977u;
    motif_draw(&m, 0, 1.0f, lit ? 0xFF : 0x48, t->ink, lit ? 1.5f : 0.0f);

    uint32_t ink = ink_on(t, key_face);
    if (shots) {  // they play the pads ("VERSE.2", one of a SPLIT, keeps its number)
        const char *name = shot_full(k) ? app->shot[k].name : "---";
        const int n = (int)strlen(name);
        const bool piece = n > 6 && name[n - 2] == '.';
        ui_text(x + w / 2, y + 6, 0.32f, rgba(ink, shot_full(k) ? 0xFF : 0x80), C2D_AlignCenter, "%.*s%s", piece ? 4 : 6, name, piece ? name + n - 2 : "");
    } else {
        ui_text(x + w / 2, y + 5, app->mode == PLAY_DRUM ? 0.36f : 0.55f, rgba(ink, 0xFF), C2D_AlignCenter, "%s",
                music_key_label(k, app->mode));
    }
#ifdef __3DS__
    const char *button = controls_short(k);
#else
    const char *button = kButtonHints[k];
#endif
    ui_text(x + w / 2, y + 46, strlen(button) > 3 ? 0.32f : 0.4f, rgba(ink, 0xC0), C2D_AlignCenter, "%s", button);
}

void ui_draw_bottom(const AppState *app) {
    if (g_studio.page != ST_CLOSED) {
        ui_studio();
        return;
    }
    const Theme *t = ui_theme();
    C2D_DrawRectangle(0, 0, 0.5f, BOTTOM_W, BOTTOM_H, rgba(t->bg_a, 0xFF), rgba(t->bg_a, 0xFF), rgba(t->bg_b, 0xFF),
                      rgba(t->bg_b, 0xFF));
    if (!s_live_pad) {
        if (t->grid) sh_grid(0, 0, BOTTOM_W, BOTTOM_H, 16, rgba(t->grid_rgb, 0xFF));
        for (int i = 0; i < BG_MOTIFS; i++) motif_draw(&s_bg[i], 0, 1.0f, 0xE0, t->ink, 1.5f);
    }

#ifdef VM_SHARE
    if (g_share.open) { online_draw(); return; }
#endif
    if (app->page == PAGE_HOME) ui_draw_home(app);
    else draw_tabs(app);
    switch (app->page) {
        case PAGE_SEQ: draw_seq_page(app); break;
        case PAGE_SYNTH: draw_synth_page(app); break;
        case PAGE_MIX: draw_mix_page(app); break;
        case PAGE_FX: draw_fx_page(app); break;
        case PAGE_TAPE: draw_tape_page(app); break;
        case PAGE_SONGS: draw_songs_page(app); break;
        case PAGE_HOME: break;
        default: draw_sound_page(app); break;
    }
    if (app->page != PAGE_HOME && !(app->page == PAGE_SEQ && app->groove_view))
        for (int k = 0; k < MUSIC_KEYS; k++) draw_key(app, k);
    if (app->cursor_on) {  // story build: the pretend stylus
        const float cx = app->cursor_x, cy = app->cursor_y;
        if (app->cursor_down) {
            sh_ring(cx, cy, 9 + (s_frame % 10) * 0.6f, 2, rgba(t->pal[0], 0xC0));
            sh_circle(cx, cy, 4, rgba(t->pal[0], 0xFF));
        }
        // A stylus coming in from the bottom right, tip on the point.
        sh_bar(cx + 13, cy + 13, 30, 6, 0.785f, rgba(t->ink, 0xE0));
        sh_bar(cx + 12, cy + 12, 28, 3.5f, 0.785f, rgba(0xFFFFFF, 0xFF));
        sh_tri(cx + 2.5f, cy + 2.5f, 4, 3.927f, rgba(t->ink, 0xFF));
    }
    if (app->busy) {  // a slow job is about to run: say so
        sh_card(70, 80, 180, 50, rgba(t->pal[1], 0xFF), rgba(t->ink, 0xFF), 4);
        sh_floppy(84, 92, 26, rgba(t->pal[4], 0xFF), rgba(t->card, 0xFF), rgba(t->ink, 0xFF));
        ui_text(180, 94, 0.6f, rgba(ink_on(t, t->pal[1]), 0xFF), C2D_AlignCenter, "%s", app->busy);
    }
}
