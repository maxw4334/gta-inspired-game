// The city's own light after dark, worked out once when the map is built: every street lamp, neon sign and lit shop front
// adds a pool to one picture of the ground seen from above. The shaders look it up, so pavements, walls, cars and people
// are lit by what stands near them, for the price of one texture read whatever the number of lamps.
#include "world/nightlight.h"
#include "world/prefabs.h"
#include <unordered_map>

namespace {
constexpr int N = NIGHT_N;
constexpr float STEP = 2 * WORLD_HALF / N;

struct Canvas {
    std::vector<vec3> light = std::vector<vec3>((size_t)N * N, vec3(0));
    // f(metres from the light, unit direction) gives the brightness there
    template <class F> void splat(vec2 at, float reach, vec3 col, F f) {
        vec2 p = (at + WORLD_HALF) / STEP - 0.5f; float r = reach / STEP;
        int x0 = std::max(0, (int)std::ceil(p.x - r)), x1 = std::min(N - 1, (int)(p.x + r)), y0 = std::max(0, (int)std::ceil(p.y - r)), y1 = std::min(N - 1, (int)(p.y + r));
        for (int y = y0; y <= y1; y++)
            for (int x = x0; x <= x1; x++) {
                vec2 d = (vec2(x, y) - p) * STEP; float l = glm::length(d);
                if (l < reach) light[(size_t)y * N + x] += col * (f(l, d / std::max(l, 0.01f)) * smoothstepf(1.f, 0.7f, l / reach));
            }
    }
};

float hash12(vec2 p) { // as in common.glsl, to know which shops the shader leaves dark
    vec3 q = glm::fract(vec3(p.x, p.y, p.x) * 0.1031f);
    q += glm::dot(q, vec3(q.y, q.z, q.x) + 33.33f);
    return glm::fract((q.x + q.y) * q.z);
}
struct Glow { vec3 sum{0}, normal{0}; vec3 at{0}; float weight = 0; };
struct Glows { // small bright faces gathered in 3 m boxes
    std::unordered_map<uint64_t, Glow> glows;
    void gather(const MeshBuilder* m) {
                for (size_t i = 0; i + 2 < m->idx.size(); i += 3) {
                    const Vertex &a = m->verts[m->idx[i]], &b = m->verts[m->idx[i + 1]], &d = m->verts[m->idx[i + 2]];
                    bool neon = a.params[0] == MAT_NEON, bulb = a.params[0] == MAT_EMISSIVE && (a.params[1] == 1 || a.params[1] == 2);
                    if (!neon && !bulb) continue;
                    vec3 A(a.pos[0], a.pos[1], a.pos[2]), B(b.pos[0], b.pos[1], b.pos[2]), D(d.pos[0], d.pos[1], d.pos[2]);
                    vec3 cr = glm::cross(B - A, D - A), mid = (A + B + D) / 3.f; float area = glm::length(cr) * 0.5f;
                    if (area < 1e-5f) continue;
                    vec3 n = cr / (area * 2.f); vec3 col = vec3(a.color[0], a.color[1], a.color[2]) / 255.f;
                    int face = std::fabs(n.x) > std::fabs(n.z) ? (n.x > 0 ? 0 : 1) : (n.z > 0 ? 2 : 3); if (std::fabs(n.y) > 0.7f) face = n.y > 0 ? 4 : 5;
                    if (face == 4) continue; // shining at the sky
                    uint64_t key = ((uint64_t)(int)((mid.x + 3000) / 3) << 40) | ((uint64_t)(int)((mid.z + 3000) / 3) << 20) | ((uint64_t)(int)((mid.y + 60) / 3) << 4) | face;
                    Glow& g = glows[key]; g.sum += col * area; g.at += mid * area; g.normal += n * area; g.weight += area;
                }
    }
    void shed(Canvas& c, const WorldData& w) const {
        auto height = [&](float x, float z) { return w.heightAt(x, z); };
    for (const auto& [k, g] : glows) {
        vec3 at = g.at / g.weight; float up = at.y - std::max(height(at.x, at.z), WATER_LEVEL);
        if (up > 16.f || up < -1.f || w.tunnel.covered(at)) continue; // the lamps under the bay light nothing up here
        vec2 n(g.normal.x, g.normal.z); float nl = glm::length(n); if (nl > 1e-4f) n /= nl;
        bool down = std::fabs(g.normal.y) > nl;
        float h2 = up * up + 3.f;
        vec3 col = glm::min(g.sum, vec3(6.f)) * 1.9f;
        if (float s = w.tunnel.along({at.x, at.z}); s >= 0 && at.y < 2.f) col = vec3(1.f, 0.86f, 0.66f) * std::max(col.x, std::max(col.y, col.z)) * 0.6f; // red and green lane signals don't dye the portal
        c.splat(vec2(at.x, at.z), 18.f, col, [=](float d, vec2 dir) { return (down ? 1.f : 0.12f + 0.88f * std::max(0.f, glm::dot(dir, n))) / (d * d + h2); });
    }
    }
};
void shopWindows(Canvas& c, const MeshBuilder& main) {
            // shop windows: the shader paints them along the foot of every facade, one to 6 m, some of them shut
            for (size_t i = 0; i + 2 < main.idx.size(); i += 6) {
                const Vertex* v[3]; for (int k = 0; k < 3; k++) v[k] = &main.verts[main.idx[i + k]];
                if (v[0]->params[0] != MAT_FACADE || v[0]->params[2] == 3) continue;
                const Vertex *lo = v[0], *hi = v[1]; // the bottom edge
                if (std::fabs(lo->uv[1]) > 0.5f || std::fabs(hi->uv[1]) > 0.5f) continue;
                if (lo->uv[0] > hi->uv[0]) std::swap(lo, hi);
                vec3 p0(lo->pos[0], lo->pos[1], lo->pos[2]), p1(hi->pos[0], hi->pos[1], hi->pos[2]); float len = hi->uv[0] - lo->uv[0];
                if (len < 3.f || std::fabs(lo->uv[0]) > 0.01f) continue;
                vec2 n(lo->normal[0] / 127.f, lo->normal[2] / 127.f); if (glm::length(n) < 0.5f) continue;
                for (int bay = 0; bay * 6.f + 3.f < len; bay++) {
                    if (hash12({(float)bay, (float)v[0]->params[3]}) < 0.3f) continue;
                    vec3 at = glm::mix(p0, p1, (bay * 6.f + 3.f) / len);
                    c.splat(vec2(at.x, at.z), 13.f, vec3(1.f, 0.88f, 0.70f) * 0.48f, [n](float d, vec2 dir) { return (0.15f + 0.85f * std::max(0.f, glm::dot(dir, n))) * 9.f / (d * d + 9.f + d * 1.5f) * (d < 1.f ? 1.f : saturate(glm::dot(dir, n) * 4.f + 0.3f)); });
                }
            }
}
}

