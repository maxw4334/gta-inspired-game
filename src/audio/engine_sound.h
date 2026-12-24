#pragma once
// One car's voice: every cylinder firing is a pulse of gas pushed down an exhaust pipe that rings, through a silencer
// that opens up with load. Plus intake hiss, tyres rolling, tyres sliding, and grit when off the road.
#include "audio/audio.h"

class EngineSound {
public:
    void init(float sampleRate, uint32_t seed);
    void setKind(EngineKind k);
    // Once per block. rpm 0 = engine off.
    void control(float rpm, float load, float speed, float slip, float wet, bool offRoad, float doppler, float dt);
    float tick();

private:
    static constexpr int PIPE = 2048;
    struct Pipe { float d[PIPE]{}; int p = 0; float lp = 0; } pipe[2];
    Rng rng{1};
    float sr = 48000;
    int kind = 0;
    float rpm = 0, load = 0, speed = 0, slip = 0, on = 0, doppler = 1, wet = 0, rough = 0; // smoothed
    float phase = 0; int nextCyl = 0;
    float env[2]{}, envS[2]{}, decay = 0.99f;
    float mL1 = 0, mL2 = 0, cut = 0.1f, body1 = 0, body2 = 0, bark1 = 0, bark2 = 0, in1 = 0, in2 = 0, clat1 = 0, clat2 = 0, dc = 0, pop = 0, popRate = 0;
    float road1 = 0, road2 = 0, road3 = 0, grit = 0, grit1 = 0, grit2 = 0;
    float sqPh[3]{}, sqJit[3]{}, sqAmp[3]{}, sq1[3]{}, sq2[3]{}, scrub1 = 0, scrub2 = 0, sqWob = 0;
    float limiter = 0;
};
