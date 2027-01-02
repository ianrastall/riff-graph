// The user's own recordings: finding the beat in one, and fitting a cut of it to the song.
//
// Fitting changes the length without changing the pitch. First the sound is taken apart into what is held
// (level lines in its spectrum) and what is struck (upright ones), as Fitzgerald showed in 2010; then, after
// Driedger and Mueller, each is changed in the way that suits it. Together they are the recording again.
//   Held: a phase vocoder. Every note keeps its own phase from frame to frame, so chords stay smooth.
//   Struck: copied in pieces. Each attack is copied whole, once, and lands exactly where it belongs; between
//   attacks, where a piece has to be repeated or left out, the next is taken from where the wave is most alike.
// What is done depends only on the sound in and just around the cut, so a song file need not hold more than that.
#include "rg_room.h"
#include "rg_sound.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "rg_dsp.h"
#include "rg_spectra.h"
#include "rg_threads.h"

#define PI 3.14159265358979323846
#define EDGE 0.25      // seconds of the recording around the cut that are looked at
#define LOUDNESS -21.0 // LUFS, as the built-in riffs
#define LOUDEST 0.9f   // but never with a peak above this

static double least(double a, double b) { return a < b ? a : b; }
static double most(double a, double b) { return a > b ? a : b; }

uint32_t rg_own_length(int32_t bars, int32_t beats, uint32_t rate) { return (uint32_t)bars * (uint32_t)beats * 4u * (uint32_t)lround(rate * 60.0 / RG_BPM / 4.0); }

int rg_cut_valid(const rg_cut *c, uint32_t frames, uint32_t rate) {
    if (rate < RG_LOWEST_RATE || rate > RG_HIGHEST_RATE || (c->bars != 2 && c->bars != 4) || (c->beats != 3 && c->beats != 4) || c->semitones < -12 || c->semitones > 12) return 0;
    const double tempo = c->length ? c->bars * c->beats * 60.0 * rate / c->length : 0.0;
    return c->start < frames && tempo > RG_SLOWEST - 0.01 && tempo < RG_FASTEST + 0.01;
}

// --- Attacks ---------------------------------------------------------------
enum { BANDS = 3 };

// How much louder each stretch of `hop` samples is than the ones before it, in three bands together;
// `low` (if wanted) is the lowest band alone. About 0 where nothing starts; 2 and more for an attack.
static int find_rises(const float *x, size_t n, size_t hop, double rate, float *rise, float *low) {
    const size_t count = n / hop;
    float *energy = calloc(count * BANDS + 1u, sizeof *energy);
    if (!energy) return 0;
    const float a = (float)(1.0 - exp(-2.0 * PI * 150.0 / rate)), b = (float)(1.0 - exp(-2.0 * PI * 2500.0 / rate));
    float l1 = 0.0f, l2 = 0.0f, m = 0.0f;
    double mean[BANDS] = {0};
    for (size_t t = 0; t < count; ++t) {
        float e[BANDS] = {0};
        for (size_t i = t * hop; i < (t + 1u) * hop; ++i) {
            l1 += a * (x[i] - l1);
            l2 += a * (l1 - l2);
            m += b * (x[i] - m);
            const float mid = m - l1, high = x[i] - m;
            e[0] += l2 * l2;
            e[1] += mid * mid;
            e[2] += high * high;
        }
        for (int k = 0; k < BANDS; ++k) {
            energy[t * BANDS + k] = e[k];
            mean[k] += e[k] / (double)count;
        }
    }
    const double all = mean[0] + mean[1] + mean[2];
    const size_t back = (size_t)most(1.0, 0.015 * rate / (double)hop); // compared with the last 15 ms
    for (size_t t = 0; t < count; ++t) {
        float sum = 0.0f;
        for (int k = 0; k < BANDS; ++k) {
            const float floor_ = (float)(0.02 * mean[k] + 0.0005 * all + 1e-9);
            float before = 0.0f;
            for (size_t j = 1; j <= back; ++j) before = fmaxf(before, t >= j ? energy[(t - j) * BANDS + k] : 0.0f);
            const float r = log2f((energy[t * BANDS + k] + floor_) / (before + floor_));
            if (r > 0.0f) sum += r;
            if (k == 0 && low) low[t] = r > 0.0f ? r : 0.0f;
        }
        rise[t] = sum;
    }
    free(energy);
    return 1;
}

// The very sample near `at` where the sound rises most steeply.
static size_t attack_near(const float *x, size_t n, size_t at, double rate) {
    const size_t ms = (size_t)(rate / 1000.0), from = at > 12u * ms ? at - 12u * ms : 0u, to = at + 12u * ms < n ? at + 12u * ms : n;
    double best = -1.0, e[4] = {0};
    size_t found = at;
    for (size_t i = from; i + ms <= to; i += ms) {
        double now = 0.0;
        for (size_t j = i; j < i + ms; ++j) now += (double)x[j] * x[j];
        const double before = most(most(e[0], e[1]), most(e[2], e[3]));
        const double r = (now - before) / (before + 1e-7 * (double)ms + 0.02 * now);
        if (i >= from + 4u * ms && r * sqrt(now) > best) { best = r * sqrt(now); found = i; }
        e[0] = e[1]; e[1] = e[2]; e[2] = e[3]; e[3] = now;
    }
    return found;
}

