#include "game/car_damage.h"
#include "game/vehicle.h"
#include <algorithm>

namespace {
float hash3(int x, int y, int z) {
    uint32_t h = (uint32_t)x * 374761393u + (uint32_t)y * 668265263u + (uint32_t)z * 2147483647u;
    h = (h ^ (h >> 13)) * 1274126177u; h ^= h >> 16;
    return (h & 0xffffff) / 16777215.f;
}
float noise3(vec3 p) {
    vec3 f0 = glm::floor(p), f = p - f0; f = f * f * (3.f - 2.f * f);
    int x = (int)f0.x, y = (int)f0.y, z = (int)f0.z;
    float r = 0;
    for (int i = 0; i < 8; i++) r += hash3(x + (i & 1), y + (i >> 1 & 1), z + (i >> 2)) * ((i & 1) ? f.x : 1 - f.x) * ((i & 2) ? f.y : 1 - f.y) * ((i & 4) ? f.z : 1 - f.z);
    return r;
}
vec3 posOf(const Vertex& v) { return vec3(v.pos[0], v.pos[1], v.pos[2]); }
vec3 normalOf(const Vertex& v) { return glm::normalize(vec3(v.normal[0], v.normal[1], v.normal[2]) + vec3(1e-4f)); }
float toSegment(vec3 x, vec3 a, vec3 b, vec3& q) {
    vec3 ab = b - a; float l = glm::dot(ab, ab);
    q = a + ab * (l > 1e-6f ? clampf(glm::dot(x - a, ab) / l, 0.f, 1.f) : 0.f);
    return glm::length(x - q);
}

// How far a point of the untouched car moves in one hit. Smooth, so everything laid on the bodywork follows it.
struct Field {
    const Dent& d; const VehicleDef& def; bool inside;
    float reach(vec3 x, float& along) const { // 1 at the middle of the hit, 0 out of its range
        vec3 q; toSegment(x, d.a, d.b, q);
        vec3 rel = x - q; along = glm::dot(rel, d.dir);
        float lat = glm::length(rel - d.dir * along);
        if (lat >= d.radius) return 0;
        float w = 1.f - smoothstepf(d.radius * 0.30f, d.radius, lat);
        return along <= 0 ? w : w * std::exp(-along / (0.30f + d.depth * 1.5f)) * (1.f - smoothstepf(1.4f, 2.4f, along));
    }
    vec3 operator()(vec3 x) const {
        float along, w = reach(x, along);
        if (w <= 0.002f || d.depth <= 0) return vec3(0);
        vec3 s = x + vec3(d.seed * 17.f, d.seed * 5.f, d.seed * 11.f);
        float r1 = 1.f - std::fabs(noise3(s * 3.6f) * 2.f - 1.f), r2 = 1.f - std::fabs(noise3(s * 7.5f + 9.f) * 2.f - 1.f); // creases
        float fold = r1 * 0.65f + r2 * 0.35f - 0.5f;
        vec3 o = d.dir * (d.depth * w * (1.f + 0.55f * fold));
        // sheet metal buckles sideways too
        vec3 side(noise3(s * 4.3f + 31.f) - 0.5f, noise3(s * 4.3f + 57.f) - 0.5f, noise3(s * 4.3f + 83.f) - 0.5f);
        o += side * (std::min(d.depth, 0.3f) * w * 0.55f);
        if (std::fabs(d.dir.z) > 0.6f) { // end-on: the bonnet or boot lid folds up like a tent
            float past = d.dir.z < 0 ? x.z - def.cabinF : def.cabinR - x.z;
            float top = smoothstepf(0.10f, 0.45f, x.y - def.deckLow) * smoothstepf(0.02f, 0.30f, past);
            vec3 q; toSegment(x, d.a, d.b, q);
            float lat = std::fabs(x.x - q.x), t = std::max(0.f, glm::dot(x - q, d.dir));
            float tent = smoothstepf(0.f, 0.45f, t) * (1.f - smoothstepf(0.5f, 1.25f, t)) * (1.f - smoothstepf(d.radius * 0.5f, d.radius * 1.3f, lat));
            o.y += d.depth * 0.42f * tent * top * (0.7f + 0.8f * r1);
        }
        return inside ? o * lerpf(0.12f, 1.f, cabinEdge(x)) : o;
    }
    float cabinEdge(vec3 x) const { // 0 deep inside the cabin, where people sit, 1 at the bodywork
        float side = smoothstepf(def.size.x * 0.5f - 0.36f, def.size.x * 0.5f - 0.14f, std::fabs(x.x));
        float end = smoothstepf(-0.25f, 0.05f, std::max(x.z - def.cabinF, def.cabinR - x.z));
        float roof = smoothstepf(def.size.y * 0.5f - 0.42f, def.size.y * 0.5f - 0.24f, x.y);
        return std::max(side, std::max(end, roof));
    }
};
float cap(const VehicleDef& def, vec3 x) { // the crumple zones give, the cage around the people hardly does
    return lerpf(0.17f, 0.62f, smoothstepf(0.f, 0.45f, std::max(x.z - def.cabinF, def.cabinR - x.z)));
}
constexpr uint8_t WORN = 77; // style of a vertex whose uv holds (scraped, crumpled)
const CarMeshes& source(const VehicleDef& d, int m) { return m < 3 || m == 5 ? *d.nearSource : *d.farSource; }
const MeshBuilder& builder(const VehicleDef& d, int m) { const CarMeshes& c = source(d, m); return m == 5 ? c.fine : m == 0 || m == 3 ? c.paint : m == 2 ? c.glass : c.trim; }
}

