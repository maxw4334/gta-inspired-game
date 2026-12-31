#pragma once
#include <algorithm>
#include <cmath>

namespace guidance {
inline float cruise(float road, int tier, bool highway) {
    const float speed = highway ? (tier == 1 ? 19.f : tier == 2 ? 25.f : 31.f)
                                : road * (tier == 1 ? .82f : tier == 2 ? 1.12f : 1.42f);
    return speed;
}
inline float curve(float heading, float speed) {
    const float error = std::max(0.f, std::fabs(heading) - .025f);
    return std::max(3.f, speed / (1.f + 5.f * error));
}
// Lateral acceleration limit for pure pursuit: shallow lane changes remain fast.
inline float steeringSpeed(float heading, float lookDistance, float speed, float grip) {
    const float curvature = 2.f * std::sin(std::min(1.57f,std::fabs(heading))) / std::max(2.f, lookDistance);
    return std::min(speed, std::sqrt(4.f * std::clamp(grip,.35f,1.4f) / std::max(.001f, curvature)));
}
// Check both ends of a target-lane gap, accounting for closing speed.
inline bool laneGap(float along, float halfLengths, float ownSpeed, float theirSpeed) {
    return along > halfLengths + 6.f + std::max(0.f,ownSpeed-theirSpeed)*2.f ||
           along < -halfLengths - 4.f - std::max(0.f,theirSpeed-ownSpeed)*2.5f;
}
inline float approach(float metres, float exitSpeed, float decel) {
    return std::sqrt(exitSpeed*exitSpeed + 2.f*decel*std::max(0.f,metres));
}
inline bool bayFits(float ahead, float across, float halfLength, float halfWidth) {
    return std::fabs(ahead) < halfLength + 2.95f && std::fabs(across) < halfWidth + 1.32f;
}
}
