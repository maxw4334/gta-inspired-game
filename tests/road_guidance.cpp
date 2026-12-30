#include "game/road_guidance.h"
#include <cassert>

int main() {
    for (int tier = 1; tier <= 3; ++tier) {
        const float speed = guidance::cruise(21.f,tier,true);
        assert(speed > 14.f && speed <= 31.f);
        assert(guidance::curve(0.f,speed) == speed);
        assert(guidance::curve(.5f,speed) < speed);
        assert(guidance::curve(.5f,speed) == guidance::curve(-.5f,speed));
        if (tier > 1) assert(speed > guidance::cruise(21.f,tier-1,true));
    }
    assert(guidance::cruise(8.f,3,false) < guidance::cruise(14.f,3,false));
    assert(guidance::approach(-2.f,6.f,3.6f)==6.f);
    assert(guidance::approach(80.f,0.f,3.8f)<25.f);
    assert(guidance::approach(140.f,0.f,3.8f)>31.f);
    assert(!guidance::bayFits(0.f,3.2f,2.4f,1.f));
    assert(!guidance::bayFits(7.f,0.f,2.4f,1.f));
    assert(guidance::bayFits(0.f,0.f,2.4f,1.f));
    assert(guidance::bayFits(0.f,3.2f,1.f,2.4f));
}