std::vector<uint32_t> bakeNightLight(const WorldData& w) {
    Canvas c;
    Glows all;
    auto height = [&](float x, float z) { return w.heightAt(x, z); };
    for (int cz = 0; cz < CHUNKS; cz++)
        for (int cx = 0; cx < CHUNKS; cx++) {
            const ChunkData& ch = w.chunks[cz][cx];
            for (auto& l : ch.lamps) {
                if (l.node >= 0) { // the lamp on a set of traffic lights, reaching out over the junction
                    vec2 at = vec2(l.pos.x, l.pos.z) + glm::normalize(l.arm + vec2(-l.arm.y, l.arm.x)) * 4.f;
                    c.splat(at, 26.f, lampColour(l.pos) * 0.8f, [](float d, vec2) { float q = d * d + 60.f; return 105.f / (q * q * 0.02f + q); });
                }
                if (l.sign >= 0) continue;
                vec2 at = vec2(l.pos.x, l.pos.z) + l.arm * 1.8f;
                c.splat(at, 26.f, lampColour(l.pos) * 1.0f, [](float d, vec2) { float q = d * d + 52.f; return 105.f / (q * q * 0.02f + q); });
            }
            for (const MeshBuilder* m : {&ch.main, &ch.detail, &ch.front, &ch.trim}) all.gather(m);
            shopWindows(c, ch.main);
        }
    all.shed(c, w);
    // Colours are stored as square roots of what they are; the fourth value is the height the light lies at.
    std::vector<float> base((size_t)N * N);
    for (int y = 0; y < N; y++) for (int x = 0; x < N; x++) base[(size_t)y * N + x] = std::max(height((x + 0.5f) * STEP - WORLD_HALF, (y + 0.5f) * STEP - WORLD_HALF), WATER_LEVEL);
    for (auto& e : w.edges) { // bridge decks carry their light up with them
        if (!e.bridge || e.tunnel) continue;
        vec2 a = w.nodes[e.a].pos, ab = w.nodes[e.b].pos - a; float ya = w.nodes[e.a].y, yb = w.nodes[e.b].y, l2 = std::max(glm::dot(ab, ab), 1e-3f), hw = e.width * 0.5f + 3.f;
        vec2 lo = (glm::min(a, a + ab) - hw + WORLD_HALF) / STEP, hi = (glm::max(a, a + ab) + hw + WORLD_HALF) / STEP;
        for (int y = std::max(0, (int)lo.y); y <= std::min(N - 1, (int)hi.y); y++)
            for (int x = std::max(0, (int)lo.x); x <= std::min(N - 1, (int)hi.x); x++) {
                vec2 p((x + 0.5f) * STEP - WORLD_HALF, (y + 0.5f) * STEP - WORLD_HALF); float t = glm::dot(p - a, ab) / l2;
                if (t < 0 || t > 1 || glm::length(p - a - ab * t) > hw) continue;
                base[(size_t)y * N + x] = std::max(base[(size_t)y * N + x], lerpf(ya, yb, t));
            }
    }
    std::vector<uint32_t> out((size_t)N * N);
    for (size_t i = 0; i < out.size(); i++) {
        c.light[i] /= 1.f + 0.75f * std::max(c.light[i].x, std::max(c.light[i].y, c.light[i].z)); // where several pools meet it stays night
        vec3 v = glm::sqrt(glm::min(c.light[i] / NIGHT_MAX, vec3(1.f))) * 255.f + 0.5f;
        uint32_t h = (uint32_t)clampf((base[i] + 12.f) * 2.f + 0.5f, 0.f, 255.f);
        out[i] = (uint32_t)v.x | ((uint32_t)v.y << 8) | ((uint32_t)v.z << 16) | (h << 24);
    }
    return out;
}

