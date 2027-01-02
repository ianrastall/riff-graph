// Internal: sound that is ready to be mixed, and the user's own sounds.
#pragma once

#include "rg_core.h"

typedef struct riff_data {
    int16_t *lr; // full scale is this riff's own peak, so 16 bits lose nothing that can be heard
    float scale, room; // room: how much of it is sent there
    uint32_t body, total;
} riff_data;

// Where a riff at this speed is kept.
static inline int rg_speed(int32_t riff) { return riff & RG_HALF_TIME ? 1 : riff & RG_DOUBLE_TIME ? 2 : 0; }

// How long something of this many bars is at the speed of this riff; 0 if it cannot have that speed.
static inline uint32_t rg_bars_at_speed(uint32_t bars, int32_t riff) {
    switch (riff & RG_SPEEDS) {
    case 0: return bars;
    case RG_HALF_TIME: return bars == 2u ? 4u : 0u;
    case RG_DOUBLE_TIME: return bars / 2u;
    default: return 0u;
    }
}

struct rg_sound {
    int32_t bars, beats;
    riff_data at[3]; // at its own speed; in half time, if it has two bars; in double time
    // For the engine, once it has been replaced: when it may be freed.
    struct rg_sound *next;
    int32_t begun, done, unseen;
};
