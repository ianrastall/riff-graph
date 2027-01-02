#include "rg_room.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "rg_dsp.h"

#define PI 3.14159265358979323846
#define SOUND 343.0 // metres in a second

// --- The hall --------------------------------------------------------------
// Metres: how long, wide and high it is, and where the two microphones are.
static const double k_hall[3] = {13.0, 9.0, 5.0}, k_ear[3] = {3.2, 4.3, 1.6};

enum { OCTAVES = 9 }; // 63 Hz to 16 kHz
// How much of a sound each surface swallows, as in the usual tables.
static const double k_boards[OCTAVES] = {.15, .15, .11, .10, .07, .06, .07, .07, .07}, k_ceiling[OCTAVES] = {.14, .14, .10, .06, .05, .04, .03, .03, .03},
                    k_panels[OCTAVES] = {.25, .28, .22, .17, .09, .10, .11, .11, .11}, k_curtains[OCTAVES] = {.05, .07, .31, .49, .75, .70, .60, .60, .60},
                    k_air[OCTAVES] = {.0001, .0001, .0003, .0006, .0010, .0019, .0058, .0203, .0600}; // in a metre
#define CURTAINS 0.35 // this much of the walls is curtain, the rest panelling

// Where each family sits, seen from the microphones: metres, and degrees to the right. The user's own sounds are last.
static const struct { double away, angle; } k_places[RG_OWN_PLACE + 1] = {
    {2.4, 0.0}, {1.8, -8.0}, {3.2, -25.0}, {3.0, 18.0}, {2.8, 35.0}, {5.0, -35.0}, {4.6, 28.0}, {3.6, -12.0}, {2.4, 0.0}};
#define WIDE 0.6    // metres from the middle of an instrument to its left and right side
#define SEATED 1.1  // and above the floor

// Every recording was made close to its instrument. These two say how much of the room is mixed in with them: the one
// choice here that is made by ear, and not worked out.
#define EARLY 0.14            // -17 dB, for all reflections
#define LATE 0.049            // -26 dB for somebody one metre away
#define EARLY_SECONDS 0.055   // after that, reflections are so many that they are part of the reverberation
#define DENSE_SECONDS 0.030   // the reverberation has built up by then

static double wall(int o) { return CURTAINS * k_curtains[o] + (1.0 - CURTAINS) * k_panels[o]; }

// Eyring's formula.
static double decay(int o) {
    const double x = k_hall[0], y = k_hall[1], z = k_hall[2], area = 2.0 * (x * y + x * z + y * z);
    const double swallowed = x * y * (k_boards[o] + k_ceiling[o]) + 2.0 * (x + y) * z * wall(o);
    return 0.161 * x * y * z / (-area * log(1.0 - swallowed / area) + 4.0 * k_air[o] * x * y * z);
}

float rg_room_level(int place) { return (float)(LATE * k_places[place].away); }

// --- Octaves ---------------------------------------------------------------
// How much bin k belongs to an octave; together 1. Below the second octave there is less and less: a small hall full of
// bass is mud, which is why such rooms have traps for it.
static double share(size_t k, size_t size, double rate, int octave) {
    const double hz = (double)(k <= size / 2u ? k : size - k) * rate / (double)size;
    const double at = hz > 1.0 ? log2(hz / 62.5) : -9.0, off = fabs((at > OCTAVES - 1 ? OCTAVES - 1 : at) - octave);
    return octave == 0 || off >= 1.0 ? 0.0 : 0.5 + 0.5 * cos(PI * off);
}

// Adds what is in f->re and f->im, as far as it lies in this octave, to a spectrum.
static void add_octave(rg_spectra *f, double rate, int octave, float *re, float *im) {
    rg_transform(f, 0);
    for (size_t k = 0; k < f->size; ++k) {
        const float s = (float)share(k, f->size, rate, octave);
        re[k] += s * f->re[k];
        im[k] += s * f->im[k];
    }
}

// --- Reverberation ---------------------------------------------------------
static size_t power_from(double least) {
    size_t n = 64;
    while ((double)n < least) n *= 2u;
    return n;
}

void rg_room_free(rg_room *r) {
    free(r->re);
    r->re = NULL;
}