// --- Listening -------------------------------------------------------------
// How well beats `beat` apart and starting at `phase` (both in hops) fall on the rises. Eighths count a little.
static double on_beat(const float *rise, size_t n, double phase, double beat) {
    double sum = 0.0;
    int beats = 0;
    for (double t = phase; t + 1.5 < (double)n; t += beat, ++beats) {
        for (int half = 0; half < 2; ++half) {
            const double at = t + half * beat * 0.5;
            const size_t i = (size_t)(at + 0.5);
            if (i + 1u >= n) break;
            const double near_ = most(0.6 * (i ? rise[i - 1u] : 0.0f), most(rise[i], 0.6 * rise[i + 1u]));
            sum += half ? 0.35 * near_ : near_;
        }
    }
    return beats ? sum / beats : 0.0;
}

static double best_phase(const float *rise, size_t n, double beat, double *phase) {
    double best = -1.0;
    for (double p = 0.0; p < beat; p += 1.0) {
        const double s = on_beat(rise, n, p, beat);
        if (s > best) { best = s; *phase = p; }
    }
    return best;
}

static double at_lag(const double *like, size_t lags, double lag) {
    const size_t i = (size_t)lag;
    return i + 1u < lags ? like[i] + (lag - (double)i) * (like[i + 1u] - like[i]) : 0.0;
}

void rg_listen(const int16_t *lr, uint32_t frames, uint32_t rate, double said, int padded, int32_t beats, rg_heard *out) {
    if (!(said >= RG_SLOWEST && said <= RG_FASTEST)) said = 0.0;
    memset(out, 0, sizeof *out);
    out->copies = 1;
    out->cut = (rg_cut){.start = 0, .bars = frames > rg_own_length(3, beats, rate) ? 4 : 2, .beats = beats};
    out->cut.length = rg_own_length(out->cut.bars, beats, rate);
    const size_t hop = rate / 200u, count = frames / hop;
    float *x = malloc(((size_t)frames + 1u) * sizeof *x), *rise = calloc(count + 1u, sizeof *rise), *low = calloc(count + 1u, sizeof *low);
    double *like = NULL;
    if (!x || !rise || !low || count < 20u) goto done;
    for (size_t i = 0; i < frames; ++i) x[i] = ((float)lr[i * 2u] + (float)lr[i * 2u + 1u]) * (0.5f / 32768.0f);

    // Where there is anything at all.
    size_t first = 0, last = frames;
    while (first < frames && fabsf(x[first]) < 0.004f) ++first;
    while (last > first && fabsf(x[last - 1u]) < 0.004f) --last;
    if (first == last) goto done;
    const size_t early = rate / 500u; // start 2 ms before the first sound
    // A first note that is a little late is no silence, unless that is how the file was made.
    const size_t begin = first < (padded ? early : rate * 15u / 1000u) ? 0u : first - early;
    if (padded && frames - last < rate * 60u / 1000u) frames = (uint32_t)last; // not heard, and not part of a loop
    out->cut.start = (uint32_t)begin;
    if (!find_rises(x, frames, hop, rate, rise, low)) goto done;

    // In something long, skip a quiet beginning, and listen to the next half a minute.
    size_t from = first / hop, n = count - from;
    const double hz = (double)rate / (double)hop;
    if (count > 45.0 * hz) {
        const size_t second = (size_t)hz;
        double all = 0.0, now = 0.0;
        for (size_t i = first; i < last; ++i) all += (double)x[i] * x[i];
        all /= (double)(last - first);
        for (size_t t = from; t + 8u * second < count; t += second) {
            now = 0.0;
            for (size_t i = t * hop; i < (t + 4u * second) * hop; ++i) now += (double)x[i] * x[i];
            if (now / (double)(4u * second * hop) > 0.5 * all) { from = t; break; }
        }
        n = count - from < (size_t)(30.0 * hz) ? count - from : (size_t)(30.0 * hz);
    }
    const float *r = rise + from;

    // How alike the rises are to themselves some time later: high at one beat, two, three, four.
    const double fast = hz * 60.0 / 153.0, slow = hz * 60.0 / 76.0;
    const size_t lags = (size_t)(slow * 4.0) + 3u;
    like = calloc(lags, sizeof *like);
    if (!like) goto done;
    double mean = 0.0, power = 0.0;
    int attacks = 0;
    for (size_t t = 0; t < n; ++t) {
        mean += r[t] / (double)n;
        attacks += r[t] > 1.5f && (!t || r[t] >= r[t - 1u]) && (t + 1u == n || r[t] > r[t + 1u]);
    }
    for (size_t t = 0; t < n; ++t) power += (r[t] - mean) * (r[t] - mean) / (double)n;
    if (said <= 0.0 && (attacks < 4 || power <= 0.0)) goto done;
    for (size_t lag = 1; lag < lags && lag + 20u < n; ++lag) {
        double sum = 0.0;
        for (size_t t = 0; t + lag < n; ++t) sum += (r[t] - mean) * ((r[t + lag] - mean) + 0.5 * (t + lag + 1u < n ? r[t + lag + 1u] - mean : 0.0) + 0.5 * (r[t + lag - 1u] - mean));
        like[lag] = sum / (double)(n - lag) / (power + 1e-9);
    }
    double beat = 0.0, best = -1.0, phase = 0.0;
    for (double b = said > 0.0 ? hz * 60.0 / said : fast; b < slow || said > 0.0; b *= 1.002) {
        double s = 0.0, p;
        for (int k = 1; k <= 4; ++k) s += at_lag(like, lags, b * k) * (beats == 3 ? (k == 3 ? 1.5 : k == 1 ? 1.0 : 0.5) : k == 3 ? 0.5 : 1.0);
        s = most(s, 0.05) * best_phase(r, n, b, &p) * exp(-0.5 * pow(log2(hz * 60.0 / b / RG_BPM) / 0.7, 2.0));
        if (s > best) { best = s; beat = b; }
        if (said > 0.0) break;
    }
    // A short file is often a loop: a whole number of bars, to the sample. That is more exact than any listening.
    const double whole = (double)(last > frames - frames / 50u ? frames - begin : last - begin) / (double)hop;
    const int bars = (int)lround(whole / beat / beats);
    const int loop_bars = bars >= 1 && bars <= 16 && fabs(whole / (bars * (double)beats) / beat - 1.0) < 0.012 ? bars : 0;
    if (loop_bars) {
        beat = whole / (bars * (double)beats);
    } else if (said <= 0.0) {
        double top = 0.0;
        for (double b = beat * 0.99; b < beat * 1.01; b *= 1.0002) {
            const double s = best_phase(r, n, b, &phase);
            if (s > top) { top = s; best = b; }
        }
        beat = best;
    }
    const double top = best_phase(r, n, beat, &phase);
    if (said <= 0.0 && (top < 2.5 * mean || at_lag(like, lags, beat) + at_lag(like, lags, beat * 2.0) + at_lag(like, lags, beat * 4.0) < 0.15)) goto done; // no beat to speak of

    out->steady = 1;
    double tempo = hz * 60.0 / beat;
    double start;
    if (loop_bars) {
        start = (double)begin;
        out->copies = loop_bars == 1 ? 2 : 1;
        out->cut.bars = loop_bars >= 4 ? 4 : 2;
    } else {
        // The first beat of a bar: where the low sounds start. What seemed the beat may also be the off-beat.
        double strongest = -1.0;
        int which = 0;
        for (int k = 0; k < 2 * beats; ++k) {
            double s = 0.0;
            int count_ = 0;
            for (double t = phase + k * 0.5 * beat; t + 2.0 < (double)n; t += beat * beats, ++count_) {
                const size_t i = from + (size_t)(t + 0.5), j = i ? i - 1u : 0u;
                s += fmaxf(low[i], fmaxf(low[j], low[i + 1u])) + 0.4f * fmaxf(rise[i], fmaxf(rise[j], rise[i + 1u]));
            }
            s = count_ ? s / count_ * (k & 1 ? 0.9 : 1.0) : 0.0;
            if (s > strongest) { strongest = s; which = k; }
        }
        double t = (double)from + phase + which * 0.5 * beat;
        // The attacks themselves say it more exactly than steps of 5 ms.
        double off = 0.0;
        int heard = 0;
        for (double b = t; b < (double)(from + n); b += beat) {
            const size_t i = (size_t)(b + 0.5);
            if (i + 1u >= count || fmaxf(rise[i], fmaxf(i ? rise[i - 1u] : 0.0f, rise[i + 1u])) < 2.0f) continue;
            const double d = (double)attack_near(x, frames, (size_t)(b * (double)hop), rate) - b * (double)hop;
            if (fabs(d) < 0.012 * rate) { off += d; ++heard; }
        }
        start = most(0.0, t * (double)hop + (heard ? off / heard : 0.0) - (double)early);
        out->cut.bars = ((double)last - start) / (double)hop > beat * (4.0 * beats - 1.0) ? 4 : 2;
    }
    out->cut.start = (uint32_t)start;
    out->cut.length = (uint32_t)lround(out->cut.bars * beats * 60.0 * rate / tempo);
    if (!rg_cut_valid(&out->cut, frames, rate)) { // cannot be, but must not
        out->steady = 0;
        out->copies = 1;
        out->cut.length = rg_own_length(out->cut.bars, beats, rate);
    }
done:
    free(x); free(rise); free(low); free(like);
}

