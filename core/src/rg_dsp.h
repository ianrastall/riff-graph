// Internal: the loops that do nearly all the work. On a processor with AVX2 they run in assembly
// (asm/x64/dsp.asm); the C versions give the same results to the bit, and are what runs anywhere else.
#pragma once

#include <stdint.h>

// Adds `frames` of 16-bit stereo to `out`, times a gain that starts at `gain` and grows by `step` each frame.
void rg_mix(float *out, const int16_t *in, uint32_t frames, float gain, float step);

// Reads a 16-bit mono recording at any speed, through a 4-point Hermite curve, as -32768..32767.
// Positions are 32.32 fixed point. The caller makes sure that every sample from one before the
// first position to two after the last is there. `pcm` need not be aligned.
void rg_interpolate(float *out, const uint8_t *pcm, uint32_t count, uint64_t position, uint64_t step);

// The sum of a[i] * b[i]: how alike two pieces of sound are, and what a filter does.
float rg_dot(const float *a, const float *b, uint32_t count);

// One pass of a Fourier transform (Stockham's, so that nothing has to be sorted): `half` groups of `run`, both powers
// of two, from x to y. wr and wi are the cosines and minus sines of a full turn in 2 * half * run steps.
void rg_butterflies(const float *xr, const float *xi, float *yr, float *yi, const float *wr, const float *wi, uint32_t half, uint32_t run);

// y += x * h, for spectra of `count` bins, a multiple of 8: what a long filter spends its time on.
void rg_gather(float *yr, float *yi, const float *xr, const float *xi, const float *hr, const float *hi, uint32_t count);

// For tests: 1 = C only. Gives whether assembly is used from now on.
int rg_dsp_portable(int portable);
