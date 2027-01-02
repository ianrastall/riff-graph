#include "riff_engine.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <vector>

#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/variant/array.hpp>

using namespace godot;

static_assert(sizeof(AudioFrame) == sizeof(float) * 2, "AudioFrame must be interleaved stereo");

int32_t RiffPlayback::_mix(AudioFrame *buffer, float, int32_t frames) {
    if (frames <= 0) return 0;
    if (active_ && engine) {
        rg_render(engine.get(), reinterpret_cast<float *>(buffer), static_cast<uint32_t>(frames));
    } else {
        std::memset(static_cast<void *>(buffer), 0, sizeof(AudioFrame) * static_cast<size_t>(frames));
    }
    return frames;
}

bool RiffEngine::setup(double mix_rate, const PackedByteArray &kit, int32_t beats) {
    profiles_.clear();
    engine_ = EnginePtr(rg_create(mix_rate, static_cast<uint32_t>(beats), kit.ptr(), static_cast<size_t>(kit.size())), rg_destroy);
    return engine_ != nullptr;
}

Array RiffEngine::get_riffs() const {
    Array out;
    for (int32_t r = 1; r <= RG_RIFFS; ++r) {
        const rg_riff_info *info = rg_get_riff(r);
        Dictionary d;
        d["name"] = String::utf8(info->name);
        d["family"] = static_cast<int32_t>(info->family);
        d["bars"] = static_cast<int32_t>(info->bars);
        d["beats"] = static_cast<int32_t>(info->beats);
        out.push_back(d);
    }
    return out;
}

PackedFloat32Array RiffEngine::get_riff_shape(int32_t riff, int32_t count) const {
    PackedFloat32Array out;
    ERR_FAIL_COND_V(!engine_ || count <= 0, out);
    uint32_t body = 0;
    ERR_FAIL_COND_V(!rg_riff_frames(engine_.get(), riff, &body), out);
    std::vector<float> s(size_t(body) * 2);
    rg_riff_read(engine_.get(), riff, 0, body, s.data());
    out.resize(count);
    float top = 1e-6f;
    for (int32_t i = 0; i < count; ++i) {
        const uint64_t from = uint64_t(body) * i / count, to = uint64_t(body) * (i + 1) / count;
        float peak = 0.0f;
        for (uint64_t f = from * 2; f < to * 2; ++f) peak = std::max(peak, std::fabs(s[f]));
        out[i] = peak;
        top = std::max(top, peak);
    }
    for (int32_t i = 0; i < count; ++i) out[i] /= top;
    return out;
}

// A call before setup() is a script mistake, not a crash.
#define NEED_ENGINE(...) ERR_FAIL_COND_V_MSG(!engine_, __VA_ARGS__, "Call RiffEngine.setup() first.")
#define NEED_ENGINE_VOID() ERR_FAIL_COND_MSG(!engine_, "Call RiffEngine.setup() first.")

void RiffEngine::set_cell(int32_t track, int32_t bar, int32_t riff, int32_t bar_in_riff) {
    NEED_ENGINE_VOID();
    rg_set_cell(engine_.get(), track, bar, riff, bar_in_riff);
}
const rg_profile *RiffEngine::profile(int32_t riff) {
    if (profiles_.empty()) { // all that are built in, the first time one is wanted
        std::vector<int32_t> riffs;
        for (int32_t r = 1; r <= RG_RIFFS; ++r)
            for (int32_t id : {r, r | RG_HALF_TIME})
                if (rg_bars_of(engine_.get(), id)) riffs.push_back(id);
        std::vector<rg_profile *> made(riffs.size());
        rg_profiles_of(engine_.get(), riffs.data(), static_cast<int>(riffs.size()), made.data());
        for (size_t i = 0; i < riffs.size(); ++i) profiles_[riffs[i]].reset(made[i]);
    }
    const auto found = profiles_.find(riff);
    if (found != profiles_.end()) return found->second.get();
    if (!rg_bars_of(engine_.get(), riff)) return nullptr;
    return (profiles_[riff] = std::unique_ptr<rg_profile, FreeProfile>(rg_profile_of(engine_.get(), riff))).get();
}

Vector3i RiffEngine::get_match(int32_t riff, const PackedInt32Array &others) {
    Vector3i worst(RG_GOOD, 0, 0);
    NEED_ENGINE(worst);
    const rg_profile *mine = profile(riff);
    float most = -1.0f;
    for (int32_t other : others) {
        const rg_profile *theirs = mine ? profile(other) : nullptr;
        if (!theirs) continue;
        float why[2];
        const int32_t match = rg_match_of(mine, theirs, why);
        const bool notes = why[0] * 1.8f > why[1]; // where the limits of both are alike
        const float much = std::max(why[0] * 1.8f, why[1]);
        if (match < worst.x || (match == worst.x && much > most)) {
            worst = Vector3i(match, other, notes ? 0 : 1);
            most = much;
        }
    }
    return worst;
}

