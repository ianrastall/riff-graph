// The user's own recordings: reading files, and the engine's work on them. Nothing here needs the main thread.
#pragma once

#include <memory>

#include <godot_cpp/classes/ref.hpp>
#include <godot_cpp/classes/ref_counted.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/packed_byte_array.hpp>
#include <godot_cpp/variant/packed_float32_array.hpp>

#include "rg_core.h"

// A cut that is fitted and ready to be given to an engine. Recordings are 16-bit stereo, as bytes.
class RiffSound : public godot::RefCounted {
    GDCLASS(RiffSound, godot::RefCounted)

public:
    static constexpr int32_t FIRST_ID = RG_FIRST_SOUND, MOST = RG_SOUNDS;

    // Whatever Windows can decode: WAV, MP3, FLAC, M4A. Gives {"pcm", "rate", "cut_short", "padded"} or {"error"} with words for the user.
    static godot::Dictionary read_file(const godot::String &path);
    // What seems the best cut: {"start", "length", "bars", "steady", "copies"}, in frames. `tempo` if known, or 0; `padded` from read_file().
    static godot::Dictionary listen(const godot::PackedByteArray &pcm, int64_t rate, double tempo, bool padded, int64_t beats);
    static bool is_cut(const godot::PackedByteArray &pcm, int64_t rate, int64_t start, int64_t length, int64_t bars, int64_t semitones, int64_t beats);
    static int64_t own_length(int64_t bars, int64_t beats, int64_t rate);
    // Null if it cannot be done.
    static godot::Ref<RiffSound> fit(const godot::PackedByteArray &pcm, int64_t rate, int64_t start, int64_t length, int64_t bars,
                                     int64_t semitones, int64_t beats, double mix_rate);
    // Loudest sample in each of `count` equal slices from `from` to `to`, 0..1. Outside the recording there is silence.
    static godot::PackedFloat32Array peaks(const godot::PackedByteArray &pcm, int64_t from, int64_t to, int64_t count);

    godot::PackedFloat32Array get_shape(int64_t count) const; // as RiffEngine.get_riff_shape()
    rg_sound *take() { return sound_.release(); }

protected:
    static void _bind_methods();

private:
    struct Free { void operator()(rg_sound *s) const { rg_sound_free(s); } };
    std::unique_ptr<rg_sound, Free> sound_;
};
