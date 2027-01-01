// Reads riff_kit.bin for the command-line programs (the game reads it through Godot).
#pragma once

#include <stdio.h>
#include <stdlib.h>

static void *load_kit(size_t *bytes) {
    FILE *f = fopen(RG_KIT_PATH, "rb");
    if (!f) { fprintf(stderr, "cannot open %s (run tools/make_kit.py)\n", RG_KIT_PATH); exit(2); }
    fseek(f, 0, SEEK_END);
    *bytes = (size_t)ftell(f);
    rewind(f);
    void *data = malloc(*bytes);
    if (!data || fread(data, 1, *bytes, f) != *bytes) { fprintf(stderr, "cannot read the kit\n"); exit(2); }
    fclose(f);
    return data;
}
