#pragma once
#include <algorithm>
#include <cmath>

namespace street_awareness {
// Only advertise a deliberate approach. The Enter action itself remains available.
inline bool hint(float speed, float carSpeed, float distance, float facing) {
    if (speed > 3.6f || carSpeed > 1.5f || distance > 2.35f) return false;
    if (distance < .85f && speed < 1.8f) return true;
    return facing >= (speed > 1.8f ? .45f : -.15f);
}

// Time interval in which a moving pedestrian overlaps the vehicle's path.
// Return a ceiling in m/s. A person walking away from the lane adds no constraint.
inline float crossing(float front, float side, float along, float lateral,
                      float speed, float width) {
    constexpr float clear = 1000.f;
    if (front < 0.f || front > 36.f || std::fabs(lateral) < .15f ||
        side * lateral >= 0.f || std::fabs(side) <= width) return clear;
    const float entry = (std::fabs(side) - width) / std::fabs(lateral);
    if (entry > 2.1f) return clear;
    const float exit = entry + 2.f * width / std::fabs(lateral);
    const float closing = std::max(speed, 3.f) - along;
    if (closing <= 0.f || front > closing * (exit + .35f) ||
        front + 2.f < closing * entry) return clear;
    const float room = front + along * entry - 2.f;
    return std::max(0.f, room * .65f);
}

inline bool visible(float range, float projection) {
    return range < 90.f && projection > .55f * range;
}
}
