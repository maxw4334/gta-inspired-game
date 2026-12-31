#pragma once
#include <cmath>

// Where the next patrol car may come from. The police know what somebody has seen and nothing more: while the player is out
// of sight nobody new turns up on the way he is taking, and once he has nearly shaken a small search off nobody new turns up.
namespace police_spawn {
struct Ask {
    float px = 0, pz = 0, vx = 0, vz = 0; // the player
    float lx = 0, lz = 0;                 // where he was last seen or reported
    int stars = 1;
    bool seen = false, spotted = false;   // seen: right now; spotted: by an officer at some point, not only reported
    float unseen = 0, limit = 1;          // seconds out of sight, and how many it takes to be rid of them
};
// May another car be sent at all?
inline bool allowed(const Ask& a) {
    if (a.seen || !a.spotted) return true;
    if (a.stars == 1) return a.unseen < 1.5f;
    return a.unseen < 0.35f * a.limit;
}
// Contact must be renewed by an officer; a fresh report alone does not track the car.
inline float searchSeconds(int stars, bool spotted) {
    return spotted ? (stars == 2 ? 24.f : 8.f + 4.f * stars) : 50.f + 10.f * stars;
}
// Is (x, z) a fair place for it to appear?
inline bool fits(const Ask& a, float x, float z) {
    const float dx = x - a.px, dz = z - a.pz, d = std::hypot(dx, dz), speed = std::hypot(a.vx, a.vz);
    const float ahead = speed > 5.f && d > 1.f ? (dx * a.vx + dz * a.vz) / (d * speed) : -1.f; // 1: dead ahead
    if (d < 65.f) return false;
    if (a.seen) return a.stars <= 2 ? ahead < 0.25f : ahead < 0.6f || d > 140.f; // called over the radio: from behind and the sides first
    // After contact breaks, use the reported or last observed location only.
    // Actual player distance is an anti-pop-in exclusion, never a target.
    return std::hypot(x - a.lx, z - a.lz) < 240.f;
}
}
