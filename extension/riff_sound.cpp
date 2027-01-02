#include "riff_sound.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <vector>

#include <godot_cpp/core/class_db.hpp>

#define WIN32_LEAN_AND_MEAN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <mfapi.h>
#include <mfidl.h>
#include <mfreadwrite.h>
#include <wrl/client.h>

using namespace godot;
using Microsoft::WRL::ComPtr;

static constexpr double LONGEST = 600.0; // seconds of a file that are used

static uint32_t frames_of(const PackedByteArray &pcm) { return static_cast<uint32_t>(std::min<int64_t>(pcm.size() / 4, UINT32_MAX)); }
static const int16_t *samples_of(const PackedByteArray &pcm) { return reinterpret_cast<const int16_t *>(pcm.ptr()); }

// --- Reading ----------------------------------------------------------------
namespace {
struct Decoded {
    std::vector<float> lr;
    uint32_t rate = 0;
    bool cut_short = false, padded = false;
};

// Media Foundation is not part of every Windows (the "N" editions), so it is only loaded when it is there.
struct Foundation {
    bool com = SUCCEEDED(CoInitializeEx(nullptr, COINIT_MULTITHREADED)), ready = false;
    Foundation() {
        ready = LoadLibraryExW(L"mfplat.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32) &&
                LoadLibraryExW(L"mfreadwrite.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32) && SUCCEEDED(MFStartup(MF_VERSION, MFSTARTUP_LITE));
    }
    ~Foundation() {
        if (ready) MFShutdown();
        if (com) CoUninitialize();
    }
};

const char *decode(const wchar_t *path, Decoded &out) {
    constexpr DWORD AUDIO = static_cast<DWORD>(MF_SOURCE_READER_FIRST_AUDIO_STREAM), ALL = static_cast<DWORD>(MF_SOURCE_READER_ALL_STREAMS);
    static const char *const STRANGE = "Windows does not know this kind of sound file, or it is damaged.";
    ComPtr<IMFByteStream> file;
    if (FAILED(MFCreateFile(MF_ACCESSMODE_READ, MF_OPENMODE_FAIL_IF_NOT_EXIST, MF_FILEFLAGS_NONE, path, &file))) return "the file could not be read.";
    ComPtr<IMFSourceReader> reader;
    if (FAILED(MFCreateSourceReaderFromByteStream(file.Get(), nullptr, &reader))) return STRANGE;
    reader->SetStreamSelection(ALL, FALSE);
    if (FAILED(reader->SetStreamSelection(AUDIO, TRUE))) return "there is no sound in it.";
    ComPtr<IMFMediaType> want, have, stored;
    GUID kind = {};
    if (SUCCEEDED(reader->GetNativeMediaType(AUDIO, 0, &stored))) stored->GetGUID(MF_MT_SUBTYPE, &kind);
    out.padded = kind != MFAudioFormat_PCM && kind != MFAudioFormat_Float && kind != MFAudioFormat_FLAC && kind != MFAudioFormat_ALAC;
    if (FAILED(MFCreateMediaType(&want)) || FAILED(want->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Audio)) ||
        FAILED(want->SetGUID(MF_MT_SUBTYPE, MFAudioFormat_Float)) || FAILED(reader->SetCurrentMediaType(AUDIO, nullptr, want.Get())) ||
        FAILED(reader->GetCurrentMediaType(AUDIO, &have)))
        return STRANGE;
    const UINT32 channels = MFGetAttributeUINT32(have.Get(), MF_MT_AUDIO_NUM_CHANNELS, 0), rate = MFGetAttributeUINT32(have.Get(), MF_MT_AUDIO_SAMPLES_PER_SECOND, 0);
    if (channels < 1 || channels > 8 || rate < 4000 || rate > 400000 || MFGetAttributeUINT32(have.Get(), MF_MT_AUDIO_BITS_PER_SAMPLE, 0) != 32) return STRANGE;
    out.rate = rate;
    const size_t most = static_cast<size_t>(LONGEST * rate) * 2;
    while (!out.cut_short) {
        DWORD flags = 0;
        ComPtr<IMFSample> sample;
        if (FAILED(reader->ReadSample(AUDIO, 0, nullptr, &flags, nullptr, &sample))) {
            if (out.lr.empty()) return STRANGE;
            break; // damaged further on: keep what there was
        }
        if (flags & (MF_SOURCE_READERF_ENDOFSTREAM | MF_SOURCE_READERF_ERROR | MF_SOURCE_READERF_CURRENTMEDIATYPECHANGED)) break;
        ComPtr<IMFMediaBuffer> buffer;
        BYTE *bytes = nullptr;
        DWORD size = 0;
        if (!sample || FAILED(sample->ConvertToContiguousBuffer(&buffer)) || FAILED(buffer->Lock(&bytes, nullptr, &size))) continue;
        const size_t frames = size / (sizeof(float) * channels);
        for (size_t i = 0; i < frames; ++i) {
            float c[8] = {};
            std::memcpy(c, bytes + i * sizeof(float) * channels, sizeof(float) * channels);
            float l = c[0], r = channels > 1 ? c[1] : c[0];
            if (channels == 3 || channels >= 5) { l += 0.7f * c[2]; r += 0.7f * c[2]; }        // the middle
            if (channels == 4) { l += 0.7f * c[2]; r += 0.7f * c[3]; }                         // behind
            if (channels >= 6) { l += 0.7f * c[4]; r += 0.7f * c[5]; }                         // c[3] is the deep bass speaker
            out.lr.push_back(std::isfinite(l) ? l : 0.0f);
            out.lr.push_back(std::isfinite(r) ? r : 0.0f);
        }
        buffer->Unlock();
        out.cut_short = out.lr.size() >= most;
    }
    if (out.cut_short) out.lr.resize(most);
    return out.lr.size() < rate / 50 ? "there is no sound in it." : nullptr;
}
} // namespace

static Dictionary failed(const char *words) {
    Dictionary d;
    d["error"] = String(words);
    return d;
}

Dictionary RiffSound::read_file(const String &path) {
    const Foundation foundation;
    if (!foundation.ready) return failed("this Windows has no media features. They can be added under Optional features.");
    Decoded in;
    try {
        const String windows = path.replace("/", "\\");
        if (const char *words = decode(reinterpret_cast<const wchar_t *>(windows.utf16().get_data()), in)) return failed(words);
    } catch (const std::bad_alloc &) {
        return failed("there is not enough memory for it.");
    }
    uint32_t frames = static_cast<uint32_t>(in.lr.size() / 2);
    if (in.rate < RG_LOWEST_RATE || in.rate > RG_HIGHEST_RATE) {
        uint32_t made = 0;
        float *other = rg_change_rate(in.lr.data(), frames, in.rate, 48000, &made);
        if (!other) return failed("there is not enough memory for it.");
        in.lr.assign(other, other + size_t(made) * 2);
        rg_samples_free(other);
        frames = made;
        in.rate = 48000;
    }
    // Full scale is the loudest sample, so 16 bits hold quiet recordings as well as loud ones.
    float top = 1e-4f;
    for (float v : in.lr) top = std::max(top, std::fabs(v));
    PackedByteArray pcm;
    if (pcm.resize(int64_t(frames) * 4) != OK) return failed("there is not enough memory for it.");
    int16_t *to = reinterpret_cast<int16_t *>(pcm.ptrw());
    for (size_t i = 0; i < size_t(frames) * 2; ++i) to[i] = static_cast<int16_t>(std::lrint(in.lr[i] * (32767.0f / top)));
    Dictionary d;
    d["pcm"] = pcm;
    d["rate"] = static_cast<int64_t>(in.rate);
    d["cut_short"] = in.cut_short;
    d["padded"] = in.padded;
    return d;
}

// --- Listening and fitting ---------------------------------------------------
static bool make_cut(const PackedByteArray &pcm, int64_t rate, int64_t start, int64_t length, int64_t bars, int64_t semitones, int64_t beats, rg_cut *cut) {
    if (rate < RG_LOWEST_RATE || rate > RG_HIGHEST_RATE || start < 0 || start > UINT32_MAX || length < 0 || length > UINT32_MAX || bars < 0 ||
        bars > 4 || beats < 0 || beats > 4 || semitones < -12 || semitones > 12)
        return false;
    *cut = {static_cast<uint32_t>(start), static_cast<uint32_t>(length), static_cast<int32_t>(bars), static_cast<int32_t>(semitones), static_cast<int32_t>(beats)};
    return rg_cut_valid(cut, frames_of(pcm), static_cast<uint32_t>(rate)) != 0;
}

Dictionary RiffSound::listen(const PackedByteArray &pcm, int64_t rate, double tempo, bool padded, int64_t beats) {
    Dictionary d;
    ERR_FAIL_COND_V(pcm.size() < 4 || (beats != 3 && beats != 4) || rate < RG_LOWEST_RATE || rate > RG_HIGHEST_RATE, d);
    rg_heard h;
    rg_listen(samples_of(pcm), frames_of(pcm), static_cast<uint32_t>(rate), tempo, padded, static_cast<int32_t>(beats), &h);
    d["start"] = static_cast<int64_t>(h.cut.start);
    d["length"] = static_cast<int64_t>(h.cut.length);
    d["bars"] = h.cut.bars;
    d["steady"] = h.steady != 0;
    d["copies"] = h.copies;
    return d;
}

bool RiffSound::is_cut(const PackedByteArray &pcm, int64_t rate, int64_t start, int64_t length, int64_t bars, int64_t semitones, int64_t beats) {
    rg_cut cut;
    return make_cut(pcm, rate, start, length, bars, semitones, beats, &cut);
}

int64_t RiffSound::own_length(int64_t bars, int64_t beats, int64_t rate) { return rg_own_length(static_cast<int32_t>(bars), static_cast<int32_t>(beats), static_cast<uint32_t>(rate)); }

Ref<RiffSound> RiffSound::fit(const PackedByteArray &pcm, int64_t rate, int64_t start, int64_t length, int64_t bars, int64_t semitones, int64_t beats, double mix_rate) {
    rg_cut cut;
    if (!make_cut(pcm, rate, start, length, bars, semitones, beats, &cut)) return {};
    rg_sound *made = rg_fit(samples_of(pcm), frames_of(pcm), static_cast<uint32_t>(rate), &cut, mix_rate);
    if (!made) return {};
    Ref<RiffSound> s;
    s.instantiate();
    s->sound_.reset(made);
    return s;
}

PackedFloat32Array RiffSound::peaks(const PackedByteArray &pcm, int64_t from, int64_t to, int64_t count) {
    PackedFloat32Array out;
    ERR_FAIL_COND_V(count <= 0 || count > 100000 || to <= from, out);
    out.resize(count);
    const int16_t *s = samples_of(pcm);
    const int64_t frames = frames_of(pcm);
    float *o = out.ptrw();
    for (int64_t i = 0; i < count; ++i) {
        const int64_t a = std::max<int64_t>(0, from + (to - from) * i / count), b = std::min(frames, from + (to - from) * (i + 1) / count);
        int top = 0;
        for (int64_t f = a * 2; f < b * 2; ++f) top = std::max(top, std::abs(static_cast<int>(s[f])));
        o[i] = static_cast<float>(top) / 32768.0f;
    }
    return out;
}

PackedFloat32Array RiffSound::get_shape(int64_t count) const {
    PackedFloat32Array out;
    ERR_FAIL_COND_V(!sound_ || count <= 0, out);
    uint32_t body = 0;
    rg_sound_frames(sound_.get(), &body);
    std::vector<float> s(size_t(body) * 2);
    rg_sound_read(sound_.get(), 0, body, s.data());
    out.resize(count);
    float top = 1e-6f;
    for (int64_t i = 0; i < count; ++i) {
        float peak = 0.0f;
        for (uint64_t f = uint64_t(body) * i / count * 2; f < uint64_t(body) * (i + 1) / count * 2; ++f) peak = std::max(peak, std::fabs(s[f]));
        out[i] = peak;
        top = std::max(top, peak);
    }
    for (int64_t i = 0; i < count; ++i) out[i] /= top;
    return out;
}

void RiffSound::_bind_methods() {
    BIND_CONSTANT(FIRST_ID);
    BIND_CONSTANT(MOST);
    ClassDB::bind_static_method("RiffSound", D_METHOD("read_file", "path"), &RiffSound::read_file);
    ClassDB::bind_static_method("RiffSound", D_METHOD("listen", "pcm", "rate", "tempo", "padded", "beats"), &RiffSound::listen);
    ClassDB::bind_static_method("RiffSound", D_METHOD("is_cut", "pcm", "rate", "start", "length", "bars", "semitones", "beats"), &RiffSound::is_cut);
    ClassDB::bind_static_method("RiffSound", D_METHOD("own_length", "bars", "beats", "rate"), &RiffSound::own_length);
    ClassDB::bind_static_method("RiffSound", D_METHOD("fit", "pcm", "rate", "start", "length", "bars", "semitones", "beats", "mix_rate"), &RiffSound::fit);
    ClassDB::bind_static_method("RiffSound", D_METHOD("peaks", "pcm", "from", "to", "count"), &RiffSound::peaks);
    ClassDB::bind_method(D_METHOD("get_shape", "count"), &RiffSound::get_shape);
}
