#pragma once
// One car's voice. The engine is a set of takes made at a dozen speeds, pulling and coasting, all played in step with one
// crankshaft so they blend without beating. Plus overrun crackle, tyres rolling, tyres sliding, and grit when off the road.
#include "audio/audio.h"
#include <atomic>
#include <vector>

struct Sample { std::vector<int16_t> pcm; int channels = 1; float rate = 44100; int frames = 0; std::atomic<bool> ready{false}; };
// Sounds every car shares: one file of takes per kind of engine (see engine_takes.h), tyres sliding, metal dragged along a wall.
enum CarLoop { ENG_FIRST, SKID1 = ENG_FIRST + (int)EngineKind::COUNT, SKID2, SKID3, SKID4, SKID_DIRT, SCRAPE, CARLOOPS };
constexpr const char* CARLOOP_FILES[CARLOOPS] = {"engine_four", "engine_cab", "engine_six", "engine_v8", "engine_cruiser", "engine_truck", "engine_sports", "engine_van", "engine_diesel", "skid_1", "skid_2", "skid_3", "skid_4", "skid_dirt", "scrape"};

class EngineSound {
public:
    void init(float sampleRate, uint32_t seed, const Sample* loops);
    void setKind(EngineKind k, uint64_t key); // key: which car, so each keeps a voice of its own
    // Once per block. rpm 0 = engine off.
    void control(float rpm, float load, float speed, float slip, float brake, float wet, bool offRoad, float scrape, float doppler, float dt, float motor = -1, int surface = 0);
    float tick();

private:
    Rng rng{1};
    float sr = 48000;
    int kind = 0;
    float rpm = 0, load = 0, speed = 0, slip = 0, on = 0, doppler = 1, wet = 0, rough = 0; // smoothed
    double crank = 0;                                    // engine cycles turned, two revs each
    float at = 0, atStep = 0, pull = 0, pullStep = 0, gain = 0, gainStep = 0; // place among the takes, on or off the throttle, loudness
    float hunt = 0, huntTo = 0, spin = 0, spinStep = 0;  // idle never holds quite still
    float size = 1, tone = 0, toneLp = 0, throttleWas = 0, crackle = 0; // this car's own voice; crackle: fuel left to burn in the pipe
    float spool = 0, whine = 0, air = 0, airLp = 0, spd0 = 0; // turbo speed and note; air let out of the brakes
    float pop = 0, popN = 0, pop1 = 0, pop2 = 0, pop3 = 0, pop4 = 0; int beat = 0;
    float road1 = 0, road2 = 0, road3 = 0, grit = 0, grit1 = 0, grit2 = 0;
    float roadLp = 0, rubLp = 0, scrub1 = 0, scrub2 = 0, sqWob = 0;
    const Sample* loops = nullptr;
    struct Play { int id = -1; double at = 0; float inc = 0, vol = 0, to = 0, fade = 0.0012f; } skid[2], dirt, grind;
    float scrapeNow = 0;
    float brake = 0, brakeOn = 0, absPh = 0, absEnv = 0, absHz = 12, b1 = 0, b2 = 0, b3 = 0, b4 = 0, b5 = 0, b6 = 0, brLp = 0, padPh = 0;
    float play(Play& p);
    float engine();
    float motorOn = 0, motorLoad = 0, mph1 = 0, mph2 = 0, mph3 = 0, hum1 = 0, hum2 = 0, hum3 = 0; // the electric side: whine of motor and gears, and the hum that warns people on foot
    float motorVoice();
    float roll = 1, hiss = 0.25f, gritW = 0.02f, squeal = 1, joints = 0, joint = 0, jointAt = 0, jLp = 0; // what the road is made of, eased; and the seams between slabs of concrete
};
