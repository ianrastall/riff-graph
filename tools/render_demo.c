// Writes a WAV of each riff played twice, plus a 16-bar demo song, into a folder.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../tests/load_kit.h"
#include "rg_core.h"

static void write_wav(const char *dir, const char *name, const float *lr, uint32_t frames, uint32_t rate) {
    char path[1024];
    snprintf(path, sizeof path, "%s/%s.wav", dir, name);
    FILE *f = fopen(path, "wb");
    if (!f) { fprintf(stderr, "cannot write %s\n", path); exit(1); }
    const uint32_t data = frames * 8u, riff = 36u + data, fmt = 16u, bytes = rate * 8u;
    const uint16_t kind = 3, channels = 2, align = 8, bits = 32; // 3 = IEEE float
    fwrite("RIFF", 1, 4, f); fwrite(&riff, 4, 1, f); fwrite("WAVEfmt ", 1, 8, f);
    fwrite(&fmt, 4, 1, f); fwrite(&kind, 2, 1, f); fwrite(&channels, 2, 1, f); fwrite(&rate, 4, 1, f);
    fwrite(&bytes, 4, 1, f); fwrite(&align, 2, 1, f); fwrite(&bits, 2, 1, f);
    fwrite("data", 1, 4, f); fwrite(&data, 4, 1, f); fwrite(lr, 8, frames, f);
    fclose(f);
}

static void place(rg_engine *e, int track, int bar, int riff) {
    for (int b = 0; b < (int)rg_riff_bars(riff); ++b) rg_set_cell(e, track, bar + b, riff, b);
}

int main(int argc, char **argv) {
    if (argc != 2) { fprintf(stderr, "usage: render_demo <folder>\n"); return 2; }
    const uint32_t rate = 48000;
    size_t kit_bytes;
    void *kit = load_kit(&kit_bytes);
    rg_engine *e = rg_create(rate, 4, kit, kit_bytes);
    if (!e || !rg_load(e, NULL, 0)) return 1;
    const uint32_t bar = rg_frames_per_bar(e);
    float *x = malloc((size_t)bar * 17u * 8u);
    if (!x) return 1;

    for (int r = 1; r <= RG_RIFFS; ++r) {
        if (!rg_bars_of(e, r)) continue; // in three
        const uint32_t n = rg_get_riff(r)->bars * bar * 2u;
        char name[32];
        rg_audition(e, 0); rg_render(e, x, bar);
        rg_audition(e, r); rg_render(e, x, n);
        snprintf(name, sizeof name, "%02d %s", r, rg_get_riff(r)->name);
        write_wav(argv[1], name, x, n, rate);
    }
    rg_audition(e, 0); rg_render(e, x, bar);

    static const int song[][3] = { // track, bar, riff
        {2, 0, 29}, {3, 2, 18}, {0, 2, 3},
        {0, 4, 21}, {0, 6, 21}, {1, 4, 24}, {2, 4, 27}, {3, 4, 32},
        {0, 8, 5}, {0, 10, 23}, {1, 8, 26}, {2, 8, 12}, {3, 8, 20},
        {0, 12, 22}, {0, 14, 22}, {1, 12, 25}, {2, 12, 28}, {3, 12, 31},
    };
    for (size_t i = 0; i < sizeof song / sizeof *song; ++i) place(e, song[i][0], song[i][1], song[i][2]);
    rg_set_playing(e, 1);
    rg_render(e, x, bar * 16u);
    rg_set_playing(e, 0);
    rg_render(e, x + (size_t)bar * 32u, bar);
    write_wav(argv[1], "demo song", x, bar * 17u, rate);
    free(x);
    rg_destroy(e);
    free(kit);
    return 0;
}
