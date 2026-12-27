#include "../src/game/car_security.h"
#include <cassert>
using namespace theft;
int main() {
    int counts[4]{};
    for(unsigned i=0;i<1000;i++) {
        ++counts[int(level(i,false))];
        assert(level(i,true)>=Level::Alarm);
    }
    for(int n:counts) assert(n>0);
    for(int hz:{30,60,120,240}) {
        float dt=1.f/hz;
        Attempt a{true,7,Level::Tracker};
        assert(a.step(dt,true,true)==Attempt::Forced);
        a={true,7,Level::Tracker};
        assert(a.step(dt,false,false)==Attempt::Cancel);
        a={true,7,Level::Tracker};
        assert(a.step(3,false,true)==Attempt::Cancel);
        a={true,7,Level::Tracker};
        for(int i=0;i<2*hz;i++) assert(a.step(dt,false,true)==Attempt::Waiting);
        assert(a.step(dt,true,true)==Attempt::Quiet);
        Device d{7}; d.pulses=3; d.alarm=8;
        int reports=0,beeps=0;
        for(int i=0;i<40*hz;i++) {
            d.tick(dt,true,false); reports+=d.ping; beeps+=d.beep;
        }
        assert(reports==3 && beeps==10);
        d=Device{7}; d.pulses=3;
        for(int i=0;i<3*hz;i++) d.tick(dt,true,true);
        d.tick(dt,true,false);
        assert(d.progress==0);
        float next=d.next;
        for(int i=0;i<20*hz;i++) d.tick(dt,false,true);
        assert(d.next==next && !d.ping);
        for(int i=0;i<5*hz;i++) d.tick(dt,true,true);
        assert(!d.pulses && !d.ping);
    }
}
