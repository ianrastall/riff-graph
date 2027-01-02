// How well two riffs go together. Two things are measured, sixteenth by sixteenth, over four bars:
//
// Clashing: notes of one riff that sound together with notes a semitone away, or slightly out of tune, in the other.
// The built-in riffs score below 0.2 against each other; move one of them up a semitone and it is 0.4 to 1.
// Crowding: the riffs are loud in the same bands at the same time, so that one covers the other. Two bass lines or two
// drum kits score around 0.7, a bass and a tune around 0.15.
#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "rg_core.h"
#include "rg_spectra.h"
#include "rg_threads.h"

enum { BANDS = 24, PARTIALS = 14, STEPS = 64 };

typedef struct moment {
    float band[BANDS], all;                 // energies
    float at[PARTIALS], height[PARTIALS];   // in Hz, rising; amplitudes. 0 Hz: no more
} moment;

struct rg_profile {
    int steps;
    moment now[STEPS];
};

static double most(double a, double b) { return a > b ? a : b; }

// Bands as wide as the ear's, from 60 Hz to 12 kHz.
static double ear(double hz) { return 21.4 * log10(1.0 + 0.00437 * hz); }

static void listen(moment *m, const rg_spectra *f, double rate) {
    const double width = rate / (double)f->size, first = ear(60.0), wide = (ear(12000.0) - first) / BANDS;
    const size_t end = (size_t)(12000.0 / width) < f->size / 2u - 2u ? (size_t)(12000.0 / width) : f->size / 2u - 2u;
    float a[4096 * 4];
    const size_t known = end + 2u < sizeof a / sizeof *a ? end + 2u : sizeof a / sizeof *a;
    for (size_t k = 0; k < known; ++k) { // both sides together
        const size_t j = k ? f->size - k : 0u;
        const float lr = 0.5f * (f->re[k] + f->re[j]), li = 0.5f * (f->im[k] - f->im[j]), rr = 0.5f * (f->im[k] + f->im[j]), ri = 0.5f * (f->re[j] - f->re[k]);
        a[k] = sqrtf(lr * lr + li * li + rr * rr + ri * ri) * 4.0f / (float)f->size;
    }
    for (size_t k = (size_t)(30.0 / width) + 1u; k + 2u < known; ++k) {
        const double hz = (double)k * width;
        const float e = a[k] * a[k];
        m->all += e;
        const int b = (int)((ear(hz) - first) / wide);
        if (hz >= 60.0 && b < BANDS) m->band[b] += e;
    }
    // Partials: peaks that stand out from what is around them, as those of notes do and those of drums do not.
    for (size_t k = (size_t)(70.0 / width) + 6u; k + 8u < known && (double)k * width < 1400.0; ++k) {
        if (!(a[k] > a[k - 1u] && a[k] >= a[k + 1u] && a[k] > 1e-4f)) continue;
        const float around = fmaxf(fmaxf(a[k - 4u], a[k + 4u]), fmaxf(a[k - 5u], a[k + 5u]));
        if (a[k] < 3.5f * around) continue;
        const float bend = a[k - 1u] - 2.0f * a[k] + a[k + 1u], off = bend < 0.0f ? 0.5f * (a[k - 1u] - a[k + 1u]) / bend : 0.0f;
        int slot = -1;
        for (int i = 0; i < PARTIALS && slot < 0; ++i) if (m->at[i] == 0.0f) slot = i;
        if (slot < 0) { // keep the loudest
            slot = 0;
            for (int i = 1; i < PARTIALS; ++i) if (m->height[i] < m->height[slot]) slot = i;
            if (m->height[slot] >= a[k]) continue;
        }
        m->at[slot] = (float)(((double)k + off) * width);
        m->height[slot] = a[k];
    }
}

rg_profile *rg_profile_of(const rg_engine *e, int32_t riff) {
    uint32_t body;
    if (!rg_riff_frames(e, riff, &body)) return NULL;
    float *lr = malloc((size_t)body * 2u * sizeof *lr);
    rg_profile *p = lr && rg_look_at(e, riff, lr) ? rg_profile_from(e, riff, lr) : NULL;
    free(lr);
    return p;
}