// --- Spectra ---------------------------------------------------------------
static void lay(rg_spectra *f, float *l, float *r, int64_t n, int64_t at) { // adds the frame back in; four overlap
    rg_transform(f, 1);
    const float k = 1.0f / (1.5f * (float)f->size);
    for (int64_t i = 0; i < (int64_t)f->size; ++i)
        if (at + i >= 0 && at + i < n) {
            l[at + i] += f->re[i] * f->window[i] * k;
            r[at + i] += f->im[i] * f->window[i] * k;
        }
}

// --- Held and struck -------------------------------------------------------
typedef struct region {
    float *l, *r, *m; // both sides, and their middle; silence where the recording has nothing. Only what is struck,
    float *hl, *hr;   // once this has been taken out: what is held
    double *power;    // of the middle, up to each sample
    size_t n, start;  // start: of the cut, within the region
    size_t *attacks;  // within the region
    size_t attack_count;
    uint32_t length;  // of the cut
    double rate;
} region;

static void region_free(region *g) {
    free(g->l); free(g->r); free(g->m); free(g->hl); free(g->hr); free(g->power); free(g->attacks);
}

// The middle one of the last `size` values, kept in order as they come and go.
typedef struct middle { float in_order[64]; int count; } middle;

static void come(middle *m, float v) {
    int i = m->count++;
    for (; i > 0 && m->in_order[i - 1] > v; --i) m->in_order[i] = m->in_order[i - 1];
    m->in_order[i] = v;
}

static void go(middle *m, float v) {
    int i = 0;
    while (i < m->count - 1 && m->in_order[i] != v) ++i;
    for (--m->count; i < m->count; ++i) m->in_order[i] = m->in_order[i + 1];
}

enum { TIMES = 9, WIDEST = 63, THREADS = 8 };

typedef struct apart {
    region *g;
    size_t bins, hop, count;
    int pitches;
    float *level;  // of each bin in each frame
    uint8_t *held; // 1 or 0, likewise
    volatile long next, next_row, failed;
} apart;

static int64_t frame_at(const apart *a, size_t t, size_t size) { return (int64_t)(t * a->hop) - (int64_t)size + (int64_t)a->hop; }

