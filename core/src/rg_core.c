#include "rg_core.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "rg_dsp.h"
#include "rg_offline.h"
#include "rg_room.h"
#include "rg_riffs.h"
#include "rg_sound.h"
#include "rg_threads.h"

// --- Atomics ---------------------------------------------------------------
// Each control value is one independent 32-bit atomic, so there is no command
// queue to overflow. MSVC's C11 atomics are still opt-in, hence the intrinsics.
#if defined(_MSC_VER) && !defined(__clang__)
#include <intrin.h>
typedef volatile long atomic_i32;
static int32_t a_load(atomic_i32 *p) { return (int32_t)_InterlockedOr(p, 0); }
static void a_store(atomic_i32 *p, int32_t v) { (void)_InterlockedExchange(p, v); }
static int32_t a_swap(atomic_i32 *p, int32_t v) { return (int32_t)_InterlockedExchange(p, v); }
static int32_t a_add(atomic_i32 *p, int32_t v) { return (int32_t)_InterlockedExchangeAdd(p, v); } // gives the old value
typedef void *volatile atomic_sound;
static rg_sound *a_load_s(const atomic_sound *p) { return _InterlockedCompareExchangePointer((atomic_sound *)p, NULL, NULL); }
static rg_sound *a_swap_s(atomic_sound *p, rg_sound *s) { return _InterlockedExchangePointer(p, s); }
#else
#include <stdatomic.h>
typedef _Atomic int32_t atomic_i32;
static int32_t a_load(atomic_i32 *p) { return atomic_load(p); }
static void a_store(atomic_i32 *p, int32_t v) { atomic_store(p, v); }
static int32_t a_swap(atomic_i32 *p, int32_t v) { return atomic_exchange(p, v); }
static int32_t a_add(atomic_i32 *p, int32_t v) { return atomic_fetch_add(p, v); }
typedef _Atomic(rg_sound *) atomic_sound;
static rg_sound *a_load_s(const atomic_sound *p) { return atomic_load((atomic_sound *)p); }
static rg_sound *a_swap_s(atomic_sound *p, rg_sound *s) { return atomic_exchange(p, s); }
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
#define BUILDERS 16 // threads that render the riffs at the start
#define DUCK 0.9f  // how far a riff steps back while the next one leads in

typedef struct voice {
    int32_t riff; // 0 = idle
    const riff_data *d;
    uint32_t pos;
    float gain, step;
} voice;

typedef struct lane {
    voice main, lead;
    voice release[RELEASES]; // ring-outs, and riffs fading after an edit
    float gain;              // volume and mute, ramped
    float duck;              // for the main voice, while another leads in
    float level;
} lane;

struct rg_engine {
    double sample_rate;
    uint32_t beats, bar_frames;
    rg_room room;                                            // as are these:
    riff_data riffs[RG_RIFFS + 1], halves[RG_RIFFS + 1]; // read-only once created; halves: in half time

    // Written by the control thread.
    atomic_i32 cells[RG_TRACKS][RG_BARS]; // riff | bar_in_riff << 16
    atomic_i32 leads[RG_TRACKS][RG_BARS]; // riff that leads in during this bar
    atomic_i32 muted[RG_TRACKS];
    atomic_i32 volume[RG_TRACKS]; // float bits
    atomic_i32 room_amount;       // float bits
    atomic_sound sounds[RG_SOUNDS];
    rg_sound *retired; // replaced, but perhaps still fading out
    atomic_i32 loop_bars, playing, seek_bar /* bar + 1, 0 = none */, audition;

    // Written by the audio thread.
    atomic_i32 begun, done; // calls of rg_render() so far, and frames they have made
    atomic_i32 pub_pos, pub_level[RG_TRACKS], pub_band[3];

    // Owned by the audio thread.
    lane lanes[LANES];
    const rg_sound *now[RG_SOUNDS]; // the same for the whole of one rg_render()
    uint32_t bar, in_bar;           // song clock
    uint32_t idle_bar, idle_in_bar; // preview clock while stopped
    int32_t was_playing, last_audition, over; // over: an export has come to the end of the song
    float song_gain, room_gain;
    rg_tail tail; // the reverberation of all lanes together
    float fade_step, stop_step, gain_step, duck_step;
    float env_up, env_down, lp_low, lp_mid, a_low, a_mid;
    float band[3];
};

