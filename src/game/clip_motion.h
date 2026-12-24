#pragma once
#include <algorithm>
#include <cmath>

namespace street_motion {
// The ABS controller writes a deliberate longitudinal slip. Keep real side
// scrub and locked rear wheels audible without playing a skid for ABS alone.
inline float tireNoise(float spin, float lateral, float speed, float pedal, bool locked) {
    float allowance = locked ? 0.f : speed * 0.19f * pedal * pedal;
    float drag = std::hypot(std::max(0.f, std::abs(spin) - allowance), lateral);
    float slip = std::clamp((drag - 1.2f - speed * 0.1f) / 5.f, 0.f, 1.f);
    return slip * std::clamp((speed - 1.5f) / 4.f, 0.f, 1.f);
}
inline bool deploy(float distance, float speed, bool slow, bool seen) {
    return slow && seen && distance < 29.f && speed < 2.8f;
}
inline float fold(float t) {
    t = std::clamp(t, 0.f, 1.f);
    return t*t*(3.f-2.f*t);
}
inline float bullet(float impulse) { return std::clamp(impulse * 0.24f, 0.35f, 1.45f); }
}
