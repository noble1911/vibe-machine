// The first eight actions are the playable keys in their on-screen order.
// Physical inputs use the same indices as their factory actions. The order
// is also the on-disk format in options.cfg.
#pragma once
#include <stdbool.h>
#include <stdint.h>

enum {
    CTL_DLEFT, CTL_DDOWN, CTL_DRIGHT, CTL_DUP, CTL_Y, CTL_B, CTL_A, CTL_X,
    CTL_CHORD, CTL_DRUM, CTL_NEXT, CTL_PLAY, CTL_PREV_PATCH, CTL_NEXT_PATCH,
    CTL_OCT_DOWN, CTL_OCT_UP, CTL_COUNT
};

void controls_reset(void);
void controls_swap(int a, int b);
bool controls_clash(int first, int second, int a, int b);
void controls_encode(char out[CTL_COUNT + 1]);
bool controls_decode(const char *text);
int controls_button(int action);
const char *controls_name(int action);
const char *controls_short(int action);
uint32_t controls_mask(int button);
uint32_t controls_translate(uint32_t raw);
int controls_bend(int dx, int dy, uint32_t logical_held);

// The guide gets raw presses. Swallow held buttons through their release so
// a button used to rebind Play can never start a song or quit on the way out.
void controls_filter(bool guide, uint32_t *down, uint32_t *held, uint32_t *up, uint32_t *repeat);
void controls_open(void);
void controls_press(uint32_t down, uint32_t held);
void controls_touch(int x, int y);
void controls_top(void);
void controls_bottom(void);
