#include "game/player_gaze.h"
#include <cassert>
using namespace player_gaze;
int main() {
    for (int hz : {30,60,120,240}) {
        float dt = 1.f/hz;
        Look l{};
        for (int i=0;i<hz/5;++i) {
            auto n=update(l,dt,-.7f,0,1.f,1,3,.4f,0,0,5);
            assert(std::abs(n.yaw-l.yaw)<=4.901f*dt);
            l=n;
        }
        assert(l.yaw>.48f);
        for(int i=0;i<hz;++i) l=update(l,dt,0,0,0,1,2,0,0,-1,2);
        assert(l.yaw<-.65f && l.pitch<-.23f);
        for(int i=0;i<hz;++i) l=update(l,dt,0,0,0,1,2,0,1,-1,2);
        assert(std::abs(l.yaw)<.001f && std::abs(l.pitch)<.001f);
        for(float a : {-3.14f,3.14f})
            assert(std::abs(update({},dt,a,0,a,1,2,0,0,0,5).yaw)<.001f);
    }
}