CarDamage::~CarDamage() { if (owner) for (auto* m : gpu) owner->destroyMesh(m); }

void CarDamage::breakPane(size_t i, vec3 at, bool whole, std::vector<DamageEvent>& out) {
    if (panes.empty()) panes.resize(def.nearSource->panes.size());
    Pane& p = panes[i];
    // a windscreen is two sheets with plastic between: it crazes and holds. The other windows fall to pieces.
    int to = whole || !def.nearSource->panes[i].windscreen ? 2 : 1;
    if (p.state >= to) return;
    p.state = (uint8_t)to; p.at = at; dirty = true;
    out.push_back({DamageEvent::Glass, def.nearSource->panes[i].center, (int)i, to == 1});
}

// What stands near a hit: lamps, windows, mirrors and so on.
void CarDamage::around(vec3 at, float depth, float radius, std::vector<DamageEvent>& out) {
    const CarMeshes& c = *def.nearSource;
    auto near_ = [&](vec3 p, float extra) { return 1.f - saturate((glm::length(p - at) - radius * 0.35f) / (radius * 0.75f + extra)); };
    for (int i = 0; i < 4; i++)
        if (!lamp[i] && depth * near_(c.lampAt[i], 0.f) > 0.045f) { lamp[i] = true; dirty = true; out.push_back({DamageEvent::Lamp, c.lampAt[i], i}); }
    for (size_t i = 0; i < c.panes.size(); i++) {
        float k = depth * near_(c.panes[i].center, 0.45f);
        if (k > 0.05f) breakPane(i, at, k > 0.24f, out);
    }
    for (int i = 0; i < (int)CarPart::COUNT; i++)
        if (!part[i] && def.partMesh[i] && depth * near_(def.partAt[i], 0.1f) > (i == (int)CarPart::Wing ? 0.13f : 0.075f)) { part[i] = true; dirty = true; out.push_back({DamageEvent::Part, def.partAt[i], i}); }
}

