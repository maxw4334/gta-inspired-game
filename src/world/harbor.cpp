#include "world/harbor.h"
#include "core/common.h"
namespace harbor {
bool berth(const std::string& m) { return m == "port.berth" || m == "port.berth.small"; }
static float ease(float t) { t = saturate(t); return t * t * t * (t * (t * 6 - 15) + 10); }
static double shift(const Placed& b) { return (hash2i((int)std::lround(b.pos.x), (int)std::lround(b.pos.z), 71) % 1000) * 0.001 * ROUND * 0.5; } // not all of them at once
Ship ship(const Placed& b, double clock) {
    const double t = clock + shift(b); const int n = (int)std::floor(t / ROUND); const float s = (float)(t - n * (double)ROUND); Ship r; r.which = n & 1; r.visit = n; float x = 0;
    if (s < MOORED) { r.moored = true; r.since = s; } else if (s < MOORED + SAIL) { const float k = (s - MOORED) / SAIL; x = AWAY * k * k * (2 - k); } // slow off the quay
    else { r.which = (n + 1) & 1; const float k = 1 - (s - MOORED - SAIL) / SAIL; x = -AWAY * k * k * (2 - k); }
    const float off = 46 * ease((std::fabs(x) - 4) / 190.f); r.pos = b.pos + b.rot * vec3(x, 0.10f * (float)std::sin(clock * 0.55 + b.pos.x), -off); return r;
}
Crane crane(const std::vector<Placed>& all, const Placed& c, double clock) {
    Crane r; float t = -1; int n = 0; for (auto& b : all) if (berth(b.model) && glm::length(b.pos - c.pos) < 62.f) { const Ship s = ship(b, clock); if (s.moored) { t = s.since; n = s.visit; } }
    if (t < 0) return r; const int spell = (int)(t / WORK); const float s = t - spell * WORK; const bool ashore = spell % 2 == 0; r.color = (int)(hash2i((int)c.pos.x, n * 8 + spell / 2, 5) % 6);
    // six stretches: out (or in) empty, down, up with it, across, down, up without it
    const float k[6] = {ease(s / 9), ease((s - 9) / 9), ease((s - 21) / 9), ease((s - 30) / 10), ease((s - 40) / 9), ease((s - 52) / 8)}; const float from = ashore ? SIDE : 0, to = ashore ? 0 : SIDE, start = ashore ? 0 : SIDE * 0.f; r.out = start + (from - start) * k[0] + (to - from) * k[3]; if (!ashore) r.out = to * k[3] * (1 - ease((s - 53) / 7));
    const float ship_ = 10.4f, quay = 22.6f; const float a = ashore ? ship_ : quay, z = ashore ? quay : ship_; r.low = a * k[1] - a * k[2] + z * k[4] - z * k[5]; r.loaded = s > 19 && s < 51; r.onQuay = ashore ? s >= 51 : s <= 19; return r;
}
}
