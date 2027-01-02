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
enum { FRAME = RG_PIECE_BYTES / RG_PIECE };

// The song is made twice, a piece at a time: once to find its loudest sample, and once to write it. So it can be as long
// as anybody likes, and only one piece of it is ever in memory.
struct rg_take {
    rg_engine *e;
    int heard[RG_TRACKS];
    float *track[RG_TRACKS], *send[RG_TRACKS]; // of this piece; NULL if not heard
    rg_tail tail[RG_TRACKS];
    uint32_t song, frames, at, n; // at: how far this time round; n: in this piece
    float peak[RG_TRACKS + 1], gain;
    int listened;
    uint8_t *const *out; // for this piece, or NULL
    volatile long next;
};

static void begin(rg_take *t) {
    int heard[RG_TRACKS];
    (void)rg_offline_start(t->e, heard);
    t->at = 0;
    for (int i = 0; i < RG_TRACKS; ++i)
        if (t->track[i]) rg_tail_clear(&t->tail[i]);
}

static void put16(uint8_t *p, uint32_t v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); }
static void put32(uint8_t *p, uint32_t v) { put16(p, v); put16(p + 2, v >> 16); }

static void put24(uint8_t *p, float v) {
    const int32_t s = (int32_t)lrintf(v * 8388607.0f);
    p[0] = (uint8_t)s; p[1] = (uint8_t)(s >> 8); p[2] = (uint8_t)(s >> 16);
}

// Measures, or writes.
static void take_down(rg_take *t, const float *lr, int which) {
    const size_t samples = (size_t)t->n * 2u;
    if (!t->listened) {
        float top = t->peak[which];
        for (size_t i = 0; i < samples; ++i) top = fmaxf(top, fabsf(lr[i]));
        t->peak[which] = top;
    } else if (t->out[which]) {
        for (size_t i = 0; i < samples; ++i) put24(t->out[which] + i * 3u, lr[i] * t->gain);
    }
}

// The tracks go into the room one by one, several at a time.
static void finish_some(void *job) {
    rg_take *t = job;
    for (long i; (i = rg_next(&t->next)) < RG_TRACKS;)
        if (t->track[i]) {
            rg_tail_run(&t->tail[i], t->send[i], t->track[i], t->n);
            take_down(t, t->track[i], (int)i);
        }
}

static void make_piece(rg_take *t) {
    if (t->at == t->song) rg_offline_end(t->e, 1); // what is playing rings out, and nothing follows
    const uint32_t end = t->at < t->song ? t->song : t->frames;
    t->n = end - t->at < RG_PIECE ? end - t->at : RG_PIECE;
    for (int i = 0; i < RG_TRACKS; ++i)
        if (t->track[i]) {
            memset(t->track[i], 0, (size_t)t->n * 2u * sizeof(float));
            memset(t->send[i], 0, t->n * sizeof(float));
        }
    rg_offline_render(t->e, t->track, t->send, t->n);
    t->next = 0;
    rg_in_parallel(finish_some, t, RG_TRACKS);
    if (!t->listened || t->out[RG_TRACKS]) { // everything together
        float *all = NULL;
        for (int i = 0; i < RG_TRACKS; ++i) {
            if (!t->track[i]) continue;
            if (!all) all = t->track[i];
            else for (size_t s = 0; s < (size_t)t->n * 2u; ++s) all[s] += t->track[i][s];
        }
        if (all) take_down(t, all, RG_TRACKS);
        else if (t->listened) memset(t->out[RG_TRACKS], 0, (size_t)t->n * FRAME);
    }
    t->at += t->n;
}

rg_take *rg_record(rg_engine *e) {
    rg_take *t = calloc(1, sizeof *t);
    if (!t) return NULL;
    t->e = e;
    const uint32_t bar = rg_frames_per_bar(e);
    t->song = rg_offline_start(e, t->heard) * bar;
    t->frames = t->song + bar; // the longest a riff rings out
    for (int i = 0; i < RG_TRACKS; ++i) {
        if (!t->heard[i]) continue;
        t->track[i] = malloc(RG_PIECE * 2u * sizeof(float));
        t->send[i] = malloc(RG_PIECE * sizeof(float));
        if (!t->track[i] || !t->send[i] || !rg_tail_make(&t->tail[i], rg_offline_room(e))) {
            rg_take_free(t);
            return NULL;
        }
    }
    begin(t);
    return t;
}

double rg_take_listen(rg_take *t) {
    if (t->listened) return 1.0;
    make_piece(t);
    if (t->at < t->frames) return (double)t->at / (double)t->frames;
    float peak = 0.0f; // of a track too: alone, one can be louder than all of them together
    for (int i = 0; i <= RG_TRACKS; ++i) peak = fmaxf(peak, t->peak[i]);
    t->gain = peak > 1e-6f ? CEILING / peak : 0.0f;
    t->listened = 1;
    begin(t);
    return 1.0;
}

void rg_take_free(rg_take *t) {
    if (!t) return;
    rg_set_playing(t->e, 0);
    rg_offline_end(t->e, 0);
    for (int i = 0; i < RG_TRACKS; ++i) {
        free(t->track[i]);
        free(t->send[i]);
        rg_tail_free(&t->tail[i]);
    }
    free(t);
}

int rg_take_has(const rg_take *t, int32_t track) {
    if (!t->listened || t->gain <= 0.0f || track < RG_ALL_TRACKS || track >= RG_TRACKS) return 0;
    return track == RG_ALL_TRACKS || t->heard[track];
}

size_t rg_take_bytes(const rg_take *t) { return RG_WAV_HEAD + (size_t)t->frames * FRAME; }

void rg_take_head(const rg_take *t, uint8_t out[RG_WAV_HEAD]) {
    const uint32_t data = t->frames * FRAME, rate = rg_sample_rate(t->e);
    memcpy(out, "RIFF....WAVEfmt ", 16);
    put32(out + 4, RG_WAV_HEAD - 8 + data);
    put32(out + 16, 16);
    put16(out + 20, 1); // PCM
    put16(out + 22, 2);
    put32(out + 24, rate);
    put32(out + 28, rate * FRAME);
    put16(out + 32, FRAME);
    put16(out + 34, 24);
    memcpy(out + 36, "data", 4);
    put32(out + 40, data);
}

size_t rg_take_next(rg_take *t, uint8_t *const out[RG_TRACKS + 1]) {
    if (!t->listened || t->at >= t->frames) return 0;
    t->out = out;
    make_piece(t);
    t->out = NULL;
    for (int i = 0; i < RG_TRACKS; ++i)
        if (out[i] && !t->track[i]) memset(out[i], 0, (size_t)t->n * FRAME);
    return (size_t)t->n * FRAME;
}
