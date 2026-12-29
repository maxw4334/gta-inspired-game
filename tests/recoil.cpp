#include "game/recoil.h"
#include <cassert>
int main() {
    for (int hz : {30,60,120,240}) {
        gunfeel::Recoil r;
        float p=0, y=0, max=0;
        r.fire(.052f,23,.1f);
        for(int i=0;i<hz;i++){
            r.update(1.f/hz,p,y);
            if (i==hz/5) p-=.1f;
            max=std::max(max,p);
        }
        assert(max>.049f && max<.053f);
        assert(std::abs(p+.1f)<1e-5f && std::abs(y)<1e-5f);
        p=.9f;
        r.fire(.1f,15,0);
        for(int i=0;i<hz;i++) r.update(1.f/hz,p,y);
        assert(std::abs(p-.9f)<1e-5f);
    }
    gunfeel::Recoil r;
    float p=0,y=0;
    for(int i=0;i<10;i++) {
        r.fire(.021f,24,0);
        r.update(.075f,p,y);
    }
    assert(p>.021f && p<.05f);
    r.update(1,p,y);
    assert(std::abs(p)<1e-5f);
}
