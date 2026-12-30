#pragma once
#include <algorithm>
#include <cstdint>

namespace brawl {
struct State {
    float windup = 0, chain = 0, counter = 0, guard = 0, buffer = 0;
    int hits = 0;
    std::uint32_t last = 0;
    bool riposte = false;
    bool tick(float dt, bool defending) {
        auto decay = [dt](float& t) { t = std::max(0.f, t-dt); };
        decay(chain); decay(counter); decay(buffer);
        guard = defending ? guard+dt : 0.f;
        if (windup <= 0) return false;
        decay(windup);
        return windup == 0;
    }
    void start() {
        riposte = counter > 0;
        windup = riposte ? .12f : .17f;
        guard = counter = buffer = 0;
    }
    bool block(float facing) {
        if (guard <= 0 || facing < .35f || windup > 0) return false;
        if (guard <= .24f) counter = .55f;
        return true;
    }
    bool land(std::uint32_t id) {
        hits = chain > 0 && last == id ? hits+1 : 1;
        last = id;
        const bool finish = hits >= 3 || riposte;
        chain = finish ? 0.f : .85f;
        return finish;
    }
};
}
