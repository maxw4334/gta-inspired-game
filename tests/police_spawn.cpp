#include "game/police_spawn.h"
#include <cassert>
using namespace police_spawn;
int main() {
    Ask a; a.vz = 20; a.stars = 1; a.limit = 12; a.spotted = true; // driving towards +z
    a.seen = true;
    assert(allowed(a) && !fits(a, 0, 100) && fits(a, 0, -100) && fits(a, 100, 0) && !fits(a, 0, -40));
    a.stars = 3; assert(!fits(a, 0, 100) && fits(a, 0, 160)); // from three stars they may cut him off, far enough away to see it coming
    a.seen = false; a.lz = -120; a.stars = 1;
    a.unseen = 1; assert(allowed(a) && !fits(a, 0, 200) && fits(a, 0, -150));
    for (int stars = 1; stars <= 5; stars++) { a.stars = stars; a.limit = 8.f + 4.f * stars; a.unseen = a.limit - 2.f; assert(!allowed(a)); } // two seconds to go: never
    a.stars = 4; a.limit = 24; a.unseen = 5; assert(allowed(a));
    a.spotted = false; a.unseen = 30; assert(allowed(a) && !fits(a, 0, 120)); // only reported: they still come, to the scene
    a.unseen = 5; a.lz = 0; assert(!fits(a, 0, 100) && fits(a, 90, 20)); a.unseen = 30;
    a.vx = a.vz = 0; assert(fits(a, 0, 115)); // standing still there is no ahead
}