static void find_levels(void *job) {
    apart *a = job;
    rg_spectra f;
    if (!rg_spectra_make(&f, rg_spectra_size(a->g->rate))) { a->failed = 1; return; }
    for (size_t t; (t = (size_t)rg_next(&a->next)) < a->count;) {
        rg_look(&f, a->g->l, a->g->r, (int64_t)a->g->n, frame_at(a, t, f.size));
        for (size_t k = 0; k < a->bins; ++k) {
            const size_t o = (f.size - k) & (f.size - 1u);
            a->level[t * a->bins + k] = f.re[k] * f.re[k] + f.im[k] * f.im[k] + f.re[o] * f.re[o] + f.im[o] * f.im[o];
        }
    }
    rg_spectra_free(&f);
}

static void find_held(void *job) {
    apart *a = job;
    const size_t wing = (size_t)a->pitches / 2u;
    for (size_t t; (t = (size_t)rg_next(&a->next_row)) < a->count;) {
        const float *row = a->level + t * a->bins;
        middle m = {.count = 0};
        for (size_t k = 0; k < wing; ++k) come(&m, row[k]);
        for (size_t k = 0; k < a->bins; ++k) {
            if (k + wing < a->bins) come(&m, row[k + wing]);
            if (k > wing) go(&m, row[k - wing - 1u]);
            middle along = {.count = 0};
            for (int d = -(TIMES / 2); d <= TIMES / 2; ++d) {
                const int64_t at = (int64_t)t + d;
                come(&along, at >= 0 && at < (int64_t)a->count ? a->level[(size_t)at * a->bins + k] : 0.0f);
            }
            a->held[t * a->bins + k] = along.in_order[TIMES / 2] > m.in_order[m.count / 2];
        }
    }
}

static int take_apart(region *g) {
    rg_spectra f;
    if (!rg_spectra_make(&f, rg_spectra_size(g->rate))) return 0;
    apart a = {.g = g, .bins = f.size / 2u + 1u, .hop = f.size / 4u};
    a.count = (g->n + f.size) / a.hop + 1u;
    a.pitches = (int)(500.0 * (double)f.size / g->rate) | 1;
    if (a.pitches > WIDEST) a.pitches = WIDEST;
    a.level = malloc(a.count * a.bins * sizeof *a.level);
    a.held = malloc(a.count * a.bins);
    g->hl = calloc(g->n, sizeof(float));
    g->hr = calloc(g->n, sizeof(float));
    int ok = a.level && a.held && g->hl && g->hr;
    if (ok) rg_in_parallel(find_levels, &a, THREADS);
    ok = ok && !a.failed;
    if (ok) {
        rg_in_parallel(find_held, &a, THREADS);
        for (size_t t = 0; t < a.count; ++t) {
            rg_look(&f, g->l, g->r, (int64_t)g->n, frame_at(&a, t, f.size));
            for (size_t k = 0; k < a.bins; ++k) {
                const size_t o = (f.size - k) & (f.size - 1u);
                if (!a.held[t * a.bins + k]) f.re[k] = f.im[k] = f.re[o] = f.im[o] = 0.0f;
            }
            lay(&f, g->hl, g->hr, (int64_t)g->n, frame_at(&a, t, f.size));
        }
        for (size_t i = 0; i < g->n; ++i) {
            g->l[i] -= g->hl[i];
            g->r[i] -= g->hr[i];
        }
    }
    free(a.level); free(a.held);
    rg_spectra_free(&f);
    return ok;
}

static int region_make(region *g, const int16_t *lr, uint32_t frames, uint32_t rate, const rg_cut *cut, int apart_too) {
    const size_t edge = (size_t)(EDGE * rate);
    *g = (region){.n = cut->length + edge * 2u, .start = edge, .length = cut->length, .rate = rate};
    g->l = calloc(g->n, sizeof(float));
    g->r = calloc(g->n, sizeof(float));
    g->m = calloc(g->n, sizeof(float));
    g->power = malloc((g->n + 1u) * sizeof(double));
    const size_t hop = rate / 400u, count = g->n / hop;
    float *rise = calloc(count + 1u, sizeof *rise);
    g->attacks = malloc((count + 1u) * sizeof *g->attacks);
    if (!g->l || !g->r || !g->m || !g->power || !rise || !g->attacks) { free(rise); return 0; }
    const size_t fade = rate / 300u; // a recording that stops in the middle of a sound
    for (size_t i = 0; i < g->n; ++i) {
        const int64_t at = (int64_t)cut->start + (int64_t)i - (int64_t)edge;
        if (at < 0 || at >= frames) continue;
        const float k = (float)least(1.0, (double)(frames - at) / (double)fade) / 32768.0f;
        g->l[i] = (float)lr[at * 2] * k;
        g->r[i] = (float)lr[at * 2 + 1] * k;
    }
    if (!apart_too) { free(rise); return 1; } // nothing will be stretched
    const int ok = take_apart(g);
    g->power[0] = 0.0;
    for (size_t i = 0; i < g->n; ++i) {
        g->m[i] = 0.5f * (g->l[i] + g->r[i]);
        g->power[i + 1u] = g->power[i] + (double)g->m[i] * g->m[i];
    }
    if (!ok || !find_rises(g->m, g->n, hop, rate, rise, NULL)) { free(rise); return 0; }
    const size_t apart = (size_t)(0.06 * 400.0);
    for (size_t t = 1; t + 1u < count; ++t) {
        if (rise[t] < 2.0f) continue;
        int highest = 1;
        for (size_t j = t > apart / 2u ? t - apart / 2u : 0u; j < count && j <= t + apart / 2u; ++j) highest &= rise[j] < rise[t] || (rise[j] == rise[t] && j >= t);
        if (!highest) continue;
        const size_t at = attack_near(g->m, g->n, t * hop, rate);
        if (!g->attack_count || at > g->attacks[g->attack_count - 1u] + (size_t)(0.04 * rate)) g->attacks[g->attack_count++] = at;
    }
    free(rise);
    return 1;
}

