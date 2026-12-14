// crewstock.c -- the synths MY SYNTHS comes with (crew.h): to play, and to
// take to bits.

#include <stdio.h>
#include <string.h>

#include "crew.h"

typedef struct {
    uint8_t kind, flavour, lock;
    float x, y, knob[CREW_KNOBS];
    uint8_t step[CREW_STEPS];
} StockOne;
typedef struct {
    uint8_t from, port, to;
    float amount;
} StockWire;
typedef struct {
    const char *name;
    float loud;           // the SPEAKER's
    uint8_t one_note;
    float glide;
    StockOne one[8];      // slots 2 on
    StockWire wire[14];   // amount 0: that's all
} Stock;

#define SPK CREW_SPEAKER
#define PAD CREW_PAD
static const Stock kStock[] = {
    {"NEON GROWL", 0.7f, 1, 0.25f,
     {{CR_SHAPER, 1, 0, 0.18f, 0.4f, {0.42f, 0.25f, 0.5f, 0.3f}, {0}},
      {CR_FILTER, 0, 0, 0.5f, 0.36f, {0.5f, 0.55f, 0.3f}, {0}},
      {CR_PUFF, 0, 0, 0.82f, 0.14f, {0.6f, 0.05f, 0.7f, 0.3f}, {0}},
      {CR_WOBBLE, 0, 1, 0.3f, 0.78f, {0.62f, 0}, {0}}},
     {{2, 0, 3, 0.7f}, {3, 0, 4, 0.6f}, {4, 0, SPK, 0.6f}, {5, 0, 2, 0.45f}, {5, 0, 3, 0.35f}, {PAD, 0, 3, 0.6f}, {PAD, 1, 5, 0.6f}}},
    {"BIG SUNSET", 0.75f, 0, 0,
     {{CR_WAVE, 0, 0, 0.18f, 0.4f, {0.5f, 0.5f, 0.6f}, {0}},
      {CR_WAVE, 0, 0, 0.18f, 0.7f, {0.25f, 0.54f, 0.3f}, {0}},
      {CR_FILTER, 0, 0, 0.5f, 0.42f, {0.6f, 0.2f, 0.3f}, {0}},
      {CR_PUFF, 0, 0, 0.82f, 0.12f, {0.75f, 0.62f, 0.8f, 0.72f}, {0}},
      {CR_ECHO, 0, 1, 0.56f, 0.8f, {0.6f, 0.4f, 0.5f}, {0}}},
     {{2, 0, 4, 0.55f}, {3, 0, 4, 0.4f}, {4, 0, 5, 0.6f}, {5, 0, SPK, 0.6f}, {5, 0, 6, 0.35f}, {6, 0, SPK, 0.4f}, {PAD, 0, 4, 0.6f}, {PAD, 1, 2, 0.1f}}},
    {"ROBOT LUNCH", 0.5f, 0, 0,
     {{CR_WAVE, 1, 0, 0.18f, 0.4f, {0.5f, 0.5f, 0.2f}, {0}},
      {CR_FILTER, 1, 0, 0.5f, 0.36f, {0.5f, 0.6f, 0.2f}, {0}},
      {CR_STEPPER, 0, 1, 0.38f, 0.8f, {0.6f}, {255, 60, 170, 0, 230, 110, 0, 200}}},
     {{2, 0, 3, 0.8f}, {3, 0, SPK, 0.7f}, {4, 0, 3, 0.5f}, {PAD, 0, 3, 0.6f}, {PAD, 1, 4, 0.5f}}},
    {"GLASS FROG", 0.88f, 0, 0,
     {{CR_WAVE, 2, 0, 0.5f, 0.4f, {0.5f, 0.5f, 0}, {0}},
      {CR_WAVE, 2, 0, 0.18f, 0.4f, {0.87f, 0.5f, 0}, {0}},
      {CR_PUFF, 0, 0, 0.2f, 0.72f, {0.62f, 0, 0, 0.55f}, {0}},
      {CR_PUFF, 0, 0, 0.82f, 0.14f, {0.78f, 0, 0, 0.7f}, {0}},
      {CR_ECHO, 0, 1, 0.56f, 0.78f, {0.6f, 0.45f, 0.5f}, {0}}},
     {{3, 0, 4, 0.7f}, {4, 0, 2, 0.6f}, {2, 0, 5, 0.75f}, {5, 0, SPK, 0.7f}, {5, 0, 6, 0.4f}, {6, 0, SPK, 0.4f}, {PAD, 0, 3, 0.4f}, {PAD, 1, 6, 0.5f}}},
    {"MUD BASS", 0.39f, 1, 0.15f,
     {{CR_WAVE, 0, 0, 0.18f, 0.38f, {0.25f, 0.5f, 0.25f}, {0}},
      {CR_WAVE, 2, 0, 0.18f, 0.68f, {0.12f, 0.5f, 0}, {0}},
      {CR_FILTER, 0, 0, 0.5f, 0.4f, {0.36f, 0.5f, 0.2f}, {0}},
      {CR_CRUNCH, 2, 0, 0.52f, 0.72f, {0.3f, 0.6f}, {0}},
      {CR_PUFF, 0, 0, 0.56f, 0.1f, {0.5f, 0, 0.2f, 0.2f}, {0}}},
     {{2, 0, 4, 0.7f}, {3, 0, SPK, 0.5f}, {4, 0, 5, 0.6f}, {5, 0, SPK, 0.55f}, {6, 0, 4, 0.45f}, {PAD, 0, 4, 0.6f}, {PAD, 1, 5, 0.5f}}},
    {"WIND UP TOY", 1.0f, 0, 0,
     {{CR_SHAPER, 2, 0, 0.18f, 0.4f, {0.3f, 0.62f, 0.5f, 0}, {0}},
      {CR_PUFF, 0, 0, 0.5f, 0.36f, {0.75f, 0, 0.3f, 0.45f}, {0}},
      {CR_STEPPER, 1, 1, 0.38f, 0.8f, {0.6f}, {30, 120, 220, 255, 160, 90, 200, 60}}},
     {{2, 0, 3, 0.8f}, {3, 0, SPK, 0.75f}, {4, 0, 2, 0.6f}, {PAD, 0, 2, 0.6f}, {PAD, 1, 4, 0.5f}}},
    {"SEA MONSTER", 0.22f, 0, 0,
     {{CR_NOISE, 1, 0, 0.18f, 0.4f, {0.7f}, {0}},
      {CR_FILTER, 1, 0, 0.5f, 0.38f, {0.48f, 0.85f, 1}, {0}},
      {CR_WOBBLE, 3, 0, 0.56f, 0.1f, {0.5f, 0}, {0}},
      {CR_PUFF, 0, 0, 0.82f, 0.16f, {0.8f, 0.6f, 0.8f, 0.75f}, {0}},
      {CR_WAVE, 2, 0, 0.2f, 0.72f, {0.25f, 0.5f, 0.4f}, {0}},
      {CR_ECHO, 0, 1, 0.56f, 0.78f, {0.8f, 0.6f, 0.5f}, {0}}},
     {{2, 0, 3, 0.9f}, {3, 0, 5, 0.9f}, {4, 0, 3, 0.25f}, {5, 0, SPK, 0.9f}, {6, 0, 5, 0.35f}, {5, 0, 7, 0.5f}, {7, 0, SPK, 0.6f}, {PAD, 0, 3, 0.5f}, {PAD, 1, 4, 0.6f}}},
    {"ANGRY KETTLE", 0.5f, 1, 0.3f,
     {{CR_WAVE, 2, 0, 0.18f, 0.4f, {0.5f, 0.5f, 0}, {0}},
      {CR_CRUNCH, 0, 0, 0.5f, 0.4f, {0.45f, 1}, {0}},
      {CR_PUFF, 0, 0, 0.56f, 0.1f, {0.6f, 0.45f, 0.6f, 0.4f}, {0}},
      {CR_FILTER, 0, 0, 0.52f, 0.74f, {0.68f, 0.4f, 0.4f}, {0}}},
     {{2, 0, 3, 0.7f}, {3, 0, 2, 0.35f}, {4, 0, 3, 0.4f}, {3, 0, 5, 0.6f}, {5, 0, SPK, 0.6f}, {PAD, 0, 3, 0.6f}, {PAD, 1, 5, 0.6f}}},
    {"CHATTY BASS", 0.58f, 1, 0.2f,
     {{CR_MORPH, 0, 0, 0.14f, 0.48f, {0.45f, 0.25f, 0.5f, 0.2f}, {0}},
      {CR_CRUNCH, 2, 0, 0.52f, 0.34f, {0.15f, 0.4f}, {0}},
      {CR_PUFF, 0, 0, 0.82f, 0.14f, {0.6f, 0.05f, 0.8f, 0.3f}, {0}},
      {CR_WOBBLE, 0, 1, 0.3f, 0.8f, {0.62f, 0}, {0}}},
     {{2, 0, 3, 0.85f}, {3, 0, 4, 0.75f}, {4, 0, SPK, 0.7f}, {5, 0, 2, 0.4f}, {PAD, 0, 2, 0.5f}, {PAD, 1, 5, 0.6f}}},
    {"ICE PARADE", 0.63f, 0, 0,
     {{CR_MORPH, 1, 0, 0.14f, 0.42f, {0.4f, 0.5f, 0.5f, 0.4f}, {0}},
      {CR_WAVE, 2, 0, 0.18f, 0.68f, {0.25f, 0.5f, 0.2f}, {0}},
      {CR_PUFF, 0, 0, 0.5f, 0.3f, {0.8f, 0.6f, 0.8f, 0.75f}, {0}},
      {CR_WOBBLE, 0, 0, 0.38f, 0.9f, {0.12f, 0}, {0}},
      {CR_ECHO, 0, 1, 0.6f, 0.75f, {0.6f, 0.5f, 0.5f}, {0}}},
     {{2, 0, 4, 0.6f}, {3, 0, 4, 0.3f}, {4, 0, SPK, 0.6f}, {5, 0, 2, 0.35f}, {4, 0, 6, 0.4f}, {6, 0, SPK, 0.45f}, {PAD, 0, 2, 0.5f}, {PAD, 1, 6, 0.5f}}},
    {"TIN DRAGON", 0.5f, 0, 0,
     {{CR_MORPH, 2, 0, 0.14f, 0.48f, {0.2f, 0.25f, 0.5f, 0.3f}, {0}},
      {CR_FILTER, 0, 0, 0.52f, 0.34f, {0.65f, 0.35f, 0.3f}, {0}},
      {CR_PUFF, 0, 0, 0.82f, 0.14f, {0.6f, 0, 0.7f, 0.35f}, {0}},
      {CR_STEPPER, 0, 1, 0.38f, 0.82f, {0.6f}, {40, 200, 90, 255, 0, 160, 230, 120}}},
     {{2, 0, 3, 0.85f}, {3, 0, 4, 0.7f}, {4, 0, SPK, 0.65f}, {5, 0, 2, 0.6f}, {PAD, 0, 2, 0.5f}, {PAD, 1, 3, 0.5f}}},
};

