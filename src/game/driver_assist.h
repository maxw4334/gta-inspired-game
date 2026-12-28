#pragma once
#include <algorithm>
#include <cmath>

namespace driver_assist {
// Use road RPM, independent of wheel spin. Pick a safe lower gear directly
// rather than reopening the clutch for each intermediate ratio.
template<class Revs>
int exitGear(int gear, float pedal, bool braking, float redline, Revs revs) {
    if (gear <= 1 || (!braking && pedal < 0.45f)) return gear;
    float limit = braking ? 0.64f : 0.60f + 0.15f * pedal;
    while (gear > 1 && revs(gear - 1) <= redline * limit) --gear;
    return gear;
}

// Leave more of the chassis rotation alone near centre, particularly
// when unwinding the wheel. Retain full correction at large slip angles.
inline float yawAssist(float steer, float slip) {
    float recovery = std::clamp((std::abs(slip) - 0.07f) / 0.09f, 0.f, 1.f);
    float base = 0.68f + 0.20f * std::min(1.f, std::abs(steer));
    return base + (1.f - base) * recovery;
}
}
