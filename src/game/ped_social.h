#pragma once
#include <algorithm>
#include <cmath>

namespace ped_social {
inline float secondLane(float offset) {
    return offset >= 0.f ? std::max(-0.9f, offset - 1.f) : std::min(0.9f, offset + 1.f);
}

// Measured along the actual sidewalk, including after returning from a scare.
// Never pause on a diagonal shortcut back to the loop or in a corner approach.
inline bool room(float along, float length, float lateral) {
    return along > 4.f && length - along > 4.f && std::fabs(lateral) < 0.45f;
}

inline float pace(float base, float ahead) {
    return base + std::clamp(ahead * 0.65f, -0.35f, 0.35f);
}

// Lifetime follows the pedestrian, including while they walk away or flee.
struct StreetMemory {
    double changed = -1000, bumped = -1000;
    int pressure = 0;
    bool friendly(double now) const {
        return pressure == 0 && now >= changed && now - changed < 60;
    }
    int heat(double now) const {
        const double age = now - changed;
        if (age < 0 || age >= 60) return 0;
        return std::max(0, pressure - int(age / 20));
    }
    void remember(double now, int level) {
        changed = now;
        pressure = std::clamp(level, 0, 3);
    }
    bool canBump(double now) const { return now < bumped || now - bumped >= 4; }
    int bump(double now) {
        bumped = now;
        remember(now, heat(now) + 1);
        return pressure;
    }
};

struct Routine {
    float phase = 0;
    bool phoneUser = false;
    bool phone = false;
    StreetMemory memory;

    bool tick(float dt, bool paired, bool clear) {
        phase += dt;
        if (phase >= 23.f) phase -= 23.f;
        phone = clear && !paired && phoneUser && phase < 2.8f;
        return clear && paired && phase < 3.6f;
    }
};

template<class P> bool calm(const P& p) {
    return p.state == P::Walk && !p.cop && !p.gang && !p.hostile && !p.witness &&
           p.calling < 0 && p.spook < 0 && p.gunSeen <= 0 && !p.rise &&
           p.wallK <= 0 && p.unsteady <= 0 && p.pose.wound <= 0;
}

template<class P> bool together(const P& a, const P& b) {
    return a.companion == b.id && b.companion == a.id && calm(a) && calm(b) &&
           a.loop == b.loop && a.dir == b.dir && a.corner == b.corner;
}
}
