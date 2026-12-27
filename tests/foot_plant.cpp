// Do planted feet stay put? A body walks straight, sets off, pulls up, turns on the spot and runs a curve; how far does each sole
// slide while its foot is flat on the ground? "bare" is the gait alone, "planted" with FootPlanter. Links src/game/human_anim.cpp.
#include "game/human.h"
#include <cassert>
#include <cstdio>
#include <algorithm>
#include <functional>
struct Go { float speed, yaw; };
struct Out { float slide = 0, bob = 0, jerk = 0; };
static Out run(bool plant, float secs, float from, std::function<Go(float)> at) {
    const Skeleton& sk = skeleton(false); HumanPose p; p.seed = 0.5f; FootPlanter feet; const float dt = 1.f / 60.f;
    vec3 pos(300, 0, -200); vec3 was[2]{}; float hi = 0, lo = 9; bool flat[2]{}; Out o; int n = 0;
    for (float t = 0; t < secs; t += dt) {
        Go g = at(t); vec3 v = vec3(std::sin(g.yaw), 0, std::cos(g.yaw)) * g.speed; pos += v * dt; p.time += dt;
        p.advance(dt, v, g.yaw); if (plant) feet.step(sk, p, pos, g.yaw, dt);
        BonePose b; solveHuman(sk, p, b); quat q = glm::angleAxis(g.yaw, vec3(0, 1, 0));
        if (t >= from) hi = std::max(hi, b.b[B_PELVIS].p.y), lo = std::min(lo, b.b[B_PELVIS].p.y);
        for (int i = 0; i < 2; i++) { // the ball of the foot, when the whole sole is on the ground
            const Xf& f = b.b[i ? B_FOOT_R : B_FOOT_L]; vec3 w = pos + q * (f.p + f.q * vec3(0, -sk.ankleH, 0.13f));
            bool on = std::fabs((f.q * vec3(0, 0, 1)).y) < 0.05f && f.p.y < sk.ankleH + 0.012f;
            float d = glm::length(vec2(w.x - was[i].x, w.z - was[i].z)); if (t > from && on && flat[i]) o.slide += d;
            if (n > 2) o.jerk = std::max(o.jerk, glm::length(w - was[i]) / dt);
            flat[i] = on; was[i] = w;
        }
        n++;
    }
    o.bob = hi - lo; return o;
}
int main() {
    struct Case { const char* name; float secs, from; std::function<Go(float)> at; float most; } cases[] = {
        {"walk 1.4 m/s", 6, 2, [](float) { return Go{1.4f, 0}; }, 0.03f}, {"walk 2.2 m/s", 6, 2, [](float) { return Go{2.2f, 0}; }, 0.03f},
        {"jog 4.5 m/s", 6, 2, [](float) { return Go{4.5f, 0}; }, 0.03f}, {"sprint 7.6 m/s", 6, 2, [](float) { return Go{7.6f, 0}; }, 0.03f},
        {"set off to a jog", 2, 0.5f, [](float t) { return Go{std::min(4.5f, std::max(0.f, t - 1) * 12.f), 0}; }, 0.10f},
        {"pull up from a jog", 3, 1.f, [](float t) { return Go{t < 1.f ? 4.5f : std::max(0.f, 4.5f - (t - 1.f) * 15.f), 0}; }, 0.10f},
        {"turn on the spot", 4, 0.5f, [](float t) { return Go{0, 2.6f * smoothstepf(1.f, 2.2f, t)}; }, 0.12f},
        {"walk a curve", 5, 1.f, [](float t) { return Go{1.6f, 1.2f * t}; }, 0.10f}, {"stand 20 s", 20, 1.f, [](float) { return Go{0, 0}; }, 0.03f}};
    bool ok = true;
    for (auto& c : cases) {
        Out a = run(false, c.secs, c.from, c.at), b = run(true, c.secs, c.from, c.at); ok &= b.slide < c.most;
        printf("%-20s slid: bare %5.1f cm, planted %5.1f cm | hips up and down %4.1f -> %4.1f cm | quickest foot %4.1f -> %4.1f m/s%s\n", c.name, a.slide * 100, b.slide * 100, a.bob * 100, b.bob * 100, a.jerk, b.jerk, b.slide < c.most ? "" : "  <-- too much");
    }
    assert(ok);
}