void CarDamage::hit(const vec3* pts, int n, vec3 dir, float speed, std::vector<DamageEvent>& out) {
    if (n < 1 || speed < 1.2f) return;
    vec3 lo(1e9f), hi(-1e9f), mid(0);
    for (int i = 0; i < n; i++) { lo = glm::min(lo, pts[i]); hi = glm::max(hi, pts[i]); mid += pts[i] / (float)n; }
    if (dir.y > 0.75f && mid.y < 0) return; // bottomed out on the road: nothing to see
    Dent d;
    d.dir = dir; d.a = d.b = (lo + hi) * 0.5f;
    if (hi.x - lo.x > hi.z - lo.z) { d.a.x = lo.x; d.b.x = hi.x; } else { d.a.z = lo.z; d.b.z = hi.z; }
    float wide = glm::length(d.b - d.a);
    d.depth = std::min(0.60f, (speed - 1.0f) * 0.038f * lerpf(1.35f, 0.9f, saturate(wide / 1.4f))); // a pole bites deeper than a wall
    d.radius = lerpf(0.34f, 0.92f, saturate(d.depth / 0.45f));
    // the collision shape is a plain box: pull the hit in a little so its ends sit on the rounded body
    vec3 half = def.size * 0.5f;
    if (std::fabs(dir.z) > 0.6f) { d.a.x = clampf(d.a.x, -half.x + 0.2f, half.x - 0.2f); d.b.x = clampf(d.b.x, -half.x + 0.2f, half.x - 0.2f); }
    d.a.y = d.b.y = std::max(d.a.y, def.deckLow + 0.05f);
    d.scrape = std::min(0.62f, 0.18f + d.depth * 0.8f);
    d.seed = noise3(mid * 7.f + (float)dents.size() * 3.1f);
    bodyWear = std::min(1.f, bodyWear + d.depth * 0.5f);
    if (dents.size() < 48 || d.depth > 0.15f) dents.push_back(d);
    vec3 at = (d.a + d.b) * 0.5f;
    for (int i = 0, k = wide > 0.8f ? 3 : 1; i < k; i++) around(k == 1 ? at : glm::mix(d.a, d.b, i * 0.5f), d.depth, d.radius, out);
    if (std::fabs(dir.z) > 0.6f && d.depth > 0.30f) // the whole shell flexes and the glass at that end gives
        for (size_t i = 0; i < def.nearSource->panes.size(); i++) {
            vec3 c = def.nearSource->panes[i].center;
            if ((def.nearSource->panes[i].windscreen && dir.z < 0) || (c.z < def.cabinR + 0.4f && std::fabs(c.x) < 0.1f && dir.z > 0)) breakPane(i, c + vec3(at.x * 0.7f, -0.12f, 0), d.depth > 0.55f, out);
        }
    if (dir.z < -0.5f && at.z > 0) {
        engineWear = std::max(engineWear, std::min(0.88f, engineWear + std::max(0.f, d.depth - 0.20f) * 1.35f)); // a crash alone leaves enough to crawl home on
        steerPull = clampf(steerPull - clampf(at.x, -0.6f, 0.6f) * d.depth * 0.12f, -0.035f, 0.035f);
    }
    for (int i = 0; i < 4; i++) { // wheels near the hit
        vec3 w((i & 1 ? -1 : 1) * def.track * 0.5f, def.deckLow, (i < 2 ? 1 : -1) * def.wheelbase * 0.5f), q;
        float k = d.depth * (1.f - saturate((toSegment(w, d.a, d.b, q) - 0.35f) / 0.7f));
        if (k > 0.05f) bent[i] = std::min(0.20f, bent[i] + k * 0.45f);
    }
}

void CarDamage::scrape(vec3 at, vec3 dir, float amount) {
    bodyWear = std::min(1.f, bodyWear + amount * 0.012f);
    if (dents.size() >= 48) return;
    if (!dents.empty()) { Dent& l = dents.back(); if (l.depth == 0 && glm::length(l.a - at) < 0.18f && (applied == dents.size() || l.scrape > 0.8f)) return; }
    Dent d; d.a = d.b = at; d.dir = dir; d.radius = 0.32f; d.scrape = amount; d.seed = hash3((int)(at.z * 40), (int)(at.y * 40), (int)dents.size());
    dents.push_back(d);
}

bool CarDamage::bullet(vec3 from, vec3 dir, std::vector<DamageEvent>& out) {
    const CarMeshes& c = *def.nearSource;
    float best = 1e9f; size_t pane = 0;
    for (size_t i = 0; i < c.panes.size(); i++) {
        if (!panes.empty() && panes[i].state == 2) continue;
        for (uint32_t t = c.panes[i].i0; t < c.panes[i].i1; t += 3) {
            vec3 a = posOf(c.glass.verts[c.glass.idx[t]]), e1 = posOf(c.glass.verts[c.glass.idx[t + 1]]) - a, e2 = posOf(c.glass.verts[c.glass.idx[t + 2]]) - a;
            vec3 p = glm::cross(dir, e2); float det = glm::dot(e1, p);
            if (std::fabs(det) < 1e-8f) continue;
            vec3 s = from - a; float u = glm::dot(s, p) / det; if (u < 0 || u > 1) continue;
            vec3 q = glm::cross(s, e1); float v = glm::dot(dir, q) / det; if (v < 0 || u + v > 1) continue;
            float k = glm::dot(e2, q) / det;
            if (k > 0 && k < best) { best = k; pane = i; }
        }
    }
    if (best > 1e8f) return false;
    breakPane(pane, from + dir * best, false, out);
    return true;
}

