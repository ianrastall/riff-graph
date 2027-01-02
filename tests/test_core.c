// Behaviour tests for the sound engine. Exit code 0 means everything passed.
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#if defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#endif

#include "load_kit.h"
#include "rg_core.h"
#include "rg_dsp.h"
#include "rg_kit.h"
#include "rg_riffs.h"

static int failures = 0;
#define CHECK(cond, ...)                                   \
    do {                                                   \
        const int ok_ = (cond);                            \
        printf("%s  ", ok_ ? "ok  " : "FAIL");             \
        printf(__VA_ARGS__);                               \
        printf("\n");                                      \
        if (!ok_) ++failures;                              \
    } while (0)

static double g_rate = 48000.0;
static uint8_t *g_kit;
static size_t g_kit_bytes;

static uint32_t g_beats = 4;

static rg_engine *new_engine(void) {
    rg_engine *e = rg_create(g_rate, g_beats, g_kit, g_kit_bytes);
    if (!e) { fprintf(stderr, "engine did not start\n"); exit(2); }
    return e;
}

// A riff that is used here has to be there at once.
static int32_t ready(rg_engine *e, int32_t riff) {
    if (!rg_load(e, &riff, 1)) { fprintf(stderr, "riff %d did not load\n", riff); exit(2); }
    return riff;
}
#define rg_set_cell(e, track, bar, riff, bar_in_riff) rg_set_cell(e, track, bar, ready(e, riff), bar_in_riff)
#define rg_set_lead(e, track, bar, riff) rg_set_lead(e, track, bar, ready(e, riff))
#define rg_audition(e, riff) rg_audition(e, ready(e, riff))

static void place(rg_engine *e, int track, int bar, int riff) {
    for (int b = 0; b < (int)rg_riff_bars(riff); ++b) rg_set_cell(e, track, bar + b, riff, b);
}

static float *frames_alloc(size_t n) {
    float *p = calloc(n * 2u, sizeof(float));
    if (!p) exit(2);
    return p;
}

static float *samples_of(rg_engine *e, int riff, uint32_t *body, uint32_t *total) {
    *total = rg_riff_frames(e, riff, body);
    float *lr = frames_alloc(*total);
    rg_riff_read(e, riff, 0, *total, lr);
    return lr;
}

static float max_diff(const float *a, const float *b, size_t samples) {
    float m = 0.0f;
    for (size_t i = 0; i < samples; ++i) m = fmaxf(m, fabsf(a[i] - b[i]));
    return m;
}

static float peak_of(const float *a, size_t samples) {
    float m = 0.0f;
    for (size_t i = 0; i < samples; ++i) m = fmaxf(m, fabsf(a[i]));
    return m;
}

// Every riff at every speed: n from 0 up to 3 * RG_RIFFS.
static int32_t riff_no(int n) {
    static const int32_t speeds[3] = {0, RG_HALF_TIME, RG_DOUBLE_TIME};
    return (n / 3 + 1) | speeds[n % 3];
}

static void test_riffs(uint32_t beats) {
    g_beats = beats;
    rg_engine *e = new_engine();
    g_beats = 4;
    for (int n = 0; n < 3 * RG_RIFFS; ++n) {
        const int32_t r = riff_no(n);
        if (!rg_bars_of(e, r)) continue;
        uint32_t body, total;
        float *s = samples_of(e, r, &body, &total);
        int finite = 1;
        for (size_t i = 0; i < (size_t)total * 2u; ++i) finite &= isfinite(s[i]) != 0;
        const float first = fmaxf(fabsf(s[0]), fabsf(s[1])), last = fmaxf(fabsf(s[total * 2u - 1u]), fabsf(s[total * 2u - 2u]));
        const float top = peak_of(s, (size_t)body * 2u);
        double energy = 0;
        for (size_t i = 0; i < (size_t)body * 2u; ++i) energy += (double)s[i] * s[i];
        CHECK(finite && first < 0.002f && last < 0.001f && top > 0.1f && top < 0.8f,
              "%-15s %s%u bar  peak %.2f  rms %.3f  starts %.4f  ends %.4f", rg_get_riff(n / 3 + 1)->name, n % 3 == 1 ? "half time " : n % 3 ? "double time " : "",
              rg_riff_bars(r), top, sqrt(energy / (body * 2.0)), first, last);
        free(s);
    }
    rg_destroy(e);
}

// The bug in the original draft: a 4-bar riff placed at bar 3 began on its own third bar.
static void test_riff_starts_at_its_beginning(void) {
    rg_engine *a = new_engine(), *b = new_engine();
    const uint32_t bar = rg_frames_per_bar(a);
    place(a, 0, 0, 6);
    place(b, 0, 2, 6);
    rg_seek(b, 2);
    rg_set_playing(a, 1);
    rg_set_playing(b, 1);
    float *x = frames_alloc(bar * 4u), *y = frames_alloc(bar * 4u);
    rg_render(a, x, bar * 4u);
    rg_render(b, y, bar * 4u);
    CHECK(peak_of(x, bar * 8u) > 0.1f && max_diff(x, y, bar * 8u) == 0.0f, "a 4-bar riff placed at bar 3 plays from its own start");
    // And its four bars really differ, so the check above means something.
    CHECK(max_diff(x, x + bar * 2u, bar * 2u) > 0.05f, "a 4-bar riff does not just repeat its first bar");
    free(x); free(y);
    rg_destroy(a); rg_destroy(b);
}

static void busy_song(rg_engine *e) {
    place(e, 0, 0, 1); place(e, 0, 2, 2);
    place(e, 1, 0, 6); place(e, 2, 0, 12); place(e, 3, 1, 18);
    rg_set_loop_bars(e, 4);
    rg_set_playing(e, 1);
}

static void test_block_size_does_not_matter(void) {
    rg_engine *a = new_engine(), *b = new_engine();
    const uint32_t n = rg_frames_per_bar(a) * 9u;
    busy_song(a); busy_song(b);
    float *x = frames_alloc(n), *y = frames_alloc(n);
    rg_render(a, x, n);
    uint32_t done = 0, rng = 1;
    while (done < n) {
        rng = rng * 1664525u + 1013904223u;
        uint32_t k = 1u + (rng >> 20) % 1500u;
        if (k > n - done) k = n - done;
        rg_render(b, y + (size_t)done * 2u, k);
        done += k;
    }
    CHECK(max_diff(x, y, (size_t)n * 2u) == 0.0f, "output is identical for any audio buffer size");
    const float top = peak_of(x, (size_t)n * 2u);
    CHECK(top > 0.4f && top <= 1.0f, "a full mix stays in range (peak %.2f)", top);
    free(x); free(y);
    rg_destroy(a); rg_destroy(b);
}

static void test_loop_wraps_on_the_beat(void) {
    rg_engine *e = new_engine();
    const uint32_t bar = rg_frames_per_bar(e);
    place(e, 0, 0, 1);
    rg_set_loop_bars(e, 1);
    rg_set_playing(e, 1);
    float *x = frames_alloc(bar * 3u);
    rg_render(e, x, bar * 3u);
    CHECK(max_diff(x + bar * 2u, x + bar * 4u, bar * 2u) < 1e-4f, "a looped bar repeats exactly");
    rg_state s;
    rg_read_state(e, &s);
    CHECK(s.position_bars == 0.0, "playhead returns to the start of the loop");
    free(x);
    rg_destroy(e);
}

// Largest jump between neighbouring samples; a click shows up as an outlier.
static float steepest(const float *x, size_t frames) {
    float m = 0.0f;
    for (size_t i = 1; i < frames; ++i) m = fmaxf(m, fabsf(x[i * 2u] - x[(i - 1u) * 2u]));
    return m;
}

// The same table of sounds, each one replaced by a 90 Hz hum with soft ends.
static uint8_t *humming_kit(void) {
    uint8_t *kit = malloc(g_kit_bytes);
    if (!kit) exit(2);
    memcpy(kit, g_kit, g_kit_bytes);
    uint32_t count;
    memcpy(&count, kit + 4, 4);
    for (uint32_t i = 0; i < count; ++i) {
        uint32_t span[2]; // frames, offset
        memcpy(span, kit + 8 + (size_t)i * 24u + 16u, sizeof span);
        for (uint32_t k = 0; k < span[0]; ++k) {
            const double edge = fmin(1.0, fmin(k, span[0] - 1u - k) / 2400.0);
            const int16_t v = (int16_t)(20000.0 * edge * edge * (3.0 - 2.0 * edge) * sin(k * 2.0 * 3.14159265358979 * 90.0 / 48000.0));
            memcpy(kit + 8 + (size_t)count * 24u + ((size_t)span[1] + k) * 2u, &v, 2);
        }
    }
    return kit;
}

static void test_edits_do_not_click(void) {
    // Real recordings have sharp attacks that would hide a click, so swap every
    // recording for a smooth low hum: then the only possible jumps are ours.
    uint8_t *real = g_kit, *hum = humming_kit();
    g_kit = hum;
    rg_engine *a = new_engine(), *b = new_engine();
    g_kit = real;
    const uint32_t bar = rg_frames_per_bar(a), n = bar * 4u, k = 331u;
    rg_engine *both[2] = {a, b};
    for (int i = 0; i < 2; ++i) {
        place(both[i], 0, 0, 8); place(both[i], 1, 0, 14); place(both[i], 2, 0, 19);
        rg_set_loop_bars(both[i], 4);
        rg_set_playing(both[i], 1);
    }
    float *x = frames_alloc(n + k), *y = frames_alloc(n + k);
    uint32_t turn = 0;
    for (uint32_t done = 0; done < n; done += k, ++turn) {
        rg_render(a, x + (size_t)done * 2u, k);
        if (turn % 9u == 3u) {
            const uint32_t what = (turn / 9u) % 13u;
            if (what == 0) for (int s = 0; s < 4; ++s) rg_set_cell(b, 1, s, 0, 0);
            if (what == 1) place(b, 1, 0, 14);
            if (what == 2) rg_set_muted(b, 2, 1);
            if (what == 3) rg_set_muted(b, 2, 0);
            if (what == 4) rg_audition(b, 14);
            if (what == 5) rg_audition(b, 19);
            if (what == 6) rg_audition(b, 0);
            if (what == 8) rg_set_volume(b, 0, 0.1f);
            if (what == 9) rg_set_volume(b, 0, 1.0f);
            if (what == 10) for (int s = 0; s < 4; ++s) { rg_set_lead(b, 0, s, 7); rg_set_lead(b, 2, s, 20); }
            if (what == 11) rg_seek(b, (int32_t)(turn % 3u));
            if (what == 12) for (int s = 0; s < 4; ++s) { rg_set_lead(b, 0, s, 0); rg_set_lead(b, 2, s, s & 1 ? 20 : 0); }
            if (what == 7) rg_seek(b, (int32_t)(turn % 4u));
        }
        rg_render(b, y + (size_t)done * 2u, k);
    }
    const float calm = steepest(x, n), edited = steepest(y, n);
    CHECK(max_diff(x, y, (size_t)n * 2u) > 0.05f && edited < calm * 2.0f, "constant edits, mutes, volume changes, previews, lead-ins and jumps do not click (steepest %.4f vs %.4f untouched)", edited, calm);
    free(x); free(y);
    rg_destroy(a); rg_destroy(b);
    free(hum);
}

