#pragma once
#include <algorithm>
#include <cmath>

namespace gunfeel {
// Exact critically damped spring. Apply only changes in displacement so
// manual aim adjustments survive the return stroke.
struct Axis {
    float offset = 0, velocity = 0;
    float advance(float dt, float rate) {
        float old = offset, decay = std::exp(-rate * dt);
        float b = velocity + rate * old;
        offset = (old + b * dt) * decay;
        velocity = (velocity - rate * b * dt) * decay;
        if (std::abs(offset) < 1e-6f && std::abs(velocity) < 1e-5f) offset = velocity = 0;
        return offset - old;
    }
};
struct Recoil {
    Axis pitch, yaw;
    float rate = 24.f;
    void fire(float peak, float recovery, float side) {
        rate = recovery;
        // An isolated impulse peaks at 1/rate. Rapid shots overlap.
        float impulse = peak * 2.7182818f * rate;
        pitch.velocity += impulse;
        yaw.velocity += impulse * side;
    }
    void update(float dt, float& elevation, float& heading) {
        if (dt <= 0) return;
        float wanted = elevation + pitch.advance(dt, rate);
        elevation = std::clamp(wanted, -1.3f, 0.9f);
        if (wanted > elevation) {
            pitch.offset = std::max(0.f, pitch.offset - (wanted - elevation));
            pitch.velocity = std::min(0.f, pitch.velocity);
        }
        heading += yaw.advance(dt, rate);
    }
};
}
