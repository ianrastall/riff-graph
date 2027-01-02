#include "rg_core.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "rg_riffs.h"

// --- Atomics ---------------------------------------------------------------
// Each control value is one independent 32-bit atomic, so there is no command
// queue to overflow. MSVC's C11 atomics are still opt-in, hence the intrinsics.
#if defined(_MSC_VER) && !defined(__clang__)
#include <intrin.h>
typedef volatile long atomic_i32;
static int32_t a_load(atomic_i32 *p) { return (int32_t)_InterlockedOr(p, 0); }
static void a_store(atomic_i32 *p, int32_t v) { (void)_InterlockedExchange(p, v); }
static int32_t a_swap(atomic_i32 *p, int32_t v) { return (int32_t)_InterlockedExchange(p, v); }
#else
#include <stdatomic.h>
typedef _Atomic int32_t atomic_i32;
static int32_t a_load(atomic_i32 *p) { return atomic_load(p); }
static void a_store(atomic_i32 *p, int32_t v) { atomic_store(p, v); }
static int32_t a_swap(atomic_i32 *p, int32_t v) { return atomic_exchange(p, v); }
#endif

static void a_store_f(atomic_i32 *p, float f) {
    int32_t bits;
    memcpy(&bits, &f, sizeof bits);
    a_store(p, bits);
}

static float a_load_f(atomic_i32 *p) {
    const int32_t bits = a_load(p);
    float f;
    memcpy(&f, &bits, sizeof f);
    return f;
}

// --- Engine ----------------------------------------------------------------
#define CHUNK 128u
#define LANES (RG_TRACKS + 1) // the last lane plays hover previews
#define PREVIEW RG_TRACKS
#define RELEASES 6

typedef struct voice {
    int32_t riff; // 0 = idle
    uint32_t pos;
    float gain, step;
} voice;

typedef struct lane {
    voice main;
    voice release[RELEASES]; // ring-outs, and riffs fading after an edit
    float gain;              // volume and mute, ramped
    float level;
} lane;

typedef struct riff_data {
    float *lr;
    uint32_t body, total;
} riff_data;

struct rg_engine {
    double sample_rate;
    uint32_t bar_frames;
    riff_data riffs[RG_RIFFS + 1]; // read-only once created

    // Written by the control thread.
    atomic_i32 cells[RG_TRACKS][RG_BARS]; // riff | bar_in_riff << 8
    atomic_i32 muted[RG_TRACKS];
    atomic_i32 volume[RG_TRACKS]; // float bits
    atomic_i32 loop_bars, playing, seek_bar /* bar + 1, 0 = none */, audition;

    // Written by the audio thread.
    atomic_i32 pub_pos, pub_level[RG_TRACKS], pub_band[3];

    // Owned by the audio thread.
    lane lanes[LANES];
    uint32_t bar, in_bar;           // song clock
    uint32_t idle_bar, idle_in_bar; // preview clock while stopped
    int32_t was_playing, last_audition;
    float song_gain;
    float fade_step, stop_step, gain_step, duck_step;
    float env_up, env_down, lp_low, lp_mid, a_low, a_mid;
    float band[3];
};

static const rg_riff_info k_riffs[RG_RIFFS + 1] = {
    {"", RG_DRUMS, 0},
    {"Back Room Beat", RG_DRUMS, 2}, {"Dusty Kit", RG_DRUMS, 2},      {"Ride Home", RG_DRUMS, 2},
    {"Hand Drums", RG_DRUMS, 2},     {"Porch Stomp", RG_DRUMS, 2},
    {"Porch Bass", RG_BASS, 4},      {"Highway Bass", RG_BASS, 4},    {"Slow Boat", RG_BASS, 4},
    {"Sunday Walk", RG_BASS, 4},     {"Pick Pocket", RG_BASS, 4},
    {"Parlour Piano", RG_CHORDS, 4}, {"Campfire Strum", RG_CHORDS, 4}, {"Kitchen Nylon", RG_CHORDS, 4},
    {"Vibes Haze", RG_CHORDS, 4},    {"Wooden Pulse", RG_CHORDS, 4},
    {"Nylon Evening", RG_LEAD, 4},   {"Upstairs Piano", RG_LEAD, 4},  {"Marimba Skip", RG_LEAD, 2},
    {"Vibes Stroll", RG_LEAD, 4},    {"Fence Post", RG_LEAD, 4},
    // Later additions go at the end, so a riff never changes its number.
    {"Half Asleep", RG_DRUMS, 2},    {"Front Step", RG_DRUMS, 2},     {"Tom Trail", RG_DRUMS, 2},
    {"Night Bus", RG_BASS, 4},       {"Stepping Stones", RG_BASS, 4}, {"Barn Door", RG_BASS, 4},
    {"Rocking Chair", RG_CHORDS, 4}, {"Back Step", RG_CHORDS, 4},     {"Slow Carousel", RG_CHORDS, 4},
    {"Paper Boats", RG_LEAD, 4},     {"Hopscotch", RG_LEAD, 4},       {"Neighbours", RG_LEAD, 4},
    {"Corner Band", RG_DRUMS, 2},    {"Clock Shop", RG_DRUMS, 2},     {"Night Market", RG_DRUMS, 2},
    {"Bead Curtain", RG_DRUMS, 2},
    {"Old Cardigan", RG_BASS, 4},    {"Milk Round", RG_BASS, 4},      {"Left Hand", RG_BASS, 4},
    {"Cellar Door", RG_BASS, 4},
    {"Harp Stairs", RG_CHORDS, 4},   {"Small Chapel", RG_CHORDS, 4},  {"Long Road", RG_CHORDS, 4},
    {"Tin Roof", RG_CHORDS, 4},
    {"Platform Two", RG_LEAD, 4},    {"Shop Window", RG_LEAD, 4},     {"Dry Season", RG_LEAD, 4},
    {"Garden Wall", RG_LEAD, 4},
};

