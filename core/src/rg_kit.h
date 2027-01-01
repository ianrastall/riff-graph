// Internal: the recorded notes and drum hits, packed by tools/make_kit.py.
#pragma once

#include <stddef.h>
#include <stdint.h>

// Instrument numbers as stored in the kit. Drums are labelled by rg_kit_drum,
// everything else by nominal MIDI note.
typedef enum rg_kit_instrument {
    KIT_DRUMS = 0, KIT_BASS, KIT_PIANO_SOFT, KIT_PIANO_FIRM, KIT_GUITAR, KIT_PICK_BASS, KIT_STEEL_GUITAR,
    KIT_MARIMBA, KIT_VIBES
} rg_kit_instrument;

// A name ending in _2 is a second take of the one before it.
typedef enum rg_kit_drum {
    HIT_KICK = 0, HIT_SOFT_KICK, HIT_SNARE, HIT_SNARE_2, HIT_GHOST, HIT_GHOST_2, HIT_CROSS_STICK,
    HIT_HAT, HIT_HAT_2, HIT_SOFT_HAT, HIT_SOFT_HAT_2, HIT_HALF_HAT, HIT_OPEN_HAT, HIT_PEDAL_HAT,
    HIT_RIDE, HIT_RIDE_2, HIT_RIDE_BELL, HIT_HIGH_TOM, HIT_LOW_TOM,
    HIT_SHAKE_DOWN, HIT_SHAKE_DOWN_2, HIT_SHAKE_UP, HIT_SHAKE_UP_2, HIT_TAMBOURINE, HIT_TAMBOURINE_2,
    HIT_CONGA, HIT_CONGA_2, HIT_CONGA_HEEL, HIT_TUMBA, HIT_BONGO_HIGH, HIT_BONGO_HIGH_2, HIT_BONGO_LOW,
    HIT_CLAP, HIT_CLAP_2, HIT_CAJON_SLAP, HIT_CAJON_BASS, HIT_CAJON_SOFT
} rg_kit_drum;

#define RG_KIT_RATE 48000.0

typedef struct rg_kit {
    const uint8_t *bytes;
    size_t size;
} rg_kit;

typedef struct rg_kit_note {
    const uint8_t *pcm; // 16-bit little-endian mono, not necessarily aligned
    uint32_t frames;
    double midi; // measured pitch, not the nominal one; for drums, semitones to retune by
    double gain;
} rg_kit_note;

// Checks the whole table, so later lookups cannot read outside the file or give absurd numbers.
int rg_kit_valid(const rg_kit *kit);
int rg_kit_drum_hit(const rg_kit *kit, rg_kit_drum which, rg_kit_note *out);
// The recording closest in pitch to `midi`, if there is one near enough to sound natural.
int rg_kit_nearest(const rg_kit *kit, rg_kit_instrument instrument, double midi, rg_kit_note *out);
