#include "rg_dsp.h"

#include <string.h>

// --- The same in C ---------------------------------------------------------
static void mix_c(float *out, const int16_t *in, uint32_t frames, float gain, float step) {
    for (uint32_t i = 0; i < frames; ++i) {
        const float g = gain + step * (float)i;
        out[i * 2u] += (float)in[i * 2u] * g;
        out[i * 2u + 1u] += (float)in[i * 2u + 1u] * g;
    }
}

static void interpolate_c(float *out, const uint8_t *pcm, uint32_t count, uint64_t position, uint64_t step) {
    for (uint32_t i = 0; i < count; ++i, position += step) {
        int16_t s[4];
        memcpy(s, pcm + ((position >> 32) - 1u) * 2u, sizeof s);
        const float f = (float)(uint32_t)(position >> 9 & 0x7fffffu) * (1.0f / 8388608.0f);
        const float a = s[0], b = s[1], c = s[2], d = s[3];
        const float c1 = 0.5f * (c - a), c3 = 0.5f * (d - a) + 1.5f * (b - c), c2 = a - b + c1 - c3;
        out[i] = ((c3 * f + c2) * f + c1) * f + b;
    }
}

// Thirty-two sums side by side, added up in pairs at the end: the order the assembly does it in.
static float dot_c(const float *a, const float *b, uint32_t count) {
    float s[32] = {0};
    const uint32_t whole = count & ~31u;
    for (uint32_t i = 0; i < whole; i += 32u)
        for (uint32_t k = 0; k < 32u; ++k) s[k] += a[i + k] * b[i + k];
    for (uint32_t k = 0; k < 8u; ++k) s[k] = (s[k] + s[k + 8u]) + (s[k + 16u] + s[k + 24u]);
    for (uint32_t k = 0; k < 4u; ++k) s[k] += s[k + 4u];
    float sum = (s[0] + s[1]) + (s[2] + s[3]);
    for (uint32_t i = whole; i < count; ++i) sum += a[i] * b[i];
    return sum;
}

static void butterflies_c(const float *xr, const float *xi, float *yr, float *yi, const float *wr, const float *wi, uint32_t half, uint32_t run) {
    const size_t far_ = (size_t)half * run;
    for (uint32_t p = 0; p < half; ++p) {
        const float c = wr[p * run], s = wi[p * run];
        const float *ar = xr + (size_t)p * run, *ai = xi + (size_t)p * run;
        float *br = yr + (size_t)p * run * 2u, *bi = yi + (size_t)p * run * 2u;
        for (uint32_t q = 0; q < run; ++q) {
            const float r = ar[q] - ar[q + far_], i = ai[q] - ai[q + far_];
            br[q] = ar[q] + ar[q + far_];
            bi[q] = ai[q] + ai[q + far_];
            br[q + run] = r * c - i * s;
            bi[q + run] = r * s + i * c;
        }
    }
}

static void gather_c(float *yr, float *yi, const float *xr, const float *xi, const float *hr, const float *hi, uint32_t count) {
    for (uint32_t i = 0; i < count; ++i) {
        yr[i] += xr[i] * hr[i] - xi[i] * hi[i];
        yi[i] += xr[i] * hi[i] + xi[i] * hr[i];
    }
}

// --- Which one runs --------------------------------------------------------
#if defined(_MSC_VER) && defined(_M_X64)
#include <intrin.h>

void rg_mix_avx2(float *out, const int16_t *in, uint32_t frames, float gain, float step);
void rg_interpolate_avx2(float *out, const uint8_t *pcm, uint32_t count, uint64_t position, uint64_t step);
void rg_gather_avx2(float *yr, float *yi, const float *xr, const float *xi, const float *hr, const float *hi, uint32_t count);
float rg_dot_avx2(const float *a, const float *b, uint32_t count);
void rg_butterflies_avx2(const float *xr, const float *xi, float *yr, float *yi, const float *wr, const float *wi, uint32_t half, uint32_t run);

enum { UNKNOWN, ASSEMBLY, PORTABLE };
static volatile long s_which = UNKNOWN; // threads may find out at the same time: they all find the same

static int which(void) {
    if (s_which == UNKNOWN) {
        int r[4];
        __cpuid(r, 0);
        const int leaves = r[0];
        __cpuid(r, 1);
        const int system_saves = (r[2] & 1 << 27) && (r[2] & 1 << 28) && (_xgetbv(0) & 6u) == 6u; // and AVX
        if (leaves >= 7) __cpuidex(r, 7, 0);
        s_which = system_saves && leaves >= 7 && (r[1] & 1 << 5) ? ASSEMBLY : PORTABLE;
    }
    return s_which;
}

int rg_dsp_portable(int portable) {
    s_which = portable ? PORTABLE : UNKNOWN;
    return which() == ASSEMBLY;
}

void rg_mix(float *out, const int16_t *in, uint32_t frames, float gain, float step) {
    if (which() == ASSEMBLY) rg_mix_avx2(out, in, frames, gain, step);
    else mix_c(out, in, frames, gain, step);
}

void rg_interpolate(float *out, const uint8_t *pcm, uint32_t count, uint64_t position, uint64_t step) {
    const uint32_t whole = which() == ASSEMBLY ? count & ~7u : 0u;
    if (whole) rg_interpolate_avx2(out, pcm, whole, position, step);
    interpolate_c(out + whole, pcm, count - whole, position + whole * step, step);
}

float rg_dot(const float *a, const float *b, uint32_t count) { return which() == ASSEMBLY ? rg_dot_avx2(a, b, count) : dot_c(a, b, count); }

void rg_butterflies(const float *xr, const float *xi, float *yr, float *yi, const float *wr, const float *wi, uint32_t half, uint32_t run) {
    if (run >= 8u && which() == ASSEMBLY) rg_butterflies_avx2(xr, xi, yr, yi, wr, wi, half, run);
    else butterflies_c(xr, xi, yr, yi, wr, wi, half, run);
}

void rg_gather(float *yr, float *yi, const float *xr, const float *xi, const float *hr, const float *hi, uint32_t count) {
    if (which() == ASSEMBLY) rg_gather_avx2(yr, yi, xr, xi, hr, hi, count);
    else gather_c(yr, yi, xr, xi, hr, hi, count);
}
#else
int rg_dsp_portable(int portable) { (void)portable; return 0; }
void rg_mix(float *out, const int16_t *in, uint32_t frames, float gain, float step) { mix_c(out, in, frames, gain, step); }
void rg_interpolate(float *out, const uint8_t *pcm, uint32_t count, uint64_t position, uint64_t step) { interpolate_c(out, pcm, count, position, step); }
float rg_dot(const float *a, const float *b, uint32_t count) { return dot_c(a, b, count); }
void rg_butterflies(const float *xr, const float *xi, float *yr, float *yi, const float *wr, const float *wi, uint32_t half, uint32_t run) { butterflies_c(xr, xi, yr, yi, wr, wi, half, run); }
void rg_gather(float *yr, float *yi, const float *xr, const float *xi, const float *hr, const float *hi, uint32_t count) { gather_c(yr, yi, xr, xi, hr, hi, count); }
#endif