static float clipped(float v) { return v * (27.0f + v * v) / (27.0f + 9.0f * v * v); } // as the engine does

static void test_lead_in(void) {
    enum { LINE = 6, NEXT = 7 };
    rg_engine *e = new_engine();
    rg_set_room(e, 0.0f); // the riffs alone
    const uint32_t bar = rg_frames_per_bar(e), half = bar / 2u;
    uint32_t body, total;
    float *riff = samples_of(e, LINE, &body, &total), *x = frames_alloc(bar * 3u);
    place(e, 7, 1, LINE);
    rg_set_lead(e, 7, 0, LINE);
    rg_set_playing(e, 1);
    rg_render(e, x, bar * 3u);
    CHECK(peak_of(x, half * 2u) == 0.0f, "a lead-in waits for the middle of the bar before");
    float off = 0.0f, tail = 0.0f;
    for (uint32_t i = 0; i < half * 2u; ++i)
        off = fmaxf(off, fabsf(x[half * 2u + i] - clipped(riff[(body - half) * 2u + i] * (float)(i / 2u) / (float)half)));
    for (uint32_t i = 0; i < bar * 2u; ++i) tail = fmaxf(tail, fabsf(x[bar * 2u + i] - clipped(riff[i] + riff[body * 2u + i])));
    CHECK(peak_of(x + half * 2u, half * 2u) > 0.1f && off < 1e-4f, "then the riff's own last half bar rises steadily");
    CHECK(tail < 1e-4f, "and runs into its first beat as if it had played before");

    // Something else on the track steps back meanwhile, and the new riff still starts at full strength.
    float *y = frames_alloc(bar * 3u), *other;
    uint32_t other_body, other_total;
    other = samples_of(e, NEXT, &other_body, &other_total);
    rg_set_playing(e, 0);
    rg_render(e, y, bar * 3u);
    rg_set_cell(e, 7, 0, NEXT, 3);
    rg_seek(e, 0);
    rg_set_playing(e, 1);
    rg_render(e, y, bar * 2u);
    off = 0.0f;
    for (uint32_t i = 0; i < half * 2u; ++i) {
        const float t = (float)(i / 2u) / (float)half;
        const float want = other[(bar * 3u + half) * 2u + i] * (1.0f - 0.9f * t) + riff[(body - half) * 2u + i] * t;
        off = fmaxf(off, fabsf(y[half * 2u + i] - clipped(want)));
    }
    CHECK(off < 1e-3f, "a riff that plays until then steps back for it (off by %.5f)", off);
    off = 0.0f;
    for (uint32_t i = 0; i < bar * 2u; ++i)
        off = fmaxf(off, fabsf(y[bar * 2u + i] - clipped(riff[i] + riff[body * 2u + i] + 0.1f * other[other_body * 2u + i])));
    CHECK(off < 1e-3f, "and the riff itself begins at full strength (off by %.5f)", off);
    rg_set_lead(e, 7, 0, 999); rg_set_lead(e, 8, 0, LINE); rg_set_lead(e, 7, RG_BARS, LINE); rg_set_lead(e, -1, -1, LINE);
    free(x); free(y); free(riff); free(other);
    rg_destroy(e);

    rg_engine *a = new_engine(), *b = new_engine();
    rg_engine *both[2] = {a, b};
    const uint32_t n = bar * 6u;
    for (int i = 0; i < 2; ++i) {
        busy_song(both[i]);
        for (int t = 0; t < 4; ++t) rg_set_lead(both[i], t, t, 6 + t * 4);
    }
    x = frames_alloc(n); y = frames_alloc(n);
    rg_render(a, x, n);
    for (uint32_t done = 0, k = 1; done < n; done += k, k = k * 7u % 1499u + 1u) rg_render(b, y + (size_t)done * 2u, k < n - done ? k : (k = n - done));
    CHECK(max_diff(x, y, (size_t)n * 2u) < 1e-5f, "lead-ins sound the same for any audio buffer size");
    free(x); free(y);
    rg_destroy(a); rg_destroy(b);
}

// How alike two stretches of sound are, whatever their loudness: 1 is the same.
static double alike(const float *a, const float *b, size_t samples) {
    double ab = 0, aa = 1e-12, bb = 1e-12;
    for (size_t i = 0; i < samples; ++i) { ab += (double)a[i] * b[i]; aa += (double)a[i] * a[i]; bb += (double)b[i] * b[i]; }
    return ab / sqrt(aa * bb);
}

static void test_half_time(void) {
    rg_engine *e = new_engine();
    const uint32_t step = rg_frames_per_bar(e) / 16u;
    uint32_t body, total, slow_body, slow_total;
    float *s = samples_of(e, 1, &body, &total), *slow = samples_of(e, 1 | RG_HALF_TIME, &slow_body, &slow_total);
    CHECK(rg_riff_bars(1) == 2 && rg_riff_bars(1 | RG_HALF_TIME) == 4 && slow_body == body * 2u, "a two-bar riff in half time lasts four bars");
    static const int kicks[] = {0, 10, 16, 26};
    double worst = 1.0;
    for (int i = 0; i < 4; ++i)
        worst = fmin(worst, alike(s + (size_t)step * kicks[i] * 2u, slow + (size_t)step * kicks[i] * 4u, step * 2u));
    CHECK(worst > 0.9, "the same hits, not slowed down, come at twice the distance (%.3f alike)", worst);
    CHECK(!rg_riff_bars(6 | RG_HALF_TIME) && !rg_riff_bars(RG_HALF_TIME) && !rg_riff_bars(-1) && !rg_riff_bars(-1023) &&
              !rg_riff_frames(e, 6 | RG_HALF_TIME, NULL) && !rg_riff_bars(4096 | 1),
          "a four-bar riff has no half time");

    uint32_t fast_body, fast_total;
    float *fast = samples_of(e, 1 | RG_DOUBLE_TIME, &fast_body, &fast_total);
    worst = 1.0;
    for (int i = 0; i < 4; ++i) // up to where the next hit may be
        worst = fmin(worst, alike(s + (size_t)step * kicks[i] * 2u, fast + (size_t)step * kicks[i], step / 2u));
    CHECK(fast_body == body / 2u && fast_total == body && worst > 0.8, "in double time they come twice as fast, in half the bars (%.3f alike)", worst);
    CHECK(rg_riff_bars(6 | RG_DOUBLE_TIME) == 2 && !rg_riff_bars(1 | RG_SPEEDS) && !rg_riff_bars(RG_DOUBLE_TIME), "a four-bar riff has a double time, and no riff both");
    free(s); free(slow); free(fast);
    rg_destroy(e);
}

static void test_preview_is_in_time(void) {
    // Previewing over a silent song must sound exactly like having placed it.
    rg_engine *a = new_engine(), *b = new_engine();
    const uint32_t bar = rg_frames_per_bar(a);
    place(a, 0, 0, 12);
    rg_set_loop_bars(a, 4); rg_set_loop_bars(b, 4);
    rg_set_playing(a, 1); rg_set_playing(b, 1);
    float *x = frames_alloc(bar * 4u), *y = frames_alloc(bar * 4u);
    const uint32_t late = bar + bar / 3u;
    rg_render(a, x, late); rg_render(b, y, late);
    rg_audition(b, 12);
    rg_render(a, x + (size_t)late * 2u, bar * 4u - late);
    rg_render(b, y + (size_t)late * 2u, bar * 4u - late);
    // Skip one bar so sounds that began before the preview have died away.
    const size_t from = (size_t)(bar * 3u) * 2u;
    CHECK(peak_of(y + from, bar * 2u) > 0.05f && max_diff(x + from, y + from, bar * 2u) < 1e-4f, "a hover preview joins in time with the song");
    free(x); free(y);
    rg_destroy(a);

    // While stopped, a preview starts from the top immediately.
    rg_set_playing(b, 0); rg_audition(b, 0);
    float *z = frames_alloc(bar * 2u);
    rg_render(b, z, bar * 2u);
    CHECK(peak_of(z + bar * 3u, bar) < 1e-4f, "stopping leads to silence");
    rg_audition(b, 1);
    rg_render(b, z, bar);
    CHECK(peak_of(z, (size_t)(g_rate * 0.03) * 2u) > 0.2f, "a preview while stopped starts at once");
    free(z);
    rg_destroy(b);
}

static void test_volume(void) {
    static const float gains[] = {1.0f, 0.25f, 1.5625f, 0.0f};
    const int32_t last = RG_TRACKS - 1;
    rg_engine *e = new_engine();
    rg_set_room(e, 0.0f); // the riffs alone
    const size_t bar = rg_frames_per_bar(e);
    uint32_t body, total;
    float *riff = samples_of(e, 27, &body, &total);
    float *x = frames_alloc(bar * 4u);
    place(e, last, 0, 27);
    rg_set_loop_bars(e, 4);
    rg_set_playing(e, 1);
    for (int g = 0; g < 4; ++g) {
        rg_set_volume(e, last, gains[g]);
        rg_set_volume(e, 1, 0.5f); // another track's volume must make no difference
        rg_set_volume(e, last, NAN);  // ignored
        rg_set_volume(e, RG_TRACKS, 0.0f);
        rg_render(e, x, (uint32_t)bar * 4u);
        float off = 0.0f;
        for (size_t i = bar * 4u; i < bar * 8u; ++i) { // the last two bars: ramp and ring-out are long over
            const float v = riff[i] * gains[g];
            off = fmaxf(off, fabsf(x[i] - v * (27.0f + v * v) / (27.0f + 9.0f * v * v))); // through the soft clip
        }
        CHECK(off < 1e-5f, "volume %.2f plays at exactly that level", gains[g]);
    }
    free(x); free(riff);
    rg_destroy(e);
}

