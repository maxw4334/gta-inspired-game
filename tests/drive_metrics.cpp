#include "game/drive_metrics.h"
#include <cassert>
#include <initializer_list>
using namespace drive_metrics;
int main() {
    for (int fps : {30, 60, 90, 120, 240}) {
        float dt = 1.f / fps;
        assert(steps(2.f, dt) == 2 * fps);
        float speed = 20.f;
        Stop s(speed);
        for (int i=0; i<2*fps; ++i) {
            float after = std::max(0.f, speed - 10.f * dt);
            s.sample(dt, after, (speed + after) * 0.5f * dt);
            speed = after;
        }
        assert(s.done);
        assert(std::fabs(s.seconds - 1.95f) < 0.001f);
        // Constant deceleration: distance to the 0.5 m/s stop threshold.
        assert(std::fabs(s.metres - (400.f-0.25f)/20.f) < 0.015f);
        const float metres = s.metres;
        s.sample(dt, 3.f, 5.f);
        assert(s.metres == metres);
    }
    Stop s(10.f);
    s.sample(1.f, 9.f, 9.5f);
    assert(!s.done && s.seconds == 1.f && s.metres == 9.5f);
    Stop stationary(0.f);
    assert(stationary.done);
}
