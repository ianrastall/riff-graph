// The starter riffs, all played on recordings of real instruments.
//
// Everything shares one tempo, one swing feel and one chord loop (Am F C G).
// No riff plays a B, the one note of the key that would sour against the F
// chord, so any riff works over any other at any bar.
#include "rg_riffs.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "rg_core.h"

#define TAU 6.283185307179586
#define SWING 0.14 // off-beat 16ths land this fraction of a step late

typedef struct canvas {
    float *lr;
    uint32_t body, total, step;
    double sr;
    uint32_t rng;
    double pan, pan_l, pan_r; // gains for the last pan position used
    const rg_kit *kit;
    int missing; // a recorded note was not in the kit
} canvas;

// --- Building blocks -------------------------------------------------------
static uint32_t step_at(const canvas *c, int step) {
    return (uint32_t)(((double)step + ((step & 1) ? SWING : 0.0)) * c->step);
}

static uint32_t frames_of(const canvas *c, double seconds) { return (uint32_t)(seconds * c->sr); }

static void put(canvas *c, uint32_t at, double v, double pan) {
    if (at >= c->total) return;
    if (pan != c->pan) {
        const double angle = (pan + 1.0) * TAU / 8.0;
        c->pan = pan;
        c->pan_l = cos(angle);
        c->pan_r = sin(angle);
    }
    c->lr[(size_t)at * 2u] += (float)(v * c->pan_l);
    c->lr[(size_t)at * 2u + 1u] += (float)(v * c->pan_r);
}

// Gate with soft edges: rises over `a`, holds to `dur`, falls over `r` (seconds).
static double gate(double t, double a, double dur, double r) {
    if (t < a) return 0.5 - 0.5 * cos(TAU * 0.5 * t / a);
    if (t < dur) return 1.0;
    if (t < dur + r) return 0.5 + 0.5 * cos(TAU * 0.5 * (t - dur) / r);
    return 0.0;
}

typedef struct note { int step; double steps; int midi; } note;

// --- Recorded instruments --------------------------------------------------
static double kit_sample(const rg_kit_note *n, int64_t i) {
    if (i < 0 || i >= (int64_t)n->frames) return 0.0;
    int16_t v;
    memcpy(&v, n->pcm + i * 2, sizeof v);
    return v / 32768.0;
}

// Plays one recording from frame `at` at `speed`, letting go after `dur` seconds.
static void play_note(canvas *c, uint32_t at, const rg_kit_note *n, double speed, double dur, double release,
                      double amp, double pan) {
    const uint32_t frames = frames_of(c, dur + release);
    const double ratio = speed * RG_KIT_RATE / c->sr;
    for (uint32_t i = 0; i < frames; ++i) {
        const double x = i * ratio;
        const int64_t k = (int64_t)x;
        if (k >= (int64_t)n->frames) break;
        const double f = x - (double)k; // 4-point Hermite interpolation
        const double a = kit_sample(n, k - 1), b = kit_sample(n, k), d = kit_sample(n, k + 1), e = kit_sample(n, k + 2);
        const double c1 = 0.5 * (d - a), c2 = a - 2.5 * b + 2.0 * d - 0.5 * e, c3 = 0.5 * (e - a) + 1.5 * (b - d);
        const double v = ((c3 * f + c2) * f + c1) * f + b;
        put(c, at + i, amp * n->gain * v * gate(i / c->sr, 0.0005, dur, release), pan);
    }
}

static void recorded(canvas *c, rg_kit_instrument who, int step, double late, double steps, int midi, double amp,
                     double release, double pan) {
    rg_kit_note n;
    if (!rg_kit_nearest(c->kit, who, midi, &n)) {
        c->missing = 1;
        return;
    }
    // The recording's measured pitch, not its name, decides the speed, so every note is in tune.
    play_note(c, step_at(c, step) + frames_of(c, late), &n, pow(2.0, (midi - n.midi) / 12.0),
              steps * c->step / c->sr, release, amp, pan);
}

// 0..1, the same sequence every time.
static double chance(canvas *c) {
    c->rng ^= c->rng << 13;
    c->rng ^= c->rng >> 17;
    c->rng ^= c->rng << 5;
    return c->rng / 4294967296.0;
}

// One drum hit, cut short after `steps`. No two are quite alike: up to 4 ms late, a touch louder or softer.
static void hit_for(canvas *c, rg_kit_drum which, int step, double steps, double amp, double pan) {
    rg_kit_note n;
    if (!rg_kit_drum_hit(c->kit, which, &n)) {
        c->missing = 1;
        return;
    }
    const uint32_t at = step_at(c, step) + frames_of(c, 0.004 * chance(c));
    play_note(c, at, &n, pow(2.0, n.midi / 12.0), steps * c->step / c->sr, 0.05, amp * (0.92 + 0.16 * chance(c)), pan);
}

static void hit(canvas *c, rg_kit_drum which, int step, double amp, double pan) {
    hit_for(c, which, step, 16.0, amp, pan); // longer than any recording: rings out naturally
}

// Picks one of the two takes of a sound.
static void either(canvas *c, rg_kit_drum first, int step, double amp, double pan) {
    hit(c, (rg_kit_drum)(first + (chance(c) < 0.5)), step, amp, pan);
}

// --- Effects ---------------------------------------------------------------
static int echo(canvas *c, double steps, double feedback, double mix) {
    const uint32_t d = (uint32_t)(steps * c->step);
    float *wet = calloc((size_t)c->total * 2u, sizeof(float));
    if (!wet) return 0;
    for (uint32_t i = d; i < c->total; ++i) { // ping-pong: each repeat swaps sides
        const size_t n = (size_t)i * 2u, p = (size_t)(i - d) * 2u;
        wet[n] = c->lr[p + 1u] + (float)feedback * wet[p + 1u];
        wet[n + 1u] = c->lr[p] + (float)feedback * wet[p];
    }
    for (size_t i = 0; i < (size_t)c->total * 2u; ++i) c->lr[i] += (float)mix * wet[i];
    free(wet);
    return 1;
}

static int reverb(canvas *c, double seconds, double mix) {
    // Four damped combs into two all-passes, with slightly different delays per side.
    static const double comb_s[2][4] = {{.0297, .0371, .0411, .0437}, {.0307, .0361, .0423, .0451}};
    static const double allpass_s[2] = {.0050, .0017};
    const size_t n = c->total;
    float *work = calloc(n * 4u, sizeof(float));
    if (!work) return 0;
    float *dry = work, *line = work + n, *wet[2] = {work + n * 2u, work + n * 3u};
    for (size_t i = 0; i < n; ++i) dry[i] = 0.5f * (c->lr[i * 2u] + c->lr[i * 2u + 1u]);

    for (int ch = 0; ch < 2; ++ch) {
        for (int k = 0; k < 4; ++k) {
            const size_t d = frames_of(c, comb_s[ch][k]);
            const float feedback = (float)pow(0.001, comb_s[ch][k] / seconds);
            float damp = 0.0f;
            for (size_t i = 0; i < n; ++i) {
                const float back = i >= d ? line[i - d] : 0.0f;
                damp += 0.55f * (back - damp);
                line[i] = dry[i] + feedback * damp;
                wet[ch][i] += 0.25f * back;
            }
        }
        for (int k = 0; k < 2; ++k) {
            const size_t d = frames_of(c, allpass_s[k]);
            for (size_t i = 0; i < n; ++i) {
                const float back = i >= d ? line[i - d] : 0.0f;
                line[i] = wet[ch][i] + 0.6f * back;
                wet[ch][i] = back - 0.6f * line[i];
            }
        }
        for (size_t i = 0; i < n; ++i) c->lr[i * 2u + (size_t)ch] += (float)mix * wet[ch][i];
    }
    free(work);
    return 1;
}

