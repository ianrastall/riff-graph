// The starter riffs, all played on recordings of real instruments.
//
// Everything shares one tempo, one swing feel and one chord loop (Am F C G).
// No riff plays a B, the one note of the key that would sour against the F
// chord, so the chords of any riff agree with those of any other. Riffs from 92 on are in three: a bar
// has twelve steps.
#include "rg_book.h"
#include "rg_riffs.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "rg_core.h"
#include "rg_dsp.h"

#define TAU 6.283185307179586
#define SWING 0.14 // off-beat 16ths land this fraction of a step late

typedef struct canvas {
    float *lr; // NULL: only to see whether the kit has every note
    uint32_t body, total;
    double step, sr;
    uint32_t rng;
    const rg_kit *kit;
    int missing; // a recorded note was not in the kit
} canvas;

// --- Building blocks -------------------------------------------------------
static uint32_t step_at(const canvas *c, int step) {
    return (uint32_t)(((double)step + ((step & 1) ? SWING : 0.0)) * c->step);
}

static uint32_t frames_of(const canvas *c, double seconds) { return (uint32_t)(seconds * c->sr); }

// Gate with soft edges: rises over `a`, holds to `dur`, falls over `r` (seconds).
static double gate(double t, double a, double dur, double r) {
    if (t < a) return 0.5 - 0.5 * cos(TAU * 0.5 * t / a);
    if (t < dur) return 1.0;
    if (t < dur + r) return 0.5 + 0.5 * cos(TAU * 0.5 * (t - dur) / r);
    return 0.0;
}

typedef struct note { int step; double steps; int midi; } note;

// --- Recorded instruments --------------------------------------------------
// `count` samples of a recording from a position on, with silence before and after it.
static void kit_samples(float *out, const rg_kit_note *n, uint32_t count, uint64_t position, uint64_t step) {
    const uint64_t first = position >> 32, last = (position + (count - 1u) * step) >> 32;
    if (first >= 1u && last + 2u < n->frames) {
        rg_interpolate(out, n->pcm, count, position, step);
        return;
    }
    for (uint32_t i = 0; i < count; ++i, position += step) { // near an end: one at a time, from a padded copy
        const uint64_t k = position >> 32;
        uint8_t near[8] = {0};
        for (uint64_t s = 0; s < 4u; ++s)
            if (k + s >= 1u && k + s - 1u < n->frames) memcpy(near + s * 2u, n->pcm + (k + s - 1u) * 2u, 2);
        rg_interpolate(&out[i], near, 1, (position & 0xffffffffu) | (uint64_t)1 << 32, 0);
    }
}

