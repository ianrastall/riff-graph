// Behaviour tests for the sound engine. Exit code 0 means everything passed.
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "load_kit.h"
#include "rg_core.h"
#include "rg_kit.h"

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

static rg_engine *new_engine(void) {
    rg_engine *e = rg_create(g_rate, g_kit, g_kit_bytes);
    if (!e) { fprintf(stderr, "engine did not start\n"); exit(2); }
    return e;
}

static void place(rg_engine *e, int track, int bar, int riff) {
    for (int b = 0; b < (int)rg_get_riff(riff)->bars; ++b) rg_set_cell(e, track, bar + b, riff, b);
}

static float *frames_alloc(size_t n) {
    float *p = calloc(n * 2u, sizeof(float));
    if (!p) exit(2);
    return p;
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

static void test_riffs(void) {
    rg_engine *e = new_engine();
    for (int r = 1; r <= RG_RIFFS; ++r) {
        uint32_t body, total;
        const float *s = rg_riff_samples(e, r, &body, &total);
        int finite = 1;
        for (size_t i = 0; i < (size_t)total * 2u; ++i) finite &= isfinite(s[i]) != 0;
        const float first = fmaxf(fabsf(s[0]), fabsf(s[1])), last = fmaxf(fabsf(s[total * 2u - 1u]), fabsf(s[total * 2u - 2u]));
        const float top = peak_of(s, (size_t)body * 2u);
        double energy = 0;
        for (size_t i = 0; i < (size_t)body * 2u; ++i) energy += (double)s[i] * s[i];
        CHECK(finite && first < 0.002f && last < 0.001f && top > 0.1f && top < 0.8f,
              "%-13s %u bar  peak %.2f  rms %.3f  starts %.4f  ends %.4f", rg_get_riff(r)->name,
              rg_get_riff(r)->bars, top, sqrt(energy / (body * 2.0)), first, last);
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
    uint8_t *real = g_kit;
    g_kit = humming_kit();
    rg_engine *a = new_engine(), *b = new_engine();
    free(g_kit);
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
            const uint32_t what = (turn / 9u) % 10u;
            if (what == 0) for (int s = 0; s < 4; ++s) rg_set_cell(b, 1, s, 0, 0);
            if (what == 1) place(b, 1, 0, 14);
            if (what == 2) rg_set_muted(b, 2, 1);
            if (what == 3) rg_set_muted(b, 2, 0);
            if (what == 4) rg_audition(b, 14);
            if (what == 5) rg_audition(b, 19);
            if (what == 6) rg_audition(b, 0);
            if (what == 8) rg_set_volume(b, 0, 0.1f);
            if (what == 9) rg_set_volume(b, 0, 1.0f);
            if (what == 7) rg_seek(b, (int32_t)(turn % 4u));
        }
        rg_render(b, y + (size_t)done * 2u, k);
    }
    const float calm = steepest(x, n), edited = steepest(y, n);
    CHECK(max_diff(x, y, (size_t)n * 2u) > 0.05f && edited < calm * 2.0f, "constant edits, mutes, volume changes, previews and jumps do not click (steepest %.4f vs %.4f untouched)", edited, calm);
    free(x); free(y);
    rg_destroy(a); rg_destroy(b);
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
    rg_engine *e = new_engine();
    const size_t bar = rg_frames_per_bar(e);
    const float *riff = rg_riff_samples(e, 27, NULL, NULL);
    float *x = frames_alloc(bar * 4u);
    place(e, 2, 0, 27);
    rg_set_loop_bars(e, 4);
    rg_set_playing(e, 1);
    for (int g = 0; g < 4; ++g) {
        rg_set_volume(e, 2, gains[g]);
        rg_set_volume(e, 1, 0.5f); // another track's volume must make no difference
        rg_set_volume(e, 2, NAN);  // ignored
        rg_set_volume(e, 7, 0.0f);
        rg_render(e, x, (uint32_t)bar * 4u);
        float off = 0.0f;
        for (size_t i = bar * 4u; i < bar * 8u; ++i) { // the last two bars: ramp and ring-out are long over
            const float v = riff[i] * gains[g];
            off = fmaxf(off, fabsf(x[i] - v * (27.0f + v * v) / (27.0f + 9.0f * v * v))); // through the soft clip
        }
        CHECK(off < 1e-5f, "volume %.2f plays at exactly that level", gains[g]);
    }
    free(x);
    rg_destroy(e);
}

static void test_mute_and_bad_input(void) {
    rg_engine *e = new_engine();
    const uint32_t bar = rg_frames_per_bar(e);
    place(e, 3, 0, 1);
    rg_set_muted(e, 3, 1);
    rg_set_playing(e, 1);
    float *x = frames_alloc(bar);
    rg_render(e, x, bar);
    CHECK(peak_of(x + (size_t)(g_rate * 0.02) * 2u, bar) < 1e-5f, "a muted track is silent");
    rg_set_cell(e, -1, 0, 1, 0); rg_set_cell(e, 0, 99, 1, 0); rg_set_cell(e, 0, 0, 77, 0); rg_set_cell(e, 0, 0, 1, 3);
    rg_set_muted(e, 9, 1); rg_seek(e, -4); rg_seek(e, 16); rg_audition(e, -2); rg_set_loop_bars(e, 0); rg_set_loop_bars(e, 500);
    rg_render(e, x, bar);
    CHECK(peak_of(x, bar * 2u) < 1e-5f && !rg_get_riff(0) && !rg_get_riff(RG_RIFFS + 1), "out-of-range input is ignored");
    free(x);
    rg_destroy(e);
}