// Noise, different on both sides, that dies away in every octave as fast as the hall lets it. `energy`: of the one around
// 1 kHz, for each unit of bandwidth; unlike that of the whole it does not depend on the sample rate.
static int make_noise(const rg_room *r, double rate, size_t frames, float *left, float *right, double *energy) {
    rg_spectra f = {0}, white = {0};
    const size_t size = power_from((double)frames);
    const int ok = rg_spectra_make(&f, size) && rg_spectra_make(&white, size);
    uint32_t rng = 7u;
    for (size_t i = 0; ok && i < size; ++i) {
        for (int side = 0; side < 2; ++side) {
            rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5;
            (side ? white.im : white.re)[i] = (float)rng / 4294967296.0f - 0.5f;
        }
    }
    if (ok) rg_transform(&white, 0);
    for (int o = 1; ok && o < OCTAVES; ++o) {
        for (size_t k = 0; k < size; ++k) {
            const float s = (float)share(k, size, rate, o);
            f.re[k] = s * white.re[k];
            f.im[k] = s * white.im[k];
        }
        rg_transform(&f, 1);
        for (size_t i = r->block; i < frames; ++i) {
            const double t = (double)i / rate, built = fmin(1.0, (t - r->block / rate) / (DENSE_SECONDS - r->block / rate)), end = fmin(1.0, 10.0 * (double)(frames - i) / (double)frames);
            const float g = (float)(exp(-6.9078 * t / r->seconds[o]) * pow(built, 1.5) * end);
            if (o == 4) *energy += (double)g * g / 12.0 * (double)size * (double)size; // 1/12: of the noise
            left[i] += g * f.re[i];
            right[i] += g * f.im[i];
        }
    }
    rg_spectra_free(&f);
    rg_spectra_free(&white);
    return ok;
}

int rg_room_make(rg_room *r, double rate) {
    memset(r, 0, sizeof *r);
    double longest = 0.0;
    for (int o = 0; o < OCTAVES; ++o) {
        r->seconds[o] = decay(o);
        if (o) longest = fmax(longest, r->seconds[o]);
    }
    r->block = (uint32_t)power_from(0.0075 * rate); // near 10 ms: the reverberation begins one block after the sound
    r->size = (size_t)r->block * 2u;
    r->parts = (uint32_t)(longest * rate / r->block);
    const size_t frames = (size_t)(r->parts + 1u) * r->block;
    double energy = 0.0;
    rg_spectra f = {0};
    float *sides = calloc(frames * 2u, sizeof *sides), *left = sides, *right = sides ? sides + frames : NULL;
    r->re = malloc(r->parts * r->size * 2u * sizeof *r->re);
    r->im = r->re ? r->re + r->parts * r->size : NULL;
    const int ok = sides && r->re && rg_spectra_make(&f, r->size) && make_noise(r, rate, frames, left, right, &energy);
    if (ok) {
        const float g = (float)(1.0 / sqrt(energy) / (double)r->size); // as loud as what goes in; and the way back is not divided
        for (uint32_t p = 0; p < r->parts; ++p) {
            for (size_t i = 0; i < r->size; ++i) {
                f.re[i] = i < r->block ? g * left[(size_t)(p + 1u) * r->block + i] : 0.0f;
                f.im[i] = i < r->block ? g * right[(size_t)(p + 1u) * r->block + i] : 0.0f;
            }
            rg_transform(&f, 0);
            memcpy(r->re + p * r->size, f.re, r->size * sizeof(float));
            memcpy(r->im + p * r->size, f.im, r->size * sizeof(float));
        }
    }
    free(sides);
    rg_spectra_free(&f);
    if (!ok) rg_room_free(r);
    return ok;
}

int rg_tail_make(rg_tail *t, const rg_room *room) {
    memset(t, 0, sizeof *t);
    t->room = room;
    const size_t all = room->parts * room->size;
    t->memory = malloc((all * 2u + room->size * 2u) * sizeof(float));
    if (!t->memory || !rg_spectra_make(&t->f, room->size)) {
        rg_tail_free(t);
        return 0;
    }
    t->re = t->memory; t->im = t->re + all;
    t->in = t->im + all; t->left = t->in + room->size; t->right = t->left + room->block;
    rg_tail_clear(t);
    return 1;
}

void rg_tail_free(rg_tail *t) {
    free(t->memory);
    rg_spectra_free(&t->f);
    memset(t, 0, sizeof *t);
}

void rg_tail_clear(rg_tail *t) {
    memset(t->memory, 0, (t->room->parts * t->room->size * 2u + t->room->size * 2u) * sizeof(float));
    t->at = t->part = 0;
    t->quiet = t->room->parts + 1u;
}

