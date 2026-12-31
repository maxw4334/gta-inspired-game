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
    a.stars = 2; a.limit = searchSeconds(2,true); a.unseen=6; assert(allowed(a));
    a.unseen=9; assert(!allowed(a));
    assert(searchSeconds(1,true)==12.f && searchSeconds(2,true)==24.f);
    for (int stars = 1; stars <= 5; stars++) { a.stars = stars; a.limit = 8.f + 4.f * stars; a.unseen = a.limit - 2.f; assert(!allowed(a)); } // two seconds to go: never
    a.stars = 4; a.limit = 24; a.unseen = 5; assert(allowed(a));
    a.spotted = false; a.unseen = 30; assert(allowed(a) && !fits(a, 0, 121)); // beyond report radius
    a.unseen=5; a.lz=0;
    assert(fits(a, 0,100) && fits(a,90,20)); // report area, regardless of unseen heading
    assert(!fits(a,0,50)); // never materialize on top of player
    a.pz=400; a.lz=0;
    assert(fits(a,0,100) && !fits(a,0,500)); // scene remains fixed
    a.vz=-20; assert(fits(a,0,100)); // hidden driver's heading cannot affect dispatch
}
