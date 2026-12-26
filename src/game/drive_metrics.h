#pragma once
#include <algorithm>
#include <cmath>

namespace drive_metrics {
inline int steps(float seconds, float dt) {
    return static_cast<int>(std::lround(seconds / dt));
}

// Track whether a stop completed. Integrate actual travelled distance, including
// any lateral movement. Interpolate the last sample at the 0.5 m/s threshold
// instead of counting a whole extra tick or a subsequent shift into reverse.
struct Stop {
    static constexpr float threshold = 0.5f;
    explicit Stop(float entrySpeed) : previous(entrySpeed), done(entrySpeed <= threshold) {}
    void sample(float dt, float speed, float travel) {
        if (done) return;
        float part = 1.f;
        if (speed <= threshold) {
            part = std::clamp((previous - threshold) / (previous - speed), 0.f, 1.f);
            done = true;
        }
        seconds += dt * part;
        metres += travel * part;
        previous = speed;
    }
    float previous, seconds = 0, metres = 0;
    bool done;
};
}