// --- Changing the length: what is held -------------------------------------
// Fills `left` and `right`, laid out as stretch_struck() does. At the beginning and the end of the cut the
// wave is that of the recording itself, so that a loop still joins.
static int stretch_held(const region *g, int64_t want, int64_t pad, float *left, float *right) {
    rg_spectra f;
    const int64_t all = want + 2 * pad, n = (int64_t)g->n, start = (int64_t)g->start, stop = start + (int64_t)g->length;
    if (!rg_spectra_make(&f, rg_spectra_size(g->rate))) return 0;
    const int64_t size = (int64_t)f.size, hop = size / 4;
    const size_t bins = f.size / 2u + 1u;
    float *space = calloc(bins * 9u, sizeof(float)), *l = calloc((size_t)all, sizeof(float)), *r = calloc((size_t)all, sizeof(float));
    const int ok = space && l && r;
    if (ok) {
        // Spectra are kept as the sum over both sides needs them: bins k and size - k of the joint transform.
        float *last[4], *turn[2] = {space + 4u * bins, space + 5u * bins}, *next[2] = {space + 6u * bins, space + 7u * bins}, *level = space + 8u * bins;
        for (int i = 0; i < 4; ++i) last[i] = space + (size_t)i * bins;
        const double ratio = (double)want / g->length;
        int first = 1;
        for (int64_t t = -size - pad; t < want + size; t += hop) { // the middle of the frame, in what comes out
            const int64_t at = t <= 0 ? start + t : start + llround((double)t / ratio);
            const int same = first || t <= 0;
            if (!same) {
                rg_look(&f, g->hl, g->hr, n, at - hop - size / 2);
                for (size_t k = 0; k < bins; ++k) { // how far each note's phase has come, and what it was
                    const size_t o = (f.size - k) & (f.size - 1u);
                    const float a = last[0][k] * f.re[k] + last[1][k] * f.im[k] + last[2][k] * f.re[o] + last[3][k] * f.im[o];
                    const float b = last[1][k] * f.re[k] - last[0][k] * f.im[k] - last[3][k] * f.re[o] + last[2][k] * f.im[o];
                    const float c = a * turn[0][k] - b * turn[1][k], d = a * turn[1][k] + b * turn[0][k], size_ = sqrtf(c * c + d * d);
                    next[0][k] = size_ > 1e-20f ? c / size_ : 1.0f;
                    next[1][k] = size_ > 1e-20f ? d / size_ : 0.0f;
                }
            }
            rg_look(&f, g->hl, g->hr, n, at - size / 2);
            for (size_t k = 0; k < bins; ++k) {
                const size_t o = (f.size - k) & (f.size - 1u);
                last[0][k] = f.re[k]; last[1][k] = f.im[k]; last[2][k] = f.re[o]; last[3][k] = f.im[o];
                level[k] = f.re[k] * f.re[k] + f.im[k] * f.im[k] + f.re[o] * f.re[o] + f.im[o] * f.im[o];
                if (same) { turn[0][k] = 1.0f; turn[1][k] = 0.0f; }
            }
            if (!same) {
                // All that belongs to one peak turns with it, which keeps its shape.
                size_t from = 0, peak = bins;
                for (size_t k = 0; k <= bins; ++k) {
                    const int is = k < bins && (k < 1u || level[k] > level[k - 1u]) && (k < 2u || level[k] > level[k - 2u]) &&
                                   (k + 1u >= bins || level[k] >= level[k + 1u]) && (k + 2u >= bins || level[k] >= level[k + 2u]);
                    if (!is && k < bins) continue;
                    size_t to = bins;
                    if (k < bins && peak < bins) { // the quietest place between the two
                        to = peak + 1u;
                        for (size_t j = to; j <= k; ++j) if (level[j] < level[to]) to = j;
                    } else if (k < bins) {
                        peak = k;
                        continue;
                    }
                    for (size_t j = from; j < to; ++j) {
                        turn[0][j] = peak < bins ? next[0][peak] : 1.0f;
                        turn[1][j] = peak < bins ? next[1][peak] : 0.0f;
                    }
                    from = to;
                    peak = k;
                }
                for (size_t k = 0; k < bins; ++k) {
                    const size_t o = (f.size - k) & (f.size - 1u);
                    const float c = turn[0][k], d = k && o != k ? turn[1][k] : 0.0f, a = f.re[k], b = f.im[k], a2 = f.re[o], b2 = f.im[o];
                    f.re[k] = a * c - b * d; f.im[k] = a * d + b * c;
                    if (o != k) { f.re[o] = a2 * c + b2 * d; f.im[o] = b2 * c - a2 * d; }
                }
            }
            lay(&f, l, r, all, pad + t - size / 2);
            first = 0;
        }
        const int64_t blend = (int64_t)least(0.06 * g->rate, 0.25 * (double)want), from = pad + want - blend;
        for (int64_t i = 0; i < all; ++i) {
            const int64_t at = stop + i - pad - want;
            const float w = i < from ? 0.0f : (i >= pad + want ? 1.0f : 0.5f - 0.5f * cosf((float)PI * (float)(i - from) / (float)blend));
            const int there = at >= 0 && at < n;
            left[i] = l[i] * (1.0f - w) + (there ? g->hl[at] : 0.0f) * w;
            right[i] = r[i] * (1.0f - w) + (there ? g->hr[at] : 0.0f) * w;
        }
    }
    free(space); free(l); free(r);
    rg_spectra_free(&f);
    return ok;
}

