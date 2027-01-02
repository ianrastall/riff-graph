// Riff Graph sound engine: public C17 interface.
//
// Threading: rg_render() belongs to one audio thread. Every other function may
// be called from one control (UI) thread at the same time; some say that they may
// be called from others too. rg_render() neither locks nor allocates.
#pragma once

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define RG_TRACKS 8
#define RG_BARS 1024 // the longest song: 38 minutes in 4/4
#define RG_RIFFS 384 // riff ids are 1..RG_RIFFS; 0 means "nothing"
#define RG_BPM 108.0

// Added to the id of a two-bar riff: the same hits and notes, twice as far apart, so it lasts four bars.
// Every function below that takes a riff takes these too, except rg_get_riff().
#define RG_HALF_TIME 1024
// Likewise at double speed, in half the bars: one for two, two for four.
#define RG_DOUBLE_TIME 2048
#define RG_SPEEDS (RG_HALF_TIME | RG_DOUBLE_TIME)

typedef enum rg_family { RG_DRUMS = 0, RG_BASS, RG_CHORDS, RG_LEAD, RG_PERCUSSION, RG_STRINGS, RG_WINDS, RG_WORLD, RG_FAMILIES } rg_family;

typedef struct rg_riff_info {
    const char *name;
    rg_family family;
    uint32_t bars;  // 2 or 4
    uint32_t beats; // in a bar: 3 or 4
} rg_riff_info;

typedef struct rg_state {
    double position_bars;    // playhead, 0 .. loop_bars
    int32_t playing;
    float level[RG_TRACKS];  // smoothed loudness per track, 0..1
    float low, mid, high;    // smoothed loudness of the mix, 0..1
} rg_state;

typedef struct rg_engine rg_engine;

// An engine for songs with `beats` (3 or 4) in a bar. It has all riffs that have as many; for this engine there are no
// others. `kit` is the contents of riff_kit.bin, and has to stay where it is as long as the engine does. Returns NULL
// if out of memory or the kit is damaged. A rate outside 8000..384000 is taken as 48000.
rg_engine *rg_create(double sample_rate, uint32_t beats, const void *kit, size_t kit_bytes);
void rg_destroy(rg_engine *e);

// Riff catalogue. Returns NULL for an id outside 1..RG_RIFFS.
const rg_riff_info *rg_get_riff(int32_t riff);

uint32_t rg_riff_bars(int32_t riff); // 0 if there is no such riff

// A riff is `body` frames that loop, then a ring-out. Gives the length of both together; 0 if there is no such riff.
uint32_t rg_riff_frames(const rg_engine *e, int32_t riff, uint32_t *body);
// Control thread: copies `frames` of interleaved stereo, as the riff is mixed at full volume; loads it if need be. The
// range must lie inside the riff.
void rg_riff_read(rg_engine *e, int32_t riff, uint32_t from, uint32_t frames, float *lr);
// The body of a riff, likewise, without loading it: it is rendered and forgotten. Any thread, but for the user's sounds
// only the control thread. 0 if there is no such riff, or no memory.
int rg_look_at(const rg_engine *e, int32_t riff, float *lr);

// A riff is rendered when it is needed, which takes some hundredths of a second. Until then it is silent, or what it
// takes over from goes on.
int rg_load(rg_engine *e, const int32_t *riffs, int count); // any thread but the audio thread; NULL: all. 0 if memory ran out
int rg_loaded(const rg_engine *e, int32_t riff);
size_t rg_loaded_bytes(const rg_engine *e);
// Control thread: forgets riffs until those that are left take no more than this, first the ones that were not used for
// the longest time. None that is in the arrangement.
void rg_keep(rg_engine *e, size_t bytes);

uint32_t rg_beats(const rg_engine *e);
uint32_t rg_frames_per_bar(const rg_engine *e);
double rg_seconds_per_bar(const rg_engine *e);
uint32_t rg_sample_rate(const rg_engine *e);

// One grid cell. `bar_in_riff` says which bar of the riff this cell plays, so a
// 4-bar riff always starts from its own beginning wherever it is placed.
void rg_set_cell(rg_engine *e, int32_t track, int32_t bar, int32_t riff, int32_t bar_in_riff);
// From halfway through this bar, the riff's own last half bar rises under whatever the track is playing and
// leads into the riff in the next bar. 0 = no lead-in.
void rg_set_lead(rg_engine *e, int32_t track, int32_t bar, int32_t riff);
void rg_set_loop_bars(rg_engine *e, int32_t bars);
void rg_set_muted(rg_engine *e, int32_t track, int32_t muted);
void rg_set_volume(rg_engine *e, int32_t track, float gain); // 0..2; 1 = as recorded
void rg_set_room(rg_engine *e, float amount); // how much reverberation there is: 0..2; 1 = as calculated, and so at the start
void rg_set_playing(rg_engine *e, int32_t playing); // resumes from the start of the bar
void rg_seek(rg_engine *e, int32_t bar);
void rg_audition(rg_engine *e, int32_t riff); // 0 stops; in time with the song if playing

// Audio thread: writes interleaved stereo float frames.
void rg_render(rg_engine *e, float *out_lr, uint32_t frames);

void rg_read_state(rg_engine *e, rg_state *out);

