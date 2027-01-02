// Godot face of the sound engine: an AudioStream you can also give orders to.
#pragma once

#include <memory>
#include <unordered_map>

#include <godot_cpp/classes/audio_frame.hpp>
#include <godot_cpp/classes/audio_stream.hpp>
#include <godot_cpp/classes/audio_stream_playback.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/packed_byte_array.hpp>
#include <godot_cpp/variant/packed_float32_array.hpp>
#include <godot_cpp/variant/packed_int32_array.hpp>
#include <godot_cpp/variant/vector3i.hpp>

#include "rg_core.h"
#include "riff_loader.hpp"
#include "riff_sound.hpp"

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
    // For songs with 3 or 4 beats in a bar, using the contents of riff_kit.bin. May be called again for another time
    // signature: everything starts afresh, and what was playing has to be played anew.
    bool setup(double mix_rate, const godot::PackedByteArray &kit, int32_t beats);

    // Entry i describes riff i + 1: { name, family, bars, beats }.
    godot::Array get_riffs() const;
    // HALF_TIME added to the id of a two-bar riff means the same riff at half the speed.
    // DOUBLE_TIME: at twice the speed, in half the bars.
    static constexpr int32_t HALF_TIME = RG_HALF_TIME;
    static constexpr int32_t DOUBLE_TIME = RG_DOUBLE_TIME;
    // Riffs are rendered on other threads when they are first asked for. One that has to be heard is, some hundredths of a
    // second later. What is shown of it may be missing at first: get_riff_shape() is empty then, and get_match() knows
    // nothing against it. take_news(), to be called every frame, says of which riffs that is known now.
    godot::PackedInt32Array take_news();
    void finish_loading(); // waits until all that is placed can be heard
    int64_t get_loaded_bytes() const;
    // Loudest sample in each of five parts of every beat, 0..1, for drawing.
    godot::PackedFloat32Array get_riff_shape(int32_t riff);

    // Makes it riff `id`, one of RiffSound.MOST from RiffSound.FIRST_ID on; null takes that riff away. The sound cannot be given twice.
    void set_sound(int32_t id, const godot::Ref<RiffSound> &sound);

    // How well a riff goes with these others: the worst of them as (0 clashing .. 3 good, which one, 0 notes or 1 crowding).
    // (3, 0, 0) if there are no others.
    godot::Vector3i get_match(int32_t riff, const godot::PackedInt32Array &others);

    void set_cell(int32_t track, int32_t bar, int32_t riff, int32_t bar_in_riff);
    void set_lead(int32_t track, int32_t bar, int32_t riff);
    void set_loop_bars(int32_t bars);
    void set_muted(int32_t track, bool muted);
    void set_volume(int32_t track, double gain);
    void set_room(double amount); // 1 as the room is, 0 to 2
    void set_playing(bool playing);
    void seek_bar(int32_t bar);
    void audition(int32_t riff);

    // The whole arrangement at once: for every bar of every track, one track after the other, riff | bar in riff << 16,
    // and the riff that leads in during it.
    static constexpr int32_t BARS = RG_BARS;
    void set_song(const godot::PackedInt32Array &cells, const godot::PackedInt32Array &leads, int32_t loop_bars);

    // The song as WAV files, a piece at a time. For an engine that is not playing, until record_next() has given the last.
    // First record(), then record_listen() until it gives 1 (it says how far it is), then for each file record_head() and
    // the pieces from record_next(), for these tracks (from 0; ALL_TRACKS = the whole song). An empty list: that was all.
    static constexpr int32_t ALL_TRACKS = RG_ALL_TRACKS;
    bool record();
    double record_listen();
    int64_t record_size() const;
    bool record_has(int32_t track) const;
    godot::PackedByteArray record_head() const;
    godot::Array record_next(const godot::PackedInt32Array &tracks);

    double get_position_bars() const;
    godot::PackedFloat32Array get_levels() const; // one per track, then low, mid, high
    double get_seconds_per_bar() const;

    godot::Ref<godot::AudioStreamPlayback> _instantiate_playback() const override;
    double _get_length() const override { return 0.0; }
    bool _is_monophonic() const override { return true; }

protected:
    static void _bind_methods();

private:
    void want(int32_t riff); // to be heard
    std::unordered_map<int32_t, Studied> known_;
    const Studied *known(int32_t riff); // NULL if it is not, yet
    struct Match { int32_t match = 0; float much = 0.0f; bool notes = false; };
    std::unordered_map<uint64_t, Match> matches_; // one riff << 32 | the other
    size_t left_ = 0;

    EnginePtr engine_;
    struct FreeTake { void operator()(rg_take *t) const { rg_take_free(t); } };
    std::unique_ptr<rg_take, FreeTake> take_; // goes before the engine
    std::unique_ptr<RiffLoader> loader_; // and so does this
};
