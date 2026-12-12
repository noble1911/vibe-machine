// widgets.h -- the phone UI's building blocks: rectangles, fingers, and
// controls drawn with shapes.c in the theme's colours.
//
// Immediate mode: a page draws its controls every frame, and each call
// both draws the control and says what a finger did to it. Sizes are in dp
// (phone.c sets the scale). A finger belongs to the control it went down
// on until it lifts, so ten fingers can work ten controls.
#pragma once

#include <3ds.h>
#include <citro2d.h>
#include <stdbool.h>
#include <stdint.h>

#include "core.h"
#include "theme.h"
#include "ui_style.h"

// ------------------------------------------------------------- rectangles
typedef struct {
    float x, y, w, h;
} R;
static inline R rect(float x, float y, float w, float h) { return (R){x, y, w, h}; }
static inline R inset(R r, float m) { return (R){r.x + m, r.y + m, r.w - 2 * m, r.h - 2 * m}; }
static inline bool in_rect(R r, float x, float y) { return x >= r.x && x < r.x + r.w && y >= r.y && y < r.y + r.h; }
// A slice off one side of *r, and a gap.
R cut_top(R *r, float h, float gap);
R cut_bottom(R *r, float h, float gap);
R cut_left(R *r, float w, float gap);
R cut_right(R *r, float w, float gap);
R col(R r, int n, int i, float gap);  // column i of n
R row(R r, int n, int i, float gap);

// ---------------------------------------------------------------- fingers
typedef struct {
    bool on;
    int32_t id;
    float x, y, x0, y0;  // now, and where it went down
    float px, py;        // last frame
    bool down, up;       // this frame (a tap is seen as both, a frame apart)
    bool moved;          // has left the spot it went down on
    int owner;           // the control it belongs to (0: none yet, -1: nobody)
    unsigned t;          // the frame it went down
    float v, v2;         // the control's own notes
    int i;
} Finger;
extern Finger g_fingers[FINGERS];

// From the touchscreen (device pixels), any time between frames.
void touch_down(int32_t id, float x, float y);
void touch_move(int32_t id, float x, float y);
void touch_up(int32_t id);
void touch_all_up(void);

void touch_frame_begin(float dp);  // dp: pixels per dp
void touch_frame_end(void);

// While a sheet is open only its own controls (layer 1) answer.
void w_layer(int layer);
void w_open_layer(int layer);

// Control ids: one per call site and index. Each file defines its FILE_ID.
#define ID(i) ((FILE_ID << 24) | (__LINE__ << 10) | (int)(i))

Finger *claim(int id, R r);  // a finger that just went down in r, now id's (or NULL)
Finger *held(int id);        // the finger id has (its last frame included), or NULL

// --------------------------------------------------------------- drawing
extern unsigned g_tick;  // frames, for animation
// The theme's colours by number, any number. One that can't be told from a
// plain card (some themes have white) gives way to the next.
uint32_t hue(int i);
static inline u32 opaque(uint32_t rgb) { return rgba(rgb, 0xFF); }
uint32_t track_rgb(int track);  // parts 0..2, then the drums

typedef enum { LEFT, CENTER, RIGHT } Align;
// Text with its capitals centred on cy; size in dp. Shrunk to fit max_w (0: as it is).
void text(float x, float cy, float size, u32 c, Align a, float max_w, const char *s);
void textf(float x, float cy, float size, u32 c, Align a, float max_w, const char *fmt, ...);
void card(R r, uint32_t face, bool sunk);  // a sticker with its hard shadow; returns nothing to press
void corner(R r, uint32_t rgb);  // a card's bottom right corner, in this colour
void flat(R r, uint32_t face, uint32_t edge);  // no shadow
// A group of controls, under a tag that says what they're for and a line
// across (or no label: NULL, just the space). Takes h (plus the tag) off the
// page and gives back where the controls go, as wide as the page.
R section(R *page, float h, const char *label);
R section_bottom(R *page, float h, const char *label);
R panel(R all, const char *label);  // ...in a rectangle of your own
void burst(float x, float y, int n, float size);  // motifs fly out (the pads, the drums)
void bursts_draw(void);
void clip(R r);
void unclip(void);

typedef enum { IC_PLAY, IC_STOP, IC_REC, IC_MINUS, IC_PLUS, IC_LEFT, IC_RIGHT, IC_UP, IC_DOWN, IC_UNDO, IC_REDO, IC_DICE,
               IC_CLEAR, IC_REWIND, IC_PADS, IC_GRID, IC_WAVE, IC_BOLT, IC_FADERS, IC_TAPE, IC_FLOPPY, IC_CLOSE } Icon;
void icon(Icon i, float cx, float cy, float s, u32 c, u32 back);

// --------------------------------------------------------------- controls
// How a button looks: a switch that's off is a plain card with a corner in
// its colour, one that's on is filled and pressed in; something to do, rather
// than to switch, is always in its colour. (A bool will do for the switches.)
enum { OFF, ON, ACT };
bool button(int id, R r, uint32_t face, int on, const char *label);       // on release
bool button_now(int id, R r, uint32_t face, int on, const char *label);   // as it's touched
// A button with room for a figure left of its label: where, how big, and the
// colour that shows on it.
typedef struct {
    float x, y, size;
    uint32_t rgb;
} Spot;
bool spot_button(int id, R r, uint32_t face, int on, bool now, const char *label, Spot *at);
bool creature_button(int id, R r, uint32_t face, int on, int sound, int track, const char *label);  // with its mascot (its track's, or -1)
bool icon_button(int id, R r, uint32_t face, int on, Icon ic);
bool icon_button_now(int id, R r, uint32_t face, int on, Icon ic);
bool icon_repeat(int id, R r, uint32_t face, Icon ic);  // repeats while held
// Tap, or hold: 1 tapped, 2 held long enough (once; a bar fills meanwhile).
int hold_button(int id, R r, uint32_t face, int on, const char *label);
// A finger anywhere along it sets it. True while it's being set.
bool slider(int id, R r, uint32_t face, float *v, const char *label, const char *value);
bool slider_mid(int id, R r, uint32_t face, float *v, const char *label, const char *value);  // filled from the middle
// Moves with the finger, from where it was; tapped twice: back to def.
float fader_y(R r, float v);  // ...where its cap's middle is
bool fader(int id, R r, uint32_t face, float *v, float def, float meter, bool dim);
// A pad: true while a finger is on it (x, y 0..1, y up). *lifted: it just let go.
bool xy_pad(int id, R r, float *x, float *y, bool *lifted);

// A list that scrolls. Rows are drawn by `draw`; returns the row tapped, or -1.
typedef struct {
    float y, v;  // how far it's scrolled (dp), and how fast
} Scroll;
int list(int id, R r, Scroll *s, int n, float row_h, void (*draw)(int i, R r, bool pressed));
void scroll_to(Scroll *s, int i, float row_h, float view_h);