static const rg_riff_info k_riffs[RG_RIFFS + 1] = {
    {"", RG_DRUMS, 0, 0},
    {"Back Room Beat", RG_DRUMS, 2, 4}, {"Dusty Kit", RG_DRUMS, 2, 4},      {"Ride Home", RG_DRUMS, 2, 4},
    {"Hand Drums", RG_PERCUSSION, 2, 4},     {"Porch Stomp", RG_DRUMS, 2, 4},
    {"Porch Bass", RG_BASS, 4, 4},      {"Highway Bass", RG_BASS, 4, 4},    {"Slow Boat", RG_BASS, 4, 4},
    {"Sunday Walk", RG_BASS, 4, 4},     {"Pick Pocket", RG_BASS, 4, 4},
    {"Parlour Piano", RG_CHORDS, 4, 4}, {"Campfire Strum", RG_CHORDS, 4, 4}, {"Kitchen Nylon", RG_CHORDS, 4, 4},
    {"Vibes Haze", RG_CHORDS, 4, 4},    {"Wooden Pulse", RG_CHORDS, 4, 4},
    {"Nylon Evening", RG_LEAD, 4, 4},   {"Upstairs Piano", RG_LEAD, 4, 4},  {"Marimba Skip", RG_LEAD, 2, 4},
    {"Vibes Stroll", RG_LEAD, 4, 4},    {"Fence Post", RG_LEAD, 4, 4},
    // Later additions go at the end, so a riff never changes its number.
    {"Half Asleep", RG_DRUMS, 2, 4},    {"Front Step", RG_DRUMS, 2, 4},     {"Tom Trail", RG_DRUMS, 2, 4},
    {"Night Bus", RG_BASS, 4, 4},       {"Stepping Stones", RG_BASS, 4, 4}, {"Barn Door", RG_BASS, 4, 4},
    {"Rocking Chair", RG_CHORDS, 4, 4}, {"Back Step", RG_CHORDS, 4, 4},     {"Slow Carousel", RG_CHORDS, 4, 4},
    {"Paper Boats", RG_LEAD, 4, 4},     {"Hopscotch", RG_LEAD, 4, 4},       {"Neighbours", RG_LEAD, 4, 4},
    {"Corner Band", RG_PERCUSSION, 2, 4},    {"Clock Shop", RG_PERCUSSION, 2, 4},     {"Night Market", RG_WORLD, 2, 4},
    {"Bead Curtain", RG_PERCUSSION, 2, 4},
    {"Old Cardigan", RG_BASS, 4, 4},    {"Milk Round", RG_BASS, 4, 4},      {"Left Hand", RG_BASS, 4, 4},
    {"Cellar Door", RG_BASS, 4, 4},
    {"Harp Stairs", RG_STRINGS, 4, 4},   {"Small Chapel", RG_CHORDS, 4, 4},  {"Long Road", RG_CHORDS, 4, 4},
    {"Tin Roof", RG_WORLD, 4, 4},
    {"Platform Two", RG_WINDS, 4, 4},    {"Shop Window", RG_LEAD, 4, 4},     {"Dry Season", RG_WORLD, 4, 4},
    {"Garden Wall", RG_STRINGS, 4, 4},
    {"Hollow Log", RG_PERCUSSION, 2, 4},
    {"Paper Bag", RG_PERCUSSION, 2, 4},
    {"Garden Gate", RG_PERCUSSION, 2, 4},
    {"Big Hands", RG_PERCUSSION, 2, 4},
    {"Slow Curtain", RG_STRINGS, 4, 4},
    {"Tiptoe", RG_STRINGS, 4, 4},
    {"Letter Home", RG_STRINGS, 4, 4},
    {"High Window", RG_STRINGS, 4, 4},
    {"Cat on the Stairs", RG_STRINGS, 4, 4},
    {"Coat Stand", RG_STRINGS, 4, 4},
    {"Bird Table", RG_WINDS, 4, 4},
    {"Warm Kettle", RG_WINDS, 4, 4},
    {"Weather Vane", RG_WINDS, 4, 4},
    {"Old Dog", RG_WINDS, 4, 4},
    {"Bus Shelter", RG_WINDS, 4, 4},
    {"Pond Life", RG_WINDS, 4, 4},
    {"Sunday Hats", RG_WINDS, 4, 4},
    {"Silk Thread", RG_WORLD, 4, 4},
    {"River Steps", RG_WORLD, 4, 4},
    {"Night Ferry", RG_WORLD, 2, 4},
    {"Far Market", RG_WORLD, 2, 4},
    {"Two Villages", RG_WORLD, 4, 4},
    {"Back Porch", RG_DRUMS, 2, 4},
    {"Long Way Round", RG_DRUMS, 2, 4},
    {"Bin Day", RG_DRUMS, 2, 4},
    {"Wet Pavement", RG_DRUMS, 2, 4},
    {"Spare Room", RG_DRUMS, 2, 4},
    {"Bus Lane", RG_DRUMS, 2, 4},
    {"Grey Squirrel", RG_DRUMS, 2, 4},
    {"Tea Break", RG_DRUMS, 2, 4},
    {"Church Hall", RG_DRUMS, 2, 4},
    {"Two Left Feet", RG_DRUMS, 2, 4},
    {"Loose Change", RG_DRUMS, 2, 4},
    {"Attic Stairs", RG_DRUMS, 2, 4},
    {"Ride Out", RG_DRUMS, 2, 4},
    {"Hollow Square", RG_DRUMS, 2, 4},
    {"Second Line", RG_DRUMS, 2, 4},
    {"Cold Tap", RG_DRUMS, 2, 4},
    {"Ice Cream Van", RG_DRUMS, 2, 4},
    {"Pinball", RG_DRUMS, 2, 4},
    {"Old Engine", RG_DRUMS, 2, 4},
    {"Flat Cap", RG_DRUMS, 2, 4},
    {"Last Orders", RG_DRUMS, 2, 4},
    {"Kitchen Waltz", RG_DRUMS, 2, 3},
    {"Paper Hat", RG_DRUMS, 2, 3},
    {"Six Steps", RG_DRUMS, 2, 3},
    {"Turnstile", RG_DRUMS, 2, 3},
    {"Slow Turn", RG_DRUMS, 2, 3},
    {"Fairground", RG_DRUMS, 2, 3},
    {"Teaspoons", RG_PERCUSSION, 2, 3},
    {"Three Pegs", RG_PERCUSSION, 2, 3},
    {"Umbrella Stand", RG_PERCUSSION, 2, 3},
    {"Salt Road", RG_WORLD, 2, 3},
    {"Dry Well", RG_WORLD, 4, 3},
    {"Thumb Tack", RG_WORLD, 4, 3},
    {"Canal Boat", RG_BASS, 4, 3},
    {"Wheelbarrow", RG_BASS, 4, 3},
    {"Long Mooring", RG_BASS, 4, 3},
    {"Coal Cellar", RG_BASS, 4, 3},
    {"Music Lesson", RG_CHORDS, 4, 3},
    {"Balcony", RG_CHORDS, 4, 3},
    {"Side Chapel", RG_CHORDS, 4, 3},
    {"Caravan Step", RG_CHORDS, 4, 3},
    {"Bandstand", RG_LEAD, 4, 3},
    {"Stilts", RG_LEAD, 4, 3},
    {"Snow Globe", RG_LEAD, 4, 3},
    {"Dust Sheet", RG_LEAD, 4, 3},
    {"Ballroom", RG_STRINGS, 4, 3},
    {"Water Wheel", RG_STRINGS, 4, 3},
    {"Last Dance", RG_STRINGS, 4, 3},
    {"Tightrope", RG_STRINGS, 4, 3},
    {"Kite String", RG_WINDS, 4, 3},
    {"Brass Buttons", RG_WINDS, 4, 3},
    {"Signal Box", RG_WINDS, 4, 3},
};