rg_profile *rg_profile_from(const rg_engine *e, int32_t riff, const float *lr) {
    uint32_t body;
    if (!rg_riff_frames(e, riff, &body)) return NULL;
    const double rate = rg_sample_rate(e);
    const int beats = (int)rg_beats(e), here = (int)rg_bars_of(e, riff) * beats * 4;
    rg_profile *p = calloc(1, sizeof *p);
    float *l = malloc((size_t)body * 2u * sizeof *l), *r = l ? l + body : NULL;
    rg_spectra f = {0};
    if (!p || !l || !rg_spectra_make(&f, rg_spectra_size(rate))) {
        free(p); free(l);
        return NULL;
    }
    for (uint32_t i = 0; i < body; ++i) {
        l[i] = lr[i * 2u];
        r[i] = lr[i * 2u + 1u];
    }
    p->steps = 16 * beats;
    for (int s = 0; s < p->steps; ++s) {
        if (s >= here) { p->now[s] = p->now[s - here]; continue; } // two bars, twice
        rg_look(&f, l, r, body, (int64_t)body * s / here);
        listen(&p->now[s], &f, rate);
    }
    rg_spectra_free(&f);
    free(l);
    return p;
}

typedef struct work { const rg_engine *e; const int32_t *riffs; int count; rg_profile **out; volatile long next; } work;

static void some(void *job) {
    work *w = job;
    for (long n; (n = rg_next(&w->next)) < w->count;) w->out[n] = rg_profile_of(w->e, w->riffs[n]);
}

void rg_profiles_of(const rg_engine *e, const int32_t *riffs, int count, rg_profile **out) {
    work w = {e, riffs, count, out, 0};
    rg_in_parallel(some, &w, 8);
}

void rg_profile_free(rg_profile *p) { free(p); }

// 1 for notes a semitone apart, or out of tune with each other, in whatever octave; 0 for all others.
static float rubbing(float f1, float f2) {
    float d = fabsf(log2f(f1 / f2)) * 12.0f;
    d = fabsf(d - 12.0f * floorf(d / 12.0f + 0.5f));
    if (d < 0.15f || d > 1.7f) return 0.0f;
    return d < 0.4f ? (d - 0.15f) * 4.0f : d > 1.3f ? (1.7f - d) * 2.5f : 1.0f;
}

rg_match rg_match_of(const rg_profile *a, const rg_profile *b, float *why) {
    double rub = 0.0, tones = 0.0, same = 0.0, ea = 0.0, eb = 0.0;
    for (int s = 0; s < a->steps && s < b->steps; ++s) {
        const moment *x = &a->now[s], *y = &b->now[s];
        double hx = 0.0, hy = 0.0;
        for (int i = 0; i < PARTIALS && x->at[i] > 0.0f; ++i) hx += x->height[i] * x->height[i];
        for (int j = 0; j < PARTIALS && y->at[j] > 0.0f; ++j) hy += y->height[j] * y->height[j];
        for (int i = 0; i < PARTIALS && x->at[i] > 0.0f; ++i)
            for (int j = 0; j < PARTIALS && y->at[j] > 0.0f; ++j) rub += x->height[i] * y->height[j] * rubbing(x->at[i], y->at[j]);
        tones += most(sqrt(hx * hy), 0.5 * sqrt((double)x->all * y->all)); // what is mostly noise has few notes to clash
        for (int k = 0; k < BANDS; ++k) same += sqrtf(x->band[k] * y->band[k]);
        ea += x->all;
        eb += y->all;
    }
    const double parts[2] = {tones > 1e-9 ? rub / tones : 0.0, ea > 1e-9 && eb > 1e-9 ? same / sqrt(ea * eb) : 0.0};
    static const double most_that_is[2][3] = {{0.20, 0.30, 0.45}, {0.50, 0.64, 0.80}}; // good, workable, allowable
    int match = RG_GOOD;
    for (int k = 0; k < 2; ++k) {
        int m = RG_GOOD;
        while (m > RG_CLASH && parts[k] > most_that_is[k][RG_GOOD - m]) --m;
        if (m < match) match = m;
        if (why) why[k] = (float)parts[k];
    }
    return (rg_match)match;
}