static void test_mute_and_bad_input(void) {
    rg_engine *e = new_engine();
    const uint32_t bar = rg_frames_per_bar(e);
    place(e, 3, 0, 1);
    rg_set_muted(e, 3, 1);
    float *x = frames_alloc(bar);
    rg_render(e, x, bar); // the room would remember the moment until it is muted
    rg_set_playing(e, 1);
    rg_render(e, x, bar);
    CHECK(peak_of(x + (size_t)(g_rate * 0.02) * 2u, bar) < 1e-5f, "a muted track is silent");
    rg_set_cell(e, -1, 0, 1, 0); rg_set_cell(e, 0, RG_BARS, 1, 0); rg_set_cell(e, 0, 0, 77, 0); rg_set_cell(e, 0, 0, 1, 3);
    rg_set_muted(e, 9, 1); rg_seek(e, -4); rg_seek(e, RG_BARS); rg_audition(e, -2); rg_set_loop_bars(e, 0); rg_set_loop_bars(e, RG_BARS * 2);
    rg_render(e, x, bar);
    CHECK(peak_of(x, bar * 2u) < 1e-5f && !rg_get_riff(0) && !rg_get_riff(RG_RIFFS + 1), "out-of-range input is ignored");
    free(x);
    rg_destroy(e);
}

static void test_damaged_kit(void) {
    int refused = !rg_create(g_rate, 4, NULL, 0) && !rg_create(g_rate, 4, g_kit, 6) && !rg_create(g_rate, 4, g_kit, 300) &&
                  !rg_create(g_rate, 4, g_kit, g_kit_bytes - 2);
    uint8_t *bad = malloc(g_kit_bytes);
    if (!bad) exit(2);
    memcpy(bad, g_kit, g_kit_bytes);
    memset(bad + 4, 0xff, 4); // absurd entry count
    refused &= !rg_create(g_rate, 4, bad, g_kit_bytes);
    memcpy(bad, g_kit, g_kit_bytes);
    memset(bad + 8 + 20, 0xff, 4); // first sound points outside the file
    refused &= !rg_create(g_rate, 4, bad, g_kit_bytes);
    memcpy(bad, g_kit, g_kit_bytes);
    bad[8] = 77; // a note the riffs need is gone
    refused &= !rg_create(g_rate, 4, bad, g_kit_bytes);
    CHECK(refused, "a missing, cut-off or damaged kit is refused, not crashed on");
    free(bad);
}

// Random damage to the table: refused, or every sound still lies inside the file with usable numbers.
// A quarter of them at a time, so that the quarters can run side by side.
static void test_randomly_damaged_kits(uint32_t part) {
    uint8_t *bad = malloc(g_kit_bytes);
    if (!bad) exit(2);
    memcpy(bad, g_kit, g_kit_bytes);
    uint32_t count, rng = 11u + part * 1000003u;
    memcpy(&count, g_kit + 4, 4);
    const size_t table = 8 + (size_t)count * 24u;
    int sound = 1, accepted = 0;
    for (int round = 0; round < 2500; ++round) {
        for (int k = 0; k < 3; ++k) {
            rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5;
            bad[(rng >> 8) % table] = (uint8_t)rng;
        }
        const rg_kit kit = {bad, g_kit_bytes};
        if (rg_kit_valid(&kit)) {
            ++accepted;
            for (int what = 0; what < KIT_INSTRUMENTS * 128; what += 1 + round % 7) {
                rg_kit_note n;
                if (!(what < 128 ? rg_kit_drum_hit(&kit, (rg_kit_drum)what, &n) : rg_kit_nearest(&kit, (rg_kit_instrument)(what / 128), what % 128, &n))) continue;
                sound &= n.frames > 0 && n.pcm >= bad && n.pcm + (size_t)n.frames * 2u <= bad + g_kit_bytes &&
                         fabs(n.midi) <= 144.0 && n.gain > 0.0 && n.gain <= 100.0;
            }
        }
        memcpy(bad, g_kit, table);
    }
    CHECK(sound && accepted > 0 && accepted < 2500, "2500 randomly damaged kits are refused or harmless (%d harmless)", accepted);
    free(bad);
}

static void test_odd_sample_rates(void) {
    static const double odd[] = {0.0, -1.0, 1e12, NAN, INFINITY};
    int fine = 1;
    for (int i = 0; i < 5; ++i) {
        rg_engine *e = rg_create(odd[i], 4, g_kit, g_kit_bytes);
        fine &= e && fabs(rg_seconds_per_bar(e) - 4.0 * 60.0 / RG_BPM) < 0.001;
        rg_destroy(e);
    }
    CHECK(fine, "an impossible sample rate falls back to 48000");
}

// Seconds that this thread has really had the processor: other tests may be using it at the same time.
static double worked(void) {
#ifdef _WIN32
    FILETIME made, gone, kernel, user;
    GetThreadTimes(GetCurrentThread(), &made, &gone, &kernel, &user);
    return (double)(((uint64_t)kernel.dwHighDateTime + user.dwHighDateTime) * 4294967296.0 + kernel.dwLowDateTime + user.dwLowDateTime) * 1e-7;
#else
    return (double)clock() / CLOCKS_PER_SEC;
#endif
}

static void test_speed(void) {
    clock_t t0 = clock();
    rg_engine *e = new_engine();
    const double start = (double)(clock() - t0) / CLOCKS_PER_SEC, before_one = worked();
    (void)ready(e, 6);
    const double one = worked() - before_one;
    busy_song(e);
    rg_audition(e, 9);
    const uint32_t n = (uint32_t)g_rate * 60u;
    float *x = frames_alloc(512);
    const double before = worked();
    for (uint32_t i = 0; i < n; i += 512u) rg_render(e, x, 512u);
    const double cpu = (worked() - before) / 60.0;
    CHECK(cpu < 0.05, "mixing uses %.2f%% of one core; the engine starts in %.2f s, and a riff loads in %.0f ms", cpu * 100.0, start, one * 1000.0);
    free(x);
    rg_destroy(e);
}

