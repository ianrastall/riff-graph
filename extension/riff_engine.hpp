// Godot face of the sound engine: an AudioStream you can also give orders to.
#pragma once

#include <memory>

#include <godot_cpp/classes/audio_frame.hpp>
#include <godot_cpp/classes/audio_stream.hpp>
#include <godot_cpp/classes/audio_stream_playback.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/packed_byte_array.hpp>
#include <godot_cpp/variant/packed_float32_array.hpp>

#include "rg_core.h"

// Shared by the stream and its playback, so the audio thread can never be left
// holding a destroyed engine, whichever of the two Godot frees first.
using EnginePtr = std::shared_ptr<rg_engine>;

class RiffPlayback : public godot::AudioStreamPlayback {
    GDCLASS(RiffPlayback, godot::AudioStreamPlayback)

public:
    EnginePtr engine;

    void _start(double) override { active_ = true; }
    void _stop() override { active_ = false; }
    bool _is_playing() const override { return active_; }
    int32_t _mix(godot::AudioFrame *buffer, float rate_scale, int32_t frames) override;

protected:
    static void _bind_methods() {}

private:
    bool active_ = false;
};

class RiffEngine : public godot::AudioStream {
    GDCLASS(RiffEngine, godot::AudioStream)

public:
    // Renders the riffs, using the contents of riff_kit.bin. Call once, before playing.
    bool setup(double mix_rate, const godot::PackedByteArray &kit);

    // Entry i describes riff i + 1: { name, family, bars }.
    godot::Array get_riffs() const;
    // Loudest sample in each of `count` equal slices, 0..1, for drawing.
    godot::PackedFloat32Array get_riff_shape(int32_t riff, int32_t count) const;

    void set_cell(int32_t track, int32_t bar, int32_t riff, int32_t bar_in_riff);
    void set_loop_bars(int32_t bars);
    void set_muted(int32_t track, bool muted);
    void set_volume(int32_t track, double gain);
    void set_playing(bool playing);
    void seek_bar(int32_t bar);
    void audition(int32_t riff);

    double get_position_bars() const;
    godot::PackedFloat32Array get_levels() const; // 4 tracks, then low, mid, high
    double get_seconds_per_bar() const;

    godot::Ref<godot::AudioStreamPlayback> _instantiate_playback() const override;
    double _get_length() const override { return 0.0; }
    bool _is_monophonic() const override { return true; }

protected:
    static void _bind_methods();

private:
    EnginePtr engine_;
};
