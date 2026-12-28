#pragma once
#include <algorithm>
#include <cmath>
#include <string>

struct autoDriveState {
    bool active = false, joining = false;
    int speed = 2;
    std::string reason;
    float steering = 0, strayed = 0; // strayed: seconds away from the route
    void start(int tier) {
        joining = joining || !active;
        if (!active) steering = strayed = 0;
        active = true;
        speed = std::clamp(tier, 1, 3);
        reason.clear();
    }
    void stop(const char* why) { active = joining = false; reason = why; }
    float cruise() const { return speed == 1 ? 0.72f : speed == 2 ? 1.f : 1.18f; }
    bool takeControl(int stars, float steer, float brake, bool handbrake) {
        if (active && stars) stop("Wanted");
        if (active && (std::abs(steer) > 0.001f || brake > 0 || handbrake)) stop("Manual control");
        return active;
    }
    float approach(float remaining) const {
        // 3.5 m/s^2 comfortable braking, stop short of the destination.
        return std::sqrt(7.f * std::max(0.f, remaining - 3.f));
    }
};
