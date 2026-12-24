// g++ -std=c++20 -Isrc tests/clip_motion.cpp -o clip_test
#include "game/clip_motion.h"
#include <cassert>
using namespace street_motion;
int main() {
    for (int speed = 0; speed <= 80; ++speed) {
        for (int i = 0; i <= 10; ++i) {
            float pedal = i / 10.f;
            float spin = -speed * 0.19f * pedal * pedal;
            assert(tireNoise(spin, 0.f, speed, pedal, false) == 0.f);
        }
    }
    assert(tireNoise(-18, 0, 18, 1, true) > 0.9f);
    assert(tireNoise(-4, 10, 20, 1, false) > 0.9f);
    assert(tireNoise(15, 0, 1, 0, false) == 0);
    assert(!deploy(10, 8, true, true));
    assert(!deploy(10, 0, true, false));
    assert(!deploy(10, 0, false, true));
    assert(!deploy(35, 0, true, true));
    assert(deploy(14, 2, true, true));
    assert(bullet(20) < 1.5f && bullet(3) < bullet(6));
    for (int fps : {30, 60, 120, 240}) {
        float elapsed = 0;
        while (elapsed < 0.065f) elapsed += 1.f / fps;
        assert(elapsed < 0.1f);
        float prev = 0;
        for (int i = 0; i <= fps; ++i) {
            float t = float(i) / fps;
            float stand = fold(t / 0.64f);
            assert(stand >= prev && stand <= 1);
            prev = stand;
        }
        assert(prev == 1 && fold(-1) == 0);
    }
}