const rg_riff_info *rg_get_riff(int32_t riff) {
    return (riff >= 1 && riff <= RG_RIFFS) ? &k_riffs[riff] : NULL;
}

uint32_t rg_riff_bars(int32_t riff) {
    const rg_riff_info *info = rg_get_riff(riff & ~RG_HALF_TIME);
    if (!info || riff < 0) return 0;
    if (riff & RG_HALF_TIME) return info->bars == 2u ? 4u : 0u;
    return info->bars;
}

static int is_sound(int32_t riff) {
    const int32_t id = riff & ~RG_HALF_TIME;
    return id >= RG_FIRST_SOUND && id < RG_FIRST_SOUND + RG_SOUNDS;
}

static const riff_data *data_in(const rg_engine *e, const rg_sound *s, int32_t riff) {
    if (!is_sound(riff)) return riff & RG_HALF_TIME ? &e->halves[riff & ~RG_HALF_TIME] : &e->riffs[riff];
    if (!s) return NULL;
    if (riff & RG_HALF_TIME) return s->half.lr ? &s->half : NULL; // four bars have none
    return &s->whole;
}

// For the control thread. `riff` must be one that exists.
static const riff_data *data_of(const rg_engine *e, int32_t riff) {
    return data_in(e, is_sound(riff) ? a_load_s(&e->sounds[(riff & ~RG_HALF_TIME) - RG_FIRST_SOUND]) : NULL, riff);
}

