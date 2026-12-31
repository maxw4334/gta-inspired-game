#pragma once
#include "world/worldgen.h"
#include <algorithm>
#include <string>
#include <vector>

// The ground worked by hand, one stroke of the brush at a time. The generator puts the strokes on before it draws roads, so that
// those are laid on the new ground and level it round themselves; the World Builder uses the same function to show what is coming.
namespace terrain {
struct Kind { const char* id; const char* name; const char* say; };
inline constexpr Kind KINDS[] = {{"raise", "Raise", "Pushes the ground up. Strength: by how much"}, {"lower", "Lower", "Takes the ground down"}, {"flatten", "Flatten", "Everything the brush touches comes to the height where you began"},
    {"smooth", "Smooth", "Wears off steps and bumps"}, {"slope", "Slope", "An even incline from where you press to where you let go"}, {"land", "Fill water", "New land to build on, with a beach round it"}, {"water", "Shoreline: cut", "Lets the water in, with a gentle shore"}};
inline constexpr int COUNT = 7;
inline int kindOf(const std::string& id) { for (int i = 0; i < COUNT; i++) if (id == KINDS[i].id) return i; return -1; }
struct Stroke { std::string id, kind; std::vector<vec2> path; float radius = 24, value = 2; }; // value: metres up or down; for flatten the height itself, for slope the height it begins at
constexpr float LAND = 1.6f, MOST = 60.f, DEEP = -16.f;

inline float toPath(const Stroke& s, vec2 p, float* along = nullptr) {
    if (s.path.empty()) return 1e9f; float best = glm::length(p - s.path[0]), run = 0, at = 0; for (size_t i = 0; i + 1 < s.path.size(); i++) { const vec2 a = s.path[i], d = s.path[i + 1] - a; const float l = glm::length(d), t = saturate(glm::dot(p - a, d) / std::max(l * l, 1e-4f)), k = glm::length(a + d * t - p); if (k < best) { best = k; at = run + t * l; } run += l; }
    if (along) *along = run > 0.01f ? at / run : 0.f; return best;
}
// free(p): 0 where the ground must stay (under buildings), 1 where it may move, between them near by.
template <class Free> void apply(std::vector<float>& h, const Stroke& s, Free&& free) {
    const int k = kindOf(s.kind); if (k < 0 || s.path.empty() || (int)h.size() < HM_N * HM_N) return; vec2 a(1e9f), z(-1e9f); for (auto& p : s.path) { a = glm::min(a, p); z = glm::max(z, p); }
    const float R = s.radius, reach = k == 5 || k == 6 ? R * 1.6f + 8.f : R; auto cell = [](float v) { return std::clamp((int)std::floor((v - HM_ORIGIN) / HM_STEP), 1, HM_N - 2); }; const int i0 = cell(a.x - reach), i1 = cell(z.x + reach) + 1, j0 = cell(a.y - reach), j1 = cell(z.y + reach) + 1;
    auto at = [&](int i, int j) -> float& { return h[(size_t)j * HM_N + i]; }; auto place = [](int i, int j) { return vec2(HM_ORIGIN + i * HM_STEP, HM_ORIGIN + j * HM_STEP); };
    if (k == 3) { const int passes = std::clamp((int)std::lround(s.value * 4), 2, 24); std::vector<float> was; for (int n = 0; n < passes; n++) { was = h; for (int j = j0; j <= j1; j++) for (int i = i0; i <= i1; i++) { const vec2 p = place(i, j); const float w = 1.f - smoothstepf(R * 0.5f, R, toPath(s, p)); if (w <= 0) continue; auto o = [&](int x, int y) { return was[(size_t)y * HM_N + x]; }; const float mean = (o(i - 1, j) + o(i + 1, j) + o(i, j - 1) + o(i, j + 1)) * 0.17f + (o(i - 1, j - 1) + o(i + 1, j - 1) + o(i - 1, j + 1) + o(i + 1, j + 1)) * 0.08f; at(i, j) = lerpf(at(i, j), mean, w * free(p) * 0.8f); } } return; }
    float end = s.value; if (k == 4) { const vec2 e = s.path.back(); const int i = cell(e.x), j = cell(e.y); end = at(i, j); }
    for (int j = j0; j <= j1; j++) for (int i = i0; i <= i1; i++) {
        const vec2 p = place(i, j); float along = 0; const float d = toPath(s, p, &along); if (d >= reach) continue; const float f = free(p); if (f <= 0) continue; float& v = at(i, j); const float round = 1.f - smoothstepf(0.f, R, d), table = 1.f - smoothstepf(R * 0.6f, R, d); float to = v;
        switch (k) { case 0: to = v + s.value * round; break; case 1: to = v - s.value * round; break; case 2: to = lerpf(v, s.value, table); break; case 4: to = lerpf(v, lerpf(s.value, end, along), table); break;
            case 5: { const float shore = d < R * 0.8f ? LAND : LAND - (d - R * 0.8f) * 0.16f; to = std::max(v, shore); break; } // a beach of one in six
            case 6: { const float bed = d < R * 0.4f ? -1.2f - s.value : lerpf(-1.2f - s.value, 1.2f, (d - R * 0.4f) / std::max(reach - R * 0.4f, 1.f)); to = std::min(v, bed); break; } }
        v = std::clamp(lerpf(v, to, f), -38.f, MOST);
    }
}
inline float keepOff(vec2 p, vec2 mn, vec2 mx) { return smoothstepf(2.f, 14.f, glm::length(glm::max(glm::max(mn - p, p - mx), vec2(0)))); }
}
