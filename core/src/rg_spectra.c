#include "rg_spectra.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "rg_dsp.h"

#define PI 3.14159265358979323846

void rg_spectra_free(rg_spectra *f) { free(f->re); }

size_t rg_spectra_size(double rate) {
    size_t n = 512;
    while ((double)n < 0.06 * rate) n *= 2u;
    return n;
}

int rg_spectra_make(rg_spectra *f, size_t n) {
    f->size = n;
    f->re = malloc(n * 7u * sizeof(float));
    if (!f->re) return 0;
    f->im = f->re + n; f->re2 = f->im + n; f->im2 = f->re2 + n; f->wr = f->im2 + n; f->wi = f->wr + n; f->window = f->wi + n;
    for (size_t i = 0; i < n; ++i) {
        f->wr[i] = (float)cos(2.0 * PI * (double)i / (double)n);
        f->wi[i] = (float)-sin(2.0 * PI * (double)i / (double)n);
        f->window[i] = (float)(0.5 - 0.5 * cos(2.0 * PI * ((double)i + 0.5) / (double)n));
    }
    return 1;
}

// In place as far as the caller can tell. Backwards is the same with the parts exchanged, and not divided by the size.
void rg_transform(rg_spectra *f, int backwards) {
    float *xr = backwards ? f->im : f->re, *xi = backwards ? f->re : f->im, *yr = f->re2, *yi = f->im2;
    float *const home = xr;
    for (size_t half = f->size / 2u, run = 1; half; half /= 2u, run *= 2u) {
        rg_butterflies(xr, xi, yr, yi, f->wr, f->wi, (uint32_t)half, (uint32_t)run);
        float *t = xr; xr = yr; yr = t;
        t = xi; xi = yi; yi = t;
    }
    if (xr != home) {
        memcpy(yr, xr, f->size * sizeof *xr);
        memcpy(yi, xi, f->size * sizeof *xi);
    }
}

void rg_look(rg_spectra *f, const float *l, const float *r, int64_t n, int64_t at) { // the frame that begins at `at`
    for (int64_t i = 0; i < (int64_t)f->size; ++i) {
        const int there = at + i >= 0 && at + i < n;
        f->re[i] = there ? l[at + i] * f->window[i] : 0.0f;
        f->im[i] = there ? r[at + i] * f->window[i] : 0.0f;
    }
    rg_transform(f, 0);
}
