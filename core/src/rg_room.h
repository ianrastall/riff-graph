// Internal: the room that everything is played in.
//
// A wooden hall, worked out from its size and what it is made of; nothing in it is a recording. The first reflections depend
// on where somebody sits, so each riff gets those of its family when it is rendered. What follows is the same for
// everybody and is added while playing, once for all tracks together.
#pragma once

#include <stdint.h>

#include "rg_spectra.h"

#define RG_OWN_PLACE 8 // where the user's sounds are; before it, one place for each family

typedef struct rg_room { // read-only once it is made
    uint32_t block, parts;  // the reverberation is cut into this many parts of `block` frames
    size_t size;            // block * 2
    float *re, *im;         // the spectra of the parts; left is the real side of the sound, right the imaginary one
    double seconds[9];      // to fall by 60 dB, in octaves from 63 Hz
} rg_room;

int rg_room_make(rg_room *r, double rate); // 0 if out of memory
void rg_room_free(rg_room *r);
float rg_room_level(int place); // of the reverberation: the farther away, the louder beside the sound itself

// The first reflections from one place.
typedef struct rg_early {
    size_t size;
    float *re[2], *im[2];
} rg_early;
int rg_early_make(rg_early *e, double rate, int place);
void rg_early_free(rg_early *e);
int rg_early_add(const rg_early *e, float *lr, uint32_t frames); // to stereo, in place. 0 if out of memory

// The reverberation of one signal. Takes nothing away from it and delays nothing: it just begins a little later.
typedef struct rg_tail {
    const rg_room *room;
    rg_spectra f;
    float *memory, *in, *left, *right, *re, *im;
    uint32_t at, part, quiet;
} rg_tail;
int rg_tail_make(rg_tail *t, const rg_room *room);
void rg_tail_free(rg_tail *t);
void rg_tail_clear(rg_tail *t);
void rg_tail_run(rg_tail *t, const float *mono, float *lr, uint32_t frames); // adds to `lr`; never allocates