// --- Changing the length: what is struck -----------------------------------
// The copy as it grows: where it is, where in the recording it reads, and what it is blending out of.
typedef struct copy {
    const region *g;
    float *left, *right;
    int64_t t, at, old, blend, blended;
} copy;

static void go_on(copy *c, int64_t frames) {
    const region *g = c->g;
    const int64_t n = (int64_t)g->n;
    for (int64_t i = 0; i < frames; ++i, ++c->t, ++c->at) {
        const int here = c->at >= 0 && c->at < n;
        float a = here ? g->l[c->at] : 0.0f, b = here ? g->r[c->at] : 0.0f;
        if (c->blended < c->blend) {
            const float w = 0.5f - 0.5f * cosf((float)PI * ((float)c->blended + 0.5f) / (float)c->blend);
            const int there = c->old >= 0 && c->old < n;
            a = a * w + (there ? g->l[c->old] : 0.0f) * (1.0f - w);
            b = b * w + (there ? g->r[c->old] : 0.0f) * (1.0f - w);
            ++c->old;
            ++c->blended;
        }
        c->left[c->t] = a;
        c->right[c->t] = b;
    }
}

static void jump(copy *c, int64_t to, int64_t blend) {
    if (to == c->at) return;
    c->old = c->at;
    c->at = to;
    c->blend = blend;
    c->blended = 0;
}

// From here to `end` in the copy, while the recording goes on to `to`, where an attack waits that must not be heard yet.
static void steady(copy *c, int64_t end, int64_t to, int64_t lowest) {
    const region *g = c->g;
    const int64_t piece = (int64_t)(0.022 * g->rate), reach = (int64_t)(0.013 * g->rate), slack = (int64_t)(0.008 * g->rate);
    const int64_t alike = (int64_t)(0.030 * g->rate) & ~(int64_t)31, t0 = c->t, from = c->at;
    while (c->t < end) {
        const int64_t run = end - c->t < piece ? end - c->t : piece;
        const int64_t ideal = from + (int64_t)((double)(to - from) * (double)(c->t - t0) / (double)(end - t0));
        // Too little left before the attack: go back while the piece being left still has room to fade out in.
        const int64_t left = end - c->t, room = to - c->at, soon = left < 2 * piece ? left : 2 * piece;
        if (llabs(ideal - c->at) > slack || room < soon) {
            int64_t low = ideal - reach, high = ideal + reach;
            if (high > to - soon) high = to - soon;
            if (low > high - reach) low = high - reach;
            if (high > (int64_t)g->n - alike) high = (int64_t)g->n - alike;
            if (low < lowest) low = lowest;
            double best = -1e30;
            int64_t found = c->at;
            if (c->at + alike <= (int64_t)g->n)
                for (int64_t i = low; i <= high; ++i) {
                    const double same = rg_dot(g->m + c->at, g->m + i, (uint32_t)alike);
                    const double s = same / sqrt(g->power[i + alike] - g->power[i] + 1e-9);
                    if (s > best) { best = s; found = i; }
                }
            jump(c, found, run);
        }
        go_on(c, run);
    }
}

// Fills left and right so that the cut takes `want` frames from `pad` on, with what is around it on both sides.
static void stretch_struck(const region *g, int64_t want, int64_t pad, float *left, float *right) {
    const int64_t start = (int64_t)g->start, stop = start + (int64_t)g->length;
    const int64_t before = (int64_t)(0.006 * g->rate), quick = (int64_t)(0.004 * g->rate), whole = (int64_t)(0.05 * g->rate);
    const double ratio = (double)want / g->length;
    copy c = {.g = g, .left = left, .right = right, .at = start - pad};
    go_on(&c, pad);
    if (g->hl) {
        size_t k = 0;
        while (k < g->attack_count && (int64_t)g->attacks[k] < start + before * 2) ++k;
        // The beginning is held on to like an attack, whether it is one or not.
        for (int64_t attack = start;;) {
            const int more = k < g->attack_count && (int64_t)g->attacks[k] < stop - before;
            const int64_t to = more ? (int64_t)g->attacks[k] - before : stop;
            const int64_t end = pad + (more ? llround((double)(to + before - start) * ratio) - before : want);
            int64_t hold = (int64_t)least((double)whole, 0.6 * least((double)(to - attack), (double)(end - c.t)));
            hold += attack - c.at; // it began a little before the attack
            if (hold > end - c.t) hold = end - c.t;
            if (hold > 0) go_on(&c, hold);
            steady(&c, end, to, attack + (c.at - attack) / 3);
            if (!more) break;
            jump(&c, to, quick);
            attack = to + before;
            ++k;
        }
        jump(&c, stop, quick);
    } else {
        go_on(&c, want); // at its own speed
    }
    go_on(&c, pad);
}

// --- Changing the speed ----------------------------------------------------
// Reads `in` from `from` on, `speed` samples for each one out, through a windowed sinc: for the pitch, and for
// recordings made at another rate. Above speed 1 it takes away what the result could not hold.
enum { PHASES = 512, TAPS_MOST = 512 };

static double bessel(double x) {
    double sum = 1.0, term = 1.0;
    for (int k = 1; k < 40; ++k) { term *= (x / (2.0 * k)) * (x / (2.0 * k)); sum += term; }
    return sum;
}