const rg_riff_info *rg_get_riff(int32_t riff) {
    return (riff >= 1 && riff <= RG_RIFFS) ? &k_riffs[riff] : NULL;
}

rg_engine *rg_create(double sample_rate, const void *kit_data, size_t kit_bytes) {
    const rg_kit kit = {kit_data, kit_bytes};
    if (!rg_kit_valid(&kit)) return NULL;
    rg_engine *e = calloc(1, sizeof *e);
    if (!e) return NULL;
    e->sample_rate = sample_rate >= 8000.0 && sample_rate <= 384000.0 ? sample_rate : 48000.0;
    const float sr = (float)e->sample_rate;

    // A whole number of frames per step keeps every riff exactly on the grid.
    const uint32_t step = (uint32_t)lround(e->sample_rate * 60.0 / RG_BPM / 4.0);
    e->bar_frames = step * RG_STEPS_PER_BAR;

    for (int32_t r = 1; r <= RG_RIFFS; ++r) {
        riff_data *d = &e->riffs[r];
        d->body = k_riffs[r].bars * e->bar_frames;
        d->total = d->body + e->bar_frames;
        d->lr = calloc((size_t)d->total * 2u, sizeof(float));
        if (!d->lr || !rg_render_riff(r, &kit, e->sample_rate, step, d->lr, d->body, d->total)) {
            rg_destroy(e);
            return NULL;
        }
    }

    for (int i = 0; i < LANES; ++i) e->lanes[i].gain = 1.0f;
    e->song_gain = 1.0f;
    e->fade_step = 1.0f / (0.006f * sr);
    e->stop_step = 1.0f / (0.060f * sr);
    e->gain_step = 1.0f / (0.008f * sr);
    e->duck_step = 0.4f / (0.080f * sr);
    e->env_up = 1.0f - expf(-1.0f / (0.004f * sr));
    e->env_down = 1.0f - expf(-1.0f / (0.140f * sr));
    e->a_low = 1.0f - expf(-6.2831853f * 150.0f / sr);
    e->a_mid = 1.0f - expf(-6.2831853f * 2000.0f / sr);
    a_store(&e->loop_bars, RG_BARS);
    for (int t = 0; t < RG_TRACKS; ++t) a_store_f(&e->volume[t], 1.0f);
    return e;
}

void rg_destroy(rg_engine *e) {
    if (!e) return;
    for (int r = 1; r <= RG_RIFFS; ++r) free(e->riffs[r].lr);
    free(e);
}

const float *rg_riff_samples(const rg_engine *e, int32_t riff, uint32_t *body, uint32_t *total) {
    if (!rg_get_riff(riff)) return NULL;
    if (body) *body = e->riffs[riff].body;
    if (total) *total = e->riffs[riff].total;
    return e->riffs[riff].lr;
}

uint32_t rg_frames_per_bar(const rg_engine *e) { return e->bar_frames; }

double rg_seconds_per_bar(const rg_engine *e) { return e->bar_frames / e->sample_rate; }

// --- Control thread --------------------------------------------------------
static int valid_track(int32_t t) { return t >= 0 && t < RG_TRACKS; }

