#include "game/swimming.h"
#include <cassert>

int main() {
    using namespace swimming;
    Pool small{10,20,3,1.8f,1.5f}, large{0,0,5.4f,2.4f,2.f};
    assert(small.contains(12.9f,1.5f,20) && !small.contains(13.1f,1.5f,20));
    assert(large.contains(5,1.8f,2) && !large.contains(0,5,0));
    for(int hz : {30,60,120,240}) {
        State s;
        float dt=1.f/hz;
        s.update(dt,-0.5f,0.5f,nullptr,false,1,0,false);
        assert(s.wading && s.blend==0); // waist deep: on his feet
        for(int i=0;i<hz;i++) s.update(dt,-1,30,nullptr,false,1,1,false);
        assert(s.active && s.speed>1.46f && s.speed<=1.501f);
        assert(s.floatHeight(30)==-1.26f && s.floatHeight(1)>-1);
        for(int i=0;i<hz;i++) s.update(dt,-0.75f,0.8f,nullptr,false,0,1,true);
        assert(s.active && s.speed>2.48f && s.speed<=2.551f);
        for(int i=0;i<hz;i++) s.update(dt,-1.26f,30,nullptr,false,0,0,false);
        assert(s.speed<0.12f);
        s.update(dt,-0.6f,0.6f,nullptr,false,0,0,false);
        assert(s.wading);
        s.update(dt,-8,12,nullptr,true,1,0,false);
        assert(!s.active);
        for(int i=0;i<hz;i++) s.update(dt,1.8f,-2,&large,false,0,1,false);
        assert(s.active && s.pool && std::abs(s.sink-1.06f)<0.01f);
        for(int i=0;i<hz;i++) s.update(dt,1.8f,-2,nullptr,false,0,0,false);
        assert(!s.active && !s.pool && s.sink==0 && s.blend==0);
    }
}