// A block is complete: what the room answers during the next one. Overlap-save, one transform each way.
static void answer(rg_tail *t) {
    const rg_room *r = t->room;
    const size_t size = r->size, block = r->block;
    int silent = 1;
    for (size_t i = block; i < size && silent; ++i) silent = t->in[i] == 0.0f;
    t->quiet = !silent ? 0u : t->quiet > r->parts ? t->quiet : t->quiet + 1u;
    if (t->quiet > r->parts) { // nothing has been heard for as long as the room can remember
        memset(t->in, 0, (size * 2u) * sizeof(float)); // and the answer, which lies behind it
        if (t->quiet == r->parts + 1u) memset(t->re, 0, r->parts * size * 2u * sizeof(float)), ++t->quiet;
        return;
    }
    memcpy(t->f.re, t->in, size * sizeof(float));
    memset(t->f.im, 0, size * sizeof(float));
    rg_transform(&t->f, 0);
    memcpy(t->re + t->part * size, t->f.re, size * sizeof(float));
    memcpy(t->im + t->part * size, t->f.im, size * sizeof(float));
    memset(t->f.re, 0, size * sizeof(float));
    memset(t->f.im, 0, size * sizeof(float));
    for (uint32_t p = 0; p < r->parts; ++p) {
        const size_t then = (size_t)(t->part >= p ? t->part - p : t->part + r->parts - p) * size;
        rg_gather(t->f.re, t->f.im, t->re + then, t->im + then, r->re + p * size, r->im + p * size, (uint32_t)size);
    }
    t->part = t->part + 1u < r->parts ? t->part + 1u : 0u;
    rg_transform(&t->f, 1);
    memcpy(t->left, t->f.re + block, block * sizeof(float));
    memcpy(t->right, t->f.im + block, block * sizeof(float));
    memcpy(t->in, t->in + block, block * sizeof(float));
}

void rg_tail_run(rg_tail *t, const float *mono, float *lr, uint32_t frames) {
    const uint32_t block = t->room->block;
    while (frames) {
        const uint32_t n = block - t->at < frames ? block - t->at : frames;
        for (uint32_t i = 0; i < n; ++i) {
            lr[i * 2u] += t->left[t->at + i];
            lr[i * 2u + 1u] += t->right[t->at + i];
        }
        memcpy(t->in + block + t->at, mono, n * sizeof(float));
        mono += n;
        lr += (size_t)n * 2u;
        frames -= n;
        t->at += n;
        if (t->at == block) {
            t->at = 0;
            answer(t);
        }
    }
}

// --- The first reflections -------------------------------------------------
// Each is the sound as if it came from a mirror image of the instrument behind the walls. Up to three walls deep.
enum { DEEP = 3 };

void rg_early_free(rg_early *e) {
    free(e->re[0]);
    memset(e, 0, sizeof *e);
}

// Two microphones close together, turned 55 degrees to either side; each hears best what is before it.
static double hears(int ear, double to_x, double to_y, double away) {
    const double turned = (ear ? 55.0 : -55.0) * PI / 180.0;
    return 0.5 + 0.5 * (to_x * cos(turned) + to_y * sin(turned)) / away;
}

