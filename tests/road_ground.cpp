// Does the ground ever come up through a road? Every piece of asphalt the generator lays is looked at from above, a step at a time, on
// the city as shipped and on the owner's maps, as they are and with the brush drawn right across their junctions.
// Run it from the repository's root. Needs the game's objects, like tests/builder.cpp.
#include "builder/layer.h"
#include "render/mesh.h"
#include "world/worldgen.h"
#include <cstdio>
#include <map>
#include <unordered_map>
static int look(const char* name, const MapEdits& e, bool tell, float most) {
    auto W = std::make_unique<WorldData>(); WorldData& w = *W; generateWorld(w, 1337, &e); int seen = 0, through = 0 ; float worst = 0; std::map<std::pair<int, int>, std::pair<int, float>> where;
    std::unordered_map<uint64_t, float> top; auto key = [](vec3 q) { return (uint64_t)(uint32_t)(int)std::floor(q.x * 2) << 32 | (uint32_t)(int)std::floor(q.z * 2); }; // where pieces lie on one another the upper one counts
    for (int pass = 0; pass < 2; pass++) for (auto& row : w.chunks) for (auto& c : row) { const auto& m = c.main; for (size_t i = 0; i + 2 < m.idx.size(); i += 3) { const Vertex* v[3] = {&m.verts[m.idx[i]], &m.verts[m.idx[i + 1]], &m.verts[m.idx[i + 2]]}; const int mat = v[0]->params[0]; if (mat != MAT_ROAD && !(mat == MAT_TERRAIN && v[0]->params[2] == 3)) continue; if (v[0]->normal[1] < 90 && v[0]->normal[1] > -90) continue;
        vec3 p[3]; for (int k = 0; k < 3; k++) p[k] = {v[k]->pos[0], v[k]->pos[1], v[k]->pos[2]}; if (w.tunnel.covered((p[0] + p[1] + p[2]) / 3.f) || (w.tunnel.along({p[0].x, p[0].z}) >= 0 && p[0].y < 2)) continue; const int n = std::clamp((int)std::ceil(std::max(glm::length(p[1] - p[0]), glm::length(p[2] - p[0])) / (pass ? 1.0f : 0.4f)), 1, 170);
        for (int a = 0; a <= n; a++) for (int b = 0; a + b <= n; b++) { const vec3 q = p[0] + (p[1] - p[0]) * ((float)a / n) + (p[2] - p[0]) * ((float)b / n); if (!pass) { auto [it, fresh] = top.try_emplace(key(q), q.y); if (!fresh && q.y > it->second && q.y < it->second + 1.5f) it->second = q.y; continue; } if (q.y < top[key(q)] - 0.06f) continue; const float up = w.heightAt(q.x, q.z) - q.y; seen++; if (up > worst) worst = up; if (up > 0.0f) { through++; auto& k = where[{(int)std::floor(q.x / 20), (int)std::floor(q.z / 20)}]; k.first++; k.second = std::max(k.second, up); } } } }
    if (const char* at = getenv("BK_NEAR")) { float x, z; sscanf(at, "%f,%f", &x, &z); for (auto& e : w.edges) { const vec2 a = w.nodes[e.a].pos, b = w.nodes[e.b].pos; if (glm::length((a + b) * 0.5f - vec2(x, z)) < 70) printf("  edge %.0f,%.0f y%.2f%s - %.0f,%.0f y%.2f%s w%.0f %s%s%s\n", a.x, a.y, w.nodes[e.a].y, w.nodes[e.a].bridge ? "*" : "", b.x, b.y, w.nodes[e.b].y, w.nodes[e.b].bridge ? "*" : "", e.width, e.bridge ? "deck " : "", e.drawn ? "drawn " : "", e.rural ? "rural" : ""); } for (int k = -2; k <= 2; k++) { for (int i = -5; i <= 5; i++) printf("%7.2f", w.heightAt(x + i * 4, z + k * 4)); puts(""); } }
    printf("%-24s %8d places looked at, ground through the road at %d, by at most %.2f m, in %zu spots\n", name, seen, through, worst, where.size()); std::vector<std::pair<float, std::pair<int, int>>> l; for (auto& [k, x] : where) l.push_back({x.second, k}); std::sort(l.rbegin(), l.rend()); if (tell) for (size_t i = 0; i < l.size() && i < 14; i++) printf("    %.2f m near %d, %d\n", l[i].first, l[i].second.first * 20 + 10, l[i].second.second * 20 + 10); return worst > most;
}
int main() {
    int bad = 0; const builder::Layer base = builder::shipped(); MapEdits e = builder::editsOf(base); bad += look("the city", {}, true, 0.08f); bad += look("the owner's map", e, true, 0.08f);
    // the brush over every drawn junction: raised, lowered, and made flat at the wrong height
    int n = 0; for (auto& r : e.roads) if (r.points.size() > 1) { const vec3 a = r.points.front(); static const char* K[3] = {"flatten", "lower", "raise"}; e.ground.push_back({"t" + std::to_string(n), K[n % 3], {{a.x - 20, a.z}, {a.x + 20, a.z + 10}}, 30, n % 3 ? 5.f : 6.f}); n++; }
    bad += look("with the brush over it", e, true, 0.25f); puts(bad ? "FAILED" : "road ground: ok"); return bad != 0;
}