// --- The riffs -------------------------------------------------------------
static const int k_chords[4][4] = {
    {57, 60, 64, 67}, // Am7
    {53, 57, 60, 64}, // Fmaj7
    {55, 60, 64, 67}, // C/G
    {55, 57, 62, 67}, // G sus2
};

// The same chords on a guitar: low string to high, 0 = not played, one note per real string.
static const int k_strings[4][6] = {
    {0, 45, 52, 57, 60, 64}, {41, 48, 53, 57, 60, 64}, {0, 48, 52, 55, 60, 64}, {43, 0, 50, 57, 62, 67}};

static int write_riff(canvas *c, int32_t riff) {
    switch (riff) {
    case 1: { // Back Room Beat: a plain, friendly backbeat
        static const int kicks[] = {0, 7, 10, 16, 26};
        for (int i = 0; i < 5; ++i) hit(c, i == 1 ? HIT_SOFT_KICK : HIT_KICK, kicks[i], i == 1 ? 0.7 : 1.0, 0.0);
        for (int s = 4; s < 32; s += 8) either(c, HIT_SNARE, s, 0.62, 0.05);
        for (int s = 0; s < 30; s += 2) either(c, (s & 3) ? HIT_SOFT_HAT : HIT_HAT, s, (s & 3) ? 0.15 : 0.24, 0.3);
        hit_for(c, HIT_HALF_HAT, 30, 2.0, 0.24, 0.3);
        return reverb(c, 0.5, 0.10);
    }
    case 2: { // Dusty Kit: a loose break with ghost notes
        static const int kicks[] = {0, 6, 10, 16, 19, 26}, ghosts[] = {7, 9, 15, 23, 30, 31};
        for (int i = 0; i < 6; ++i) hit(c, i == 1 || i == 4 ? HIT_SOFT_KICK : HIT_KICK, kicks[i], i == 1 || i == 4 ? 0.75 : 1.0, 0.0);
        for (int s = 4; s < 32; s += 8) either(c, HIT_SNARE, s, 0.66, 0.05);
        for (int i = 0; i < 6; ++i) either(c, HIT_GHOST, ghosts[i], 0.15, 0.05);
        for (int s = 0; s < 32; s += 2) {
            if (s == 22) hit_for(c, HIT_OPEN_HAT, s, 2.0, 0.20, 0.3);
            else either(c, (s & 3) ? HIT_SOFT_HAT : HIT_HAT, s, (s & 3) ? 0.15 : 0.22, 0.3);
        }
        return reverb(c, 0.45, 0.12);
    }
    case 3: { // Ride Home: late-night ride cymbal and cross stick
        static const int ride[] = {0, 4, 7, 8, 12, 15, 16, 20, 23, 24, 28, 31}, kicks[] = {0, 10, 16, 23, 26};
        for (int i = 0; i < 12; ++i) either(c, HIT_RIDE, ride[i], (i % 3) == 2 ? 0.20 : 0.34, -0.35);
        hit(c, HIT_RIDE_BELL, 30, 0.16, -0.35);
        for (int s = 4; s < 32; s += 8) hit(c, HIT_PEDAL_HAT, s, 0.20, 0.35);
        for (int i = 0; i < 5; ++i) hit(c, HIT_SOFT_KICK, kicks[i], (kicks[i] & 15) ? 0.6 : 0.9, 0.0);
        hit(c, HIT_CROSS_STICK, 12, 0.5, 0.1);
        hit(c, HIT_CROSS_STICK, 22, 0.35, 0.1);
        hit(c, HIT_CROSS_STICK, 28, 0.5, 0.1);
        hit(c, HIT_HIGH_TOM, 29, 0.28, 0.15);
        hit(c, HIT_LOW_TOM, 31, 0.34, -0.2);
        return reverb(c, 0.8, 0.14);
    }
    case 4: { // Hand Drums: congas, bongos and a shaker
        for (int b = 0; b < 32; b += 16) {
            static const int heel[] = {0, 2, 8, 10}, open[] = {4, 12, 14};
            for (int i = 0; i < 4; ++i) hit(c, HIT_CONGA_HEEL, b + heel[i], 0.34, 0.25);
            for (int i = 0; i < 3; ++i) either(c, HIT_CONGA, b + open[i], i ? 0.62 : 0.5, 0.25);
            hit(c, HIT_TUMBA, b + 6, 0.62, -0.25);
            hit(c, HIT_TUMBA, b + 7, 0.5, -0.25);
            hit(c, HIT_BONGO_LOW, b + 11, 0.3, -0.5);
            either(c, HIT_BONGO_HIGH, b + 3, 0.26, 0.5);
        }
        either(c, HIT_BONGO_HIGH, 29, 0.3, 0.5);
        hit(c, HIT_BONGO_LOW, 31, 0.34, -0.5);
        for (int s = 0; s < 32; s += 2) either(c, (s & 2) ? HIT_SHAKE_UP : HIT_SHAKE_DOWN, s, (s & 2) ? 0.10 : 0.18, 0.0);
        return reverb(c, 0.7, 0.14);
    }
    case 5: { // Porch Stomp: cajon, hand claps and tambourine
        static const int low[] = {0, 6, 10, 16, 22, 26, 27};
        for (int i = 0; i < 7; ++i) hit(c, (low[i] & 15) == 0 ? HIT_CAJON_BASS : HIT_CAJON_SOFT, low[i], (low[i] & 15) == 0 ? 0.70 : 0.55, 0.0);
        for (int s = 4; s < 32; s += 8) hit(c, HIT_CAJON_SLAP, s, 0.62, 0.1);
        for (int s = 12; s < 32; s += 16) either(c, HIT_CLAP, s, 0.40, -0.2);
        either(c, HIT_CLAP, 30, 0.26, -0.2);
        for (int s = 0; s < 32; s += 2) either(c, HIT_TAMBOURINE, s, (s & 2) ? 0.26 : 0.11, 0.4);
        return reverb(c, 0.6, 0.14);
    }
    case 6: { // Porch Bass: finger-played electric bass
        static const note n[] = {
            {0, 2.6, 33},  {3, 1.2, 33},  {6, 1.7, 40},  {8, 2.6, 45},  {11, 1, 43},  {12, 1.7, 40}, {14, 1.6, 31},
            {16, 2.6, 29}, {19, 1.2, 29}, {22, 1.7, 36}, {24, 2.6, 41}, {27, 1, 36},  {28, 1.7, 36}, {30, 1.6, 38},
            {32, 2.6, 36}, {35, 1.2, 36}, {38, 1.7, 43}, {40, 2.6, 40}, {43, 1, 38},  {44, 1.7, 36}, {46, 1.6, 33},
            {48, 2.6, 31}, {51, 1.2, 31}, {54, 1.7, 38}, {56, 2.6, 43}, {59, 1, 38},  {60, 1.7, 36}, {62, 1.6, 31}};
        for (int i = 0; i < 28; ++i) {
            const double accent = (n[i].step % 8) == 0 ? 1.0 : 0.78 + 0.05 * (i % 3);
            recorded(c, KIT_BASS, n[i].step, 0.0, n[i].steps, n[i].midi, accent, 0.06, 0.0);
        }
        return 1;
    }
    case 7: { // Highway Bass: picked electric bass in steady eighths
        static const int line[4][8] = {{33, 33, 33, 45, 33, 33, 40, 43}, {29, 29, 29, 41, 29, 29, 36, 40},
                                       {36, 36, 36, 43, 36, 36, 40, 38}, {31, 31, 31, 43, 31, 31, 38, 31}};
        for (int i = 0; i < 32; ++i) {
            const int k = i % 8;
            const double accent = k == 0 ? 1.0 : k == 3 ? 0.9 : (k & 1) ? 0.68 : 0.8;
            recorded(c, KIT_PICK_BASS, i * 2, 0.0, k == 3 ? 1.1 : 1.6, line[i / 8][k], accent, 0.04, 0.0);
        }
        return 1;
    }
    case 8: { // Slow Boat: long, round finger-bass notes
        static const int line[4][2] = {{33, 40}, {29, 36}, {36, 43}, {31, 38}};
        for (int b = 0; b < 4; ++b) {
            recorded(c, KIT_BASS, b * 16, 0.0, 9.2, line[b][0], 1.0, 0.12, 0.0);
            recorded(c, KIT_BASS, b * 16 + 10, 0.0, b == 3 ? 3.4 : 5.6, line[b][1], 0.75, 0.12, 0.0);
        }
        recorded(c, KIT_BASS, 62, 0.0, 1.7, 31, 0.7, 0.08, 0.0);
        return 1;
    }
    case 9: { // Sunday Walk: a walking finger bass with the odd skip
        static const int walk[16] = {33, 36, 38, 40, 41, 36, 33, 31, 36, 38, 40, 43, 43, 38, 36, 31};
        for (int i = 0; i < 16; ++i) recorded(c, KIT_BASS, i * 4, 0.0, 3.5, walk[i], (i & 3) ? 0.82 : 1.0, 0.05, 0.0);
        static const int skips[] = {7, 27, 39, 59};
        for (int i = 0; i < 4; ++i) recorded(c, KIT_BASS, skips[i], 0.0, 0.7, walk[skips[i] / 4 + 1], 0.5, 0.04, 0.0);
        return 1;
    }
    case 10: { // Pick Pocket: short, bouncy picked bass
        static const int root[4] = {33, 29, 36, 31}, steps[] = {0, 3, 6, 7, 10, 12, 14}, up[] = {0, 0, 12, 0, 7, 0, 12};
        for (int b = 0; b < 4; ++b)
            for (int i = 0; i < 7; ++i) {
                const int midi = root[b] + (b == 2 && up[i] == 12 ? 7 : up[i]); // keep the C bar off the thin high notes
                recorded(c, KIT_PICK_BASS, b * 16 + steps[i], 0.0, i == 0 ? 1.6 : 0.85, midi, i == 0 ? 1.0 : 0.8, 0.035, 0.0);
            }
        return 1;
    }
    case 11: { // Parlour Piano: upright piano, rolled slightly like two relaxed hands
        static const int top[4][2] = {{72, 76}, {72, 69}, {76, 72}, {74, 74}};
        for (int b = 0; b < 4; ++b) {
            const int s = b * 16;
            for (int k = 0; k < 4; ++k) {
                const double roll = 0.009 * k, pan = (k - 1.5) * 0.22;
                recorded(c, KIT_PIANO_FIRM, s, roll, 5.4, k_chords[b][k], 0.80, 0.25, pan);
                recorded(c, KIT_PIANO_SOFT, s + 6, roll, 1.5, k_chords[b][k], 0.50, 0.16, pan);
                recorded(c, KIT_PIANO_SOFT, s + 10, roll, 5.2, k_chords[b][k], 0.62, 0.30, pan);
            }
            recorded(c, KIT_PIANO_FIRM, s, 0.036, 5.4, top[b][0], 0.75, 0.25, 0.4);
            recorded(c, KIT_PIANO_SOFT, s + 10, 0.036, 3.4, top[b][1], 0.70, 0.25, 0.4);
            recorded(c, KIT_PIANO_SOFT, s + 14, 0.0, 1.8, b == 3 ? 76 : 74, 0.55, 0.25, 0.4);
        }
        return reverb(c, 1.3, 0.22);
    }
    case 12: { // Campfire Strum: steel-string guitar, down and up strokes
        static const struct { int step, up; double steps, amp; } strokes[] = {
            {0, 0, 4, 1.0}, {4, 0, 2, .72}, {6, 1, 4, .60}, {10, 1, 2, .55}, {12, 0, 2, .80}, {14, 1, 2, .52}};
        for (int b = 0; b < 4; ++b) {
            for (int i = 0; i < 6; ++i) {
                for (int s = strokes[i].up ? 2 : 0; s < 6; ++s) { // up strokes catch only the top strings
                    if (!k_strings[b][s]) continue;
                    const double late = strokes[i].up ? 0.007 * (5 - s) : 0.011 * s;
                    recorded(c, KIT_STEEL_GUITAR, b * 16 + strokes[i].step, late, strokes[i].steps, k_strings[b][s],
                             strokes[i].amp * (s < 2 ? 0.8 : 0.62), 0.05, (s - 2.5) * 0.14);
                }
            }
        }
        return reverb(c, 0.9, 0.14);
    }
    case 13: { // Kitchen Nylon: fingerpicked classical guitar
        static const int finger[8] = {0, 2, 1, 3, 2, 1, 3, 2};
        for (int i = 0; i < 32; ++i) {
            const int k = finger[i % 8], thumb = (i % 8) == 0;
            recorded(c, KIT_GUITAR, i * 2, 0.0, thumb ? 12.0 : 5.0, k_chords[i / 8][k], thumb ? 1.0 : 0.66 + 0.06 * (i % 3), 0.15,
                     (k - 1.5) * 0.25);
        }
        return reverb(c, 1.2, 0.22);
    }
    case 14: { // Vibes Haze: slow rolled vibraphone chords
        for (int b = 0; b < 4; ++b) {
            for (int k = 0; k < 4; ++k)
                recorded(c, KIT_VIBES, b * 16, 0.035 * k, 14.5, k_chords[b][k] + 12, 0.8, 0.5, (k - 1.5) * 0.35);
            recorded(c, KIT_VIBES, b * 16 + 8, 0.0, 7.5, k_chords[b][3] + 12, 0.45, 0.5, 0.5);
            recorded(c, KIT_VIBES, b * 16 + 11, 0.0, 5.0, k_chords[b][2] + 12, 0.38, 0.4, -0.2);
        }
        return reverb(c, 2.0, 0.3);
    }
    case 15: { // Wooden Pulse: two marimba players interlocking
        for (int s = 0; s < 64; ++s) {
            const int *chord = k_chords[s / 16], in = s % 16;
            if (!(s & 1)) recorded(c, KIT_MARIMBA, s, 0.0, 3.0, chord[(in & 2) ? 2 : 0], (in & 3) ? 0.62 : 0.85, 0.1, -0.45);
            if (in % 4 == 3 || in == 6 || in == 14)
                recorded(c, KIT_MARIMBA, s, 0.0, 3.0, chord[in == 7 || in == 14 ? 1 : 3] + 12, 0.5, 0.1, 0.45);
        }
        return reverb(c, 1.0, 0.18);
    }
    case 16: { // Nylon Evening: classical guitar, thumb and melody
        static const note tune[] = {
            {0, 3, 69},  {3, 3, 72},  {6, 4, 76},  {10, 2, 74}, {12, 4, 72},
            {16, 3, 69}, {19, 3, 72}, {22, 2, 69}, {24, 4, 67}, {28, 4, 69},
            {32, 3, 67}, {35, 3, 72}, {38, 4, 76}, {42, 2, 79}, {44, 4, 76},
            {48, 3, 74}, {51, 3, 72}, {54, 4, 74}, {58, 2, 67}, {60, 4, 72}};
        static const int thumb[4] = {57, 53, 60, 55};
        for (int i = 0; i < 20; ++i)
            recorded(c, KIT_GUITAR, tune[i].step, 0.0, tune[i].steps + 0.6, tune[i].midi, (i % 5) == 2 ? 0.95 : 0.8, 0.12, 0.15);
        for (int b = 0; b < 4; ++b) {
            recorded(c, KIT_GUITAR, b * 16, 0.0, 7.6, thumb[b], 0.55, 0.15, -0.3);
            recorded(c, KIT_GUITAR, b * 16 + 8, 0.0, 7.6, thumb[b], 0.42, 0.15, -0.3);
        }
        return echo(c, 6.0, 0.25, 0.12) && reverb(c, 1.6, 0.28);
    }
    case 17: { // Upstairs Piano: a small tune, doubled an octave down where it rests
        static const note tune[] = {{0, 2, 76},  {2, 2, 79},  {4, 5, 81},  {10, 2, 79}, {12, 4, 76},
                                    {16, 2, 72}, {18, 2, 76}, {20, 5, 81}, {26, 2, 79}, {28, 4, 76},
                                    {32, 2, 76}, {34, 2, 79}, {36, 5, 84}, {42, 2, 81}, {44, 4, 79},
                                    {48, 3, 74}, {51, 3, 79}, {54, 5, 81}, {60, 4, 74}};
        for (int i = 0; i < 19; ++i) {
            const int rest = tune[i].steps >= 5;
            recorded(c, rest ? KIT_PIANO_FIRM : KIT_PIANO_SOFT, tune[i].step, 0.0, tune[i].steps, tune[i].midi,
                     rest ? 0.95 : 0.78, 0.18, 0.15);
            if (rest) recorded(c, KIT_PIANO_SOFT, tune[i].step, 0.012, tune[i].steps, tune[i].midi - 12, 0.55, 0.18, -0.15);
        }
        return echo(c, 3.0, 0.3, 0.14) && reverb(c, 1.5, 0.26);
    }
    case 18: { // Marimba Skip: a hopping tune with the left hand an octave below
        static const note n[] = {{0, 1, 69},  {3, 1, 72},  {6, 1, 76},  {8, 1, 74},  {10, 1, 72}, {11, 1, 69}, {14, 1, 67},
                                 {16, 1, 69}, {19, 1, 72}, {22, 1, 79}, {24, 1, 76}, {27, 1, 74}, {28, 1, 72}, {30, 1, 74}};
        for (int i = 0; i < 14; ++i) {
            const double pan = (i & 1) ? 0.25 : -0.25;
            recorded(c, KIT_MARIMBA, n[i].step, 0.0, 4.0, n[i].midi, 0.9, 0.15, pan);
            if ((n[i].step & 7) == 0 || n[i].step == 22) recorded(c, KIT_MARIMBA, n[i].step, 0.008, 4.0, n[i].midi - 12, 0.5, 0.15, -pan);
        }
        return reverb(c, 0.9, 0.18);
    }
    case 19: { // Vibes Stroll: an unhurried vibraphone tune
        static const note n[] = {{0, 5.6, 76},  {6, 1.8, 74},  {8, 6.5, 72},  {16, 3.6, 69}, {20, 3.6, 72}, {24, 6.5, 74},
                                 {32, 5.6, 79}, {38, 1.8, 76}, {40, 6.5, 74}, {48, 3.6, 72}, {52, 1.8, 74}, {54, 8.0, 74}};
        for (int i = 0; i < 12; ++i)
            recorded(c, KIT_VIBES, n[i].step, 0.0, n[i].steps, n[i].midi, n[i].steps > 5 ? 0.95 : 0.75, 0.3, (i % 3 - 1) * 0.2);
        return echo(c, 6.0, 0.25, 0.12) && reverb(c, 1.6, 0.24);
    }
    case 20: { // Fence Post: a steel-string guitar lick
        static const note n[] = {
            {0, 2, 57},  {2, 2, 60},  {4, 2, 62},  {6, 4.5, 64},  {11, 1, 62}, {12, 4, 60},
            {16, 2, 57}, {18, 2, 60}, {20, 2, 64}, {22, 4.5, 67}, {27, 1, 64}, {28, 4, 60},
            {32, 2, 67}, {34, 2, 64}, {36, 2, 62}, {38, 4.5, 64}, {43, 1, 60}, {44, 4, 62},
            {48, 3, 62}, {51, 3, 67}, {54, 4.5, 69}, {59, 1, 67}, {60, 4, 62}};
        for (int i = 0; i < 23; ++i)
            recorded(c, KIT_STEEL_GUITAR, n[i].step, 0.0, n[i].steps + 0.3, n[i].midi, n[i].steps > 4 ? 1.0 : 0.78, 0.08, 0.1);
        return echo(c, 3.0, 0.25, 0.10) && reverb(c, 1.0, 0.18);
    }
    case 21: { // Half Asleep: a half-time beat, one big snare per bar
        static const int kicks[] = {0, 3, 16, 19, 26}, ghosts[] = {13, 21, 30};
        for (int i = 0; i < 5; ++i) hit(c, (kicks[i] & 15) ? HIT_SOFT_KICK : HIT_KICK, kicks[i], (kicks[i] & 15) ? 0.75 : 1.0, 0.0);
        for (int s = 8; s < 32; s += 16) either(c, HIT_SNARE, s, 0.7, 0.05);
        for (int i = 0; i < 3; ++i) either(c, HIT_GHOST, ghosts[i], 0.16, 0.05);
        for (int s = 0; s < 32; s += 2) {
            if (s == 14) hit_for(c, HIT_HALF_HAT, s, 2.0, 0.22, 0.3);
            else either(c, (s & 3) ? HIT_SOFT_HAT : HIT_HAT, s, (s & 3) ? 0.13 : 0.22, 0.3);
        }
        return reverb(c, 0.9, 0.16);
    }
    case 22: { // Front Step: a kick on every beat, open hats between, claps on two and four
        for (int s = 0; s < 32; s += 4) hit(c, HIT_KICK, s, (s & 7) ? 0.88 : 1.0, 0.0);
        for (int s = 2; s < 32; s += 4) hit_for(c, HIT_OPEN_HAT, s, 1.5, 0.20, 0.3);
        for (int s = 0; s < 32; s += 4) either(c, HIT_SOFT_HAT, s, 0.13, 0.3);
        for (int s = 4; s < 32; s += 8) {
            either(c, HIT_CLAP, s, 0.42, -0.15);
            either(c, HIT_GHOST, s, 0.20, 0.05);
        }
        for (int s = 3; s < 32; s += 4) either(c, HIT_TAMBOURINE, s, 0.12, -0.4);
        hit(c, HIT_SOFT_KICK, 31, 0.5, 0.0);
        return reverb(c, 0.5, 0.10);
    }
    case 23: { // Tom Trail: two toms in conversation over a quiet shaker
        static const int low[] = {0, 3, 8, 11, 16, 19, 24, 27}, high[] = {6, 14, 22, 29, 30};
        for (int i = 0; i < 8; ++i) hit(c, HIT_LOW_TOM, low[i], (i & 1) ? 0.55 : 0.85, -0.25);
        for (int i = 0; i < 5; ++i) hit(c, HIT_HIGH_TOM, high[i], i == 3 ? 0.38 : 0.6, 0.25);
        hit(c, HIT_KICK, 0, 0.8, 0.0);
        hit(c, HIT_SOFT_KICK, 16, 0.8, 0.0);
        for (int s = 4; s < 32; s += 8) hit(c, HIT_PEDAL_HAT, s, 0.22, 0.35);
        for (int s = 0; s < 32; s += 2) either(c, (s & 2) ? HIT_SHAKE_UP : HIT_SHAKE_DOWN, s, (s & 2) ? 0.08 : 0.14, 0.0);
        return reverb(c, 0.9, 0.16);
    }
    case 24: { // Night Bus: finger bass that says a little, then waits
        static const int line[4][4] = {{33, 33, 40, 45}, {29, 29, 36, 41}, {36, 36, 43, 40}, {31, 31, 38, 43}};
        static const struct { int step; double steps, amp; } beat[] = {{0, 2, 1.0}, {3, 2.6, .85}, {8, 1.4, .72}, {10, 3.4, .9}};
        for (int b = 0; b < 4; ++b)
            for (int i = 0; i < 4; ++i)
                recorded(c, KIT_BASS, b * 16 + beat[i].step, 0.0, beat[i].steps, line[b][i], beat[i].amp, 0.06, 0.0);
        recorded(c, KIT_BASS, 61, 0.0, 0.8, 38, 0.6, 0.05, 0.0);
        recorded(c, KIT_BASS, 62, 0.0, 1.6, 36, 0.75, 0.05, 0.0);
        return 1;
    }
    case 25: { // Stepping Stones: picked bass climbing in threes
        static const int line[4][5] = {{33, 40, 45, 40, 43}, {29, 36, 41, 36, 33}, {36, 43, 48, 43, 40}, {31, 38, 43, 38, 31}};
        for (int b = 0; b < 4; ++b)
            for (int i = 0; i < 5; ++i)
                recorded(c, KIT_PICK_BASS, b * 16 + i * 3, 0.0, i == 4 ? 3.4 : 2.7, line[b][i], i ? 0.78 : 1.0, 0.05, 0.0);
        return 1;
    }
    case 26: { // Barn Door: short finger-bass notes, root and fifth, like a barn dance
        static const int line[4][4] = {{33, 40, 33, 40}, {29, 36, 29, 33}, {36, 43, 36, 33}, {31, 38, 31, 38}};
        for (int i = 0; i < 16; ++i) recorded(c, KIT_BASS, i * 4, 0.0, 1.9, line[i / 4][i % 4], (i & 1) ? 0.78 : 1.0, 0.05, 0.0);
        recorded(c, KIT_BASS, 30, 0.0, 1.5, 38, 0.65, 0.05, 0.0);
        recorded(c, KIT_BASS, 62, 0.0, 1.5, 36, 0.65, 0.05, 0.0);
        return 1;
    }
    case 27: { // Rocking Chair: upright piano, two hands rocking back and forth
        for (int i = 0; i < 32; ++i) {
            const int *chord = k_chords[i / 8], down = (i % 8) == 0;
            if (i & 1) {
                recorded(c, KIT_PIANO_SOFT, i * 2, 0.0, 2.2, chord[3], 0.52, 0.2, 0.25);
                recorded(c, KIT_PIANO_SOFT, i * 2, 0.008, 2.2, chord[1] + 12, 0.58, 0.2, 0.35);
            } else {
                recorded(c, down ? KIT_PIANO_FIRM : KIT_PIANO_SOFT, i * 2, 0.0, down ? 4.0 : 2.2, chord[0], down ? 0.95 : 0.66, 0.2, -0.35);
                recorded(c, KIT_PIANO_SOFT, i * 2, 0.008, 2.2, chord[2], 0.5, 0.2, -0.15);
            }
        }
        return reverb(c, 1.2, 0.2);
    }
    case 28: { // Back Step: steel-string guitar, short chops between the beats
        for (int b = 0; b < 4; ++b) {
            for (int s = 2; s < 16; s += 4)
                for (int k = 2; k < 6; ++k)
                    recorded(c, KIT_STEEL_GUITAR, b * 16 + s, 0.005 * (k - 2), 0.8, k_strings[b][k], (s & 4) ? 0.8 : 0.66, 0.04, (k - 3.5) * 0.2);
            if (b & 1) // a quick upstroke to turn the corner
                for (int k = 3; k < 6; ++k)
                    recorded(c, KIT_STEEL_GUITAR, b * 16 + 15, 0.005 * (5 - k), 0.6, k_strings[b][k], 0.5, 0.04, (k - 3.5) * 0.2);
        }
        return reverb(c, 0.8, 0.16);
    }
    case 29: { // Slow Carousel: vibraphone notes turning in threes
        static const int when[] = {0, 3, 6, 9, 12, 14}, which[] = {0, 2, 1, 3, 2, 3};
        for (int b = 0; b < 4; ++b)
            for (int i = 0; i < 6; ++i)
                recorded(c, KIT_VIBES, b * 16 + when[i], 0.0, i ? 5.0 : 14.0, k_chords[b][which[i]] + 12, i ? 0.62 : 0.85, 0.4, i ? (i - 3) * 0.2 : 0.0);
        return reverb(c, 1.8, 0.26);
    }
    case 30: { // Paper Boats: falling piano phrases with room between them
        static const note tune[] = {{0, 1.8, 84},  {2, 1.8, 79},  {4, 5, 76},  {12, 2, 72}, {14, 2, 74}, {16, 7, 76},  {26, 2, 74}, {28, 3.5, 72},
                                    {32, 1.8, 84}, {34, 1.8, 79}, {36, 5, 76}, {44, 2, 79}, {46, 2, 81}, {48, 7, 79}, {58, 2, 76}, {60, 3.5, 74}};
        for (int i = 0; i < 16; ++i)
            recorded(c, tune[i].steps >= 5 ? KIT_PIANO_FIRM : KIT_PIANO_SOFT, tune[i].step, 0.0, tune[i].steps, tune[i].midi,
                     tune[i].steps >= 5 ? 0.9 : 0.75, 0.25, (tune[i].midi - 78) * 0.04);
        return echo(c, 6.0, 0.35, 0.20) && reverb(c, 1.8, 0.28);
    }
    case 31: { // Hopscotch: a four-bar marimba tune that keeps changing feet
        static const note n[] = {
            {0, 4, 76},  {2, 4, 76},  {3, 4, 79},  {6, 4, 81},  {8, 4, 79},  {10, 4, 76}, {12, 4, 72}, {14, 4, 74},
            {16, 4, 72}, {18, 4, 72}, {19, 4, 74}, {22, 4, 76}, {24, 4, 74}, {26, 4, 72}, {28, 4, 69},
            {32, 4, 79}, {34, 4, 79}, {35, 4, 81}, {38, 4, 84}, {40, 4, 81}, {42, 4, 79}, {44, 4, 76}, {46, 4, 74},
            {48, 4, 74}, {50, 4, 74}, {51, 4, 76}, {54, 4, 79}, {56, 4, 74}, {60, 4, 67}, {62, 4, 72}};
        for (int i = 0; i < 30; ++i) {
            const int beat = (n[i].step & 7) == 0 || (n[i].step & 7) == 6;
            recorded(c, KIT_MARIMBA, n[i].step, 0.0, n[i].steps, n[i].midi, beat ? 0.95 : 0.68, 0.15, (i & 1) ? 0.25 : -0.25);
        }
        return reverb(c, 1.0, 0.2);
    }
    case 32: { // Neighbours: a nylon guitar asks, a steel one answers
        static const note ask[] = {{0, 2, 76},  {2, 2, 74},  {4, 4.5, 72},  {16, 2, 72}, {18, 2, 74}, {20, 4.5, 69},
                                   {32, 2, 79}, {34, 2, 76}, {36, 4.5, 74}, {48, 2, 74}, {50, 2, 76}, {52, 4.5, 67}};
        static const note answer[] = {{8, 2, 60},  {10, 2, 64}, {12, 4.5, 67}, {24, 2, 57}, {26, 2, 60}, {28, 4.5, 64},
                                      {40, 2, 60}, {42, 2, 62}, {44, 4.5, 67}, {56, 2, 62}, {58, 2, 64}, {60, 4.0, 62}};
        for (int i = 0; i < 12; ++i) {
            const double amp = (i % 3) == 2 ? 0.95 : 0.78;
            recorded(c, KIT_GUITAR, ask[i].step, 0.0, ask[i].steps, ask[i].midi, amp, 0.12, -0.35);
            recorded(c, KIT_STEEL_GUITAR, answer[i].step, 0.0, answer[i].steps, answer[i].midi, amp, 0.10, 0.35);
        }
        return echo(c, 6.0, 0.25, 0.10) && reverb(c, 1.3, 0.22);
    }
    case 33: { // Corner Band: timbales, cowbell, guiro and claves
        static const int clave[] = {0, 3, 6, 10, 12}, high[] = {6, 14, 22, 27, 28, 30}, low[] = {10, 26, 31};
        for (int i = 0; i < 10; ++i) either(c, HIT_CLAVES, i / 5 * 16 + clave[i % 5], 0.26, -0.45);
        for (int s = 0; s < 32; s += 4) either(c, HIT_COWBELL, s, (s & 7) ? 0.15 : 0.24, 0.4);
        for (int s = 0; s < 32; s += 8) {
            hit_for(c, HIT_GUIRO_LONG, s, 3.0, 0.16, -0.2);
            hit(c, HIT_GUIRO_SHORT, s + 4, 0.14, -0.2);
            hit(c, HIT_GUIRO_SHORT, s + 6, 0.11, -0.2);
        }
        for (int i = 0; i < 6; ++i) either(c, HIT_TIMBALE_HIGH, high[i], i == 3 ? 0.34 : 0.50, 0.15);
        for (int i = 0; i < 3; ++i) hit(c, HIT_TIMBALE_LOW, low[i], 0.55, -0.1);
        for (int s = 0; s < 32; s += 16) hit(c, HIT_TUMBA, s + 7, 0.45, -0.3);
        hit(c, HIT_KICK, 0, 0.7, 0.0);
        hit(c, HIT_SOFT_KICK, 16, 0.7, 0.0);
        return reverb(c, 0.7, 0.14);
    }
    case 34: { // Clock Shop: woodblocks tick and tock, a triangle strikes the hour
        for (int s = 0; s < 32; s += 2) either(c, (s & 2) ? HIT_BLOCK_LOW : HIT_BLOCK_HIGH, s, (s & 7) ? 0.20 : 0.32, (s & 2) ? 0.35 : -0.35);
        either(c, HIT_BLOCK_HIGH, 15, 0.16, -0.35);
        either(c, HIT_BLOCK_LOW, 29, 0.16, 0.35);
        either(c, HIT_BLOCK_HIGH, 31, 0.20, -0.35);
        hit(c, HIT_TRIANGLE, 0, 0.14, 0.5);
        for (int s = 6; s < 32; s += 8) either(c, HIT_TRIANGLE_SHUT, s, 0.13, 0.5);
        static const int kicks[] = {0, 10, 16, 23, 26};
        for (int i = 0; i < 5; ++i) hit(c, (kicks[i] & 15) ? HIT_SOFT_KICK : HIT_KICK, kicks[i], (kicks[i] & 15) ? 0.55 : 0.8, 0.0);
        for (int s = 4; s < 32; s += 8) hit(c, HIT_CROSS_STICK, s, 0.45, 0.1);
        return reverb(c, 0.9, 0.16);
    }
    case 35: { // Night Market: darbuka and frame drums
        for (int b = 0; b < 32; b += 16) {
            static const int tek[] = {2, 6, 12}, ka[] = {3, 5, 11, 14, 15};
            hit(c, HIT_DARBUKA_DOUM, b, 0.85, 0.0);
            hit(c, HIT_DARBUKA_DOUM, b + 8, 0.75, 0.0);
            for (int i = 0; i < 3; ++i) hit(c, HIT_DARBUKA_TEK, b + tek[i], 0.42, 0.15);
            for (int i = 0; i < 5; ++i) hit(c, HIT_DARBUKA_KA, b + ka[i], (ka[i] & 1) ? 0.15 : 0.24, 0.15);
            hit(c, HIT_FRAME_LOW, b, 0.55, -0.3);
            hit(c, HIT_FRAME_HIGH, b + 10, 0.38, -0.3);
            hit(c, HIT_FRAME_SHUT, b + 4, 0.28, -0.3);
        }
        hit(c, HIT_FRAME_HIGH, 30, 0.34, -0.3);
        for (int s = 2; s < 32; s += 4) either(c, HIT_TAMBOURINE, s, 0.13, 0.45);
        return reverb(c, 0.9, 0.16);
    }
    case 36: { // Bead Curtain: cabasa and agogo bells over a soft kit
        static const int kicks[] = {0, 7, 10, 16, 23, 26}, bells[] = {0, 3, 6, 8, 11, 14, 16, 19, 22, 24, 27, 28};
        static const int low_bell[] = {0, 0, 1, 1, 0, 1, 0, 0, 1, 1, 0, 0};
        for (int i = 0; i < 6; ++i) hit(c, (kicks[i] & 15) ? HIT_SOFT_KICK : HIT_KICK, kicks[i], (kicks[i] & 15) ? 0.65 : 0.95, 0.0);
        for (int i = 0; i < 12; ++i) {
            if (low_bell[i]) hit(c, HIT_AGOGO_LOW, bells[i], 0.13, 0.4);
            else either(c, HIT_AGOGO_HIGH, bells[i], 0.11, 0.4);
        }
        for (int s = 0; s < 32; ++s) {
            if ((s & 7) == 4) hit(c, HIT_CABASA_ACCENT, s, 0.34, -0.3);
            else if (!(s & 1) || (s & 7) == 7) either(c, HIT_CABASA, s, (s & 1) ? 0.11 : 0.19, -0.3);
        }
        for (int s = 4; s < 32; s += 8) hit(c, HIT_CROSS_STICK, s, 0.50, 0.1);
        return reverb(c, 0.7, 0.14);
    }
    case 37: { // Old Cardigan: electric bass with the tone rolled off, in no hurry
        static const int line[4][5] = {{33, 33, 40, 43, 45}, {29, 29, 36, 41, 36}, {36, 36, 43, 40, 38}, {31, 31, 38, 43, 31}};
        static const struct { int step; double steps, amp; } beat[] = {{0, 3.2, 1.0}, {4, 1.4, .7}, {6, 3.4, .9}, {12, 1.6, .78}, {14, 1.7, .74}};
        for (int i = 0; i < 20; ++i)
            recorded(c, KIT_VINTAGE_BASS, i / 5 * 16 + beat[i % 5].step, 0.0, beat[i % 5].steps, line[i / 5][i % 5], beat[i % 5].amp, 0.07, 0.0);
        return 1;
    }
    case 38: { // Milk Round: the same mellow bass, out early and bouncing along
        static const int line[4][8] = {{33, 45, 40, 45, 33, 45, 43, 40}, {29, 41, 36, 41, 29, 41, 36, 33},
                                       {36, 43, 40, 43, 36, 43, 40, 38}, {31, 43, 38, 43, 31, 43, 38, 36}};
        for (int i = 0; i < 32; ++i)
            recorded(c, KIT_VINTAGE_BASS, i * 2, 0.0, (i & 1) ? 1.0 : 1.7, line[i / 8][i % 8], (i & 3) == 0 ? 1.0 : (i & 1) ? 0.66 : 0.82, 0.045, 0.0);
        return 1;
    }
    case 39: { // Left Hand: low upright piano, rolling up and back
        static const int line[4][6] = {{33, 40, 45, 48, 45, 40}, {29, 36, 41, 45, 41, 36}, {36, 43, 48, 52, 48, 43}, {31, 38, 43, 50, 43, 38}};
        static const int when[6] = {0, 2, 4, 8, 12, 14};
        for (int i = 0; i < 24; ++i) {
            const int k = i % 6;
            recorded(c, KIT_PIANO_FIRM, i / 6 * 16 + when[k], 0.0, k == 0 ? 7.5 : k == 3 ? 4.2 : 2.3, line[i / 6][k], k == 0 ? 1.0 : k == 3 ? 0.72 : 0.6, 0.12, 0.0);
        }
        return reverb(c, 0.7, 0.08);
    }
    case 40: { // Cellar Door: slow piano octaves
        static const int root[4] = {33, 29, 36, 31}, last[4] = {40, 36, 40, 38};
        for (int b = 0; b < 4; ++b) {
            static const struct { int step; double steps, amp; } beat[] = {{0, 5.6, 1.0}, {6, 1.5, .62}, {8, 5.6, .84}};
            for (int i = 0; i < 3; ++i) {
                recorded(c, KIT_PIANO_FIRM, b * 16 + beat[i].step, 0.0, beat[i].steps, root[b], beat[i].amp, 0.14, -0.05);
                recorded(c, KIT_PIANO_FIRM, b * 16 + beat[i].step, 0.006, beat[i].steps, root[b] + 12, 0.6 * beat[i].amp, 0.14, 0.05);
            }
            recorded(c, KIT_PIANO_FIRM, b * 16 + 14, 0.0, 1.7, last[b], 0.66, 0.12, 0.0);
        }
        return reverb(c, 0.9, 0.10);
    }
    case 41: { // Harp Stairs: a concert harp, up one side and down the other
        static const int line[4][8] = {{57, 64, 69, 72, 76, 72, 69, 64}, {53, 60, 65, 69, 72, 69, 65, 60},
                                       {60, 64, 67, 72, 76, 72, 67, 64}, {55, 62, 67, 69, 74, 69, 67, 62}};
        for (int i = 0; i < 32; ++i) {
            const int k = i % 8, midi = line[i / 8][k];
            recorded(c, KIT_HARP, i * 2, 0.0, k ? 6.0 : 14.0, midi, k == 0 ? 1.0 : k == 4 ? 0.85 : 0.64, 0.5, (midi - 65) * 0.035);
        }
        return reverb(c, 1.8, 0.24);
    }
    case 42: { // Small Chapel: held chords on a little wooden-cased organ
        static const int hold[4][3] = {{57, 60, 64}, {53, 57, 60}, {55, 60, 64}, {55, 57, 62}}, top[4][2] = {{69, 67}, {65, 69}, {67, 72}, {67, 69}};
        for (int b = 0; b < 4; ++b) {
            for (int k = 0; k < 3; ++k) recorded(c, KIT_ORGAN, b * 16, 0.0, 15.3, hold[b][k], 0.7, 0.10, (k - 1) * 0.35);
            recorded(c, KIT_ORGAN, b * 16, 0.0, 9.4, top[b][0], 0.62, 0.09, 0.1);
            recorded(c, KIT_ORGAN, b * 16 + 10, 0.0, 5.3, top[b][1], 0.62, 0.09, 0.1);
        }
        return reverb(c, 2.2, 0.26);
    }
    case 43: { // Long Road: steel-string guitar, thumb walking under the fingers
        static const int thumb[4][4] = {{45, 52, 45, 52}, {41, 48, 41, 48}, {48, 43, 48, 43}, {43, 50, 43, 50}};
        static const int finger[4][5] = {{64, 60, 57, 64, 60}, {65, 60, 57, 65, 60}, {64, 60, 55, 67, 64}, {62, 57, 55, 67, 62}};
        static const int when[5] = {0, 3, 6, 10, 14};
        for (int b = 0; b < 4; ++b) {
            for (int i = 0; i < 4; ++i) recorded(c, KIT_STEEL_GUITAR, b * 16 + i * 4, 0.0, 3.8, thumb[b][i], (i & 1) ? 0.66 : 0.9, 0.06, -0.2);
            for (int i = 0; i < 5; ++i) recorded(c, KIT_STEEL_GUITAR, b * 16 + when[i], 0.004, 4.5, finger[b][i], i ? 0.62 : 0.75, 0.10, 0.25);
        }
        return reverb(c, 1.0, 0.16);
    }
    case 44: { // Tin Roof: a thumb piano, two thumbs dropping notes like rain
        static const int note_of[16] = {0, -1, 2, 1, -1, 3, 0, -1, 1, -1, 3, 2, -1, 1, 2, -1};
        static const int set[4][4] = {{57, 64, 69, 72}, {53, 60, 69, 72}, {55, 64, 67, 76}, {55, 62, 67, 74}};
        for (int s = 0; s < 64; ++s) {
            const int k = note_of[s % 16];
            if (k >= 0) recorded(c, KIT_THUMB_PIANO, s, 0.0, 6.0, set[s / 16][k], (s % 16) == 0 ? 1.0 : k == 0 ? 0.85 : 0.60 + 0.05 * (s % 3), 0.2, k < 2 ? -0.35 : 0.35);
        }
        return reverb(c, 1.0, 0.18);
    }
    case 45: { // Platform Two: a harmonica, waiting for the train
        static const struct { int step; double steps; int midi, under; } n[] = {
            {0, 3.6, 76, 0},  {4, 1.8, 74, 0},  {6, 1.8, 72, 0},  {8, 6.6, 69, 64},
            {16, 3.6, 72, 0}, {20, 1.8, 74, 0}, {22, 1.8, 72, 0}, {24, 6.6, 69, 65},
            {32, 3.6, 67, 0}, {36, 1.8, 72, 0}, {38, 1.8, 74, 0}, {40, 6.6, 76, 72},
            {48, 3.6, 74, 0}, {52, 1.8, 76, 0}, {54, 1.8, 74, 0}, {56, 6.6, 67, 62}};
        for (int i = 0; i < 16; ++i) {
            recorded(c, KIT_HARMONICA, n[i].step, 0.0, n[i].steps, n[i].midi, n[i].steps > 2.0 ? 0.9 : 0.72, 0.07, 0.05);
            if (n[i].under) recorded(c, KIT_HARMONICA, n[i].step, 0.03, n[i].steps, n[i].under, 0.45, 0.07, -0.1);
        }
        return echo(c, 6.0, 0.2, 0.10) && reverb(c, 1.6, 0.24);
    }
    case 46: { // Shop Window: a small bright tune on the glockenspiel
        static const note n[] = {{0, 8, 76},  {2, 8, 79},  {4, 8, 84},  {8, 8, 79},  {12, 8, 76}, {14, 8, 79},
                                 {16, 8, 81}, {18, 8, 84}, {20, 8, 88}, {24, 8, 84}, {28, 8, 81},
                                 {32, 8, 79}, {34, 8, 84}, {36, 8, 88}, {40, 8, 91}, {44, 8, 88}, {46, 8, 84},
                                 {48, 8, 86}, {50, 8, 79}, {52, 8, 86}, {56, 8, 81}, {60, 8, 79}};
        for (int i = 0; i < 22; ++i)
            recorded(c, KIT_GLOCKENSPIEL, n[i].step, 0.0, n[i].steps, n[i].midi, (n[i].step & 7) == 0 ? 0.9 : 0.68, 0.5, (n[i].midi - 83) * 0.05);
        return reverb(c, 1.6, 0.22);
    }
    case 47: { // Dry Season: a balafon, buzzing and quick on its feet
        static const note n[] = {
            {0, 6, 69},  {2, 6, 72},  {3, 6, 76},  {6, 6, 74},  {8, 6, 72},  {10, 6, 69}, {11, 6, 72}, {14, 6, 67},
            {16, 6, 69}, {18, 6, 72}, {19, 6, 76}, {22, 6, 79}, {24, 6, 76}, {27, 6, 74}, {28, 6, 72},
            {32, 6, 72}, {34, 6, 76}, {35, 6, 79}, {38, 6, 76}, {40, 6, 79}, {42, 6, 76}, {43, 6, 74}, {46, 6, 72},
            {48, 6, 74}, {50, 6, 74}, {51, 6, 79}, {54, 6, 74}, {56, 6, 69}, {59, 6, 74}, {62, 6, 67}};
        for (int i = 0; i < 30; ++i) {
            const int beat = (n[i].step & 7) == 0;
            recorded(c, KIT_BALAFON, n[i].step, 0.0, n[i].steps, n[i].midi, beat ? 0.95 : 0.70, 0.12, (i & 1) ? 0.25 : -0.25);
            if (beat) recorded(c, KIT_BALAFON, n[i].step, 0.006, n[i].steps, n[i].midi - 12 < 60 ? n[i].midi : n[i].midi - 12, 0.45, 0.12, -0.1);
        }
        return reverb(c, 0.9, 0.18);
    }
    case 48: { // Garden Wall: a harp tune, with one run up the strings
        static const note tune[] = {{0, 3, 69},  {3, 3, 76},  {6, 5, 74},  {11, 1, 72}, {12, 5, 76},
                                    {16, 3, 69}, {19, 3, 72}, {22, 5, 76},
                                    {32, 6, 79}, {38, 4, 76}, {42, 2, 74}, {44, 4, 72},
                                    {48, 3, 74}, {51, 3, 69}, {54, 5, 74}, {60, 2, 67}, {62, 2, 72}};
        static const int low[4] = {57, 53, 60, 55}, run[8] = {60, 62, 64, 67, 69, 72, 74, 76};
        for (int i = 0; i < 17; ++i)
            recorded(c, KIT_HARP, tune[i].step, 0.0, tune[i].steps + 2.0, tune[i].midi, tune[i].steps >= 5 ? 0.95 : 0.78, 0.35, 0.15);
        for (int i = 0; i < 8; ++i) // straight into the top note of the third bar
            recorded(c, KIT_HARP, 28, i * 0.5 * c->step / c->sr, 4.0, run[i], 0.34 + 0.04 * i, 0.3, -0.3 + 0.07 * i);
        for (int b = 0; b < 4; ++b) {
            recorded(c, KIT_HARP, b * 16, 0.0, 9.0, low[b], 0.6, 0.4, -0.3);
            recorded(c, KIT_HARP, b * 16 + 8, 0.0, 7.0, low[b] + (b == 1 ? 12 : 7), 0.42, 0.4, -0.3);
        }
        return echo(c, 6.0, 0.25, 0.10) && reverb(c, 1.8, 0.26);
    }
    default:
        return 0;
    }
}

