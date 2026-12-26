#include "game/ped_recovery.h"
#include <cassert>
#include <initializer_list>
int main() {
    using namespace ped_recovery;
    assert(needsBody(false, false, false, 0));
    assert(!needsBody(false, true, false, 3));
    assert(needsBody(false, true, false, 0));
    assert(needsBody(false, true, true, 3));
    assert(!needsBody(true, false, true, 0));
    assert(sameLevel(2.f, 2.2f));
    assert(!sameLevel(2.f, 6.f) && !sameLevel(6.f, 2.f));
    for (int fps : {30, 60, 90, 120, 144, 240}) {
        float d = 0, v = 2.6f, decay = std::exp(-3.f / fps);
        for (int i = 0; i < fps; ++i) {
            d += v * travel(decay);
            v *= decay;
        }
        assert(std::abs(d - 2.6f * (1.f - std::exp(-3.f)) / 3.f) < 1e-5f);
    }
}
