#pragma once
#include <algorithm>
#include <cmath>
#include <vector>

namespace swimming {
struct Pool {
    float x, z, halfX, halfZ, surface;
    bool contains(float px, float py, float pz) const {
        return std::abs(px-x) <= halfX && std::abs(pz-z) <= halfZ &&
               py >= surface-0.55f && py <= surface+0.18f;
    }
};

struct State {
    bool active = false, pool = false;
    float blend = 0, speed = 0, sink = 0;
    float vx = 0, vz = 0;
    void update(float dt, float feet, float depth, const Pool* basin, bool underground,
                float x, float z, bool sprint) {
        bool was = active;
        pool = basin != nullptr;
        // Hysteresis keeps a small shoreline ripple from switching gait every step.
        float threshold = was ? 0.68f : 0.92f;
        active = pool || (!underground && depth >= threshold && feet <= -threshold);
        float change = std::min(1.f, dt*5.f);
        blend = std::clamp(blend + (active ? change : -change),0.f,1.f);
        // Pools have a solid structural deck. Submerge the visible body only.
        float target = pool ? std::max(0.f, 1.26f + feet - basin->surface) : 0.f;
        sink += std::clamp(target-sink, -dt*6.f, dt*6.f);
        if (!active) { vx = vz = speed = 0; return; }
        float effort = std::sqrt(x*x+z*z);
        float pace = (sprint ? 2.55f : 1.5f) / std::max(1.f, effort);
        float response = 1.f-std::exp(-(effort > 0.02f ? 5.f : 3.8f)*dt);
        vx += (x*pace-vx)*response;
        vz += (z*pace-vz)*response;
        speed = std::sqrt(vx*vx+vz*vz);
    }
    float floatHeight(float depth) const { return -std::min(1.26f,depth-0.035f); }
};
}