void CarDamage::smashWindow(int side, std::vector<DamageEvent>& out) {
    const auto& all = def.nearSource->panes; int best = -1; float near_ = 1.2f;
    for (size_t i = 0; i < all.size(); i++) {
        if (all[i].windscreen || all[i].center.x * (side ? -1.f : 1.f) < 0.2f) continue;
        if (float d = std::fabs(all[i].center.z - def.seat.z - 0.15f); d < near_) { near_ = d; best = (int)i; }
    }
    if (best >= 0) breakPane(best, all[best].center, true, out);
}

void CarDamage::blast(std::vector<DamageEvent>& out) {
    const CarMeshes& c = *def.nearSource;
    for (size_t i = 0; i < c.panes.size(); i++) breakPane(i, vec3(0), true, out);
    for (int i = 0; i < 4; i++) lamp[i] = true;
    for (int i = 0; i < (int)CarPart::COUNT; i++) if (!part[i] && def.partMesh[i]) { part[i] = true; out.push_back({DamageEvent::Part, def.partAt[i], i}); }
    vec3 h = def.size * 0.5f;
    auto push = [&](vec3 at, vec3 dir, float depth, float r) { Dent d; d.a = d.b = at; d.dir = dir; d.depth = depth; d.radius = r; d.scrape = 0.4f; d.seed = hash3((int)(at.x * 9), (int)(at.z * 9), 3); dents.push_back(d); };
    push(vec3(0, def.deckLow + 0.7f, h.z * 0.62f), vec3(0.1f, 0.98f, 0.1f), 0.26f, 0.8f);  // the bonnet blown up
    push(vec3(h.x, 0, 0.1f), vec3(1, 0, 0), 0.14f, 0.75f); push(vec3(-h.x, 0, -0.4f), vec3(-1, 0, 0), 0.14f, 0.7f); // doors out
    push(vec3(0.1f, h.y, 0), vec3(0, -1, 0), 0.15f, 0.9f);  // roof sagging
    push(vec3(h.x * 0.6f, -0.1f, h.z), vec3(-0.2f, 0, -1), 0.22f, 0.7f); push(vec3(-h.x * 0.5f, 0, -h.z), vec3(0, 0.2f, 0.98f), 0.2f, 0.8f);
    dirty = true;
}

// Press one dent into the vertices of a mesh.
void CarDamage::bend(int m, const Dent& d) {
    const auto& rest = builder(def, m).verts;
    auto& vs = verts[m];
    Field f{d, def, m == 1 || m >= 4};
    vec3 lo = glm::min(d.a, d.b) - vec3(d.radius + 0.05f), hi = glm::max(d.a, d.b) + vec3(d.radius + 0.05f);
    vec3 go = d.dir * 2.45f; lo = glm::min(lo, lo + go); hi = glm::max(hi, hi + go);
    if (std::fabs(d.dir.z) > 0.6f) hi.y += 1.f;
    for (size_t i = 0; i < vs.size(); i++) {
        vec3 x = posOf(rest[i]);
        if (x.x < lo.x || x.y < lo.y || x.z < lo.z || x.x > hi.x || x.y > hi.y || x.z > hi.z) continue;
        Vertex& v = vs[i];
        vec3 mv = f(x), now = posOf(v), moved = now - x;
        float len = glm::length(mv);
        if (len > 0.0015f) {
            float room = saturate(1.f - glm::length(moved) / cap(def, x));
            float over = glm::length(moved + mv * room) / cap(def, x);
            if (over > 1.f) room /= over;
            now += mv * room;
            // turn the normal with the metal: see where two neighbouring points along the surface go
            vec3 n = normalOf(v), t1 = glm::normalize(std::fabs(n.y) < 0.9f ? glm::cross(n, vec3(0, 1, 0)) : glm::cross(n, vec3(1, 0, 0))), t2 = glm::cross(n, t1);
            const float h = 0.03f;
            vec3 a = t1 * h + (f(x + t1 * h) - mv) * room, b = t2 * h + (f(x + t2 * h) - mv) * room, nn = glm::cross(a, b);
            if (glm::dot(nn, nn) > 1e-12f) {
                nn = glm::normalize(nn); if (glm::dot(nn, glm::cross(t1, t2)) < 0) nn = -nn;
                for (int k = 0; k < 3; k++) v.normal[k] = (int8_t)std::lround(clampf(nn[k], -1, 1) * 127.f);
            }
            for (int k = 0; k < 3; k++) v.pos[k] = now[k];
        }
        if (v.params[2] == WORN) {
            float along, w = f.reach(x, along);
            float lumps = noise3(x * 9.f + d.seed * 40.f);
            v.uv[0] = std::max(v.uv[0], saturate(d.scrape * w * (0.45f + 0.9f * lumps) * (1.f - 0.8f * smoothstepf(0.02f, 0.30f, along))));
            float crush = saturate(len * 3.2f);
            if (crush > v.uv[1]) { v.color[3] = (uint8_t)(v.color[3] * (1.f - 0.35f * (crush - v.uv[1]) * noise3(x * 7.f))); v.uv[1] = crush; }
        }
    }
}