// For the audio thread: NULL for a sound that has been taken away, or for none.
static const riff_data *data_now(const rg_engine *e, int32_t riff) {
    return riff ? data_in(e, is_sound(riff) ? e->now[(riff & ~RG_HALF_TIME) - RG_FIRST_SOUND] : NULL, riff) : NULL;
}

uint32_t rg_bars_of(const rg_engine *e, int32_t riff) {
    if (riff < 0 || !is_sound(riff)) return rg_riff_bars(riff) && rg_get_riff(riff & ~RG_HALF_TIME)->beats == e->beats ? rg_riff_bars(riff) : 0u;
    const rg_sound *s = a_load_s(&e->sounds[(riff & ~RG_HALF_TIME) - RG_FIRST_SOUND]);
    if (!s) return 0;
    return riff & RG_HALF_TIME ? (s->bars == 2 ? 4u : 0u) : (uint32_t)s->bars;
}

// --- Building the riffs ----------------------------------------------------
typedef struct build {
    rg_engine *e;
    const rg_kit *kit;
    uint32_t step;
    rg_early early[RG_WORLD + 1]; // one for each family
    atomic_i32 places, next, failed;
} build;

static int build_riff(build *b, int32_t riff) {
    rg_engine *e = b->e;
    riff_data *d = (riff_data *)data_of(e, riff);
    d->body = rg_riff_bars(riff) * e->bar_frames;
    d->total = d->body + e->bar_frames;
    const size_t samples = (size_t)d->total * 2u;
    const rg_family family = rg_get_riff(riff & ~RG_HALF_TIME)->family;
    float *lr = calloc(samples, sizeof *lr);
    d->lr = malloc(samples * sizeof *d->lr);
    const int ok = lr && d->lr && rg_render_riff(riff & ~RG_HALF_TIME, b->kit, e->sample_rate,
                                                 riff & RG_HALF_TIME ? b->step * 2u : b->step, lr, d->body, d->total, &b->early[family]);
    if (ok) {
        d->room = rg_room_level(family);
        float top = 1e-9f;
        for (size_t i = 0; i < samples; ++i) top = fmaxf(top, fabsf(lr[i]));
        d->scale = top / 32767.0f;
        for (size_t i = 0; i < samples; ++i) d->lr[i] = (int16_t)lrintf(lr[i] * (32767.0f / top));
    }
    free(lr);
    return ok;
}

static void build_places(void *job) {
    build *b = job;
    for (int32_t f; (f = a_add(&b->places, 1)) <= RG_WORLD;)
        if (!rg_early_make(&b->early[f], b->e->sample_rate, f)) a_store(&b->failed, 1);
}

static void build_some(void *job) {
    build *b = job;
    for (;;) {
        const int32_t n = a_add(&b->next, 1), riff = n % RG_RIFFS + 1;
        if (n >= 2 * RG_RIFFS || a_load(&b->failed)) return;
        const int32_t which = n < RG_RIFFS ? riff : riff | RG_HALF_TIME;
        if (rg_bars_of(b->e, which) && !build_riff(b, which)) a_store(&b->failed, 1);
    }
}

