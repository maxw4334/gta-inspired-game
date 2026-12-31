// The planes on paper: take off, climb, cruise, turn, roll, stall, glide and land. g++ -std=c++20 -Isrc -I<glm> tests/flight.cpp
#include "game/flight.h"
#include <cstdio>
using namespace flight;
struct Sim { const Model& m; State s; vec3 p{0}, v{0}, w{0}; quat q{1, 0, 0, 0}; float hardest = 0;
    bool step(Stick in, float dt = 1.f / 60.f) { const bool ground = p.y <= 0.f; Out o = fly(m, s, in, q, v, ground, p.y, p.y / 12.f, vec3(0), dt);
        w += (o.spin - w) * glm::clamp(o.bite * dt, vec3(0), vec3(1)); v += (o.acc + vec3(0, -G, 0)) * dt;
        if (ground && v.y < 0) { hardest = std::max(hardest, -v.y); v.y = 0; const vec3 r = q * vec3(-1, 0, 0); v -= r * glm::dot(v, r) * 0.5f; if (o.bite.x == 0) w *= 0.8f; }
        p += v * dt; if (p.y < 0) p.y = 0; q = glm::normalize(q * quat(1.f, w.x * dt * .5f, w.y * dt * .5f, w.z * dt * .5f)); return ground; }
    float pitch() const { return std::asin(clampf((q * vec3(0, 0, 1)).y, -1.f, 1.f)); } };
int main() { int bad = 0; auto need = [&](bool ok, const char* what, int k) { if (!ok) { printf("FAIL kind %d: %s\n", k, what); bad++; } };
    for (int k = 0; k < 4; k++) { Sim a{model(k)}; float t = 0, run = 0; const float d = 1 / 60.f;
        for (; t < 40 && a.p.y < 2.f; t += d) { a.step({a.s.air > a.m.vr ? .6f : 0, 0, 0, 1, 0}); run = a.p.z; } const float off = a.s.air; need(t < 20 && run < 420, "takes off", k);
        for (float u = 0; u < 60 && a.p.y < 150; u += d) a.step({clampf((0.20f - a.pitch()) * 3.f, -1.f, 1.f), 0, 0, 1, 0}); need(a.p.y >= 150, "climbs to 150 m", k);
        const float y0 = a.p.y; for (float u = 0; u < 25; u += d) a.step({0, 0, 0, .62f, 0}); const float cruise = a.s.air; need(std::fabs(a.v.y) < 2.5f, "levels out by itself", k); need(a.p.y > y0 - 10, "holds its height hands off", k);
        const float h0 = std::atan2(a.v.x, a.v.z); float bent = 0, last = h0, lo = a.p.y, hi = lo, most = 0; for (float u = 0; u < 12; u += d) { const float lean = bank(a.q); a.step({0, clampf((0.9f - lean) * 2.f, -1.f, 1.f), 0, .8f, 0}); const float h = std::atan2(a.v.x, a.v.z); bent += wrapAngle(h - last); last = h; lo = std::min(lo, a.p.y); hi = std::max(hi, a.p.y); most = std::max(most, std::fabs(a.s.slip)); }
        need(bent < -0.9f, "turns right when it leans right", k); need(hi - lo < 90, "keeps near its height in a turn", k); need(most < 0.16f, "does not skid in a turn", k);
        for (float u = 0; u < 14; u += d) a.step({0, 0, 0, .7f, 0}); need(std::fabs(bank(a.q)) < 0.12f, "wings come back to level", k);
        float turned = 0, before = bank(a.q), y1 = a.p.y; for (float u = 0; u < 8 && std::fabs(turned) < 6.28f; u += d) { a.step({0, 1, 0, 1, 0}); const float b = bank(a.q); turned += wrapAngle(b - before); before = b; } need(turned > 6.2f, "rolls all the way round", k); const float sank = y1 - a.p.y;
        for (float u = 0; u < 12; u += d) a.step({0, 0, 0, .8f, 0}); a.p.y = 500; // stall: no power, stick right back
        float worst = 0, slow = 1e9f; bool let = false; for (float u = 0, fell = 0; u < 90 && fell < 10; u += d) { if (let) fell += d; a.step({let ? 1.f : clampf((0.5f - a.v.y) * .5f, 0.f, 1.f), 0, 0, 0, 0}); let |= a.s.stall > 0.3f; slow = std::min(slow, a.s.air); worst = std::min(worst, a.v.y); } need(let, "stalls at last", k); need(worst > -40, "falls gently", k); need(std::fabs(bank(a.q)) < 1.2f, "does not spin", k);
        const float y2 = a.p.y; for (float u = 0; u < 14; u += d) a.step({0, 0, 0, 1, 0}); need(a.v.y > -4, "flies again once let go", k); const float lost = y2 - a.p.y;
        a.p = vec3(0, 45, 0); a.hardest = 0; bool down = false; for (float u = 0; u < 90 && !(down && a.s.air < 3); u += d) { // land: hold a slope, then flare
            const float want = a.p.y > a.m.vr * .3f ? -3.0f : -0.7f, pull = clampf((want - a.v.y) * 0.16f, -.5f, .8f); const float fast = a.m.vr * 1.12f; down |= a.step(down ? Stick{0, 0, 0, 0, 1} : Stick{pull, clampf(-bank(a.q) * 2, -1.f, 1.f), 0, clampf((fast - a.s.air) * .15f + (a.p.y > 5 ? .35f : .1f), 0.f, 1.f), a.s.air > fast + 4 ? 1.f : 0.f}); if (down) a.v *= 1.f - 0.10f * d; }
        need(down && a.hardest < 2.6f, "lands softly", k); need(std::isfinite(a.p.x + a.v.x + a.q.w), "stays a number", k);
        printf("%d: off after %.0f m, %.1f s at %.0f m/s | cruise %.0f | turn %.0f deg in 12 s, %.0f m up and down, slip %.2f | roll sank %.0f | slowest %.0f, fell %.0f m/s, lost %.0f | touched down at %.1f m/s\n", k, run, t, off, cruise, -bent * 57.3f, hi - lo, most, sank, slow, -worst, lost, a.hardest); }
    puts(bad ? "Flight tests FAILED" : "Flight tests passed"); return bad != 0; }
