#include "../src/core/lighting.h"
#include <cassert>
#include <limits>
int main(){
    lighting::Options o;
    o.step(0,-1,false);
    assert(o.ssr==2 && o.gi==2 && !o.rtShadows);
    o.step(0,1,true);
    assert(o.rtReflections && o.rtShadows);
    assert(!o.effective(false).rtReflections && !o.effective(false).rtShadows);
    o.step(3,1,false);
    assert(o.rtReflections);
    o.step(4,-1,true);
    assert(o.preset()==4 && !o.rtShadows);
    o.step(5,1,true);
    assert(o.targetFps==144);
    o.ssr=99; o.gi=-2; o.targetFps=999; o.sanitize();
    assert(o.ssr==2 && o.gi==0 && o.targetFps==120);
    for(int hz:{30,60,120,240}) {
        lighting::Budget b;
        auto run=[&](float ms,int frames){
            float v=0;
            while(frames--) v=b.update(ms,1.f/hz,120);
            return v;
        };
        assert(run(7,hz)==1);
        assert(run(100,1)==1 && run(7,hz)==1);
        assert(run(13,hz)==.25f);
        assert(run(7,hz)==.25f);
        assert(run(std::numeric_limits<float>::quiet_NaN(),1)==.25f);
        assert(run(3,hz)==.25f && run(3,4*hz)==1);
        assert(run(14,hz)==.25f);
        assert(b.update(15,.01f,0)==1);
    }
}
