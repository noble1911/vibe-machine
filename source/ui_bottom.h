// ui_bottom.h -- what the touchscreen's drawing files share.
#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "app.h"
#include "riffs.h"
#include "theme.h"

// A sticker button: card + centred label (or none: 0), raised unless `down`.
void sticker(float x, float y, float w, float h, uint32_t face, bool down, const char *label);
// Palette colours that are neither near-white nor near-black, so fills
// always read against the white card.
uint32_t colourful(const Theme *t, int i);
void ui_riff_preview(const RiffPreview *preview, float x, float y, float w, float h, uint32_t colour);

void ui_draw_home(const AppState *app);  // ui_home.c
