#include "game/driver_assist.h"
#include <cassert>

int main() {
    const float ratios[] = {3.3f,2.1f,1.45f,1.08f,0.83f};
    auto select = [&](float mph, float gas, bool brake) {
        auto rpm = [&](int g) { return mph * 0.44704f * 0.92f / 50.f * ratios[g-1] / ratios[4]; };
        return driver_assist::exitGear(5,gas,brake,1.f,rpm);
    };
    assert(select(97,0,true)==5);
    assert(select(42,0,true)==3);
    assert(select(42,1,false)==3);
    assert(select(42,0,false)==5);
    assert(select(30,1,false)==2);
    assert(select(4,0,true)==1);
    assert(driver_assist::yawAssist(0,0)<driver_assist::yawAssist(1,0));
    assert(driver_assist::yawAssist(0,-0.2f)==1);
}
