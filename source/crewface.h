// Shared MY SYNTHS colours, animations and live meter.
#pragma once
#include "crewplay.h"

uint32_t crew_grey(void);
uint32_t crew_rgb(int kind);
uint32_t crew_hue(int i);   // hue(), but never one that's lost in the dark
uint32_t crew_floor(void);
const CrewWatch *crew_live(void);  // the current part's, as they play
enum { CREW_AWAKE, CREW_ASLEEP, CREW_PALE };  // (pale: not one of those you could wire this to)
void crew_one(const CrewOne *o, float x, float y, float r, float loud, float at, int look);
