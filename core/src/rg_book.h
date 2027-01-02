// Internal: riffs written down as text, all that come after the first RG_IN_CODE.
#pragma once

#include "rg_core.h"
#include "rg_kit.h"

#define RG_IN_CODE 122 // those are written in rg_riffs.c

// Which eight notes the signs of a figure stand for, in each of the four bars.
typedef enum rg_notes {
    N_NONE = 0, // a tune: it names its notes
    N_LOW,      // for a bass: root, fifth, octave, sixth or seventh, third, a step towards the next bar, second, low fifth
    N_CHORD,    // four notes close together, three above them, and the root far below
    N_MID,      // the same chords higher up, as a ladder
    N_WIDE,     // a ladder from low to high
    N_HIGH,     // a ladder for small bright things
    N_STRINGS,  // a guitar chord, string by string; 0 is the lowest. # strums down, * up
    N_SETS
} rg_notes;

// One instrument and what it plays.
//
// Drums: one sign for each step. X loud, x less so, o soft, . nothing. `ring` is how many steps a hit lasts, 0: all of it.
// A figure: one sign for each step. 0 to 7 play a note of the set, A to H the same with an accent, a to h softly; # the
// first four together, * the same softly. A note lasts until the next one or a comma, and `ring` steps longer.
// Both are repeated until the riff is full.
// A tune: "c4:6 e4:2! - a3+e4:8, | ..." - note, octave, steps; without steps as long as the last one; + for more than one at a
// time; ! loud, a comma soft; - is a rest and | the end of a bar.
// Spaces are for the eye.
typedef struct rg_line {
    uint8_t who, drum, notes;
    float amp, pan, ring;
    const char *at;
} rg_line;

typedef struct rg_page {
    rg_riff_info info;
    float echo; // how much of one, a beat and a half behind (a beat in 3/4)
    rg_line lines[6];
} rg_page;

extern const rg_page rg_book[RG_RIFFS - RG_IN_CODE];
extern const signed char rg_note_sets[N_SETS][4][8]; // 0: no note