void CarDamage::applyState(int m) {
    if (m == 5) return;
    const CarMeshes& c = source(def, m);
    auto& vs = verts[m];
    if (m == 1 || m == 4) // dead lamps: a dark hole with bits of reflector left
        for (uint32_t i = c.lamp0; i < c.lamp1 && i < vs.size(); i++) {
            Vertex& v = vs[i];
            if (v.params[0] != MAT_EMISSIVE) continue;
            const Vertex& r = builder(def, m).verts[i];
            int k = (r.pos[2] > 0 ? 0 : 2) + (r.pos[0] > 0 ? 0 : 1);
            if (!lamp[k]) continue;
            uint8_t g = (uint8_t)(18 + 40 * hash3((int)i, 1, 2));
            v.params[0] = MAT_DEFAULT; v.params[1] = 0; v.color[0] = v.color[1] = v.color[2] = g; v.uv[0] = v.uv[1] = 0;
        }
    for (auto& t : c.tags) // parts that came off shrink to nothing
        if (t.mesh == (m >= 3 ? m - 3 : m))
            for (uint32_t i = t.v0; i < t.v1 && i < vs.size(); i++) {
                float x = builder(def, m).verts[i].pos[0];
                int k = (int)t.part + (t.sided && x < 0 ? 1 : 0);
                if (part[k]) for (int j = 0; j < 3; j++) vs[i].pos[j] = def.partAt[k][j] * 0.6f;
            }
    if (m == 2)
        for (size_t p = 0; p < panes.size(); p++) {
            const auto& cp = c.panes[p];
            if (!panes[p].state) continue;
            // axes in the plane of the glass, for the pattern of the cracks
            vec3 n = normalOf(c.glass.verts[(cp.v0 + cp.v1) / 2]), ax = glm::normalize(glm::cross(vec3(0, 1, 0), n) + vec3(1e-4f, 0, 0)), ay = glm::cross(n, ax);
            for (uint32_t i = cp.v0; i < cp.v1; i++) {
                Vertex& v = vs[i];
                if (panes[p].state == 2) { for (int j = 0; j < 3; j++) v.pos[j] = cp.center[j]; continue; }
                vec3 rel = posOf(builder(def, m).verts[i]) - glm::clamp(panes[p].at, cp.lo, cp.hi);
                v.params[2] = 1; v.uv[0] = glm::dot(rel, ax); v.uv[1] = glm::dot(rel, ay);
            }
        }
}

void CarDamage::update(Renderer& r, int& budget) {
    if ((applied == dents.size() && !dirty) || budget <= 0) return;
    if (!owner) {
        owner = &r;
        for (int m = 0; m < MESHES; m++) {
            verts[m] = builder(def, m).verts;
            if (m != 2 && m != 5) for (auto& v : verts[m]) if (v.params[0] == MAT_PAINT || v.params[0] == MAT_DEFAULT) { v.params[2] = WORN; v.uv[0] = v.uv[1] = 0; }
        }
    }
    bool bentNow = applied < dents.size();
    for (; applied < dents.size() && budget > 0; applied++, budget--) for (int m = 0; m < MESHES; m++) bend(m, dents[applied]);
    GpuMesh* shared[MESHES] = {def.paintMesh, def.trimMesh, def.glassMesh, def.farPaint, def.farTrim, def.fineMesh};
    for (int m = 0; m < MESHES; m++) {
        if (!bentNow && !dirty && gpu[m]) continue;
        applyState(m);
        if (verts[m].empty() || !shared[m]) continue;
        if (!gpu[m]) gpu[m] = r.shareMesh(shared[m]);
        r.updateVertices(gpu[m], verts[m]);
    }
    dirty = false;
}
