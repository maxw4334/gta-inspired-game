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
    // Optional horizontal position enables pre-contact braking at a pool lip.
    float climb = 0; // 0..1 pull-up progress, held until the feet clear the rim
    float nx = 0, nz = 0;
    bool wading = false;
    void update(float dt, float feet, float depth, const Pool* basin, bool underground,
                float x, float z, bool sprint, float px = NAN, float pz = NAN) {
        const bool offshore = active && !pool && !wading;
        pool = basin != nullptr;
        // Require both submerged terrain and submerged feet. Bridges stay dry.
        const float water = std::min(depth, -feet);
        const float threshold = offshore ? 0.70f : 0.94f;
        active = pool || (!underground && water >= (wading ? 0.29f : 0.40f));
        wading = active && !pool && water < threshold;
        const float effort = std::hypot(x,z);
        const float scale = 1.f/std::max(1.f,effort);
        x *= scale;
        z *= scale;
        float pace = sprint ? 2.55f : 1.5f;
        float responseRate = effort > 0.02f ? 4.f : 3.2f;
        if (wading) {
            const float drag = std::clamp((water-0.29f)/0.65f,0.f,1.f);
            pace = (sprint ? 2.4f : 1.55f)*(1.f-0.46f*drag);
            responseRate = 7.f;
        }
        if (!pool) climb = 0;
        if (pool && std::isfinite(px) && std::isfinite(pz)) {
            const float dx = basin->halfX-std::abs(px-basin->x);
            const float dz = basin->halfZ-std::abs(pz-basin->z);
            const float sx = px < basin->x ? -1.f : 1.f;
            const float sz = pz < basin->z ? -1.f : 1.f;
            // Only an intentional outward push starts a pull-up. Glide alone
            // must not carry the swimmer ashore. Keep tangential motion free.
            if (climb == 0) {
                nx = nz = 0;
                if (dx < 0.32f && x*sx > 0.38f) nx = sx;
                if (dz < 0.32f && z*sz > 0.38f && (!nx || dz < dx)) {
                    nx = 0;
                    nz = sz;
                }
            }
            if (nx || nz) {
                const float push = nx*x+nz*z;
                if (push < -0.15f || (climb < 0.35f && push < 0.18f))
                    climb = std::max(0.f,climb-dt*3.f);
                else climb = std::min(1.f,climb+dt/1.15f);
            }
            if (climb > 0 && nx*x+nz*z >= -0.15f) {
                const float advance = std::clamp((climb-0.74f)*4.f,0.f,1.f);
                x = nx*advance;
                z = nz*advance;
                pace = 1.25f;
                responseRate = 16.f;
            }
            if (climb < 0.75f) {
                if (dx < 0.32f && x*sx > 0) x = 0;
                if (dz < 0.32f && z*sz > 0) z = 0;
                if (dx < 0.32f && vx*sx > 0) vx = 0;
                if (dz < 0.32f && vz*sz > 0) vz = 0;
            }
        }
        const float lift = climb*climb*(3.f-2.f*climb);
        const float stroke = active && !wading ? 1.f-lift : 0.f;
        blend += std::clamp(stroke-blend,-dt*3.5f,dt*3.5f);
        const float target = pool ? std::max(0.f,1.26f+feet-basin->surface)*(1.f-lift) : 0.f;
        sink += std::clamp(target-sink,-dt*6.f,dt*4.f);
        if (!active) { vx = vz = speed = 0; return; }
        const float response = 1.f-std::exp(-responseRate*dt);
        vx += (x*pace-vx)*response;
        vz += (z*pace-vz)*response;
        speed = std::sqrt(vx*vx+vz*vz);
    }
    float floatHeight(float depth) const { return -std::min(1.26f,depth-0.035f); }
};
}

