#pragma once
#include <algorithm>
#include <cstdint>
#include <vector>

namespace theft {
enum class Level { Open, Locked, Alarm, Tracker };
inline Level level(unsigned slot, bool premium) {
    // Re-streaming a block must not reroll its locks or consume traffic RNG.
    unsigned x = (slot + 13u) * 2654435761u;
    unsigned roll = (x ^ (x >> 16)) % 100u;
    if (premium) return roll < 70 ? Level::Tracker : Level::Alarm;
    return roll < 15 ? Level::Open : roll < 45 ? Level::Locked :
           roll < 85 ? Level::Alarm : Level::Tracker;
}
struct Attempt {
    bool active = false;
    uint32_t id = 0;
    Level tier = Level::Open;
    float elapsed = 0;
    float start() const { return tier == Level::Tracker ? 1.7f : 1.1f; }
    float end() const { return start() + (tier == Level::Tracker ? 0.65f : 1.f); }
    bool ready() const { return elapsed >= start() && elapsed <= end(); }
    enum Result { Waiting, Cancel, Quiet, Forced };
    Result step(float dt, bool press, bool nearby) {
        elapsed += dt;
        if (!nearby) { active = false; return Cancel; }
        if (!press && elapsed <= end()) return Waiting;
        if (!press) { active = false; return Cancel; }
        active = false;
        return press && ready() ? Quiet : Forced;
    }
};
struct Device {
    uint32_t id;
    float alarm = 0, horn = 0, next = 10, progress = 0;
    int pulses = 0;
    bool beep = false, ping = false;
    void tick(float dt, bool driving, bool parkedBrake) {
        beep = ping = false;
        if (alarm > 0) {
            alarm -= dt;
            horn -= dt;
            if (horn <= 0) { beep = true; horn += 0.85f; }
        }
        if (!driving || !parkedBrake) progress = 0;
        if (!driving || !pulses) return;
        if (parkedBrake) progress += dt;
        if (progress >= 4) { pulses = 0; return; }
        next -= dt;
        if (next <= 0) { ping = true; --pulses; next += 12; }
    }
};
struct Security {
    Attempt attempt;
    bool pending = false, quiet = false;
    bool cleanJob = false;
    std::vector<Device> devices;
    bool tracked(uint32_t id) const {
        for (const auto& d : devices) if (d.id == id && d.pulses > 0) return true;
        return false;
    }
    bool strip(uint32_t id) {
        for (auto& d : devices) if (d.id == id && d.pulses > 0) {
            d.pulses = 0;
            d.ping = false;
            d.progress = 0;
            return true; // the horn and previous police reports remain independent
        }
        return false;
    }
};
}