rg_engine *rg_create(double sample_rate, uint32_t beats, const void *kit_data, size_t kit_bytes) {
    const rg_kit kit = {kit_data, kit_bytes};
    if ((beats != 3u && beats != 4u) || !rg_kit_valid(&kit)) return NULL;
    rg_engine *e = calloc(1, sizeof *e);
    if (!e) return NULL;
    e->sample_rate = sample_rate >= 8000.0 && sample_rate <= 384000.0 ? sample_rate : 48000.0;
    const float sr = (float)e->sample_rate;

    // A whole number of frames per step keeps every riff exactly on the grid.
    const uint32_t step = (uint32_t)lround(e->sample_rate * 60.0 / RG_BPM / 4.0);
    e->beats = beats;
    e->bar_frames = step * 4u * beats;

    build b = {.e = e, .kit = &kit, .step = step};
    if (!rg_room_make(&e->room, e->sample_rate) || !rg_tail_make(&e->tail, &e->room)) a_store(&b.failed, 1);
    else rg_in_parallel(build_places, &b, BUILDERS);
    if (!a_load(&b.failed)) rg_in_parallel(build_some, &b, BUILDERS);
    for (int f = 0; f <= RG_WORLD; ++f) rg_early_free(&b.early[f]);
    if (a_load(&b.failed)) {
        rg_destroy(e);
        return NULL;
    }

    for (int i = 0; i < LANES; ++i) e->lanes[i].gain = e->lanes[i].duck = 1.0f;
    e->song_gain = e->room_gain = 1.0f;
    a_store_f(&e->room_amount, 1.0f);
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
    for (int r = 1; r <= RG_RIFFS; ++r) {
        free(e->riffs[r].lr);
        free(e->halves[r].lr);
    }
    for (int i = 0; i < RG_SOUNDS; ++i) rg_sound_free(a_load_s(&e->sounds[i]));
    while (e->retired) {
        rg_sound *s = e->retired;
        e->retired = s->next;
        rg_sound_free(s);
    }
    rg_tail_free(&e->tail);
    rg_room_free(&e->room);
    free(e);
}

uint32_t rg_riff_frames(const rg_engine *e, int32_t riff, uint32_t *body) {
    if (!rg_bars_of(e, riff)) return 0;
    if (body) *body = data_of(e, riff)->body;
    return data_of(e, riff)->total;
}

void rg_riff_read(const rg_engine *e, int32_t riff, uint32_t from, uint32_t frames, float *lr) {
    const riff_data *d = data_of(e, riff);
    memset(lr, 0, (size_t)frames * 2u * sizeof *lr);
    rg_mix(lr, d->lr + (size_t)from * 2u, frames, d->scale, 0.0f);
}

uint32_t rg_beats(const rg_engine *e) { return e->beats; }

uint32_t rg_frames_per_bar(const rg_engine *e) { return e->bar_frames; }

double rg_seconds_per_bar(const rg_engine *e) { return e->bar_frames / e->sample_rate; }

// --- Control thread --------------------------------------------------------
static int valid_track(int32_t t) { return t >= 0 && t < RG_TRACKS; }

void rg_set_cell(rg_engine *e, int32_t track, int32_t bar, int32_t riff, int32_t bar_in_riff) {
    if (!valid_track(track) || bar < 0 || bar >= RG_BARS) return;
    a_store(&e->cells[track][bar], bar_in_riff >= 0 && bar_in_riff < (int32_t)rg_bars_of(e, riff) ? riff | (bar_in_riff << 16) : 0);
}

