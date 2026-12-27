#pragma once
// Staying on one's feet. The body is an upside-down pendulum over whichever foot is carrying it: left alone it tips over
// faster and faster, so somebody knocked off balance has to keep putting a foot under where they are heading. Strong legs
// get the foot there and it is over in a step or two; weak ones fall a little short each time, which is what staggering is.
#include <algorithm>
#include <cmath>
#include <glm/glm.hpp>

struct Balance {
    static constexpr float W = 3.13f;    // sqrt(gravity / height of the hips), 1/s
    static constexpr float STEP = 0.29f; // quick little steps, s
    enum Result { Steady, Reeling, Lost };
    glm::vec2 c{0}, v{0};                // hips relative to the foot, and their speed
    float legs = 1;                      // strength left in them, 0..1
    float t = 0;                         // until the next foot lands
    int steps = 0;
    bool on = false;

    glm::vec2 heading() const { return c + v / W; } // where a foot has to go for them to stop
    void shove(glm::vec2 dv) {
        if (!on) { on = true; c = v = glm::vec2(0); steps = 0; t = 0.15f; }
        v += dv;
        if (float l = glm::length(v); l > 2.4f) v *= 2.4f / l;
    }
    void stop() { on = false; c = v = glm::vec2(0); }
    // jitter: -1..1, how far to the side the next foot strays. tire: strength each step costs.
    Result update(float dt, float jitter, float tire, glm::vec2& moved) {
        moved = glm::vec2(0);
        while (on && dt > 0) {
            float h = std::min(dt, t), ch = std::cosh(W * h), sh = std::sinh(W * h);
            glm::vec2 c1 = c * ch + v * (sh / W);
            v = v * ch + c * (W * sh);
            moved += c1 - c; c = c1; t -= h; dt -= h;
            if (t > 1e-5f) continue;
            t = STEP; steps++;
            glm::vec2 to = heading(); float l = glm::length(to);
            if (l < 0.07f && glm::length(v) < 0.2f) { stop(); return Steady; }
            float good = steps > 7 && legs > 0.3f ? 0.95f : 0.50f + 0.43f * legs, reach = 0.32f + 0.45f * legs;
            glm::vec2 foot = to * good; if (float f = l * good; f > reach) foot *= reach / f;
            legs = std::max(0.f, legs - tire);
            if (l - glm::length(foot) > 0.40f || legs <= 0.02f) return Lost;
            c -= foot + glm::vec2(-to.y, to.x) * (jitter * 0.16f * (1.3f - legs));
        }
        return on ? Reeling : Steady;
    }
};
