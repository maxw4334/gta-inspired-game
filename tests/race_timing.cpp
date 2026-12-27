#include "game/race_timing.h"
#include <array>
#include <cassert>
using namespace race_timing;
struct Car { int grid; double finish; int order = 0; };

int main() {
    assert(hundredths(59.996) == 6000);
    assert(hundredths(59.994) == 5999);
    Splits a, b;
    double gap = 0;
    a.prepare(100); b.prepare(100);
    assert(!a.gap(b, gap));
    assert(a.advance(-5, 15, 100, 0, 2) < 0);
    assert(b.advance(-5, 15, 100, 1, 2) < 0);
    assert(a.gap(b, gap) && gap == -1);
    a.advance(15, 5, 100, 2, 2);
    a.advance(5, 15, 100, 4, 2);
    assert(a.gap(b, gap) && gap == -1);
    b.advance(15, 25, 100, 3, 1);
    a.advance(15, 25, 100, 6, 1);
    assert(a.gap(b, gap) && gap == 3);
    assert(a.times.size() == 3);
    assert(a.advance(25, 100, 100, 7, 5) == 12);
    assert(a.advance(100, 101, 100, 12, 1) < 0);
    assert(a.times.size() == 11);
    for (int fps : {30, 60, 90, 120, 144, 240}) {
        Splits first, second;
        int tick = 0;
        std::array<Car,3> field{{{5,-1}, {3,-1}, {2,-1}}};
        for (int frame = 1; frame <= 2 * fps; ++frame) {
            while (tick < frame * 60 / fps) {
                auto run = [&](Car& car, Splits& splits, float offset) {
                    if (car.finish < 0)
                        car.finish = splits.advance(tick - offset, tick + 1 - offset, 100, tick / 60., 1./60.);
                };
                run(field[0], second, 5.75f);
                run(field[1], first, 5.25f);
                ++tick;
            }
            classify(field);
        }
        assert(field[0].order == 1 && field[1].order == 0);
        assert(std::abs(field[0].finish - 105.75 / 60.) < 1e-9);
        assert(std::abs(field[1].finish - 105.25 / 60.) < 1e-9);
        field[2].finish = field[1].finish;
        std::reverse(field.begin(), field.end());
        classify(field);
        assert(field[0].order == 0 && field[1].order == 1 && field[2].order == 2);
    }
}
