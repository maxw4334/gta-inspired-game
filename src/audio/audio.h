#pragma once
// Procedural audio: everything is synthesised (engine, tyres, wind, surf, horn).
#include "core/common.h"
#include <atomic>

struct AudioParams {
    std::atomic<float> engineRpm{0};      // 0 = engine off
    std::atomic<float> engineLoad{0};     // throttle 0..1
    std::atomic<float> engineMaxRpm{6000};
    std::atomic<float> tyreSlip{0};       // 0..1
    std::atomic<float> speed{0};          // m/s of the listener
    std::atomic<float> surf{0};           // 0..1 closeness to the shore
    std::atomic<float> city{0};           // 0..1 urban ambience
    std::atomic<float> night{0};
    std::atomic<bool> horn{false};
    std::atomic<float> master{0.8f};
    std::atomic<float> impact{0};         // one-shot crash thump, consumed by the mixer
    std::atomic<int> footstep{0};         // incremented per step
    std::atomic<float> rain{0};           // 0..1 rain intensity at the listener
    std::atomic<float> wind{0};           // 0..1 weather wind (separate from speed wind)
    std::atomic<float> muffle{0};         // 0..1 inside a vehicle (rain/wind/thunder dulled)
    std::atomic<float> thunder{0};        // one-shot thunder volume, consumed by the mixer
    std::atomic<bool> thunderClose{false};
    // weapons: bump shotSeq after setting shotKind/shotVol to fire one shot voice
    std::atomic<uint32_t> shotSeq{0};
    std::atomic<int> shotKind{0};         // 0 punch, 1 pistol, 2 smg, 3 shotgun, 4 rifle, 5 empty click
    std::atomic<float> shotVol{1};
    std::atomic<float> explosion{0};      // one-shot blast volume, consumed by the mixer
    std::atomic<int> cash{0};             // incremented per pickup (coin chime)
    std::atomic<float> siren{0};          // 0..1 loudness of the nearest police siren
    std::atomic<float> sirenYelp{0};      // 0 = slow wail, 1 = fast yelp (close pursuit)
    std::atomic<float> heli{0};           // 0..1 loudness of the police helicopter's rotor
};

class Audio {
public:
    bool init();
    void shutdown();
    void pause(bool p);
    AudioParams params;
private:
    void* device = nullptr;
    static void callback(void* dev, void* out, const void* in, unsigned frames);
    void mix(float* out, unsigned frames);
    // synthesis state
    double enginePhase = 0, hornPhase1 = 0, hornPhase2 = 0;
    float rpmSmooth = 0, loadSmooth = 0, slipSmooth = 0, speedSmooth = 0;
    float lp1 = 0, lp2 = 0, windLp = 0, surfLp = 0, surfLp2 = 0, cityLp = 0, squealPhase = 0;
    float impactEnv = 0, impactLp = 0;
    int lastFootstep = 0; float stepEnv = 0, stepLp = 0;
    float rainSmooth = 0, rainLp = 0, rainHp = 0, dropEnv = 0, dropLp = 0, windSmooth = 0, gustLp = 0, weatherWindLp = 0, weatherWindLp2 = 0;
    struct Rumble { float env, lp, lp2, crack, t, gain; };
    Rumble rumbles[4]{};
    struct Shot { float t = 10, gain = 0, lp = 0, lp2 = 0, hp = 0; int kind = 0; };
    Shot shots[6];
    uint32_t lastShotSeq = 0;
    int lastCash = 0; float cashT = 10;
    double sirenPhase = 0, sirenLfo = 0; float sirenSmooth = 0, yelpSmooth = 0, sirenLp = 0;
    double heliPhase = 0; float heliSmooth = 0, heliLp = 0, heliLp2 = 0;
    uint32_t noiseState = 12345;
    double time = 0;
    float sampleRate = 48000;
    float noise() { noiseState ^= noiseState << 13; noiseState ^= noiseState >> 17; noiseState ^= noiseState << 5; return (noiseState & 0xFFFF) / 32768.f - 1.f; }
};