// Plays one recording from frame `at` at `speed`, letting go after `dur` seconds.
static void play_note(canvas *c, uint32_t at, const rg_kit_note *n, double speed, double dur, double release,
                      double amp, double pan) {
    static const double rise = 0.0005;
    if (!c->lr || at >= c->total) return;
    uint32_t frames = frames_of(c, dur + release);
    if (frames > c->total - at) frames = c->total - at;
    const uint64_t step = (uint64_t)llround(speed * RG_KIT_RATE / c->sr * 4294967296.0);
    const double angle = (pan + 1.0) * TAU / 8.0, level = amp * n->gain / 32768.0;
    const float left = (float)(level * cos(angle)), right = (float)(level * sin(angle));
    float block[256], *out = c->lr + (size_t)at * 2u;
    for (uint32_t from = 0, count; from < frames; from += count, out += (size_t)count * 2u) {
        count = frames - from < 256u ? frames - from : 256u;
        const uint64_t position = from * step;
        if (position >> 32 >= n->frames) break;
        kit_samples(block, n, count, position, step);
        if (from / c->sr < rise || (from + count) / c->sr >= dur)
            for (uint32_t i = 0; i < count; ++i) block[i] *= (float)gate((from + i) / c->sr, rise, dur, release);
        for (uint32_t i = 0; i < count; ++i) {
            out[i * 2u] += block[i] * left;
            out[i * 2u + 1u] += block[i] * right;
        }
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

// A drum part written out: X loud, x less so, o soft, . nothing; one sign for each step. Spaces are for the eye.
typedef struct part {
    rg_kit_drum drum;
    int takes; // 1: there are two takes of it, used in turn
    float amp, pan, steps; // 0 steps: rings out
    const char *at;
} part;

static void play_parts(canvas *c, const part *p, int count) {
    for (int i = 0; i < count; ++i) {
        int step = 0;
        for (const char *s = p[i].at; *s; ++s) {
            if (*s == ' ') continue;
            const double amp = *s == 'X' ? 1.0 : *s == 'x' ? 0.72 : *s == 'o' ? 0.45 : 0.0;
            if (amp > 0.0) hit_for(c, (rg_kit_drum)(p[i].drum + (p[i].takes && chance(c) < 0.5)), step, p[i].steps > 0.0f ? p[i].steps : 16.0, amp * p[i].amp, p[i].pan);
            ++step;
        }
    }
}

// --- Effects ---------------------------------------------------------------
static int echo(canvas *c, double steps, double feedback, double mix) {
    const uint32_t d = (uint32_t)(steps * c->step);
    if (!c->lr) return 1;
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

// --- The book ---------------------------------------------------------------
// How long an instrument takes to fall silent once it is let go, in seconds.
static double release_of(rg_kit_instrument who) {
    switch (who) {
    case KIT_BASS: case KIT_PICK_BASS: case KIT_VINTAGE_BASS: case KIT_DOUBLE_BASS: case KIT_STEEL_GUITAR: return 0.06;
    case KIT_FLUTE: case KIT_CLARINET: case KIT_OBOE: case KIT_BASSOON: case KIT_HARMONICA: case KIT_ORGAN: return 0.08;
    case KIT_PIANO_SOFT: case KIT_PIANO_FIRM: return 0.25;
    case KIT_VIBES: case KIT_HARP: case KIT_GLOCKENSPIEL: return 0.4;
    case KIT_ZITHER: case KIT_THUMB_PIANO: return 0.25;
    default: return 0.13;
    }
}

static void from_line(canvas *c, const rg_line *l, int step, double late, double steps, int midi, double amp, double pan) {
    const double d = steps + l->ring;
    recorded(c, (rg_kit_instrument)l->who, step, late, d < 0.4 ? 0.4 : d, midi, amp * l->amp * (0.96 + 0.08 * chance(c)), release_of((rg_kit_instrument)l->who), l->pan + pan);
}

static int second_take(int drum) {
    switch (drum) {
    case HIT_SNARE: case HIT_GHOST: case HIT_HAT: case HIT_SOFT_HAT: case HIT_RIDE: case HIT_SHAKE_DOWN: case HIT_SHAKE_UP:
    case HIT_TAMBOURINE: case HIT_CONGA: case HIT_BONGO_HIGH: case HIT_CLAP: case HIT_BLOCK_HIGH: case HIT_BLOCK_LOW: case HIT_CLAVES:
    case HIT_COWBELL: case HIT_CABASA: case HIT_AGOGO_HIGH: case HIT_TRIANGLE_SHUT: case HIT_TIMBALE_HIGH: case HIT_LOG_HIGH: return 1;
    default: return 0;
    }
}

// The signs of a line without its spaces; 0 if they do not fill `steps` a whole number of times.
static int signs_of(const char *at, char out[64], int steps) {
    int n = 0;
    for (; *at; ++at) {
        if (*at == ' ') continue;
        if (n == 64) return 0;
        out[n++] = *at;
    }
    return n && (n == 1 || steps % n == 0) ? n : 0;
}

static int play_drum(canvas *c, const rg_line *l, int steps) {
    char sign[64];
    const int n = signs_of(l->at, sign, steps);
    for (int s = 0; n && s < steps; ++s) {
        const char x = sign[s % n];
        const double amp = x == 'X' ? 1.0 : x == 'x' ? 0.72 : x == 'o' ? 0.45 : 0.0;
        if (amp == 0.0 && x != '.') return 0;
        if (amp > 0.0) hit_for(c, (rg_kit_drum)(l->drum + (second_take(l->drum) && chance(c) < 0.5)), s, l->ring > 0.0f ? l->ring : 16.0, amp * l->amp, l->pan);
    }
    return n;
}

static int play_figure(canvas *c, const rg_line *l, int steps, int bar) {
    char sign[64];
    int n = signs_of(l->at, sign, steps);
    if (n == 1) { // one sign: once in every bar
        while (n < bar) sign[n++] = '.';
    }
    for (int s = 0; n && s < steps; ++s) {
        const char x = sign[s % n];
        if (x == '.' || x == ',') continue;
        int last = s + 1;
        while (last < steps && sign[last % n] == '.') ++last;
        const double held = last - s;
        const signed char *set = rg_note_sets[l->notes][s / bar];
        if (x == '#' || x == '*') {
            const double amp = x == '#' ? 0.8 : 0.52;
            if (l->notes == N_STRINGS) {
                for (int k = x == '#' ? 0 : 2; k < 6; ++k)
                    if (set[k]) from_line(c, l, s, x == '#' ? 0.011 * k : 0.007 * (5 - k), held, set[k], amp * (k < 2 ? 1.0 : 0.8), (k - 2.5) * 0.14);
            } else
                for (int k = 0; k < 4; ++k) from_line(c, l, s, 0.006 * k, held, set[k], amp, (k - 1.5) * 0.15);
            continue;
        }
        const int k = x >= '0' && x <= '7' ? x - '0' : x >= 'A' && x <= 'H' ? x - 'A' : x >= 'a' && x <= 'h' ? x - 'a' : -1;
        if (k < 0 || !set[k]) return 0;
        from_line(c, l, s, 0.0, held, set[k], x >= 'a' ? 0.52 : x >= 'A' ? 1.0 : 0.76, l->notes == N_LOW ? 0.0 : (k - 3) * 0.06);
    }
    return n;
}

static int play_tune(canvas *c, const rg_line *l, int steps, int bar) {
    static const int white[7] = {9, 11, 0, 2, 4, 5, 7}; // a to g
    int at = 0, length = 0, bars = 0;
    for (const char *s = l->at; *s;) {
        int midi[4], count = 0;
        if (*s == ' ') { ++s; continue; }
        if (*s == '|') {
            if (at != ++bars * bar) return 0;
            ++s;
            continue;
        }
        if (*s == '-') ++s;
        else
            do {
                if (*s == '+') ++s;
                if (count == 4 || s[0] < 'a' || s[0] > 'g' || s[1] < '0' || s[1] > '9') return 0;
                midi[count++] = (s[1] - '0' + 1) * 12 + white[s[0] - 'a'];
                s += 2;
            } while (*s == '+');
        if (*s == ':')
            for (length = 0, ++s; *s >= '0' && *s <= '9'; ++s) length = length * 10 + *s - '0';
        double amp = length > 4 ? 0.88 : 0.76;
        if (*s == '!') { amp = 1.0; ++s; }
        else if (*s == ',') { amp = 0.52; ++s; }
        if (length < 1 || at + length > steps || (*s && *s != ' ')) return 0;
        for (int k = 0; k < count; ++k) from_line(c, l, at, 0.004 * k, length, midi[k], amp, count > 1 ? (k - 1) * 0.2 : 0.0);
        at += length;
    }
    return at == steps;
}

static int from_book(canvas *c, const rg_page *page) {
    const int bar = (int)page->info.beats * 4, steps = (int)page->info.bars * bar;
    for (int i = 0; i < 6 && page->lines[i].at; ++i) {
        const rg_line *l = &page->lines[i];
        if (!(l->who == KIT_DRUMS ? play_drum(c, l, steps) : l->notes ? play_figure(c, l, steps, bar) : play_tune(c, l, steps, bar))) return 0;
    }
    return page->echo > 0.0f ? echo(c, page->info.beats == 3 ? 4.0 : 6.0, 0.2, page->echo) : 1;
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
    if (riff > RG_IN_CODE && riff <= RG_RIFFS) return from_book(c, &rg_book[riff - RG_IN_CODE - 1]);
    switch (riff) {
    case 1: { // Back Room Beat: a plain, friendly backbeat
        static const int kicks[] = {0, 7, 10, 16, 26};
        for (int i = 0; i < 5; ++i) hit(c, i == 1 ? HIT_SOFT_KICK : HIT_KICK, kicks[i], i == 1 ? 0.7 : 1.0, 0.0);
        for (int s = 4; s < 32; s += 8) either(c, HIT_SNARE, s, 0.62, 0.05);
        for (int s = 0; s < 30; s += 2) either(c, (s & 3) ? HIT_SOFT_HAT : HIT_HAT, s, (s & 3) ? 0.15 : 0.24, 0.3);
        hit_for(c, HIT_HALF_HAT, 30, 2.0, 0.24, 0.3);
        return 1;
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
        return 1;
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
        return 1;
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
        return 1;
    }
    case 5: { // Porch Stomp: cajon, hand claps and tambourine
        static const int low[] = {0, 6, 10, 16, 22, 26, 27};
        for (int i = 0; i < 7; ++i) hit(c, (low[i] & 15) == 0 ? HIT_CAJON_BASS : HIT_CAJON_SOFT, low[i], (low[i] & 15) == 0 ? 0.70 : 0.55, 0.0);
        for (int s = 4; s < 32; s += 8) hit(c, HIT_CAJON_SLAP, s, 0.62, 0.1);
        for (int s = 12; s < 32; s += 16) either(c, HIT_CLAP, s, 0.40, -0.2);
        either(c, HIT_CLAP, 30, 0.26, -0.2);
        for (int s = 0; s < 32; s += 2) either(c, HIT_TAMBOURINE, s, (s & 2) ? 0.26 : 0.11, 0.4);
        return 1;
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
        return 1;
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
        return 1;
    }
    case 13: { // Kitchen Nylon: fingerpicked classical guitar
        static const int finger[8] = {0, 2, 1, 3, 2, 1, 3, 2};
        for (int i = 0; i < 32; ++i) {
            const int k = finger[i % 8], thumb = (i % 8) == 0;
            recorded(c, KIT_GUITAR, i * 2, 0.0, thumb ? 12.0 : 5.0, k_chords[i / 8][k], thumb ? 1.0 : 0.66 + 0.06 * (i % 3), 0.15,
                     (k - 1.5) * 0.25);
        }
        return 1;
    }
    case 14: { // Vibes Haze: slow rolled vibraphone chords
        for (int b = 0; b < 4; ++b) {
            for (int k = 0; k < 4; ++k)
                recorded(c, KIT_VIBES, b * 16, 0.035 * k, 14.5, k_chords[b][k] + 12, 0.8, 0.5, (k - 1.5) * 0.35);
            recorded(c, KIT_VIBES, b * 16 + 8, 0.0, 7.5, k_chords[b][3] + 12, 0.45, 0.5, 0.5);
            recorded(c, KIT_VIBES, b * 16 + 11, 0.0, 5.0, k_chords[b][2] + 12, 0.38, 0.4, -0.2);
        }
        return 1;
    }
    case 15: { // Wooden Pulse: two marimba players interlocking
        for (int s = 0; s < 64; ++s) {
            const int *chord = k_chords[s / 16], in = s % 16;
            if (!(s & 1)) recorded(c, KIT_MARIMBA, s, 0.0, 3.0, chord[(in & 2) ? 2 : 0], (in & 3) ? 0.62 : 0.85, 0.1, -0.45);
            if (in % 4 == 3 || in == 6 || in == 14)
                recorded(c, KIT_MARIMBA, s, 0.0, 3.0, chord[in == 7 || in == 14 ? 1 : 3] + 12, 0.5, 0.1, 0.45);
        }
        return 1;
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
        return echo(c, 6.0, 0.25, 0.12);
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
        return echo(c, 3.0, 0.3, 0.14);
    }
    case 18: { // Marimba Skip: a hopping tune with the left hand an octave below
        static const note n[] = {{0, 1, 69},  {3, 1, 72},  {6, 1, 76},  {8, 1, 74},  {10, 1, 72}, {11, 1, 69}, {14, 1, 67},
                                 {16, 1, 69}, {19, 1, 72}, {22, 1, 79}, {24, 1, 76}, {27, 1, 74}, {28, 1, 72}, {30, 1, 74}};
        for (int i = 0; i < 14; ++i) {
            const double pan = (i & 1) ? 0.25 : -0.25;
            recorded(c, KIT_MARIMBA, n[i].step, 0.0, 4.0, n[i].midi, 0.9, 0.15, pan);
            if ((n[i].step & 7) == 0 || n[i].step == 22) recorded(c, KIT_MARIMBA, n[i].step, 0.008, 4.0, n[i].midi - 12, 0.5, 0.15, -pan);
        }
        return 1;
    }
    case 19: { // Vibes Stroll: an unhurried vibraphone tune
        static const note n[] = {{0, 5.6, 76},  {6, 1.8, 74},  {8, 6.5, 72},  {16, 3.6, 69}, {20, 3.6, 72}, {24, 6.5, 74},
                                 {32, 5.6, 79}, {38, 1.8, 76}, {40, 6.5, 74}, {48, 3.6, 72}, {52, 1.8, 74}, {54, 8.0, 74}};
        for (int i = 0; i < 12; ++i)
            recorded(c, KIT_VIBES, n[i].step, 0.0, n[i].steps, n[i].midi, n[i].steps > 5 ? 0.95 : 0.75, 0.3, (i % 3 - 1) * 0.2);
        return echo(c, 6.0, 0.25, 0.12);
    }
    case 20: { // Fence Post: a steel-string guitar lick
        static const note n[] = {
            {0, 2, 57},  {2, 2, 60},  {4, 2, 62},  {6, 4.5, 64},  {11, 1, 62}, {12, 4, 60},
            {16, 2, 57}, {18, 2, 60}, {20, 2, 64}, {22, 4.5, 67}, {27, 1, 64}, {28, 4, 60},
            {32, 2, 67}, {34, 2, 64}, {36, 2, 62}, {38, 4.5, 64}, {43, 1, 60}, {44, 4, 62},
            {48, 3, 62}, {51, 3, 67}, {54, 4.5, 69}, {59, 1, 67}, {60, 4, 62}};
        for (int i = 0; i < 23; ++i)
            recorded(c, KIT_STEEL_GUITAR, n[i].step, 0.0, n[i].steps + 0.3, n[i].midi, n[i].steps > 4 ? 1.0 : 0.78, 0.08, 0.1);
        return echo(c, 3.0, 0.25, 0.10);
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
        return 1;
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
        return 1;
    }
    case 23: { // Tom Trail: two toms in conversation over a quiet shaker
        static const int low[] = {0, 3, 8, 11, 16, 19, 24, 27}, high[] = {6, 14, 22, 29, 30};
        for (int i = 0; i < 8; ++i) hit(c, HIT_LOW_TOM, low[i], (i & 1) ? 0.55 : 0.85, -0.25);
        for (int i = 0; i < 5; ++i) hit(c, HIT_HIGH_TOM, high[i], i == 3 ? 0.38 : 0.6, 0.25);
        hit(c, HIT_KICK, 0, 0.8, 0.0);
        hit(c, HIT_SOFT_KICK, 16, 0.8, 0.0);
        for (int s = 4; s < 32; s += 8) hit(c, HIT_PEDAL_HAT, s, 0.22, 0.35);
        for (int s = 0; s < 32; s += 2) either(c, (s & 2) ? HIT_SHAKE_UP : HIT_SHAKE_DOWN, s, (s & 2) ? 0.08 : 0.14, 0.0);
        return 1;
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
        return 1;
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
        return 1;
    }
    case 29: { // Slow Carousel: vibraphone notes turning in threes
        static const int when[] = {0, 3, 6, 9, 12, 14}, which[] = {0, 2, 1, 3, 2, 3};
        for (int b = 0; b < 4; ++b)
            for (int i = 0; i < 6; ++i)
                recorded(c, KIT_VIBES, b * 16 + when[i], 0.0, i ? 5.0 : 14.0, k_chords[b][which[i]] + 12, i ? 0.62 : 0.85, 0.4, i ? (i - 3) * 0.2 : 0.0);
        return 1;
    }
    case 30: { // Paper Boats: falling piano phrases with room between them
        static const note tune[] = {{0, 1.8, 84},  {2, 1.8, 79},  {4, 5, 76},  {12, 2, 72}, {14, 2, 74}, {16, 7, 76},  {26, 2, 74}, {28, 3.5, 72},
                                    {32, 1.8, 84}, {34, 1.8, 79}, {36, 5, 76}, {44, 2, 79}, {46, 2, 81}, {48, 7, 79}, {58, 2, 76}, {60, 3.5, 74}};
        for (int i = 0; i < 16; ++i)
            recorded(c, tune[i].steps >= 5 ? KIT_PIANO_FIRM : KIT_PIANO_SOFT, tune[i].step, 0.0, tune[i].steps, tune[i].midi,
                     tune[i].steps >= 5 ? 0.9 : 0.75, 0.25, (tune[i].midi - 78) * 0.04);
        return echo(c, 6.0, 0.35, 0.20);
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
        return 1;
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
        return echo(c, 6.0, 0.25, 0.10);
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
        return 1;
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
        return 1;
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
        return 1;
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
        return 1;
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
        return 1;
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
        return 1;
    }
    case 41: { // Harp Stairs: a concert harp, up one side and down the other
        static const int line[4][8] = {{57, 64, 69, 72, 76, 72, 69, 64}, {53, 60, 65, 69, 72, 69, 65, 60},
                                       {60, 64, 67, 72, 76, 72, 67, 64}, {55, 62, 67, 69, 74, 69, 67, 62}};
        for (int i = 0; i < 32; ++i) {
            const int k = i % 8, midi = line[i / 8][k];
            recorded(c, KIT_HARP, i * 2, 0.0, k ? 6.0 : 14.0, midi, k == 0 ? 1.0 : k == 4 ? 0.85 : 0.64, 0.5, (midi - 65) * 0.035);
        }
        return 1;
    }
    case 42: { // Small Chapel: held chords on a little wooden-cased organ
        static const int hold[4][3] = {{57, 60, 64}, {53, 57, 60}, {55, 60, 64}, {55, 57, 62}}, top[4][2] = {{69, 67}, {65, 69}, {67, 72}, {67, 69}};
        for (int b = 0; b < 4; ++b) {
            for (int k = 0; k < 3; ++k) recorded(c, KIT_ORGAN, b * 16, 0.0, 15.3, hold[b][k], 0.7, 0.10, (k - 1) * 0.35);
            recorded(c, KIT_ORGAN, b * 16, 0.0, 9.4, top[b][0], 0.62, 0.09, 0.1);
            recorded(c, KIT_ORGAN, b * 16 + 10, 0.0, 5.3, top[b][1], 0.62, 0.09, 0.1);
        }
        return 1;
    }
    case 43: { // Long Road: steel-string guitar, thumb walking under the fingers
        static const int thumb[4][4] = {{45, 52, 45, 52}, {41, 48, 41, 48}, {48, 43, 48, 43}, {43, 50, 43, 50}};
        static const int finger[4][5] = {{64, 60, 57, 64, 60}, {65, 60, 57, 65, 60}, {64, 60, 55, 67, 64}, {62, 57, 55, 67, 62}};
        static const int when[5] = {0, 3, 6, 10, 14};
        for (int b = 0; b < 4; ++b) {
            for (int i = 0; i < 4; ++i) recorded(c, KIT_STEEL_GUITAR, b * 16 + i * 4, 0.0, 3.8, thumb[b][i], (i & 1) ? 0.66 : 0.9, 0.06, -0.2);
            for (int i = 0; i < 5; ++i) recorded(c, KIT_STEEL_GUITAR, b * 16 + when[i], 0.004, 4.5, finger[b][i], i ? 0.62 : 0.75, 0.10, 0.25);
        }
        return 1;
    }
    case 44: { // Tin Roof: a thumb piano, two thumbs dropping notes like rain
        static const int note_of[16] = {0, -1, 2, 1, -1, 3, 0, -1, 1, -1, 3, 2, -1, 1, 2, -1};
        static const int set[4][4] = {{57, 64, 69, 72}, {53, 60, 69, 72}, {55, 64, 67, 76}, {55, 62, 67, 74}};
        for (int s = 0; s < 64; ++s) {
            const int k = note_of[s % 16];
            if (k >= 0) recorded(c, KIT_THUMB_PIANO, s, 0.0, 6.0, set[s / 16][k], (s % 16) == 0 ? 1.0 : k == 0 ? 0.85 : 0.60 + 0.05 * (s % 3), 0.2, k < 2 ? -0.35 : 0.35);
        }
        return 1;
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
        return echo(c, 6.0, 0.2, 0.10);
    }
    case 46: { // Shop Window: a small bright tune on the glockenspiel
        static const note n[] = {{0, 8, 76},  {2, 8, 79},  {4, 8, 84},  {8, 8, 79},  {12, 8, 76}, {14, 8, 79},
                                 {16, 8, 81}, {18, 8, 84}, {20, 8, 88}, {24, 8, 84}, {28, 8, 81},
                                 {32, 8, 79}, {34, 8, 84}, {36, 8, 88}, {40, 8, 91}, {44, 8, 88}, {46, 8, 84},
                                 {48, 8, 86}, {50, 8, 79}, {52, 8, 86}, {56, 8, 81}, {60, 8, 79}};
        for (int i = 0; i < 22; ++i)
            recorded(c, KIT_GLOCKENSPIEL, n[i].step, 0.0, n[i].steps, n[i].midi, (n[i].step & 7) == 0 ? 0.9 : 0.68, 0.5, (n[i].midi - 83) * 0.05);
        return 1;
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
        return 1;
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
        return echo(c, 6.0, 0.25, 0.10);
    }
    case 49: { // Hollow Log: slit drums talking over a shaker
        static const int high[] = {0, 3, 6, 11, 14, 16, 19, 22, 24, 27, 30}, low[] = {8, 10, 20, 26, 29};
        for (int i = 0; i < 11; ++i) either(c, HIT_LOG_HIGH, high[i], (high[i] & 7) == 0 ? 0.85 : 0.6, 0.25);
        for (int i = 0; i < 5; ++i) hit(c, HIT_LOG_LOW, low[i], i & 1 ? 0.6 : 0.8, -0.25);
        for (int s = 0; s < 32; s += 2) either(c, (s & 2) ? HIT_SHAKE_UP : HIT_SHAKE_DOWN, s, (s & 7) == 4 ? 0.22 : 0.13, 0.45);
        for (int s = 0; s < 32; s += 16) hit(c, HIT_TUMBA, s, 0.6, 0.0);
        hit(c, HIT_TUMBA, 23, 0.4, 0.0);
        return 1;
    }
    case 50: { // Paper Bag: shaker, cabasa and a few claps; nothing low, so it sits on top of any beat
        for (int s = 0; s < 32; ++s) {
            const double amp = (s & 3) == 0 ? 0.42 : (s & 1) ? 0.14 : 0.26;
            either(c, (s & 1) ? HIT_SHAKE_UP : HIT_SHAKE_DOWN, s, amp, -0.3);
        }
        for (int s = 2; s < 32; s += 4) hit(c, (s & 7) == 6 ? HIT_CABASA_ACCENT : HIT_CABASA, s, (s & 7) == 6 ? 0.42 : 0.28, 0.4);
        for (int s = 12; s < 32; s += 16) either(c, HIT_CLAP, s, 0.42, 0.0);
        either(c, HIT_CLAP, 31, 0.24, 0.1);
        for (int s = 6; s < 32; s += 16) either(c, HIT_TRIANGLE_SHUT, s, 0.12, 0.5);
        return 1;
    }
    case 51: { // Garden Gate: bongos rattling along with a tambourine and one low bell
        for (int b = 0; b < 32; b += 8) { // the old bongo pattern: every eighth, one low drum on the last beat
            static const double soft[8] = {0.62, 0, 0.30, 0.20, 0.50, 0, 0.30, 0};
            for (int i = 0; i < 6; ++i)
                if (soft[i] > 0.0) either(c, HIT_BONGO_HIGH, b + i, soft[i], 0.3);
            hit(c, HIT_BONGO_LOW, b + 6, 0.62, -0.3);
        }
        hit(c, HIT_BONGO_LOW, 29, 0.42, -0.3);
        hit(c, HIT_BONGO_LOW, 31, 0.50, -0.3);
        for (int s = 4; s < 32; s += 8) either(c, HIT_TAMBOURINE, s, 0.34, 0.5);
        for (int s = 2; s < 32; s += 4) either(c, HIT_TAMBOURINE, s, 0.12, 0.5);
        hit(c, HIT_AGOGO_LOW, 0, 0.12, -0.5);
        either(c, HIT_AGOGO_HIGH, 19, 0.09, -0.5);
        return 1;
    }
    case 52: { // Big Hands: cajon, congas and claps, heavy on the floor
        static const int low[] = {0, 7, 10, 16, 20, 26}, open[] = {6, 14, 22, 23, 30};
        for (int i = 0; i < 6; ++i) hit(c, HIT_CAJON_BASS, low[i], (low[i] & 15) ? 0.62 : 0.9, 0.0);
        for (int i = 0; i < 5; ++i) either(c, HIT_CONGA, open[i], i == 3 ? 0.36 : 0.58, 0.3);
        for (int s = 2; s < 32; s += 8) hit(c, HIT_CONGA_HEEL, s, 0.32, 0.3);
        for (int s = 3; s < 32; s += 16) hit(c, HIT_TUMBA, s, 0.50, -0.3);
        hit(c, HIT_TUMBA, 28, 0.62, -0.3);
        for (int s = 4; s < 32; s += 8) either(c, HIT_CLAP, s, 0.5, -0.1);
        for (int s = 12; s < 32; s += 16) hit(c, HIT_CAJON_SLAP, s, 0.46, 0.1);
        for (int s = 1; s < 32; s += 2) hit(c, HIT_CAJON_SOFT, s, 0.10 + 0.03 * (s % 3), 0.15);
        return 1;
    }
    case 53: { // Slow Curtain: a string section, one long chord to a bar
        static const int low[4] = {45, 41, 48, 43}, hold[4][2] = {{57, 64}, {57, 65}, {55, 64}, {55, 62}};
        static const int top[4][2] = {{72, 76}, {72, 69}, {67, 72}, {74, 69}};
        for (int b = 0; b < 4; ++b) {
            recorded(c, KIT_CELLO, b * 16, 0.0, 15.6, low[b], 0.75, 0.22, -0.3);
            for (int k = 0; k < 2; ++k) recorded(c, KIT_STRINGS, b * 16, 0.0, 15.6, hold[b][k], 0.62, 0.25, k ? 0.15 : -0.15);
            recorded(c, KIT_STRINGS, b * 16, 0.0, 9.8, top[b][0], 0.66, 0.2, 0.3);
            recorded(c, KIT_STRINGS, b * 16 + 10, 0.0, 5.8, top[b][1], 0.66, 0.2, 0.3);
        }
        return 1;
    }
    case 54: { // Tiptoe: the same section plucking, low note then chord
        static const int low[4][2] = {{45, 52}, {41, 48}, {48, 43}, {43, 50}};
        static const int chord[4][3] = {{57, 60, 64}, {57, 60, 65}, {55, 60, 64}, {55, 62, 67}};
        static const note top[] = {{7, 3, 69}, {14, 3, 72}, {23, 3, 72}, {30, 3, 76}, {39, 3, 79}, {46, 3, 76}, {55, 3, 74}, {60, 3, 72}, {62, 3, 67}};
        for (int b = 0; b < 4; ++b)
            for (int i = 0; i < 2; ++i) {
                recorded(c, KIT_STRINGS_PLUCKED, b * 16 + i * 8, 0.0, 5.0, low[b][i], i ? 0.8 : 1.0, 0.1, -0.25);
                for (int k = 0; k < 3; ++k) recorded(c, KIT_STRINGS_PLUCKED, b * 16 + i * 8 + 4, 0.004 * k, 3.0, chord[b][k], 0.5, 0.1, 0.1 * k);
            }
        for (int i = 0; i < 9; ++i) recorded(c, KIT_STRINGS_PLUCKED, top[i].step, 0.0, top[i].steps, top[i].midi, 0.72, 0.1, 0.35);
        return 1;
    }
    case 55: { // Letter Home: a solo cello, singing low
        static const note n[] = {{0, 6, 57},  {6, 2, 60},  {8, 8, 64},  {16, 6, 65}, {22, 2, 64}, {24, 8, 60},
                                 {32, 6, 64}, {38, 2, 67}, {40, 5, 64}, {45, 3, 60}, {48, 6, 62}, {54, 2, 64}, {56, 5, 62}, {61, 3, 60}};
        for (int i = 0; i < 14; ++i) recorded(c, KIT_CELLO, n[i].step, 0.0, n[i].steps, n[i].midi, n[i].steps > 4.0 ? 0.9 : 0.74, 0.12, 0.0);
        return 1;
    }
    case 56: { // High Window: a solo violin, in long breaths
        static const note n[] = {{0, 10, 76}, {10, 3, 74}, {13, 3, 72}, {16, 10, 69}, {26, 6, 72}, {32, 10, 79},
                                 {42, 3, 76}, {45, 3, 74}, {48, 8, 74}, {56, 5, 69},  {61, 3, 72}};
        for (int i = 0; i < 11; ++i) recorded(c, KIT_VIOLIN, n[i].step, 0.0, n[i].steps, n[i].midi, n[i].steps > 4.0 ? 0.9 : 0.72, 0.12, 0.1);
        return echo(c, 6.0, 0.2, 0.08);
    }
    case 57: { // Cat on the Stairs: plucked violin asks, plucked cello answers
        static const note ask[] = {{0, 2, 69},  {2, 1, 72},  {3, 3, 76},  {6, 2, 74},  {16, 2, 72}, {18, 1, 69}, {19, 3, 72}, {22, 2, 77},
                                   {32, 2, 76}, {34, 1, 79}, {35, 3, 76}, {38, 2, 72}, {48, 2, 74}, {50, 1, 69}, {51, 3, 74}, {54, 2, 79}};
        static const note say[] = {{8, 3, 45},  {11, 1, 52}, {12, 2, 57}, {14, 2, 52}, {24, 3, 41}, {27, 1, 48}, {28, 2, 53}, {30, 2, 48},
                                   {40, 3, 48}, {43, 1, 43}, {44, 2, 52}, {46, 2, 55}, {56, 3, 43}, {59, 1, 50}, {60, 2, 55}, {62, 2, 52}};
        for (int i = 0; i < 16; ++i) {
            recorded(c, KIT_VIOLIN_PLUCKED, ask[i].step, 0.0, ask[i].steps + 1.5, ask[i].midi, (i & 3) == 0 ? 0.9 : 0.74, 0.1, 0.3);
            recorded(c, KIT_CELLO_PLUCKED, say[i].step, 0.0, say[i].steps + 1.5, say[i].midi, (i & 3) == 0 ? 1.0 : 0.8, 0.1, -0.3);
        }
        for (int b = 0; b < 4; ++b) recorded(c, KIT_CELLO_PLUCKED, b * 16, 0.0, 7.0, (const int[]){45, 41, 48, 43}[b], 0.6, 0.15, -0.3);
        return 1;
    }
    case 58: { // Coat Stand: a plucked double bass, walking
        static const int walk[16] = {33, 40, 45, 40, 29, 36, 41, 38, 36, 43, 40, 36, 31, 38, 43, 33}, skips[] = {7, 23, 30, 39, 62};
        for (int i = 0; i < 16; ++i) recorded(c, KIT_DOUBLE_BASS, i * 4, 0.0, 3.7, walk[i], (i & 3) ? 0.84 : 1.0, 0.07, 0.0);
        for (int i = 0; i < 5; ++i) recorded(c, KIT_DOUBLE_BASS, skips[i], 0.0, 0.9, walk[skips[i] / 4], 0.52, 0.05, 0.0);
        return 1;
    }
    case 59: { // Bird Table: a flute, hopping about
        static const note n[] = {{0, 2, 76},  {2, 2, 79},  {4, 4, 76},  {8, 2, 72},  {10, 5, 74}, {18, 2, 72}, {20, 4, 69}, {24, 2, 72}, {26, 5, 76},
                                 {32, 2, 79}, {34, 2, 76}, {36, 4, 79}, {40, 5, 76}, {46, 2, 74}, {48, 3, 74}, {51, 3, 76}, {54, 2, 74}, {56, 5, 69}, {62, 2, 72}};
        for (int i = 0; i < 19; ++i) recorded(c, KIT_FLUTE, n[i].step, 0.0, n[i].steps - 0.2, n[i].midi, n[i].steps > 3.0 ? 0.88 : 0.72, 0.07, 0.15);
        return echo(c, 6.0, 0.25, 0.10);
    }
    case 60: { // Warm Kettle: a clarinet, low and round
        static const note n[] = {{0, 4, 57},  {4, 2, 60},  {6, 6, 64},  {12, 4, 62}, {16, 8, 60}, {24, 3, 57}, {27, 4, 53},
                                 {32, 4, 55}, {36, 2, 60}, {38, 6, 64}, {44, 4, 67}, {48, 6, 62}, {54, 2, 60}, {56, 6, 55}, {62, 2, 55}};
        for (int i = 0; i < 15; ++i) recorded(c, KIT_CLARINET, n[i].step, 0.0, n[i].steps - 0.1, n[i].midi, n[i].steps > 3.0 ? 0.9 : 0.74, 0.08, -0.1);
        return 1;
    }
    case 61: { // Weather Vane: an oboe, turning with the chords
        static const note n[] = {{0, 3, 69},  {3, 3, 72},  {6, 6, 76},  {12, 2, 74}, {14, 2, 72}, {16, 9, 72}, {26, 3, 69}, {29, 3, 72},
                                 {32, 3, 76}, {35, 3, 74}, {38, 6, 72}, {44, 4, 67}, {48, 9, 74}, {58, 2, 72}, {60, 4, 69}};
        for (int i = 0; i < 15; ++i) recorded(c, KIT_OBOE, n[i].step, 0.0, n[i].steps - 0.1, n[i].midi, n[i].steps > 4.0 ? 0.88 : 0.74, 0.08, 0.1);
        return 1;
    }
    case 62: { // Old Dog: a bassoon, short steps, in a good mood
        static const int line[4][8] = {{45, 0, 52, 45, 57, 0, 52, 48}, {41, 0, 48, 41, 53, 0, 48, 45}, {48, 0, 55, 48, 60, 0, 55, 52}, {43, 0, 50, 43, 55, 0, 50, 43}};
        for (int i = 0; i < 32; ++i)
            if (line[i / 8][i % 8])
                recorded(c, KIT_BASSOON, i * 2, 0.0, 2.6, line[i / 8][i % 8], (i & 7) == 0 ? 1.0 : (i & 3) == 0 ? 0.85 : 0.68, 0.08, -0.05);
        return 1;
    }
    case 63: { // Bus Shelter: flute over clarinet, long notes, waiting
        static const int over[4][2] = {{72, 76}, {69, 72}, {76, 72}, {74, 69}}, under[4][2] = {{64, 60}, {65, 60}, {67, 64}, {67, 62}};
        for (int b = 0; b < 4; ++b) {
            recorded(c, KIT_FLUTE, b * 16, 0.0, 9.8, over[b][0], 0.8, 0.14, 0.25);
            recorded(c, KIT_FLUTE, b * 16 + 10, 0.0, 5.7, over[b][1], 0.74, 0.14, 0.25);
            recorded(c, KIT_CLARINET, b * 16, 0.02, 7.8, under[b][0], 0.8, 0.14, -0.25);
            recorded(c, KIT_CLARINET, b * 16 + 8, 0.0, 7.7, under[b][1], 0.74, 0.14, -0.25);
        }
        return 1;
    }
    case 64: { // Pond Life: bassoon on the beat, clarinet off it
        static const int low[4][2] = {{45, 52}, {41, 48}, {48, 43}, {43, 50}}, high[4][2] = {{60, 64}, {60, 65}, {60, 64}, {62, 67}};
        static const note run[] = {{24, 2, 65}, {26, 2, 64}, {28, 2, 60}, {30, 2, 57}, {56, 2, 62}, {58, 2, 64}, {60, 2, 67}, {62, 2, 69}};
        for (int i = 0; i < 8; ++i) {
            recorded(c, KIT_BASSOON, i * 8, 0.0, 3.4, low[i / 2][i & 1], (i & 1) ? 0.8 : 1.0, 0.08, -0.2);
            if ((i & 3) != 3) // the clarinet has a run here instead
                for (int k = 0; k < 4; ++k) recorded(c, KIT_CLARINET, i * 8 + 4 + (k & 2), 0.0, 1.3, high[i / 2][k & 1], k < 2 ? 0.62 : 0.46, 0.05, 0.2);
            recorded(c, KIT_CLARINET, run[i].step, 0.0, 1.8, run[i].midi, 0.72, 0.06, 0.2);
        }
        return 1;
    }
    case 65: { // Sunday Hats: all four winds in little chords
        static const int set[4][4] = {{45, 57, 64, 72}, {41, 57, 65, 72}, {48, 60, 64, 76}, {43, 55, 62, 74}};
        static const rg_kit_instrument who[4] = {KIT_BASSOON, KIT_CLARINET, KIT_OBOE, KIT_FLUTE};
        static const struct { int step; double steps, amp; } beat[] = {{0, 3.2, 1.0}, {6, 1.5, .7}, {8, 4.8, .86}, {14, 1.6, .66}};
        for (int i = 0; i < 16; ++i)
            for (int k = 0; k < 4; ++k)
                recorded(c, who[k], i / 4 * 16 + beat[i % 4].step, 0.003 * k, beat[i % 4].steps, set[i / 4][k],
                         (k == 2 ? 0.42 : k == 0 ? 0.8 : 0.62) * beat[i % 4].amp, 0.09, (k - 1.5) * 0.3);
        return 1;
    }
    case 66: { // Silk Thread: a dan tranh, rippling, with two sweeps across the strings
        static const int set[4][5] = {{57, 64, 69, 72, 76}, {53, 60, 65, 69, 72}, {60, 64, 67, 72, 79}, {55, 62, 67, 69, 74}};
        static const int order[8] = {0, 2, 1, 3, 2, 4, 3, 2}, sweep[8] = {57, 60, 62, 64, 67, 69, 72, 74};
        for (int i = 0; i < 32; ++i) {
            const int k = order[i % 8];
            if (i % 16 < 14) recorded(c, KIT_ZITHER, i * 2, 0.0, k ? 6.0 : 12.0, set[i / 8][k], k == 0 ? 1.0 : k == 4 ? 0.84 : 0.62, 0.3, (k - 2) * 0.2);
        }
        for (int b = 28; b < 64; b += 32)
            for (int i = 0; i < 8; ++i) recorded(c, KIT_ZITHER, b, i * 0.5 * c->step / c->sr, 5.0, sweep[i], 0.36 + 0.05 * i, 0.3, -0.35 + 0.1 * i);
        return 1;
    }
    case 67: { // River Steps: a dan tranh tune over its own low strings
        static const note n[] = {{0, 3, 69},  {3, 1, 72},  {4, 2, 74},  {6, 6, 76},  {12, 2, 79}, {14, 2, 76}, {16, 6, 72}, {22, 2, 74}, {24, 2, 72}, {26, 2, 69}, {28, 4, 67},
                                 {32, 3, 76}, {35, 1, 79}, {36, 2, 81}, {38, 6, 79}, {44, 2, 76}, {46, 2, 74}, {48, 3, 74}, {51, 1, 76}, {52, 2, 74}, {54, 6, 69}, {60, 2, 67}, {62, 2, 64}};
        static const int low[4][2] = {{57, 52}, {53, 48}, {48, 55}, {55, 50}};
        for (int i = 0; i < 23; ++i) recorded(c, KIT_ZITHER, n[i].step, 0.0, n[i].steps + 3.0, n[i].midi, n[i].steps > 2.0 ? 0.95 : 0.74, 0.3, 0.15);
        for (int i = 0; i < 8; ++i) recorded(c, KIT_ZITHER, i * 8, 0.0, 8.0, low[i / 2][i & 1], (i & 1) ? 0.5 : 0.68, 0.3, -0.3);
        return echo(c, 6.0, 0.25, 0.12);
    }
    case 68: { // Night Ferry: frame drums and slit drums, slow as water
        static const int logs[] = {4, 7, 14, 20, 23, 28, 30};
        for (int s = 0; s < 32; s += 16) hit(c, HIT_FRAME_LOW, s, 0.95, -0.1);
        hit(c, HIT_FRAME_LOW, 11, 0.55, -0.1);
        hit(c, HIT_FRAME_LOW, 26, 0.65, -0.1);
        for (int s = 6; s < 32; s += 16) hit(c, HIT_FRAME_HIGH, s, 0.5, 0.2);
        for (int s = 12; s < 32; s += 16) hit(c, HIT_FRAME_SHUT, s, 0.45, 0.2);
        for (int i = 0; i < 7; ++i) {
            if (i % 3 == 2) hit(c, HIT_LOG_LOW, logs[i], 0.5, -0.35);
            else either(c, HIT_LOG_HIGH, logs[i], 0.42, 0.4);
        }
        for (int s = 0; s < 32; s += 4) either(c, (s & 4) ? HIT_SHAKE_UP : HIT_SHAKE_DOWN, s, 0.12, 0.5);
        return 1;
    }
    case 69: { // Far Market: a quick darbuka with claps
        for (int b = 0; b < 32; b += 8) {
            hit(c, HIT_DARBUKA_DOUM, b, b ? 0.72 : 0.9, 0.0);
            hit(c, HIT_DARBUKA_KA, b + 3, 0.34, 0.2);
            hit(c, HIT_DARBUKA_DOUM, b + 4, 0.62, 0.0);
            hit(c, HIT_DARBUKA_TEK, b + 6, 0.5, 0.2);
            if (b & 8) hit(c, HIT_DARBUKA_KA, b + 7, 0.26, 0.2);
            else hit(c, HIT_DARBUKA_KA, b + 2, 0.18, 0.2);
        }
        for (int s = 12; s < 32; s += 16) either(c, HIT_CLAP, s, 0.34, -0.35);
        either(c, HIT_CLAP, 14, 0.24, -0.35);
        for (int i = 0; i < 3; ++i) hit(c, HIT_DARBUKA_TEK, 29 + i, 0.26 + 0.06 * i, 0.2);
        for (int s = 0; s < 32; s += 2) either(c, HIT_TAMBOURINE, s, (s & 3) ? 0.16 : 0.08, 0.5);
        return 1;
    }
    case 70: { // Two Villages: thumb piano and balafon, filling each other's gaps
        static const int set[4][4] = {{57, 64, 69, 72}, {53, 60, 65, 69}, {55, 60, 64, 72}, {55, 62, 67, 69}};
        static const note n[] = {{3, 1, 76},  {5, 1, 72},  {7, 1, 74},  {10, 1, 69}, {13, 1, 72}, {19, 1, 72}, {21, 1, 69}, {23, 1, 72}, {26, 1, 77}, {29, 1, 76},
                                 {35, 1, 79}, {37, 1, 76}, {39, 1, 74}, {42, 1, 72}, {45, 1, 76}, {51, 1, 74}, {53, 1, 79}, {55, 1, 74}, {58, 1, 69}, {61, 1, 67}};
        static const int order[8] = {0, 2, 1, 3, 0, 1, 2, 1};
        for (int i = 0; i < 32; ++i)
            recorded(c, KIT_THUMB_PIANO, i * 2, 0.0, 5.0, set[i / 8][order[i % 8]], (i & 3) == 0 ? 0.95 : 0.6, 0.2, -0.35);
        for (int i = 0; i < 20; ++i) recorded(c, KIT_BALAFON, n[i].step, 0.0, 5.0, n[i].midi, i % 5 == 3 ? 0.72 : 0.56, 0.12, 0.35);
        return 1;
    }
    case 71: { // Back Porch: a cross stick and a kick that takes its time
        static const part p[] = {
            {HIT_KICK, 0, 1.0f, 0.0f, 0, "X... .... X.x. .... X... ..x. X... ...."},
            {HIT_CROSS_STICK, 0, 0.5f, 0.1f, 0, ".... X... .... X... .... X... .... X.o."},
            {HIT_SOFT_HAT, 1, 0.2f, 0.3f, 0, "X.o. X.o. X.o. X.o. X.o. X.o. X.o. X..."},
            {HIT_HALF_HAT, 0, 0.2f, 0.3f, 2, ".... .... .... .... .... .... .... ..X."}};
        play_parts(c, p, 4);
        return 1;
    }
    case 72: { // Long Way Round: a kick on every beat and a foot on the hat between
        static const part p[] = {
            {HIT_KICK, 0, 1.0f, 0.0f, 0, "X... x... X... x... X... x... X... x..x"},
            {HIT_PEDAL_HAT, 0, 0.3f, 0.3f, 0, "..X. ..X. ..X. ..X. ..X. ..X. ..X. ..X."},
            {HIT_SNARE, 1, 0.6f, 0.05f, 0, ".... X... .... X... .... X... .... X..."},
            {HIT_GHOST, 1, 0.25f, 0.05f, 0, ".... .... ..x. ...o .... ...o ..x. ..x."},
            {HIT_SOFT_HAT, 1, 0.13f, 0.3f, 0, "X... X... X... X... X... X... X... X..."}};
        play_parts(c, p, 5);
        return 1;
    }
    case 73: { // Bin Day: a tumbling break
        static const part p[] = {
            {HIT_KICK, 0, 1.0f, 0.0f, 0, "X.X. .... ..x. .... X.X. .... ..X. ...."},
            {HIT_SNARE, 1, 0.64f, 0.05f, 0, ".... X... .... X... .... X... .... ..X."},
            {HIT_GHOST, 1, 0.28f, 0.05f, 0, ".... ...x .x.. ...x .... ...x .x.. x..x"},
            {HIT_HAT, 1, 0.2f, 0.3f, 0, "X.x. X.x. X.x. X.x. X.x. X.x. X.x. X..."}};
        play_parts(c, p, 4);
        return 1;
    }
    case 74: { // Wet Pavement: half as fast as it seems, with a shuffle
        static const part p[] = {
            {HIT_KICK, 0, 1.0f, 0.0f, 0, "X... .... ...x .... X..x .... ..x. ...."},
            {HIT_SNARE, 1, 0.68f, 0.05f, 0, ".... .... X... .... .... .... X... ...."},
            {HIT_GHOST, 1, 0.24f, 0.05f, 0, "...x ...o ...x ..x. ...x ..o. ...x ..xo"},
            {HIT_SOFT_HAT, 1, 0.24f, 0.3f, 0, "X..o x..o X..o x..o X..o x..o X..o x..o"}};
        play_parts(c, p, 4);
        return 1;
    }
    case 75: { // Spare Room: soft kick and a stick on the rim, as in Rio
        static const part p[] = {
            {HIT_SOFT_KICK, 0, 0.95f, 0.0f, 0, "X..x X..x X..x X..x X..x X..x X..x X..x"},
            {HIT_CROSS_STICK, 0, 0.46f, 0.15f, 0, "X..X ..X. ..X. .X.. X..X ..X. ..X. .X.."},
            {HIT_SOFT_HAT, 1, 0.17f, 0.3f, 0, "X.xo X.xo X.xo X.xo X.xo X.xo X.xo X.xo"}};
        play_parts(c, p, 3);
        return 1;
    }
    case 76: { // Bus Lane: the snare on every single beat
        static const part p[] = {
            {HIT_KICK, 0, 1.0f, 0.0f, 0, "X.x. ..x. X... ..x. X.x. ..x. X..x ..x."},
            {HIT_SNARE, 1, 0.55f, 0.05f, 0, "x... X... x... X... x... X... x... X.x."},
            {HIT_TAMBOURINE, 1, 0.24f, -0.4f, 0, ".... X... .... X... .... X... .... X..."},
            {HIT_HAT, 1, 0.19f, 0.3f, 0, "X.x. X.x. X.x. X.x. X.x. X.x. X.x. X.x."}};
        play_parts(c, p, 4);
        return 1;
    }
    case 77: { // Grey Squirrel: quick hats, with the kick darting in between
        static const part p[] = {
            {HIT_KICK, 0, 1.0f, 0.0f, 0, "X..x ..x. ..X. .x.. X..x ..x. ..X. ...."},
            {HIT_SNARE, 1, 0.62f, 0.05f, 0, ".... X... .... X... .... X... .... X..x"},
            {HIT_GHOST, 1, 0.24f, 0.05f, 0, ".... ...x .x.. ...x .... ...x .x.. ..x."},
            {HIT_SOFT_HAT, 1, 0.24f, 0.3f, 0, "XoxoXoxoXo..XoxoXoxoXoxoXoxoXo.."},
            {HIT_OPEN_HAT, 0, 0.17f, 0.3f, 2, ".... .... ..X. .... .... .... .... ..X."}};
        play_parts(c, p, 5);
        return 1;
    }
    case 78: { // Tea Break: almost nothing, in the right places
        static const part p[] = {
            {HIT_KICK, 0, 1.0f, 0.0f, 0, "X... .... ..x. .... X... .... ..x. ...."},
            {HIT_CROSS_STICK, 0, 0.48f, 0.1f, 0, ".... X... .... X... .... X... .... X..."},
            {HIT_SOFT_HAT, 1, 0.2f, 0.3f, 0, "..X. ..X. ..X. ..X. ..X. ..X. ..X. ..Xo"}};
        play_parts(c, p, 3);
        return 1;
    }
    case 79: { // Church Hall: a train going by, on a snare
        static const part p[] = {
            {HIT_SOFT_KICK, 0, 0.9f, 0.0f, 0, "X... x... X... x... X... x... X... x..."},
            {HIT_GHOST, 1, 0.34f, 0.05f, 0, "x.ox x.ox x.ox x.ox x.ox x.ox x.ox xxox"},
            {HIT_SNARE, 1, 0.4f, 0.05f, 0, "..X. ..X. ..X. ..X. ..X. ..X. ..X. ..X."},
            {HIT_PEDAL_HAT, 0, 0.18f, 0.3f, 0, ".... X... .... X... .... X... .... X..."}};
        play_parts(c, p, 4);
        return 1;
    }
    case 80: { // Two Left Feet: nothing on one, everything on three
        static const part p[] = {
            {HIT_KICK, 0, 1.0f, 0.0f, 0, ".... .... X... .... .... .... X... ..x."},
            {HIT_CROSS_STICK, 0, 0.52f, 0.1f, 0, ".... .... X... ..o. ...o .... X... ...."},
            {HIT_HAT, 1, 0.2f, 0.3f, 0, "X..x X..x X..x X..x X..x X..x X..x X..."},
            {HIT_OPEN_HAT, 0, 0.16f, 0.3f, 2, ".... .... .... .... .... .... .... ..X."}};
        play_parts(c, p, 4);
        return 1;
    }
    case 81: { // Loose Change: three, three, two
        static const part p[] = {
            {HIT_KICK, 0, 1.0f, 0.0f, 0, "X..x ..x. X..x ..x. X..x ..x. X..x ..x."},
            {HIT_SNARE, 1, 0.55f, 0.05f, 0, ".... X... .... X..o .... X... .... X..."},
            {HIT_CLAP, 1, 0.34f, -0.15f, 0, ".... .... .... X... .... .... .... X..."},
            {HIT_SOFT_HAT, 1, 0.2f, 0.3f, 0, "X.x. X.x. X.x. X.x. X.x. X.x. X.x. X.xo"}};
        play_parts(c, p, 4);
        return 1;
    }
    case 82: { // Attic Stairs: toms going up and down behind a snare
        static const part p[] = {
            {HIT_KICK, 0, 0.95f, 0.0f, 0, "X... .... X... .... X... .... X... ...."},
            {HIT_LOW_TOM, 0, 0.62f, -0.25f, 0, "...x ..x. ...x .... ...x ..x. ...x ...."},
            {HIT_HIGH_TOM, 0, 0.5f, 0.25f, 0, ".... .... .... ..x. .... .... .... .xxx"},
            {HIT_SNARE, 1, 0.55f, 0.05f, 0, ".... X... .... X... .... X... .... X..."},
            {HIT_SOFT_HAT, 1, 0.14f, 0.35f, 0, "X... X... X... X... X... X... X... X..."}};
        play_parts(c, p, 5);
        return 1;
    }
    case 83: { // Ride Out: the bell of a ride cymbal
        static const part p[] = {
            {HIT_KICK, 0, 1.0f, 0.0f, 0, "X... ..x. X..x .... X... ..x. X... ...."},
            {HIT_SNARE, 1, 0.62f, 0.05f, 0, ".... X... .... X... .... X... .... X..."},
            {HIT_RIDE, 1, 0.17f, 0.35f, 0, "..X. ..X. ..X. ..X. ..X. ..X. ..X. ..X."},
            {HIT_RIDE_BELL, 0, 0.15f, 0.35f, 0, "X... x... X... x... X... x... X... x..."},
            {HIT_GHOST, 1, 0.22f, 0.05f, 0, ".... .... .x.. .... .... ...x .... ..xo"}};
        play_parts(c, p, 5);
        return 1;
    }
    case 84: { // Hollow Square: a small marching band, turning a corner
        static const part p[] = {
            {HIT_SNARE, 1, 0.5f, 0.05f, 0, "X... x... X... x... X... x... X.x. X..."},
            {HIT_GHOST, 1, 0.4f, 0.05f, 0, "..xx ..xx ..xx ..x. ..xx ..xx .x.x ..xx"},
            {HIT_KICK, 0, 1.0f, 0.0f, 0, "X... .... X... .... X... .... X... ...."},
            {HIT_PEDAL_HAT, 0, 0.26f, 0.3f, 0, ".... X... .... X... .... X... .... X..."}};
        play_parts(c, p, 4);
        return 1;
    }
    case 85: { // Second Line: a street parade with a limp
        static const part p[] = {
            {HIT_KICK, 0, 1.0f, 0.0f, 0, "X..x ..X. .... x... X..x ..X. .... x..."},
            {HIT_SNARE, 1, 0.46f, 0.05f, 0, "x..x ..x. X..x .... x..x ..x. X.xx ...."},
            {HIT_GHOST, 1, 0.28f, 0.05f, 0, ".xo. xo.x .x.. oxox .xo. xo.x .... oxox"},
            {HIT_PEDAL_HAT, 0, 0.24f, 0.3f, 0, ".... X... .... X... .... X... .... X..."},
            {HIT_COWBELL, 1, 0.1f, -0.4f, 0, "X..X ..X. ..X. X... X..X ..X. ..X. X..."}};
        play_parts(c, p, 5);
        return 1;
    }
    case 86: { // Cold Tap: slow drips and one big snare
        static const part p[] = {
            {HIT_KICK, 0, 1.0f, 0.0f, 0, "X... .... .... ...x X... .... ..x. ...."},
            {HIT_SNARE, 1, 0.7f, 0.05f, 0, ".... .... X... .... .... .... X... ...."},
            {HIT_HALF_HAT, 0, 0.18f, 0.3f, 3, "X... x... X... x... X... x... X... x..."}};
        play_parts(c, p, 3);
        return 1;
    }
    case 87: { // Ice Cream Van: a tambourine where the snare would be
        static const part p[] = {
            {HIT_KICK, 0, 1.0f, 0.0f, 0, "X... ..x. X... .... X... ..x. X..x ...."},
            {HIT_TAMBOURINE, 1, 0.5f, -0.2f, 0, ".... X..o .... X..o .... X..o .... X.x."},
            {HIT_SOFT_HAT, 1, 0.18f, 0.3f, 0, "X.x. X.x. X.x. X.x. X.x. X.x. X.x. X.x."},
            {HIT_CROSS_STICK, 0, 0.34f, 0.1f, 0, ".... .... ..x. .... .... .... ..x. ...x"}};
        play_parts(c, p, 4);
        return 1;
    }
    case 88: { // Pinball: bouncing off everything
        static const part p[] = {
            {HIT_KICK, 0, 1.0f, 0.0f, 0, "X..X ..X. ..x. x... X..X ..X. ...x .x.."},
            {HIT_SNARE, 1, 0.6f, 0.05f, 0, ".... X... .... X.x. .... X... .... X.x."},
            {HIT_SOFT_HAT, 1, 0.2f, 0.3f, 0, "XoxoXo..XoxoXoxoXoxoXo..XoxoXoxo"},
            {HIT_OPEN_HAT, 0, 0.17f, 0.3f, 2, ".... ..X. .... .... .... ..X. .... ...."}};
        play_parts(c, p, 4);
        return 1;
    }
    case 89: { // Old Engine: a low tom turning over, and over
        static const part p[] = {
            {HIT_LOW_TOM, 0, 0.6f, -0.15f, 0, "X.x. x.x. X.x. x.x. X.x. x.x. X.x. x.xx"},
            {HIT_SNARE, 1, 0.58f, 0.05f, 0, ".... X... .... X... .... X... .... X..."},
            {HIT_KICK, 0, 1.0f, 0.0f, 0, "X... .... X.x. .... X... .... X.x. ...."}};
        play_parts(c, p, 3);
        return 1;
    }
    case 90: { // Flat Cap: a jazz ride with the kick barely touched
        static const part p[] = {
            {HIT_RIDE, 1, 0.27f, 0.3f, 0, "X... X..x X... X..x X... X..x X... X..x"},
            {HIT_PEDAL_HAT, 0, 0.34f, 0.3f, 0, ".... X... .... X... .... X... .... X..."},
            {HIT_SOFT_KICK, 0, 0.72f, 0.0f, 0, "X... ..o. ..o. .... X... .... x..o ...."},
            {HIT_CROSS_STICK, 0, 0.34f, 0.1f, 0, ".... ...o .... x... ..o. .... .... x..."},
            {HIT_GHOST, 1, 0.24f, 0.05f, 0, ".... .... ..x. .... .... ...x ...o ..x."}};
        play_parts(c, p, 5);
        return 1;
    }
    case 91: { // Last Orders: claps, and one clumsy fill at the end
        static const part p[] = {
            {HIT_KICK, 0, 1.0f, 0.0f, 0, "X... ..X. ..x. .... X... ..X. ..x. ...."},
            {HIT_CLAP, 1, 0.48f, -0.1f, 0, ".... X... .... X... .... X... .... ...."},
            {HIT_SOFT_HAT, 1, 0.2f, 0.3f, 0, "..X. ..X. ..X. ..X. ..X. ..X. ..X. ...."},
            {HIT_SNARE, 1, 0.5f, 0.05f, 0, ".... .... .... .... .... .... .... oxXX"},
            {HIT_LOW_TOM, 0, 0.4f, -0.2f, 0, ".... .... .... .... .... .... ...x ...."}};
        play_parts(c, p, 5);
        return 1;
    }
    case 92: { // Kitchen Waltz: one, and two, and three
        static const part p[] = {
            {HIT_KICK, 0, 1.0f, 0.0f, 0, "X... .... ..x. X... .... ...."},
            {HIT_CROSS_STICK, 0, 0.46f, 0.1f, 0, ".... X... X... .... X... X..o"},
            {HIT_SOFT_HAT, 1, 0.19f, 0.3f, 0, "X.x. X.x. X.x. X.x. X.x. X.x."}};
        play_parts(c, p, 3);
        return 1;
    }
    case 93: { // Paper Hat: a straight three with a snare on two
        static const part p[] = {
            {HIT_KICK, 0, 1.0f, 0.0f, 0, "X... .... x... X... ..x. ...."},
            {HIT_SNARE, 1, 0.58f, 0.05f, 0, ".... X... .... .... X... ..x."},
            {HIT_GHOST, 1, 0.24f, 0.05f, 0, ".... ...x ..x. .... ...x ...o"},
            {HIT_HAT, 1, 0.2f, 0.3f, 0, "X.x. X.x. X.x. X.x. X.x. X..."}};
        play_parts(c, p, 4);
        return 1;
    }
    case 94: { // Six Steps: six quick ones, in two threes
        static const part p[] = {
            {HIT_KICK, 0, 1.0f, 0.0f, 0, "X... ..o. ..x. X... ..o. ...."},
            {HIT_SNARE, 1, 0.62f, 0.05f, 0, ".... ..X. .... .... ..X. ...."},
            {HIT_SOFT_HAT, 1, 0.22f, 0.3f, 0, "X.o. o.X. o.o. X.o. o.X. o.o."},
            {HIT_OPEN_HAT, 0, 0.14f, 0.3f, 2, ".... .... .... .... .... ..X."}};
        play_parts(c, p, 4);
        return 1;
    }
    case 95: { // Turnstile: a ride cymbal that keeps going round
        static const part p[] = {
            {HIT_RIDE, 1, 0.25f, 0.3f, 0, "X... X..x X... X... X..x X..."},
            {HIT_KICK, 0, 1.0f, 0.0f, 0, "X... .... ..x. ..x. .... ...."},
            {HIT_PEDAL_HAT, 0, 0.32f, 0.3f, 0, ".... X... .... .... X... ...."},
            {HIT_CROSS_STICK, 0, 0.4f, 0.1f, 0, ".... .... X... .... ...x X..."}};
        play_parts(c, p, 4);
        return 1;
    }
    case 96: { // Slow Turn: two bars to one breath
        static const part p[] = {
            {HIT_KICK, 0, 1.0f, 0.0f, 0, "X... .... .... ..x. .... ...."},
            {HIT_SNARE, 1, 0.66f, 0.05f, 0, ".... .... .... X... .... ...."},
            {HIT_HALF_HAT, 0, 0.17f, 0.3f, 3, "X... x... x... X... x... x..."},
            {HIT_GHOST, 1, 0.22f, 0.05f, 0, ".... .... ..x. .... ..x. ..xo"}};
        play_parts(c, p, 4);
        return 1;
    }
    case 97: { // Fairground: toms and a bell, going up and down
        static const part p[] = {
            {HIT_LOW_TOM, 0, 0.72f, -0.25f, 0, "X... .... .... X... .... ...."},
            {HIT_HIGH_TOM, 0, 0.52f, 0.25f, 0, ".... x... x... .... x... x.x."},
            {HIT_KICK, 0, 0.85f, 0.0f, 0, "X... .... .... x... .... ...."},
            {HIT_RIDE_BELL, 0, 0.13f, 0.35f, 0, "X... X... X... X... X... X..."},
            {HIT_SOFT_HAT, 1, 0.15f, 0.3f, 0, "..X. ..X. ..X. ..X. ..X. ..X."}};
        play_parts(c, p, 5);
        return 1;
    }
    case 98: { // Teaspoons: woodblocks, a triangle and a quiet shaker
        static const part p[] = {
            {HIT_BLOCK_LOW, 1, 0.5f, -0.3f, 0, "X... .... .... X... .... ...."},
            {HIT_BLOCK_HIGH, 1, 0.36f, 0.3f, 0, ".... X.x. X... .... X.x. X.xx"},
            {HIT_TRIANGLE_SHUT, 1, 0.18f, 0.5f, 0, "..X. ..X. ..X. ..X. ..X. ..X."},
            {HIT_TRIANGLE, 0, 0.13f, 0.5f, 0, "X... .... .... .... .... ...."},
            {HIT_SHAKE_DOWN, 1, 0.16f, 0.0f, 0, "X.x. X.x. X.x. X.x. X.x. X.x."}};
        play_parts(c, p, 5);
        return 1;
    }
    case 99: { // Three Pegs: a low conga, and two smaller ones answering
        static const part p[] = {
            {HIT_TUMBA, 0, 0.8f, -0.3f, 0, "X... .... .... X... .... ...x"},
            {HIT_CONGA, 1, 0.56f, 0.25f, 0, ".... x..x x... .... x..x x.x."},
            {HIT_CONGA_HEEL, 0, 0.3f, 0.25f, 0, "..x. ..x. ..x. ..x. ..x. ...."},
            {HIT_BONGO_HIGH, 1, 0.3f, 0.5f, 0, ".... .... ..x. .... .... .x.."},
            {HIT_CABASA, 1, 0.2f, -0.5f, 0, "X.o. x.o. x.o. X.o. x.o. x.o."}};
        play_parts(c, p, 5);
        return 1;
    }
    case 100: { // Umbrella Stand: cajon and claps
        static const part p[] = {
            {HIT_CAJON_BASS, 0, 0.9f, 0.0f, 0, "X... .... ..x. X... .... ...."},
            {HIT_CAJON_SLAP, 0, 0.5f, 0.1f, 0, ".... X... .... .... X... ...."},
            {HIT_CAJON_SOFT, 0, 0.16f, 0.15f, 0, ".xx. .xx. .xx. .xx. .xx. .xxx"},
            {HIT_CLAP, 1, 0.4f, -0.1f, 0, ".... .... X... .... .... X..."},
            {HIT_TAMBOURINE, 1, 0.18f, 0.5f, 0, "X.x. X.x. X.x. X.x. X.x. X.x."}};
        play_parts(c, p, 5);
        return 1;
    }
    case 101: { // Salt Road: darbuka and frame drums, three steps at a time
        static const part p[] = {
            {HIT_DARBUKA_DOUM, 0, 0.9f, 0.0f, 0, "X... .... ..x. X..x .... ...."},
            {HIT_DARBUKA_TEK, 0, 0.5f, 0.25f, 0, ".... X..x X... .... X... X.x."},
            {HIT_DARBUKA_KA, 0, 0.26f, -0.25f, 0, "..x. ..x. ...x .... ..x. ..xx"},
            {HIT_FRAME_LOW, 0, 0.66f, -0.2f, 0, "X... .... .... X... .... ...."},
            {HIT_FRAME_SHUT, 0, 0.3f, 0.4f, 0, ".... x... x... .... x... x..."}};
        play_parts(c, p, 5);
        return 1;
    }
    case 102: { // Dry Well: a balafon in three, two hands
        static const int set[4][6] = {{45, 57, 64, 69, 64, 57}, {53, 60, 65, 69, 65, 60}, {48, 55, 64, 67, 64, 60}, {55, 62, 67, 69, 67, 62}};
        for (int i = 0; i < 24; ++i) {
            recorded(c, KIT_BALAFON, i * 2, 0.0, 4.0, set[i / 6][i % 6] + (set[i / 6][i % 6] < 57 ? 12 : 0), i % 6 == 0 ? 1.0 : 0.66, 0.1, -0.3);
            if (i % 6 == 2 || i % 6 == 5) recorded(c, KIT_BALAFON, i * 2 + 1, 0.0, 4.0, set[i / 6][3] + (i % 6 == 5 ? 3 * (i / 6 == 0) : 0), 0.5, 0.1, 0.35);
        }
        return 1;
    }
    case 103: { // Thumb Tack: a thumb piano, round and round
        static const int set[4][4] = {{57, 64, 69, 72}, {53, 60, 69, 72}, {55, 64, 67, 72}, {55, 62, 67, 74}}, order[6] = {0, 2, 1, 3, 2, 1};
        for (int i = 0; i < 24; ++i) recorded(c, KIT_THUMB_PIANO, i * 2, 0.0, 7.0, set[i / 6][order[i % 6]], i % 6 == 0 ? 1.0 : i % 6 == 3 ? 0.8 : 0.58, 0.2, order[i % 6] < 2 ? -0.35 : 0.35);
        for (int b = 1; b < 4; b += 2) recorded(c, KIT_THUMB_PIANO, b * 12 + 9, 0.0, 4.0, b == 1 ? 76 : 69, 0.5, 0.2, 0.4);
        return 1;
    }
    case 104: { // Canal Boat: finger bass, one long note and two short
        static const int line[4][3] = {{33, 40, 45}, {29, 36, 41}, {36, 43, 40}, {31, 38, 43}};
        for (int b = 0; b < 4; ++b)
            for (int k = 0; k < 3; ++k) recorded(c, KIT_BASS, b * 12 + k * 4, 0.0, k ? 2.2 : 3.6, line[b][k], k ? 0.72 : 1.0, 0.06, 0.0);
        recorded(c, KIT_BASS, 22, 0.0, 1.6, 33, 0.6, 0.05, 0.0);
        recorded(c, KIT_BASS, 46, 0.0, 1.6, 31, 0.6, 0.05, 0.0);
        return 1;
    }
    case 105: { // Wheelbarrow: picked bass, six to a bar
        static const int line[4][6] = {{33, 33, 40, 33, 43, 40}, {29, 29, 36, 29, 41, 36}, {36, 36, 43, 36, 40, 38}, {31, 31, 38, 31, 43, 38}};
        for (int i = 0; i < 24; ++i) recorded(c, KIT_PICK_BASS, i * 2, 0.0, 1.5, line[i / 6][i % 6], i % 6 == 0 ? 1.0 : (i & 1) ? 0.66 : 0.8, 0.04, 0.0);
        return 1;
    }
    case 106: { // Long Mooring: mellow bass, one note to a bar and a step into the next
        static const int line[4][2] = {{33, 31}, {29, 33}, {36, 33}, {31, 31}};
        for (int b = 0; b < 4; ++b) {
            recorded(c, KIT_VINTAGE_BASS, b * 12, 0.0, 8.6, line[b][0], 1.0, 0.12, 0.0);
            recorded(c, KIT_VINTAGE_BASS, b * 12 + 10, 0.0, 1.7, line[b][1], 0.68, 0.08, 0.0);
        }
        return 1;
    }
    case 107: { // Coal Cellar: low upright piano, in three
        static const int line[4][3] = {{33, 45, 40}, {29, 41, 36}, {36, 48, 43}, {31, 43, 38}};
        for (int b = 0; b < 4; ++b)
            for (int k = 0; k < 3; ++k) recorded(c, KIT_PIANO_FIRM, b * 12 + k * 4, 0.0, k ? 3.4 : 5.0, line[b][k], k ? 0.7 : 1.0, 0.14, -0.1);
        return 1;
    }
    case 108: { // Music Lesson: piano, left hand on one, right hand on two and three
        static const int low[4] = {45, 41, 48, 43};
        for (int b = 0; b < 4; ++b) {
            recorded(c, KIT_PIANO_FIRM, b * 12, 0.0, 4.4, low[b], 0.85, 0.2, -0.35);
            for (int k = 0; k < 4; ++k) {
                recorded(c, KIT_PIANO_SOFT, b * 12 + 4, 0.006 * k, 2.6, k_chords[b][k], 0.62, 0.16, (k - 1) * 0.2);
                recorded(c, KIT_PIANO_SOFT, b * 12 + 8, 0.006 * k, 2.6, k_chords[b][k], 0.54, 0.16, (k - 1) * 0.2);
            }
        }
        return 1;
    }
    case 109: { // Balcony: nylon guitar, six notes to a bar
        static const int finger[6] = {0, 1, 2, 3, 2, 1};
        for (int i = 0; i < 24; ++i) {
            const int k = finger[i % 6];
            recorded(c, KIT_GUITAR, i * 2, 0.0, i % 6 ? 5.0 : 10.0, k_chords[i / 6][k], i % 6 ? 0.64 + 0.05 * (i % 3) : 1.0, 0.15, (k - 1.5) * 0.25);
        }
        return 1;
    }
    case 110: { // Side Chapel: the little organ, in three
        static const int hold[4][3] = {{57, 60, 64}, {53, 57, 60}, {55, 60, 64}, {55, 57, 62}}, top[4][3] = {{69, 72, 69}, {65, 67, 69}, {67, 64, 67}, {69, 67, 62}};
        for (int b = 0; b < 4; ++b)
            for (int k = 0; k < 3; ++k) {
                recorded(c, KIT_ORGAN, b * 12, 0.0, 11.4, hold[b][k], 0.68, 0.10, (k - 1) * 0.35);
                recorded(c, KIT_ORGAN, b * 12 + k * 4, 0.0, 3.6, top[b][k], 0.58, 0.08, 0.1);
            }
        return 1;
    }
    case 111: { // Caravan Step: steel-string guitar, one stroke down and two up
        static const struct { int step, up; double steps, amp; } strokes[] = {{0, 0, 4, 1.0}, {4, 1, 2.5, .62}, {8, 1, 2, .56}, {10, 0, 2, .46}};
        for (int b = 0; b < 4; ++b)
            for (int i = 0; i < 4; ++i)
                for (int s = strokes[i].up ? 2 : 0; s < 6; ++s)
                    if (k_strings[b][s])
                        recorded(c, KIT_STEEL_GUITAR, b * 12 + strokes[i].step, strokes[i].up ? 0.007 * (5 - s) : 0.011 * s, strokes[i].steps,
                                 k_strings[b][s], strokes[i].amp * (s < 2 ? 0.8 : 0.62), 0.05, (s - 2.5) * 0.14);
        return 1;
    }
    case 112: { // Bandstand: a vibraphone tune for a slow dance
        static const note n[] = {{0, 7, 76}, {8, 3.5, 72}, {12, 7, 69}, {20, 3.5, 72}, {24, 3.5, 76}, {28, 3.5, 79}, {32, 3.5, 76}, {36, 7, 74}, {44, 3.5, 69}};
        for (int i = 0; i < 9; ++i) recorded(c, KIT_VIBES, n[i].step, 0.0, n[i].steps + 2.0, n[i].midi, n[i].steps > 4 ? 0.9 : 0.72, 0.4, 0.1);
        return echo(c, 4.0, 0.2, 0.10);
    }
    case 113: { // Stilts: a marimba hopping in threes
        static const note n[] = {{0, 2, 69},  {2, 2, 72},  {4, 3, 76},  {8, 3, 72},  {12, 2, 65}, {14, 2, 69}, {16, 3, 72}, {20, 2, 74}, {22, 2, 72},
                                 {24, 2, 67}, {26, 2, 72}, {28, 3, 76}, {32, 3, 79}, {36, 2, 74}, {38, 2, 69}, {40, 3, 67}, {44, 3, 62}};
        for (int i = 0; i < 17; ++i) recorded(c, KIT_MARIMBA, n[i].step, 0.0, n[i].steps + 1.0, n[i].midi, n[i].step % 12 == 0 ? 1.0 : 0.72, 0.1, 0.15);
        return 1;
    }
    case 114: { // Snow Globe: a few notes on the glockenspiel
        static const note n[] = {{0, 4, 88}, {4, 4, 84}, {8, 4, 81}, {16, 4, 84}, {20, 4, 89}, {24, 4, 91}, {28, 4, 88}, {32, 4, 84}, {40, 4, 86}, {44, 4, 79}};
        for (int i = 0; i < 10; ++i) recorded(c, KIT_GLOCKENSPIEL, n[i].step, 0.0, 9.0, n[i].midi, n[i].step % 12 == 0 ? 0.9 : 0.66, 0.5, 0.2);
        return 1;
    }
    case 115: { // Dust Sheet: a piano tune for an empty room
        static const note n[] = {{0, 6, 69}, {6, 2, 72}, {8, 4, 76}, {12, 6, 77}, {18, 2, 76}, {20, 4, 72}, {24, 6, 79}, {30, 2, 76}, {32, 4, 72}, {36, 6, 74}, {42, 2, 72}, {44, 4, 69}};
        for (int i = 0; i < 12; ++i) recorded(c, KIT_PIANO_SOFT, n[i].step, 0.0, n[i].steps + 0.6, n[i].midi, n[i].step % 12 == 0 ? 0.95 : 0.74, 0.25, 0.15);
        return 1;
    }
    case 116: { // Ballroom: the string section, low note then two light chords
        static const int low[4] = {45, 41, 48, 43}, hold[4][3] = {{60, 64, 69}, {60, 65, 69}, {60, 64, 67}, {62, 67, 69}};
        for (int b = 0; b < 4; ++b) {
            recorded(c, KIT_CELLO, b * 12, 0.0, 4.0, low[b], 0.9, 0.16, -0.3);
            for (int i = 1; i < 3; ++i)
                for (int k = 0; k < 3; ++k) recorded(c, KIT_STRINGS, b * 12 + i * 4, 0.0, 2.4, hold[b][k], i == 1 ? 0.6 : 0.5, 0.12, (k - 1) * 0.3);
        }
        return 1;
    }
    case 117: { // Water Wheel: a harp, turning
        static const int line[4][6] = {{57, 64, 69, 76, 72, 64}, {53, 60, 69, 72, 69, 60}, {60, 67, 72, 76, 72, 67}, {55, 62, 69, 74, 67, 62}};
        for (int i = 0; i < 24; ++i) {
            const int midi = line[i / 6][i % 6];
            recorded(c, KIT_HARP, i * 2, 0.0, i % 6 ? 6.0 : 11.0, midi, i % 6 == 0 ? 1.0 : i % 6 == 3 ? 0.84 : 0.62, 0.5, (midi - 65) * 0.035);
        }
        return 1;
    }
    case 118: { // Last Dance: a solo cello
        static const note n[] = {{0, 8, 57}, {8, 4, 64}, {12, 6, 65}, {18, 2, 64}, {20, 4, 60}, {24, 8, 64}, {32, 4, 67}, {36, 8, 62}, {44, 4, 55}};
        for (int i = 0; i < 9; ++i) recorded(c, KIT_CELLO, n[i].step, 0.0, n[i].steps - 0.1, n[i].midi, n[i].steps > 4.0 ? 0.9 : 0.76, 0.12, 0.0);
        return 1;
    }
    case 119: { // Tightrope: plucked strings, high and careful
        static const int low[4] = {45, 41, 48, 43};
        static const note n[] = {{2, 2, 64},  {4, 2, 69},  {6, 2, 72},  {8, 3, 76},  {14, 2, 60}, {16, 2, 65}, {18, 2, 69}, {20, 3, 72},
                                 {26, 2, 64}, {28, 2, 67}, {30, 2, 72}, {32, 3, 79}, {38, 2, 62}, {40, 2, 67}, {42, 2, 69}, {44, 3, 74}};
        for (int b = 0; b < 4; ++b) recorded(c, KIT_CELLO_PLUCKED, b * 12, 0.0, 6.0, low[b], 1.0, 0.15, -0.3);
        for (int i = 0; i < 16; ++i) recorded(c, KIT_VIOLIN_PLUCKED, n[i].step, 0.0, n[i].steps + 1.5, n[i].midi, (i & 3) == 3 ? 0.86 : 0.64, 0.1, 0.25);
        return 1;
    }
    case 120: { // Kite String: a flute, up and away
        static const note n[] = {{0, 4, 69}, {4, 2, 72}, {6, 2, 74}, {8, 4, 76}, {12, 8, 72}, {20, 2, 69}, {22, 2, 72}, {24, 4, 76}, {28, 4, 79}, {32, 4, 76}, {36, 8, 74}, {44, 3, 72}};
        for (int i = 0; i < 12; ++i) recorded(c, KIT_FLUTE, n[i].step, 0.0, n[i].steps - 0.2, n[i].midi, n[i].steps > 3.0 ? 0.88 : 0.72, 0.07, 0.15);
        return echo(c, 4.0, 0.2, 0.08);
    }
    case 121: { // Brass Buttons: bassoon on one, clarinet on two and three
        static const int low[4] = {45, 41, 48, 43}, high[4][2] = {{60, 64}, {60, 65}, {60, 64}, {62, 67}};
        for (int b = 0; b < 4; ++b) {
            recorded(c, KIT_BASSOON, b * 12, 0.0, 3.2, low[b], 1.0, 0.08, -0.2);
            for (int i = 1; i < 3; ++i) recorded(c, KIT_CLARINET, b * 12 + i * 4, 0.0, 1.8, high[b][i - 1], i == 1 ? 0.72 : 0.62, 0.06, 0.2);
            recorded(c, KIT_CLARINET, b * 12 + 10, 0.0, 1.6, high[b][0], 0.5, 0.06, 0.2);
        }
        return 1;
    }
    case 122: { // Signal Box: a harmonica, rocking
        static const note n[] = {{0, 4, 76}, {4, 4, 72}, {8, 4, 69}, {12, 8, 72}, {20, 4, 69}, {24, 4, 67}, {28, 4, 72}, {32, 4, 76}, {36, 8, 74}, {44, 4, 67}};
        for (int i = 0; i < 10; ++i) recorded(c, KIT_HARMONICA, n[i].step, 0.0, n[i].steps - 0.3, n[i].midi, n[i].step % 12 == 0 ? 0.9 : 0.72, 0.07, 0.05);
        return 1;
    }
    default:
        return 0;
    }
}

int rg_riff_has_notes(int32_t riff, const rg_kit *kit) {
    canvas c = {.body = 1, .total = 1, .step = 1.0, .sr = 48000.0, .rng = 0x9E3779B9u * (uint32_t)riff, .kit = kit};
    return write_riff(&c, riff) && !c.missing;
}

int rg_render_riff(int32_t riff, const rg_kit *kit, double sample_rate, double step_frames, float *lr,
                   uint32_t body, uint32_t total, const rg_early *early) {
    // Peak level per riff: in the room, each is as loud as the rest of its family, and four of them together sit just
    // under the soft clip.
    static const float peak[RG_RIFFS + 1] = {
        0,
        .56f, .56f, .49f, .54f, .72f, .50f, .47f, .49f, .38f, .55f, // from 1
        .49f, .45f, .32f, .26f, .25f, .43f, .62f, .30f, .27f, .50f, // from 11
        .57f, .57f, .68f, .45f, .46f, .47f, .30f, .52f, .22f, .53f, // from 21
        .29f, .48f, .56f, .61f, .72f, .54f, .42f, .42f, .47f, .48f, // from 31
        .42f, .21f, .45f, .72f, .29f, .34f, .65f, .47f, .60f, .44f, // from 41
        .70f, .61f, .29f, .67f, .25f, .24f, .60f, .51f, .28f, .22f, // from 51
        .35f, .42f, .27f, .39f, .36f, .48f, .48f, .61f, .53f, .71f, // from 61
        .53f, .52f, .47f, .60f, .38f, .52f, .50f, .63f, .47f, .60f, // from 71
        .45f, .55f, .52f, .65f, .54f, .69f, .53f, .43f, .61f, .59f, // from 81
        .52f, .59f, .60f, .55f, .71f, .72f, .70f, .68f, .72f, .68f, // from 91
        .67f, .68f, .72f, .45f, .49f, .46f, .48f, .41f, .32f, .20f, // from 101
        .48f, .26f, .31f, .47f, .40f, .38f, .37f, .27f, .67f, .25f, // from 111
        .47f, .26f, // from 121, and then the book
        .49f, .51f, .50f, .54f, .52f, .72f, .64f, .55f, .57f, .54f, // from 123
        .72f, .72f, .51f, .57f, .39f, .55f, .64f, .40f, .59f, .40f, // from 133
        .56f, .45f, .42f, .41f, .62f, .51f, .46f, .51f, .57f, .47f, // from 143
        .44f, .51f, .45f, .42f, .40f, .58f, .52f, .45f, .39f, .63f, // from 153
        .50f, .40f, .40f, .56f, .39f, .49f, .34f, .38f, .37f, .33f, // from 163
        .52f, .38f, .39f, .36f, .47f, .34f, .37f, .30f, .35f, .35f, // from 173
        .44f, .29f, .25f, .25f, .34f, .24f, .23f, .22f, .29f, .25f, // from 183
        .48f, .33f, .40f, .31f, .36f, .39f, .25f, .22f, .23f, .34f, // from 193
        .40f, .37f, .52f, .47f, .37f, .46f, .35f, .40f, .43f, .32f, // from 203
        .35f, .28f, .30f, .24f, .29f, .63f, .54f, .43f, .36f, .40f, // from 213
        .29f, .26f, .42f, .43f, .41f, .29f, .24f, .66f, .43f, .38f, // from 223
        .21f, .32f, .62f, .38f, .23f, .64f, .72f, .65f, .72f, .40f, // from 233
        .72f, .49f, .72f, .67f, .72f, .72f, .59f, .72f, .72f, .72f, // from 243
        .56f, .72f, .72f, .72f, .58f, .72f, .59f, .72f, .72f, .72f, // from 253
        .72f, .60f, .64f, .72f, .72f, .72f, .71f, .72f, .56f, .72f, // from 263
        .49f, .72f, .45f, .35f, .39f, .22f, .24f, .31f, .25f, .27f, // from 273
        .28f, .28f, .59f, .59f, .44f, .41f, .48f, .51f, .41f, .58f, // from 283
        .36f, .44f, .55f, .45f, .33f, .25f, .35f, .39f, .67f, .36f, // from 293
        .27f, .32f, .24f, .55f, .39f, .59f, .35f, .41f, .27f, .25f, // from 303
        .27f, .34f, .30f, .23f, .20f, .35f, .20f, .34f, .23f, .21f, // from 313
        .37f, .32f, .28f, .28f, .26f, .28f, .41f, .25f, .31f, .40f, // from 323
        .24f, .26f, .40f, .31f, .30f, .28f, .25f, .20f, .36f, .29f, // from 333
        .27f, .24f, .29f, .26f, .43f, .70f, .72f, .72f, .72f, .72f, // from 343
        .58f, .67f, .48f, .72f, .72f, .46f, .44f, .47f, .47f, .39f, // from 353
        .38f, .53f, .55f, .40f, .48f, .55f, .62f, .72f, .72f, .64f, // from 363
        .61f, .72f, .51f, .40f, .56f, .68f, .57f, .72f, .72f, .55f, // from 373
        .59f, .72f, // from 383
    };
    canvas c = {.lr = lr, .body = body, .total = total, .step = step_frames, .sr = sample_rate,
                .rng = 0x9E3779B9u * (uint32_t)riff, .kit = kit};
    if (!write_riff(&c, riff) || c.missing || (early && !rg_early_add(early, lr, total))) return 0;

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
