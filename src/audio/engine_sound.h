#pragma once
// One car's voice: every cylinder firing is a pulse of gas pushed down an exhaust pipe that rings, through a silencer
// that opens up with load. Plus intake hiss, tyres rolling, tyres sliding, and grit when off the road.
#include "audio/audio.h"
#include <atomic>
#include <vector>

struct Sample { std::vector<int16_t> pcm; int channels = 1; float rate = 44100; int frames = 0; std::atomic<bool> ready{false}; };
// Recorded loops every car shares: engines held at one speed, tyres sliding, metal dragged along a wall.
enum CarLoop { ENG_IDLE, ENG_LOW, ENG_MID, ENG_HIGH, ENG_V8LOW, ENG_V8MID, ENG_BUS, SKID1, SKID2, SKID3, SKID4, SKID_DIRT, SCRAPE, CARLOOPS };
constexpr const char* CARLOOP_FILES[CARLOOPS] = {"engine_idle", "engine_low", "engine_mid", "engine_high", "engine_v8low", "engine_v8mid", "engine_bus", "skid_1", "skid_2", "skid_3", "skid_4", "skid_dirt", "scrape"};

class EngineSound {
public:
    void init(float sampleRate, uint32_t seed, const Sample* loops);
    void setKind(EngineKind k);
    // Once per block. rpm 0 = engine off.
    void control(float rpm, float load, float speed, float slip, float brake, float wet, bool offRoad, float scrape, float doppler, float dt);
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
    float roadLp = 0, rubLp = 0, scrub1 = 0, scrub2 = 0, sqWob = 0;
    const Sample* loops = nullptr;
    struct Play { int id = -1; double at = 0; float inc = 0, vol = 0, to = 0, fade = 0.0012f; } eng[2], skid[2], dirt, grind;
    float scrapeNow = 0, engLp = 0;
    float brake = 0, brakeOn = 0, absPh = 0, absEnv = 0, absHz = 12, b1 = 0, b2 = 0, b3 = 0, b4 = 0, b5 = 0, b6 = 0, brLp = 0, padPh = 0;
    float play(Play& p);
};