int crew_stock_count(void) { return (int)(sizeof(kStock) / sizeof(kStock[0])); }
const char *crew_stock_name(int i) { return i >= 0 && i < crew_stock_count() ? kStock[i].name : ""; }

void crew_stock(int i, Crew *c) {
    const Stock *s = &kStock[i >= 0 && i < crew_stock_count() ? i : 0];
    crew_blank(c);
    crew_remove(c, CREW_PAD + 1);  // (its WAVE)
    memset(c->name, 0, sizeof(c->name));
    snprintf(c->name, sizeof(c->name), "%s", s->name);
    CrewOne *spk = &c->one[CREW_SPEAKER];
    spk->knob[SPEAKER_LOUD] = s->loud;
    spk->knob[SPEAKER_GLIDE] = s->glide;
    spk->flavour = s->one_note;
    for (int k = 0; k < 8 && s->one[k].kind; k++) {
        const StockOne *from = &s->one[k];
        const int slot = crew_add(c, from->kind, from->x, from->y);
        if (slot < 0) continue;
        CrewOne *o = &c->one[slot];
        o->flavour = from->flavour;
        o->lock = from->lock;
        memcpy(o->knob, from->knob, sizeof(o->knob));
        memcpy(o->step, from->step, sizeof(o->step));
    }
    for (int k = 0; k < 14 && s->wire[k].amount > 0; k++) crew_connect(c, s->wire[k].from, s->wire[k].port, s->wire[k].to, s->wire[k].amount);
    crew_spread(c);
}
