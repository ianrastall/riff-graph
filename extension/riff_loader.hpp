// Threads that render riffs for an engine while the game goes on.
#pragma once

#include <condition_variable>
#include <cstdint>
#include <deque>
#include <memory>
#include <mutex>
#include <thread>
#include <unordered_set>
#include <vector>

#include "rg_core.h"

struct FreeProfile { void operator()(rg_profile *p) const { rg_profile_free(p); } };
using ProfilePtr = std::unique_ptr<rg_profile, FreeProfile>;

// What the game shows of a riff, and needs to know whether it goes with others. Made without keeping its sound.
struct Studied {
    int32_t riff = 0;
    std::vector<float> shape; // the loudest sample in each of five parts of every beat, 0..1
    ProfilePtr profile;
};

// Any thread, but for the player's own sounds only the one that changes them.
Studied study(const rg_engine *engine, int32_t riff);

// Must end before its engine does.
class RiffLoader {
public:
    explicit RiffLoader(rg_engine *engine);
    ~RiffLoader();

    // Both are for riffs that are built in, and may be asked for again and again. To be heard comes first.
    void load(int32_t riff);
    void study(int32_t riff);
    void wait(); // until all that should be heard can be
    std::vector<Studied> take(); // what has been studied since the last time

private:
    void work();

    rg_engine *engine_;
    std::mutex mutex_;
    std::condition_variable wake_, done_;
    std::deque<int32_t> loads_, studies_;
    std::unordered_set<int32_t> loading_, asked_; // loading_: waiting or being rendered; asked_: studied or going to be
    std::vector<Studied> ready_;
    bool stop_ = false;
    std::vector<std::thread> threads_;
};
