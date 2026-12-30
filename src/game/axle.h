#pragma once
#include <algorithm>
#include <cmath>
namespace axle {
// Contact patch forces (N). Transfer only unused demand, within coupling capacity.
struct Pull { float front, rear; };
inline Pull split(float demand, float front, float rear, float bias, float coupling) {
    float f = demand*bias, r = demand-f;
    float shift = std::min(coupling*demand, std::max(0.f, f-front));
    float back = std::min(coupling*demand, std::max(0.f, r-rear));
    return {std::min(front,f-shift+back),std::min(rear,r+shift-back)};
}
// The clutch between the axles closes on demand: a pump has to build pressure first, and lets go more gently than it bites.
// spin: how far the axle that is always driven asks for more than its tyres hold (0..); throttle: closed a little in advance, pulling away.
inline float couple(float lock, float spin, float throttle, float speed, float dt) {
    const float ahead = .30f*throttle*std::clamp(1.f-speed/14.f,0.f,1.f);
    const float want = std::clamp(std::max(ahead, spin*4.f),0.f,1.f);
    return lock+(want-lock)*(1.f-std::exp(-dt/(want>lock ? .10f : .32f)));
}
// Section width in metres and aspect ratio in percent. Taller sidewalls flex further before peak force.
inline float flex(float width, float profile) {
    return std::clamp((width*profile*.01f-.12f)/.06f,-1.f,1.f);
}
inline float intervention(float yawError, float slide, float threshold) {
    return std::clamp(std::max((std::fabs(yawError)-.12f)/.5f,
                               (std::fabs(slide)-threshold)/.22f),0.f,1.f);
}
}
