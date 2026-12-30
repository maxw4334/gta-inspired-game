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
// Section width in metres and aspect ratio in percent. Taller sidewalls flex further before peak force.
inline float flex(float width, float profile) {
    return std::clamp((width*profile*.01f-.12f)/.06f,-1.f,1.f);
}
inline float intervention(float yawError, float slide, float threshold) {
    return std::clamp(std::max((std::fabs(yawError)-.12f)/.5f,
                               (std::fabs(slide)-threshold)/.22f),0.f,1.f);
}
}
