// Remap the 3DS inputs once, before modifiers, note handling and shortcuts.
// Each action owns exactly one button. Only a complete permutation is loaded.
#include "controls.h"
#include <3ds.h>
#include <string.h>

static const uint32_t kMask[CTL_COUNT] = {
    KEY_DLEFT, KEY_DDOWN, KEY_DRIGHT, KEY_DUP, KEY_Y, KEY_B, KEY_A, KEY_X,
    KEY_L, KEY_R, KEY_SELECT, KEY_START, KEY_CPAD_LEFT, KEY_CPAD_RIGHT, KEY_CPAD_DOWN, KEY_CPAD_UP,
};
static const char *const kName[CTL_COUNT] = {
    "D-LEFT", "D-DOWN", "D-RIGHT", "D-UP", "Y", "B", "A", "X",
    "L", "R", "SELECT", "START", "PAD LEFT", "PAD RIGHT", "PAD DOWN", "PAD UP",
};
static const char *const kShort[CTL_COUNT] = {
    "<", "v", ">", "^", "Y", "B", "A", "X", "L", "R", "SEL", "START", "PAD<", "PAD>", "PADv", "PAD^",
};

static uint8_t s_button[CTL_COUNT];
static uint32_t s_blocked;
static const char kCode[] = "0123456789ABCDEF";

void controls_reset(void) {
    for (int i = 0; i < CTL_COUNT; i++) s_button[i] = i;
}

void controls_swap(int a, int b) {
    const uint8_t temp = s_button[a];
    s_button[a] = s_button[b];
    s_button[b] = temp;
}

// Preview a proposed swap. Opposite directions on one pad cannot be
// held together, even though the two assignments are individually valid.
bool controls_clash(int first, int second, int a, int b) {
    const uint32_t pair = kMask[s_button[first == a ? b : first == b ? a : first]] |
                          kMask[s_button[second == a ? b : second == b ? a : second]];
    return pair == (KEY_DLEFT | KEY_DRIGHT) || pair == (KEY_DUP | KEY_DDOWN) ||
           pair == (KEY_CPAD_LEFT | KEY_CPAD_RIGHT) || pair == (KEY_CPAD_UP | KEY_CPAD_DOWN);
}

void controls_encode(char out[CTL_COUNT + 1]) {
    for (int i = 0; i < CTL_COUNT; i++) out[i] = kCode[s_button[i]];
    out[CTL_COUNT] = 0;
}

bool controls_decode(const char *text) {
    uint8_t map[CTL_COUNT];
    unsigned seen = 0;
    if (strlen(text) != CTL_COUNT) return false;
    for (int i = 0; i < CTL_COUNT; i++) {
        const char *p = strchr(kCode, text[i]);
        if (!p) return false;
        map[i] = p - kCode;
        if (seen & (1u << map[i])) return false;
        seen |= 1u << map[i];
    }
    memcpy(s_button, map, sizeof(map));
    return true;
}

int controls_button(int action) { return s_button[action]; }
const char *controls_name(int action) { return kName[s_button[action]]; }
const char *controls_short(int action) { return kShort[s_button[action]]; }
uint32_t controls_mask(int button) { return kMask[button]; }

uint32_t controls_translate(uint32_t raw) {
    if (!raw) return 0;
    uint32_t mapped = 0, other = raw;
    for (int i = 0; i < CTL_COUNT; i++) {
        if (raw & kMask[s_button[i]]) mapped |= kMask[i];
        other &= ~kMask[i];
    }
    return mapped | other;  // keep touch and unrelated hardware flags unchanged
}

void controls_filter(bool guide, uint32_t *down, uint32_t *held, uint32_t *up, uint32_t *repeat) {
    if (guide) s_blocked = ~KEY_TOUCH;
    *down = controls_translate(*down & ~s_blocked);
    *up = controls_translate(*up & ~s_blocked);
    *repeat = controls_translate(*repeat & ~s_blocked);
    s_blocked &= *held;
    *held = controls_translate(*held & ~s_blocked);
}

// Preserve sub-threshold analogue movement on either axis. A digital
// button moved onto a bend direction produces the full two semitones.
static int amount(int action, int dx, int dy, uint32_t held) {
    const uint32_t key = kMask[s_button[action]];
    if (s_blocked & key) return 0;
    switch (key) {
        case KEY_CPAD_LEFT: return dx < 0 ? -dx : 0;
        case KEY_CPAD_RIGHT: return dx > 0 ? dx : 0;
        case KEY_CPAD_DOWN: return dy < 0 ? -dy : 0;
        case KEY_CPAD_UP: return dy > 0 ? dy : 0;
        default: return held & kMask[action] ? 150 : 0;
    }
}

int controls_bend(int dx, int dy, uint32_t held) {
    return amount(CTL_NEXT_PATCH, dx, dy, held) - amount(CTL_PREV_PATCH, dx, dy, held);
}
