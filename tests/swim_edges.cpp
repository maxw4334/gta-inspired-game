#include "../src/game/swimming.h"
#include <cassert>

int main() {
    const swimming::Pool pool{0,0,4,5,0};
    for (int hz : {30,60,120,240}) {
        float dt = 1.f/hz;
        swimming::State s;
        auto coast = [&](float depth) { s.update(dt,-depth,depth,nullptr,false,0,1,false); };
        coast(.2f); assert(!s.active);
        coast(.55f); assert(s.wading && !s.blend);
        coast(1.1f); assert(s.active && !s.wading);
        coast(.8f); assert(!s.wading);
        coast(.6f); assert(s.wading);
        coast(.25f); assert(!s.active);
        s.update(dt,2,4,nullptr,false,0,1,false); assert(!s.active);
        s.update(dt,-3,4,nullptr,true,0,1,false); assert(!s.active);
        for (int side : {1,-1}) for (bool alongX : {true,false}) {
            s = {};
            float pos = (alongX ? 4 : 5)-.19f;
            auto step = [&](float push) {
                float p = pos*side, u = push*side;
                s.update(dt,0,0,&pool,false,alongX?u:0,alongX?0:u,true,
                         alongX?p:0,alongX?0:p);
                pos += dt*side*(alongX?s.vx:s.vz);
            };
            for(int i=0;i<hz;i++) step(.1f);
            assert(!s.climb && s.sink>1.2f && !s.speed);
            for(int i=0;i<hz/5;i++) step(1);
            assert(s.climb>0);
            for(int i=0;i<hz/5;i++) step(0);
            assert(!s.climb);
            for(int i=0;i<2*hz && pos <= (alongX?4:5);i++) step(1);
            assert(pos > (alongX?4:5) && s.sink<.05f);
            coast(0); assert(!s.active && !s.climb);
        }
    }
}
