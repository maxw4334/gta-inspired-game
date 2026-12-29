// g++ -std=c++20 -Isrc tests/stop_rules.cpp -o stop_rules_test
#include "game/stop_rules.h"
#include <cassert>
#include <initializer_list>

int main() {
    using namespace stop_rules;
    for (int fps : {30, 60, 90, 120, 144, 240}) {
        float dt = 1.f / fps, still = 0, running = 10.999f;
        Result result = Result::Wait;
        // Nearly exhausted the grace period before stopping. Patrol stuck far away.
        int i = 0;
        while (result == Result::Wait && i < 20 * fps) {
            ++i;
            result = pullOver(dt, 0, 140, true, i * dt, false, still, running);
        }
        assert(result == Result::Release && i >= 18 * fps - 1 && i <= 18 * fps + 1);
        assert(running == 10.999f);
        still = running = 0;
        for (i = 0; i < fps; ++i)
            result = pullOver(dt, 0.1f, 12, true, i * dt, true, still, running);
        assert(result == Result::Approach);
        float contact = 0;
        for (i = 0; i < fps * 2; ++i)
            assert(approach(dt, 0, 12, true, i * dt, true, contact) == Result::Wait);
        assert(approach(dt, 0, 12, true, 3, false, contact) == Result::Wait && contact == 0);
        assert(approach(dt, 0, 12, true, 26, false, contact) == Result::Release);
        for (i = 1; i < 3 * fps; ++i) {
            result = approach(dt, 0, 12, true, 24 + i * dt, true, contact);
            if (result != Result::Wait) break;
        }
        assert(result == Result::Ticket && 5 * i >= 13 * fps && 5 * i <= 13 * fps + 5);
        assert(approach(dt, 10, 15, true, 1, false, contact) == Result::Fled);
        assert(pullOver(dt, 20, 140, true, 2, false, still, running) == Result::Fled);
        assert(pullOver(dt, 5, 42, false, 4, false, still, running) == Result::Fled);
    }
}
