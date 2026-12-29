#include "../src/game/chase_camera.h"
#include <cassert>
#include <cstdio>
int main() {
    using namespace chase;
    assert(yawStep(1,0,1)==0 && yawStep(1,3,0)==0);
    float reference = 0;
    for (int hz : {30,60,120,240}) {
        float dt = 1.f/hz, error = 3.f, compression = 0, distance = 2;
        assert(boom(8,2,compression,dt)==2);
        for (int i=0;i<hz;i++) {
            float step = yawStep(error,4,dt);
            assert(step >= 0 && step <= error && step <= 2.851f*dt);
            assert(yawStep(-error,4,dt)==-step);
            error -= step;
            float next = boom(8,8,compression,dt);
            assert(next >= distance && next <= 8);
            distance = next;
        }
        if (reference) assert(std::abs(error-reference)<0.0001f);
        reference=error;
        assert(distance>7.99f && boom(8,1,compression,dt)==1);
        printf("%d Hz residual %.5f rad distance %.4f m\n",hz,error,distance);
    }
}
