// riffs.h -- one riff browser and set of actions for both front ends.
// Layout units cover the 320 x 216 area below the 3DS transport.
#pragma once

#include "grooves.h"
#include "songs.h"

#define RIFF_PAGE 4
#define RIFF_CELLS 24
#define RIFF_ROOT STORAGE_DIR "/riffs"

typedef enum {
    RF_LABEL, RF_CLOSE, RF_FACTORY, RF_MINE, RF_SAVE, RF_BACK, RF_NAME, RF_REPLACE,
    RF_GENRES, RF_PREV_GENRE, RF_NEXT_GENRE, RF_TEMPO, RF_SOUND, RF_UNDO,
    RF_PREV, RF_NEXT, RF_ALL, RF_GENRE, RF_TRACK = RF_GENRE + GROOVE_GENRES,
    RF_KIND = RF_TRACK + PARTS + 1, RF_PICK = RF_KIND + GROOVE_KINDS
} RiffAction;

typedef struct {
    int x, y, w, h, action, colour;  // -1 for a neutral card
    bool selected;
    char label[48], detail[40];    // detail for riff cards only
} RiffCell;

// Open on the track being edited (PARTS = drums). Filters persist between visits.
void riffs_open(int track);
int riffs_layout(RiffCell *cells, bool close_button);
typedef enum { RIFF_STAY, RIFF_CLOSE, RIFF_KEYBOARD, RIFF_TRACK } RiffResult;
RiffResult riffs_tap(int action);
int riffs_track(void);
void riffs_status(char *title, size_t size, const char **hint);
void riffs_named(const char *name);