void lightPlaced(std::vector<uint32_t>& rgba, const WorldData& w) {
    Canvas c; Glows all; bool any = false;
    for (auto& o : w.placed) { const prefabs::Model* m = prefabs::model(o.model); if (!m || m->near_.empty()) continue; MeshBuilder at; at.append(m->near_, glm::translate(mat4(1.f), o.pos) * glm::mat4_cast(o.rot) * glm::scale(mat4(1.f), o.scale)); all.gather(&at); shopWindows(c, at); any = true;
        for (auto& k : m->spots) { const vec3 p = o.pos + o.rot * (vec3(k) * o.scale); c.splat({p.x, p.z}, 44.f, vec3(1.f, 0.90f, 0.74f) * k.w, [](float d, vec2) { const float q = d * d + 90.f; return 150.f / (q * q * 0.006f + q); }); } }
    if (!any) return; all.shed(c, w);
    for (size_t i = 0; i < rgba.size(); i++) { // on top of what is there: the stored value is rolled off, so back, add, and roll off again
        vec3 add = c.light[i]; if (add.x + add.y + add.z < 0.002f) continue; vec3 v = vec3(rgba[i] & 255, rgba[i] >> 8 & 255, rgba[i] >> 16 & 255) / 255.f; v = v * v * NIGHT_MAX; const float top = std::min(std::max(v.x, std::max(v.y, v.z)), 1.25f); v = v / (1.f - 0.75f * top) + add; v /= 1.f + 0.75f * std::max(v.x, std::max(v.y, v.z));
        v = glm::sqrt(glm::min(v / NIGHT_MAX, vec3(1.f))) * 255.f + 0.5f; rgba[i] = (rgba[i] & 0xff000000u) | (uint32_t)v.x | (uint32_t)v.y << 8 | (uint32_t)v.z << 16;
    }
}