void rg_set_cell(rg_engine *e, int32_t track, int32_t bar, int32_t riff, int32_t bar_in_riff) {
    if (!valid_track(track) || bar < 0 || bar >= RG_BARS) return;
    const rg_riff_info *info = rg_get_riff(riff);
    int32_t packed = 0;
    if (info && bar_in_riff >= 0 && bar_in_riff < (int32_t)info->bars) packed = riff | (bar_in_riff << 8);
    a_store(&e->cells[track][bar], packed);
}

void rg_set_loop_bars(rg_engine *e, int32_t bars) {
    a_store(&e->loop_bars, bars < 1 ? 1 : (bars > RG_BARS ? RG_BARS : bars));
}

void rg_set_muted(rg_engine *e, int32_t track, int32_t muted) {
    if (valid_track(track)) a_store(&e->muted[track], muted != 0);
}

void rg_set_volume(rg_engine *e, int32_t track, float gain) {
    if (!valid_track(track) || !isfinite(gain)) return;
    a_store_f(&e->volume[track], gain < 0.0f ? 0.0f : (gain > 2.0f ? 2.0f : gain));
}

void rg_set_playing(rg_engine *e, int32_t playing) { a_store(&e->playing, playing != 0); }

void rg_seek(rg_engine *e, int32_t bar) {
    if (bar >= 0 && bar < RG_BARS) a_store(&e->seek_bar, bar + 1);
}

void rg_audition(rg_engine *e, int32_t riff) { a_store(&e->audition, rg_get_riff(riff) ? riff : 0); }

void rg_read_state(rg_engine *e, rg_state *out) {
    out->position_bars = (double)a_load(&e->pub_pos) / (double)e->bar_frames;
    out->playing = a_load(&e->playing);
    for (int t = 0; t < RG_TRACKS; ++t) out->level[t] = a_load_f(&e->pub_level[t]);
    out->low = a_load_f(&e->pub_band[0]);
    out->mid = a_load_f(&e->pub_band[1]);
    out->high = a_load_f(&e->pub_band[2]);
}

// --- Audio thread ----------------------------------------------------------
// Point a lane at (riff, pos). If it is already there nothing changes;
// otherwise the old sound rings out or fades, and the new one comes in.
static void lane_aim(rg_engine *e, lane *l, int32_t riff, uint32_t pos, float fade_step) {
    voice *m = &l->main;
    if (m->riff == riff && (riff == 0 || m->pos == pos)) return;

    if (m->riff) {
        voice *slot = &l->release[0];
        for (int i = 0; i < RELEASES; ++i) {
            voice *r = &l->release[i];
            if (!r->riff) { slot = r; break; }
            if (r->gain < slot->gain) slot = r; // all busy: reuse the quietest
        }
        *slot = *m;
        // Reached its natural end: let the ring-out play. Cut short: fade.
        slot->step = m->pos >= e->riffs[m->riff].body ? 0.0f : -fade_step;
    }
    m->riff = riff;
    m->pos = pos;
    m->gain = pos == 0u ? 1.0f : 0.0f; // riffs start from silence, so keep the attack crisp
    m->step = e->fade_step;
}

static void voice_mix(const rg_engine *e, voice *v, float *lr, uint32_t n) {
    if (!v->riff) return;
    const riff_data *d = &e->riffs[v->riff];
    for (uint32_t i = 0; i < n; ++i) {
        if (v->pos >= d->total) { v->riff = 0; return; }
        lr[i * 2u] += d->lr[(size_t)v->pos * 2u] * v->gain;
        lr[i * 2u + 1u] += d->lr[(size_t)v->pos * 2u + 1u] * v->gain;
        ++v->pos;
        v->gain += v->step;
        if (v->gain > 1.0f) v->gain = 1.0f;
        if (v->gain <= 0.0f) { v->riff = 0; return; }
    }
}

static float approach(float v, float target, float step) {
    if (v < target) return v + step < target ? v + step : target;
    return v - step > target ? v - step : target;
}

static void follow(const rg_engine *e, float *env, float x) {
    *env += (x > *env ? e->env_up : e->env_down) * (x - *env);
}

static float soft_clip(float x) {
    if (x > 3.0f) x = 3.0f;
    if (x < -3.0f) x = -3.0f;
    const float x2 = x * x;
    return x * (27.0f + x2) / (27.0f + 9.0f * x2);
}

