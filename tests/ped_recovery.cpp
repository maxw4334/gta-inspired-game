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
}
