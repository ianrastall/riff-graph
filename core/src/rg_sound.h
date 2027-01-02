// Internal: sound that is ready to be mixed, and the user's own sounds.
#pragma once

#include "rg_core.h"

typedef struct riff_data {
    int16_t *lr; // full scale is this riff's own peak, so 16 bits lose nothing that can be heard
    float scale, room; // room: how much of it is sent there
    uint32_t body, total;
} riff_data;

struct rg_sound {
    int32_t bars, beats;
    riff_data whole, half; // half: in half time, if it has two bars
    // For the engine, once it has been replaced: when it may be freed.
    struct rg_sound *next;
    int32_t begun, done, unseen;
};