void rg_set_lead(rg_engine *e, int32_t track, int32_t bar, int32_t riff) {
    if (valid_track(track) && bar >= 0 && bar < RG_BARS) a_store(&e->leads[track][bar], rg_bars_of(e, riff) ? riff : 0);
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

void rg_set_room(rg_engine *e, float amount) {
    if (isfinite(amount)) a_store_f(&e->room_amount, amount < 0.0f ? 0.0f : (amount > 2.0f ? 2.0f : amount));
}

void rg_set_playing(rg_engine *e, int32_t playing) { a_store(&e->playing, playing != 0); }

void rg_seek(rg_engine *e, int32_t bar) {
    if (bar >= 0 && bar < RG_BARS) a_store(&e->seek_bar, bar + 1);
}

void rg_audition(rg_engine *e, int32_t riff) { a_store(&e->audition, rg_bars_of(e, riff) ? riff : 0); }

// A sound that was replaced is freed once the audio thread cannot be using it: a call of rg_render() that began
// after the change has been seen, and since then it has made more frames than the old sound needs to fade.
void rg_set_sound(rg_engine *e, int32_t id, rg_sound *s) {
    if (!is_sound(id) || (id & RG_HALF_TIME) || (s && (s->beats != (int32_t)e->beats || s->whole.body != (uint32_t)s->bars * e->bar_frames))) {
        rg_sound_free(s);
        return;
    }
    rg_sound *old = a_swap_s(&e->sounds[id - RG_FIRST_SOUND], s);
    const int32_t begun = a_load(&e->begun), done = a_load(&e->done);
    if (old) {
        old->begun = begun;
        old->unseen = 1;
        old->next = e->retired;
        e->retired = old;
    }
    for (rg_sound **p = &e->retired; *p;) {
        rg_sound *r = *p;
        if (r->unseen && r->begun != begun) {
            r->unseen = 0;
            r->done = done;
        }
        if (!r->unseen && (uint32_t)done - (uint32_t)r->done > (uint32_t)(2.0f / e->fade_step) + 2u * CHUNK) {
            *p = r->next;
            rg_sound_free(r);
        } else {
            p = &r->next;
        }
    }
}

void rg_read_state(rg_engine *e, rg_state *out) {
    out->position_bars = (double)a_load(&e->pub_pos) / (double)e->bar_frames;
    out->playing = a_load(&e->playing);
    for (int t = 0; t < RG_TRACKS; ++t) out->level[t] = a_load_f(&e->pub_level[t]);
    out->low = a_load_f(&e->pub_band[0]);
    out->mid = a_load_f(&e->pub_band[1]);
    out->high = a_load_f(&e->pub_band[2]);
}

// --- Audio thread ----------------------------------------------------------
// Point one of a lane's two voices at (riff, pos). If it is already there nothing changes, and the
// result is 0; otherwise the old sound rings out or fades, and the new one comes in.
static int lane_aim(rg_engine *e, lane *l, voice *m, int32_t riff, uint32_t pos, float fade_step) {
    const riff_data *d = data_now(e, riff);
    if (!d || pos >= d->body) { riff = 0; d = NULL; pos = 0; } // one of the user's sounds, gone or shorter since
    if (m->riff == riff && m->d == d && (riff == 0 || m->pos == pos)) return 0;

    if (m->riff) {
        voice *slot = &l->release[0];
        for (int i = 0; i < RELEASES; ++i) {
            voice *r = &l->release[i];
            if (!r->riff) { slot = r; break; }
            if (r->gain < slot->gain) slot = r; // all busy: reuse the quietest
        }
        *slot = *m;
        // Reached its natural end: let the ring-out play. Cut short: fade.
        slot->step = m->pos >= m->d->body ? 0.0f : -fade_step;
        if (m->d != data_now(e, m->riff)) slot->step = -e->fade_step; // it will soon be freed
        if (m == &l->main) slot->gain *= l->duck;
    }
    if (m == &l->main) l->duck = 1.0f; // stepping back was for the old sound only
    m->riff = riff;
    m->d = d;
    m->pos = pos;
    m->gain = pos == 0u ? 1.0f : 0.0f; // riffs start from silence, so keep the attack crisp
    m->step = e->fade_step;
    return 1;
}

// To `lr`, and as much as its place asks for to `room`.
static void voice_mix(voice *v, float *lr, float *room, uint32_t n) {
    if (!v->riff) return;
    const riff_data *d = v->d;
    while (n > 0) {
        uint32_t k = d->total - v->pos < n ? d->total - v->pos : n;
        if (k == 0) { v->riff = 0; v->d = NULL; return; }
        if (v->gain >= 1.0f && v->step > 0.0f) v->step = 0.0f;
        if (v->step != 0.0f) { // stop where the gain arrives
            const float left = (v->step > 0.0f ? 1.0f - v->gain : v->gain) / fabsf(v->step);
            if (left < (float)k) k = (uint32_t)left + 1u;
        }
        rg_mix(lr, d->lr + (size_t)v->pos * 2u, k, v->gain * d->scale, v->step * d->scale);
        rg_mix(room, d->lr + (size_t)v->pos * 2u, k, v->gain * d->scale * d->room, v->step * d->scale * d->room);
        v->pos += k;
        v->gain += v->step * (float)k;
        if (v->gain > 1.0f) v->gain = 1.0f;
        if (v->gain <= 0.0f) { v->riff = 0; v->d = NULL; return; }
        lr += (size_t)k * 2u;
        room += (size_t)k * 2u;
        n -= k;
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

// To `out`, all together and through the limiter; or to `tracks`, each by itself as it is.
static void render_chunk(rg_engine *e, float *out, float *const *tracks, float *const *sends, uint32_t n, int32_t playing, int32_t audition) {
    float bus[CHUNK * 2u] = {0};
    float buf[CHUNK * 2u], room[CHUNK * 2u], sent[CHUNK] = {0};
    const float wanted = a_load_f(&e->room_amount);

    for (int i = 0; i < LANES; ++i) {
        lane *l = &e->lanes[i];
        memset(buf, 0, sizeof buf);
        memset(room, 0, sizeof room);
        voice_mix(&l->main, buf, room, n);
        if (l->lead.riff || l->duck != 1.0f) {
            const float half = (float)(e->bar_frames / 2u), into = (float)e->in_bar - half;
            for (uint32_t f = 0; f < n; ++f) {
                l->duck = approach(l->duck, l->lead.riff ? 1.0f - DUCK * (into + (float)f) / half : 1.0f, e->gain_step);
                buf[f * 2u] *= l->duck;
                buf[f * 2u + 1u] *= l->duck;
                room[f * 2u] *= l->duck;
                room[f * 2u + 1u] *= l->duck;
            }
            voice_mix(&l->lead, buf, room, n);
        }
        for (int r = 0; r < RELEASES; ++r) voice_mix(&l->release[r], buf, room, n);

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
            buf[f * 2u] = a;
            buf[f * 2u + 1u] = b;
            room[f] = 0.5f * (room[f * 2u] + room[f * 2u + 1u]) * l->gain * (i == PREVIEW ? 1.0f : e->song_gain);
        }
        float *to = !tracks ? bus : i == PREVIEW ? NULL : tracks[i];
        if (to)
            for (uint32_t s = 0; s < n * 2u; ++s) to[s] += buf[s];
        float *send = !tracks ? sent : to ? sends[i] : NULL;
        if (send)
            for (uint32_t f = 0; f < n; ++f) send[f] += room[f] * (tracks ? wanted : 1.0f);
    }
    if (tracks) return;
    for (uint32_t f = 0; f < n; ++f) {
        e->room_gain = approach(e->room_gain, wanted, e->gain_step);
        sent[f] *= e->room_gain;
    }
    rg_tail_run(&e->tail, sent, bus, n);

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

static void render(rg_engine *e, float *out_lr, float *const *tracks, float *const *sends, uint32_t frames) {
    uint32_t done = 0;
    const int32_t made = (int32_t)frames;
    (void)a_add(&e->begun, 1); // before looking: what is replaced from now on will be seen next time
    for (int i = 0; i < RG_SOUNDS; ++i) e->now[i] = a_load_s(&e->sounds[i]);
    for (int i = 0; i < LANES; ++i)
        for (int r = 0; r < RELEASES; ++r) {
            voice *v = &e->lanes[i].release[r];
            if (v->riff && v->d != data_now(e, v->riff)) v->step = -e->fade_step;
        }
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

        const uint32_t half = e->bar_frames / 2u;
        for (int t = 0; t < RG_TRACKS; ++t) {
            const int32_t cell = playing && !e->over ? a_load(&e->cells[t][e->bar]) : 0;
            const uint32_t pos = (uint32_t)(cell >> 16) * e->bar_frames + e->in_bar;
            lane *l = &e->lanes[t];
            lane_aim(e, l, &l->main, cell & 0xffff, pos, fade);

            const int32_t lead = playing && !e->over && e->in_bar >= half ? a_load(&e->leads[t][e->bar]) : 0;
            const uint32_t to_go = e->bar_frames - e->in_bar; // rises from nothing, however late it starts
            const riff_data *into = data_now(e, lead);
            if (lane_aim(e, l, &l->lead, lead, into ? into->body - to_go : 0u, fade) && l->lead.riff) l->lead.step = 1.0f / (float)to_go;
        }
        const uint32_t a_bar = playing ? e->bar : e->idle_bar;
        const uint32_t a_in = playing ? e->in_bar : e->idle_in_bar;
        const riff_data *heard = data_now(e, audition);
        const uint32_t a_pos = heard ? (a_bar % (heard->body / e->bar_frames)) * e->bar_frames + a_in : 0u;
        lane_aim(e, &e->lanes[PREVIEW], &e->lanes[PREVIEW].main, audition, a_pos, e->fade_step * 0.25f);

        uint32_t n = frames < CHUNK ? frames : CHUNK;
        if (n > e->bar_frames - a_in) n = e->bar_frames - a_in;
        if (a_in < half && n > half - a_in) n = half - a_in; // lead-ins start exactly halfway
        float *to[RG_TRACKS], *into_room[RG_TRACKS];
        for (int t = 0; tracks && t < RG_TRACKS; ++t) {
            to[t] = tracks[t] ? tracks[t] + (size_t)done * 2u : NULL;
            into_room[t] = tracks[t] ? sends[t] + done : NULL;
        }
        render_chunk(e, out_lr ? out_lr + (size_t)done * 2u : NULL, tracks ? to : NULL, into_room, n, playing, audition);

        if (playing) {
            clock_advance(&e->bar, &e->in_bar, n, e->bar_frames);
            if (e->in_bar == 0 && e->bar >= loop) e->bar = 0;
        } else {
            clock_advance(&e->idle_bar, &e->idle_in_bar, n, e->bar_frames);
        }
        done += n;
        frames -= n;
    }

    (void)a_add(&e->done, made);
    a_store(&e->pub_pos, (int32_t)(e->bar * e->bar_frames + e->in_bar));
    for (int t = 0; t < RG_TRACKS; ++t) {
        a_store_f(&e->pub_level[t], meter(e->lanes[t].level));
    }
    for (int b = 0; b < 3; ++b) {
        a_store_f(&e->pub_band[b], meter(e->band[b]));
    }
}

void rg_render(rg_engine *e, float *out_lr, uint32_t frames) { render(e, out_lr, NULL, NULL, frames); }

// --- Offline ---------------------------------------------------------------
uint32_t rg_sample_rate(const rg_engine *e) { return (uint32_t)lround(e->sample_rate); }

uint32_t rg_offline_start(rg_engine *e, int heard[RG_TRACKS]) {
    memset(e->lanes, 0, sizeof e->lanes);
    for (int i = 0; i < LANES; ++i) {
        lane *l = &e->lanes[i];
        l->gain = l->duck = 1.0f;
        if (i == PREVIEW) continue;
        l->gain = a_load(&e->muted[i]) ? 0.0f : a_load_f(&e->volume[i]);
        heard[i] = 0;
        for (int b = 0; b < a_load(&e->loop_bars) && l->gain > 0.0f; ++b) heard[i] |= a_load(&e->cells[i][b]) != 0;
    }
    e->song_gain = 1.0f;
    e->bar = e->in_bar = 0;
    e->over = 0;
    a_store(&e->seek_bar, 0);
    rg_audition(e, 0);
    rg_set_playing(e, 1);
    return (uint32_t)a_load(&e->loop_bars);
}

void rg_offline_end(rg_engine *e, int over) { e->over = over; }

void rg_offline_render(rg_engine *e, float *const tracks[RG_TRACKS], float *const sends[RG_TRACKS], uint32_t frames) { render(e, NULL, tracks, sends, frames); }

const rg_room *rg_offline_room(const rg_engine *e) { return &e->room; }
