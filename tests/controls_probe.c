// Host-side 3DS mapping checks using the same HID constants as the Android shim.
#include <3ds.h>
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "controls.h"

int main(void) {
    char saved[CTL_COUNT + 1], check[CTL_COUNT + 1];
    controls_reset();
    assert(!controls_clash(CTL_CHORD, CTL_DRUM, CTL_CHORD, CTL_DLEFT));
    controls_swap(CTL_CHORD, CTL_DLEFT);
    assert(controls_clash(CTL_CHORD, CTL_DRUM, CTL_DRUM, CTL_DRIGHT));
    assert(!controls_clash(CTL_CHORD, CTL_DRUM, CTL_DRUM, CTL_DDOWN));
    assert(controls_clash(CTL_NEXT, CTL_NEXT_PATCH, CTL_NEXT, CTL_PREV_PATCH));
    controls_reset();
    controls_encode(saved);
    assert(!strcmp(saved, "0123456789ABCDEF"));
    assert(controls_translate(0xffffffffu) == 0xffffffffu);
    for (int i = 0; i < CTL_COUNT; i++) {
        for (int j = i; j < CTL_COUNT; j++) {
            controls_swap(i, j);
            controls_encode(saved);
            controls_reset();
            assert(controls_decode(saved));
            for (int k = 0; k < CTL_COUNT; k++) {
                int physical = k == i ? j : k == j ? i : k;
                assert(controls_button(k) == physical);
                assert(controls_translate(controls_mask(physical) | KEY_TOUCH) == (controls_mask(k) | KEY_TOUCH));
            }
            controls_reset();
        }
    }
    controls_swap(CTL_OCT_UP, CTL_A);
    controls_swap(CTL_CHORD, CTL_X);
    controls_encode(saved);
    assert(controls_translate(KEY_X | KEY_CPAD_UP | KEY_A) == (KEY_L | KEY_A | KEY_CPAD_UP));
    assert(!controls_decode(""));
    assert(!controls_decode("0123456789ABCDE"));
    assert(!controls_decode("0123456789ABCDEFF"));
    assert(!controls_decode("0123456789ABCDE0"));
    assert(!controls_decode("0123456789ABCDEG"));
    controls_encode(check);
    assert(!strcmp(saved, check));

    uint32_t down = KEY_START | KEY_TOUCH, held = down, up = 0, repeat = down;
    controls_filter(true, &down, &held, &up, &repeat);
    assert(down == KEY_TOUCH && held == KEY_TOUCH && repeat == KEY_TOUCH);
    controls_swap(CTL_PLAY, CTL_B);
    down = KEY_X, held = KEY_START | KEY_X, up = KEY_TOUCH, repeat = held;
    controls_filter(false, &down, &held, &up, &repeat);
    assert(down == KEY_L && held == KEY_L && up == KEY_TOUCH && repeat == KEY_L);
    down = held = repeat = 0, up = KEY_X | KEY_START;
    controls_filter(false, &down, &held, &up, &repeat);
    assert(up == KEY_L);
    assert(controls_translate(KEY_START) == KEY_B);
    assert(controls_translate(KEY_B) == KEY_START);

    controls_reset();
    assert(controls_bend(43, 0, 0) == 43 && controls_bend(-98, 40, 0) == -98);
    controls_swap(CTL_PREV_PATCH, CTL_OCT_UP);
    controls_swap(CTL_NEXT_PATCH, CTL_Y);
    assert(controls_bend(-75, 70, 0) == -70);
    assert(controls_bend(75, -70, 0) == 0);
    assert(controls_bend(0, 0, controls_translate(KEY_Y)) == 150);
    puts("controls: every binding pair, chords, storage, exit filtering and pitch bend passed");
    return 0;
}
