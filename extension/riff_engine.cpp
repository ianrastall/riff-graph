#include "riff_engine.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <unordered_set>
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

// Riffs that nobody plays are forgotten when all together take more than this.
static constexpr size_t MOST_LOADED = size_t(128) << 20;

bool RiffEngine::setup(double mix_rate, const PackedByteArray &kit, int32_t beats) {
    loader_.reset();
    take_.reset();
    known_.clear();
    matches_.clear();
    // The kit has to last as long as the engine: whoever lets go of the engine last lets go of the kit too.
    rg_engine *made = rg_create(mix_rate, static_cast<uint32_t>(beats), kit.ptr(), static_cast<size_t>(kit.size()));
    engine_ = made ? EnginePtr(made, [kit](rg_engine *e) { rg_destroy(e); }) : nullptr;
    if (engine_) loader_ = std::make_unique<RiffLoader>(made);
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

// A call before setup() is a script mistake, not a crash.
#define NEED_ENGINE(...) ERR_FAIL_COND_V_MSG(!engine_, __VA_ARGS__, "Call RiffEngine.setup() first.")
#define NEED_ENGINE_VOID() ERR_FAIL_COND_MSG(!engine_, "Call RiffEngine.setup() first.")

void RiffEngine::set_cell(int32_t track, int32_t bar, int32_t riff, int32_t bar_in_riff) {
    NEED_ENGINE_VOID();
    want(riff);
    rg_set_cell(engine_.get(), track, bar, riff, bar_in_riff);
}

static bool is_own(int32_t riff) { return (riff & ~RG_SPEEDS) >= RG_FIRST_SOUND; }

void RiffEngine::want(int32_t riff) {
    if (riff && !is_own(riff) && rg_bars_of(engine_.get(), riff)) loader_->load(riff);
}

const Studied *RiffEngine::known(int32_t riff) {
    const auto found = known_.find(riff);
    if (found != known_.end()) return &found->second;
    if (!rg_bars_of(engine_.get(), riff)) return nullptr;
    if (!is_own(riff)) {
        loader_->study(riff);
        return nullptr;
    }
    return &(known_[riff] = study(engine_.get(), riff));
}

PackedInt32Array RiffEngine::take_news() {
    PackedInt32Array out;
    NEED_ENGINE(out);
    for (Studied &s : loader_->take()) {
        out.push_back(s.riff);
        known_[s.riff] = std::move(s);
    }
    const size_t bytes = rg_loaded_bytes(engine_.get());
    const bool much = bytes > MOST_LOADED && bytes != left_; // left_: the song itself needs more
    rg_keep(engine_.get(), much ? MOST_LOADED : SIZE_MAX);
    if (much) left_ = rg_loaded_bytes(engine_.get());
    return out;
}

void RiffEngine::finish_loading() { NEED_ENGINE_VOID(); loader_->wait(); }

int64_t RiffEngine::get_loaded_bytes() const { return engine_ ? int64_t(rg_loaded_bytes(engine_.get())) : 0; }

PackedFloat32Array RiffEngine::get_riff_shape(int32_t riff) {
    PackedFloat32Array out;
    NEED_ENGINE(out);
    if (const Studied *s = known(riff)) {
        out.resize(int64_t(s->shape.size()));
        std::copy(s->shape.begin(), s->shape.end(), out.ptrw());
    }
    return out;
}

Vector3i RiffEngine::get_match(int32_t riff, const PackedInt32Array &others) {
    Vector3i worst(RG_GOOD, 0, 0);
    NEED_ENGINE(worst);
    const Studied *mine = known(riff);
    float most = -1.0f;
    for (int32_t other : others) {
        const Studied *theirs = known(other);
        if (!mine || !theirs || !mine->profile || !theirs->profile) continue;
        const auto [place, unknown] = matches_.try_emplace(uint64_t(uint32_t(riff)) << 32 | uint32_t(other));
        Match &m = place->second;
        if (unknown) {
            float why[2];
            m.match = rg_match_of(mine->profile.get(), theirs->profile.get(), why);
            m.notes = why[0] * 1.8f > why[1]; // where the limits of both are alike
            m.much = std::max(why[0] * 1.8f, why[1]);
        }
        if (m.match < worst.x || (m.match == worst.x && m.much > most)) {
            worst = Vector3i(m.match, other, m.notes ? 0 : 1);
            most = m.much;
        }
    }
    return worst;
}

void RiffEngine::set_sound(int32_t id, const Ref<RiffSound> &sound) {
    NEED_ENGINE_VOID();
    for (int32_t speed : {0, RG_HALF_TIME, RG_DOUBLE_TIME}) known_.erase(id | speed);
    matches_.clear();
    rg_set_sound(engine_.get(), id, sound.is_valid() ? sound->take() : nullptr);
}
void RiffEngine::set_lead(int32_t track, int32_t bar, int32_t riff) { NEED_ENGINE_VOID(); want(riff); rg_set_lead(engine_.get(), track, bar, riff); }
void RiffEngine::set_loop_bars(int32_t bars) { NEED_ENGINE_VOID(); rg_set_loop_bars(engine_.get(), bars); }
void RiffEngine::set_muted(int32_t track, bool muted) { NEED_ENGINE_VOID(); rg_set_muted(engine_.get(), track, muted); }
void RiffEngine::set_volume(int32_t track, double gain) { NEED_ENGINE_VOID(); rg_set_volume(engine_.get(), track, static_cast<float>(gain)); }
void RiffEngine::set_room(double amount) { NEED_ENGINE_VOID(); rg_set_room(engine_.get(), static_cast<float>(amount)); }
void RiffEngine::set_playing(bool playing) { NEED_ENGINE_VOID(); rg_set_playing(engine_.get(), playing); }
void RiffEngine::seek_bar(int32_t bar) { NEED_ENGINE_VOID(); rg_seek(engine_.get(), bar); }
void RiffEngine::audition(int32_t riff) { NEED_ENGINE_VOID(); want(riff); rg_audition(engine_.get(), riff); }

bool RiffEngine::record() {
    NEED_ENGINE(false);
    take_.reset();
    loader_->wait();
    take_.reset(rg_record(engine_.get()));
    return take_ != nullptr;
}

double RiffEngine::record_listen() {
    ERR_FAIL_COND_V(!take_, 1.0);
    return rg_take_listen(take_.get());
}

int64_t RiffEngine::record_size() const { return take_ ? int64_t(rg_take_bytes(take_.get())) : 0; }

bool RiffEngine::record_has(int32_t track) const { return take_ && rg_take_has(take_.get(), track); }

PackedByteArray RiffEngine::record_head() const {
    PackedByteArray out;
    ERR_FAIL_COND_V(!take_, out);
    out.resize(RG_WAV_HEAD);
    rg_take_head(take_.get(), out.ptrw());
    return out;
}

Array RiffEngine::record_next(const PackedInt32Array &tracks) {
    Array out;
    ERR_FAIL_COND_V(!take_, out);
    std::vector<PackedByteArray> parts(tracks.size());
    uint8_t *to[RG_TRACKS + 1] = {};
    for (int64_t i = 0; i < tracks.size(); ++i) {
        const int32_t track = tracks[i] == ALL_TRACKS ? RG_TRACKS : tracks[i];
        ERR_FAIL_COND_V(track < 0 || track > RG_TRACKS || to[track] || parts[size_t(i)].resize(RG_PIECE_BYTES) != OK, out);
        to[track] = parts[size_t(i)].ptrw();
    }
    const size_t bytes = rg_take_next(take_.get(), to);
    if (!bytes) {
        take_.reset();
        return out;
    }
    for (PackedByteArray &part : parts) {
        part.resize(int64_t(bytes));
        out.push_back(part);
    }
    return out;
}

void RiffEngine::set_song(const PackedInt32Array &cells, const PackedInt32Array &leads, int32_t loop_bars) {
    NEED_ENGINE_VOID();
    ERR_FAIL_COND(cells.size() != RG_TRACKS * RG_BARS || leads.size() != cells.size());
    const int32_t *cell = cells.ptr(), *lead = leads.ptr();
    std::unordered_set<int32_t> riffs;
    for (int64_t i = 0; i < cells.size(); ++i) {
        riffs.insert(cell[i] & 0xffff);
        riffs.insert(lead[i]);
    }
    for (int32_t riff : riffs) want(riff);
    for (int32_t t = 0; t < RG_TRACKS; ++t)
        for (int32_t b = 0; b < RG_BARS; ++b, ++cell, ++lead) {
            rg_set_cell(engine_.get(), t, b, *cell & 0xffff, *cell >> 16);
            rg_set_lead(engine_.get(), t, b, *lead);
        }
    rg_set_loop_bars(engine_.get(), loop_bars);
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
    ClassDB::bind_method(D_METHOD("get_riff_shape", "riff"), &RiffEngine::get_riff_shape);
    ClassDB::bind_method(D_METHOD("take_news"), &RiffEngine::take_news);
    ClassDB::bind_method(D_METHOD("finish_loading"), &RiffEngine::finish_loading);
    ClassDB::bind_method(D_METHOD("get_loaded_bytes"), &RiffEngine::get_loaded_bytes);
    ClassDB::bind_method(D_METHOD("set_cell", "track", "bar", "riff", "bar_in_riff"), &RiffEngine::set_cell);
    BIND_CONSTANT(HALF_TIME);
    ClassDB::bind_method(D_METHOD("set_room", "amount"), &RiffEngine::set_room);
    BIND_CONSTANT(DOUBLE_TIME);
    ClassDB::bind_method(D_METHOD("get_match", "riff", "others"), &RiffEngine::get_match);
    ClassDB::bind_method(D_METHOD("set_sound", "id", "sound"), &RiffEngine::set_sound);
    BIND_CONSTANT(ALL_TRACKS);
    BIND_CONSTANT(BARS);
    ClassDB::bind_method(D_METHOD("set_song", "cells", "leads", "loop_bars"), &RiffEngine::set_song);
    ClassDB::bind_method(D_METHOD("record"), &RiffEngine::record);
    ClassDB::bind_method(D_METHOD("record_listen"), &RiffEngine::record_listen);
    ClassDB::bind_method(D_METHOD("record_size"), &RiffEngine::record_size);
    ClassDB::bind_method(D_METHOD("record_has", "track"), &RiffEngine::record_has);
    ClassDB::bind_method(D_METHOD("record_head"), &RiffEngine::record_head);
    ClassDB::bind_method(D_METHOD("record_next", "tracks"), &RiffEngine::record_next);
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
