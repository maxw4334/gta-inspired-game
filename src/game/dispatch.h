#pragma once
#include <algorithm>
#include <cstdint>
#include <vector>

namespace dispatch {
constexpr float foot = 65.f, cruiser = 85.f, witness = 38.f;

// Keep the original report location, never the fleeing player's live position.
struct Report {
    int stars = 0;
    float heat = 0, delay = 0;
    void add(int level, float severity) {
        if (!stars) delay = 4.f;
        stars = std::max(stars, level);
        heat = std::max(heat, severity);
    }
    bool ready(float dt, bool hold) {
        if (!stars || hold) return false;
        delay -= dt;
        return delay <= 0;
    }
};

template<class Mission>
bool hold(const Mission& m, bool nearby) {
    using Type = decltype(m.type);
    if (!m.active || !nearby || m.stage < 1) return false;
    switch (m.type) {
        case Type::Turf: return m.crewAlive > 1;
        case Type::Hit: return true;
        case Type::Steal: return m.stage == 1;
        case Type::Takedown: return true;
        case Type::Robbery: return m.stage == 1;
        default: return false;
    }
}

template<class Position>
struct State {
    Report pending;
    Position scene{}, incident{};
    uint32_t caller = 0;
    float heat = 0, progress = 0;
    int stars = 0;
    bool held = false;
    std::vector<uint32_t> seeingCars;
    void cancelCall() { caller = 0; heat = progress = 0; stars = 0; }
    void record(Position at, int level, float severity) {
        if (!pending.stars) scene = at;
        pending.add(level, severity);
    }
};
}
