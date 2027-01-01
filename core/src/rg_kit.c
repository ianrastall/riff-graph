#include "rg_kit.h"

#include <math.h>
#include <string.h>

typedef struct entry {
    uint32_t instrument, label;
    float midi, gain;
    uint32_t frames, offset; // offset in samples from the end of the table
} entry;

enum { HEADER = 8 };

static uint32_t entry_count(const rg_kit *kit) {
    uint32_t n;
    memcpy(&n, kit->bytes + 4, sizeof n);
    return n;
}

static entry entry_at(const rg_kit *kit, uint32_t i) {
    entry e;
    memcpy(&e, kit->bytes + HEADER + (size_t)i * sizeof e, sizeof e);
    return e;
}

int rg_kit_valid(const rg_kit *kit) {
    if (!kit->bytes || kit->size < HEADER || memcmp(kit->bytes, "RGK1", 4) != 0) return 0;
    const uint32_t n = entry_count(kit);
    if (n > (kit->size - HEADER) / sizeof(entry)) return 0;
    const uint64_t samples = (kit->size - HEADER - (uint64_t)n * sizeof(entry)) / 2u;
    for (uint32_t i = 0; i < n; ++i) {
        const entry e = entry_at(kit, i);
        if (e.frames == 0 || (uint64_t)e.offset + e.frames > samples) return 0;
        // Both become playing speed and loudness; written so that NaN is refused too.
        if (!(e.midi >= -24.0f && e.midi <= 144.0f) || !(e.gain > 0.0f && e.gain <= 100.0f)) return 0;
    }
    return 1;
}

static void describe(const rg_kit *kit, const entry *e, rg_kit_note *out) {
    out->pcm = kit->bytes + HEADER + (size_t)entry_count(kit) * sizeof(entry) + (size_t)e->offset * 2u;
    out->frames = e->frames;
    out->midi = e->midi;
    out->gain = e->gain;
}

int rg_kit_drum_hit(const rg_kit *kit, rg_kit_drum which, rg_kit_note *out) {
    const uint32_t n = entry_count(kit);
    for (uint32_t i = 0; i < n; ++i) {
        const entry e = entry_at(kit, i);
        if (e.instrument != KIT_DRUMS || e.label != (uint32_t)which) continue;
        describe(kit, &e, out);
        return 1;
    }
    return 0;
}

int rg_kit_nearest(const rg_kit *kit, rg_kit_instrument instrument, double midi, rg_kit_note *out) {
    const uint32_t n = entry_count(kit);
    double best = 4.5; // semitones; further than this a recording sounds stretched
    for (uint32_t i = 0; i < n; ++i) {
        const entry e = entry_at(kit, i);
        const double away = fabs(e.midi - midi);
        if (e.instrument != (uint32_t)instrument || !(away < best)) continue;
        best = away;
        describe(kit, &e, out);
    }
    return best < 4.5;
}
