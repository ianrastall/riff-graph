#include "riff_loader.hpp"

#include <algorithm>
#include <cmath>
#include <utility>

#include <windows.h>

Studied study(const rg_engine *engine, int32_t riff) {
    Studied s;
    s.riff = riff;
    uint32_t body = 0;
    if (!rg_riff_frames(engine, riff, &body)) return s;
    std::vector<float> lr(size_t(body) * 2);
    if (!rg_look_at(engine, riff, lr.data())) return s;
    s.shape.resize(size_t(rg_bars_of(engine, riff)) * rg_beats(engine) * 5);
    float top = 1e-6f;
    for (size_t i = 0; i < s.shape.size(); ++i) {
        const size_t from = size_t(body) * i / s.shape.size(), to = size_t(body) * (i + 1) / s.shape.size();
        for (size_t f = from * 2; f < to * 2; ++f) s.shape[i] = std::max(s.shape[i], std::fabs(lr[f]));
        top = std::max(top, s.shape[i]);
    }
    for (float &v : s.shape) v /= top;
    s.profile.reset(rg_profile_from(engine, riff, lr.data()));
    return s;
}

RiffLoader::RiffLoader(rg_engine *engine) : engine_(engine) {
    const unsigned count = std::clamp(std::thread::hardware_concurrency(), 3u, 10u) - 2u; // the game and its sound go on
    for (unsigned i = 0; i < count; ++i) threads_.emplace_back(&RiffLoader::work, this);
}

RiffLoader::~RiffLoader() {
    {
        const std::lock_guard lock(mutex_);
        stop_ = true;
    }
    wake_.notify_all();
    for (std::thread &t : threads_) t.join();
}

void RiffLoader::load(int32_t riff) {
    if (rg_loaded(engine_, riff)) return;
    {
        const std::lock_guard lock(mutex_);
        if (!loading_.insert(riff).second) return;
        loads_.push_back(riff);
    }
    wake_.notify_one();
}

void RiffLoader::study(int32_t riff) {
    {
        const std::lock_guard lock(mutex_);
        if (!asked_.insert(riff).second) return;
        studies_.push_back(riff);
    }
    wake_.notify_one();
}

void RiffLoader::wait() {
    std::unique_lock lock(mutex_);
    done_.wait(lock, [this] { return loading_.empty(); });
}

std::vector<Studied> RiffLoader::take() {
    const std::lock_guard lock(mutex_);
    return std::exchange(ready_, {});
}

void RiffLoader::work() {
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL); // never at the cost of what is being heard
    std::unique_lock lock(mutex_);
    for (;;) {
        wake_.wait(lock, [this] { return stop_ || !loads_.empty() || !studies_.empty(); });
        if (stop_) return;
        if (!loads_.empty()) {
            const int32_t riff = loads_.front();
            loads_.pop_front();
            lock.unlock();
            (void)rg_load(engine_, &riff, 1);
            lock.lock();
            loading_.erase(riff);
            if (loading_.empty()) done_.notify_all();
        } else {
            const int32_t riff = studies_.front();
            studies_.pop_front();
            lock.unlock();
            Studied s = ::study(engine_, riff);
            lock.lock();
            ready_.push_back(std::move(s));
        }
    }
}