static int resample(float *const in[2], size_t from, double speed, float *lr, size_t frames) {
    const double wide = most(1.0, speed), cut = 0.96 / wide;
    const uint32_t taps = (uint32_t)least(TAPS_MOST, ceil(64.0 * wide / 8.0) * 8.0);
    float *table = malloc((size_t)(PHASES + 1) * taps * sizeof *table);
    if (!table) return 0;
    for (int p = 0; p <= PHASES; ++p) {
        double sum = 0.0;
        for (uint32_t i = 0; i < taps; ++i) {
            const double x = (double)i - (double)taps / 2.0 + 1.0 - (double)p / PHASES, y = x / (taps / 2.0);
            const double v = fabs(y) < 1.0 ? (fabs(x) < 1e-9 ? cut : sin(PI * cut * x) / (PI * x)) * bessel(9.0 * sqrt(1.0 - y * y)) : 0.0;
            table[(size_t)p * taps + i] = (float)v;
            sum += v;
        }
        for (uint32_t i = 0; i < taps; ++i) table[(size_t)p * taps + i] /= (float)sum;
    }
    for (size_t i = 0; i < frames; ++i) {
        const double at = (double)from + (double)i * speed;
        const size_t whole = (size_t)at;
        const double phase = (at - (double)whole) * PHASES;
        const int p = (int)phase;
        const float f = (float)(phase - p);
        for (int ch = 0; ch < 2; ++ch) {
            const float *x = in[ch] + whole - taps / 2u + 1u;
            const float a = rg_dot(x, table + (size_t)p * taps, taps), b = rg_dot(x, table + (size_t)(p + 1) * taps, taps);
            lr[i * 2u + (size_t)ch] = a + f * (b - a);
        }
    }
    free(table);
    return 1;
}

float *rg_change_rate(const float *lr, uint32_t frames, uint32_t rate, uint32_t new_rate, uint32_t *new_frames) {
    const size_t pad = TAPS_MOST / 2 + 8, all = (size_t)frames + 2u * pad;
    *new_frames = (uint32_t)((uint64_t)frames * new_rate / rate);
    float *side[2] = {calloc(all, sizeof(float)), calloc(all, sizeof(float))}, *out = malloc(((size_t)*new_frames + 1u) * 2u * sizeof *out);
    int ok = side[0] && side[1] && out;
    if (ok) {
        for (size_t i = 0; i < frames; ++i) { side[0][pad + i] = lr[i * 2u]; side[1][pad + i] = lr[i * 2u + 1u]; }
        ok = resample(side, pad, (double)rate / new_rate, out, *new_frames);
    }
    free(side[0]); free(side[1]);
    if (ok) return out;
    free(out);
    return NULL;
}

void rg_samples_free(float *lr) { free(lr); }

// --- How loud --------------------------------------------------------------
// As broadcasters measure it (ITU-R BS.1770), in LUFS.
static double loudness(const float *lr, size_t frames, double rate) {
    double c[2][5];
    {
        const double k = tan(PI * 1681.974450955533 / rate), q = 0.7071752369554196, vh = pow(10.0, 3.999843853973347 / 20.0), vb = pow(vh, 0.4996667741545416), a0 = 1.0 + k / q + k * k;
        c[0][0] = (vh + vb * k / q + k * k) / a0; c[0][1] = 2.0 * (k * k - vh) / a0; c[0][2] = (vh - vb * k / q + k * k) / a0;
        c[0][3] = 2.0 * (k * k - 1.0) / a0; c[0][4] = (1.0 - k / q + k * k) / a0;
    }
    {
        const double k = tan(PI * 38.13547087602444 / rate), q = 0.5003270373238773, a0 = 1.0 + k / q + k * k;
        c[1][0] = 1.0; c[1][1] = -2.0; c[1][2] = 1.0;
        c[1][3] = 2.0 * (k * k - 1.0) / a0; c[1][4] = (1.0 - k / q + k * k) / a0;
    }
    const size_t step = (size_t)(rate / 10.0), steps = frames / step;
    double *part = calloc(steps + 1u, sizeof *part), z[2][2][2] = {0};
    if (!part || steps < 4u) { free(part); return -200.0; }
    for (size_t i = 0; i < steps * step; ++i)
        for (int ch = 0; ch < 2; ++ch) {
            double v = lr[i * 2u + (size_t)ch];
            for (int s = 0; s < 2; ++s) {
                const double y = c[s][0] * v + z[ch][s][0];
                z[ch][s][0] = c[s][1] * v - c[s][3] * y + z[ch][s][1];
                z[ch][s][1] = c[s][2] * v - c[s][4] * y;
                v = y;
            }
            part[i / step] += v * v / (double)step;
        }
    double gate = pow(10.0, (-70.0 + 0.691) / 10.0), mean = 0.0;
    for (int pass = 0; pass < 2; ++pass) {
        double sum = 0.0;
        int count = 0;
        for (size_t i = 0; i + 4u <= steps; ++i) {
            const double p = (part[i] + part[i + 1u] + part[i + 2u] + part[i + 3u]) / 4.0;
            if (p > gate) { sum += p; ++count; }
        }
        mean = count ? sum / count : 0.0;
        gate = most(gate, mean * 0.1);
    }
    free(part);
    return mean > 0.0 ? -0.691 + 10.0 * log10(mean) : -200.0;
}

// --- All of it -------------------------------------------------------------
typedef struct fitting {
    region g, as_is; // as_is: not taken apart, for what keeps its speed
    const rg_cut *cut;
    double out_rate;
    rg_sound *to;
    int ok[3];
    volatile long next;
} fitting;

typedef struct halves { const region *g; int64_t want, pad; float *struck[2], *held[2]; volatile long next; int ok; } halves;

