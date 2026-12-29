#include "game/dispatch.h"
#include <cassert>

int main() {
    using namespace pursuit;
    assert(targetSpeed(20,8,0,false)==20);
    assert(targetSpeed(20,3,0,false)<20);
    assert(targetSpeed(20,14,1,false)<20);
    assert(targetSpeed(20,14,0,false)>20);
    assert(targetSpeed(20,50,0,false)==31);
    assert(cornerLimit(3,1,48)==6);
    assert(cornerLimit(.6f,.6f,48)<cornerLimit(.6f,1,48));
    assert(followLimit(0,5,5,1)==0);
    assert(followLimit(12,15,5,1)<followLimit(12,30,5,1));
    Driver turn;
    assert(turn.heading(3,11,3)<0);
    assert(turn.heading(-3,0,12)<0);
    assert(turn.heading(1,0,0)==1);
    for(int hz : {30,60,120,240}) {
        Driver d;
        float dt=1.f/hz;
        assert(!d.offset(true,2,3,0,2,dt));
        d.room=true;
        assert(!d.offset(false,2,3,0,2,dt));
        assert(d.offset(true,2,3,6,2,dt)==2);
        assert(d.offset(true,2,3,0,2,dt)<2 && d.press>0);
        int count=0;
        for(int i=0;i<6*hz;++i) {
            d.step(dt);
            if(d.offset(true,2,3,0,2,dt)!=0) ++count;
        }
        assert(std::abs(count*dt-.48f)<.04f);
        assert(!d.press && d.rest>0);
        for(int i=0;i<hz;++i) d.step(dt);
        assert(d.offset(true,-2,3,0,2,dt)<0);
        assert(!d.offset(false,0,3,0,2,dt) && d.rest>0);
    }
    dispatch::State<int> state;
    state.driver(7).rest=2;
    state.driver(8).rest=3;
    state.retire(7);
    assert(state.driver(7).rest==0 && state.driver(8).rest==3);
}