int rg_render_riff(int32_t riff, const rg_kit *kit, double sample_rate, uint32_t step_frames, float *lr,
                   uint32_t body, uint32_t total) {
    // Peak level per riff, balanced so four of them together sit just under the soft clip.
    static const float peak[RG_RIFFS + 1] = {
        0, .58f, .57f, .50f, .50f, .74f, // drums
        .48f, .48f, .48f, .37f, .56f,    // bass
        .52f, .48f, .34f, .30f, .24f,    // chords
        .45f, .60f, .29f, .29f, .48f,    // leads
        .58f, .58f, .61f, .44f, .47f, .46f, .32f, .55f, .24f, .54f, .29f, .50f, // 21 to 32, in order
        .53f, .62f, .66f, .55f, .42f, .42f, .46f, .47f,  // 33 to 40
        .44f, .24f, .47f, .72f, .30f, .37f, .70f, .51f}; // 41 to 48
    canvas c = {.lr = lr, .body = body, .total = total, .step = step_frames, .sr = sample_rate,
                .rng = 0x9E3779B9u * (uint32_t)riff, .pan = 2.0 /* no position yet */, .kit = kit};
    if (!write_riff(&c, riff) || c.missing) return 0;

    // Fade the ring-out so it always ends in silence, then set the level.
    const uint32_t fade = (total - body) * 2u / 3u;
    float top = 1e-9f;
    for (uint32_t i = 0; i < total; ++i) {
        const float x = (float)(total - 1u - i) / (float)fade;
        const float g = x < 1.0f ? x * x : 1.0f;
        for (size_t ch = 0; ch < 2u; ++ch) {
            float *s = &lr[(size_t)i * 2u + ch];
            *s *= g;
            if (fabsf(*s) > top) top = fabsf(*s);
        }
    }
    for (size_t i = 0; i < (size_t)total * 2u; ++i) lr[i] *= peak[riff] / top;
    return 1;
}
