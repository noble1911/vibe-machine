// riffs.h -- one riff browser and set of actions for both front ends.
// Layout units cover the 320 x 216 area below the 3DS transport.
#pragma once

#include "grooves.h"
#include "songs.h"

#define RIFF_PAGE 4
// Header, tracks, type filters, genre / tempo / sound, results and both page arrows.
#define RIFF_CELLS (4 + (PARTS + 1) + (GROOVE_KINDS + 1) + 5 + RIFF_PAGE + 4)
#define RIFF_ROOT STORAGE_DIR "/riffs"
#define RIFF_COLUMNS 32
#define RIFF_ROWS 7

// Low pitch / kick at bit 0. Four-bar riffs combine adjacent steps.
typedef struct {
    uint8_t width, dots[RIFF_COLUMNS], held[RIFF_COLUMNS];
} RiffPreview;

typedef struct {
    const char *instrument, *name;
    int colour, sound;
    bool empty;
} RiffTrack;

typedef enum {
    RF_LABEL, RF_CLOSE, RF_FACTORY, RF_MINE, RF_SAVE, RF_BACK, RF_NAME, RF_REPLACE,
    RF_GENRES, RF_PREV_GENRE, RF_NEXT_GENRE, RF_TEMPO, RF_SOUND, RF_UNDO,
    RF_PREV, RF_NEXT, RF_ALL, RF_GENRE, RF_TRACK = RF_GENRE + GROOVE_GENRES,
    RF_KIND = RF_TRACK + PARTS + 1, RF_PICK = RF_KIND + GROOVE_KINDS
} RiffAction;

typedef struct {
    int x, y, w, h, action, colour;  // -1 for a neutral card
    bool selected;
    char label[48], detail[40];
    const RiffPreview *preview;
} RiffCell;

typedef struct {
    RiffCell cells[RIFF_CELLS];
    int count;
} RiffLayout;

// Open on the track being edited (PARTS = drums). Filters persist between visits.
void riffs_open(int track);
void riffs_layout(RiffLayout *layout, bool close_button);
typedef enum { RIFF_STAY, RIFF_CLOSE, RIFF_KEYBOARD, RIFF_TRACK } RiffResult;
RiffResult riffs_tap(int action);
int riffs_track(void);
RiffTrack riffs_info(int track);
int riffs_slot(void);
const char *riffs_hint(void);
void riffs_named(const char *name);
