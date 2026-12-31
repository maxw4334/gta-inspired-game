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
Boat boat(const Placed& o, const Slip& s, float minute) {
    Boat r; if (s.every <= 0) return r; const int span = (s.until - s.from + 1440) % 1440; const float t = std::fmod(minute - s.from + 2880.f, 1440.f); const int n = (int)(t / s.every); if (n * s.every >= span) return r; // the same calls as builder::arrivals()
    const float p = (t - n * s.every) / s.every, way = std::min(0.28f, 14.f / s.every); const uint32_t h = hash2i((int)std::lround(o.pos.x + s.at.x * 7), (int)std::lround(o.pos.z + s.at.z * 7), n); if (h % 5 == 0) return r; // now and then nobody comes
    r.which = h / 5 % 3; const float stay = 0.92f - way; if (p >= stay + way) return r; r.here = true; r.tied = p >= way && p < stay; const vec3 berth = o.pos + o.rot * (s.at * o.scale); const quat q = o.rot * glm::angleAxis(glm::radians(s.yaw), vec3(0, 1, 0)); const vec3 ahead = q * vec3(1, 0, 0), sea = o.rot * vec3(0, 0, -1); const float home = std::atan2(-ahead.z, ahead.x);
    // in on a curve that ends along the dock; out the same way ahead
    auto path = [&](float k, float side) { const float d = 110 * (1 - k) * (1 - k); return berth + sea * (float)(d * 0.8f * std::min(1.f, d / 26.f)) + ahead * (side * d); }; const bool in = p < way; const float k = in ? p / way : p >= stay ? 1 - (p - stay) / way : 1; r.pos = path(k, in ? -1.f : 1.f); r.yaw = home;
    if (!r.tied) { const vec3 d = path(std::min(1.f, k + 0.01f), in ? -1.f : 1.f) - path(std::max(0.f, k - 0.01f), in ? -1.f : 1.f); const vec3 f = in ? d : -d; if (glm::length(f) > 1e-3f) { const float go = std::atan2(-f.z, f.x); r.yaw += wrapAngle(go - r.yaw) * saturate((1 - k) * 9.f); } }
    r.pos.y += 0.05f * std::sin(minute * 2.1f + s.at.x); return r;
}
}
