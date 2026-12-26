#pragma once
#include <algorithm>
#include <cmath>

// Driver controls are independent axes. Walking uses a radial stick instead.
namespace driving_input {
inline float stick(float x, float dead = 0.08f) {
    const float a = std::clamp(std::fabs(x), 0.f, 1.f);
    return a <= dead ? 0.f : std::copysign((a - dead) / (1.f - dead), x);
}
inline float trigger(float x, float dead = 0.03f) {
    // SDL3 triggers are already 0 to 1, unlike GLFW's signed triggers.
    return std::clamp((x - dead) / (1.f - dead), 0.f, 1.f);
}
inline float keyboardSteer(bool left, bool right) {
    return float(right) - float(left);
}
}
