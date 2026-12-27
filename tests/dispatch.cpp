#include "../src/game/dispatch.h"
#include <cassert>
enum class Kind { Hit, Turf, Steal, Takedown, Robbery, Courier, Getaway };
struct Job { Kind type; bool active=true; int stage=1, crewAlive=6; };
int main() {
    for (auto type : {Kind::Hit,Kind::Turf,Kind::Steal,Kind::Takedown,Kind::Robbery}) {
        Job m{type};
        assert(dispatch::hold(m,true));
        assert(!dispatch::hold(m,false));
        m.active=false; assert(!dispatch::hold(m,true));
        m.active=true; m.stage=0; assert(!dispatch::hold(m,true));
    }
    assert(!dispatch::hold(Job{Kind::Courier},true));
    assert(!dispatch::hold(Job{Kind::Getaway},true));
    assert(!dispatch::hold(Job{Kind::Steal,true,2},true));
    assert(!dispatch::hold(Job{Kind::Turf,true,1,1},true));
    for(int hz : {30,60,120,240}) {
        dispatch::State<int> d;
        d.caller=17; d.progress=.5f; d.cancelCall();
        assert(!d.caller && !d.progress && !d.pending.stars);
        d.record(42,1,4);
        float dt=1.f/hz;
        for(int i=0;i<hz*90;i++) assert(!d.pending.ready(dt,true));
        for(int i=0;i<hz*4-1;i++) {
            d.record(90,2,35);
            assert(!d.pending.ready(dt,false));
        }
        assert(d.pending.ready(dt*2,false));
        assert(d.scene==42 && d.pending.stars==2 && d.pending.heat==35);
    }
}