// Each group is a test of its own under ctest, so they run side by side; with no argument, everything runs.
// --- The inner loops: assembly against C ------------------------------------
// Memory whose last byte is followed by a page that must not be touched.
static uint8_t *guarded(size_t bytes) {
#if defined(_WIN32)
    const size_t pages = (bytes + 4095u) / 4096u * 4096u;
    uint8_t *p = VirtualAlloc(NULL, pages + 4096u, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
    DWORD old;
    if (!p || !VirtualProtect(p + pages, 4096u, PAGE_NOACCESS, &old)) exit(2);
    return p + pages - bytes;
#else
    uint8_t *p = calloc(1, bytes);
    if (!p) exit(2);
    return p;
#endif
}

static uint32_t g_seed = 99u;
static uint32_t any(uint32_t below) {
    g_seed = g_seed * 1664525u + 1013904223u;
    return (uint32_t)((uint64_t)g_seed * below >> 32);
}

static float any_level(void) { return (float)any(20001u) / 10000.0f - 1.0f; }

static void test_kernels(void) {
    enum { MOST = 300, SPARE = 16 };
    if (!rg_dsp_portable(0)) { printf("ok    no AVX2 here: only the C loops run\n"); return; }
    uint8_t *pcm_end = guarded(8192) + 8192;
    float *float_end = (float *)(void *)(guarded(8192) + 8192);
    static float a[MOST * 2 + SPARE], b[MOST * 2 + SPARE];
    int mixed = 1, read = 1;
    for (int round = 0; round < 20000; ++round) {
        // Every length from nothing up, ending right at the forbidden page, at even and odd addresses.
        const uint32_t n = round < 600 ? (uint32_t)round / 2u : any(MOST), shift = any(SPARE);
        int16_t *in = (int16_t *)(void *)(pcm_end - n * 4u);
        for (uint32_t i = 0; i < n * 2u; ++i) in[i] = any(20) ? (int16_t)(any(65536u) - 32768) : (any(2) ? 32767 : -32768);
        const float gain = any_level(), step = any(3) ? any_level() * 0.01f : 0.0f;
        for (int i = 0; i < MOST * 2 + SPARE; ++i) a[i] = b[i] = any_level();
        rg_dsp_portable(0);
        rg_mix(a + shift, in, n, gain, step);
        rg_dsp_portable(1);
        rg_mix(b + shift, in, n, gain, step);
        mixed &= memcmp(a, b, sizeof a) == 0;

        const uint64_t speed = any(50) ? ((uint64_t)any(3) << 32 | any(0xffffffffu)) : (uint64_t)any(2) << 32;
        const uint32_t count = round < 600 ? (uint32_t)round / 2u : any(MOST), at = 1u + any(3), odd = any(2);
        const uint64_t from = (uint64_t)at << 32 | any(0xffffffffu);
        const uint32_t samples = (uint32_t)((from + (count ? count - 1u : 0u) * speed) >> 32) + 3u;
        uint8_t *pcm = pcm_end - odd - samples * 2u;
        for (uint32_t i = 0; i < samples * 2u; ++i) pcm[i] = (uint8_t)any(256);
        rg_dsp_portable(0);
        rg_interpolate(a + shift, pcm, count, from, speed);
        rg_dsp_portable(1);
        rg_interpolate(b + shift, pcm, count, from, speed);
        read &= memcmp(a, b, sizeof a) == 0;
    }
    CHECK(mixed, "mixing: assembly and C agree to the bit, and keep to their memory");
    CHECK(read, "reading a recording: the same");

    int alike = 1, turned = 1;
    for (int round = 0; round < 6000; ++round) {
        const uint32_t n = round < 1200 ? (uint32_t)round / 2u : any(MOST * 2), shift = any(8);
        float *in = float_end - n;
        for (uint32_t i = 0; i < n; ++i) in[i] = any_level();
        for (uint32_t i = 0; i < n; ++i) a[shift + i] = any_level();
        rg_dsp_portable(0);
        const float p = rg_dot(in, a + shift, n);
        rg_dsp_portable(1);
        const float q = rg_dot(in, a + shift, n);
        alike &= memcmp(&p, &q, sizeof p) == 0;
    }
    for (int round = 0; round < 400; ++round) {
        enum { HALF = 128 };
        const uint32_t run = 1u << any(8), half = HALF / run;
        static float x[2][HALF * 2], out[4][HALF * 2 + 8], w[2][HALF * 2];
        for (int i = 0; i < HALF * 2; ++i) { x[0][i] = any_level(); x[1][i] = any_level(); w[0][i] = any_level(); w[1][i] = any_level(); }
        float *in = float_end - HALF * 2;
        memcpy(in, x[0], sizeof x[0]);
        memset(out, 0, sizeof out);
        for (int i = 0; i < 2; ++i) {
            rg_dsp_portable(i);
            rg_butterflies(in, x[1], out[i * 2] + 1, out[i * 2 + 1] + 1, w[0], w[1], half, run);
        }
        turned &= memcmp(out[0], out[2], sizeof out[0]) == 0 && memcmp(out[1], out[3], sizeof out[1]) == 0;
    }
    CHECK(alike, "comparing two sounds: the same");
    CHECK(turned, "the Fourier transform: the same");

    int filtered = 1;
    for (int round = 0; round < 3000; ++round) {
        const uint32_t n = any(MOST / 8) * 8u;
        static float x[3][MOST], y[2][2][MOST];
        float *in = float_end - n;
        for (uint32_t i = 0; i < n; ++i) { in[i] = any_level(); for (int k = 0; k < 3; ++k) x[k][i] = any_level(); }
        for (int i = 0; i < MOST; ++i) { y[0][0][i] = y[1][0][i] = any_level(); y[0][1][i] = y[1][1][i] = any_level(); }
        for (int i = 0; i < 2; ++i) {
            rg_dsp_portable(i);
            rg_gather(y[i][0], y[i][1], x[0], round & 1 ? in : x[1], x[2], round & 1 ? x[1] : in, n);
        }
        filtered &= memcmp(y[0], y[1], sizeof y[0]) == 0;
    }
    CHECK(filtered, "the room's filters: the same");
    rg_dsp_portable(0);
}

static void test_riffs_either_way(void) {
    if (!rg_dsp_portable(0)) return;
    rg_engine *e[2];
    double build[2];
    for (int i = 0; i < 2; ++i) {
        rg_dsp_portable(i);
        const clock_t t0 = clock();
        e[i] = new_engine();
        rg_load(e[i], NULL, 0);
        build[i] = (double)(clock() - t0) / CLOCKS_PER_SEC;
    }
    int same = 1;
    for (int n = 0; n < 3 * RG_RIFFS && same; ++n) {
        const int32_t r = riff_no(n);
        if (!rg_bars_of(e[0], r)) continue;
        uint32_t body, total;
        float *s[2];
        for (int i = 0; i < 2; ++i) s[i] = samples_of(e[i], r, &body, &total);
        same = memcmp(s[0], s[1], (size_t)total * 2u * sizeof(float)) == 0;
        free(s[0]); free(s[1]);
    }
    CHECK(same, "every riff is the same either way; all take %.2f s with assembly, %.2f s in C", build[0], build[1]);
    rg_destroy(e[0]); rg_destroy(e[1]);
    rg_dsp_portable(0);
}

static void test_playing_either_way(void) {
    enum { BLOCKS = 5000 }; // 53 seconds
    if (!rg_dsp_portable(0)) return;
    rg_engine *e = new_engine();
    float *x = frames_alloc(512);
    double best[2] = {1e9, 1e9};
    busy_song(e);
    for (int round = 0; round < 6; ++round) {
        rg_dsp_portable(round & 1);
        const clock_t t0 = clock();
        for (int i = 0; i < BLOCKS; ++i) rg_render(e, x, 512u);
        best[round & 1] = fmin(best[round & 1], (double)(clock() - t0) / CLOCKS_PER_SEC);
    }
    const double seconds = BLOCKS * 512.0 / g_rate;
    CHECK(best[0] < best[1] * 1.1, "playing takes %.3f%% of one core with assembly, %.3f%% in C", 100.0 * best[0] / seconds, 100.0 * best[1] / seconds);
    free(x);
    rg_destroy(e);
    rg_dsp_portable(0);
}

// --- The room --------------------------------------------------------------
static double energy_of(const float *x, size_t samples) {
    double e = 0;
    for (size_t i = 0; i < samples; ++i) e += (double)x[i] * x[i];
    return e;
}

static int16_t *recording(int riff, double tempo, int copies, uint32_t lead, uint32_t *frames, uint32_t *length);

static void test_room(void) {
    static const double rates[] = {8000, 44100, 48000, 96000};
    for (int q = 0; q < 4; ++q) {
        rg_room room;
        rg_tail tail;
        if (!rg_room_make(&room, rates[q]) || !rg_tail_make(&tail, &room)) exit(2);
        const uint32_t n = (uint32_t)(rates[q] * 1.5), first = (uint32_t)(rates[q] * 0.005);
        float *in = calloc(n, sizeof *in), *out = frames_alloc(n), *parts = frames_alloc(n);
        if (!in) exit(2);
        in[0] = 1.0f;
        rg_tail_run(&tail, in, out, n);
        const double all = energy_of(out, n * 2u);
        double power = 0.0;
        for (int k = 0; k < 150; ++k) { // around 1 kHz
            const double w = 2.0 * 3.14159265358979 * (500.0 + 10.0 * k) / rates[q], cw = 2.0 * cos(w);
            for (int side = 0; side < 2; ++side) {
                double s1 = 0.0, s2 = 0.0;
                for (uint32_t i = 0; i < n; ++i) { const double v = out[i * 2u + (uint32_t)side] + cw * s1 - s2; s2 = s1; s1 = v; }
                power += (s1 * s1 + s2 * s2 - cw * s1 * s2) / 300.0;
            }
        }
        // How long the sound takes to fall from 5 to 35 dB below its beginning, and so how long for 60.
        double left = all;
        uint32_t at[2] = {0, 0};
        for (uint32_t i = 0; i < n; ++i) {
            left -= energy_of(out + i * 2u, 2);
            if (!at[0] && left < all * pow(10.0, -0.5)) at[0] = i;
            if (!at[1] && left < all * pow(10.0, -3.5)) at[1] = i;
        }
        const double seconds = (at[1] - at[0]) * 2.0 / rates[q];
        CHECK(power > 0.8 && power < 1.2 && peak_of(out, first * 2u) == 0.0f && seconds > room.seconds[7] && seconds < room.seconds[1] + 0.05 && peak_of(out + (n - first) * 2u, first * 2u) == 0.0f,
              "at %.0f Hz the room takes %.2f s to fall by 60 dB, and gives back as much at every rate (%.2f)", rates[q], seconds, power);
        rg_tail_clear(&tail);
        for (uint32_t done = 0, k = 1; done < n; done += k, k = k * 7u % 1499u + 1u) {
            if (k > n - done) k = n - done;
            rg_tail_run(&tail, in + done, parts + (size_t)done * 2u, k);
        }
        CHECK(memcmp(out, parts, (size_t)n * 8u) == 0, "in any number of parts, and again after a silence");
        free(in); free(out); free(parts);
        rg_tail_free(&tail);
        rg_room_free(&room);
    }

    // Reflections: only after the sound itself, which stays as it is; farther away there are more of them.
    double heard[RG_OWN_PLACE + 1];
    int behind = 1;
    for (int place = 0; place <= RG_OWN_PLACE; ++place) {
        rg_early early;
        const uint32_t n = 24000, at = 9000;
        float *x = frames_alloc(n);
        x[at * 2u] = x[at * 2u + 1u] = 1.0f;
        if (!rg_early_make(&early, 48000, place) || !rg_early_add(&early, x, n)) exit(2);
        x[at * 2u] -= 1.0f; x[at * 2u + 1u] -= 1.0f;
        heard[place] = energy_of(x, n * 2u);
        behind &= peak_of(x, at * 2u) < 1e-6f && peak_of(x + (at + 3600u) * 2u, (n - at - 3600u) * 2u) < 1e-4f;
        rg_early_free(&early);
        free(x);
    }
    CHECK(behind, "reflections follow the sound, within 75 ms");
    CHECK(heard[RG_BASS] < heard[RG_DRUMS] && heard[RG_DRUMS] < heard[RG_LEAD] && heard[RG_LEAD] < heard[RG_WORLD] && heard[RG_WORLD] < heard[RG_STRINGS] &&
              rg_room_level(RG_BASS) < rg_room_level(RG_DRUMS) && rg_room_level(RG_DRUMS) < rg_room_level(RG_STRINGS),
          "strings sit farther back than drums (%.1f and %.1f dB of reflections)", 10.0 * log10(heard[RG_STRINGS] / 2.0), 10.0 * log10(heard[RG_DRUMS] / 2.0));

    // All tracks share it: what the room adds to two of them is the sum of what it adds to each.
    enum { AMOUNTS = 3 };
    float *wet[3][AMOUNTS];
    rg_engine *e = new_engine();
    const uint32_t bar = rg_frames_per_bar(e);
    for (int t = 0; t < 2; ++t) rg_set_volume(e, t, 0.05f); // far below the limiter
    rg_set_room(e, NAN); // ignored
    rg_set_loop_bars(e, 4);
    for (int who = 0; who < 3; ++who)
        for (int amount = 0; amount < AMOUNTS; ++amount) {
            wet[who][amount] = frames_alloc(bar * 3u);
            rg_set_playing(e, 0);
            rg_set_room(e, (float)amount);
            for (int c = 0; c < 8; ++c) rg_set_cell(e, c / 4, c % 4, 0, 0);
            rg_render(e, wet[who][amount], bar * 3u); // until everything before is silent
            rg_seek(e, 0);
            if (who != 1) place(e, 0, 0, 1);
            if (who == 1 || who == 2) place(e, 1, 0, 53);
            rg_set_playing(e, 1);
            rg_render(e, wet[who][amount], bar * 3u);
        }
    const size_t samples = bar * 6u;
    for (int who = 0; who < 3; ++who)
        for (int amount = 1; amount < AMOUNTS; ++amount)
            for (size_t i = 0; i < samples; ++i) wet[who][amount][i] -= wet[who][0][i];
    float twice = 0.0f, both = 0.0f;
    for (size_t i = bar * 2u; i < samples; ++i) { // the amount has settled by then
        twice = fmaxf(twice, fabsf(wet[2][2][i] - 2.0f * wet[2][1][i]));
        both = fmaxf(both, fabsf(wet[2][1][i] - wet[0][1][i] - wet[1][1][i]));
    }
    const float top = peak_of(wet[2][1] + bar * 2u, bar * 4u);
    CHECK(top > 1e-3f && twice < 0.03f * top && both < 0.03f * top, "one room for all tracks, and as much of it as asked for (%.4f; %.5f and %.5f off)", top, twice, both);
    for (int who = 0; who < 3; ++who) for (int amount = 0; amount < AMOUNTS; ++amount) free(wet[who][amount]);

    // The same for a sound of the user's own.
    uint32_t frames, length;
    int16_t *pcm = recording(1, 100.0, 1, 0, &frames, &length);
    const rg_cut cut = {0, length, 2, 0, 4};
    float *own[2];
    rg_set_sound(e, RG_FIRST_SOUND, rg_fit(pcm, frames, (uint32_t)g_rate, &cut, g_rate));
    for (int c = 0; c < 8; ++c) rg_set_cell(e, c / 4, c % 4, 0, 0);
    for (int amount = 0; amount < 2; ++amount) {
        own[amount] = frames_alloc(bar * 2u);
        rg_set_playing(e, 0);
        rg_set_room(e, (float)amount);
        rg_render(e, own[amount], bar * 2u);
        for (int b = 0; b < 2; ++b) rg_set_cell(e, 0, b, RG_FIRST_SOUND, b);
        rg_seek(e, 0);
        rg_set_playing(e, 1);
        rg_render(e, own[amount], bar * 2u);
    }
    rg_destroy(e);
    const double dry = energy_of(own[0], bar * 4u);
    for (size_t i = 0; i < bar * 4u; ++i) own[1][i] -= own[0][i];
    const double share = 10.0 * log10(energy_of(own[1], bar * 4u) / dry);
    CHECK(share > -30.0 && share < -12.0, "the user's own sounds are in the same room (%.1f dB)", share);
    free(own[0]); free(own[1]); free(pcm);
}

// --- Export ----------------------------------------------------------------
static int32_t sample24(const uint8_t *p) { return (int32_t)((uint32_t)p[0] << 8 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 24) >> 8; }

typedef struct files { uint8_t *of[RG_TRACKS + 1]; size_t bytes; } files; // the last is the whole song

static files files_of(rg_take *t) {
    files f = {.bytes = rg_take_bytes(t)};
    while (rg_take_listen(t) < 1.0) {}
    for (int i = 0; i <= RG_TRACKS; ++i) {
        if (i < RG_TRACKS && !rg_take_has(t, i)) continue;
        f.of[i] = malloc(f.bytes);
        if (!f.of[i]) exit(2);
        rg_take_head(t, f.of[i]);
    }
    for (size_t at = RG_WAV_HEAD, n;; at += n) {
        uint8_t *to[RG_TRACKS + 1];
        for (int i = 0; i <= RG_TRACKS; ++i) to[i] = f.of[i] ? f.of[i] + at : NULL;
        if (!(n = rg_take_next(t, to))) {
            if (at != f.bytes) exit(2);
            return f;
        }
    }
}

static void files_free(files *f) { for (int i = 0; i <= RG_TRACKS; ++i) free(f->of[i]); }

static void export_song(rg_engine *e) {
    busy_song(e);
    for (int t = 0; t < 4; ++t) rg_set_lead(e, t, t, 6 + t * 4);
    rg_set_volume(e, 1, 0.5f);
    place(e, 5, 0, 11);
    place(e, 6, 0, 12);
    rg_set_muted(e, 5, 1);
    rg_set_volume(e, 6, 0.0f);
    rg_set_loop_bars(e, 12);
}

static void test_export(void) {
    rg_engine *e = new_engine(), *live = new_engine();
    const uint32_t bar = rg_frames_per_bar(e), song = bar * 12u, frames = song + bar, samples = frames * 2u;
    export_song(e);
    export_song(live);
    rg_audition(e, 9); // something that must not end up in the file
    rg_seek(e, 7);
    rg_take *t = rg_record(e);
    CHECK(t && rg_take_bytes(t) == 44u + (size_t)samples * 3u, "a file is as long as the song and one more bar");
    if (!t) exit(2);
    CHECK(!rg_take_has(t, RG_ALL_TRACKS) && rg_take_next(t, (uint8_t *[RG_TRACKS + 1]){0}) == 0, "nothing is written before its loudness is known");
    files f = files_of(t);
    CHECK(rg_take_has(t, RG_ALL_TRACKS) && rg_take_has(t, 0) && !rg_take_has(t, 5) && !rg_take_has(t, 6) && !rg_take_has(t, 7) && !rg_take_has(t, 8) && !rg_take_has(t, -2),
          "muted, silent and empty tracks are left out");
    uint8_t *all = f.of[RG_TRACKS], **one = f.of;
    static const uint8_t head[] = {'W', 'A', 'V', 'E', 'f', 'm', 't', ' ', 16, 0, 0, 0, 1, 0, 2, 0};
    uint32_t riff, rate, data;
    memcpy(&riff, all + 4, 4); memcpy(&rate, all + 24, 4); memcpy(&data, all + 40, 4);
    CHECK(!memcmp(all, "RIFF", 4) && !memcmp(all + 8, head, 16) && riff == data + 36u && rate == (uint32_t)g_rate && all[32] == 6 && all[34] == 24 && data == samples * 3u,
          "its header says what is in it");

    int32_t top = 0, apart = 0, late = 0;
    for (uint32_t s = 0; s < samples; ++s) {
        const int32_t v = sample24(all + 44 + (size_t)s * 3u);
        int32_t sum = 0;
        for (int i = 0; i < RG_TRACKS; ++i)
            if (one[i]) {
                const int32_t x = sample24(one[i] + 44 + (size_t)s * 3u);
                sum += x;
                if (abs(x) > top) top = abs(x);
            }
        if (abs(v) > top) top = abs(v);
        if (abs(sum - v) > apart) apart = abs(sum - v);
        if (s >= samples - 200u && abs(v) > late) late = abs(v);
    }
    CHECK(abs(top - (int32_t)(8388607.0 * pow(10.0, -1.0 / 20.0))) < 4, "the loudest sample is 1 dB below full scale (%.3f dB)", 20.0 * log10(top / 8388607.0));
    CHECK(apart <= 4, "the tracks add up to the song (within %d steps of 8 million)", (int)apart);
    CHECK(late < 200, "it ends in silence");

    // What is played is the same thing through the limiter.
    float *x = frames_alloc(song);
    rg_set_playing(live, 0);
    rg_render(live, x, bar); // until the volumes are what they should be
    rg_set_playing(live, 1);
    rg_render(live, x, song);
    double ab = 0, bb = 0;
    for (uint32_t s = 2000; s < song * 2u; ++s) // small values, where the limiter does nothing yet
        if (fabsf(x[s]) < 0.02f) { const double v = sample24(all + 44 + (size_t)s * 3u) / 8388607.0; ab += v * x[s]; bb += v * v; }
    const double scale = ab / bb;
    float off = 0.0f;
    for (uint32_t s = 2000; s < song * 2u; ++s) off = fmaxf(off, fabsf(x[s] - clipped((float)(sample24(all + 44 + (size_t)s * 3u) / 8388607.0 * scale))));
    CHECK(off < 1e-3f, "and is what you hear while playing, before the limiter (off by %.5f)", off);

    rg_take_free(t);
    clock_t t0 = clock();
    t = rg_record(e);
    files again = files_of(t);
    CHECK(!memcmp(all, again.of[RG_TRACKS], f.bytes), "the same song always gives the same file (%.0f s of it in %.2f s)", frames / g_rate, (double)(clock() - t0) / CLOCKS_PER_SEC);
    rg_take_free(t);

    for (int i = 0; i < RG_TRACKS; ++i)
        for (int b = 0; b < RG_BARS; ++b) { rg_set_cell(e, i, b, 0, 0); rg_set_lead(e, i, b, 0); }
    t = rg_record(e);
    while (rg_take_listen(t) < 1.0) {}
    CHECK(!rg_take_has(t, RG_ALL_TRACKS) && !rg_take_has(t, 0), "an empty song gives nothing to hear");
    rg_take_free(t); rg_take_free(NULL);
    files_free(&f); files_free(&again);
    for (int b = 0; b < 2; ++b) rg_set_cell(e, 0, b, 1, b);
    rg_set_playing(e, 1);
    rg_render(e, x, 4096);
    CHECK(peak_of(x, 8192) > 0.01f, "and the engine can still be played afterwards");
    free(x);
    rg_destroy(e); rg_destroy(live);
}

static void test_catalogue(void) {
    int count[RG_FAMILIES][5] = {{0}}, alike = 0;
    for (int r = 1; r <= RG_RIFFS; ++r) {
        const rg_riff_info *info = rg_get_riff(r);
        ++count[info->family][info->beats];
        for (int o = 1; o < r; ++o) alike += !strcmp(info->name, rg_get_riff(o)->name);
    }
    int even = 1;
    for (int f = 0; f < RG_FAMILIES; ++f) even &= count[f][4] == 36 && count[f][3] == 12;
    CHECK(even, "every family has 36 riffs in 4/4 and 12 in 3/4");
    CHECK(!alike, "no two riffs have the same name");
}

static void test_loading(void) {
    rg_engine *e = new_engine(), *all = new_engine();
    const uint32_t bar = rg_frames_per_bar(e);
    CHECK(rg_loaded_bytes(e) == 0 && rg_load(all, NULL, 0) && rg_loaded(all, 6 | RG_DOUBLE_TIME) && !rg_loaded(e, 6), "an engine starts with no riff loaded, and can load them all (%.0f MB)", rg_loaded_bytes(all) / 1e6);
    rg_engine *two[2] = {e, all};
    for (int i = 0; i < 2; ++i) {
        for (int b = 0; b < 8; ++b) (rg_set_cell)(two[i], 0, b, b < 4 ? 6 : 7, b % 4); // as the game does
        rg_set_loop_bars(two[i], 8);
        rg_set_playing(two[i], 1);
    }
    float *x = frames_alloc(bar), *y = frames_alloc(bar);
    for (uint32_t n = bar / 8u, i = 0; i < 8u; ++i) { rg_render(e, x + (size_t)i * n * 2u, n); rg_render(all, y + (size_t)i * n * 2u, n); }
    CHECK(peak_of(x, bar * 2u) == 0.0f && peak_of(y, bar * 2u) > 0.05f, "a riff that is not loaded is silent");
    (void)ready(e, 6);
    rg_render(e, x, bar); rg_render(all, y, bar);
    CHECK(max_diff(x + bar, y + bar, bar) < 2e-3f && peak_of(x + bar, bar) > 0.05f, "once it is, it joins in where it would be");

    // Another riff in its place, not loaded yet.
    (rg_set_cell)(e, 0, 2, 11, 2);
    rg_render(e, x, bar / 2u); rg_render(all, y, bar / 2u);
    CHECK(max_diff(x, y, bar) < 2e-3f, "until the next one is loaded, the last one goes on");
    (void)ready(e, 11);
    (rg_set_cell)(all, 0, 2, 11, 2);
    rg_render(e, x, bar / 2u); rg_render(all, y, bar / 2u);
    CHECK(max_diff(x, y, bar) < 2e-3f, "and then gives way to it");

    // Forgetting. What is in the song stays, whatever the limit.
    for (int i = 1; i < 40; ++i) (void)ready(e, i);
    (void)ready(e, 7);
    const size_t before = rg_loaded_bytes(e);
    (rg_audition)(e, 9);
    (rg_audition)(e, 0);
    rg_keep(e, before - 1u);
    CHECK(rg_loaded_bytes(e) < before && rg_loaded(e, 9) && rg_loaded(e, 6) && !rg_loaded(e, 1), "over the limit, what was not used for the longest time goes first");
    rg_keep(e, 0);
    int kept = 0;
    for (int i = 1; i <= RG_RIFFS; ++i) kept += rg_loaded(e, i);
    CHECK(kept == 3 && rg_loaded(e, 6) && rg_loaded(e, 7) && rg_loaded(e, 11), "but never what is in the song");
    for (int i = 0; i < 6; ++i) { rg_render(e, x, bar); rg_render(all, y, bar); rg_keep(e, 0); }
    CHECK(max_diff(x, y, bar * 2u) < 2e-3f && peak_of(x, bar * 2u) > 0.05f, "which plays on as if nothing had happened");

    // Everything at once: playing, loading on other threads and forgetting.
    int fine = 1;
    for (int round = 0; round < 60; ++round) {
        const int32_t some[4] = {1 + round * 2, 2 + round * 2, (3 + round) | RG_DOUBLE_TIME, 6};
        rg_load(e, some, 4);
        (rg_audition)(e, some[round % 3]);
        rg_render(e, x, 480);
        rg_keep(e, 3000000);
        rg_render(e, x, 480);
        fine &= peak_of(x, 960) < 1.0f;
    }
    CHECK(fine && rg_loaded_bytes(e) < 12000000, "loading and forgetting while it plays");
    free(x); free(y);
    rg_destroy(e); rg_destroy(all);
}

static void test_long_song(void) {
    rg_engine *e = new_engine();
    const uint32_t bar = rg_frames_per_bar(e);
    place(e, 7, RG_BARS - 4, 6);
    place(e, 0, 0, 1);
    rg_set_cell(e, 0, RG_BARS, 1, 0); // past the end
    rg_set_loop_bars(e, RG_BARS + 5);
    rg_seek(e, RG_BARS - 1);
    rg_seek(e, RG_BARS);
    rg_set_playing(e, 1);
    float *x = frames_alloc(bar * 2u);
    rg_render(e, x, bar / 2u);
    rg_state s;
    rg_read_state(e, &s);
    CHECK(s.position_bars == RG_BARS - 0.5 && s.level[7] > 0.01f && s.level[0] == 0.0f, "a song can have %d bars, and its last one is heard", RG_BARS);
    rg_render(e, x, bar);
    rg_read_state(e, &s);
    CHECK(s.position_bars == 0.5 && s.level[0] > 0.01f, "and then it starts again");
    free(x);
    rg_destroy(e);
}

// --- The user's own sounds ---------------------------------------------------
// A recording to work with: one of the riffs, as if played at another tempo. At that speed the notes ring as they do at 108.
static int16_t *recording(int riff, double tempo, int copies, uint32_t lead, uint32_t *frames, uint32_t *length) {
    const uint32_t step = (uint32_t)lround(g_rate * 60.0 / tempo / 4.0), body = step * 16u * rg_riff_bars(riff), total = body + step * 16u;
    const rg_kit kit = {g_kit, g_kit_bytes};
    float *lr = frames_alloc(total), *all = frames_alloc(lead + body * (uint32_t)copies + total);
    if (!rg_render_riff(riff, &kit, g_rate, step, lr, body, total, NULL)) exit(2);
    *frames = lead + body * (uint32_t)copies;
    *length = body;
    for (int c = 0; c < copies; ++c)
        for (uint32_t i = 0; i < total * 2u; ++i) {
            size_t at = (size_t)c * body * 2u + i;
            if (!lead) at %= (size_t)body * (uint32_t)copies * 2u; // a loop: what rings on is heard at its beginning
            all[lead * 2u + at] += lr[i];
        }
    int16_t *pcm = malloc((size_t)*frames * 4u);
    if (!pcm) exit(2);
    for (size_t i = 0; i < (size_t)*frames * 2u; ++i) pcm[i] = (int16_t)(fmaxf(-1.0f, fminf(1.0f, all[i])) * 32000.0f);
    free(lr); free(all);
    return pcm;
}

static double tempo_of(const rg_cut *c) { return c->bars * 240.0 * g_rate / c->length; }

static void test_listening(void) {
    static const int loops[] = {1, 3, 6, 9, 11, 16, 21, 34, 37, 48, 59};
    static const double tempos[] = {82, 97.3, 124, 140};
    int exact = 0, tried = 0, near_ = 0, songs = 0;
    for (size_t i = 0; i < sizeof loops / sizeof *loops; ++i)
        for (size_t t = i % 2u; t < 4u; t += 2u, ++tried) {
            uint32_t frames, length;
            rg_heard h;
            int16_t *pcm = recording(loops[i], tempos[t], 1, 0, &frames, &length);
            rg_listen(pcm, frames, (uint32_t)g_rate, 0.0, 0, 4, &h);
            exact += h.steady && h.copies == 1 && h.cut.start < (uint32_t)g_rate / 100u && (uint32_t)h.cut.bars == rg_riff_bars(loops[i]) && fabs(tempo_of(&h.cut) / tempos[t] - 1.0) < 0.002;
            free(pcm);
            pcm = recording(loops[i], tempos[t], 8 / (int)rg_riff_bars(loops[i]) * 2, 31234, &frames, &length);
            rg_listen(pcm, frames, (uint32_t)g_rate, 0.0, 0, 4, &h);
            near_ += h.steady && fabs(tempo_of(&h.cut) / tempos[t] - 1.0) < 0.003;
            ++songs;
            free(pcm);
        }
    CHECK(exact >= tried - 2, "loops: tempo, length and beginning are found (%d of %d)", exact, tried);
    CHECK(near_ >= songs - 2, "and the tempo of something longer (%d of %d)", near_, songs);

    uint32_t frames, length;
    rg_heard h;
    int16_t *pcm = recording(1, 100.0, 1, 0, &frames, &length);
    rg_listen(pcm, length / 2u, (uint32_t)g_rate, 100.0, 0, 4, &h);
    CHECK(h.copies == 2 && h.cut.bars == 2 && labs((long)h.cut.length - (long)length) < 20, "a single bar is to be repeated");
    free(pcm);

    pcm = recording(53, 90.0, 1, 0, &frames, &length); // a slow string section: nobody could say
    rg_listen(pcm, frames, (uint32_t)g_rate, 0.0, 0, 4, &h);
    CHECK(!h.steady && h.cut.length == rg_own_length(h.cut.bars, 4, (uint32_t)g_rate), "without a beat it keeps its own speed");
    rg_listen(pcm, frames, (uint32_t)g_rate, 90.0, 0, 4, &h);
    CHECK(h.steady && labs((long)h.cut.length - (long)length) < 400 && h.cut.bars == 4, "unless the tempo is given");
    memset(pcm, 0, (size_t)frames * 4u);
    rg_listen(pcm, frames, (uint32_t)g_rate, 0.0, 0, 4, &h);
    CHECK(!h.steady && rg_cut_valid(&h.cut, frames, (uint32_t)g_rate), "silence is no trouble");

    // Anything at all: noise, clicks, stubs.
    int valid = 1;
    for (int round = 0; round < 300; ++round) {
        const uint32_t n = 1u + any(round % 10 ? 3000u : (uint32_t)g_rate * 3u), rate = round % 3 ? (uint32_t)g_rate : 8000u + any(42001u);
        for (uint32_t i = 0; i < n * 2u && i < frames * 2u; ++i) pcm[i] = (int16_t)(round % 2 ? any(65536u) : (any(400) ? 0u : any(65536u)));
        rg_listen(pcm, n < frames ? n : frames, rate, round % 5 ? 0.0 : (double)any(400), round % 3 == 0, 4, &h);
        valid &= rg_cut_valid(&h.cut, n < frames ? n : frames, rate) && (h.copies == 1 || h.copies == 2);
    }
    CHECK(valid, "whatever it hears, the cut it suggests is a possible one");
    free(pcm);
}

// Hits of noise at known places over a held chord; `mark` gives the places.
static int16_t *hits(uint32_t frames, const uint32_t *mark, int count) {
    int16_t *pcm = malloc((size_t)frames * 4u);
    if (!pcm) exit(2);
    for (uint32_t i = 0; i < frames; ++i) {
        double v = 0.03 * sin(i * 6.2831853 * 220.0 / g_rate) + 0.03 * sin(i * 6.2831853 * 277.2 / g_rate);
        for (int k = 0; k < count; ++k)
            if (i >= mark[k] && i < mark[k] + (uint32_t)(0.2 * g_rate)) v += any_level() * 0.5 * exp(-(double)(i - mark[k]) / (0.02 * g_rate));
        pcm[i * 2u] = pcm[i * 2u + 1u] = (int16_t)(v * 30000.0);
    }
    return pcm;
}

static double loud_in(const float *lr, uint32_t from, uint32_t n) {
    double p = 0.0;
    for (uint32_t i = from; i < from + n; ++i) p += (double)lr[i * 2u] * lr[i * 2u];
    return sqrt(p / n);
}

static void test_fitting(void) {
    const uint32_t rate = (uint32_t)g_rate, own = rg_own_length(2, 4, rate), ms = rate / 1000u;
    static const double tempos[] = {70, 95, 120, 150};
    int placed = 1;
    double again = 0.0;
    for (int t = 0; t < 4; ++t) {
        const uint32_t length = (uint32_t)(2 * 240.0 * g_rate / tempos[t]);
        uint32_t mark[16];
        for (int k = 0; k < 16; ++k) mark[k] = (uint32_t)((uint64_t)length * (uint32_t)k / 16u) + 200u;
        int16_t *pcm = hits(length + rate, mark, 16);
        const rg_cut cut = {0, length, 2, 0, 4};
        rg_sound *s = rg_fit(pcm, length + rate, rate, &cut, g_rate);
        uint32_t body;
        if (!s || rg_sound_frames(s, &body) <= body || body != own) { CHECK(0, "fits"); exit(2); }
        float *x = frames_alloc(body);
        rg_sound_read(s, 0, body, x);
        for (int k = 0; k < 16; ++k) {
            const uint32_t at = (uint32_t)((double)mark[k] * own / length);
            const double hit = loud_in(x, at + ms, 5u * ms);
            if (at > 12u * ms && loud_in(x, at - 7u * ms, 5u * ms) > 0.25 * hit) placed = 0; // early
            if (loud_in(x, at, 3u * ms) < 0.4 * hit) placed = 0;                              // late
            for (uint32_t i = at + 70u * ms; i + 15u * ms < at + own / 16u; i += 5u * ms) again = fmax(again, loud_in(x, i, 5u * ms) / hit);
        }
        free(x); free(pcm);
        rg_sound_free(s);
    }
    CHECK(placed, "every hit lands where it belongs, to within 2 ms, from 70 to 150 BPM");
    CHECK(again < 0.4, "and is heard once (between hits %.2f of one at most)", again);

    // A chord, stretched and moved: only its own notes may sound.
    double worst = -200.0;
    for (int t = 0; t < 4; ++t) {
        const uint32_t length = (uint32_t)(4 * 240.0 * g_rate / tempos[t]);
        static const double note[4] = {110.0, 220.5, 277.3, 659.3};
        int16_t *pcm = malloc((size_t)length * 4u);
        if (!pcm) exit(2);
        for (uint32_t i = 0; i < length; ++i) {
            double v = 0.0;
            for (int k = 0; k < 4; ++k) v += 0.2 * sin(6.283185307179586 * note[k] * i / g_rate);
            pcm[i * 2u] = pcm[i * 2u + 1u] = (int16_t)lrint(v * 32000.0);
        }
        const rg_cut cut = {0, length, 4, t * 3 - 4, 4};
        rg_sound *s = rg_fit(pcm, length, rate, &cut, g_rate);
        if (!s) exit(2);
        enum { N = 9600 };
        float *x = frames_alloc(N);
        static double y[N];
        for (uint32_t at = own / 2u; at + N < own * 2u; at += own / 2u) {
            rg_sound_read(s, at, N, x);
            double all = 0.0, rest = 0.0;
            for (int i = 0; i < N; ++i) { y[i] = x[i * 2]; all += y[i] * y[i]; }
            for (int round = 0; round < 6; ++round)
                for (int k = 0; k < 4; ++k) {
                    const double w = 6.283185307179586 * note[k] * pow(2.0, cut.semitones / 12.0) / g_rate;
                    double a = 0.0, b = 0.0;
                    for (int i = 0; i < N; ++i) { a += y[i] * cos(w * i); b += y[i] * sin(w * i); }
                    for (int i = 0; i < N; ++i) y[i] -= 2.0 / N * (a * cos(w * i) + b * sin(w * i));
                }
            for (int i = 0; i < N; ++i) rest += y[i] * y[i];
            worst = fmax(worst, 10.0 * log10(rest / all));
        }
        free(x); free(pcm);
        rg_sound_free(s);
    }
    CHECK(worst < -36.0, "a chord keeps its notes and nothing else (%.0f dB)", worst);

    // At its own speed a recording is not touched, but for its loudness.
    uint32_t frames, length, body;
    int16_t *pcm = recording(11, RG_BPM, 1, 0, &frames, &length);
    const rg_cut same = {0, rg_own_length(4, 4, rate), 4, 0, 4};
    rg_sound *s = rg_fit(pcm, frames, rate, &same, g_rate);
    rg_sound_frames(s, &body);
    float *x = frames_alloc(body);
    rg_sound_read(s, 0, body, x);
    double ab = 0.0, bb = 0.0, off = 0.0;
    for (uint32_t i = 0; i < body * 2u; ++i) { ab += (double)x[i] * pcm[i]; bb += (double)pcm[i] * pcm[i]; }
    for (uint32_t i = 0; i < (body - ms * 4u) * 2u; ++i) off = fmax(off, fabs(x[i] - pcm[i] * ab / bb));
    CHECK(off < 2e-4, "at its own speed a recording is not changed (off by %.6f)", off);
    rg_sound_free(s);

    // What a song file keeps, a second around the cut, gives the same sound to the bit.
    const rg_cut inner = {rate * 2u, own * 9u / 10u, 2, 3, 4}, kept = {rate, inner.length, 2, 3, 4};
    rg_sound *a = rg_fit(pcm, frames, rate, &inner, g_rate), *b = rg_fit(pcm + (size_t)rate * 2u, inner.length + rate * 2u, rate, &kept, g_rate);
    float *y = frames_alloc(own);
    rg_sound_read(a, 0, own, x);
    rg_sound_read(b, 0, own, y);
    CHECK(max_diff(x, y, (size_t)own * 2u) == 0.0f, "only the sound around the cut matters");
    rg_dsp_portable(1);
    rg_sound *c = rg_fit(pcm, frames, rate, &inner, g_rate);
    rg_sound_read(c, 0, own, y);
    rg_dsp_portable(0);
    CHECK(max_diff(x, y, (size_t)own * 2u) == 0.0f, "and the C loops give the same as the assembly");
    rg_sound_free(a); rg_sound_free(b); rg_sound_free(c);

    int refused = 1, fine = 1;
    const rg_cut bad[] = {{0, 0, 4, 0, 4}, {frames, own, 2, 0, 4}, {0, own, 3, 0, 4}, {0, own, 2, 13, 4}, {0, 0xffffffffu, 4, 0, 4}, {0, 1000, 2, 0, 4}, {0, own, 2, 0, 5}};
    for (size_t i = 0; i < sizeof bad / sizeof *bad; ++i) refused &= rg_fit(pcm, frames, rate, &bad[i], g_rate) == NULL;
    for (int round = 0; round < 12; ++round) { // cuts that run past the end, at odd rates, of very little
        const uint32_t odd = round % 2 ? 44100u : 8000u + any(42000u), n = round % 3 ? 1u + any(frames) : 1u + any(50);
        const rg_cut cut = {any(n), (uint32_t)(2 * 240.0 * odd / (41.0 + any(198))), 2, (int32_t)any(25) - 12, 4};
        rg_sound *r = rg_fit(pcm, n, odd, &cut, g_rate);
        if (!r) { fine = 0; continue; }
        rg_sound_read(r, 0, own, y);
        for (uint32_t i = 0; i < own * 2u; ++i) fine &= isfinite(y[i]) && fabsf(y[i]) <= 0.91f;
        rg_sound_free(r);
    }
    CHECK(refused, "cuts that cannot be are refused");
    CHECK(fine, "and any other gives a sound");
    free(x); free(y); free(pcm);
}

static void test_sounds(void) {
    enum { ID = RG_FIRST_SOUND + 3, BLOCK = 480 };
    rg_engine *e = new_engine();
    const uint32_t rate = (uint32_t)g_rate, bar = rg_frames_per_bar(e);
    uint32_t frames, length;
    int16_t *pcm = recording(6, 97.0, 1, 0, &frames, &length);
    const rg_cut four = {0, length, 4, 0, 4}, two = {0, length / 2u, 2, 0, 4};
    CHECK(!rg_bars_of(e, ID) && !rg_riff_frames(e, ID, NULL), "a sound is not there before it is made");
    rg_set_cell(e, 0, 0, ID, 0);
    rg_set_sound(e, ID, rg_fit(pcm, frames, rate, &two, g_rate));
    rg_set_room(e, 0.0f);
    CHECK(rg_bars_of(e, ID) == 2 && rg_bars_of(e, ID | RG_HALF_TIME) == 4 && rg_bars_of(e, ID | RG_DOUBLE_TIME) == 1 && !rg_bars_of(e, ID + 1), "then it is a riff like any other, half time and all");
    for (int b = 0; b < 2; ++b) rg_set_cell(e, 0, b, ID, b);
    for (int b = 0; b < 4; ++b) rg_set_cell(e, 1, b, 1, b % 2);
    rg_set_muted(e, 1, 1);
    rg_set_lead(e, 0, 3, ID);
    rg_set_loop_bars(e, 4);
    rg_set_playing(e, 1);
    float *x = frames_alloc(bar * 8u), *y = frames_alloc(bar * 2u);
    rg_render(e, x, bar * 8u);
    rg_riff_read(e, ID, 0, bar * 2u, y);
    float off = 0.0f;
    for (uint32_t i = rate / 100u; i < bar * 4u; ++i) off = fmaxf(off, fabsf(x[i + bar * 8u] - clipped(y[i]))); // the lead-in rings on for a moment
    CHECK(off < 1e-4f, "it plays as it is, from its first bar");
    CHECK(peak_of(x + bar * 5u, bar) == 0.0f && peak_of(x + bar * 7u, bar) > 0.02f, "and leads in like the others");

    // Changed all the time while it plays and is listened to: no clicks, and nothing used after it is gone.
    float jump = 0.0f, usual = 0.0f, last = 0.0f;
    for (uint32_t i = 1; i < bar * 4u; ++i) usual = fmaxf(usual, fabsf(x[i * 2u] - x[i * 2u - 2u]));
    rg_audition(e, ID | RG_HALF_TIME);
    for (int round = 0; round < 40; ++round) {
        rg_cut cut = round % 3 ? two : four;
        cut.start = any(frames / 4u);
        rg_set_sound(e, ID, round % 7 == 6 ? NULL : rg_fit(pcm, frames, rate, &cut, g_rate));
        for (int n = 0; n < 1 + round % 5; ++n) {
            rg_render(e, x, BLOCK);
            for (uint32_t i = 0; i < BLOCK; ++i) { jump = fmaxf(jump, fabsf(x[i * 2u] - last)); last = x[i * 2u]; }
        }
    }
    CHECK(jump < usual * 2.5f + 0.02f, "it can be changed while it plays, without a click (%.3f, usually %.3f)", jump, usual);
    rg_set_sound(e, ID, NULL);
    for (int n = 0; n < 200; ++n) rg_render(e, x, BLOCK);
    CHECK(peak_of(x, BLOCK * 2u) == 0.0f && !rg_bars_of(e, ID), "taken away, it is silent, wherever it was placed");
    rg_set_sound(e, 5, rg_fit(pcm, frames, rate, &two, g_rate));
    rg_set_sound(e, ID, rg_fit(pcm, frames, rate, &two, 44100.0 + (g_rate == 44100.0)));
    CHECK(rg_bars_of(e, 5) == rg_riff_bars(5) && !rg_bars_of(e, ID), "the built-in riffs cannot be replaced, nor sounds made for another rate used");

    // And in a file.
    rg_set_sound(e, ID, rg_fit(pcm, frames, rate, &four, g_rate));
    for (int b = 0; b < 4; ++b) rg_set_cell(e, 0, b, ID, b);
    rg_take *t = rg_record(e);
    while (t && rg_take_listen(t) < 1.0) {}
    CHECK(t && rg_take_has(t, 0) && !rg_take_has(t, 1), "it is exported too");
    rg_take_free(t);
    free(x); free(y); free(pcm);
    rg_destroy(e);
}

// --- Three beats in a bar, and what goes with what -----------------------------
static void test_meters(void) {
    rg_engine *four = new_engine();
    g_beats = 3;
    rg_engine *e = new_engine();
    g_beats = 4;
    rg_set_room(e, 0.0f);
    CHECK(rg_beats(e) == 3 && rg_beats(four) == 4 && rg_frames_per_bar(e) * 4u == rg_frames_per_bar(four) * 3u, "a bar of three is three quarters as long");
    CHECK(!rg_create(g_rate, 5, g_kit, g_kit_bytes) && !rg_create(g_rate, 0, g_kit, g_kit_bytes), "other time signatures are refused");
    int apart = 1, count[2] = {0, 0};
    for (int r = 1; r <= RG_RIFFS; ++r) {
        const int three = rg_get_riff(r)->beats == 3;
        ++count[three];
        apart &= rg_bars_of(e, r) == (three ? rg_riff_bars(r) : 0u) && rg_bars_of(four, r) == (three ? 0u : rg_riff_bars(r));
    }
    CHECK(apart, "each has the riffs of its own kind (%d in four, %d in three)", count[0], count[1]);

    int waltz = 1;
    while (!rg_bars_of(e, waltz)) ++waltz;
    const uint32_t bar = rg_frames_per_bar(e), bars = rg_bars_of(e, waltz);
    float *x = frames_alloc(bar * 4u), *y = frames_alloc(bar * bars);
    rg_set_cell(e, 1, 0, 1, 0); // one in four: nothing is to be heard
    for (uint32_t b = 0; b < bars; ++b) rg_set_cell(e, 0, (int)b, waltz, (int)b);
    rg_set_loop_bars(e, (int)bars);
    rg_render(e, x, bar); // until the room is gone
    rg_set_playing(e, 1);
    rg_render(e, x, bar * bars);
    rg_riff_read(e, waltz, 0, bar * bars, y);
    float off = 0.0f;
    for (uint32_t i = (uint32_t)g_rate / 100u * 2u; i < bar * bars * 2u; ++i) off = fmaxf(off, fabsf(x[i] - clipped(y[i])));
    CHECK(off < 1e-4f, "%s plays as it is, and a riff in four beside it stays silent", rg_get_riff(waltz)->name);

    // A recording in three.
    const uint32_t rate = (uint32_t)g_rate, n = bar * bars;
    int16_t *pcm = malloc((size_t)n * 4u);
    if (!pcm) exit(2);
    for (size_t i = 0; i < (size_t)n * 2u; ++i) pcm[i] = (int16_t)(fmaxf(-1.0f, fminf(1.0f, y[i])) * 32000.0f);
    rg_heard h;
    rg_listen(pcm, n, rate, 108.0, 0, 3, &h);
    CHECK(h.cut.beats == 3 && labs((long)h.cut.length * h.copies - (long)n) < 400, "a recording in three is cut into bars of three");
    const rg_cut cut = {0, n, (int32_t)bars, 0, 3}, wrong = {0, n, (int32_t)bars, 0, 4};
    rg_set_sound(e, RG_FIRST_SOUND, rg_fit(pcm, n, rate, &wrong, g_rate));
    CHECK(!rg_bars_of(e, RG_FIRST_SOUND), "one made for bars of four is refused");
    rg_set_sound(e, RG_FIRST_SOUND, rg_fit(pcm, n, rate, &cut, g_rate));
    CHECK(rg_bars_of(e, RG_FIRST_SOUND) == bars, "and one made for three is used");
    free(pcm); free(x); free(y);
    rg_destroy(e); rg_destroy(four);
}

static void test_matches(void) {
    rg_engine *e = new_engine();
    int32_t riffs[RG_RIFFS];
    rg_profile *p[RG_RIFFS], *again = NULL;
    int n = 0;
    for (int r = 1; r <= RG_RIFFS; ++r)
        if (rg_bars_of(e, r)) riffs[n++] = r;
    rg_profiles_of(e, riffs, n, p);
    int grades[2][4] = {{0}}, even = 1, made = 1; // [different families]
    float why[2], back[2];
    for (int a = 0; a < n; ++a) made &= p[a] != NULL;
    CHECK(made && !rg_profile_of(e, 0) && !rg_profile_of(e, RG_RIFFS + 1), "every riff can be measured, and nothing else");
    for (int a = 0; a < n; ++a)
        for (int b = a + 1; b < n; ++b) {
            const rg_match m = rg_match_of(p[a], p[b], why);
            even &= m == rg_match_of(p[b], p[a], back) && fabsf(why[0] - back[0]) < 1e-3f && fabsf(why[1] - back[1]) < 1e-3f;
            ++grades[rg_get_riff(riffs[a])->family != rg_get_riff(riffs[b])->family][m];
        }
    again = rg_profile_of(e, riffs[7]);
    float one[2], two[2];
    rg_match_of(p[7], p[20], one);
    rg_match_of(again, p[20], two);
    CHECK(even && memcmp(one, two, sizeof one) == 0, "it makes no difference which comes first, nor how they are measured");
    const int others = grades[1][0] + grades[1][1] + grades[1][2] + grades[1][3];
    CHECK(grades[1][RG_CLASH] * 50 < others && grades[1][RG_GOOD] * 10 > others * 6,
          "riffs of different families mostly go together (%d good, %d workable, %d allowable, %d not)", grades[1][3], grades[1][2], grades[1][1], grades[1][0]);
    rg_profile_free(again);

    // A tune, and the same a semitone up against the riffs it goes with.
    const int tunes[] = {9, 13, 14, 15}; // chords and leads
    int right = 0, wrong = 0, tried = 0;
    for (size_t t = 0; t < sizeof tunes / sizeof *tunes; ++t) {
        uint32_t frames, length;
        int16_t *pcm = recording(tunes[t], 108.0, 1, 0, &frames, &length);
        const int32_t bars = (int32_t)rg_riff_bars(tunes[t]);
        for (int up = 0; up < 2; ++up) {
            const rg_cut cut = {0, length, bars, up, 4};
            rg_set_sound(e, RG_FIRST_SOUND, rg_fit(pcm, frames, (uint32_t)g_rate, &cut, g_rate));
            rg_profile *q = rg_profile_of(e, RG_FIRST_SOUND);
            if (!q) exit(2);
            for (int a = 0; a < n; ++a) {
                const uint32_t f = rg_get_riff(riffs[a])->family;
                if (f != 2 && f != 3) continue;
                rg_match_of(q, p[a], why);
                if (up) { ++tried; wrong += why[0] > 0.3f; } else right += why[0] <= 0.3f;
            }
            rg_profile_free(q);
        }
        free(pcm);
    }
    CHECK(right * 10 >= tried * 9 && wrong * 10 >= tried * 5, "tunes in the key fit chords and leads (%d of %d); a semitone up, %d of them rub", right, tried, wrong);
    for (int a = 0; a < n; ++a) rg_profile_free(p[a]);
    rg_profile_free(NULL);
    rg_destroy(e);
}

int main(int argc, char **argv) {
    const int group = argc > 1 ? atoi(argv[1]) : 0;
    g_kit = load_kit(&g_kit_bytes);
    if (argc > 2 && rg_dsp_portable(1)) return 2;
    if (!group || group == 11) test_kernels();
    if (!group || group == 25) test_riffs_either_way();
    if (!group || group == 26) test_playing_either_way();
    if (!group || group == 15) test_export();
    if (!group || group == 24) test_room();
    if (!group || group == 16) test_listening();
    if (!group || group == 17) test_fitting();
    if (!group || group == 18) test_sounds();
    if (!group || group == 19) { test_meters(); test_matches(); }
    if (!group || group == 1) { test_riffs(4); test_riffs(3); test_speed(); }
    if (!group || group == 2) { test_riff_starts_at_its_beginning(); test_loop_wraps_on_the_beat(); }
    if (!group || group == 3) test_block_size_does_not_matter();
    if (!group || group == 4) test_odd_sample_rates();
    if (!group || group == 5) test_edits_do_not_click();
    if (!group || group == 6) test_preview_is_in_time();
    if (!group || group == 7) { test_mute_and_bad_input(); test_volume(); test_long_song(); test_catalogue(); test_loading(); }
    if (!group || group == 8) { test_damaged_kit(); test_randomly_damaged_kits(0); }
    for (int q = 1; q < 8; ++q) // 20,000 in all
        if (!group || group == (q < 4 ? 11 : 16) + q) test_randomly_damaged_kits((uint32_t)q);
    if (!group || group == 10) { test_lead_in(); test_half_time(); }
    if (!group || group == 9) {
        g_rate = 44100.0; // the other common device rate
        test_riff_starts_at_its_beginning();
        test_loop_wraps_on_the_beat();
    }
    free(g_kit);
    printf(failures ? "\n%d FAILED\n" : "\nall passed\n", failures);
    return failures != 0;
}
