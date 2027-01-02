// Internal: what rg_export.c needs from the engine beyond rg_core.h.
#pragma once

#include "rg_core.h"
#include "rg_room.h"

// Puts the engine at the start of the song, playing, with every volume already reached.
// Says which tracks will be heard and gives the length of the song in bars.
uint32_t rg_offline_start(rg_engine *e, int heard[RG_TRACKS]);
void rg_offline_end(rg_engine *e, int over); // 1: from now on nothing new begins, whatever the arrangement says
// Like rg_render(), but adds each track to a stereo signal of its own, with no limiter, and what it sends into the room
// to a mono one. NULL = not wanted.
void rg_offline_render(rg_engine *e, float *const tracks[RG_TRACKS], float *const sends[RG_TRACKS], uint32_t frames);
const rg_room *rg_offline_room(const rg_engine *e);
