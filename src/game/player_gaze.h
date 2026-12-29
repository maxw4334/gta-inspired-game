#pragma once
#include <algorithm>
#include <cmath>

namespace player_gaze {
struct Look { float yaw, pitch; };
inline float ramp(float x, float a, float b) {
    float u = std::clamp((x-a)/(b-a), 0.f, 1.f);
    return u*u*(3.f-2.f*u);
}
// Local angles in radians. The rig already adds turn lead and idle glances.
inline Look update(Look old, float dt, float camera, float elevation, float intent,
                   float magnitude, float speed, float lead, float aim, float carAngle, float distance) {
    float moving = ramp(magnitude, .12f, .75f);
    float follow = 1.f - ramp(std::abs(camera), 1.48f, 2.58f);
    float yaw = std::clamp(camera, -1.02f, 1.02f)*follow;
    float pitch = std::clamp(elevation, -.46f, .46f);
    // Don't look back over the shoulder on an ambiguous 180 degree reversal.
    float ahead = std::clamp(intent, -.84f, .84f)*(1.f-ramp(std::abs(intent),2.4f,3.12f));
    float travel = moving*(1.f-aim);
    yaw += (ahead-yaw)*travel*.83f;
    pitch -= .085f*ramp(speed, 1.f, 5.f)*(1.f-aim);
    // Brief attention while passing the door. Fade near the bumper and behind us.
    float glance = (1.f-aim)*(1.f-ramp(std::abs(camera),.32f,1.1f))
        * ramp(distance,.85f,1.65f)*(1.f-ramp(distance,3.f,4.5f))
        * (1.f-ramp(std::abs(carAngle),1.5f,2.05f))*(1.f-ramp(speed,4.f,6.f))
        * (1.f-ramp(std::abs(lead),.12f,.5f))*moving;
    yaw += (std::clamp(carAngle,-.86f,.86f)-yaw)*glance*.78f;
    pitch += (-.24f-pitch)*glance;
    auto ease = [dt](float from,float to,float response,float rate) {
        return from + std::clamp((to-from)*(-std::expm1(-response*dt)), -rate*dt, rate*dt);
    };
    return {ease(old.yaw,yaw, 7.f+7.f*travel+6.f*aim, 4.9f),
            ease(old.pitch,pitch, 6.f+5.f*aim, 2.6f)};
}
}