int rg_early_make(rg_early *e, double rate, int place) {
    memset(e, 0, sizeof *e);
    e->size = power_from(EARLY_SECONDS * 8.0 / 3.0 * rate);
    const size_t n = e->size;
    rg_spectra f = {0};
    float *all = calloc(n * 4u, sizeof *all);
    if (!all || !rg_spectra_make(&f, n)) {
        free(all);
        return 0;
    }
    e->re[0] = all; e->im[0] = all + n; e->re[1] = all + n * 2u; e->im[1] = all + n * 3u;

    const double angle = k_places[place].angle * PI / 180.0, away = k_places[place].away;
    // Two real signals, left + i right = z, go through four filters (from a side to an ear) as z * a + conj(z) * b.
    for (int part = 0; part < 2; ++part) {
        for (int o = 1; o < OCTAVES; ++o) {
            memset(f.re, 0, n * sizeof(float));
            memset(f.im, 0, n * sizeof(float));
            for (int side = 0; side < 2; ++side) {
                const double w = side ? WIDE : -WIDE;
                const double from[3] = {k_ear[0] + away * cos(angle) - w * sin(angle), k_ear[1] + away * sin(angle) + w * cos(angle), SEATED};
                for (int i = 0; i < 2 * DEEP + 1; ++i)
                    for (int j = 0; j < 2 * DEEP + 1; ++j)
                        for (int k = 0; k < 2 * DEEP + 1; ++k) {
                            const int room[3] = {i - DEEP, j - DEEP, k - DEEP}, walls = abs(room[0]) + abs(room[1]) + abs(room[2]);
                            if (!walls || walls > DEEP) continue; // the sound itself is there already
                            double to[3], far2 = 0.0;
                            for (int a = 0; a < 3; ++a) {
                                const double image = room[a] * k_hall[a] + (room[a] & 1 ? k_hall[a] - from[a] : from[a]);
                                to[a] = image - k_ear[a];
                                far2 += to[a] * to[a];
                            }
                            const double far_ = sqrt(far2), late = (far_ - away) / SOUND;
                            if (late >= EARLY_SECONDS) continue;
                            // Floor and ceiling take turns, beginning with the one that is met first.
                            const int up = abs(room[2]), floors = room[2] < 0 ? (up + 1) / 2 : up / 2;
                            const double left = pow(1.0 - wall(o), 0.5 * (abs(room[0]) + abs(room[1]))) * pow(1.0 - k_boards[o], 0.5 * floors) * pow(1.0 - k_ceiling[o], 0.5 * (up - floors));
                            const double fade = late < 0.5 * EARLY_SECONDS ? 1.0 : 0.5 + 0.5 * cos(PI * (late / EARLY_SECONDS * 2.0 - 1.0));
                            const size_t at = (size_t)(late * rate + 0.5);
                            for (int ear = 0; ear < 2; ++ear) {
                                const float g = (float)(0.5 * EARLY * away / far_ * left * fade * hears(ear, to[0], to[1], far_));
                                // a = (ll + rr + i (lr - rl)) / 2, b = (ll - rr + i (lr + rl)) / 2
                                if (side == ear) f.re[at] += part && side ? -g : g;
                                else f.im[at] += !part && side ? -g : g;
                            }
                        }
            }
            add_octave(&f, rate, o, e->re[part], e->im[part]);
        }
        // Cut out like that, an octave begins to sound before its moment. Nothing may be heard before the sound itself.
        memcpy(f.re, e->re[part], n * sizeof(float));
        memcpy(f.im, e->im[part], n * sizeof(float));
        rg_transform(&f, 1);
        for (size_t i = 0; i < n; ++i) {
            const double in = fmin(1.0, (double)i / (0.0015 * rate)), out = i < n * 3u / 8u ? fmin(1.0, 16.0 * (double)(n * 3u / 8u - i) / (double)n) : 0.0;
            const float g = (float)(in * in * (3.0 - 2.0 * in) * out / (double)n / (double)n); // neither way back is divided
            f.re[i] *= g;
            f.im[i] *= g;
        }
        rg_transform(&f, 0);
        memcpy(e->re[part], f.re, n * sizeof(float));
        memcpy(e->im[part], f.im, n * sizeof(float));
    }
    rg_spectra_free(&f);
    return 1;
}

int rg_early_add(const rg_early *e, float *lr, uint32_t frames) {
    const size_t n = e->size, before = n * 3u / 8u, hop = n - before, size = n * sizeof(float);
    rg_spectra f = {0};
    float *memory = calloc(n * 6u, sizeof *memory);
    if (!memory || !rg_spectra_make(&f, n)) {
        free(memory);
        return 0;
    }
    float *left = memory, *right = left + n, *zr = right + n, *zi = zr + n, *cr = zi + n, *ci = cr + n;
    size_t read = 0; // what has been taken from `lr`, which is overwritten as we go
    for (size_t from = 0; from < frames; from += hop) {
        memmove(left, left + hop, before * sizeof(float));
        memmove(right, right + hop, before * sizeof(float));
        for (size_t i = before; i < n; ++i, ++read) {
            left[i] = read < frames ? lr[read * 2u] : 0.0f;
            right[i] = read < frames ? lr[read * 2u + 1u] : 0.0f;
        }
        size_t heard = 0;
        while (heard < n && left[heard] == 0.0f && right[heard] == 0.0f) ++heard;
        if (heard == n) continue; // most riffs have died away well before their end
        memcpy(f.re, left, size);
        memcpy(f.im, right, size);
        rg_transform(&f, 0);
        memcpy(zr, f.re, size);
        memcpy(zi, f.im, size);
        cr[0] = zr[0];
        ci[0] = -zi[0];
        for (size_t k = 1; k < n; ++k) { cr[k] = zr[n - k]; ci[k] = -zi[n - k]; }
        memset(f.re, 0, size);
        memset(f.im, 0, size);
        rg_gather(f.re, f.im, zr, zi, e->re[0], e->im[0], (uint32_t)n);
        rg_gather(f.re, f.im, cr, ci, e->re[1], e->im[1], (uint32_t)n);
        rg_transform(&f, 1);
        for (size_t i = 0; i < hop && from + i < frames; ++i) {
            lr[(from + i) * 2u] += f.re[before + i];
            lr[(from + i) * 2u + 1u] += f.im[before + i];
        }
    }
    free(memory);
    rg_spectra_free(&f);
    return 1;
}