static void test_damaged_kit(void) {
    int refused = !rg_create(g_rate, NULL, 0) && !rg_create(g_rate, g_kit, 6) && !rg_create(g_rate, g_kit, 300) &&
                  !rg_create(g_rate, g_kit, g_kit_bytes - 2);
    uint8_t *bad = malloc(g_kit_bytes);
    if (!bad) exit(2);
    memcpy(bad, g_kit, g_kit_bytes);
    memset(bad + 4, 0xff, 4); // absurd entry count
    refused &= !rg_create(g_rate, bad, g_kit_bytes);
    memcpy(bad, g_kit, g_kit_bytes);
    memset(bad + 8 + 20, 0xff, 4); // first sound points outside the file
    refused &= !rg_create(g_rate, bad, g_kit_bytes);
    memcpy(bad, g_kit, g_kit_bytes);
    bad[8] = 77; // a note the riffs need is gone
    refused &= !rg_create(g_rate, bad, g_kit_bytes);
    CHECK(refused, "a missing, cut-off or damaged kit is refused, not crashed on");
    free(bad);
}

// Random damage to the table: refused, or every sound still lies inside the file with usable numbers.
static void test_randomly_damaged_kits(void) {
    uint8_t *bad = malloc(g_kit_bytes);
    if (!bad) exit(2);
    memcpy(bad, g_kit, g_kit_bytes);
    uint32_t count, rng = 11;
    memcpy(&count, g_kit + 4, 4);
    const size_t table = 8 + (size_t)count * 24u;
    int sound = 1, accepted = 0;
    for (int round = 0; round < 20000; ++round) {
        for (int k = 0; k < 3; ++k) {
            rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5;
            bad[(rng >> 8) % table] = (uint8_t)rng;
        }
        const rg_kit kit = {bad, g_kit_bytes};
        if (rg_kit_valid(&kit)) {
            ++accepted;
            for (int what = 0; what < (KIT_BALAFON + 1) * 128; what += 1 + round % 7) {
                rg_kit_note n;
                if (!(what < 128 ? rg_kit_drum_hit(&kit, (rg_kit_drum)what, &n) : rg_kit_nearest(&kit, (rg_kit_instrument)(what / 128), what % 128, &n))) continue;
                sound &= n.frames > 0 && n.pcm >= bad && n.pcm + (size_t)n.frames * 2u <= bad + g_kit_bytes &&
                         fabs(n.midi) <= 144.0 && n.gain > 0.0 && n.gain <= 100.0;
            }
        }
        memcpy(bad, g_kit, table);
    }
    CHECK(sound && accepted > 0 && accepted < 20000, "20000 randomly damaged kits are refused or harmless (%d harmless)", accepted);
    free(bad);
}

static void test_odd_sample_rates(void) {
    static const double odd[] = {0.0, -1.0, 1e12, NAN, INFINITY};
    int fine = 1;
    for (int i = 0; i < 5; ++i) {
        rg_engine *e = rg_create(odd[i], g_kit, g_kit_bytes);
        fine &= e && fabs(rg_seconds_per_bar(e) - 4.0 * 60.0 / RG_BPM) < 0.001;
        rg_destroy(e);
    }
    CHECK(fine, "an impossible sample rate falls back to 48000");
}

static void test_speed(void) {
    clock_t t0 = clock();
    rg_engine *e = new_engine();
    const double build = (double)(clock() - t0) / CLOCKS_PER_SEC;
    busy_song(e);
    rg_audition(e, 9);
    const uint32_t n = (uint32_t)g_rate * 20u;
    float *x = frames_alloc(n);
    t0 = clock();
    for (uint32_t i = 0; i < n; i += 512u) rg_render(e, x, 512u);
    const double cpu = (double)(clock() - t0) / CLOCKS_PER_SEC / 20.0;
    CHECK(cpu < 0.05, "mixing uses %.2f%% of one core; riffs take %.2f s to build", cpu * 100.0, build);
    free(x);
    rg_destroy(e);
}

// Each group is a test of its own under ctest, so they run side by side; with no argument, everything runs.
int main(int argc, char **argv) {
    const int group = argc > 1 ? atoi(argv[1]) : 0;
    g_kit = load_kit(&g_kit_bytes);
    if (!group || group == 1) { test_riffs(); test_speed(); }
    if (!group || group == 2) { test_riff_starts_at_its_beginning(); test_loop_wraps_on_the_beat(); }
    if (!group || group == 3) test_block_size_does_not_matter();
    if (!group || group == 4) test_odd_sample_rates();
    if (!group || group == 5) test_edits_do_not_click();
    if (!group || group == 6) test_preview_is_in_time();
    if (!group || group == 7) { test_mute_and_bad_input(); test_volume(); }
    if (!group || group == 8) { test_damaged_kit(); test_randomly_damaged_kits(); }
    if (!group || group == 9) {
        g_rate = 44100.0; // the other common device rate
        test_riff_starts_at_its_beginning();
        test_loop_wraps_on_the_beat();
    }
    free(g_kit);
    printf(failures ? "\n%d FAILED\n" : "\nall passed\n", failures);
    return failures != 0;
}
