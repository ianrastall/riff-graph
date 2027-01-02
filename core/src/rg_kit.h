// Internal: the recorded notes and drum hits, packed by tools/make_kit.py.
#pragma once

#include <stddef.h>
#include <stdint.h>

// Instrument numbers as stored in the kit. Drums are labelled by rg_kit_drum,
// everything else by nominal MIDI note.
typedef enum rg_kit_instrument {
    KIT_DRUMS = 0, KIT_BASS, KIT_PIANO_SOFT, KIT_PIANO_FIRM, KIT_GUITAR, KIT_PICK_BASS, KIT_STEEL_GUITAR,
    KIT_MARIMBA, KIT_VIBES, KIT_VINTAGE_BASS, KIT_HARP, KIT_THUMB_PIANO, KIT_HARMONICA, KIT_ORGAN, KIT_GLOCKENSPIEL,
    KIT_BALAFON, KIT_VIOLIN, KIT_VIOLIN_PLUCKED, KIT_CELLO, KIT_CELLO_PLUCKED, KIT_STRINGS, KIT_STRINGS_PLUCKED, KIT_DOUBLE_BASS,
    KIT_FLUTE, KIT_CLARINET, KIT_OBOE, KIT_BASSOON, KIT_ZITHER,
    KIT_INSTRUMENTS // how many
} rg_kit_instrument;

// A name ending in _2 is a second take of the one before it.
typedef enum rg_kit_drum {
    HIT_KICK = 0, HIT_SOFT_KICK, HIT_SNARE, HIT_SNARE_2, HIT_GHOST, HIT_GHOST_2, HIT_CROSS_STICK,
    HIT_HAT, HIT_HAT_2, HIT_SOFT_HAT, HIT_SOFT_HAT_2, HIT_HALF_HAT, HIT_OPEN_HAT, HIT_PEDAL_HAT,
    HIT_RIDE, HIT_RIDE_2, HIT_RIDE_BELL, HIT_HIGH_TOM, HIT_LOW_TOM,
    HIT_SHAKE_DOWN, HIT_SHAKE_DOWN_2, HIT_SHAKE_UP, HIT_SHAKE_UP_2, HIT_TAMBOURINE, HIT_TAMBOURINE_2,
    HIT_CONGA, HIT_CONGA_2, HIT_CONGA_HEEL, HIT_TUMBA, HIT_BONGO_HIGH, HIT_BONGO_HIGH_2, HIT_BONGO_LOW,
    HIT_CLAP, HIT_CLAP_2, HIT_CAJON_SLAP, HIT_CAJON_BASS, HIT_CAJON_SOFT,
    HIT_BLOCK_HIGH, HIT_BLOCK_HIGH_2, HIT_BLOCK_LOW, HIT_BLOCK_LOW_2, HIT_CLAVES, HIT_CLAVES_2, HIT_COWBELL, HIT_COWBELL_2,
    HIT_GUIRO_SHORT, HIT_GUIRO_LONG, HIT_CABASA, HIT_CABASA_2, HIT_CABASA_ACCENT, HIT_AGOGO_HIGH, HIT_AGOGO_HIGH_2, HIT_AGOGO_LOW,
    HIT_TRIANGLE_SHUT, HIT_TRIANGLE_SHUT_2, HIT_TRIANGLE, HIT_TIMBALE_HIGH, HIT_TIMBALE_HIGH_2, HIT_TIMBALE_LOW,
    HIT_DARBUKA_DOUM, HIT_DARBUKA_TEK, HIT_DARBUKA_KA, HIT_FRAME_LOW, HIT_FRAME_HIGH, HIT_FRAME_SHUT,
    HIT_LOG_HIGH, HIT_LOG_HIGH_2, HIT_LOG_LOW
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
