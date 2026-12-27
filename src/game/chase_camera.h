#pragma once
#include <algorithm>
#include <cmath>

namespace chase {
// Integrate a rate-limited exponential exactly, including a transition
// from constant angular speed to the exponential tail within one frame.
inline float yawStep(float error, float follow, float dt) {
    if (follow <= 0 || dt <= 0) return 0;
    const float angle = std::abs(error);
    const float rate = 2.85f;
    const float linear = std::clamp((angle - rate / follow) / rate, 0.f, dt);
    const float turn = rate * linear;
    return std::copysign(turn + (angle - turn) * (1.f - std::exp(-follow * (dt - linear))), error);
}

// Track only collision compression so acceleration and FOV effects stay independent.
inline float boom(float desired, float clear, float& compression, float dt) {
    compression = std::max(desired - clear, compression * std::exp(-9.f * dt));
    return std::max(0.4f, desired - compression);
}
}
