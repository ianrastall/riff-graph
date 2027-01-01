// Riff Graph sound engine: public C17 interface.
//
// Threading: rg_render() belongs to one audio thread. Every other function may
// be called from one control (UI) thread at the same time. Nothing locks or
// allocates after rg_create().
#pragma once

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define RG_TRACKS 4
#define RG_BARS 16
#define RG_RIFFS 32 // riff ids are 1..RG_RIFFS; 0 means "nothing"
#define RG_STEPS_PER_BAR 16
#define RG_BPM 108.0

typedef enum rg_family { RG_DRUMS = 0, RG_BASS, RG_CHORDS, RG_LEAD } rg_family;

typedef struct rg_riff_info {
    const char *name;
    rg_family family;
    uint32_t bars; // 1, 2 or 4
} rg_riff_info;

typedef struct rg_state {
    double position_bars;    // playhead, 0 .. loop_bars
    int32_t playing;
    float level[RG_TRACKS];  // smoothed loudness per track, 0..1
    float low, mid, high;    // smoothed loudness of the mix, 0..1
} rg_state;

typedef struct rg_engine rg_engine;

// Builds the engine and renders all riffs. `kit` is the contents of riff_kit.bin,
// needed only during this call. Returns NULL if out of memory or the kit is damaged.
// A rate outside 8000..384000 is taken as 48000.
rg_engine *rg_create(double sample_rate, const void *kit, size_t kit_bytes);
void rg_destroy(rg_engine *e);

// Riff catalogue. Returns NULL for an id outside 1..RG_RIFFS.
const rg_riff_info *rg_get_riff(int32_t riff);

// Samples of one riff: `body` frames that loop, then a ring-out up to `total`.
const float *rg_riff_samples(const rg_engine *e, int32_t riff, uint32_t *body, uint32_t *total);
uint32_t rg_frames_per_bar(const rg_engine *e);
double rg_seconds_per_bar(const rg_engine *e);

// One grid cell. `bar_in_riff` says which bar of the riff this cell plays, so a
// 4-bar riff always starts from its own beginning wherever it is placed.
void rg_set_cell(rg_engine *e, int32_t track, int32_t bar, int32_t riff, int32_t bar_in_riff);
void rg_set_loop_bars(rg_engine *e, int32_t bars);
void rg_set_muted(rg_engine *e, int32_t track, int32_t muted);
void rg_set_volume(rg_engine *e, int32_t track, float gain); // 0..2; 1 = as recorded
void rg_set_playing(rg_engine *e, int32_t playing); // resumes from the start of the bar
void rg_seek(rg_engine *e, int32_t bar);
void rg_audition(rg_engine *e, int32_t riff); // 0 stops; in time with the song if playing

// Audio thread: writes interleaved stereo float frames.
void rg_render(rg_engine *e, float *out_lr, uint32_t frames);

void rg_read_state(rg_engine *e, rg_state *out);

#ifdef __cplusplus
}
#endif