static void render_chunk(rg_engine *e, float *out, uint32_t n, int32_t playing, int32_t audition) {
    float bus[CHUNK * 2u] = {0};
    float buf[CHUNK * 2u];

    for (int i = 0; i < LANES; ++i) {
        lane *l = &e->lanes[i];
        memset(buf, 0, sizeof buf);
        voice_mix(e, &l->main, buf, n);
        for (int r = 0; r < RELEASES; ++r) voice_mix(e, &l->release[r], buf, n);

        const float target = i == PREVIEW ? 1.0f : (a_load(&e->muted[i]) ? 0.0f : a_load_f(&e->volume[i]));
        for (uint32_t f = 0; f < n; ++f) {
            l->gain = approach(l->gain, target, e->gain_step);
            float a = buf[f * 2u] * l->gain, b = buf[f * 2u + 1u] * l->gain;
            follow(e, &l->level, 0.5f * (fabsf(a) + fabsf(b)));
            if (i != PREVIEW) {
                // The song steps back a little while a riff is being previewed.
                // (song_gain itself advances once per frame, on lane 0.)
                if (i == 0) e->song_gain = approach(e->song_gain, audition && playing ? 0.6f : 1.0f, e->duck_step);
                a *= e->song_gain;
                b *= e->song_gain;
            }
            bus[f * 2u] += a;
            bus[f * 2u + 1u] += b;
        }
    }

    for (uint32_t f = 0; f < n; ++f) {
        const float a = soft_clip(bus[f * 2u]), b = soft_clip(bus[f * 2u + 1u]);
        out[f * 2u] = a;
        out[f * 2u + 1u] = b;
        const float mono = 0.5f * (a + b);
        e->lp_low += e->a_low * (mono - e->lp_low);
        e->lp_mid += e->a_mid * (mono - e->lp_mid);
        follow(e, &e->band[0], fabsf(e->lp_low));
        follow(e, &e->band[1], fabsf(e->lp_mid - e->lp_low));
        follow(e, &e->band[2], fabsf(mono - e->lp_mid));
    }
}

// Loudness for display: lifts quiet sounds and never flattens against the top.
static float meter(float level) { return 1.0f - expf(-4.5f * level); }

static void clock_advance(uint32_t *bar, uint32_t *in_bar, uint32_t n, uint32_t bar_frames) {
    *in_bar += n;
    if (*in_bar >= bar_frames) {
        *in_bar = 0;
        ++*bar;
    }
}

void rg_render(rg_engine *e, float *out_lr, uint32_t frames) {
    while (frames > 0) {
        const int32_t playing = a_load(&e->playing);
        const int32_t audition = a_load(&e->audition);
        const uint32_t loop = (uint32_t)a_load(&e->loop_bars);

        const int32_t seek = a_swap(&e->seek_bar, 0);
        if (seek) {
            e->bar = (uint32_t)(seek - 1);
            if (!playing) e->in_bar = 0; // while playing, jump but stay on the beat
        }
        if (playing && !e->was_playing) e->in_bar = 0;
        if (e->in_bar == 0 && e->bar >= loop) e->bar = 0;

        if (audition != e->last_audition || playing != e->was_playing) e->idle_bar = e->idle_in_bar = 0;
        const float fade = playing ? e->fade_step : e->stop_step;
        e->was_playing = playing;
        e->last_audition = audition;

        for (int t = 0; t < RG_TRACKS; ++t) {
            const int32_t cell = playing ? a_load(&e->cells[t][e->bar]) : 0;
            const uint32_t pos = (uint32_t)(cell >> 8) * e->bar_frames + e->in_bar;
            lane_aim(e, &e->lanes[t], cell & 0xff, pos, fade);
        }
        const uint32_t a_bar = playing ? e->bar : e->idle_bar;
        const uint32_t a_in = playing ? e->in_bar : e->idle_in_bar;
        const uint32_t a_pos = audition ? (a_bar % k_riffs[audition].bars) * e->bar_frames + a_in : 0u;
        lane_aim(e, &e->lanes[PREVIEW], audition, a_pos, e->fade_step * 0.25f);

        uint32_t n = frames < CHUNK ? frames : CHUNK;
        if (n > e->bar_frames - a_in) n = e->bar_frames - a_in;
        render_chunk(e, out_lr, n, playing, audition);

        if (playing) {
            clock_advance(&e->bar, &e->in_bar, n, e->bar_frames);
            if (e->in_bar == 0 && e->bar >= loop) e->bar = 0;
        } else {
            clock_advance(&e->idle_bar, &e->idle_in_bar, n, e->bar_frames);
        }
        out_lr += (size_t)n * 2u;
        frames -= n;
    }

    a_store(&e->pub_pos, (int32_t)(e->bar * e->bar_frames + e->in_bar));
    for (int t = 0; t < RG_TRACKS; ++t) {
        a_store_f(&e->pub_level[t], meter(e->lanes[t].level));
    }
    for (int b = 0; b < 3; ++b) {
        a_store_f(&e->pub_band[b], meter(e->band[b]));
    }
}
