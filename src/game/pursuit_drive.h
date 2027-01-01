#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace pursuit {
// Metres, radians and seconds. No writes to the car's transform or velocity.
struct Driver {
    uint32_t id = 0;
    float turn = 0, side = 0, setup = 0, press = 0, rest = 0, probe = 0, held = 0;
    bool room = false;
    void cancel() {
        if (press > 0 || setup > 0) rest = 5.f;
        setup = press = side = 0;
    }
    void step(float dt) {
        rest = std::max(0.f, rest-dt);
        probe -= dt;
        if (press > 0 && (press -= dt) <= 0) {
            cancel();
            rest = 6.f;
        }
    }
    // Boxed in by a queue: wait a moment, then lean on it at walking pace until there is room again. Two cruisers side by side
    // behind the same jam would otherwise each wait for the other's lane for ever.
    bool nudge(bool boxed, float speed, float dt) {
        if (held > 0 ? !boxed : false) held -= dt*2.f;
        else if (boxed && (std::abs(speed) < 1.f || held > 2.f)) held = std::min(4.f, held+dt);
        held = std::max(0.f, held);
        return held > 2.f;
    }
    // Keep the same steering lock across the +/- pi discontinuity.
    float heading(float error, float left, float right) {
        if (std::abs(error) < 1.45f) turn = 0;
        if (!turn && std::abs(error) > 2.55f)
            turn = std::abs(left-right) > 1.f ? (right > left ? 1.f : -1.f) : (error > 0 ? 1.f : -1.f);
        return turn ? turn*std::abs(error) : error;
    }
    // Only one car gets a short contact window. Weaving, braking or traffic spoils it.
    float offset(bool eligible, float lateral, float back, float relativeSpeed, float width, float dt) {
        if (!eligible || !room || rest > 0 || back < 1.f || back > 24.f) { cancel(); return 0; }
        if (!side) side = lateral >= 0 ? 1.f : -1.f;
        if (!press) {
            setup += dt;
            if (setup > 3.5f) { cancel(); return 0; }
            if (back < 3.8f && std::abs(relativeSpeed) < 2.f && std::abs(lateral-side*width)<.55f)
                press = .48f;
        }
        return side*(press > 0 ? width*.53f : width);
    }
};
inline float targetSpeed(float speed, float back, int rank, bool flank) {
    const float gap = flank ? 3.1f : 8.f + std::min(rank,5)*7.f;
    float delta = back-gap;
    return std::max(0.f, speed + std::clamp(delta*.62f,-12.f,rank ? 7.f : 11.f));
}
inline float cornerLimit(float angle, float grip, float top) {
    const float t = std::clamp((std::abs(angle)-.06f)/1.5f,0.f,1.f);
    return 6.f + (top-6.f)*(1.f-t)*(1.f-t)*std::sqrt(std::clamp(grip,.55f,1.f));
}
inline float followLimit(float otherSpeed, float distance, float length, float grip) {
    float free = std::max(0.f,distance-length-2.f);
    return std::sqrt(otherSpeed*otherSpeed+12.f*std::clamp(grip,.45f,1.f)*free);
}
}

namespace pursuit {
// Apply before traffic, grip and obstacle caps. Speeds are m/s.
inline float interceptSpeed(float normal,int stars,bool active,bool fastRoad,float gap,
                            float bend,float grip,float vehicleMax){
    if(!active||!fastRoad||stars<2||gap<=25)return normal;
    float top=std::min(vehicleMax,stars==2?38.f:stars==3?48.f:51.f);
    return std::min(cornerLimit(bend,grip,top),normal+std::min(16.f,(gap-25)*.22f));
}
inline bool requestTurnaround(float headingDot,float behind,float lateral,bool legalAndClear){
    return legalAndClear&&headingDot<-.65f&&behind>4&&behind<95&&std::abs(lateral)<16;
}
}
