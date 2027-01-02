// Internal: Fourier transforms of windowed pieces of sound.
#pragma once

#include <stddef.h>
#include <stdint.h>

// Left and right go through one transform together, as the real and the imaginary part.
typedef struct rg_spectra {
    size_t size; // a power of two
    float *re, *im, *re2, *im2, *wr, *wi, *window;
} rg_spectra;

size_t rg_spectra_size(double rate); // near 85 ms: good for telling notes apart
int rg_spectra_make(rg_spectra *f, size_t size); // 0 if out of memory
void rg_spectra_free(rg_spectra *f);
// In place as far as the caller can tell. Backwards is the same with the parts exchanged, and not divided by the size.
void rg_transform(rg_spectra *f, int backwards);
void rg_look(rg_spectra *f, const float *l, const float *r, int64_t n, int64_t at); // the piece that begins at `at`
