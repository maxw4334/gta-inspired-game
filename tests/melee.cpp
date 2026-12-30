#include "../src/game/melee.h"
#include <cassert>
int main() {
    for (int hz : {30,60,120,240}) {
        float dt = 1.f/hz;
        brawl::State f;
        f.start();
        int contacts = 0;
        for (int i=1; i<=hz; ++i) if (f.tick(dt,false)) {
            ++contacts;
            assert(i*dt >= .169f && i*dt < .171f+dt);
        }
        assert(contacts == 1);
        assert(!f.land(1) && !f.land(1) && !f.land(2));
        assert(!f.land(2) && f.land(2) && !f.land(2));
        for (int i=0;i<hz;i++) f.tick(dt,true);
        assert(!f.land(2) && f.hits==1);
        assert(f.block(1) && !f.counter);
        f.tick(dt,false);
        f.tick(dt,true);
        assert(!f.block(-1) && f.block(.9f) && f.counter>0);
        f.start();
        assert(!f.block(1) && f.riposte);
        while (!f.tick(dt,false)) {}
        assert(f.land(3));
        f.start();
        assert(!f.riposte);
    }
}