static void stretch_some(void *job) {
    halves *h = job;
    for (long n; (n = rg_next(&h->next)) < 2;) {
        if (n) stretch_struck(h->g, h->want, h->pad, h->struck[0], h->struck[1]);
        else if (h->g->hl) h->ok = stretch_held(h->g, h->want, h->pad, h->held[0], h->held[1]);
    }
}

static int fit_one(const fitting *f, uint32_t body, riff_data *d) {
    const region *g = f->as_is.n && d == &f->to->at[0] ? &f->as_is : &f->g;
    const uint32_t tail = (uint32_t)(f->out_rate * 0.003); // runs on under whatever comes next, so that loops join
    const int64_t want = llround(body * pow(2.0, f->cut->semitones / 12.0) * g->rate / f->out_rate);
    const double speed = (double)want / body;
    const int64_t pad = TAPS_MOST / 2 + 8 + (int64_t)(tail * speed);
    const size_t all = (size_t)(want + 2 * pad), samples = ((size_t)body + tail) * 2u;
    float *side[2] = {malloc(all * sizeof(float)), malloc(all * sizeof(float))}, *held[2] = {calloc(all, sizeof(float)), calloc(all, sizeof(float))}, *lr = malloc(samples * sizeof *lr);
    d->lr = malloc(samples * sizeof *d->lr);
    d->body = body;
    d->total = body + tail;
    int ok = side[0] && side[1] && held[0] && held[1] && lr && d->lr;
    if (ok) {
        halves h = {.g = g, .want = want, .pad = pad, .struck = {side[0], side[1]}, .held = {held[0], held[1]}, .ok = 1};
        rg_in_parallel(stretch_some, &h, 2);
        ok = h.ok;
        for (size_t i = 0; i < all; ++i) { side[0][i] += held[0][i]; side[1][i] += held[1][i]; }
        if (ok && want == body)
            for (size_t i = 0; i < samples; ++i) lr[i] = side[i & 1u][(size_t)pad + i / 2u];
        else if (ok)
            ok = resample(side, (size_t)pad, speed, lr, body + tail);
    }
    if (ok) {
        // Not a click at either end, and not a soft attack either.
        const uint32_t in = (uint32_t)(f->out_rate * 0.0005);
        for (uint32_t i = 0; i < in && f->cut->start; ++i) { lr[i * 2u] *= (float)i / (float)in; lr[i * 2u + 1u] *= (float)i / (float)in; }
        for (uint32_t i = 0; i < tail; ++i) {
            const float w = 0.5f + 0.5f * cosf((float)PI * ((float)i + 1.0f) / (float)tail);
            lr[(body + i) * 2u] *= w;
            lr[(body + i) * 2u + 1u] *= w;
        }
        float top = 1e-9f;
        for (size_t i = 0; i < samples; ++i) top = fmaxf(top, fabsf(lr[i]));
        const double lufs = loudness(lr, body, f->out_rate);
        const float gain = lufs > -100.0 ? (float)least(pow(10.0, (LOUDNESS - lufs) / 20.0), LOUDEST / top) : 1.0f;
        d->scale = top * gain / 32767.0f;
        d->room = rg_room_level(RG_OWN_PLACE);
        for (size_t i = 0; i < samples; ++i) d->lr[i] = (int16_t)lrintf(lr[i] * (32767.0f / top));
    }
    free(side[0]); free(side[1]); free(held[0]); free(held[1]); free(lr);
    return ok;
}

static void fit_some(void *job) {
    fitting *f = job;
    for (long n; (n = rg_next(&f->next)) < 3;) {
        const uint32_t body = (uint32_t)f->to->bars * rg_own_length(1, f->to->beats, (uint32_t)lround(f->out_rate));
        f->ok[n] = n == 1 ? f->to->bars != 2 || fit_one(f, body * 2u, &f->to->at[1]) : fit_one(f, n ? body / 2u : body, &f->to->at[n]);
    }
}

rg_sound *rg_fit(const int16_t *lr, uint32_t frames, uint32_t rate, const rg_cut *cut, double out_rate) {
    if (!lr || !rg_cut_valid(cut, frames, rate) || !(out_rate >= 8000.0 && out_rate <= 384000.0)) return NULL;
    rg_sound *s = calloc(1, sizeof *s);
    if (!s) return NULL;
    s->bars = cut->bars;
    s->beats = cut->beats;
    fitting f = {.cut = cut, .out_rate = out_rate, .to = s};
    const int own_speed = cut->semitones == 0 && cut->length == rg_own_length(cut->bars, cut->beats, rate);
    if (region_make(&f.g, lr, frames, rate, cut, 1) && (!own_speed || region_make(&f.as_is, lr, frames, rate, cut, 0))) rg_in_parallel(fit_some, &f, 3);
    region_free(&f.g);
    region_free(&f.as_is);
    if (f.ok[0] && f.ok[1] && f.ok[2]) return s;
    rg_sound_free(s);
    return NULL;
}

void rg_sound_free(rg_sound *s) {
    if (!s) return;
    for (int i = 0; i < 3; ++i) free(s->at[i].lr);
    free(s);
}

uint32_t rg_sound_frames(const rg_sound *s, uint32_t *body) {
    if (body) *body = s->at[0].body;
    return s->at[0].total;
}

void rg_sound_read(const rg_sound *s, uint32_t from, uint32_t frames, float *lr) {
    memset(lr, 0, (size_t)frames * 2u * sizeof *lr);
    rg_mix(lr, s->at[0].lr + (size_t)from * 2u, frames, s->at[0].scale, 0.0f);
}
