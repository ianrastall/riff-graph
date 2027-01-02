// A song as sound files: 24-bit stereo WAV.
//
// Nothing is squeezed or clipped. The whole song is turned up or down once, so that its loudest sample
// is 1 dB below full scale, and each track by the same amount: together they are exactly the song.
#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "rg_offline.h"
#include "rg_threads.h"

#define CEILING 0.8912509f // -1 dB
#define PIECE 4096u
enum { HEADER = 44, FRAME = 6 };

struct rg_take {
    float *track[RG_TRACKS]; // NULL if not heard
    uint32_t frames, rate;
    float gain;
};

// One frame of everything together.
static void together(const rg_take *t, size_t frame, float lr[2]) {
    lr[0] = lr[1] = 0.0f;
    for (int i = 0; i < RG_TRACKS; ++i)
        if (t->track[i]) {
            lr[0] += t->track[i][frame * 2u];
            lr[1] += t->track[i][frame * 2u + 1u];
        }
}

// The tracks one by one into the room, several at a time.
typedef struct echoes { const rg_room *room; rg_take *take; float **sends; volatile long next, failed; } echoes;

static void echo_some(void *job) {
    echoes *x = job;
    rg_tail tail;
    if (!rg_tail_make(&tail, x->room)) {
        x->failed = 1;
        return;
    }
    for (long i; (i = rg_next(&x->next)) < RG_TRACKS;)
        if (x->sends[i]) {
            rg_tail_clear(&tail);
            rg_tail_run(&tail, x->sends[i], x->take->track[i], x->take->frames);
        }
    rg_tail_free(&tail);
}

rg_take *rg_record(rg_engine *e) {
    rg_take *t = calloc(1, sizeof *t);
    if (!t) return NULL;
    int heard[RG_TRACKS], ok = 1;
    float *sends[RG_TRACKS] = {0};
    const uint32_t bar = rg_frames_per_bar(e), song = rg_offline_start(e, heard) * bar;
    t->frames = song + bar; // the longest a riff rings out
    t->rate = rg_sample_rate(e);
    for (int i = 0; i < RG_TRACKS; ++i) {
        if (!heard[i]) continue;
        t->track[i] = calloc((size_t)t->frames * 2u, sizeof(float));
        sends[i] = calloc(t->frames, sizeof(float));
        ok &= t->track[i] && sends[i];
    }

    for (uint32_t at = 0, n; ok && at < t->frames; at += n) {
        if (at == song) // what is playing rings out, and nothing follows
            for (int i = 0; i < RG_TRACKS; ++i)
                for (int b = 0; b < RG_BARS; ++b) {
                    rg_set_cell(e, i, b, 0, 0);
                    rg_set_lead(e, i, b, 0);
                }
        const uint32_t end = at < song ? song : t->frames;
        n = end - at < PIECE ? end - at : PIECE;
        float *to[RG_TRACKS], *into[RG_TRACKS];
        for (int i = 0; i < RG_TRACKS; ++i) to[i] = t->track[i] ? t->track[i] + (size_t)at * 2u : NULL;
        for (int i = 0; i < RG_TRACKS; ++i) into[i] = sends[i] ? sends[i] + at : NULL;
        rg_offline_render(e, to, into, n);
    }
    rg_set_playing(e, 0);
    echoes x = {.room = rg_offline_room(e), .take = t, .sends = sends};
    if (ok) rg_in_parallel(echo_some, &x, RG_TRACKS);
    for (int i = 0; i < RG_TRACKS; ++i) free(sends[i]);
    if (!ok || x.failed) {
        rg_take_free(t);
        return NULL;
    }

    float peak = 0.0f; // of a track too: alone, one can be louder than all of them together
    for (size_t f = 0; f < t->frames; ++f) {
        float lr[2];
        together(t, f, lr);
        peak = fmaxf(peak, fmaxf(fabsf(lr[0]), fabsf(lr[1])));
        for (int i = 0; i < RG_TRACKS; ++i)
            if (t->track[i]) peak = fmaxf(peak, fmaxf(fabsf(t->track[i][f * 2u]), fabsf(t->track[i][f * 2u + 1u])));
    }
    t->gain = peak > 1e-6f ? CEILING / peak : 0.0f;
    return t;
}

void rg_take_free(rg_take *t) {
    if (!t) return;
    for (int i = 0; i < RG_TRACKS; ++i) free(t->track[i]);
    free(t);
}

int rg_take_has(const rg_take *t, int32_t track) {
    if (t->gain <= 0.0f || track < RG_ALL_TRACKS || track >= RG_TRACKS) return 0;
    return track == RG_ALL_TRACKS || t->track[track] != NULL;
}

size_t rg_take_bytes(const rg_take *t) { return HEADER + (size_t)t->frames * FRAME; }

static void put16(uint8_t *p, uint32_t v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); }
static void put32(uint8_t *p, uint32_t v) { put16(p, v); put16(p + 2, v >> 16); }

static void put24(uint8_t *p, float v) {
    const int32_t s = (int32_t)lrintf(v * 8388607.0f);
    p[0] = (uint8_t)s; p[1] = (uint8_t)(s >> 8); p[2] = (uint8_t)(s >> 16);
}

void rg_take_wav(const rg_take *t, int32_t track, uint8_t *out) {
    const uint32_t data = t->frames * FRAME;
    memcpy(out, "RIFF....WAVEfmt ", 16);
    put32(out + 4, HEADER - 8 + data);
    put32(out + 16, 16);
    put16(out + 20, 1); // PCM
    put16(out + 22, 2);
    put32(out + 24, t->rate);
    put32(out + 28, t->rate * FRAME);
    put16(out + 32, FRAME);
    put16(out + 34, 24);
    memcpy(out + 36, "data", 4);
    put32(out + 40, data);
    out += HEADER;
    for (size_t f = 0; f < t->frames; ++f, out += FRAME) {
        float lr[2] = {0.0f, 0.0f};
        if (track == RG_ALL_TRACKS) together(t, f, lr);
        else if (rg_take_has(t, track)) memcpy(lr, t->track[track] + f * 2u, sizeof lr);
        put24(out, lr[0] * t->gain);
        put24(out + 3, lr[1] * t->gain);
    }
}
