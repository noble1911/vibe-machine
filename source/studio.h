// MY SYNTHS on the two-screen layout. All input geometry is in 320x240
// pixels. The display and stylus share the same cells, ports and wires.
#pragma once
#include "crew.h"

typedef enum { ST_CLOSED, ST_GRAPH, ST_ADD, ST_KNOBS, ST_WIRES, ST_LIST, ST_CONFIRM } StudioPage;
typedef enum { ST_IDLE, ST_BODY, ST_LINK, ST_PARAM, ST_STEPS, ST_AMOUNT } StudioDrag;
typedef enum { ST_DELETE, ST_REPLACE } StudioPrompt;
enum { ST_ROWS = 5, ST_LINK_POINTS = 13, ST_IN = -1, ST_OUT = 0, ST_UP = 1 };
enum { ST_PAD_X = 118, ST_PAD_Y = 56, ST_PAD_W = 190, ST_PAD_H = 92 };
enum { ST_BIG_X = 20, ST_BIG_Y = 60, ST_BIG_W = 280, ST_BIG_H = 156 };
typedef struct {
    StudioPage page;
    StudioDrag drag;
    StudioPrompt prompt;
    int cell[CREW_MAX]; // layout only, never saved on opening
    int node, wire, first, selected;
    int link, port; // a pending wire, also between two taps
    int x, y, start_x, start_y, knob;
    bool moved, changed;
    char name[CREW_NAME + 1];
} Studio;

extern Studio g_studio;
extern const int studio_kinds[CR_KINDS - 3];

static inline int studio_x(int cell) {
    return 40 + (cell % 4) * 80;
}
static inline int studio_y(int cell) {
    return 56 + (cell / 4) * 58;
}
static inline int studio_port_x(int cell, int port) {
    return studio_x(cell) + (port == ST_IN ? -26 : 26);
}
static inline int studio_port_y(int cell, int kind, int port) {
    return studio_y(cell) + (kind == CR_PAD ? (port ? 11 : -11) : 0);
}
static inline int studio_row_y(int r) {
    return 40 + r * 32;
}
static inline int studio_knob_y(int k) {
    return 78 + k * 36;
}
static inline int studio_strip_x(int i, int n) {
    return 2 + i * 316 / n;
}
static inline int studio_strip_w(int i, int n) {
    return studio_strip_x(i + 1, n) - studio_strip_x(i, n) - 4;
}

void studio_wire_points(int index, float xy[ST_LINK_POINTS][2]);
void studio_pad_pos(int x, int y, float *nx, float *ny);
bool studio_fits(int slot, int port);
void studio_enter(bool library);
void studio_press(int x, int y, bool (*ask)(char *, const char *));
void studio_move(int x, int y);
void studio_lift(void);
void ui_studio(void);
void ui_studio_pad(void);