void RiffEngine::set_sound(int32_t id, const Ref<RiffSound> &sound) {
    NEED_ENGINE_VOID();
    profiles_.erase(id);
    profiles_.erase(id | RG_HALF_TIME);
    rg_set_sound(engine_.get(), id, sound.is_valid() ? sound->take() : nullptr);
}
void RiffEngine::set_lead(int32_t track, int32_t bar, int32_t riff) { NEED_ENGINE_VOID(); rg_set_lead(engine_.get(), track, bar, riff); }
void RiffEngine::set_loop_bars(int32_t bars) { NEED_ENGINE_VOID(); rg_set_loop_bars(engine_.get(), bars); }
void RiffEngine::set_muted(int32_t track, bool muted) { NEED_ENGINE_VOID(); rg_set_muted(engine_.get(), track, muted); }
void RiffEngine::set_volume(int32_t track, double gain) { NEED_ENGINE_VOID(); rg_set_volume(engine_.get(), track, static_cast<float>(gain)); }
void RiffEngine::set_playing(bool playing) { NEED_ENGINE_VOID(); rg_set_playing(engine_.get(), playing); }
void RiffEngine::seek_bar(int32_t bar) { NEED_ENGINE_VOID(); rg_seek(engine_.get(), bar); }
void RiffEngine::audition(int32_t riff) { NEED_ENGINE_VOID(); rg_audition(engine_.get(), riff); }

Array RiffEngine::record(const PackedInt32Array &tracks) {
    Array out;
    NEED_ENGINE(out);
    const std::unique_ptr<rg_take, decltype(&rg_take_free)> take(rg_record(engine_.get()), rg_take_free);
    ERR_FAIL_COND_V_MSG(!take, out, "Not enough memory to record the song.");
    for (int32_t track : tracks) {
        PackedByteArray wav;
        if (rg_take_has(take.get(), track) && wav.resize(int64_t(rg_take_bytes(take.get()))) == OK) rg_take_wav(take.get(), track, wav.ptrw());
        out.push_back(wav);
    }
    return out;
}

double RiffEngine::get_position_bars() const {
    NEED_ENGINE(0.0);
    rg_state s;
    rg_read_state(engine_.get(), &s);
    return s.position_bars;
}

PackedFloat32Array RiffEngine::get_levels() const {
    PackedFloat32Array out;
    NEED_ENGINE(out);
    rg_state s;
    rg_read_state(engine_.get(), &s);
    for (float v : s.level) out.push_back(v);
    out.push_back(s.low);
    out.push_back(s.mid);
    out.push_back(s.high);
    return out;
}

double RiffEngine::get_seconds_per_bar() const {
    NEED_ENGINE(1.0);
    return rg_seconds_per_bar(engine_.get());
}

Ref<AudioStreamPlayback> RiffEngine::_instantiate_playback() const {
    Ref<RiffPlayback> p;
    p.instantiate();
    p->engine = engine_;
    return p;
}

void RiffEngine::_bind_methods() {
    ClassDB::bind_method(D_METHOD("setup", "mix_rate", "kit", "beats"), &RiffEngine::setup);
    ClassDB::bind_method(D_METHOD("get_riffs"), &RiffEngine::get_riffs);
    ClassDB::bind_method(D_METHOD("get_riff_shape", "riff", "count"), &RiffEngine::get_riff_shape);
    ClassDB::bind_method(D_METHOD("set_cell", "track", "bar", "riff", "bar_in_riff"), &RiffEngine::set_cell);
    BIND_CONSTANT(HALF_TIME);
    ClassDB::bind_method(D_METHOD("get_match", "riff", "others"), &RiffEngine::get_match);
    ClassDB::bind_method(D_METHOD("set_sound", "id", "sound"), &RiffEngine::set_sound);
    BIND_CONSTANT(ALL_TRACKS);
    ClassDB::bind_method(D_METHOD("record", "tracks"), &RiffEngine::record);
    ClassDB::bind_method(D_METHOD("set_lead", "track", "bar", "riff"), &RiffEngine::set_lead);
    ClassDB::bind_method(D_METHOD("set_loop_bars", "bars"), &RiffEngine::set_loop_bars);
    ClassDB::bind_method(D_METHOD("set_muted", "track", "muted"), &RiffEngine::set_muted);
    ClassDB::bind_method(D_METHOD("set_volume", "track", "gain"), &RiffEngine::set_volume);
    ClassDB::bind_method(D_METHOD("set_playing", "playing"), &RiffEngine::set_playing);
    ClassDB::bind_method(D_METHOD("seek_bar", "bar"), &RiffEngine::seek_bar);
    ClassDB::bind_method(D_METHOD("audition", "riff"), &RiffEngine::audition);
    ClassDB::bind_method(D_METHOD("get_position_bars"), &RiffEngine::get_position_bars);
    ClassDB::bind_method(D_METHOD("get_levels"), &RiffEngine::get_levels);
    ClassDB::bind_method(D_METHOD("get_seconds_per_bar"), &RiffEngine::get_seconds_per_bar);
}