// --- The user's own sounds ---
// A cut of a recording, fitted to the song, is a riff like any other: one of RG_SOUNDS ids from RG_FIRST_SOUND on.
// Recordings are 16-bit stereo. Everything here but rg_set_sound() may run on any thread.
#define RG_FIRST_SOUND 512
#define RG_SOUNDS 16
#define RG_LOWEST_RATE 8000
#define RG_HIGHEST_RATE 50000
#define RG_SLOWEST 40.0 // tempo of a recording
#define RG_FASTEST 240.0

typedef struct rg_cut {
    uint32_t start, length; // in frames of the recording; `length` takes up all the bars, and may run past the end
    int32_t bars;           // 2 or 4
    int32_t semitones;      // -12..12
    int32_t beats;          // in a bar: 3 or 4
} rg_cut;

typedef struct rg_heard {
    rg_cut cut;     // what seems best
    int32_t steady; // 0: no beat was found, and the cut keeps the recording's own speed
    int32_t copies; // 2: a single bar, that should follow itself once to make the cut complete
} rg_heard;

// `tempo`: if it is known beforehand, otherwise 0. `padded`: the file may have some silence added at its ends, as MP3 and
// M4A files have. `beats` in a bar: 3 or 4.
void rg_listen(const int16_t *lr, uint32_t frames, uint32_t rate, double tempo, int padded, int32_t beats, rg_heard *out);
int rg_cut_valid(const rg_cut *cut, uint32_t frames, uint32_t rate);
uint32_t rg_own_length(int32_t bars, int32_t beats, uint32_t rate); // the length of a cut that is played at its own speed

// Float stereo at another rate, as whole as it can be. NULL if memory runs out; free it with rg_samples_free().
float *rg_change_rate(const float *lr, uint32_t frames, uint32_t rate, uint32_t new_rate, uint32_t *new_frames);
void rg_samples_free(float *lr);

typedef struct rg_sound rg_sound;
// Changes the speed but not the pitch, except by `semitones`. NULL if the cut is not valid or memory runs out.
rg_sound *rg_fit(const int16_t *lr, uint32_t frames, uint32_t rate, const rg_cut *cut, double out_rate);
void rg_sound_free(rg_sound *s);
uint32_t rg_sound_frames(const rg_sound *s, uint32_t *body);
void rg_sound_read(const rg_sound *s, uint32_t from, uint32_t frames, float *lr);
// Control thread: makes it riff `id` of this engine, which owns it from now on, also while that riff plays.
// NULL takes the riff away. It has to be fitted for the engine's own rate.
void rg_set_sound(rg_engine *e, int32_t id, rg_sound *s);
uint32_t rg_bars_of(const rg_engine *e, int32_t riff); // like rg_riff_bars(), and for the user's sounds too

// --- What goes with what ---
// How two riffs sound together at full volume, by measurement: whether their notes clash, and whether they cover each
// other. Says nothing about taste.
typedef enum rg_match { RG_CLASH = 0, RG_ALLOWABLE, RG_WORKABLE, RG_GOOD } rg_match;
typedef struct rg_profile rg_profile; // all that has to be known of a riff for this
rg_profile *rg_profile_of(const rg_engine *e, int32_t riff); // threads as in rg_look_at(). NULL if there is no such riff, or no memory
rg_profile *rg_profile_from(const rg_engine *e, int32_t riff, const float *lr); // the same from what rg_look_at() gave; any thread
void rg_profiles_of(const rg_engine *e, const int32_t *riffs, int count, rg_profile **out); // the same for many, on several threads
void rg_profile_free(rg_profile *p);
// Both from engines with the same beats. `why` (2 values, or NULL): clashing and crowding, 0 to about 1.
rg_match rg_match_of(const rg_profile *a, const rg_profile *b, float *why);

// --- The song as a file ---
// The arrangement once through, with its volumes, mutes and lead-ins, and one more bar to ring out. It is made a piece at
// a time, so the length of the song does not matter. Needs an engine that nothing else is using until the take is freed.
typedef struct rg_take rg_take;
#define RG_ALL_TRACKS (-1)
#define RG_WAV_HEAD 44
#define RG_PIECE 65536u // frames
#define RG_PIECE_BYTES (RG_PIECE * 6u)
rg_take *rg_record(rg_engine *e); // NULL if there is not enough memory
void rg_take_free(rg_take *t);    // before the engine
// First the whole song is heard, to know how loud it gets: to be called until it gives 1. Before that, how far it is.
double rg_take_listen(rg_take *t);
int rg_take_has(const rg_take *t, int32_t track); // whether there is anything to hear
// The size of every WAV file of this take, how each begins, and then its parts: 24-bit stereo, free of any limiting.
// All tracks have the same gain, so together they are the same as RG_ALL_TRACKS.
size_t rg_take_bytes(const rg_take *t);
void rg_take_head(const rg_take *t, uint8_t out[RG_WAV_HEAD]);
// Writes up to RG_PIECE_BYTES for each track that has room for them in `out`; the last place is for the whole song.
// Gives the number of bytes in each, and 0 after the end.
size_t rg_take_next(rg_take *t, uint8_t *const out[RG_TRACKS + 1]);

#ifdef __cplusplus
}
#endif
