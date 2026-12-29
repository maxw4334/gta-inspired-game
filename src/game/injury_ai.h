#pragma once
#include <algorithm>

// Adapter for builds before the persistent pose state is available.
// Dependent lookup picks Claude's injuryState(Ped) as soon as it is declared.
namespace injury_ai {
struct Limits {
    bool canSprint, leg, down, gunArm;
    float sway;
};
template<class P>
Limits read(const P& p) {
    if constexpr (requires { injuryState(p); }) {
        auto s = injuryState(p);
        return {s.canSprint, s.injuredLeg, s.downed || s.bothLegs || p.health <= 12,
                s.injuredGunArm, float(s.aimSway)};
    } else {
        bool left = p.lame[0] > 0, right = p.lame[1] > 0;
        bool arm = p.numb[1] > 0;
        return {!(left || right || arm || p.numb[0] > 0 || p.pain > 0),
                left || right, (left && right) || p.health <= 12, arm,
                arm ? 1.f : std::min(0.8f, p.pain + (p.numb[0] > 0 ? 0.4f : 0.f))};
    }
}
// Apply after tactics, including branches that return early.
template<class P> struct Movement {
    P& p;
    Limits state;
    ~Movement() {
        if (state.down) p.copMove = 0;
        else if (state.leg && p.copMove) p.copMove = 2; // walk
        else if (!state.canSprint && p.copMove == 3) p.copMove = 1;
        if (state.down || state.gunArm) { p.aiming = false; p.pose.reload = -1; }
    }
};
template<class P, class V>
bool disengage(P& p, Limits s, V threat, bool boss) {
    if (!s.down && (boss || p.health > 32)) return false;
    p.pose.reload = -1; p.aiming = false; p.crouch = s.down ? 1.f : 0.f;
    auto away = p.pos - threat; away.y = 0;
    p.goal = s.down ? p.pos : p.pos + away * (10.f / std::max(0.5f, length(away)));
    p.copMove = s.down ? 0 : 2;
    return true;
}
}
