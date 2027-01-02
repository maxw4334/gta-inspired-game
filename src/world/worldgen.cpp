#include "airport/layout.h"
#include "world/worldgen.h"
#include <nlohmann/json.hpp>
#include "builder/district.h"
#include "world/kit_weights.h"
#include "world/terrain_edit.h"
#include "world/edits.h"
#include "world/street_names.h"
#include "builder/streets.h"
#include "builder/coupling.h"
#include "builder/lot_access.h"
#include "world/water_shape.h"
#include <memory>
#include <functional>
#include "world/aircraft.h"
#include <functional>
#include <algorithm>
#include <map>
#include <array>
#include "stb_easy_font.h"

const char* districtName(District d) {
    switch (d) {
    case District::Downtown: return "Downtown Port Solace";
    case District::Midtown: return "Midtown";
    case District::Residential: return "Palmetto Heights";
    case District::Industrial: return "Harbor District";
    case District::Glades: return "Sawgrass Glades";
    case District::Beach: return "Neon Beach";
    case District::Keys: return "Coral Keys";
    case District::Islet: return "Palm Isle";
    case District::Brava: return "Isla Brava";
    case District::Meridian: return "Meridian Key";
    case District::Port: return "Gantry Point";
    case District::Rock: return "Beacon Rock";
    default: return "Open Water";
    }
}

void weaponShape(int w, MeshBuilder& m); // human_mesh.cpp

namespace {

// ------------------------------------------------------------------ shapes
float sdCapsule(vec2 p, vec2 a, vec2 b, float r) {
    vec2 pa = p - a, ba = b - a;
    float h = saturate(glm::dot(pa, ba) / glm::dot(ba, ba));
    return glm::length(pa - ba * h) - r;
}
float sdRoundBox(vec2 p, vec2 c, vec2 half, float round) {
    vec2 d = glm::abs(p - c) - half + vec2(round);
    return glm::length(glm::max(d, vec2(0))) + std::min(std::max(d.x, d.y), 0.f) - round;
}

enum Landmass { LM_NONE, LM_MAIN, LM_PEN, LM_BEACH, LM_ISLET, LM_K1, LM_K2, LM_K3, LM_BRAVA, LM_MERID, LM_ROCK };
const vec2 DT_CENTER(-60, -660);
const vec2 K1a(270, 1090), K1b(580, 1270), K2a(780, 1390), K2b(1090, 1550), K3a(1290, 1625), K3b(1660, 1790);

struct LandInfo { float sd; Landmass lm; };

LandInfo landSD(float x, float z) {
    vec2 p(x, z);
    float nBig = fbm2(x / 190.f, z / 190.f, 4, 11) * 45.f;
    float nSmall = fbm2(x / 70.f, z / 70.f, 3, 23) * 12.f;
    LandInfo best{1e9f, LM_NONE};
    auto consider = [&](float sd, Landmass lm) { if (sd < best.sd) best = {sd, lm}; };
    consider(sdRoundBox(p, vec2(-600, -730), vec2(1300, 1170), 160) + nBig, LM_MAIN);
    consider(sdCapsule(p, vec2(-30, 380), vec2(-30, 860), 200) + nSmall * 1.5f, LM_PEN);
    consider(sdCapsule(p, vec2(1200, -1760), vec2(1200, 200), 140) + nSmall, LM_BEACH);
    consider(sdCapsule(p, vec2(820, -600), vec2(880, -600), 58) + nSmall * 0.5f, LM_ISLET);
    consider(sdCapsule(p, K1a, K1b, 105) + nSmall, LM_K1);
    consider(sdCapsule(p, K2a, K2b, 95) + nSmall, LM_K2);
    consider(sdCapsule(p, K3a, K3b, 115) + nSmall, LM_K3);
    consider(sdRoundBox(p, vec2(-1000, 1180), vec2(430, 330), 170) + nBig * 0.5f + nSmall, LM_BRAVA);
    consider(sdRoundBox(p, vec2(1740, 740), vec2(168, 390), 110) + nSmall, LM_MERID);
    consider(sdCapsule(p, vec2(-262, 1570), vec2(-212, 1570), 66) + nSmall * 0.5f, LM_ROCK);
    // keep the map edge as open ocean
    float edge = std::max(std::fabs(x), std::fabs(z)) - 1960.f;
    if (edge > 0) best.sd = std::max(best.sd, edge * 4.f);
    return best;
}

District districtFor(float x, float z, Landmass lm) {
    switch (lm) {
    case LM_BEACH: return District::Beach;
    case LM_ISLET: return District::Islet;
    case LM_K1: case LM_K2: case LM_K3: return District::Keys;
    case LM_PEN: return District::Residential;
    case LM_BRAVA: return District::Brava;
    case LM_MERID: return z < 770 ? District::Meridian : District::Port;
    case LM_ROCK: return District::Rock;
    case LM_MAIN: {
        if (x < -850) return District::Glades;
        if (z < -1250 && x < -150) return District::Industrial;
        float d = glm::length(vec2(x, z) - DT_CENTER);
        if (d < 430) return District::Downtown;
        if (d < 820) return District::Midtown;
        return District::Residential;
    }
    default: return District::Ocean;
    }
}

float baseHeight(District d) {
    switch (d) {
    case District::Beach: return 1.8f;
    case District::Keys: return 1.4f;
    case District::Islet: return 1.8f;
    case District::Glades: return 0.7f;
    case District::Rock: return 3.2f;
    default: return 2.5f;
    }
}

constexpr float HILL_REACH = 60.f;
float hillAt(float r);
const vec2 HILL_C(-1200, 1180);

float rawHeight(float x, float z, District* outD = nullptr) {
    LandInfo li = landSD(x, z);
    District d = districtFor(x, z, li.lm);
    if (outD) *outD = li.sd < 0 ? d : District::Ocean;
    if (li.sd < 0) {
        float inside = -li.sd;
        float base = baseHeight(d);
        if (d == District::Glades) {
            float m = fbm2(x / 90.f, z / 90.f, 4, 77);
            base = 0.6f + m * 0.5f;
            if (m < -0.2f) base = -0.6f; // marsh ponds and channels
        }
        if (d == District::Brava) {
            float r = glm::length(vec2(x, z) - HILL_C);
            base += hillAt(r) * saturate(inside / HILL_REACH) + fbm2(x / 45.f, z / 45.f, 3, 41) * 3.f * smoothstepf(0.f, 12.f, hillAt(r));
        }
        float shore = d == District::Beach ? 70.f : 35.f;
        return lerpf(0.25f, base, smoothstepf(0.f, shore, inside));
    }
    float s = li.sd;
    // Shallow turquoise flats around the keys, a shallow bay, deep open ocean elsewhere.
    float dk = std::min({sdCapsule({x, z}, K1a, K1b, 0), sdCapsule({x, z}, K2a, K2b, 0), sdCapsule({x, z}, K3a, K3b, 0),
                         sdCapsule({x, z}, vec2(-30, 380), vec2(-30, 860), 0)});
    float target = -std::min(4.f + s * 0.05f, 38.f);
    if (x > 700 && x < 1070 && z < 300) target = std::max(target, -5.f - 2.f * fbm2(x / 120.f, z / 120.f, 2, 5));
    float keysFlat = 1.f - smoothstepf(250.f, 650.f, dk);
    target = lerpf(target, -2.2f + fbm2(x / 60.f, z / 60.f, 3, 9) * 1.2f, keysFlat);
    return lerpf(-0.25f, target, smoothstepf(0.f, 120.f, s));
}

// ------------------------------------------------------------------ helpers
struct Gen {
    WorldData& w;
    Rng rng;
    std::map<std::pair<int, int>, int> nodeLookup;
    struct Footprint { vec2 c, half; vec3 col; };
    std::vector<Footprint> footprints;
    struct Yard { vec2 pool, half, house, hh; int front; }; // a pool and the house it belongs to
    struct Square { vec2 a, b; float ya, yb; }; std::vector<Square> squares; // where a local street ends short of an avenue
    std::vector<Yard> yards;
    struct Entrance { builder::access::Cut cut; float y; vec3 col; }; std::vector<Entrance> entrances; // from the road onto a lot: lot_access.inl
    struct Slab { ChunkData* c; vec2 mn, mx; float y; }; std::vector<Slab> slabs; // the sidewalks of whole blocks
    bool byEntrance(vec2 p, float r) const { for (auto& e : entrances) if (e.cut.excludes(p, r)) return true; return false; }
    bool built(vec2 q, float pad) const { for (auto& f : footprints) if (std::fabs(q.x - f.c.x) < f.half.x + pad && std::fabs(q.y - f.c.y) < f.half.y + pad) return true; return false; }
    struct Block { vec2 mn, mx; float y; District d; bool used = false; bool crossed = false; };
    std::vector<Block> blocks;
    std::map<std::string, int> signIds;
    // Boulevards cut across the grid; blocks they cross are clipped (sidewalk polygon, no lots in the band).
    struct Corridor { vec2 a, b, n; float hw, roadHw; };
    std::vector<Corridor> corridors;
    float corridorDist(vec2 p, const Corridor& c) const { return glm::dot(p - c.a, c.n); }
    bool rectHitsCorridor(vec2 mn, vec2 mx, float pad) const {
        for (auto& c : corridors) {
            vec2 pts[4] = {mn, {mx.x, mn.y}, mx, {mn.x, mx.y}};
            float lo = 1e9f, hi = -1e9f;
            for (auto& q : pts) { float d = corridorDist(q, c); lo = std::min(lo, d); hi = std::max(hi, d); }
            // along-axis extent check
            vec2 dir = glm::normalize(c.b - c.a); float L = glm::length(c.b - c.a);
            float alo = 1e9f, ahi = -1e9f;
            for (auto& q : pts) { float t = glm::dot(q - c.a, dir); alo = std::min(alo, t); ahi = std::max(ahi, t); }
            if (ahi < -pad || alo > L + pad) continue;
            if (hi > -(c.hw + pad) && lo < c.hw + pad) return true;
        }
        return false;
    }

    const MapEdits* edits = nullptr; const vec2* lotKey = nullptr; bool drawn = false, scatter = false; // scatter: things strewn about go by the roads as they were, so that an edit does not shuffle them
    std::vector<RoadEdge> baseEdges; struct Ring { vec2 at; float r, y; bool deck; struct Arm { float a, width; }; std::vector<Arm> arms; }; std::vector<Ring> rings;
    std::map<int, builder::coupling::Plan> coupled; // junctions touched by a drawn road: how far each road stops short, the corners, the one surface in the middle
    std::vector<std::pair<float, bool>> areaY; // how high the grounds drawn by hand lie, once it has been settled
    const builder::coupling::End* seam(int node, const RoadEdge& e) const { if (coupled.empty()) return nullptr; auto it = coupled.find(node); if (it == coupled.end()) return nullptr; const int k = int(&e - w.edges.data()); for (auto& s : it->second.ends) if (s.arm.edge == k) return &s; return nullptr; }

    explicit Gen(WorldData& wd, uint32_t seed) : w(wd), rng(seed) {}

    float& H(int i, int j) { return w.height[j * HM_N + i]; }
    ChunkData& chunk(vec2 p) { return w.chunkAt(p.x, p.y); }

    int node(vec2 p, float y, bool bridge = false) {
        auto key = std::make_pair((int)std::lround(p.x * 2), (int)std::lround(p.y * 2));
        auto it = nodeLookup.find(key);
        if (it != nodeLookup.end()) return it->second;
        w.nodes.push_back({p, y, 0, 0, bridge});
        int id = (int)w.nodes.size() - 1;
        nodeLookup[key] = id;
        return id;
    }
    void edge(int a, int b, float width, RoadType t, bool bridge) {
        if (a == b) return;
        for (auto& e : w.edges) if ((e.a == a && e.b == b) || (e.a == b && e.b == a)) return;
        w.edges.push_back({a, b, width, t, bridge});
        w.nodes[a].degree++; w.nodes[b].degree++;
        w.nodes[a].size = std::max(w.nodes[a].size, width);
        w.nodes[b].size = std::max(w.nodes[b].size, width);
    }
    bool roadable(vec2 p, float margin = 25.f) {
        LandInfo li = landSD(p.x, p.y);
        return li.sd < -margin;
    }
};

// ------------------------------------------------------------------ palettes
const uint32_t PAL_DOWNTOWN[] = {0x5d7a8c, 0x4f8a8b, 0x8a7a5a, 0xd8d8d0, 0x3a4048, 0x9fb4c2, 0x6b7f99};
const uint32_t PAL_MIDTOWN[] = {0xe0d4bc, 0xf2efe6, 0xd99a7e, 0xc9ccd1, 0xb8c9b0, 0xe8c9a0, 0xa8b8c8};
const uint32_t PAL_PASTEL[] = {0xf4b6c2, 0xb8e0d2, 0xf6e3a1, 0xf7c59f, 0xa8d0e6, 0xf2efe6, 0xd5c6e0, 0x9fe0e0};
const uint32_t PAL_NEON[] = {0xff2a8a, 0x00e5ff, 0xb040ff, 0xff7a1a, 0x39ff88, 0xff3355};
const uint32_t PAL_INDUSTRIAL[] = {0x8a8f94, 0x5a6f8a, 0x9a5a3a, 0xb0a080, 0x6f7a6a};
template <size_t N> vec3 pick(Rng& r, const uint32_t (&pal)[N]) { return rgb(pal[r.next() % N]); }

// ------------------------------------------------------------------ props
// Plants stand on their own and are drawn as instances. Their looks come from where they are, not from r: r also lays out the
// rest of the block, so it is moved on by a fixed number of steps and the map stays as it was.
void addPlant(ChunkData& ch, PlantKind kind, vec3 base, float height, Rng& r, int steps) {
    for (int i = 0; i < steps; i++) r.next();
    Rng q(hash2i((int)std::lround(base.x * 7), (int)std::lround(base.z * 7), 417));
    vec3 tint = glm::mix(vec3(0.82f, 0.90f, 0.80f), vec3(1.18f, 1.08f, 0.92f), q.f()) * q.range(0.88f, 1.10f);
    ch.plants.push_back({base, height, q.range(0, 2 * PI), kind, (uint8_t)q.irange(0, PLANT_SHAPES - 1), tint});
}
void addPalm(ChunkData& ch, vec3 base, float height, Rng& r) { addPlant(ch, PlantKind::Palm, base, height, r, 28); }

void addStreetLamp(MeshBuilder& mb, vec3 base, vec3 toRoad) {
    vec3 pole = rgb(0x4a4f55);
    mb.addCylinder(base, 0.12f, 7.5f, 6, pole, MatParams(MAT_PAINT), 0.08f, false);
    vec3 armEnd = base + vec3(0, 7.4f, 0) + toRoad * 1.8f;
    mb.addTube(base + vec3(0, 7.3f, 0), armEnd, 0.06f, 0.06f, 4, pole, MatParams(MAT_PAINT));
    mb.addBox(armEnd + vec3(0, -0.05f, 0), vec3(0.35f, 0.1f, 0.35f), pole, MatParams(MAT_PAINT));
    mb.addBox(armEnd + vec3(0, -0.18f, 0), vec3(0.28f, 0.04f, 0.28f), rgb(0xffd9a0), MatParams(MAT_EMISSIVE, 2));
}

// ------------------------------------------------------------------ buildings
struct BuildCtx {
    Gen& g; ChunkData& c; float y; District d; Rng& r;
    vec2 imn{0}, imx{0}; // the built part of the block: walls near its edge face a street
    bool open = false;   // cut by the boulevard: any wall may
    int front = -1;      // side a hotel looks after itself
};

void addCollisionBox(ChunkData& c, vec3 center, vec3 half) { c.boxes.push_back({center, half}); }

struct Bay { // round whatever draws one bay
    ChunkData& c; uint32_t at[2]; Bay(ChunkData& ch) : c(ch), at{(uint32_t)ch.fence[0].verts.size(), (uint32_t)ch.fence[1].verts.size()} {}
    void done(vec3 a, vec3 b, float tall, FenceBay::Kind kind, float thick = 0.06f) {
        FenceBay f; f.a = a; f.b = b; f.height = tall; f.kind = kind; for (int k = 0; k < 2; k++) { f.from[k] = at[k]; f.to[k] = (uint32_t)c.fence[k].verts.size(); }
        const vec3 d = b - a; f.box = {(a + b) * 0.5f + vec3(0, tall * 0.5f, 0), {glm::length(vec2(d.x, d.z)) * 0.5f, tall * 0.5f, thick}, glm::angleAxis(std::atan2(-d.z, d.x), vec3(0, 1, 0))}; if (std::fabs(d.x) < 0.01f || std::fabs(d.z) < 0.01f) { f.box.rot = quat(1, 0, 0, 0); if (std::fabs(d.x) < 0.01f) std::swap(f.box.half.x, f.box.half.z); } f.box.fence = true;
        c.boxes.push_back(f.box); c.bays.push_back(f);
    }
};
// Chain link between two posts, strands of wire on top. The post at the far end belongs to the next bay, or to last.
void chainBay(ChunkData& ch, vec3 a, vec3 b, float h, vec3 zinc, bool last) {
    Bay bay(ch); const MatParams P(MAT_PAINT); const float len = std::max(glm::length(b - a), 0.1f), mesh = h * 0.88f, run = mesh / len; auto at = [&](float t, float y) { return glm::mix(a, b, t) + vec3(0, y, 0); };
    for (int e = 0; e < (last ? 2 : 1); e++) ch.fence[0].addTube(at((float)e, -0.1f), at((float)e, h), 0.035f, 0.035f, 5, zinc, P);
    ch.fence[0].addTube(at(0, mesh + 0.02f), at(1, mesh + 0.02f), 0.022f, 0.022f, 4, zinc, P); for (float y : {0.94f, 0.99f}) ch.fence[1].addTube(at(0, y * h), at(1, y * h), 0.008f, 0.008f, 3, zinc, P);
    const float step = 0.40f / len; for (float q = -run; q < 1.f; q += step) for (int s = 0; s < 2; s++) { float t0 = q, t1 = q + run, y0 = 0.05f, y1 = mesh; if (t0 < 0) { y0 += (y1 - y0) * (-t0 / run); t0 = 0; } if (t1 > 1) { y1 -= (mesh - 0.05f) * ((t1 - 1) / run); t1 = 1; } if (y1 <= y0 + 0.02f) continue; if (s) { t0 = 1 - t0; t1 = 1 - t1; } ch.fence[1].addTube(at(t0, y0), at(t1, y1), 0.007f, 0.007f, 3, zinc, P); }
    bay.done(a, b, h, FenceBay::Chain);
}
void chainRun(Gen* g, ChunkData* own, vec3 a, vec3 b, float h, vec3 zinc) { const int n = std::max(1, (int)std::lround(glm::length(b - a) / 3.f)); for (int i = 0; i < n; i++) { const vec3 p = glm::mix(a, b, i / (float)n), q = glm::mix(a, b, (i + 1) / (float)n); chainBay(own ? *own : g->chunk({(p.x + q.x) * 0.5f, (p.z + q.z) * 0.5f}), p, q, h, zinc, i == n - 1); } }
void hoarding(ChunkData& ch, vec3 a, vec3 b, float h, vec3 col) { // painted boards round a building site
    const int n = std::max(1, (int)std::lround(glm::length(b - a) / 2.6f)); const vec3 d = (b - a) / (float)n; const float yaw = std::atan2(-d.z, d.x), half = glm::length(d) * 0.5f;
    for (int i = 0; i < n; i++) { Bay bay(ch); const vec3 p = a + d * (float)i, m = p + d * 0.5f; ch.fence[0].addBox(m + vec3(0, h * 0.5f, 0), vec3(half - 0.01f, h * 0.5f, 0.04f), col * (i % 3 == 1 ? 0.93f : 1.f), MatParams(MAT_PAINT), yaw); ch.fence[0].addBox(p + vec3(0, h * 0.5f, 0), vec3(0.05f, h * 0.5f + 0.03f, 0.07f), col * 0.7f, MatParams(MAT_PAINT), yaw); bay.done(p, p + d, h, FenceBay::Hoarding, 0.08f); }
}

void rooftopClutter(BuildCtx& b, vec2 mn, vec2 mx, float roofY) {
    int n = b.r.irange(1, 4);
    for (int i = 0; i < n; i++) {
        vec2 s(b.r.range(1.2f, 3.f), b.r.range(1.2f, 3.f));
        vec2 p(b.r.range(mn.x + s.x + 1, std::max(mn.x + s.x + 1.1f, mx.x - s.x - 1)), b.r.range(mn.y + s.y + 1, std::max(mn.y + s.y + 1.1f, mx.y - s.y - 1)));
        float h = b.r.range(0.8f, 2.2f);
        b.c.detail.addBox(vec3(p.x, roofY + h * 0.5f, p.y), vec3(s.x * 0.5f, h * 0.5f, s.y * 0.5f), rgb(0xa0a4a8), MatParams(MAT_DEFAULT));
    }
}

// Box building with facade on the sides, optional tiers; returns roof height.
float facadeBox(BuildCtx& b, vec2 mn, vec2 mx, float y0, float height, vec3 col, uint8_t style, uint8_t seed, float vBase = 0, uint32_t roofCol = 0x9a9a98) {
    vec2 c = (mn + mx) * 0.5f, h = (mx - mn) * 0.5f;
    b.c.main.addBoxSides(vec3(c.x, y0 + height * 0.5f, c.y), vec3(h.x, height * 0.5f, h.y), col, MatParams(MAT_FACADE, 0, style, seed),
                         rgb(roofCol), MatParams(MAT_ROOF), 0, 0.75f, vBase);
    b.c.farMesh.addBoxSides(vec3(c.x, y0 + height * 0.5f, c.y), vec3(h.x, height * 0.5f, h.y), col, MatParams(MAT_FACADE, 0, style, seed),
                        rgb(roofCol), MatParams(MAT_ROOF), 0, 0.75f, vBase);
    addCollisionBox(b.c, vec3(c.x, y0 + height * 0.5f, c.y), vec3(h.x, height * 0.5f, h.y));
    b.g.footprints.push_back({c, h, col});
    return y0 + height;
}

#include "world/facades.inl"

void buildTower(BuildCtx& b, vec2 mn, vec2 mx, float height) {
    vec3 col = pick(b.r, PAL_DOWNTOWN);
    uint8_t style = b.r.chance(0.5f) ? 3 : (b.r.chance(0.5f) ? 1 : 0);
    uint8_t seed = (uint8_t)b.r.next();
    int tiers = height > 70 ? b.r.irange(1, 3) : 1;
    float y = b.y + 0.15f, v = 0;
    vec2 a = mn, c = mx;
    for (int t = 0; t < tiers; t++) {
        float th = t == tiers - 1 ? height - (y - b.y) : height * b.r.range(0.35f, 0.55f);
        if (th < 6) break;
        y = facadeBox(b, a, c, y, th, col, style, seed, v);
        if (t == 0) dressFront(b, a, c, th, col, style, seed, Front::Tower);
        v += th;
        vec2 shrink = (c - a) * b.r.range(0.1f, 0.2f);
        a += shrink; c -= shrink;
    }
    rooftopClutter(b, a, c, y);
    if (height > 120 && b.r.chance(0.6f)) {
        vec2 m = (a + c) * 0.5f;
        b.c.main.addCylinder(vec3(m.x, y, m.y), 0.6f, height * 0.12f, 6, rgb(0xc0c4c8), MatParams(MAT_PAINT), 0.15f);
        y += height * 0.12f;
        b.c.detail.addSphere(vec3(m.x, y + 0.2f, m.y), 0.35f, 6, rgb(0xff2020), MatParams(MAT_EMISSIVE, 2));
    } else if (height > 60) {
        vec2 m = (a + c) * 0.5f;
        b.c.detail.addSphere(vec3(m.x, y + 0.4f, m.y), 0.3f, 6, rgb(0xff2020), MatParams(MAT_EMISSIVE, 2));
    }
}

void buildMidrise(BuildCtx& b, vec2 mn, vec2 mx, float height, bool pastel) {
    vec3 col = pastel ? pick(b.r, PAL_PASTEL) : pick(b.r, PAL_MIDTOWN);
    uint8_t style = b.r.chance(0.5f) ? 0 : 2;
    uint8_t seed = (uint8_t)b.r.next();
    float top = facadeBox(b, mn, mx, b.y + 0.15f, height, col, style, seed);
    dressFront(b, mn, mx, height, col, style, seed, Front::Midrise);
    // parapet
    vec2 c = (mn + mx) * 0.5f, h = (mx - mn) * 0.5f;
    b.c.detail.addBox(vec3(c.x, top + 0.4f, mn.y + 0.15f), vec3(h.x, 0.4f, 0.15f), col * 0.9f, MatParams());
    b.c.detail.addBox(vec3(c.x, top + 0.4f, mx.y - 0.15f), vec3(h.x, 0.4f, 0.15f), col * 0.9f, MatParams());
    rooftopClutter(b, mn, mx, top);
}

void buildHotel(BuildCtx& b, vec2 mn, vec2 mx, float height, bool frontEast) {
    vec3 col = pick(b.r, PAL_PASTEL);
    vec3 neon = pick(b.r, PAL_NEON);
    uint8_t seed = (uint8_t)b.r.next();
    float top = facadeBox(b, mn, mx, b.y + 0.15f, height, col, 0, seed);
    b.front = frontEast ? 2 : 3;
    dressFront(b, mn, mx, height, col, 0, seed, Front::Hotel);
    dressHotel(b, mn, mx, height, col, neon, seed, b.front);
    vec2 c = (mn + mx) * 0.5f, h = (mx - mn) * 0.5f;
    float fx = frontEast ? mx.x : mn.x, dir = frontEast ? 1.f : -1.f;
    // Art-deco central fin with a vertical neon stripe
    float finH = height + b.r.range(3, 8);
    b.c.main.addBox(vec3(fx + dir * 0.6f, b.y + 0.15f + finH * 0.5f, c.y), vec3(0.6f, finH * 0.5f, 1.6f), col * 0.95f, MatParams());
    b.c.main.addBox(vec3(fx + dir * 1.25f, b.y + 4.f + (finH - 4.f) * 0.5f, c.y), vec3(0.06f, (finH - 5.f) * 0.5f, 0.25f), neon, MatParams(MAT_NEON, 0, 0, seed));
    // horizontal eyebrow ledges + neon band at the top
    for (float yy = b.y + 3.8f; yy < top - 2; yy += 3.4f * 2)
        b.c.detail.addBox(vec3(fx + dir * 0.45f, yy, c.y), vec3(0.45f, 0.08f, h.y), col * 1.05f, MatParams());
    b.c.main.addBox(vec3(fx + dir * 0.1f, top - 0.8f, c.y), vec3(0.08f, 0.12f, h.y * 0.9f), neon, MatParams(MAT_NEON, 0, 0, seed));
    // awning at street level
    b.c.detail.addBox(vec3(fx + dir * 1.5f, b.y + 3.3f, c.y), vec3(1.5f, 0.08f, h.y * 0.7f), neon * 0.6f + col * 0.4f, MatParams());
    rooftopClutter(b, mn, mx, top);
}

namespace glades_homes { bool reserved(vec2 p); }
bool onRoad(const Gen& g, vec2 p, float pad, const RoadEdge* self = nullptr);
constexpr float LAMP_FIRST = 5.f, LAMP_EVERY = 24.f; // metres, on alternate sides: the wet-road glints in mesh_body.glsl count on it
#include "world/neighborhood.inl"

void buildHouse(BuildCtx& b, vec2 mn, vec2 mx) {
    vec2 c = (mn + mx) * 0.5f, sz = mx - mn;
    // yard
    const bool plain = b.imx.x <= b.imn.x; // out on the keys, with no street to face
    const float gap[4] = {b.imx.y - mx.y, mn.y - b.imn.y, b.imx.x - mx.x, mn.x - b.imn.x};
    int front = 0; for (int i = 1; i < 4; i++) if (gap[i] < gap[front]) front = i; // as in dressHouse()
    const float ext = plain ? 0.f : clampf(gap[front], 0.f, 1.5f); const vec2 lo = mn - vec2(ext), hi = mx + vec2(ext);
    b.c.main.addQuad(vec3(lo.x, b.y + 0.17f, hi.y), vec3(hi.x, b.y + 0.17f, hi.y), vec3(hi.x, b.y + 0.17f, lo.y), vec3(lo.x, b.y + 0.17f, lo.y),
                     rgb(0x5d7a3a), MatParams(MAT_TERRAIN));
    b.c.lawns.push_back({lo, hi, b.y + 0.17f});
    // Two halves to a lot: the front yard with the path and the drive, and the back yard behind the house, where the pool and the
    // patio are. The house stands toward the street, so that there is a back yard to speak of.
    const bool alongX = front >= 2; const float deepLot = alongX ? sz.x : sz.y, toward = front % 2 == 0 ? 1.f : -1.f;
    vec2 hs(std::min(sz.x * 0.36f, 8.f), std::min(sz.y * 0.36f, 7.f));
    vec2 hc = c + vec2(b.r.range(-1, 1), b.r.range(-1, 1));
    { float& half = alongX ? hs.x : hs.y; float& at = alongX ? hc.x : hc.y; const float street = alongX ? (toward > 0 ? mx.x : mn.x) : (toward > 0 ? mx.y : mn.y);
      half = std::min(half, std::max(3.4f, deepLot * 0.27f)); const float setback = clampf(deepLot * 0.22f, 3.2f, 5.6f); at = street - toward * (setback + half); }
    Rng q(hash2i((int)std::lround(mn.x * 3), (int)std::lround(mn.y * 3), 3307));
    vec3 col = pick(b.r, PAL_PASTEL); col = q.chance(0.25f) ? glm::mix(col, rgb(0xb8b0a0), 0.35f) : pick(q, hood::WALLS);
    float floors = b.r.chance(0.35f) && q.chance(0.3f) ? 2.f : 1.f;
    float hgt = floors * 3.3f;
    float y0 = b.y + 0.17f;
    b.r.next();
    b.c.main.addBoxSides(vec3(hc.x, y0 + hgt * 0.5f, hc.y), vec3(hs.x, hgt * 0.5f, hs.y), col, MatParams(MAT_DEFAULT, 0, q.chance(0.45f) ? hood::SIDING : hood::STUCCO), col, MatParams(MAT_ROOF), 0, 0.8f);
    hood::walls(b, hc - hs, hc + hs, y0, hgt, plain ? 0 : front, q);
    if (!plain) hood::yard(b, mn, mx, hc - hs, hc + hs, y0, front, ext);
    b.c.farMesh.addBox(vec3(hc.x, y0 + hgt * 0.5f, hc.y), vec3(hs.x, hgt * 0.5f, hs.y), col, MatParams());
    if (b.imx.x > b.imn.x) dressHouse(b, hc - hs, hc + hs, mn, mx, y0, hgt, col);
    vec3 roofCol = b.r.chance(0.6f) && q.chance(0.35f) ? rgb(0x8c5846) : pick(q, hood::ROOFS);
    const float over = q.range(0.45f, 0.75f), rise = q.range(1.4f, 2.1f); const bool wide = hs.x > hs.y; // the ridge runs the long way
    b.c.main.addPrism(vec3(hc.x, y0 + hgt, hc.y), hs.x + over, hs.y + over, rise, wide ? hs.x * q.range(0.35f, 0.6f) : 0.15f, wide ? 0.15f : hs.y * q.range(0.35f, 0.6f), 0, roofCol, MatParams(MAT_ROOF));
    addCollisionBox(b.c, vec3(hc.x, y0 + hgt * 0.5f + 0.5f, hc.y), vec3(hs.x, hgt * 0.5f + 0.5f, hs.y));
    b.g.footprints.push_back({hc, hs, col});
    vec2 palm(1e9f);
    if (b.r.chance(0.7f)) {
        vec2 pp = vec2(b.r.chance(0.5f) ? mn.x + 2.f : mx.x - 2.f, b.r.chance(0.5f) ? mn.y + 2.f : mx.y - 2.f);
        if (std::fabs(pp.x - hc.x) < hs.x + 1.1f && std::fabs(pp.y - hc.y) < hs.y + 1.1f) { // the house stands there now: beside it, or in the far corner of the back yard
            if (alongX) pp.x = toward > 0 ? mn.x + 1.6f : mx.x - 1.6f; else pp.y = toward > 0 ? mn.y + 1.6f : mx.y - 1.6f; }
        palm = pp;
        addPalm(b.c, vec3(pp.x, y0, pp.y), b.r.range(6, 10), b.r);
        addCollisionBox(b.c, vec3(pp.x, y0 + 2, pp.y), vec3(0.3f, 2, 0.3f));
    }
    const bool wants = b.r.chance(0.3f); (void)wants;
    // ---- the back yard: from the back wall of the house to the end of the lot
    const Wall back = wallOf(hc - hs, hc + hs, y0, front ^ 1), end = wallOf(mn, mx, y0, front ^ 1); // both look away from the street
    const float depth = glm::dot(end.o0 - back.o0, back.n), width = end.len, from = glm::dot(back.o0 - end.o0, end.u); // the wall begins `from` along the lot
    auto place = [&](float u, float out) { const vec3 p = end.o0 + end.u * u - end.n * (depth - out); return vec2(p.x, p.z); };
    auto rect = [&](float u, float out, float hu, float ho, float y, vec3 col, MatParams m) {
        const vec2 p = place(u, out), h = alongX ? vec2(ho, hu) : vec2(hu, ho);
        b.c.main.addQuad(vec3(p.x - h.x, y, p.y + h.y), vec3(p.x + h.x, y, p.y + h.y), vec3(p.x + h.x, y, p.y - h.y), vec3(p.x - h.x, y, p.y - h.y), col, m); };
    if (depth > 3.f && q.chance(0.55f)) { // a patio against the wall
        const float hw = std::min(back.len * 0.32f, 3.2f), d = std::min(depth * 0.36f, 1.7f); rect(from + back.len * 0.5f, d, hw, d, y0 + 0.014f, rgb(0xa79f90), MatParams(MAT_SIDEWALK));
        if (q.chance(0.6f)) { const vec2 p = place(from + back.len * 0.5f, d); for (float a : {0.4f, 2.5f, 4.6f}) hood::chair(b.c.trim, vec3(p.x + std::sin(a) * 0.9f, y0 + 0.02f, p.y + std::cos(a) * 0.9f), a + PI, rgb(0xe9e6de)); }
    }
    const float hu = 3.f, ho = 1.8f, clear = 2.5f; // the water: 6 by 3.6 m, and room to walk round it
    if (depth > 2 * ho + clear && width > 2 * hu + clear && q.chance(0.38f)) {
        const float out = depth - (depth - 2 * ho) * 0.42f - ho, side = std::max(0.f, width * 0.5f - hu - clear * 0.5f), u = width * 0.5f + q.range(-1.f, 1.f) * std::min(side, 3.f);
        const vec2 pc = place(u, out), h = alongX ? vec2(ho, hu) : vec2(hu, ho), off = glm::abs(palm - pc) - h;
        if (std::max(off.x, off.y) > 0.8f) {
            rect(u, out, hu + 0.75f, ho + 0.75f, y0 + 0.018f, rgb(0xc9c2b2), MatParams(MAT_SIDEWALK)); // the paving round it
            b.g.w.pools.push_back({pc.x, pc.y, h.x, h.y, y0 + 0.03f}); b.g.yards.push_back({pc, h, hc, hs, front});
            rect(u, out, hu, ho, y0 + 0.03f, rgb(0x30c0e0), MatParams(MAT_GLASS));
        }
    }
}

template <class F> void unit(Gen& g, vec2 a, vec2 z, float y, const char* what, bool fixed, F&& build, bool lawn = true); // edits.inl
float drawnRoom(const Gen& g, vec2 a, vec2 z, bool levelOnly = false);
void stripSlab(Gen& g, ChunkData& ch, vec2 mn, vec2 mx, float y); // edits.inl
#include "world/glades_homes.inl"

#include "world/lot_access.inl"

void buildWarehouse(BuildCtx& b, vec2 mn, vec2 mx) {
    vec3 col = pick(b.r, PAL_INDUSTRIAL);
    float hgt = b.r.range(7, 13);
    vec2 c = (mn + mx) * 0.5f, h = (mx - mn) * 0.5f;
    b.c.main.addBoxSides(vec3(c.x, b.y + 0.15f + hgt * 0.5f, c.y), vec3(h.x, hgt * 0.5f, h.y), col, MatParams(MAT_DEFAULT), rgb(0x8c9094), MatParams(MAT_ROOF), 0, 0.7f);
    b.c.farMesh.addBox(vec3(c.x, b.y + 0.15f + hgt * 0.5f, c.y), vec3(h.x, hgt * 0.5f, h.y), col, MatParams());
    addCollisionBox(b.c, vec3(c.x, b.y + 0.15f + hgt * 0.5f, c.y), vec3(h.x, hgt * 0.5f, h.y));
    b.g.footprints.push_back({c, h, col});
    // loading doors
    for (float x = mn.x + 6; x < mx.x - 5; x += 9)
        b.c.detail.addBox(vec3(x, b.y + 2.3f, mn.y - 0.05f), vec3(2, 2.1f, 0.08f), rgb(0x3a3d40), MatParams(MAT_PAINT));
    std::vector<Mouth> doors; for (float x = mn.x + 6; x < mx.x - 5; x += 9) doors.push_back({{x, mn.y}, {0, -1}}); if (mn.y - b.imn.y < 9.f) askEntrance(b, doors, 6.f);
}

// Container stacks / yards fill the rest of the harbour.
void buildContainerYard(BuildCtx& b, vec2 mn, vec2 mx) {
    for (float x = mn.x + 4; x < mx.x - 7; x += 7.5f)
        for (float z = mn.y + 4; z < mx.y - 3; z += 3.2f) {
            if (b.r.chance(0.35f)) continue;
            int stack = b.r.irange(1, 3);
            for (int s = 0; s < stack; s++) {
                vec3 c = rgb(std::array<uint32_t, 6>{0xb03a2e, 0x2e6db0, 0x2eb05a, 0xd0a020, 0x8a8f94, 0xe07030}[b.r.next() % 6]);
                vec3 center(x + 3, b.y + 0.15f + 1.3f + s * 2.6f, z + 1.2f);
                b.c.main.addBox(center, vec3(3, 1.3f, 1.2f), c, MatParams(MAT_PAINT));
                addCollisionBox(b.c, center, vec3(3, 1.3f, 1.2f));
            }
        }
}

void buildPark(BuildCtx& b, vec2 mn, vec2 mx) {
    float y = b.y + 0.17f;
    b.c.main.addQuad(vec3(mn.x, y, mx.y), vec3(mx.x, y, mx.y), vec3(mx.x, y, mn.y), vec3(mn.x, y, mn.y), rgb(0x567a36), MatParams(MAT_TERRAIN));
    b.c.lawns.push_back({mn, mx, y});
    int n = (int)((mx.x - mn.x) * (mx.y - mn.y) / 140.f);
    for (int i = 0; i < n; i++) {
        vec3 p(b.r.range(mn.x + 2, mx.x - 2), y, b.r.range(mn.y + 2, mx.y - 2));
        addPalm(b.c, p, b.r.range(6, 12), b.r);
        addCollisionBox(b.c, p + vec3(0, 2, 0), vec3(0.3f, 2, 0.3f));
    }
}

// side: where the way in is wanted most, as an index into the four below.
void buildParkingLot(BuildCtx& b, vec2 mn, vec2 mx, int side = -1) {
    float y = b.y + 0.16f;
    std::vector<Mouth> tries; { // from a lane between the rows straight out, or from the other two sides through a gap in the rows
        std::array<std::vector<Mouth>, 4> by; for (float z = mn.y + 10.f; z < mx.y - 2.9f; z += 12.f) { const float q = std::min(z, mx.y - 3.2f); by[0].push_back({{mn.x, q}, {-1, 0}}); by[1].push_back({{mx.x, q}, {1, 0}}); }
        if (mx.x - mn.x > 9.f) for (float t : {0.5f, 0.3f, 0.7f}) { const float x = lerpf(mn.x, mx.x, t); by[2].push_back({{x, mn.y}, {0, -1}}); by[3].push_back({{x, mx.y}, {0, 1}}); }
        const float gap[4] = {mn.x - b.imn.x, b.imx.x - mx.x, mn.y - b.imn.y, b.imx.y - mx.y}; std::array<int, 4> order{0, 1, 2, 3}; std::stable_sort(order.begin(), order.end(), [&](int p, int q) { return (p == side ? -99.f : gap[p]) < (q == side ? -99.f : gap[q]); });
        for (int k : order) if (gap[k] < 9.f || k == side) for (auto& m : by[k]) tries.push_back(m); }
    const Gen::Entrance* gate = askEntrance(b, tries, 6.4f); const vec2 in = gate ? gate->cut.spline[3] : vec2(1e9f); const bool across = gate && std::fabs(gate->cut.left.x - gate->cut.right.x) > 1.f; // it comes in through the rows
    auto lane = [&](float x) { return across && std::fabs(x - in.x) < 3.2f + 1.7f; };
    b.c.main.addQuad(vec3(mn.x, y, mx.y), vec3(mx.x, y, mx.y), vec3(mx.x, y, mn.y), vec3(mn.x, y, mn.y), rgb(0x3a3a3c), MatParams(MAT_ROAD, 0, 3, 0));
    // Keep generation draws stable so adding paint doesn't reshuffle the city.
    for (float x = mn.x + 3; x < mx.x - 2; x += 3.2f)
        for (float z = mn.y + 4; z < mx.y - 4; z += 12.f) {
            const bool spawn = b.r.chance(.55f);
            const float yaw = spawn && b.r.chance(.5f) ? 0.f : PI;
            if (x + 1.6f > mx.x || z + 2.95f > mx.y || lane(x)) continue;
            const vec3 paint = rgb(0xdad7bf);
            for (float side : {-1.f,1.f})
                b.c.main.addBox(vec3(x + side*1.54f,y+.009f,z),vec3(.045f,.006f,2.9f),paint,MatParams());
            b.c.main.addBox(vec3(x,y+.009f,z-2.86f),vec3(1.54f,.006f,.045f),paint,MatParams());
            if (spawn) b.g.w.parking.push_back({vec3(x, y, z),yaw,b.d,true,std::min(5.f, (yaw == 0.f ? z-mn.y : mx.y-z)-3.f)});
        }
}

#include "world/kit.inl"

const char* LANDMARK_NAMES[] = {"Safehouse", "Police HQ", "Fire Station", "Mercy General Hospital", "Gulf Coast Arms",
                                 "Threadline Clothing", "Sunset Motors", "Fresh Coat Auto", "The Rusty Pelican",
                                 "Corner 24", "Sharp Fades Barbers", "Cura Pharmacy", "Big Wave Burgers", "Sole Supply", "Shade Shack", "Black Tide Tattoo", "Circuit Cove",
                                 "Gulf Gas", "Starlite Diner", "Club Neon", "Palm Court Motel", "First Calusa Bank",
                                 "Meridian Tower Site", "Port Solace Docks", "Bayside Mansion", "Glades Airstrip", "Till Friday Loans"};

// Hollow ground floor with a doorway in the +z face: exterior facade with a hole, inward-facing interior
// (lit by the shader's interior light, material style 9), walls and ceiling as collision. Returns the roof height.
struct Interior { vec2 ia, iz; float floorY, ceilY; float doorL, doorR; };
Interior hollowShell(BuildCtx& b, vec2 a, vec2 z, float y0, float hgt, vec3 col, uint8_t style, uint8_t seed,
                     float doorW, float doorH, float ceilH, vec3 inCol, vec3 floorCol, float maxDepth) {
    MeshBuilder& m = b.c.main;
    const float t = 0.3f;
    float y1 = y0 + hgt, cx = (a.x + z.x) * 0.5f;
    float W = z.x - a.x, D = z.y - a.y;
    MatParams fm(MAT_FACADE, 0, style, seed);
    m.addQuad({z.x, y0, a.y}, {a.x, y0, a.y}, {a.x, y1, a.y}, {z.x, y1, a.y}, col, fm, {0, 0}, {W, 0}, {W, hgt}, {0, hgt}, 0.75f);
    m.addQuad({z.x, y0, z.y}, {z.x, y0, a.y}, {z.x, y1, a.y}, {z.x, y1, z.y}, col, fm, {0, 0}, {D, 0}, {D, hgt}, {0, hgt}, 0.75f);
    m.addQuad({a.x, y0, a.y}, {a.x, y0, z.y}, {a.x, y1, z.y}, {a.x, y1, a.y}, col, fm, {0, 0}, {D, 0}, {D, hgt}, {0, hgt}, 0.75f);
    float d0 = cx - doorW * 0.5f, d1 = cx + doorW * 0.5f, yd = y0 + doorH;
    auto front = [&](float x0, float x1, float ya, float yb) {
        m.addQuad({x0, ya, z.y}, {x1, ya, z.y}, {x1, yb, z.y}, {x0, yb, z.y}, col, fm, {x0 - a.x, ya - y0}, {x1 - a.x, ya - y0}, {x1 - a.x, yb - y0}, {x0 - a.x, yb - y0}, ya == y0 ? 0.75f : 1.f);
    };
    front(a.x, d0, y0, y1); front(d1, z.x, y0, y1); front(d0, d1, yd, y1);
    m.addQuad({a.x, y1, z.y}, {z.x, y1, z.y}, {z.x, y1, a.y}, {a.x, y1, a.y}, rgb(0x9a9a98), MatParams(MAT_ROOF));
    b.c.farMesh.addBoxSides(vec3(cx, y0 + hgt * 0.5f, (a.y + z.y) * 0.5f), vec3(W * 0.5f, hgt * 0.5f, D * 0.5f), col, fm, rgb(0x9a9a98), MatParams(MAT_ROOF), 0, 0.75f);
    b.g.footprints.push_back({(a + z) * 0.5f, (z - a) * 0.5f, col});

    // interior surfaces (facing inward)
    MatParams im(MAT_DEFAULT, 0, 9);
    vec2 ia = a + vec2(t), iz = z - vec2(t);
    ia.y = std::max(ia.y, iz.y - maxDepth); // a solid back room behind a partition keeps the counter near the door
    float yc = std::min(y0 + ceilH, y1 - 0.3f), yf = y0 + 0.02f;
    m.addQuad({ia.x, yf, iz.y}, {iz.x, yf, iz.y}, {iz.x, yf, ia.y}, {ia.x, yf, ia.y}, floorCol, MatParams(MAT_SIDEWALK, 0, 9));
    m.addQuad({ia.x, yc, ia.y}, {iz.x, yc, ia.y}, {iz.x, yc, iz.y}, {ia.x, yc, iz.y}, inCol * 1.05f, im);
    m.addQuad({ia.x, y0, ia.y}, {iz.x, y0, ia.y}, {iz.x, yc, ia.y}, {ia.x, yc, ia.y}, inCol, im, {}, {}, {}, {}, 0.8f);          // back, faces +z
    m.addQuad({ia.x, y0, iz.y}, {ia.x, y0, ia.y}, {ia.x, yc, ia.y}, {ia.x, yc, iz.y}, inCol, im, {}, {}, {}, {}, 0.8f);          // left, faces +x
    m.addQuad({iz.x, y0, ia.y}, {iz.x, y0, iz.y}, {iz.x, yc, iz.y}, {iz.x, yc, ia.y}, inCol, im, {}, {}, {}, {}, 0.8f);          // right, faces -x
    auto inFront = [&](float x0, float x1, float ya, float yb) { // faces -z
        m.addQuad({x1, ya, iz.y}, {x0, ya, iz.y}, {x0, yb, iz.y}, {x1, yb, iz.y}, inCol, im, {}, {}, {}, {}, ya == y0 ? 0.8f : 1.f);
    };
    inFront(ia.x, d0, y0, yc); inFront(d1, iz.x, y0, yc); if (yd < yc) inFront(d0, d1, yd, yc);
    // door jambs and lintel underside
    vec3 jc = col * 0.85f;
    m.addQuad({d0, y0, iz.y}, {d0, y0, z.y}, {d0, yd, z.y}, {d0, yd, iz.y}, jc, MatParams());      // faces +x
    m.addQuad({d1, y0, z.y}, {d1, y0, iz.y}, {d1, yd, iz.y}, {d1, yd, z.y}, jc, MatParams());      // faces -x
    m.addQuad({d0, yd, iz.y}, {d1, yd, iz.y}, {d1, yd, z.y}, {d0, yd, z.y}, jc, MatParams());      // faces down
    // ceiling light panels
    for (float x = ia.x + 3.f; x < iz.x - 2.f; x += 5.f)
        for (float zz = ia.y + 3.f; zz < iz.y - 2.f; zz += 5.f)
            m.addBox(vec3(x, yc - 0.03f, zz), vec3(0.6f, 0.03f, 0.6f), rgb(0xfff4e0), MatParams(MAT_EMISSIVE, 1));
    // collision: walls, door gap, and everything above the ceiling
    float hm = hgt * 0.5f, ym = y0 + hm;
    addCollisionBox(b.c, vec3(cx, ym, (a.y + ia.y) * 0.5f), vec3(W * 0.5f, hm, (ia.y - a.y) * 0.5f));
    addCollisionBox(b.c, vec3(a.x + t * 0.5f, ym, (a.y + z.y) * 0.5f), vec3(t * 0.5f, hm, D * 0.5f));
    addCollisionBox(b.c, vec3(z.x - t * 0.5f, ym, (a.y + z.y) * 0.5f), vec3(t * 0.5f, hm, D * 0.5f));
    addCollisionBox(b.c, vec3((a.x + d0) * 0.5f, ym, z.y - t * 0.5f), vec3((d0 - a.x) * 0.5f, hm, t * 0.5f));
    addCollisionBox(b.c, vec3((d1 + z.x) * 0.5f, ym, z.y - t * 0.5f), vec3((z.x - d1) * 0.5f, hm, t * 0.5f));
    addCollisionBox(b.c, vec3(cx, (yd + y1) * 0.5f, z.y - t * 0.5f), vec3(doorW * 0.5f, (y1 - yd) * 0.5f, t * 0.5f));
    addCollisionBox(b.c, vec3(cx, (yc + y1) * 0.5f, (a.y + z.y) * 0.5f), vec3(W * 0.5f, (y1 - yc) * 0.5f, D * 0.5f));
    return {ia, iz, yf, yc, d0, d1};
}

// What is printed on packets and tins: a few inks, none of them glowing.
vec3 packet(Rng& r) { static const uint32_t C[] = {0xb23a2e, 0xd98a2b, 0xe0c25a, 0x5f8f4e, 0x3d6f94, 0x7a4a72, 0xe6e0d2, 0xcfc4ae, 0x8c5a3a, 0x2f4a5a, 0xd46a5a, 0xf0efe8}; return rgb(C[r.irange(0, 11)]) * r.range(0.8f, 1.05f); }
#include "world/electronics_shop.inl"
// The same green sign over the door of every place that can be robbed.
void cashSign(BuildCtx& b, const Wall& w, float u, float v, float out) {
    w.box(b.c.main, u, v, out, 1.5f, 0.18f, 0.04f, rgb(0x14201a)); letters(b.c.main, w, "$  CASH ONLY  $", u, v - 0.10f, out + 0.05f, 0.20f, rgb(0x30e070), MatParams(MAT_NEON, 0, 0, 7));
}

#include "world/venues.inl"
// Furniture for walk-in landmarks. Front (door) is +z; the counter stands near the back wall.
void furnish(BuildCtx& b, const Interior& in, LandmarkType t, Landmark& lm) {
    MeshBuilder& m = b.c.main;
    MatParams im(MAT_DEFAULT, 0, 9), ip(MAT_PAINT, 0, 9), ig(MAT_GLASS, 0, 9);
    float y = in.floorY;
    float cx = (in.ia.x + in.iz.x) * 0.5f;
    float cw = std::min((in.iz.x - in.ia.x) * 0.35f, 5.f);
    float cz = in.ia.y + 2.6f; // counter line
    auto box = [&](vec3 c, vec3 h, vec3 col, MatParams mp, bool solid = true) {
        m.addBox(c, h, col, mp);
        if (solid) addCollisionBox(b.c, c, h);
    };
    vec3 counterCol = rgb(0x6a4a30);
    switch (t) {
    case LandmarkType::GunShop:
        counterCol = rgb(0x30343a);
        // the wall: a rack for each kind, its name over it, every gun side on with its price under it
        box(vec3(cx, y + 1.95f, in.ia.y + 0.05f), vec3(cw + 1.f, 1.30f, 0.04f), rgb(0x3c3a38), im, false);
        {
            const Wall back = wallOf({cx - cw - 1.f, in.ia.y - 1.f}, {cx + cw + 1.f, in.ia.y + 0.09f}, y, 0); const float whole = 2 * cw + 2.f;
            struct Rack { const char* name; std::initializer_list<int> guns; }; const Rack R[4] = {{"SMGS", {12, 2}}, {"SHOTGUNS", {13, 3, 14}}, {"RIFLES", {4, 7, 8, 15}}, {"HEAVY", {17, 18}}}; const float share[4] = {0.19f, 0.25f, 0.32f, 0.24f}; float u = 0.06f;
            auto gun = [&](int w, vec3 at, float turn, float lean, float big) { MeshBuilder g_; weaponShape(w, g_); for (auto& v : g_.verts) v.params[2] = 9; /* lit by the shop's own lamps */ m.append(g_, glm::translate(mat4(1.f), at) * glm::rotate(mat4(1.f), turn, vec3(0, 1, 0)) * glm::rotate(mat4(1.f), lean, vec3(0, 0, 1)) * glm::scale(mat4(1.f), vec3(big))); };
            for (int k = 0; k < 4; k++) {
                const float wide = share[k] * (whole - 0.12f), x0 = back.at(u + 0.03f, 0, 0).x, x1 = back.at(u + wide - 0.03f, 0, 0).x, xm = (x0 + x1) * 0.5f, hx = std::fabs(x1 - x0) * 0.5f; u += wide;
                box(vec3(xm, y + 1.90f, in.ia.y + 0.10f), vec3(hx, 1.02f, 0.012f), rgb(0xb89a70), im, false); for (float gx = -hx + 0.08f; gx < hx; gx += 0.16f) for (float gy = 0.96f; gy < 2.9f; gy += 0.16f) m.addBox(vec3(xm + gx, y + gy, in.ia.y + 0.1125f), vec3(0.006f, 0.006f, 0.001f), rgb(0x6a5638), im);
                box(vec3(xm, y + 3.07f, in.ia.y + 0.12f), vec3(hx, 0.13f, 0.03f), rgb(0x1c1e20), ip, false); letters(m, back, R[k].name, u - wide * 0.5f, 3.0f, 0.07f, 0.15f, rgb(0xff9a30), MatParams(MAT_EMISSIVE, 1));
                const int n = (int)R[k].guns.size(); int i = 0; for (int w : R[k].guns) { const float gy = y + 2.72f - i * (n > 3 ? 0.36f : n > 2 ? 0.48f : 0.62f); gun(w, vec3(xm + 0.20f, gy, in.ia.y + 0.20f), -PI * 0.5f, 0, 1.55f); i++;
                    for (float peg : {0.02f, -0.26f}) m.addBox(vec3(xm + 0.20f + peg, gy + 0.012f, in.ia.y + 0.16f), vec3(0.006f, 0.006f, 0.05f), rgb(0xa8acb0), ip); m.addBox(vec3(x1 > x0 ? x1 - 0.14f : x0 - 0.14f, gy - 0.02f, in.ia.y + 0.125f), vec3(0.075f, 0.032f, 0.003f), rgb(0xf4f0e0), im); m.addBox(vec3(x1 > x0 ? x1 - 0.14f : x0 - 0.14f, gy - 0.02f, in.ia.y + 0.129f), vec3(0.050f, 0.006f, 0.001f), rgb(0x303234), im); }
            }
            // handguns under glass, along the counter's front edge, a light inside the case
            static const int HAND[] = {9, 1, 10, 11, 6, 19}; const float top = y + 1.14f, zc = cz + 0.02f, half = cw - 0.35f; box(vec3(cx, top + 0.015f, zc), vec3(half, 0.015f, 0.26f), rgb(0x1a2a3c), im, false);
            for (int i = 0; i < 6; i++) { const float x = cx - half + (i + 0.5f) * half / 3.f; gun(HAND[i], vec3(x - 0.10f, top + 0.060f, zc + 0.03f), PI * 0.5f, PI * 0.42f, 1.35f); m.addBox(vec3(x, top + 0.045f, zc + 0.19f), vec3(0.06f, 0.014f, 0.018f), rgb(0xf4f0e0), im); if (i) m.addBox(vec3(cx - half + i * half / 3.f, top + 0.12f, zc), vec3(0.005f, 0.09f, 0.25f), rgb(0xa8acb0), ip); }
for (float sz : {-0.255f, 0.255f}) for (float up : {0.03f, 0.222f}) m.addBox(vec3(cx, top + up, zc + sz), vec3(half, 0.006f, 0.006f), rgb(0xa8acb0), ip); for (float sx : {-1.f, 1.f}) for (float sz : {-0.255f, 0.255f}) m.addBox(vec3(cx + sx * half, top + 0.125f, zc + sz), vec3(0.007f, 0.10f, 0.007f), rgb(0xa8acb0), ip); m.addBox(vec3(cx, top + 0.212f, zc - 0.24f), vec3(half, 0.007f, 0.010f), rgb(0xfff2d8), MatParams(MAT_EMISSIVE, 1)); // the panes themselves are so clean that one does not see them
        }
        // ammo shelves along the sides
        for (float zz = cz + 2.f; zz < in.iz.y - 3.f; zz += 2.2f)
            for (float sx : {in.ia.x + 0.5f, in.iz.x - 0.5f}) {
                box(vec3(sx, y + 1.0f, zz), vec3(0.4f, 1.0f, 0.9f), rgb(0x4a4f55), ip);
                for (int k = 0; k < 3; k++) box(vec3(sx, y + 0.5f + k * 0.6f, zz), vec3(0.42f, 0.12f, 0.8f), rgb(k == 1 ? 0xc8a040 : 0x5a7a3a), im, false);
            }
        // US-style shooting range sign
        box(vec3(cx, in.ceilY - 0.6f, in.ia.y + 0.08f), vec3(2.f, 0.3f, 0.04f), rgb(0xff8a10), MatParams(MAT_NEON, 0, 0, 3), false);
        break;
    case LandmarkType::Clothes:
        counterCol = rgb(0xf0e0ea);
        for (float zz = cz + 2.5f; zz < in.iz.y - 3.f; zz += 3.f)
            for (float x = in.ia.x + 2.5f; x < in.iz.x - 2.f; x += 4.5f) {
                if (std::fabs(x - cx) < 2.f) continue; // keep an aisle to the counter
                box(vec3(x, y + 1.5f, zz), vec3(1.4f, 0.03f, 0.03f), rgb(0xc0c0c8), ip, false);
                box(vec3(x - 1.4f, y + 0.75f, zz), vec3(0.03f, 0.75f, 0.03f), rgb(0xc0c0c8), ip, false);
                box(vec3(x + 1.4f, y + 0.75f, zz), vec3(0.03f, 0.75f, 0.03f), rgb(0xc0c0c8), ip, false);
                Rng r(hash2i((int)(x * 3), (int)(zz * 3), 5));
                for (float k = -1.2f; k <= 1.2f; k += 0.3f)
                    box(vec3(x + k, y + 1.1f, zz), vec3(0.12f, 0.38f, 0.25f), pick(r, PAL_PASTEL), im, false);
                addCollisionBox(b.c, vec3(x, y + 0.8f, zz), vec3(1.45f, 0.8f, 0.3f));
            }
        break;
    case LandmarkType::Hospital:
        counterCol = rgb(0xdfe6ea);
        for (float zz = cz + 3.f; zz < in.iz.y - 3.f; zz += 2.5f)
            for (float sx : {-1.f, 1.f}) {
                float x = cx + sx * 4.f;
                box(vec3(x, y + 0.45f, zz), vec3(2.f, 0.05f, 0.3f), rgb(0x4a7ab0), ip);
                box(vec3(x, y + 0.2f, zz), vec3(1.9f, 0.2f, 0.05f), rgb(0x8a8f94), ip, false);
            }
        box(vec3(cx, in.ceilY - 0.6f, in.ia.y + 0.08f), vec3(1.5f, 0.3f, 0.04f), rgb(0xff2020), MatParams(MAT_NEON, 0, 0, 2), false);
        break;
    case LandmarkType::Bar:
        counterCol = rgb(0x5a3a20);
        // bottle shelf
        box(vec3(cx, y + 1.8f, in.ia.y + 0.25f), vec3(cw, 0.04f, 0.2f), rgb(0x5a3a20), im, false);
        for (float x = cx - cw + 0.2f; x < cx + cw; x += 0.35f) {
            Rng r(hash2i((int)(x * 10), 3, 9));
            box(vec3(x, y + 2.0f, in.ia.y + 0.25f), vec3(0.06f, 0.16f, 0.06f), pick(r, PAL_NEON) * 0.6f, ig, false);
        }
        for (float x = cx - cw + 0.6f; x < cx + cw; x += 1.3f) { // stools
            box(vec3(x, y + 0.75f, cz + 0.9f), vec3(0.22f, 0.04f, 0.22f), rgb(0xb03030), ip, false);
            box(vec3(x, y + 0.37f, cz + 0.9f), vec3(0.04f, 0.37f, 0.04f), rgb(0x404448), ip, false);
        }
        break;
    case LandmarkType::CarDealer:
        counterCol = rgb(0xe8eef2);
        // showroom: two display spots on the floor (cars are streamed in as parked vehicles)
        for (float sx : {-1.f, 1.f}) {
            vec2 p(cx + sx * std::min(5.5f, (in.iz.x - in.ia.x) * 0.25f), (in.ia.y + in.iz.y) * 0.5f + 2.f);
            if (p.y > cz + 4.f) b.g.w.parking.push_back({vec3(p.x, y, p.y), PI * 0.5f * sx, District::Midtown});
        }
        break;
    case LandmarkType::Garage: {
        const float x0 = in.ia.x, x1 = in.iz.x, z0 = in.ia.y, z1 = in.iz.y, zc = (z0 + z1) * 0.5f + 0.4f;
        const vec3 steel = rgb(0x5a6068), red = rgb(0xb3231f), dark = rgb(0x24272b);
        // the bay: a painted floor with a line round it
        box(vec3(cx, y + 0.004f, zc), vec3(2.5f, 0.004f, 4.2f), rgb(0x4d5356), im, false);
        // the turntable, flush with it: a steel rim and the plate inside
        m.addCylinder(vec3(cx, y + 0.002f, zc), 2.44f, 0.010f, 40, rgb(0x8f979c), ip); m.addCylinder(vec3(cx, y + 0.003f, zc), 2.36f, 0.011f, 40, rgb(0x3d4245), im);
        for (float s : {-1.f, 1.f}) { box(vec3(cx + s * 2.55f, y + 0.007f, zc), vec3(0.06f, 0.005f, 4.26f), rgb(0xe8b818), im, false); box(vec3(cx, y + 0.007f, zc + s * 4.2f), vec3(2.6f, 0.005f, 0.06f), rgb(0xe8b818), im, false); }
        // strip lights over it
        for (float s : {-1.f, 1.f}) for (float zz : {zc - 2.4f, zc + 2.4f}) { box(vec3(cx + s * 2.2f, in.ceilY - 0.42f, zz), vec3(0.16f, 0.05f, 1.9f), dark, ip, false); box(vec3(cx + s * 2.2f, in.ceilY - 0.485f, zz), vec3(0.12f, 0.015f, 1.85f), rgb(0xf6f9ff), MatParams(MAT_EMISSIVE, 2), false);
            for (float q : {-1.5f, 1.5f}) box(vec3(cx + s * 2.2f, in.ceilY - 0.2f, zz + q), vec3(0.01f, 0.2f, 0.01f), dark, ip, false); }
        // back wall: a dark band, pegboard with tools, roller cabinets and a bench
        box(vec3(cx, y + 0.6f, z0 + 0.02f), vec3((x1 - x0) * 0.5f, 0.6f, 0.02f), rgb(0x2f5d62), im, false);
        box(vec3(cx + 1.2f, y + 2.0f, z0 + 0.05f), vec3(2.6f, 0.62f, 0.03f), rgb(0xb89a70), im, false);
        Rng r(hash2i((int)(cx * 3), (int)(z0 * 3), 77));
        for (int i = 0; i < 17; i++) { const float x = cx - 1.2f + i * 0.30f, len = r.range(0.10f, 0.26f); const vec3 col = i % 4 == 0 ? red : i % 4 == 1 ? rgb(0xc8ccd0) : i % 4 == 2 ? rgb(0x2a62a8) : dark;
            box(vec3(x, y + 2.05f, z0 + 0.10f), vec3(0.022f, len, 0.015f), col, ip, false); box(vec3(x, y + 2.05f + len, z0 + 0.10f), vec3(0.055f, 0.035f, 0.02f), rgb(0xc8ccd0), ip, false); }
        for (int i = 0; i < 3; i++) { const vec3 at(cx - 0.6f + i * 1.25f, y, z0 + 0.36f);
            box(at + vec3(0, 0.52f, 0), vec3(0.58f, 0.46f, 0.30f), i == 1 ? steel : red, ip); box(at + vec3(0, 1.0f, 0), vec3(0.60f, 0.025f, 0.32f), dark, ip, false);
            for (int k = 0; k < 5; k++) box(at + vec3(0, 0.18f + k * 0.17f, 0.31f), vec3(0.50f, 0.012f, 0.012f), rgb(0xc8ccd0), ip, false);
            for (float s : {-0.45f, 0.45f}) box(at + vec3(s, 0.03f, 0.1f), vec3(0.04f, 0.03f, 0.04f), dark, im, false); }
        box(vec3(cx - 0.6f, y + 1.13f, z0 + 0.36f), vec3(0.20f, 0.10f, 0.13f), rgb(0x2a62a8), ip, false); // vice
        // right-hand wall: shelves of paint and racks of tyres
        for (int row = 0; row < 4; row++) { const float yy = y + 0.45f + row * 0.55f; box(vec3(x1 - 0.26f, yy, z0 + 2.6f), vec3(0.24f, 0.02f, 1.5f), steel, ip, false);
            for (int i = 0; i < 9; i++) if (r.chance(0.9f)) { const vec3 at(x1 - 0.28f, yy + 0.02f, z0 + 1.25f + i * 0.34f); m.addCylinder(at, 0.11f, 0.24f, 10, rgb(0xd0d3d6), ip); m.addCylinder(at + vec3(0, 0.05f, 0), 0.113f, 0.14f, 10, pick(r, PAL_NEON) * 0.8f + 0.05f, im, -1.f, false); } }
        addCollisionBox(b.c, vec3(x1 - 0.26f, y + 1.1f, z0 + 2.6f), vec3(0.26f, 1.1f, 1.5f));
        for (int row = 0; row < 3; row++) { const float yy = y + 0.38f + row * 0.80f;
            for (float s : {-0.16f, 0.16f}) box(vec3(x1 - 0.38f + s, yy - 0.30f, zc + 1.6f), vec3(0.02f, 0.02f, 1.75f), steel, ip, false);
            for (int i = 0; i < 9; i++) { const float zz = zc + 0.02f + i * 0.39f; m.addTube(vec3(x1 - 0.38f, yy + 0.02f, zz - 0.12f), vec3(x1 - 0.38f, yy + 0.02f, zz + 0.12f), 0.33f, 0.33f, 18, rgb(0x1b1b1c), im); m.addTube(vec3(x1 - 0.38f, yy + 0.02f, zz - 0.125f), vec3(x1 - 0.38f, yy + 0.02f, zz + 0.125f), 0.20f, 0.20f, 14, row == 1 ? rgb(0x2a2c30) : rgb(0xb4b8bd), ip); } }
        addCollisionBox(b.c, vec3(x1 - 0.38f, y + 1.2f, zc + 1.6f), vec3(0.36f, 1.2f, 1.8f));
        // left-hand wall: rolls of vinyl on pegs, a stack of tyres, drums
        box(vec3(x0 + 0.05f, y + 1.9f, zc + 1.4f), vec3(0.04f, 1.15f, 2.0f), rgb(0xe4e4e0), im, false);
        for (int i = 0; i < 12; i++) { const float yy = y + 0.95f + i * 0.17f; m.addTube(vec3(x0 + 0.20f, yy, zc - 0.4f), vec3(x0 + 0.20f, yy, zc + 3.2f), 0.065f, 0.065f, 10, i % 5 == 4 ? vec3(0.05f) : pick(r, PAL_NEON) * 0.85f + 0.05f, ip); }
        for (int i = 0; i < 4; i++) { m.addCylinder(vec3(x0 + 0.9f, y + i * 0.24f, z1 - 1.1f), 0.34f, 0.225f, 18, rgb(0x1b1b1c), im); }
        addCollisionBox(b.c, vec3(x0 + 0.9f, y + 0.48f, z1 - 1.1f), vec3(0.3f, 0.48f, 0.3f));
        for (int i = 0; i < 2; i++) { m.addCylinder(vec3(x1 - 0.9f - i * 0.75f, y, z1 - 0.8f), 0.30f, 0.88f, 16, i ? rgb(0x2a62a8) : red, ip); addCollisionBox(b.c, vec3(x1 - 0.9f - i * 0.75f, y + 0.44f, z1 - 0.8f), vec3(0.26f, 0.44f, 0.26f)); }
        // the rolled-up door, over the way in
        m.addTube(vec3(in.doorL, y + 4.12f, z1 - 0.32f), vec3(in.doorR, y + 4.12f, z1 - 0.32f), 0.26f, 0.26f, 14, rgb(0xa8acb0), ip);
        for (float s : {in.doorL - 0.06f, in.doorR + 0.06f}) box(vec3(s, y + 1.95f, z1 - 0.06f), vec3(0.06f, 1.95f, 0.07f), rgb(0xe8b818), ip, false);
        break;
    }
    case LandmarkType::Store: case LandmarkType::Pharmacy: {
        if (lm.garage == 1) { counterCol = rgb(0x20464a); gymRoom(b, in, cx, cw, cz); break; } // kind 1: a gym
        bool store = t == LandmarkType::Store;
        counterCol = store ? rgb(0x8f4436) : rgb(0xe8f0ec);
        for (float x : {cx - 3.4f, cx + 3.4f}) // two islands of shelves
            for (float zz = cz + 3.f; zz < in.iz.y - 2.6f; zz += 2.6f) {
                m.addBox(vec3(x, y + 0.75f, zz), vec3(0.45f, 0.75f, 1.0f), rgb(0xd8dad8), ip);
                addCollisionBox(b.c, vec3(x, y + 0.75f, zz), vec3(0.45f, 0.75f, 1.0f));
                Rng r(hash2i((int)(x * 7), (int)(zz * 7), store ? 21 : 22));
                for (int row = 0; row < 3; row++) for (float s : {-1.f, 1.f}) for (float u = -0.9f; u < 0.93f; u += 0.165f) if (const float h = r.range(0.08f, 0.17f); r.chance(0.94f))
                    b.c.detail.addBox(vec3(x + s * 0.40f, y + 0.18f + row * 0.46f + h, zz + u), vec3(0.10f, h, 0.07f), store ? packet(r) : r.chance(0.6f) ? rgb(0xf4f6f4) : pick(r, PAL_PASTEL), im);
            }
        // glass-fronted cold cabinets along one wall, lit from inside
        for (float zz = cz + 1.6f; zz < in.iz.y - 1.6f; zz += 1.5f) {
            box(vec3(in.ia.x + 0.4f, y + 1.1f, zz), vec3(0.38f, 1.1f, 0.72f), store ? rgb(0x2a2d32) : rgb(0xf0f2f2), ip);
            m.addBox(vec3(in.ia.x + 0.79f, y + 1.15f, zz), vec3(0.01f, 0.95f, 0.62f), store ? rgb(0xbfe4f4) : rgb(0xe4f4ea), MatParams(MAT_EMISSIVE, 1));
            Rng r(hash2i((int)(zz * 9), 31, 4));
            for (int row = 0; row < 4; row++) for (float u = -0.5f; u < 0.55f; u += 0.2f) m.addBox(vec3(in.ia.x + 0.82f, y + 0.45f + row * 0.46f, zz + u), vec3(0.03f, 0.13f, 0.055f), packet(r), im);
        }
        { Rng r(hash2i((int)(cx * 9), 3, 8)); for (int k = 0; k < 4; k++) { const float v = y + 0.95f + k * 0.42f; m.addBox(vec3(cx, v - 0.02f, in.ia.y + 0.15f), vec3(cw, 0.015f, 0.15f), rgb(0xc8cac6), ip);
            for (float x = cx - cw + 0.05f; x < cx + cw - 0.2f;) { const float w = r.range(0.09f, 0.17f), h = r.range(0.14f, 0.32f); if (r.chance(0.94f)) b.c.detail.addBox(vec3(x + w * 0.5f, v + h * 0.5f, in.ia.y + 0.15f), vec3(w * 0.5f, h * 0.5f, 0.09f), store ? packet(r) : r.chance(0.7f) ? rgb(0xeef2f0) : packet(r), im); x += w + 0.015f; } } }
        break;
    }
    case LandmarkType::Electronics: counterCol = rgb(0xb9c0c0); electronicsShop(b, in, cx, cw, cz); break;
    case LandmarkType::Barber: case LandmarkType::Tattoo: {
        bool ink = t == LandmarkType::Tattoo;
        counterCol = ink ? rgb(0x1a1a1e) : rgb(0x7a2a26);
        for (float s : {-1.f, 1.f}) for (float zz = cz + 2.6f; zz < in.iz.y - 2.f; zz += 2.6f) {
            float wx = s < 0 ? in.ia.x : in.iz.x, x = wx - s * 1.5f;
            m.addBox(vec3(wx - s * 0.05f, y + 1.7f, zz), vec3(0.03f, 0.75f, 0.70f), ink ? rgb(0x20242a) : rgb(0xc4d4dc), ink ? im : ip); // mirror, or a sheet of drawings
            if (ink) { Rng r(hash2i((int)(zz * 5), (int)s, 77)); for (int k = 0; k < 9; k++) m.addBox(vec3(wx - s * 0.09f, y + 1.25f + (k / 3) * 0.45f, zz - 0.45f + (k % 3) * 0.45f), vec3(0.01f, 0.16f, 0.14f), k % 2 ? rgb(0xe8e0d0) : pick(r, PAL_PASTEL), im); }
            else m.addBox(vec3(wx - s * 0.25f, y + 0.85f, zz), vec3(0.24f, 0.04f, 0.70f), rgb(0xe8e6e0), ip);
            vec3 seat = ink ? rgb(0x141416) : rgb(0xa02822); // the chair
            m.addBox(vec3(x, y + 0.25f, zz), vec3(0.06f, 0.25f, 0.06f), rgb(0xc0c4c8), ip); m.addBox(vec3(x, y + 0.02f, zz), vec3(0.28f, 0.02f, 0.28f), rgb(0xc0c4c8), ip);
            m.addBox(vec3(x, y + 0.56f, zz), vec3(0.30f, 0.07f, 0.28f), seat, ip); m.addBox(vec3(x - s * 0.30f, y + 0.98f, zz), vec3(0.06f, 0.40f, 0.26f), seat, ip);
            for (float a : {-1.f, 1.f}) m.addBox(vec3(x, y + 0.76f, zz + a * 0.31f), vec3(0.24f, 0.03f, 0.035f), rgb(0xc0c4c8), ip);
            addCollisionBox(b.c, vec3(x, y + 0.6f, zz), vec3(0.34f, 0.6f, 0.34f));
        }
        if (!ink) for (float s : {-1.f, 1.f}) { float x = cx + s * (cw + 0.8f); for (int k = 0; k < 9; k++) m.addBox(vec3(x, y + 1.3f + k * 0.12f, in.ia.y + 0.25f), vec3(0.11f, 0.06f, 0.11f), k % 3 == 0 ? rgb(0xc02020) : k % 3 == 1 ? rgb(0xf4f4f0) : rgb(0x2040a0), ip); }
        break;
    }
    case LandmarkType::Burger: {
        counterCol = rgb(0xf0c030);
        for (int k = 0; k < 4; k++) m.addBox(vec3(cx - cw + (k + 0.5f) * cw * 0.5f, in.ceilY - 0.9f, in.ia.y + 0.12f), vec3(cw * 0.23f, 0.42f, 0.05f), k % 2 ? rgb(0xffe6b0) : rgb(0xffd070), MatParams(MAT_EMISSIVE, 1)); // menu boards
        m.addBox(vec3(cx, y + 1.0f, in.ia.y + 0.45f), vec3(cw * 0.8f, 0.5f, 0.35f), rgb(0xb8bcc0), ip);
        for (float s : {-1.f, 1.f}) for (float zz = cz + 3.0f; zz < in.iz.y - 1.6f; zz += 2.7f) {
            float x = s < 0 ? in.ia.x + 1.5f : in.iz.x - 1.5f;
            m.addBox(vec3(x, y + 0.74f, zz), vec3(0.75f, 0.03f, 0.38f), rgb(0xf6f2ea), ip); m.addBox(vec3(x, y + 0.36f, zz), vec3(0.06f, 0.36f, 0.06f), rgb(0x606468), ip);
            for (float e : {-1.f, 1.f}) { m.addBox(vec3(x, y + 0.42f, zz + e * 0.80f), vec3(0.75f, 0.06f, 0.24f), rgb(0xc83028), ip); m.addBox(vec3(x, y + 0.80f, zz + e * 1.05f), vec3(0.75f, 0.42f, 0.05f), rgb(0xc83028), ip); }
            m.addBox(vec3(x + 0.3f, y + 0.84f, zz), vec3(0.03f, 0.08f, 0.03f), rgb(0xc02018), im); m.addBox(vec3(x + 0.38f, y + 0.84f, zz), vec3(0.03f, 0.08f, 0.03f), rgb(0xe8b020), im);
            addCollisionBox(b.c, vec3(x, y + 0.6f, zz), vec3(0.75f, 0.6f, 1.05f));
        }
        break;
    }
    case LandmarkType::Sneakers: case LandmarkType::Hats: {
        bool shoes = t == LandmarkType::Sneakers;
        counterCol = shoes ? rgb(0x202226) : rgb(0xf4e2b8);
        auto shelf = [&](vec3 at, vec3 along, int n, uint32_t seed) {
            Rng r(seed);
            for (int row = 0; row < 4; row++) {
                vec3 c = at + vec3(0, 0.55f + row * 0.55f, 0);
                m.addBox(c, glm::abs(along) * (n * 0.21f) + vec3(0.16f, 0.018f, 0.16f), shoes ? rgb(0xf0f0ee) : rgb(0xb88a54), ip);
                for (int i = 0; i < n; i++) {
                    vec3 p = c + along * ((i - (n - 1) * 0.5f) * 0.42f), col = r.chance(0.4f) ? rgb(0xf2f2ee) : pick(r, PAL_NEON) * 0.7f + 0.1f;
                    if (shoes) { m.addBox(p + vec3(0, 0.045f, 0), vec3(0.07f, 0.027f, 0.07f) + glm::abs(along) * 0.06f, vec3(0.93f), ip); m.addBox(p + vec3(0, 0.105f, 0) - along * 0.03f, vec3(0.055f, 0.045f, 0.055f) + glm::abs(along) * 0.035f, col, ip); }
                    else { m.addSphere(p + vec3(0, 0.075f, 0), 0.10f, 8, col, im); m.addBox(p + vec3(0, 0.035f, 0), vec3(0.15f, 0.010f, 0.15f), col * 0.85f, im); }
                }
            }
        };
        for (float s : {-1.f, 1.f}) for (float zz = cz + 2.4f; zz < in.iz.y - 1.6f; zz += 2.8f) shelf(vec3(s < 0 ? in.ia.x + 0.2f : in.iz.x - 0.2f, y, zz), vec3(0, 0, 1), 6, hash2i((int)(zz * 5), (int)s, 51));
        shelf(vec3(cx, y, in.ia.y + 0.2f), vec3(1, 0, 0), std::max(4, (int)(cw / 0.25f)), 9);
        box(vec3(cx, y + 0.24f, cz + 4.6f), vec3(1.6f, 0.24f, 0.40f), shoes ? rgb(0x38a0d8) : rgb(0xe88a50), im); // bench
        break;
    }
    default: break;
    }
    if (t == LandmarkType::Garage) { // the desk is out of the way, in the back corner
        box(vec3(in.ia.x + 1.9f, y + 0.55f, cz), vec3(1.5f, 0.55f, 0.40f), rgb(0x3a4148), ip);
        box(vec3(in.ia.x + 1.9f, y + 1.12f, cz), vec3(1.55f, 0.03f, 0.45f), rgb(0x9a7a50), ip, false);
        lm.enterable = true;
        lm.counter = vec3(in.ia.x + 1.9f, y, cz + 1.3f); lm.clerk = vec3(in.ia.x + 1.9f, y, cz - 1.0f);
        lm.inMn = in.ia; lm.inMx = in.iz; lm.floorY = y; lm.ceilY = in.ceilY;
        lm.spots = {vec3(cx, y, (in.ia.y + in.iz.y) * 0.5f + 0.4f)};
        return;
    }
    // counter + clerk spot
    box(vec3(cx, y + 0.55f, cz), vec3(cw, 0.55f, 0.45f), counterCol, ip);
    box(vec3(cx, y + 1.12f, cz), vec3(cw + 0.05f, 0.03f, 0.5f), counterCol * 1.2f, ip, false);
    lm.enterable = true;
    lm.counter = vec3(cx, y, cz + 1.4f);
    lm.clerk = vec3(cx, y, cz - 1.1f);
    lm.inMn = in.ia; lm.inMx = in.iz;
    lm.floorY = y; lm.ceilY = in.ceilY;
}

// ------------------------------------------------------------------ places (mission locations)
// Outdoor landmarks with their own layout. Each fills the footprint [a, z] (street along +z), adds collision for
// everything solid, and records spots (guard posts, cover, parking) for missions.
void solid(BuildCtx& b, vec3 c, vec3 h, vec3 col, MatParams m, bool far = false) {
    b.c.main.addBox(c, h, col, m);
    if (far) b.c.farMesh.addBox(c, h, col, m);
    addCollisionBox(b.c, c, h);
}

#include "world/gas_shop.inl"

// A post for charging electric cars: cabinet, screen, cable on its hook, a painted bay in front of it (toward `way` along x).
void placeCharger(BuildCtx& b, vec3 at, float way) {
    const vec3 white = rgb(0xeef1f2), dark = rgb(0x1c2024), green = rgb(0x38e08a);
    solid(b, at + vec3(0, 0.08f, 0), vec3(0.34f, 0.08f, 0.42f), rgb(0xb8b4ac), MatParams());
    solid(b, at + vec3(0, 1.06f, 0), vec3(0.20f, 0.92f, 0.30f), white, MatParams(MAT_PAINT));
    b.c.detail.addBox(at + vec3(way * 0.205f, 1.50f, 0), vec3(0.012f, 0.26f, 0.22f), dark, MatParams(MAT_PAINT));
    b.c.detail.addBox(at + vec3(way * 0.215f, 1.54f, 0), vec3(0.012f, 0.13f, 0.17f), rgb(0x7fd8ff), MatParams(MAT_EMISSIVE, 1));
    b.c.detail.addBox(at + vec3(0, 2.00f, 0), vec3(0.21f, 0.03f, 0.31f), green, MatParams(MAT_NEON, 0, 0, 7));
    b.c.detail.addBox(at + vec3(way * 0.24f, 1.08f, 0.17f), vec3(0.05f, 0.11f, 0.035f), dark, MatParams());
    vec3 q = at + vec3(way * 0.24f, 0.98f, 0.17f);
    for (int k = 1; k <= 7; k++) { const float t = k / 7.f; const vec3 p = at + vec3(way * (0.24f + 0.10f * std::sin(t * PI)), 0.98f - 0.62f * std::sin(t * PI), 0.17f - 0.34f * t); b.c.trim.addTube(q, p, 0.018f, 0.018f, 6, dark, MatParams()); q = p; }
    for (float s : {-1.35f, 1.35f}) b.c.detail.addBox(at + vec3(way * 3.1f, 0.022f, s), vec3(2.5f, 0.004f, 0.05f), green, MatParams());
    b.g.w.chargers.push_back(at);
}

void placeGasStation(BuildCtx& b, vec2 a, vec2 z, Landmark& lm) {
    float y0 = b.y + 0.15f;
    vec2 c = (a + z) * 0.5f;
    // forecourt
    b.c.main.addQuad(vec3(a.x, y0 + 0.01f, z.y), vec3(z.x, y0 + 0.01f, z.y), vec3(z.x, y0 + 0.01f, a.y), vec3(a.x, y0 + 0.01f, a.y), rgb(0x48484a), MatParams(MAT_ROAD, 0, 3, 0));
    // shop at the back
    vec2 sa(a.x + 2, a.y + 1), sz = sa + vec2(gas_shop::WIDE, gas_shop::DEEP);
    b.r.next(); // the rest of the block is laid out from the same numbers as ever
    gas_shop::build(b, sa, y0, lm);
    // canopy over two pump islands
    vec2 cc(c.x + 4.f, c.y + 3.f);
    float ch = y0 + 5.4f;
    b.c.main.addBoxSides(vec3(cc.x, ch, cc.y), vec3(11.f, 0.4f, 6.5f), rgb(0xd02a20), MatParams(MAT_PAINT), rgb(0xe8e8e8), MatParams(MAT_ROOF));
    b.c.main.addBox(vec3(cc.x, ch - 0.43f, cc.y), vec3(10.f, 0.02f, 5.5f), rgb(0xfff4e0), MatParams(MAT_EMISSIVE, 2));
    b.c.farMesh.addBox(vec3(cc.x, ch, cc.y), vec3(11.f, 0.4f, 6.5f), rgb(0xd02a20), MatParams());
    for (float sx : {-1.f, 1.f})
        for (float sz2 : {-1.f, 1.f}) {
            vec3 p(cc.x + sx * 8.5f, y0, cc.y + sz2 * 4.f);
            b.c.main.addCylinder(p, 0.32f, 5.f, 8, rgb(0xe8e8e8), MatParams(MAT_PAINT));
            addCollisionBox(b.c, p + vec3(0, 2.5f, 0), vec3(0.32f, 2.5f, 0.32f));
        }
    for (float sx : {-1.f, 1.f}) {
        vec2 ic(cc.x + sx * 4.f, cc.y);
        solid(b, vec3(ic.x, y0 + 0.12f, ic.y), vec3(0.7f, 0.12f, 3.4f), rgb(0xb8b4ac), MatParams());
        for (float pz : {-1.6f, 1.6f}) {
            addCollisionBox(b.c, vec3(ic.x, y0 + 1.0f, ic.y + pz), vec3(0.4f, 0.8f, 0.3f)); // the pump itself: Game::renderBlasts, since it can go up
            lm.spots.push_back(vec3(ic.x + sx * 1.6f, y0, ic.y + pz));
        }
    }
    // price sign on a pole by the street
    vec3 pole(z.x - 2.f, y0, z.y - 2.f);
    b.c.main.addCylinder(pole, 0.25f, 7.5f, 6, rgb(0x707478), MatParams());
    addCollisionBox(b.c, pole + vec3(0, 3.7f, 0), vec3(0.25f, 3.7f, 0.25f));
    { // it looks up and down the street, where the drivers are: the name, and under it what a gallon costs
        const vec3 at = pole + vec3(0, 7.9f, 0); const MatParams P(MAT_PAINT); b.c.main.addBox(at, vec3(0.22f, 2.0f, 1.7f), rgb(0x1c2024), P); b.c.main.addBox(at + vec3(0, 1.15f, 0), vec3(0.25f, 0.78f, 1.62f), rgb(0xc2261c), P);
        for (int s : {-1, 1}) { const Wall w = wallOf({at.x - 0.25f, at.z - 1.6f}, {at.x + 0.25f, at.z + 1.6f}, at.y - 2.f, s > 0 ? 2 : 3); const vec3 cream = rgb(0xfff4dc), amber = rgb(0xffc04a); const MatParams N(MAT_NEON, 0, 0, 7);
            letters(b.c.main, w, "GULF GAS", 1.6f, 2.92f, 0.03f, 0.52f, cream, N); const char* const ROW[3][2] = {{"REG", "3.19"}, {"PLUS", "3.69"}, {"DSL", "3.89"}};
            for (int i = 0; i < 3; i++) { letters(b.c.main, w, ROW[i][0], 0.72f, 1.58f - i * 0.62f, 0.02f, 0.30f, cream, P); letters(b.c.main, w, ROW[i][1], 2.28f, 1.55f - i * 0.62f, 0.02f, 0.38f, amber, N); } } }
    // a few oil drums and a dumpster round the side (cover)
    solid(b, vec3(sz.x + 2.f, y0 + 0.75f, a.y + 3.f), vec3(1.6f, 0.75f, 0.9f), rgb(0x2e5a3a), MatParams(MAT_PAINT));
    for (int i = 0; i < 3; i++) solid(b, vec3(a.x + 1.2f, y0 + 0.5f, sz.y + 1.5f + i * 1.1f), vec3(0.4f, 0.5f, 0.4f), rgb(0x2a4a8a), MatParams(MAT_PAINT));
    lm.spots.push_back(vec3((sa.x + sz.x) * 0.5f, y0, sz.y + 1.5f));
    lm.spots.push_back(vec3(sz.x + 2.f, y0, a.y + 5.f));
    for (float x = cc.x - 6.f; x < cc.x + 7.f; x += 12.f) b.g.w.parking.push_back({vec3(x, b.y + 0.15f, cc.y + 7.5f), PI * 0.5f, b.d});
    for (float cz : {8.f, 11.4f}) placeCharger(b, vec3(z.x - 0.9f, y0, a.y + cz), -1.f); // off to the side, away from the pumps
    lm.pos = vec3(cc.x, y0, z.y - 1.f);
    for (float t : {0.22f, 0.80f}) askEntrance(b, {{{lerpf(a.x, z.x, t), z.y}, {0, 1}}, {{lerpf(a.x, z.x, t + 0.06f), z.y}, {0, 1}}, {{lerpf(a.x, z.x, t - 0.06f), z.y}, {0, 1}}, {{t < 0.5f ? a.x : z.x, z.y - 5.f}, {t < 0.5f ? -1.f : 1.f, 0}}}, 6.5f, rgb(0x48484a)); // in by one, out by the other
}

void placeDiner(BuildCtx& b, vec2 a, vec2 z, Landmark& lm) {
    float y0 = b.y + 0.15f;
    // long low diner on the left, lot on the right
    vec2 da(a.x + 1, z.y - 12), dz(a.x + 21, z.y - 3);
    vec2 dc = (da + dz) * 0.5f, dh = (dz - da) * 0.5f;
    b.c.main.addBoxSides(vec3(dc.x, y0 + 2.2f, dc.y), vec3(dh.x, 2.2f, dh.y), rgb(0xf0ece0), MatParams(MAT_FACADE, 0, 0, (uint8_t)b.r.next()), rgb(0x9a9a98), MatParams(MAT_ROOF));
    b.c.farMesh.addBox(vec3(dc.x, y0 + 2.2f, dc.y), vec3(dh.x, 2.2f, dh.y), rgb(0xf0ece0), MatParams());
    addCollisionBox(b.c, vec3(dc.x, y0 + 2.2f, dc.y), vec3(dh.x, 2.2f, dh.y));
    b.g.footprints.push_back({dc, dh, rgb(0xf0ece0)});
    // chrome band and the windows strip
    b.c.detail.addBox(vec3(dc.x, y0 + 0.9f, dc.y), vec3(dh.x + 0.06f, 0.25f, dh.y + 0.06f), rgb(0xc8ccd0), MatParams(MAT_PAINT));
    b.c.detail.addBox(vec3(dc.x, y0 + 2.4f, dz.y + 0.02f), vec3(dh.x - 1.f, 0.8f, 0.05f), rgb(0x2a3440), MatParams(MAT_GLASS));
    b.c.detail.addBox(vec3(dc.x, y0 + 3.9f, dc.y), vec3(dh.x + 0.1f, 0.25f, dh.y + 0.1f), rgb(0x30c0c0), MatParams(MAT_NEON, 0, 0, 9));
    // roof sign
    { b.c.main.addBox(vec3(dc.x, y0 + 5.6f, dc.y), vec3(4.5f, 1.1f, 0.2f), rgb(0x14202c), MatParams(MAT_PAINT)); const Wall w = wallOf({dc.x - 4.5f, dc.y - 0.2f}, {dc.x + 4.5f, dc.y + 0.2f}, y0 + 4.5f, 0);
      letters(b.c.main, w, "STARLITE", 4.5f, 1.02f, 0.04f, 0.86f, rgb(0xff3060), MatParams(MAT_NEON, 0, 0, 4)); letters(b.c.main, w, "DINER  OPEN 24 HOURS", 4.5f, 0.36f, 0.04f, 0.36f, rgb(0x50e8e8), MatParams(MAT_NEON, 0, 0, 9)); for (float v : {0.10f, 2.08f}) w.box(b.c.main, 4.5f, v, 0.03f, 4.4f, 0.04f, 0.03f, rgb(0xff3060), MatParams(MAT_NEON, 0, 0, 4)); }
    for (float sx : {-3.f, 3.f}) b.c.detail.addBox(vec3(dc.x + sx, y0 + 4.6f, dc.y), vec3(0.1f, 0.4f, 0.1f), rgb(0x606060), MatParams());
    if (z.x - dz.x > 12.f) buildParkingLot(b, vec2(dz.x + 2.f, a.y + 2.f), vec2(z.x - 1.f, z.y - 1.f));
    solid(b, vec3(da.x + 1.f, y0 + 0.75f, da.y - 2.f), vec3(1.6f, 0.75f, 0.9f), rgb(0x3a5a8a), MatParams(MAT_PAINT)); // dumpster
    lm.spots.push_back(vec3(dc.x, y0, dz.y + 2.f));
    lm.spots.push_back(vec3(da.x + 3.f, y0, da.y - 2.f));
    lm.spots.push_back(vec3(dz.x + 6.f, y0, dc.y));
    lm.pos = vec3(dc.x, y0, dz.y + 1.5f);
}

void placeNightclub(BuildCtx& b, vec2 a, vec2 z, Landmark& lm) {
    float y0 = b.y + 0.15f;
    vec2 ca(a.x + 1, a.y + 1), cz(z.x - 1, z.y - 4);
    vec2 c = (ca + cz) * 0.5f, h = (cz - ca) * 0.5f;
    float H = 12.f;
    b.c.main.addBoxSides(vec3(c.x, y0 + H * 0.5f, c.y), vec3(h.x, H * 0.5f, h.y), rgb(0x1e1c26), MatParams(MAT_PAINT), rgb(0x2a2830), MatParams(MAT_ROOF));
    b.c.farMesh.addBox(vec3(c.x, y0 + H * 0.5f, c.y), vec3(h.x, H * 0.5f, h.y), rgb(0x1e1c26), MatParams());
    addCollisionBox(b.c, vec3(c.x, y0 + H * 0.5f, c.y), vec3(h.x, H * 0.5f, h.y));
    b.g.footprints.push_back({c, h, rgb(0x3a2a50)});
    // vertical neon strips on the street face and bands round the top
    int k = 0;
    for (float x = ca.x + 2.f; x < cz.x - 1.f; x += 3.f, k++)
        b.c.detail.addBox(vec3(x, y0 + H * 0.55f, cz.y + 0.08f), vec3(0.12f, H * 0.4f, 0.06f), rgb(PAL_NEON[k % 6]), MatParams(MAT_NEON, 0, 0, (uint8_t)k));
    b.c.detail.addBox(vec3(c.x, y0 + H - 0.6f, c.y), vec3(h.x + 0.08f, 0.3f, h.y + 0.08f), rgb(0xb040ff), MatParams(MAT_NEON, 0, 0, 1));
    { b.c.main.addBox(vec3(c.x, y0 + H + 2.2f, cz.y - 1.f), vec3(6.f, 1.6f, 0.25f), rgb(0x120c1c), MatParams(MAT_PAINT)); const Wall w = wallOf({c.x - 6.f, cz.y - 1.25f}, {c.x + 6.f, cz.y - 0.75f}, y0 + H + 0.6f, 0);
      letters(b.c.main, w, "CLUB NEON", 6.f, 0.92f, 0.05f, 1.42f, rgb(0xff2a8a), MatParams(MAT_NEON, 0, 0, 6)); for (float v : {0.14f, 3.06f}) w.box(b.c.main, 6.f, v, 0.04f, 5.85f, 0.06f, 0.04f, rgb(0x00e5ff), MatParams(MAT_NEON, 0, 0, 1)); }
    // entrance canopy and the velvet rope
    b.c.detail.addBox(vec3(c.x, y0 + 3.4f, cz.y + 1.5f), vec3(3.f, 0.12f, 1.5f), rgb(0x101014), MatParams());
    b.c.detail.addBox(vec3(c.x, y0 + 3.3f, cz.y + 1.5f), vec3(2.8f, 0.02f, 1.3f), rgb(0xffd0f0), MatParams(MAT_EMISSIVE, 2));
    for (float x = -4.f; x <= 4.f; x += 2.f) b.c.detail.addCylinder(vec3(c.x + x + (x >= 0 ? 3.f : -3.f) * 0.f, y0, cz.y + 3.2f), 0.06f, 0.95f, 6, rgb(0xd0b040), MatParams(MAT_PAINT));
    b.c.detail.addBox(vec3(c.x, y0 + 0.8f, cz.y + 3.2f), vec3(4.f, 0.04f, 0.04f), rgb(0xa01020), MatParams());
    // side alley: dumpsters and crates
    solid(b, vec3(cz.x - 2.f, y0 + 0.75f, cz.y + 2.f), vec3(1.6f, 0.75f, 0.9f), rgb(0x2e5a3a), MatParams(MAT_PAINT));
    solid(b, vec3(ca.x + 2.f, y0 + 0.6f, cz.y + 2.f), vec3(0.6f, 0.6f, 0.6f), rgb(0x8a6a40), MatParams());
    lm.spots.push_back(vec3(c.x - 2.f, y0, cz.y + 2.f));
    lm.spots.push_back(vec3(c.x + 2.f, y0, cz.y + 2.f));
    lm.spots.push_back(vec3(cz.x - 2.f, y0, cz.y + 3.5f));
    lm.spots.push_back(vec3(ca.x + 2.f, y0, cz.y + 3.5f));
    lm.pos = vec3(c.x, y0, cz.y + 2.5f);
}

void placeMotel(BuildCtx& b, vec2 a, vec2 z, Landmark& lm) {
    float y0 = b.y + 0.15f, H = 6.6f;
    vec3 col = pick(b.r, PAL_PASTEL);
    // L of rooms: a long wing at the back, a short one on the left, parking in the courtyard
    vec2 wings[2][2] = {{{a.x + 1, a.y + 1}, {z.x - 1, a.y + 9}}, {{a.x + 1, a.y + 9}, {a.x + 9, z.y - 6}}};
    for (int w = 0; w < 2; w++) {
        vec2 wa = wings[w][0], wz = wings[w][1];
        vec2 c = (wa + wz) * 0.5f, h = (wz - wa) * 0.5f;
        b.c.main.addBoxSides(vec3(c.x, y0 + H * 0.5f, c.y), vec3(h.x, H * 0.5f, h.y), col, MatParams(MAT_DEFAULT), rgb(0xb07050), MatParams(MAT_ROOF));
        b.c.farMesh.addBox(vec3(c.x, y0 + H * 0.5f, c.y), vec3(h.x, H * 0.5f, h.y), col, MatParams());
        addCollisionBox(b.c, vec3(c.x, y0 + H * 0.5f, c.y), vec3(h.x, H * 0.5f, h.y));
        b.g.footprints.push_back({c, h, col});
        // doors on both floors facing the courtyard, walkway and rail upstairs
        bool alongX = w == 0;
        float len = alongX ? wz.x - wa.x : wz.y - wa.y;
        const Wall W = wallOf(wa, wz, y0, alongX ? 0 : 2);
        const MatParams paint(MAT_PAINT), plain, lit(MAT_EMISSIVE, 2);
        const vec3 frame = rgb(0xe8e2d4), door = glm::mix(col * 0.32f, rgb(0x2a5a60), 0.5f), base = col * 0.62f;
        static const uint32_t DRAPE[] = {0xb8a888, 0x9a5a48, 0x6a7a80, 0xc8b070};
        W.box(b.c.detail, len * 0.5f, 0.45f, 0.03f, len * 0.5f, 0.45f, 0.03f, base, plain); // a darker band along the foot of the wall
        int room = 0;
        for (float t = 2.f; t < len - 1.f; t += 4.f, room++)
            for (int fl = 0; fl < 2; fl++) {
                const float u = alongX ? t : len - t, v = fl * 3.3f;
                const uint32_t h = (uint32_t)(room * 73 + fl * 151 + w * 37) * 2654435761u >> 8; // no two rooms alike, and none of the town's own dice
                const bool on = h % 5 == 0;
                // the door: frame, two panels, handle, number, lamp, mat
                W.box(b.c.detail, u, v + 1.1f, 0.04f, 0.60f, 1.14f, 0.05f, frame, plain);
                W.box(b.c.detail, u, v + 1.07f, 0.06f, 0.48f, 1.05f, 0.05f, door, paint);
                for (float q : {0.60f, 1.35f}) W.box(b.c.trim, u, v + q, 0.115f, 0.33f, 0.28f, 0.012f, door * 0.75f, paint);
                W.box(b.c.trim, u + 0.38f, v + 1.0f, 0.15f, 0.035f, 0.07f, 0.04f, rgb(0xc8b468), paint);
                char no[8]; snprintf(no, sizeof(no), "%d", (fl + 1) * 100 + (w ? 20 : 1) + room);
                letters(b.c.trim, W, no, u, v + 1.72f, 0.125f, 0.17f, rgb(0xe8d9a0), paint);
                W.box(b.c.trim, u - 0.85f, v + 2.05f, 0.09f, 0.07f, 0.13f, 0.07f, rgb(0xffd9a0), lit);
                if (fl == 0) W.box(b.c.trim, u, 0.015f, 0.55f, 0.45f, 0.012f, 0.28f, rgb(0x4a4238), plain);
                if (u + 2.95f < len) { // the window, its curtains and the air conditioner under it
                    const float wu = u + 1.95f;
                    if (fl == 0 && (room % 6) == 2) { // drinks and ice instead of the ground floor window
                        for (int k = 0; k < 2; k++) {
                            const float mu = wu - 0.55f + k * 1.1f; const vec3 mc = k ? rgb(0xdfe6ea) : rgb(0xc02a2a);
                            W.box(b.c.main, mu, 0.92f, 0.42f, 0.46f, 0.92f, 0.38f, mc, paint);
                            W.box(b.c.detail, mu - 0.06f, 1.15f, 0.81f, 0.32f, 0.52f, 0.02f, k ? rgb(0x9fd8ff) : rgb(0xffe0c0), MatParams(MAT_EMISSIVE, 1));
                            letters(b.c.trim, W, k ? "ICE" : "COLD", mu, 1.68f, 0.82f, 0.13f, k ? rgb(0x2a5aa0) : rgb(0xffffff), paint);
                            addCollisionBox(b.c, W.at(mu, 0.92f, 0.42f), alongX ? vec3(0.46f, 0.92f, 0.38f) : vec3(0.38f, 0.92f, 0.46f));
                        }
                        continue;
                    }
                    W.box(b.c.detail, wu, v + 1.5f, 0.04f, 0.92f, 0.68f, 0.05f, frame, plain);
                    W.box(b.c.detail, wu, v + 1.5f, 0.06f, 0.84f, 0.60f, 0.035f, on ? rgb(0xffd8a0) : rgb(0x20282e), on ? MatParams(MAT_EMISSIVE, 1) : MatParams(MAT_GLASS));
                    const float shut = 0.16f + 0.26f * ((h >> 5) % 4) / 3.f; const vec3 drape = rgb(DRAPE[(h >> 9) % 4]);
                    for (float sg : {-1.f, 1.f}) W.box(b.c.detail, wu + sg * (0.84f - shut), v + 1.5f, 0.09f, shut, 0.60f, 0.012f, drape, plain);
                    W.box(b.c.trim, wu, v + 1.5f, 0.105f, 0.02f, 0.60f, 0.012f, frame, plain);
                    W.box(b.c.detail, wu, v + 0.48f, 0.18f, 0.42f, 0.24f, 0.17f, rgb(0xb8b4a8), plain);
                    for (int k = 0; k < 4; k++) W.box(b.c.trim, wu, v + 0.34f + k * 0.09f, 0.355f, 0.35f, 0.018f, 0.008f, rgb(0x55534c), plain);
                    W.box(b.c.trim, wu + 0.1f, v + 0.12f, 0.03f, 0.05f, 0.14f, 0.004f, col * 0.45f, plain); // it drips
                }
                if (fl == 0) { const vec3 p = W.at(u, 0, 0); lm.spots.push_back(alongX ? vec3(p.x + 1.2f, y0, wz.y + 1.2f) : vec3(wz.x + 1.2f, y0, p.z + 1.2f)); }
                // out in front: posts under the walkway, and here and there a planter or a bin
                if (fl == 0) {
                    W.box(b.c.detail, u - 1.4f, 1.6f, 1.5f, 0.05f, 1.6f, 0.05f, rgb(0xe4e0d6), paint);
                    for (int k = 0; k < 8; k++) if (float q = u - 1.9f + k * 0.5f; q > 0.05f && q < len - 0.05f) W.box(b.c.trim, q, 3.75f, 1.55f, 0.015f, 0.45f, 0.015f, rgb(0xf0f0f0), paint);
                    if (room % 3 == 1 && u > 3.f && u < len - 3.f) {
                        const vec3 half = alongX ? vec3(1.25f, 0.42f, 0.42f) : vec3(0.42f, 0.42f, 1.25f), at = W.at(u - 0.2f, 0.42f, 3.1f);
                        solid(b, at, half, rgb(0x9a5a42), plain);
                        for (int k = 0; k < 5; k++) { const vec3 q = W.at(u - 1.15f + k * 0.48f, 0.98f + 0.07f * ((h >> k) & 1), 3.1f); b.c.detail.addBox(q, vec3(0.27f, 0.24f + 0.03f * (k % 2), 0.27f), rgb(k % 2 ? 0x3f6a34 : 0x4d7a3a), MatParams(MAT_FOLIAGE)); }
                    } else if (room % 3 == 2) {
                        const vec3 at = W.at(u - 0.95f, 0.f, 1.95f);
                        b.c.detail.addCylinder(at, 0.27f, 0.85f, 10, rgb(0x3e5148), paint); b.c.detail.addCylinder(at + vec3(0, 0.85f, 0), 0.29f, 0.06f, 10, rgb(0x2a2c2e), paint);
                    }
                }
            }
        // up to the first floor at the free end
        for (int k = 0; k < 11 && !alongX; k++) W.box(b.c.detail, 1.4f + k * 0.3f, 0.15f + k * 0.3f, 2.3f, 0.17f, 0.05f, 0.6f, rgb(0xc8c4ba), plain);
        W.box(b.c.detail, len * 0.5f, H - 0.12f, 0.35f, len * 0.5f, 0.12f, 0.35f, frame, plain); // eaves
        // the sides nobody rents: small high windows of the bathrooms, a pipe down from the gutter, a stripe round it all
        for (int side = 0; side < 4; side++) { if (side == (alongX ? 0 : 2) || (!alongX && side == 1)) continue; const Wall o = wallOf(wa, wz, y0, side); const vec3 stripe = glm::mix(col, rgb(0xfff4e0), 0.75f);
            o.box(b.c.detail, o.len * 0.5f, 0.45f, 0.03f, o.len * 0.5f, 0.45f, 0.03f, base, plain); o.box(b.c.detail, o.len * 0.5f, 3.25f, 0.03f, o.len * 0.5f, 0.11f, 0.03f, stripe, plain); o.box(b.c.detail, o.len * 0.5f, H - 0.14f, 0.05f, o.len * 0.5f, 0.14f, 0.06f, frame, plain);
            const bool end = o.len < 10.f; int k = 0;
            for (float u = end ? o.len * 0.5f : 2.2f; u < o.len - 1.f; u += 4.f, k++) for (int fl = 0; fl < 2; fl++) { const float v = fl * 3.3f + 2.15f; if (end && side == 0) break;
                o.box(b.c.detail, u, v, 0.03f, 0.48f, 0.36f, 0.05f, frame, plain); o.box(b.c.detail, u, v, 0.05f, 0.40f, 0.28f, 0.045f, (k * 5 + fl * 3 + side) % 7 == 0 ? rgb(0xffe0b0) : rgb(0x5a6a70), (k * 5 + fl * 3 + side) % 7 == 0 ? MatParams(MAT_EMISSIVE, 1) : MatParams(MAT_GLASS)); o.box(b.c.detail, u, v - 0.40f, 0.09f, 0.52f, 0.04f, 0.07f, frame, plain);
                if (fl == 0 && k % 3 == 1) { o.box(b.c.detail, u + 1.3f, 0.95f, 0.16f, 0.34f, 0.28f, 0.15f, rgb(0xb8b4a8), plain); o.box(b.c.trim, u + 1.3f, 0.95f, 0.32f, 0.27f, 0.21f, 0.01f, rgb(0x55534c), plain); } // a fan
                if (fl == 0 && k % 2 == 0) o.box(b.c.detail, std::min(u + 2.f, o.len - 0.2f), H * 0.5f, 0.08f, 0.05f, H * 0.5f, 0.05f, col * 0.8f, paint); }
            if (end && side == 0) { letters(b.c.detail, o, "MOTEL", o.len * 0.5f, 4.35f, 0.03f, 0.95f, rgb(0xf08a4a), plain); letters(b.c.detail, o, "CABLE TV   A/C", o.len * 0.5f, 2.0f, 0.03f, 0.42f, stripe, plain); } }
        vec3 wc = alongX ? vec3(c.x, y0 + 3.2f, wz.y + 0.8f) : vec3(wz.x + 0.8f, y0 + 3.2f, c.y);
        vec3 wh = alongX ? vec3(h.x, 0.1f, 0.8f) : vec3(0.8f, 0.1f, h.y);
        b.c.detail.addBox(wc, wh, rgb(0xd8d4cc), MatParams());
        b.c.detail.addBox(wc + (alongX ? vec3(0, 0.55f, 0.75f) : vec3(0.75f, 0.55f, 0)), alongX ? vec3(h.x, 0.04f, 0.04f) : vec3(0.04f, 0.04f, h.y), rgb(0xf0f0f0), MatParams(MAT_PAINT));
    }
    // courtyard lot
    vec2 la(a.x + 11, a.y + 11), lz(z.x - 1, z.y - 2);
    if (lz.x - la.x > 8 && lz.y - la.y > 8) buildParkingLot(b, la, lz, 3);
    for (float cz : {2.2f, 5.4f, 8.6f}) placeCharger(b, vec3(z.x - 0.5f, y0, la.y + cz), -1.f);
    // pole sign
    vec3 pole(z.x - 2.f, y0, z.y - 1.5f);
    b.c.main.addCylinder(pole, 0.3f, 9.f, 6, rgb(0x707478), MatParams());
    addCollisionBox(b.c, pole + vec3(0, 4.5f, 0), vec3(0.3f, 4.5f, 0.3f));
    b.c.main.addBox(pole + vec3(0, 10.2f, 0), vec3(2.4f, 1.3f, 0.26f), rgb(0x14342c), MatParams(MAT_PAINT));
    b.c.main.addBox(pole + vec3(0, 8.3f, 0), vec3(1.8f, 0.4f, 0.2f), rgb(0x2a1418), MatParams(MAT_PAINT));
    for (int side = 0; side < 2; side++) {
        const Wall W = wallOf(vec2(pole.x - 2.4f, pole.z - 0.26f), vec2(pole.x + 2.4f, pole.z + 0.26f), y0, side);
        letters(b.c.main, W, "PALM COURT", 2.4f, 10.45f, 0.05f, 0.62f, rgb(0x39ff88), MatParams(MAT_NEON, 0, 0, 7));
        letters(b.c.main, W, "MOTEL", 2.4f, 9.25f, 0.05f, 0.85f, rgb(0xffd070), MatParams(MAT_NEON, 0, 0, 7));
        letters(b.c.main, W, "VACANCY", 2.4f, 8.1f, -0.01f, 0.42f, rgb(0xff3355), MatParams(MAT_NEON, 0, 0, 2));
    }
    lm.pos = vec3((la.x + lz.x) * 0.5f, y0, z.y - 1.f);
}

void placeBank(BuildCtx& b, vec2 a, vec2 z, Landmark& lm) {
    float y0 = b.y + 0.15f;
    vec2 ba(a.x + 2, a.y + 1), bz(z.x - 2, z.y - 7);
    vec2 c = (ba + bz) * 0.5f;
    float top = facadeBox(b, ba, bz, y0, 18.f, rgb(0xd8d0bc), 1, (uint8_t)b.r.next());
    // portico: columns, entablature, pediment, steps
    float px0 = c.x - 9.f, px1 = c.x + 9.f;
    for (float x = px0; x <= px1 + 0.1f; x += 3.6f) {
        b.c.main.addCylinder(vec3(x, y0 + 0.6f, bz.y + 3.2f), 0.55f, 8.4f, 10, rgb(0xeae4d4), MatParams());
        addCollisionBox(b.c, vec3(x, y0 + 4.8f, bz.y + 3.2f), vec3(0.55f, 4.2f, 0.55f));
    }
    b.c.main.addBox(vec3(c.x, y0 + 9.6f, bz.y + 2.f), vec3(10.f, 0.6f, 2.f), rgb(0xe4dccb), MatParams());
    b.c.main.addPrism(vec3(c.x, y0 + 10.2f, bz.y + 2.f), 10.f, 2.f, 2.2f, 0.f, 2.f, 0, rgb(0xe4dccb), MatParams());
    for (int s = 0; s < 3; s++) b.c.main.addBox(vec3(c.x, y0 + 0.1f + s * 0.2f, bz.y + 4.6f - s * 0.6f), vec3(10.5f - s * 0.3f, 0.1f, 1.f + s * 0.6f - 0.6f * s + 0.6f), rgb(0xcfc8b8), MatParams());
    b.c.detail.addBox(vec3(c.x, top - 2.5f, bz.y + 0.12f), vec3(5.f, 0.7f, 0.1f), rgb(0xffd040), MatParams(MAT_NEON, 0, 0, 2));
    // bollards (cover) along the kerb
    for (float x = ba.x + 1.f; x < bz.x; x += 3.f) solid(b, vec3(x, y0 + 0.45f, z.y - 1.f), vec3(0.3f, 0.45f, 0.3f), rgb(0x505458), MatParams());
    lm.spots.push_back(vec3(c.x - 6.f, y0, bz.y + 5.f));
    lm.spots.push_back(vec3(c.x + 6.f, y0, bz.y + 5.f));
    lm.spots.push_back(vec3(c.x, y0, bz.y + 1.f));
    lm.pos = vec3(c.x, y0, bz.y + 5.6f);
}

void addCrane(BuildCtx& b, vec2 p, float H, float jibYaw, vec3 col) {
    float y0 = b.y + 0.15f;
    b.c.main.addBox(vec3(p.x, y0 + H * 0.5f, p.y), vec3(0.8f, H * 0.5f, 0.8f), col, MatParams(MAT_PAINT));
    b.c.farMesh.addBox(vec3(p.x, y0 + H * 0.5f, p.y), vec3(0.8f, H * 0.5f, 0.8f), col, MatParams());
    addCollisionBox(b.c, vec3(p.x, y0 + H * 0.5f, p.y), vec3(0.8f, H * 0.5f, 0.8f));
    vec2 d(std::sin(jibYaw), std::cos(jibYaw));
    vec2 jc = p + d * 14.f;
    b.c.main.addBox(vec3(jc.x, y0 + H + 0.6f, jc.y), vec3(0.6f, 0.6f, 20.f), col, MatParams(MAT_PAINT), jibYaw);
    b.c.farMesh.addBox(vec3(jc.x, y0 + H + 0.6f, jc.y), vec3(0.6f, 0.6f, 20.f), col, MatParams(), jibYaw);
    vec2 cw = p - d * 7.f;
    b.c.main.addBox(vec3(cw.x, y0 + H + 0.2f, cw.y), vec3(1.4f, 1.f, 2.f), rgb(0x606468), MatParams(), jibYaw);
    b.c.main.addBox(vec3(p.x, y0 + H - 1.2f, p.y), vec3(1.1f, 1.f, 1.1f), rgb(0xe8e8e0), MatParams(MAT_PAINT)); // cab
    b.c.main.addBox(vec3(p.x, y0 + H + 4.f, p.y), vec3(0.4f, 3.f, 0.4f), col, MatParams(MAT_PAINT));
    vec2 hk = p + d * 22.f;
    b.c.detail.addBox(vec3(hk.x, y0 + H - 6.f, hk.y), vec3(0.03f, 6.4f, 0.03f), rgb(0x202020), MatParams());
    b.c.detail.addBox(vec3(p.x, y0 + H + 7.1f, p.y), vec3(0.2f), rgb(0xff2020), MatParams(MAT_EMISSIVE, 2));
}

void placeConstruction(BuildCtx& b, vec2 a, vec2 z, Landmark& lm) {
    float y0 = b.y + 0.15f;
    b.c.main.addQuad(vec3(a.x, y0 + 0.01f, z.y), vec3(z.x, y0 + 0.01f, z.y), vec3(z.x, y0 + 0.01f, a.y), vec3(a.x, y0 + 0.01f, a.y), rgb(0x8a7458), MatParams(MAT_TERRAIN));
    // hoarding round the site with a gate on the street side
    vec2 c = (a + z) * 0.5f;
    vec3 fence = rgb(0x2a5a8a);
    float gate = 5.f; const auto at = [&](float x, float q) { return vec3(x, y0, q); };
    hoarding(b.c, at(a.x, a.y), at(z.x, a.y), 2.4f, fence); hoarding(b.c, at(a.x, a.y), at(a.x, z.y), 2.4f, fence); hoarding(b.c, at(z.x, a.y), at(z.x, z.y), 2.4f, fence);
    hoarding(b.c, at(a.x, z.y), at(c.x - gate, z.y), 2.4f, fence); hoarding(b.c, at(c.x + gate, z.y), at(z.x, z.y), 2.4f, fence);
    // concrete skeleton: columns and floor slabs, the top storeys unfinished
    vec2 sa(a.x + 3, a.y + 3), sz(std::min(z.x - 3.f, a.x + 27.f), std::min(c.y + 2.f, a.y + 21.f));
    int floors = 7;
    float fh = 3.6f;
    for (float x = sa.x; x <= sz.x + 0.1f; x += 6.f)
        for (float zz = sa.y; zz <= sz.y + 0.1f; zz += 6.f) {
            int colTop = (x > sa.x + 10.f && zz > sa.y + 8.f) ? floors - 2 : floors;
            float hh = colTop * fh;
            b.c.main.addBox(vec3(x, y0 + hh * 0.5f, zz), vec3(0.3f, hh * 0.5f, 0.3f), rgb(0xa8a6a0), MatParams());
            addCollisionBox(b.c, vec3(x, y0 + hh * 0.5f, zz), vec3(0.3f, hh * 0.5f, 0.3f));
        }
    vec2 sc = (sa + sz) * 0.5f, shh = (sz - sa) * 0.5f + vec2(0.6f);
    for (int f = 1; f < floors; f++) {
        float yy = y0 + f * fh;
        vec2 h2 = f >= floors - 2 ? vec2(shh.x, shh.y * 0.55f) : shh;
        vec2 c2 = f >= floors - 2 ? vec2(sc.x, sa.y - 0.6f + h2.y) : sc;
        b.c.main.addBox(vec3(c2.x, yy, c2.y), vec3(h2.x, 0.15f, h2.y), rgb(0xb8b6b0), MatParams(), 0, true);
        b.c.farMesh.addBox(vec3(c2.x, yy, c2.y), vec3(h2.x, 0.15f, h2.y), rgb(0xb8b6b0), MatParams());
        addCollisionBox(b.c, vec3(c2.x, yy, c2.y), vec3(h2.x, 0.15f, h2.y));
    }
    b.g.footprints.push_back({sc, shh, rgb(0xb8b6b0)});
    addCrane(b, vec2(sz.x + 5.f, sa.y + 2.f), 42.f, 0.6f, rgb(0xf0c020));
    // site office, materials, pipes: the cover a gunfight needs
    solid(b, vec3(z.x - 5.f, y0 + 1.4f, a.y + 4.f), vec3(3.f, 1.4f, 1.3f), rgb(0xe8e0c8), MatParams(MAT_PAINT), true);
    for (int i = 0; i < 7; i++) {
        vec2 p(b.r.range(a.x + 4, z.x - 4), b.r.range(c.y + 3, z.y - 5));
        if (std::fabs(p.x - c.x) < gate + 1.f && p.y > z.y - 9.f) continue;
        bool pallets = b.r.chance(0.5f);
        vec3 h = pallets ? vec3(0.9f, b.r.range(0.4f, 0.8f), 0.7f) : vec3(2.2f, 0.45f, 0.45f);
        solid(b, vec3(p.x, y0 + h.y, p.y), h, pallets ? rgb(0x9a7a4a) : rgb(0x606870), MatParams());
        lm.spots.push_back(vec3(p.x, y0, p.y + 1.5f));
    }
    lm.spots.push_back(vec3(z.x - 5.f, y0, a.y + 6.5f));
    lm.spots.push_back(vec3(sc.x, y0, sc.y));
    lm.spots.push_back(vec3(sa.x + 3.f, y0, sz.y + 3.f));
    askEntrance(b, {{{c.x, z.y}, {0, 1}}}, 8.f, rgb(0x6a5f50));
    lm.pos = vec3(c.x, y0, z.y - 2.f);
}

void placeDocks(BuildCtx& b, vec2 a, vec2 z, Landmark& lm) {
    float y0 = b.y + 0.15f;
    b.c.main.addQuad(vec3(a.x, y0 + 0.01f, z.y), vec3(z.x, y0 + 0.01f, z.y), vec3(z.x, y0 + 0.01f, a.y), vec3(a.x, y0 + 0.01f, a.y), rgb(0x8c8a84), MatParams(MAT_ROAD, 0, 3, 0));
    vec2 c = (a + z) * 0.5f;
    // container stacks in rows with lanes between them
    vec3 cols[6] = {rgb(0xb03a2e), rgb(0x2e6db0), rgb(0x2eb05a), rgb(0xd0a020), rgb(0x8a8f94), rgb(0xe07030)};
    for (float zz = a.y + 3.f; zz < c.y + 2.f; zz += 7.f)
        for (float x = a.x + 4.f; x < z.x - 7.f; x += 7.f) {
            if (b.r.chance(0.25f)) continue;
            int stack = b.r.irange(1, 3);
            for (int s = 0; s < stack; s++) solid(b, vec3(x + 3.f, y0 + 1.3f + s * 2.6f, zz + 1.2f), vec3(3.f, 1.3f, 1.2f), cols[b.r.next() % 6], MatParams(MAT_PAINT), s == 0);
            lm.spots.push_back(vec3(x + 3.f, y0, zz + 3.6f));
        }
    // two gantry cranes straddling the rows
    for (float gx : {a.x + 9.f, z.x - 9.f}) {
        vec3 blue = rgb(0x2a5ab0);
        for (float lz : {a.y + 1.f, c.y + 3.f}) {
            solid(b, vec3(gx - 4.f, y0 + 11.f, lz), vec3(0.6f, 11.f, 0.6f), blue, MatParams(MAT_PAINT), true);
            solid(b, vec3(gx + 4.f, y0 + 11.f, lz), vec3(0.6f, 11.f, 0.6f), blue, MatParams(MAT_PAINT), true);
        }
        float zc = (a.y + 1.f + c.y + 3.f) * 0.5f, zh = (c.y + 3.f - a.y - 1.f) * 0.5f;
        b.c.main.addBox(vec3(gx - 4.f, y0 + 22.5f, zc), vec3(0.7f, 0.7f, zh + 0.6f), blue, MatParams(MAT_PAINT));
        b.c.main.addBox(vec3(gx + 4.f, y0 + 22.5f, zc), vec3(0.7f, 0.7f, zh + 0.6f), blue, MatParams(MAT_PAINT));
        b.c.main.addBox(vec3(gx, y0 + 23.5f, zc), vec3(4.6f, 0.5f, 1.6f), blue, MatParams(MAT_PAINT));
        b.c.main.addBox(vec3(gx, y0 + 21.8f, zc), vec3(1.2f, 1.f, 1.2f), rgb(0xe8e8e0), MatParams(MAT_PAINT));
        b.c.detail.addBox(vec3(gx, y0 + 24.2f, zc), vec3(0.2f), rgb(0xff2020), MatParams(MAT_EMISSIVE, 2));
    }
    // dock office and floodlights by the gate
    solid(b, vec3(z.x - 5.f, y0 + 1.6f, z.y - 5.f), vec3(3.f, 1.6f, 2.f), rgb(0xd8d0b0), MatParams(MAT_PAINT), true);
    for (float x : {a.x + 2.f, z.x - 2.f}) {
        b.c.main.addCylinder(vec3(x, y0, z.y - 2.f), 0.2f, 12.f, 6, rgb(0x707478), MatParams());
        b.c.detail.addBox(vec3(x, y0 + 12.2f, z.y - 2.f), vec3(0.8f, 0.3f, 0.4f), rgb(0xfff0d0), MatParams(MAT_EMISSIVE, 2));
    }
    lm.spots.push_back(vec3(z.x - 5.f, y0, z.y - 2.5f));
    lm.spots.push_back(vec3(c.x, y0, c.y + 6.f));
    for (float x = c.x - 8.f; x <= c.x + 8.f; x += 8.f) b.g.w.parking.push_back({vec3(x, b.y + 0.15f, z.y - 7.f), PI * 0.5f, b.d});
    askEntrance(b, {{{c.x, z.y}, {0, 1}}, {{c.x - 7.f, z.y}, {0, 1}}}, 8.f, rgb(0x6c6a66));
    lm.pos = vec3(c.x, y0, z.y - 2.f);
}

void placeMansion(BuildCtx& b, vec2 a, vec2 z, Landmark& lm) {
    float y0 = b.y + 0.15f;
    vec2 c = (a + z) * 0.5f;
    b.c.main.addQuad(vec3(a.x, y0 + 0.01f, z.y), vec3(z.x, y0 + 0.01f, z.y), vec3(z.x, y0 + 0.01f, a.y), vec3(a.x, y0 + 0.01f, a.y), rgb(0x567a36), MatParams(MAT_TERRAIN));
    b.c.lawns.push_back({a, z, y0 + 0.01f});
    // hedge wall with a gate
    vec3 hedge = rgb(0x4a6a34);
    float gate = 4.f;
    solid(b, vec3(c.x, y0 + 1.1f, a.y), vec3((z.x - a.x) * 0.5f, 1.1f, 0.5f), hedge, MatParams(MAT_FOLIAGE));
    solid(b, vec3(a.x, y0 + 1.1f, c.y), vec3(0.5f, 1.1f, (z.y - a.y) * 0.5f), hedge, MatParams(MAT_FOLIAGE));
    solid(b, vec3(z.x, y0 + 1.1f, c.y), vec3(0.5f, 1.1f, (z.y - a.y) * 0.5f), hedge, MatParams(MAT_FOLIAGE));
    solid(b, vec3((a.x + c.x - gate) * 0.5f, y0 + 1.1f, z.y), vec3((c.x - gate - a.x) * 0.5f, 1.1f, 0.5f), hedge, MatParams(MAT_FOLIAGE));
    solid(b, vec3((z.x + c.x + gate) * 0.5f, y0 + 1.1f, z.y), vec3((z.x - c.x - gate) * 0.5f, 1.1f, 0.5f), hedge, MatParams(MAT_FOLIAGE));
    // two-storey white villa, a wide ground floor and a narrower upper floor with a terrace
    vec2 va(a.x + 4, a.y + 3), vz(z.x - 4, a.y + 15);
    facadeBox(b, va, vz, y0, 4.2f, rgb(0xf6f2ea), 3, (uint8_t)b.r.next(), 0, 0xd8d0c0);
    facadeBox(b, va + vec2(4, 0), vz - vec2(8, 3), y0 + 4.2f, 3.8f, rgb(0xf6f2ea), 3, (uint8_t)b.r.next(), 4.2f, 0xd8d0c0);
    b.c.detail.addBox(vec3((va.x + vz.x) * 0.5f, y0 + 4.5f, vz.y + 0.05f), vec3((vz.x - va.x) * 0.5f, 0.3f, 0.06f), rgb(0xd8e8f0), MatParams(MAT_GLASS));
    // pool and loungers
    vec2 pc(c.x + 4.f, vz.y + 6.f);
    b.g.w.pools.push_back({pc.x,pc.y,5.4f,2.4f,y0+0.21f});
    b.c.main.addBox(vec3(pc.x, y0 + 0.1f, pc.y), vec3(6.f, 0.1f, 3.f), rgb(0xe8e4d8), MatParams());
    b.c.main.addBox(vec3(pc.x, y0 + 0.2f, pc.y), vec3(5.4f, 0.01f, 2.4f), rgb(0x30b8e8), MatParams(MAT_GLASS));
    for (float x = -4.f; x <= 4.f; x += 2.6f) b.c.detail.addBox(vec3(pc.x + x, y0 + 0.35f, pc.y - 4.f), vec3(0.4f, 0.12f, 1.f), rgb(0xffffff), MatParams());
    for (int i = 0; i < 6; i++) {
        vec3 p(b.r.range(a.x + 2.f, z.x - 2.f), y0, b.r.range(vz.y + 2.f, z.y - 3.f));
        if (std::fabs(p.x - pc.x) < 7.f && std::fabs(p.z - pc.y) < 4.f) continue;
        addPalm(b.c, p, b.r.range(7, 11), b.r);
        addCollisionBox(b.c, p + vec3(0, 2, 0), vec3(0.3f, 2, 0.3f));
    }
    // fountain at the drive, statues as cover
    b.c.main.addCylinder(vec3(c.x - 8.f, y0, z.y - 6.f), 1.8f, 0.7f, 12, rgb(0xe0dcd0), MatParams());
    addCollisionBox(b.c, vec3(c.x - 8.f, y0 + 0.35f, z.y - 6.f), vec3(1.6f, 0.35f, 1.6f));
    b.c.main.addCylinder(vec3(c.x - 8.f, y0 + 0.7f, z.y - 6.f), 0.3f, 1.4f, 8, rgb(0xe0dcd0), MatParams());
    lm.spots.push_back(vec3(c.x - 8.f, y0, z.y - 3.5f));
    lm.spots.push_back(vec3(pc.x - 7.f, y0, pc.y));
    lm.spots.push_back(vec3(pc.x + 7.f, y0, pc.y));
    lm.spots.push_back(vec3(va.x + 2.f, y0, vz.y + 1.5f));
    lm.spots.push_back(vec3(vz.x - 2.f, y0, vz.y + 1.5f));
    b.g.w.parking.push_back({vec3(c.x + 9.f, b.y + 0.15f, z.y - 6.f), 0.f, b.d});
    lm.pos = vec3(c.x, y0, z.y - 1.f);
}

#include "world/payday_shop.inl"

// The block landmarks above: true if t is one of them (it was built).
bool buildPlace(BuildCtx& b, vec2 a, vec2 z, LandmarkType t, Landmark& lm) {
    switch (t) {
    case LandmarkType::GasStation: placeGasStation(b, a, z, lm); return true;
    case LandmarkType::Diner: placeDiner(b, a, z, lm); return true;
    case LandmarkType::Nightclub: placeNightclub(b, a, z, lm); return true;
    case LandmarkType::Motel: placeMotel(b, a, z, lm); return true;
    case LandmarkType::Bank: placeBank(b, a, z, lm); return true;
    case LandmarkType::Construction: placeConstruction(b, a, z, lm); return true;
    case LandmarkType::Docks: placeDocks(b, a, z, lm); return true;
    case LandmarkType::Mansion: placeMansion(b, a, z, lm); return true;
    case LandmarkType::Payday: placePayday(b, a, z, lm); return true;
    default: return false;
    }
}

const char* const GARAGE_NAMES[] = {"Fresh Coat Auto", "Apex Motorworks", "Afterglow Customs", "Low Tide Salvage"}; // the catalogue in data/garages.json says the same
void buildLandmark(BuildCtx& b, vec2 mn, vec2 mx, LandmarkType t, vec2& outMn, vec2& outMx, int kind = 0, const char* title = nullptr) {
    if (t >= LandmarkType::GasStation) {
        // outdoor places fill more of the block, against the street (+z) edge
        bool big = t == LandmarkType::Construction || t == LandmarkType::Docks || t == LandmarkType::Mansion;
        vec2 h = glm::min((mx - mn) * 0.5f, big ? vec2(30, 26) : vec2(22, 17));
        vec2 c((mn.x + mx.x) * 0.5f, std::max((mn.y + mx.y) * 0.5f, mx.y - h.y));
        outMn = c - h; outMx = c + h;
        Landmark lm{t, LANDMARK_NAMES[(int)t], vec3(c.x, b.y + 0.2f, outMx.y), vec3(1)};
        static const uint32_t COL[] = {0xff4020, 0xff3060, 0xb040ff, 0x39ff88, 0xffd040, 0xf0c020, 0x2a8aff, 0xf6f2ea, 0xc0c0c0, 0x2fae6a};
        lm.color = rgb(COL[(int)t - (int)LandmarkType::GasStation]);
        lm.areaMn = outMn; lm.areaMx = outMx;
        buildPlace(b, outMn, outMx, t, lm);
        b.g.w.landmarks.push_back(lm);
        return;
    }
    if (t == LandmarkType::Safehouse) { // the house itself is placed by hand (data/map/port_solace.json): only its lot is kept free here
        const vec2 c((mn.x + mx.x) * 0.5f, mx.y - 11.f); outMn = c - vec2(13, 11); outMx = c + vec2(13, 11);
        Landmark lm{t, LANDMARK_NAMES[(int)t], vec3(c.x - 5.6f, b.y + 0.2f, c.y + 7.9f), rgb(0x40ffa0)}; b.g.w.landmarks.push_back(lm); if (getenv("BK_LOTS")) LOGI("safehouse lot %.2f %.2f %.2f", c.x, b.y + 0.15f, c.y); return;
    }
    vec3 sign;
    float hgt = 9;
    vec3 col = rgb(0xe8e4dc);
    switch (t) {
    case LandmarkType::Police: col = rgb(0x2f4a7a); sign = rgb(0x2060ff); hgt = 22; break;
    case LandmarkType::Fire: col = rgb(0xb03028); sign = rgb(0xff3010); hgt = 10; break;
    case LandmarkType::Hospital: col = rgb(0xf4f4f0); sign = rgb(0xff2020); hgt = 30; break;
    case LandmarkType::GunShop: col = rgb(0x5a5040); sign = rgb(0xff8a10); hgt = 7; break;
    case LandmarkType::Clothes: col = rgb(0xf0d0e0); sign = rgb(0xff40c0); hgt = 8; break;
    case LandmarkType::CarDealer: col = rgb(0xd8dde2); sign = rgb(0x30e0ff); hgt = 8; break;
    case LandmarkType::Garage: { static const uint32_t WALL[] = {0xc8c0a8, 0x3a4048, 0x4a3a5c, 0x7a5a44}, LIT[] = {0x40ff60, 0xff3a2a, 0xff40d0, 0xffa030}; col = rgb(WALL[kind]); sign = rgb(LIT[kind]); hgt = 7; break; }
    case LandmarkType::Bar: col = rgb(0x9a7a50); sign = rgb(0xffb030); hgt = 5; break;
    case LandmarkType::Store: col = kind == 1 ? rgb(0x38464c) : rgb(0xe8e2d4); sign = kind == 1 ? rgb(0x30d8e0) : rgb(0xff5030); hgt = 5; break;
    case LandmarkType::Barber: col = rgb(0xb8c4c8); sign = rgb(0xff4050); hgt = 5; break;
    case LandmarkType::Pharmacy: col = rgb(0xe8f0ea); sign = rgb(0x30e070); hgt = 5; break;
    case LandmarkType::Burger: col = rgb(0xf0d8a8); sign = rgb(0xffb820); hgt = 5; break;
    case LandmarkType::Sneakers: col = rgb(0x4a5058); sign = rgb(0x40b8ff); hgt = 5; break;
    case LandmarkType::Hats: col = rgb(0xe0b088); sign = rgb(0xffe060); hgt = 5; break;
    case LandmarkType::Tattoo: col = rgb(0x34303a); sign = rgb(0xb060ff); hgt = 5; break;
    case LandmarkType::Electronics: col = rgb(0x2b3038); sign = rgb(0x28d8c8); hgt = 5; break;
    case LandmarkType::Safehouse: col = rgb(0xf6e3a1); sign = rgb(0x40ffa0); hgt = 16; break;
    default: break;
    }
    // Sit against the +z (street) edge of the block so the entrance opens onto the sidewalk and road.
    bool small = t > LandmarkType::Bar && isShop(t);
    vec2 h = glm::min((mx - mn) * 0.5f, small ? vec2(t == LandmarkType::Barber || t == LandmarkType::Tattoo ? 6.5f : t == LandmarkType::Sneakers || t == LandmarkType::Hats ? 7.5f : 9.f, 10) : vec2(20, 16));
    if (t == LandmarkType::Garage) h = glm::min(h, vec2(10.5f, 9.5f)); // two bays and room to walk round a car
    vec2 c((mn.x + mx.x) * 0.5f, std::max((mn.y + mx.y) * 0.5f, mx.y - h.y - 3.f));
    vec2 a = c - h, z = c + h;
    outMn = a; outMx = z;
    bool walkIn = t == LandmarkType::GunShop || t == LandmarkType::Clothes || t == LandmarkType::Hospital ||
                  isShop(t) || t == LandmarkType::CarDealer || t == LandmarkType::Garage;
    float top;
    Interior interior{};
    if (walkIn) {
        if (hgt < 6.5f) hgt = 6.5f;
        const bool drive = t == LandmarkType::CarDealer || t == LandmarkType::Garage;
        float doorW = t == LandmarkType::Garage ? 7.2f : drive ? 6.5f : 2.6f;
        if (small) hgt = 5.2f;
        float ceil = small ? 3.6f : t == LandmarkType::Hospital ? 5.f : std::min(hgt - 0.3f, 5.f);
        vec3 inCol = t == LandmarkType::Hospital ? rgb(0xeef2f2) : (t == LandmarkType::Bar ? rgb(0x8a6a4a) : (t == LandmarkType::GunShop ? rgb(0xc8c0b0) : t == LandmarkType::Tattoo ? rgb(0x6a5a72) : t == LandmarkType::Burger ? rgb(0xf6dca0) : t == LandmarkType::Hats ? rgb(0xf0d0a4) : rgb(0xf2ece4)));
        vec3 floorCol = t == LandmarkType::Garage ? rgb(0x8d8f8e) : t == LandmarkType::Bar ? rgb(0x6a4a30) : (t == LandmarkType::GunShop ? rgb(0x7a7a78) : t == LandmarkType::Barber ? rgb(0x9a9c9e) : t == LandmarkType::Tattoo ? rgb(0x4a4248) : t == LandmarkType::Hats ? rgb(0xb08a60) : rgb(0xd8d4cc));
        interior = hollowShell(b, a, z, b.y + 0.15f, hgt, col, t == LandmarkType::Hospital ? 1 : 0, (uint8_t)b.r.next(), doorW,
                               t == LandmarkType::Garage ? 3.9f : drive ? 3.6f : 2.8f, ceil, inCol, floorCol,
                               t == LandmarkType::CarDealer ? 20.f : (t == LandmarkType::Hospital ? 18.f : 14.f));
        top = b.y + 0.15f + hgt;
    } else {
        top = facadeBox(b, a, z, b.y + 0.15f, hgt, col, t == LandmarkType::Hospital ? 1 : 0, (uint8_t)b.r.next());
    }
    if (t == LandmarkType::Garage || t == LandmarkType::CarDealer) askEntrance(b, {{{c.x, z.y}, {0, 1}}}, 7.2f);
    const bool gym = t == LandmarkType::Store && kind == 1;
    if (small) { // its name over the door, and windows either side
        Wall w = wallOf(a, z, b.y + 0.15f, 0);
        std::string name = title ? title : LANDMARK_NAMES[(int)t]; for (char& ch : name) ch = (char)toupper(ch);
        float cap = std::min(0.62f, w.len * 0.80f / (name.size() * 0.93f));
        w.box(b.c.front, w.len * 0.5f, 4.35f, 0.14f, w.len * 0.46f, 0.55f, 0.12f, rgb(0x1a1c20));
        letters(b.c.main, w, name.c_str(), w.len * 0.5f, 4.35f - cap * 0.5f, 0.275f, cap, sign, MatParams(MAT_NEON, 0, 0, 7));
        for (float u : {w.len * 0.21f, w.len * 0.79f}) {
            w.box(b.c.main, u, 1.75f, 0.03f, w.len * 0.17f + 0.08f, 1.23f, 0.03f, rgb(0x2a2c30), MatParams(MAT_PAINT));
            w.quad(b.c.main, u - w.len * 0.17f, u + w.len * 0.17f, 0.60f, 2.90f, 0.072f, rgb(0x3a4a52), MatParams(MAT_GLASS));
            w.box(b.c.trim, u, 2.45f, 0.09f, w.len * 0.12f, 0.05f, 0.012f, sign, MatParams(MAT_NEON, 0, 0, 7));
            letters(b.c.main, w, u < w.len * 0.5f ? "OPEN" : "24 HRS", u, 1.65f, 0.085f, 0.42f, sign, MatParams(MAT_NEON, 0, 0, 3));
        }
        if ((t == LandmarkType::Store && !gym) || t == LandmarkType::Sneakers || t == LandmarkType::Electronics) cashSign(b, w, w.len * 0.5f, 2.93f, 1.98f); // money in the till: worth robbing
    } else {
    // big emissive sign bars on all four faces near the top
    b.c.main.addBox(vec3(c.x, top - 1.2f, a.y - 0.15f), vec3(h.x * 0.6f, 0.07f, 0.12f), sign, MatParams(MAT_NEON, 0, 0, 7));
    if (t == LandmarkType::Garage) { // its name in lights
        Wall wl = wallOf(a, z, b.y + 0.15f, 0); std::string name = GARAGE_NAMES[kind]; for (char& ch : name) ch = (char)toupper(ch); const float cap = std::min(0.95f, wl.len * 0.82f / (name.size() * 0.93f));
        wl.box(b.c.front, wl.len * 0.5f, 5.75f, 0.14f, wl.len * 0.44f, 0.85f, 0.12f, rgb(0x16191c));
        wl.box(b.c.main, wl.len * 0.5f, 4.98f, 0.22f, wl.len * 0.44f, 0.03f, 0.03f, sign, MatParams(MAT_NEON, 0, 0, 7));
        letters(b.c.main, wl, name.c_str(), wl.len * 0.5f, 5.75f - cap * 0.5f, 0.275f, cap, sign, MatParams(MAT_NEON, 0, 0, 7));
    } else
    b.c.main.addBox(vec3(c.x, top - 1.2f, z.y + 0.15f), vec3(h.x * 0.6f, 0.07f, 0.12f), sign, MatParams(MAT_NEON, 0, 0, 7));
    b.c.main.addBox(vec3(a.x - 0.15f, top - 1.2f, c.y), vec3(0.12f, 0.07f, h.y * 0.6f), sign, MatParams(MAT_NEON, 0, 0, 7));
    b.c.main.addBox(vec3(z.x + 0.15f, top - 1.2f, c.y), vec3(0.12f, 0.07f, h.y * 0.6f), sign, MatParams(MAT_NEON, 0, 0, 7));
    }
    if (t == LandmarkType::Hospital) { // red cross on the roof
        b.c.main.addBox(vec3(c.x, top + 0.1f, c.y), vec3(4, 0.1f, 1.2f), sign, MatParams(MAT_NEON));
        b.c.main.addBox(vec3(c.x, top + 0.1f, c.y), vec3(1.2f, 0.1f, 4), sign, MatParams(MAT_NEON));
    }
    // door position: middle of the face nearest the block's south edge
    vec3 door(c.x, b.y + 0.2f, z.y + 1.5f);
    Landmark lm{t, title ? title : t == LandmarkType::Garage ? GARAGE_NAMES[kind] : LANDMARK_NAMES[(int)t], door, sign};
    lm.garage = kind;
    if (walkIn) {
        furnish(b, interior, t, lm);
        // awning over the entrance
        b.c.detail.addBox(vec3(c.x, b.y + 0.15f + (t == LandmarkType::CarDealer || t == LandmarkType::Garage ? 4.25f : 3.2f), z.y + 1.0f),
                          vec3(t == LandmarkType::CarDealer || t == LandmarkType::Garage ? 4.f : 2.f, 0.08f, 1.0f), sign * 0.7f + col * 0.3f, MatParams());
    }
    b.g.w.landmarks.push_back(lm);
}

#include "world/edits.inl"
// ------------------------------------------------------------------ blocks
void subdivide(Rng& r, vec2 mn, vec2 mx, float target, std::vector<std::pair<vec2, vec2>>& out, int depth = 0) {
    vec2 s = mx - mn;
    if ((s.x < target * 1.6f && s.y < target * 1.6f) || depth > 6) { out.push_back({mn, mx}); return; }
    float t = r.range(0.4f, 0.6f);
    if (s.x > s.y) {
        float x = mn.x + s.x * t;
        subdivide(r, mn, vec2(x, mx.y), target, out, depth + 1);
        subdivide(r, vec2(x, mn.y), mx, target, out, depth + 1);
    } else {
        float z = mn.y + s.y * t;
        subdivide(r, mn, vec2(mx.x, z), target, out, depth + 1);
        subdivide(r, vec2(mn.x, z), mx, target, out, depth + 1);
    }
}

// Sidewalk for a block a boulevard crosses: the rectangle minus the corridor band, as up to two convex polygons.
// Visual geometry is exact; collision uses 2 m strips (the curb step is too small to notice the stair).
void buildClippedSlab(Gen& g, ChunkData& ch, vec2 mn, vec2 mx, float y) {
    const Gen::Corridor& co = g.corridors[0];
    auto clip = [&](std::vector<vec2> poly, float sign) {
        // keep points with sign*dist >= roadHw (sidewalk starts at the boulevard's kerb)
        std::vector<vec2> out;
        auto f = [&](vec2 p) { return sign * g.corridorDist(p, co) - co.roadHw; };
        for (size_t i = 0; i < poly.size(); i++) {
            vec2 p = poly[i], q = poly[(i + 1) % poly.size()];
            float fp = f(p), fq = f(q);
            if (fp >= 0) out.push_back(p);
            if ((fp >= 0) != (fq >= 0)) out.push_back(p + (q - p) * (fp / (fp - fq)));
        }
        return out;
    };
    std::vector<vec2> rect = {mn, {mx.x, mn.y}, mx, {mn.x, mx.y}};
    vec3 top = rgb(0xc8c4bc), side = rgb(0xb0aca4);
    for (float sgn : {-1.f, 1.f}) {
        std::vector<vec2> poly = clip(rect, sgn);
        if (poly.size() < 3) continue;
        // top (fan); rect corners are CCW in x/z seen from below, so flip for an upward face
        MatParams sw(MAT_SIDEWALK);
        uint32_t c0 = ch.main.vertex(vec3(poly[0].x, y + 0.15f, poly[0].y), vec3(0, 1, 0), top, poly[0], sw);
        std::vector<uint32_t> ids{c0};
        for (size_t i = 1; i < poly.size(); i++) ids.push_back(ch.main.vertex(vec3(poly[i].x, y + 0.15f, poly[i].y), vec3(0, 1, 0), top, poly[i], sw));
        for (size_t i = 1; i + 1 < ids.size(); i++) ch.main.tri(ids[0], ids[i + 1], ids[i]);
        // curb faces
        for (size_t i = 0; i < poly.size(); i++) {
            vec2 p = poly[i], q = poly[(i + 1) % poly.size()];
            vec2 d = q - p; if (glm::length(d) < 0.01f) continue;
            vec2 nrm = glm::normalize(vec2(d.y, -d.x)); // outward for this winding
            vec3 n3(nrm.x, 0, nrm.y);
            uint32_t a0 = ch.main.vertex(vec3(p.x, y, p.y), n3, side, {0, 0}, MatParams(), 0.8f);
            uint32_t a1 = ch.main.vertex(vec3(q.x, y, q.y), n3, side, {1, 0}, MatParams(), 0.8f);
            uint32_t b1 = ch.main.vertex(vec3(q.x, y + 0.15f, q.y), n3, side, {1, 1}, MatParams());
            uint32_t b0 = ch.main.vertex(vec3(p.x, y + 0.15f, p.y), n3, side, {0, 1}, MatParams());
            ch.main.tri(a0, b1, a1); ch.main.tri(a0, b0, b1);
        }
        for (size_t i = 1; i + 1 < poly.size(); i++)
            ch.farMesh.tri(ch.farMesh.vertex(vec3(poly[0].x, y + 0.15f, poly[0].y), vec3(0, 1, 0), top, {}, sw),
                           ch.farMesh.vertex(vec3(poly[i + 1].x, y + 0.15f, poly[i + 1].y), vec3(0, 1, 0), top, {}, sw),
                           ch.farMesh.vertex(vec3(poly[i].x, y + 0.15f, poly[i].y), vec3(0, 1, 0), top, {}, sw));
    }
    // palms along the boulevard kerb
    {
        vec2 dir = glm::normalize(co.b - co.a);
        float t0 = std::ceil(glm::dot(mn - co.a, dir) / 16.f) * 16.f - 64.f;
        for (float t = std::max(t0, 16.f); t < std::min(t0 + 400.f, glm::length(co.b - co.a) - 8.f); t += 16.f) // no further than the street itself
            for (float sg : {-1.f, 1.f}) {
                vec2 p = co.a + dir * t + co.n * (sg * (co.roadHw + 1.6f));
                if (p.x < mn.x + 1.5f || p.x > mx.x - 1.5f || p.y < mn.y + 1.5f || p.y > mx.y - 1.5f) continue;
                Rng pr(hash2i((int)p.x, (int)p.y, 31));
                addPalm(ch, vec3(p.x, y + 0.15f, p.y), pr.range(8, 12), pr);
                ch.boxes.push_back({vec3(p.x, y + 2.15f, p.y), vec3(0.3f, 2, 0.3f)});
            }
    }
    // collision strips
    for (float x = mn.x; x < mx.x - 0.01f; x += 2.f) {
        float x1 = std::min(mx.x, x + 2.f), xc = (x + x1) * 0.5f;
        // z range of the band at this x (corridor normal must have a z component, i.e. the boulevard is not N–S)
        float lo = 1e9f, hi = -1e9f;
        for (float xs : {x, x1})
            for (float sg : {-1.f, 1.f}) {
                float zz = co.a.y + (sg * co.roadHw - (xs - co.a.x) * co.n.x) / co.n.y;
                lo = std::min(lo, zz); hi = std::max(hi, zz);
            }
        auto strip = [&](float z0, float z1) {
            if (z1 - z0 < 0.3f) return;
            ch.boxes.push_back({vec3(xc, y + 0.075f, (z0 + z1) * 0.5f), vec3((x1 - x) * 0.5f, 0.075f, (z1 - z0) * 0.5f)});
        };
        strip(mn.y, std::min(mx.y, lo));
        strip(std::max(mn.y, hi), mx.y);
    }
}

void buildBlock(Gen& g, Gen::Block& blk, int landmark) {
    vec2 mn = blk.mn, mx = blk.mx;
    vec2 c = (mn + mx) * 0.5f;
    ChunkData& ch = g.chunk(c);
    float y = blk.y;
    Rng r(hash2i((int)c.x, (int)c.y, 991));
    // Sidewalk slab with curb
    vec2 h = (mx - mn) * 0.5f;
    const bool driven = drawnRoom(g, mn, mx, true) < 0.f; // somebody drew a road through it
    if (driven && !blk.crossed) stripSlab(g, ch, mn, mx, y);
    else if (!blk.crossed) {
        g.slabs.push_back({&ch, mn, mx, y}); // laid by layEntrances, cut where there is a way in
        g.w.sidewalks.push_back({mn + vec2(2.f), mx - vec2(2.f), y + 0.15f, blk.d});
    } else {
        buildClippedSlab(g, ch, mn, mx, y);
    }

    BuildCtx b{g, ch, y, blk.d, r};
    vec2 imn = mn + vec2(4.f), imx = mx - vec2(4.f);
    b.imn = imn; b.imx = imx; b.open = blk.crossed;
    // Landmark blocks: the landmark sits in the middle (door faces +z); the rest of the block is filled normally.
    vec2 exMn(1e9f), exMx(-1e9f);
    if (landmark >= 0) {
        vec2 la, lz;
        buildLandmark(b, imn, imx, (LandmarkType)(landmark & 255), la, lz, landmark >> 8);
        { const Landmark& lm = g.w.landmarks.back(); const vec2 c2 = (la + lz) * 0.5f, h2 = (lz - la) * 0.5f; g.w.lots.push_back({vec3(c2.x, y + 4.f, c2.y), vec3(h2.x, 4.f, h2.y), lm.type == LandmarkType::Safehouse ? "" : "Place", true, false}); }
        exMn = la - vec2(4.f); exMx = vec2(lz.x + 4.f, imx.y + 1.f); // keep the forecourt in front of the door clear
        if ((LandmarkType)landmark == LandmarkType::CarDealer && lz.x + 18.f < imx.x) {
            buildParkingLot(b, vec2(lz.x + 4.f, imn.y + (imx.y - imn.y) * 0.4f), imx); // forecourt lot beside the showroom
            exMx.x = imx.x + 1.f;
        }
    }
    float target = 30;
    switch (blk.d) {
    case District::Downtown: target = 38; break;
    case District::Midtown: target = 28; break;
    case District::Residential: case District::Islet: target = 22; break;
    case District::Industrial: target = 45; break;
    case District::Beach: target = 26; break;
    case District::Brava: target = 24; break;
    case District::Meridian: target = 40; break;
    case District::Port: target = 42; break;
    default: break;
    }
    const auto& rules = builder::districtRules(int(blk.d));
    // whole-block parks now and then
    if (!rules.exclude.count("park") && landmark < 0 && !blk.crossed && blk.d != District::Industrial && blk.d != District::Port && r.chance(blk.d == District::Downtown ? 0.06f : 0.08f)) { unit(g, imn, imx, y, "Park", false, [&] { buildPark(b, imn, imx); }); return; }
    std::vector<std::pair<vec2, vec2>> lots;
    subdivide(r, imn, imx, target, lots);
    float dtDist = glm::length(c - DT_CENTER);
    for (auto& [lmn, lmx] : lots) {
        vec2 inset(1.5f);
        vec2 a = lmn + inset, z = lmx - inset;
        if (z.x - a.x < 6 || z.y - a.y < 6) continue;
        if (blk.crossed && g.rectHitsCorridor(a, z, 2.5f)) {
            // shrink toward the side away from the boulevard; give up if too little is left
            bool ok = false;
            for (int it = 0; it < 6 && !ok; it++) {
                vec2 cc = (a + z) * 0.5f;
                const Gen::Corridor& co = g.corridors[0];
                float dsg = g.corridorDist(cc, co) >= 0 ? 1.f : -1.f;
                vec2 push = co.n * dsg;
                // trim the lot edge facing the corridor by 20%
                if (std::fabs(push.x) > std::fabs(push.y)) { if (push.x > 0) a.x += (z.x - a.x) * 0.2f; else z.x -= (z.x - a.x) * 0.2f; }
                else { if (push.y > 0) a.y += (z.y - a.y) * 0.2f; else z.y -= (z.y - a.y) * 0.2f; }
                ok = !g.rectHitsCorridor(a, z, 2.5f);
            }
            if (!ok || z.x - a.x < 7 || z.y - a.y < 7) {
                // too little left for a building: a small plaza garden with palms and planters instead
                vec2 la = lmn + inset, lz = lmx - inset;
                for (float px = la.x + 3.f; px < lz.x - 2.f; px += 8.f)
                    for (float pz = la.y + 3.f; pz < lz.y - 2.f; pz += 8.f) {
                        vec2 q(px + r.range(-1.5f, 1.5f), pz + r.range(-1.5f, 1.5f));
                        if (std::fabs(g.corridorDist(q, g.corridors[0])) < g.corridors[0].roadHw + 4.f) continue;
                        if (r.chance(0.55f)) {
                            ch.main.addBoxSides(vec3(q.x, y + 0.45f, q.y), vec3(1.4f, 0.3f, 1.4f), rgb(0xa8a296), MatParams(), rgb(0x567a36), MatParams(MAT_TERRAIN));
                            ch.boxes.push_back({vec3(q.x, y + 0.45f, q.y), vec3(1.4f, 0.3f, 1.4f)});
                            addPalm(ch, vec3(q.x, y + 0.75f, q.y), r.range(6, 10), r);
                        } else if (r.chance(0.4f)) {
                            float yaw = r.chance(0.5f) ? 0.f : PI * 0.5f;
                            ch.detail.addBox(vec3(q.x, y + 0.55f, q.y), vec3(0.9f, 0.05f, 0.25f), rgb(0x8a6a4a), MatParams(), yaw);
                            ch.detail.addBox(vec3(q.x, y + 0.35f, q.y), vec3(0.8f, 0.2f, 0.06f), rgb(0x404448), MatParams(MAT_PAINT), yaw);
                        }
                    }
                continue;
            }
        }
        if (a.x < exMx.x && z.x > exMn.x && a.y < exMx.y && z.y > exMn.y) {
            // overlaps the landmark: shrink the lot away from it along the axis with the most room left, or skip it
            vec2 na = a, nz = z;
            float room[4] = {exMn.x - a.x, z.x - exMx.x, exMn.y - a.y, z.y - exMx.y};
            int best = 0; for (int k = 1; k < 4; k++) if (room[k] > room[best]) best = k;
            if (room[best] < 8.f) continue;
            if (best == 0) nz.x = exMn.x; else if (best == 1) na.x = exMx.x; else if (best == 2) nz.y = exMn.y; else na.y = exMx.y;
            a = na; z = nz;
        }
        const char* what = "Building"; auto plain = [&](BuildCtx& b, vec2 a, vec2 z) {
        if (!rules.prefab_weights.empty()) {
            // Use the original lot for the draw even when a new road clips it.
            const vec2 mid=(lmn+lmx)*.5f, size=z-a;
            const float roll=hash2f(int(mid.x*10),int(mid.y*10),0x1ab5);
            auto fits=[&](const std::string& id){
                if(id=="quay"){
                    if(std::min(size.x,size.y)<18.f)return false;
                    for(vec2 dir : {vec2(1,0),vec2(-1,0),vec2(0,1),vec2(0,-1)}){
                        vec2 q=mid+dir*60.f;
                        if(g.w.heightAt(q.x,q.y)<=WATER_LEVEL)return true;
                    }
                    return false;
                }
                if(id=="terminal")return size.x>=20 && size.y>=24;
                if(id=="duplex")return size.x>=12 && size.y>=10;
                if(id=="resort")return size.x>=12 && size.y>=12;
                return id=="house" || id=="garden_block" || id=="promenade" ||
                       id=="warehouse" || id=="containers" || id=="parking" || id=="tower";
            };
            const auto style=builder::chooseFill(rules,roll,fits);
            if(style=="resort"){what="Hotel";buildHotel(b,a,z,b.r.range(12,30),mid.x>1200);}
            else if(style=="promenade"){what="Promenade";buildMidrise(b,a,z,b.r.range(7,16),true);}
            else if(style=="garden_block"){what="Garden block";buildMidrise(b,a,z,b.r.range(8,15),true);}
            else if(style=="duplex"){what="Low-rise block";buildMidrise(b,a,z,7.f,true);}
            else if(style=="house"){what="House";buildHouse(b,a,z);}
            else if(style=="tower"){what="Tower";buildTower(b,a,z,b.r.range(48,80));}
            else if(style=="containers"){what="Container yard";buildContainerYard(b,a,z);}
            else if(style=="warehouse"){what="Warehouse";buildWarehouse(b,a,z);}
            else if(style=="parking"){what="Parking lot";buildParkingLot(b,a,z);}
            else if(style=="terminal" || style=="quay"){
                // Keep an open paved working apron in front of the loading doors.
                what=style=="quay"?"Quayside lot":"Freight terminal";
                const float cut=a.y+size.y*(style=="quay"?.62f:.36f);
                const vec3 center((a.x+z.x)*.5f,b.y+.16f,(a.y+cut)*.5f);
                const vec3 half(size.x*.5f,.015f,(cut-a.y)*.5f);
                b.c.main.addBox(center,half,rgb(0x93918a),MatParams());
                b.c.farMesh.addBox(center,half,rgb(0x93918a),MatParams());
                Rng tq(hash2i((int)std::lround(a.x+z.x),(int)std::lround(a.y+z.y),4417));
                if(z.x-a.x>=16.f && z.y-cut>=14.f && tq.chance(kit_weights::TERMINAL.share)){BuildCtx kb{b.g,b.c,b.y,b.d,tq,b.imn,b.imx,b.open};kit::build(kb,{a.x,cut},z,7.5f,kit_weights::choose(kit_weights::TERMINAL,tq),1,b.d,tq);}
                else buildWarehouse(b,{a.x,cut},z);
            } else what="Vacant";
            return;
        }
        switch (blk.d) {
        case District::Downtown: {
            float hmax = lerpf(190.f, 45.f, saturate(dtDist / 430.f));
            if (b.r.chance(0.08f)) (what = "Parking lot", buildParkingLot(b, a, z));
            else (what = "Tower"), buildTower(b, a, z, b.r.range(hmax * 0.45f, hmax));
            break;
        }
        case District::Midtown:
            if (b.r.chance(0.1f)) (what = "Parking lot", buildParkingLot(b, a, z));
            else (what = "Block"), buildMidrise(b, a, z, b.r.range(10, 42), b.r.chance(0.3f));
            break;
        case District::Residential: case District::Islet:
            if (b.r.chance(0.12f)) (what = "Block"), buildMidrise(b, a, z, b.r.range(7, 14), true);
            else (what = "House"), buildHouse(b, a, z);
            break;
        case District::Brava:
            if (b.r.chance(0.5f)) (what = "Block"), buildMidrise(b, a, z, b.r.range(7, 21), true);
            else (what = "House"), buildHouse(b, a, z);
            break;
        case District::Meridian:
            if (b.r.chance(0.08f)) (what = "Parking lot", buildParkingLot(b, a, z));
            else if (b.r.chance(0.25f)) (what = "Block"), buildMidrise(b, a, z, b.r.range(18, 45), false);
            else (what = "Tower"), buildTower(b, a, z, b.r.range(55, 150) * lerpf(0.6f, 1.f, saturate((800.f - c.y) / 350.f)));
            break;
        case District::Industrial: case District::Port:
            if (b.r.chance(blk.d == District::Port ? 0.55f : 0.35f)) {
                Rng keep(hash2i((int)c.x, (int)c.y, 2207)); // a good half of the yards gave way to sheds and truck parking: too many crates for one harbor
                if (blk.d != District::Port || keep.chance(0.4f)) (what = "Container yard"), buildContainerYard(b, a, z);
                else if (keep.chance(0.3f)) (what = "Parking lot", buildParkingLot(b, a, z)); else (what = "Warehouse"), buildWarehouse(b, a, z);
            }
            else if (b.r.chance(0.2f)) (what = "Parking lot", buildParkingLot(b, a, z));
            else (what = "Warehouse"), buildWarehouse(b, a, z);
            break;
        case District::Beach: {
            bool oceanDrive = c.x > 1200;
            if (oceanDrive) (what = "Hotel"), buildHotel(b, a, z, b.r.range(12, 34), true);
            else (what = "Block"), buildMidrise(b, a, z, b.r.range(18, 75), b.r.chance(0.6f));
            break;
        }
        default: break;
        }
        };
        // Many of them are put together from the kit instead (kit.inl). The plain one is made first and taken back, so that whatever
        // is drawn at random after it stays as it was: the same city, the same lots, other buildings on some of them.
        auto fill = [&](BuildCtx& b, vec2 a, vec2 z) {
            const Mark m(g, c); plain(b, a, z); const std::string w = what; const vec2 size = z - a; if (std::min(size.x, size.y) < 13.f || size.x * size.y < 240.f) return;
            using namespace kit_weights; const Row* row = nullptr;
            if (w == "Hotel") row = c.x > 1200 ? &OCEAN_DRIVE : &BEACH; else if (w == "Promenade") row = &PROMENADE; else if (w == "Garden block" || w == "Low-rise block") row = blk.d == District::Beach ? &BEACH_GARDEN : &GARDEN; else if (w == "Warehouse") row = &INDUSTRY;
            else if (w == "Tower" || w == "Block") row = blk.d == District::Downtown ? &DOWNTOWN : blk.d == District::Midtown ? &MIDTOWN : blk.d == District::Meridian ? &MERIDIAN : blk.d == District::Beach ? &BEACH : blk.d == District::Brava ? &BRAVA : &SUBURB;
            Rng kq(hash2i((int)std::lround(a.x + z.x), (int)std::lround(a.y + z.y), 8821)); static const bool off = getenv("BK_NOKIT") != nullptr; if (off || !row || !kq.chance(row->share)) return; float tall = m.top(b.y + 0.15f) - b.y - 0.15f; m.back(g); const int shape = choose(*row, kq);
            if (w == "Hotel" && kq.chance(TALL_RESORTS)) tall = kq.range(44, 76); // some stand out, or the beach is one even row
            const float gap[4] = {b.imx.y - z.y, a.y - b.imn.y, b.imx.x - z.x, a.x - b.imn.x}; int side = 0; for (int i = 1; i < 4; i++) if (gap[i] < gap[side] - 0.5f) side = i; if (w == "Hotel" && c.x > 1200) side = 2; // the way to the street, or to the sea
            BuildCtx kb{g, ch, b.y, blk.d, kq, b.imn, b.imx, b.open}; kit::build(kb, a, z, std::max(7.f, tall * (shape == kit::Curve || shape == kit::Terrace ? 0.9f : 1.f)), shape, side, blk.d, kq);
        };
        const Rng asWas = r; vec2 na = a, nz = z; const bool cut = drawnRoom(g, a, z) < 3.4f;
        if (cut) { // the drawn road wants some of it: the biggest rectangle left beside it
            float best = 0; for (int side = 0; side < 4; side++) for (float f : {0.15f, 0.3f, 0.45f, 0.6f}) { vec2 p = a, q = z; const vec2 d = (z - a) * f; if (side == 0) p.x += d.x; else if (side == 1) q.x -= d.x; else if (side == 2) p.y += d.y; else q.y -= d.y; const vec2 k = q - p; if (std::min(k.x, k.y) > 9.f && k.x * k.y > best && drawnRoom(g, p, q) > 3.4f) { best = k.x * k.y; na = p; nz = q; } }
            const Mark m(g, c); fill(b, a, z); m.back(g); if (best <= 0) continue; Rng own = asWas; BuildCtx bb{g, ch, y, blk.d, own, b.imn, b.imx, b.open, b.front}; const size_t at = g.w.lots.size(); const vec2 key = (a + z) * 0.5f; g.lotKey = &key; unit(g, na, nz, y, what, false, [&] { fill(bb, na, nz); }); g.lotKey = nullptr; g.w.lots[at].what = what; continue;
        }
        const size_t at = g.w.lots.size(); unit(g, a, z, y, "", false, [&] { fill(b, a, z); }); g.w.lots[at].what = what;
    }
}

// ------------------------------------------------------------------ roads
// How far a road is cut back at each end (under intersections / where it meets a boulevard).
void edgeTrim(const Gen& g, const RoadEdge& e, float& ta, float& tb) {
    const RoadNode& A = g.w.nodes[e.a];
    const RoadNode& B = g.w.nodes[e.b];
    vec2 d = B.pos - A.pos;
    float len = std::max(glm::length(d), 1e-3f);
    vec2 dir = d / len, side(-dir.y, dir.x);
    // trim at intersections
    ta = (A.degree >= 3 || A.degree == 1) && !A.bridge ? A.size * 0.5f : 0.f;
    tb = (B.degree >= 3 || B.degree == 1) && !B.bridge ? B.size * 0.5f : 0.f;
    if (A.degree == 1) ta = 0; if (B.degree == 1) tb = 0;
    // a side road joining a bridge deck stops at the edge of the road that runs through
    auto deckTrim = [&](int ni, vec2 out) {
        const RoadNode& n = g.w.nodes[ni];
        if (!n.bridge || n.degree < 3) return 0.f;
        float hw = 0; bool through = false;
        for (auto& o : g.w.edges) {
            if (&o == &e || (o.a != ni && o.b != ni)) continue;
            vec2 od = glm::normalize(g.w.nodes[o.a == ni ? o.b : o.a].pos - n.pos);
            if (glm::dot(od, out) < -0.9f) through = true; else hw = std::max(hw, o.width * 0.5f);
        }
        return through ? 0.f : hw;
    };
    if (e.bridge) { ta = std::max(ta, deckTrim(e.a, dir)); tb = std::max(tb, deckTrim(e.b, -dir)); }
    // Where a boulevard runs straight through, it is not trimmed; side streets stop just under its edge.
    auto throughTrim = [&](const RoadNode& n) -> float {
        if (e.boulevard || g.corridors.empty()) return 0.f;
        const Gen::Corridor* best = &g.corridors[0];
        for (auto& c : g.corridors) if (std::fabs(g.corridorDist(n.pos, c)) < std::fabs(g.corridorDist(n.pos, *best))) best = &c;
        // stop where both of this street's corners are under the boulevard (no uncovered wedge either side)
        float sn = std::max(0.3f, std::fabs(glm::dot(dir, best->n)));
        float cs = std::fabs(glm::dot(side, best->n));
        return std::max(0.f, (best->roadHw - e.width * 0.5f * cs) / sn - 0.3f);
    };
    if (A.through) ta = throughTrim(A);
    if (B.through) tb = throughTrim(B);
    if (A.ring) ta = e.ring ? 0.f : 3.4f; if (B.ring) tb = e.ring ? 0.f : 3.4f; // up to the round, a little under it
    if (const auto* c = g.seam(e.a, e)) ta = c->back; if (const auto* c = g.seam(e.b, e)) tb = c->back;
    if (A.ring || B.ring || !g.coupled.empty() && (g.coupled.count(e.a) || g.coupled.count(e.b))) return;
    // A bridge that lands beside a street stays flat until its near corner is clear of it, and only then climbs.
    auto clearOf = [&](int ni, vec2 out) {
        const RoadNode& n = g.w.nodes[ni]; float t = 0;
        if (n.bridge || n.through || n.degree < 3) return t;
        for (auto& o : g.w.edges) {
            if (&o == &e || (o.a != ni && o.b != ni)) continue;
            float c = glm::dot(glm::normalize(g.w.nodes[o.a == ni ? o.b : o.a].pos - n.pos), out);
            if (c > 0.05f && c < 0.98f) t = std::max(t, (o.width * 0.5f + e.width * 0.5f * c) / std::sqrt(1.f - c * c) + 0.6f);
        }
        return std::min(t, len * 0.45f);
    };
    if (e.bridge) { ta = std::max(ta, clearOf(e.a, dir)); tb = std::max(tb, clearOf(e.b, -dir)); }
}

// Height of the road surface (before its small lift) at distance s from node a. The trimmed ends sit flat at
// their node's height (so they meet the flat intersection without a step) and the road slopes in between.
// The terrain is flattened to exactly this profile, so the two can never disagree.
float edgeHeight(const Gen& g, const RoadEdge& e, float s) {
    const RoadNode& A = g.w.nodes[e.a];
    const RoadNode& B = g.w.nodes[e.b];
    float len = glm::length(B.pos - A.pos);
    float ta, tb;
    edgeTrim(g, e, ta, tb);
    float span = len - ta - tb;
    if (span < 0.5f) return lerpf(A.y, B.y, saturate(s / std::max(len, 1e-3f)));
    return lerpf(A.y, B.y, saturate((s - ta) / span));
}

// Is this spot on some road's surface (other than `self`)? Keeps lamps and trees out of the lanes.
bool onRoad(const Gen& g, vec2 p, float pad, const RoadEdge* self) {
    for (auto& o : g.scatter ? g.baseEdges : g.w.edges) {
        if (&o == self) continue;
        vec2 a = g.w.nodes[o.a].pos, ab = g.w.nodes[o.b].pos - a;
        float t = clampf(glm::dot(p - a, ab) / std::max(glm::dot(ab, ab), 1e-3f), 0.f, 1.f);
        if (glm::length(a + ab * t - p) < o.width * 0.5f + pad) return true;
    }
    return false;
}

#include "world/islands.inl"
#include "world/road_tiers.inl"


void buildRoadEdge(Gen& g, const RoadEdge& e) {
    const RoadNode& A = g.w.nodes[e.a];
    const RoadNode& B = g.w.nodes[e.b];
    vec2 d = B.pos - A.pos;
    float len = glm::length(d);
    if (len < 0.5f || e.ring) return; // the round is made in one piece: ringIslands
    vec2 dir = d / len, side(-dir.y, dir.x);
    float ta, tb;
    edgeTrim(g, e, ta, tb);
    if (ta + tb > len - 0.5f) return;
    vec2 pa = A.pos + dir * ta, pb = B.pos - dir * tb;
    // Trimmed ends meet the (flat) intersection at the node's own height, so there is no step onto the road;
    // for bridge ramps this is what lets cars drive up from street level.
    float ya = A.y, yb = B.y;
    float hw = e.width * 0.5f;
    uint8_t style = e.oneWay ? (e.lanes > 1 ? 0 : 5) : e.type == RoadType::Street ? 0 : (e.type == RoadType::Dirt ? 3 : 1);
    if (style == 0 && !e.drawn && hood::quiet(g, e, pa, pb)) style = 5; // no paint on a street of houses
    vec3 col = e.type == RoadType::Dirt ? rgb(0x8a7a5a) : rgb(0xffffff);
    // params.y = 1 marks roads without street lamps (bridges); the shader places lamp light pools from uv.
    MatParams m(e.type == RoadType::Dirt ? MAT_TERRAIN : MAT_ROAD, e.bridge ? 1 : 0, style, (uint8_t)std::min(255.f, e.width));
    float lift = e.bridge ? 0.f : (e.boulevard ? 0.07f : 0.04f);
    // split long edges into pieces per chunk so culling works
    float segLen = glm::length(pb - pa);
    int pieces = std::max(1, (int)std::ceil(segLen / 60.f));
    // Where just two roads meet at an angle, both are cut along the line through the corners they share: no wedge of ground
    // on the outside, no overlap on the inside, and the lane lines carry on round the corner. x, y: how far the -side and
    // the +side corner of this road move along `on`, the way it leaves the node.
    auto mitre = [&](int ni, vec2 on) {
        const RoadNode& n = g.w.nodes[ni];
        if (n.degree != 2 || g.coupled.count(ni)) return vec2(0);
        for (auto& o : g.w.edges) {
            if (&o == &e || (o.a != ni && o.b != ni)) continue;
            vec2 from = glm::normalize(n.pos - g.w.nodes[o.a == ni ? o.b : o.a].pos); // straight on would be from == on
            float c = glm::dot(from, on), s = from.x * on.y - from.y * on.x, hw2 = o.width * 0.5f, most = segLen / pieces * 0.45f;
            if (c < -0.35f || std::fabs(s) < 1e-3f) return vec2(0);
            float k = std::fabs(hw - hw2) < 0.1f || std::fabs(s) < 0.6f ? s / (1.f + c) * hw : (hw2 - hw * c) / s;
            return vec2(-clampf(k, -most, most), clampf(k, -most, most));
        }
        return vec2(0);
    };
    vec2 cutA = mitre(e.a, dir), cutB = -mitre(e.b, -dir); // along dir now; at b left and right change places
    std::swap(cutB.x, cutB.y);
    for (int i = 0; i < pieces; i++) {
        float t0 = (float)i / pieces, t1 = (float)(i + 1) / pieces;
        vec2 p0 = glm::mix(pa, pb, t0), p1 = glm::mix(pa, pb, t1);
        // a ramp meets the street at the height of the junction it starts from
        float l0 = e.bridge ? (A.bridge ? 0.f : 0.045f) : lift, l1 = e.bridge ? (B.bridge ? 0.f : 0.045f) : lift;
        float y0 = lerpf(ya, yb, t0) + lerpf(l0, l1, t0), y1 = lerpf(ya, yb, t1) + lerpf(l0, l1, t1);
        float v0 = segLen * t0 + (e.drawn ? e.run : 0.f), v1 = segLen * t1 + (e.drawn ? e.run : 0.f); // metres from the trimmed start (matches lamp spacing)
        ChunkData& ch = g.chunk((p0 + p1) * 0.5f);
        vec3 a0(p0.x - side.x * hw, y0, p0.y - side.y * hw), a1(p0.x + side.x * hw, y0, p0.y + side.y * hw);
        vec3 b0(p1.x - side.x * hw, y1, p1.y - side.y * hw), b1(p1.x + side.x * hw, y1, p1.y + side.y * hw);
        vec2 c0 = i == 0 ? cutA : vec2(0), c1 = i == pieces - 1 ? cutB : vec2(0);
        const vec3 fwd(dir.x, 0, dir.y); a0 += fwd * c0.x; a1 += fwd * c0.y; b0 += fwd * c1.x; b1 += fwd * c1.y;
        // CCW from above: a1, a0, b0, b1 depends on orientation; compute and fix
        vec3 n = glm::cross(a1 - a0, b0 - a0);
        if (n.y >= 0) {
            for (auto* mb : {&ch.main, &ch.farMesh}) mb->addQuad(a0, a1, b1, b0, col, m, {-hw, v0 + c0.x}, {hw, v0 + c0.y}, {hw, v1 + c1.y}, {-hw, v1 + c1.x});
        } else {
            for (auto* mb : {&ch.main, &ch.farMesh}) mb->addQuad(a1, a0, b0, b1, col, m, {hw, v0 + c0.y}, {-hw, v0 + c0.x}, {-hw, v1 + c1.x}, {hw, v1 + c1.y});
        }
        if (e.bridge) {
            // deck body, side rails, collision
            float yc = (y0 + y1) * 0.5f;
            vec2 mid = (p0 + p1) * 0.5f;
            float plen = glm::length(p1 - p0);
            float pitch = std::atan2(y1 - y0, plen);
            float yaw = std::atan2(dir.x, dir.y);
            quat q = glm::angleAxis(yaw, vec3(0, 1, 0)) * glm::angleAxis(-pitch, vec3(1, 0, 0));
            mat3 R = glm::mat3_cast(q);
            vec3 deckC(mid.x, yc - 0.6f, mid.y);
            const bool askew = e.drawn || glm::length(c0) + glm::length(c1) > 0.05f; // cut at an angle where it meets the next stretch
            if (!askew) ch.main.addOrientedBox(deckC, vec3(hw + 0.6f, 0.58f, plen * 0.5f + 0.05f), R, rgb(0xb8b4aa), MatParams());
            else { // cut at its ends just as the road on it is: in a bend no corner of it stands up through the next stretch
                auto wide = [&](vec3 l, vec3 r_) { const vec3 o = (l - r_) / std::max(glm::length(l - r_), 0.01f) * 0.6f; return std::pair{l + o - vec3(0, 0.03f, 0), r_ - o - vec3(0, 0.03f, 0)}; };
                const auto [A0, A1] = wide(a0, a1); const auto [B0, B1] = wide(b0, b1); const vec3 dn(0, 1.16f, 0), in = (A0 + A1 + B0 + B1) * 0.25f - dn * 0.5f, grey = rgb(0xb8b4aa);
                auto face = [&](vec3 p, vec3 q2, vec3 r_, vec3 s_) { if (glm::dot(glm::cross(q2 - p, s_ - p), (p + r_) * 0.5f - in) < 0) std::swap(q2, s_); ch.main.addQuad(p, q2, r_, s_, grey, MatParams()); };
                face(A0, B0, B0 - dn, A0 - dn); face(A1, B1, B1 - dn, A1 - dn); face(A0 - dn, B0 - dn, B1 - dn, A1 - dn); face(A0, A1, A1 - dn, A0 - dn); face(B0, B1, B1 - dn, B0 - dn); face(A0, B0, b0 - vec3(0, 0.03f, 0), a0 - vec3(0, 0.03f, 0)); face(A1, B1, b1 - vec3(0, 0.03f, 0), a1 - vec3(0, 0.03f, 0));
            }
            // side rails, left open wherever another road's deck joins this one
            auto joined = [&](vec2 at) {
                for (int ni : {e.a, e.b}) {
                    const RoadNode& n = g.w.nodes[ni];
                    if (n.degree < 3 || glm::length(at - n.pos) > 40.f) continue;
                    for (auto& o : g.w.edges) {
                        if (&o == &e || (o.a != ni && o.b != ni)) continue;
                        vec2 od = g.w.nodes[o.a == ni ? o.b : o.a].pos - n.pos;
                        float ol = glm::length(od); od /= std::max(ol, 1e-3f);
                        vec2 r = at - n.pos;
                        float along = glm::dot(r, od), lat = std::fabs(r.x * od.y - r.y * od.x);
                        if (along > 0.05f && along < ol && lat < o.width * 0.5f + 0.1f) return true;
                    }
                }
                return false;
            };
            const auto& tn = g.w.tunnel; const float ta = e.tunnel ? tn.along(p0) : 0, tb = e.tunnel ? tn.along(p1) : 0;
            const bool bore = e.tunnel && std::min(ta, tb) > tn.cut - 0.5f && std::max(ta, tb) < tn.len - tn.cut + 0.5f; // buildTunnel puts a walkway there instead
            if (!bore) for (float s : {-1.f, 1.f}) {
                int n = std::max(1, (int)std::ceil(plen / 0.5f)), start = -1;
                for (int k = 0; k <= n; k++) {
                    const vec2 post = glm::mix(p0, p1, (k + 0.5f) / n) + side * (s * (hw + 0.3f)); bool open = k == n || joined(post); for (auto& o : g.rings) open |= glm::length(post - o.at) < o.r + 5.6f; // none across a roundabout
                    if (!open && start < 0) start = k;
                    if (open && start >= 0) {
                        float u0 = (float)start / n, u1 = (float)k / n; if (askew) { if (start == 0) u0 += (s > 0 ? c0.y : c0.x) * 1.04f / std::max(plen, 1.f); if (k == n) u1 += (s > 0 ? c1.y : c1.x) * 1.04f / std::max(plen, 1.f); } float um = (u0 + u1) * 0.5f, half = plen * (u1 - u0) * 0.5f;
                        vec2 m2 = glm::mix(p0, p1, um);
                        vec3 rc = vec3(m2.x, lerpf(y0, y1, um) + 0.5f, m2.y) + vec3(side.x, 0, side.y) * (s * (hw + 0.3f));
                        ch.main.addOrientedBox(rc, vec3(0.25f, 0.5f, half + 0.05f), R, rgb(0xd0ccc4), MatParams());
                        ch.boxes.push_back({rc + vec3(0, 0.3f, 0), vec3(0.25f, 0.8f, half), q});
                        start = -1;
                    }
                }
            }
            if (!askew) ch.boxes.push_back({deckC, vec3(hw + 0.6f, 0.58f, plen * 0.5f + 0.05f), q});
            else for (int k = 0; k < 4; k++) { // side by side, each as long as the road is there
                const float u = (k + 0.5f) / 4.f, off = lerpf(-hw, hw, u) * (hw + 0.6f) / hw, from = lerpf(c0.x, c0.y, u), to = plen + lerpf(c1.x, c1.y, u); if (to - from < 0.2f) continue;
                const float at = (from + to) * 0.5f / std::max(plen, 0.01f); const vec2 m2 = glm::mix(p0, p1, at) + side * off; ch.boxes.push_back({vec3(m2.x, lerpf(y0, y1, at) - 0.6f, m2.y), vec3((hw + 0.6f) * 0.25f, 0.58f, (to - from) * 0.5f + 0.05f), q}); }
            // pillars where the deck is over water
            float ground = g.w.heightAt(mid.x, mid.y);
            if (yc - ground > 3.f && !e.tunnel && !e.hung) {
                for (float s : {-1.f, 1.f}) {
                    vec2 pp = mid + side * (s * hw * 0.6f);
                    float gy = g.w.heightAt(pp.x, pp.y) - 1.f;
                    ch.main.addBox(vec3(pp.x, (gy + yc - 1.2f) * 0.5f, pp.y), vec3(0.9f, (yc - 1.2f - gy) * 0.5f, 0.9f), rgb(0xa8a49a), MatParams());
                    ch.boxes.push_back({vec3(pp.x, (gy + yc - 1.2f) * 0.5f, pp.y), vec3(0.9f, (yc - 1.2f - gy) * 0.5f, 0.9f)});
                }
            }
        }
    }
    if (e.bridge && !e.tunnel) { // lamps on the parapet, by turns on either side
        int n = std::max(1, (int)std::lround(segLen / 38.f)), odd = (int)(&e - g.w.edges.data());
        for (int i = 0; i < n; i++) {
            float t = (i + 0.5f) / n, s = (odd + i) & 1 ? 1.f : -1.f;
            vec2 lp = glm::mix(pa, pb, t) + side * (s * (hw + 0.35f));
            if (onRoad(g, lp, 0.2f, &e)) continue;
            g.chunk(lp).lamps.push_back({vec3(lp.x, lerpf(ya, yb, t) + 0.9f, lp.y), -side * s});
        }
    }
    // Street lamps and parked cars along land roads
    if (!e.bridge && e.type != RoadType::Dirt) {
        District dd = g.w.districtAt((pa.x + pb.x) * 0.5f, (pa.y + pb.y) * 0.5f);
        const bool homes = hood::quiet(g, e, pa, pb); if (homes) dd = District::Residential;
        bool hasSidewalk = dd != District::Glades && dd != District::Keys && dd != District::Rock && !e.rural;
        float spacing = LAMP_EVERY;
        int idx = 0;
        float first = LAMP_FIRST; if (e.drawn) { idx = std::max(0, (int)std::ceil((e.run - LAMP_FIRST) / spacing)); first = LAMP_FIRST + idx * spacing - e.run; } // counted from where the drawn road begins
        for (float s = first; s < segLen - (e.drawn ? 0.f : 4.f) && !e.ring; s += spacing, idx++) {
            vec2 p = pa + dir * s;
            float sideSign = (idx & 1) ? 1.f : -1.f;
            float off = hw + (hasSidewalk ? 1.0f : 1.5f);
            vec2 lp = p + side * (sideSign * off); for (float d : {5.5f, -5.5f}) if (g.byEntrance(lp, 1.9f) && !g.byEntrance(lp + dir * d, 1.9f)) lp += dir * d; // beside a way in, not in it
            if (onRoad(g, lp, 0.3f, &e) || g.built(lp, 0.45f)) continue;
            float y = lerpf(ya, yb, s / segLen) + (hasSidewalk ? 0.15f : 0.f);
            ChunkData& ch = g.chunk(lp);
            ch.lamps.push_back({vec3(lp.x, y, lp.y), -side * sideSign});
            CollisionBox post{vec3(lp.x, y + 2.f, lp.y), vec3(0.15f, 2.f, 0.15f)}; post.post = true;
            ch.boxes.push_back(post);
        }
        if (e.drawn && hasSidewalk && (e.walk || e.ring)) ribbon(g, e, pa, pb, ya, yb, cutA, cutB);
        median(g, e, pa, pb, ya, yb);
        if (homes) hood::street(g, e, pa, pb, ya, yb);
        if (hasSidewalk && !e.ring) { if (!e.median) tiers::islands(g, e, pa, pb, ya, yb); tiers::buildBay(g, e, pa, pb, ya, yb); }
        // Trees along the pavement, half way between the lamps, in the parts of town with houses and offices
        bool shady = dd == District::Residential || dd == District::Midtown || dd == District::Downtown || dd == District::Brava || dd == District::Meridian;
        if (shady && hasSidewalk && !e.boulevard && e.type != RoadType::Highway) {
            Rng r(hash2i((int)pa.x * 5, (int)pb.y * 11, 77));
            const float fill = dd == District::Residential ? 0.85f : dd == District::Downtown ? 0.5f : 0.7f; // of the places, how many have one
            const float step = LAMP_EVERY * 0.5f;
            for (float s = LAMP_FIRST + step * 1.5f; s < segLen - 18.f; s += step)
                for (float sg : {-1.f, 1.f}) {
                    float at = s + r.range(-1.5f, 1.5f), h = r.range(7.2f, 9.6f); bool here = r.chance(fill);
                    vec2 q = pa + dir * at + side * (sg * (hw + 1.05f));
                    if (!here || onRoad(g, q, 1.f, &e) || g.built(q, 0.7f) || g.byEntrance(q, 0.9f)) continue;
                    ChunkData& ch = g.chunk(q);
                    bool clear = true;
                    for (auto& p : ch.plants) clear &= glm::length(vec2(p.pos.x, p.pos.z) - q) > 5.f;
                    for (auto& b : ch.boxes) clear &= b.half.y < 0.3f || std::fabs(b.center.x - q.x) > b.half.x + 1.2f || std::fabs(b.center.z - q.y) > b.half.z + 1.2f;
                    if (!clear) continue;
                    float y = lerpf(ya, yb, at / segLen) + 0.15f;
                    addPlant(ch, homes && hash2i((int)q.x, (int)q.y, 91) % 7 == 0 ? PlantKind::Flame : PlantKind::Street, vec3(q.x, y, q.y), h, r, 0);
                    if (homes) { ch.boxes.push_back({vec3(q.x, y + 2.f, q.y), vec3(0.2f, 2.f, 0.2f)}); continue; } // straight out of the grass
                    // the pit it grows in: a square of earth with an edging of stone, set with the street
                    mat3 R(vec3(side.x, 0, side.y), vec3(0, 1, 0), vec3(dir.x, 0, dir.y));
                    ch.detail.addOrientedBox(vec3(q.x, y, q.y), vec3(0.72f, 0.018f, 0.72f), R, rgb(0x8f8a80), MatParams());
                    ch.detail.addOrientedBox(vec3(q.x, y, q.y), vec3(0.60f, 0.030f, 0.60f), R, rgb(0x4a3c2e), MatParams());
                    ch.boxes.push_back({vec3(q.x, y + 2.f, q.y), vec3(0.2f, 2.f, 0.2f)});
                }
        }
        if (e.tier > 2 && hasSidewalk && !e.ring && (!e.drawn || e.walk) && e.width >= 12.f) { // nobody parks on a highway or an avenue, nor in a street so narrow that one lane would be gone: there they have driveways
            float bay = -99.f, baySide = 0; tiers::busBay(g, e, segLen, bay, baySide);
            Rng r(hash2i((int)pa.x * 7, (int)pb.y * 3, 55));
            for (float s = 18.f; s < segLen - 16.f; s += 7.f) {
                if (!r.chance(e.tier == 3 ? 0.55f : 0.40f)) continue;
                float sideSign = r.chance(0.5f) ? 1.f : -1.f;
                if (baySide == sideSign && std::fabs(s - bay) < 12.f) continue;
                vec2 p = pa + dir * s + side * (sideSign * (hw - 1.4f));
                if (g.byEntrance(p, 2.8f)) continue;
                float yaw = std::atan2(dir.x, dir.y) + (sideSign > 0 ? 0.f : PI);
                const float py = lerpf(ya, yb, s / segLen) + lift;
                g.w.parking.push_back({vec3(p.x, py, p.y), yaw, dd});
                const mat3 axes(vec3(-side.x,0,-side.y),vec3(0,1,0),vec3(dir.x,0,dir.y));
                auto& paint = g.chunk(p).main;
                for (float sign : {-1.f,1.f}) {
                    const vec2 tip = p + dir * (sign * 3.28f);
                    float h = lerpf(ya,yb,(s + sign*3.28f)/segLen) + lift + .012f;
                    paint.addOrientedBox(vec3(tip.x,h,tip.y),vec3(1.16f,.006f,.055f),axes,rgb(0xe2dfcc),MatParams());
                    vec2 tick = tip - side*(sideSign*1.11f) - dir*(sign*.37f);
                    paint.addOrientedBox(vec3(tick.x,h,tick.y),vec3(.05f,.006f,.37f),axes,rgb(0xe2dfcc),MatParams());
                }
            }
        }
    }
}

#include "world/beach.inl"
#include "world/areas.inl"
#include "world/roadsigns.inl"
#include "world/gores.inl"
#include "world/junctions.inl"
#include "world/airfield.inl"
#include "airport/build.inl"
#include "world/nature.inl"

void buildIntersection(Gen& g, const RoadNode& n) {
    if (n.bridge || n.through || n.degree < 3 || n.ring) return;
    float hs = n.size * 0.5f;
    ChunkData& ch = g.chunk(n.pos);
    float y = n.y + 0.04f;
    vec3 a(n.pos.x - hs, y, n.pos.y + hs), b(n.pos.x + hs, y, n.pos.y + hs), c(n.pos.x + hs, y, n.pos.y - hs), d(n.pos.x - hs, y, n.pos.y - hs);
    ch.main.addQuad(a, b, c, d, vec3(1), MatParams(MAT_ROAD, 0, 3, (uint8_t)n.size), {-hs, -hs}, {hs, -hs}, {hs, hs}, {-hs, hs});
    ch.farMesh.addQuad(a, b, c, d, vec3(1), MatParams(MAT_ROAD, 0, 3, (uint8_t)n.size));
}

// Junctions the boulevard touches: the roads meet at odd angles and offsets, so fill the convex hull of every
// incoming road end with plain asphalt (just under the boulevard surface). No wedge of ground can show through.
void buildJunctionApron(Gen& g, int ni, const std::vector<int>& edges) {
    const RoadNode& n = g.w.nodes[ni];
    std::vector<vec2> pts;
    for (int ei : edges) {
        const RoadEdge& e = g.w.edges[ei];
        const RoadNode& o = g.w.nodes[e.a == ni ? e.b : e.a];
        vec2 d = o.pos - n.pos;
        float len = glm::length(d);
        if (len < 0.5f) continue;
        vec2 dir = d / len, side(-dir.y, dir.x);
        float ta, tb;
        edgeTrim(g, e, ta, tb);
        float t = e.a == ni ? ta : tb;
        vec2 end = n.pos + dir * std::min(t + 0.4f, len * 0.5f); // a little past the trim, under the road's end
        float hw = e.width * 0.5f;
        pts.push_back(end + side * hw);
        pts.push_back(end - side * hw);
    }
    if (pts.size() < 3) return;
    // monotone-chain convex hull
    std::sort(pts.begin(), pts.end(), [](vec2 a, vec2 b) { return a.x < b.x || (a.x == b.x && a.y < b.y); });
    auto cross = [](vec2 o, vec2 a, vec2 b) { return (a.x - o.x) * (b.y - o.y) - (a.y - o.y) * (b.x - o.x); };
    std::vector<vec2> h(pts.size() * 2);
    size_t k = 0;
    for (size_t i = 0; i < pts.size(); i++) { while (k >= 2 && cross(h[k - 2], h[k - 1], pts[i]) <= 0) k--; h[k++] = pts[i]; }
    for (size_t i = pts.size() - 1, t = k + 1; i-- > 0;) { while (k >= t && cross(h[k - 2], h[k - 1], pts[i]) <= 0) k--; h[k++] = pts[i]; }
    h.resize(k - 1);
    if (h.size() < 3) return;
    ChunkData& ch = g.chunk(n.pos);
    float y = n.y + 0.055f; // above streets (0.04), below the boulevard (0.07)
    MatParams m(MAT_ROAD, 0, 3, (uint8_t)std::min(255.f, n.size));
    for (MeshBuilder* mb : {&ch.main, &ch.farMesh}) {
        std::vector<uint32_t> ids;
        for (vec2 q : h) ids.push_back(mb->vertex(vec3(q.x, y, q.y), vec3(0, 1, 0), vec3(1), q - n.pos, m));
        for (size_t i = 1; i + 1 < h.size(); i++) {
            vec3 a(h[0].x, 0, h[0].y), b(h[i].x, 0, h[i].y), c(h[i + 1].x, 0, h[i + 1].y);
            if (glm::cross(b - a, c - a).y > 0) mb->tri(ids[0], ids[i], ids[i + 1]);
            else mb->tri(ids[0], ids[i + 1], ids[i]);
        }
    }
}

// Debug (BK_SEAMS=1): looks straight down on every place where roads meet and reports ground showing through between them.
void checkSeams(Gen& g) {
    WorldData& w = g.w;
    std::vector<std::vector<int>> inc(w.nodes.size());
    for (size_t i = 0; i < w.edges.size(); i++) { inc[w.edges[i].a].push_back((int)i); inc[w.edges[i].b].push_back((int)i); }
    int bad = 0, looked = 0;
    for (size_t i = 0; i < w.nodes.size(); i++) {
        const RoadNode& n = w.nodes[i];
        if (inc[i].size() < 2) continue;
        struct Arm { vec2 dir; float hw, len; }; std::vector<Arm> arms; bool skip = false, br = false; float r = 0, thin = 1e9f;
        for (int ei : inc[i]) {
            const RoadEdge& e = w.edges[ei]; if (e.tunnel || e.type == RoadType::Dirt) skip = true; br |= e.bridge;
            vec2 d = w.nodes[e.a == (int)i ? e.b : e.a].pos - n.pos; float l = glm::length(d); arms.push_back({d / l, e.width * 0.5f, l}); r = std::max(r, e.width * 0.5f); thin = std::min(thin, e.width * 0.5f);
        }
        if (skip) continue;
        looked++;
        struct Tri { vec3 a, b, c; }; std::vector<Tri> tris; const float R = r * 2.2f;
        for (auto& row : w.chunks) for (auto& ch : row) for (size_t k = 0; k + 2 < ch.main.idx.size(); k += 3) {
            const Vertex *v[3]; bool in = false; vec3 p[3];
            for (int q = 0; q < 3; q++) { v[q] = &ch.main.verts[ch.main.idx[k + q]]; p[q] = vec3(v[q]->pos[0], v[q]->pos[1], v[q]->pos[2]); }
            vec3 mn = glm::min(p[0], glm::min(p[1], p[2])), mx = glm::max(p[0], glm::max(p[1], p[2]));
            in = mn.x < n.pos.x + R && mx.x > n.pos.x - R && mn.z < n.pos.y + R && mx.z > n.pos.y - R && mx.y > n.y - 3.f && mn.y < n.y + 2.f;
            if (in && std::fabs(glm::cross(p[1] - p[0], p[2] - p[0]).y) > 1e-3f) tris.push_back({p[0], p[1], p[2]});
        }
        auto top = [&](vec2 p) { // highest built surface, against the ground there
            float y = -99;
            for (auto& t : tris) {
                vec2 a(t.a.x, t.a.z), b(t.b.x, t.b.z), c(t.c.x, t.c.z); float d = (b.y - c.y) * (a.x - c.x) + (c.x - b.x) * (a.y - c.y); if (std::fabs(d) < 1e-6f) continue;
                float u = ((b.y - c.y) * (p.x - c.x) + (c.x - b.x) * (p.y - c.y)) / d, v = ((c.y - a.y) * (p.x - c.x) + (a.x - c.x) * (p.y - c.y)) / d;
                if (u >= -1e-4f && v >= -1e-4f && u + v <= 1.0001f) y = std::max(y, u * t.a.y + v * t.b.y + (1 - u - v) * t.c.y);
            }
            return y;
        };
        int open = 0; vec2 where(0); const float st = 0.35f;
        for (float dz = -R; dz <= R; dz += st) for (float dx = -R; dx <= R; dx += st) {
            vec2 q(dx, dz); bool in = glm::length(q) < (arms.size() == 2 ? thin : r) * 0.98f; // the round of tarmac every meeting of roads should have
            for (auto& a : arms) { float al = glm::dot(q, a.dir), la = std::fabs(q.x * a.dir.y - q.y * a.dir.x); in |= al > 0 && al < a.len && la < a.hw - 0.1f; }
            if (!in) continue;
            vec2 p = n.pos + q; if (top(p) < std::max(w.heightAt(p.x, p.y), n.y - 0.5f - 0.2f * glm::length(q))) { open++; where += p; }
        }
        if (open > 2) { bad++; where /= (float)open; LOGI("seam %4.1f m2 node %zu at %.0f,%.0f y %.1f arms %zu bridge %d deck %d through %d around %.0f,%.0f", open * st * st, i, n.pos.x, n.pos.y, n.y, arms.size(), br, n.bridge, n.through, where.x, where.y); }
    }
    LOGI("seams: %d of %d places where roads meet show the ground", bad, looked);
}

// Flatten terrain under roads (not bridges) so wheels and visuals agree.
void flattenRoads(Gen& g) {
    for (bool ramps : {true, false}) // the streets last: a ramp's bank may not bury the road beside it
    for (auto& e : g.w.edges) {
        if (e.bridge != ramps) continue;
        const RoadNode* pA = &g.w.nodes[e.a];
        const RoadNode* pB = &g.w.nodes[e.b];
        bool ramp = false;
        if (e.tunnel || e.rural) continue;
        if (e.bridge) {
            // Bridge ramps leaving land: shape an embankment under the low end so the ramp blends into the ground
            // instead of starting as a slab beside a terrain step. Deck edges (both ends raised) are left alone.
            if (pA->bridge == pB->bridge) continue;
            if (pA->bridge) std::swap(pA, pB); // A = land end
            ramp = true;
            if (getenv("BK_RAMP_TRACE")) {
                std::string hs;
                for (int k = 0; k <= 8; k++) { vec2 q = glm::mix(pA->pos, pB->pos, k / 8.f); hs += " " + std::to_string(g.w.heightAt(q.x, q.y)).substr(0, 5); }
                LOGI("ramp land %.0f,%.0f y=%.2f -> %.0f,%.0f y=%.2f terrain:%s", pA->pos.x, pA->pos.y, pA->y, pB->pos.x, pB->pos.y, pB->y, hs.c_str());
            }
        }
        const RoadNode& A = *pA;
        const RoadNode& B = *pB;
        vec2 mn = glm::min(A.pos, B.pos) - vec2(e.width + 12), mx = glm::max(A.pos, B.pos) + vec2(e.width + 12);
        int i0 = std::max(0, (int)((mn.x - HM_ORIGIN) / HM_STEP)), i1 = std::min(HM_N - 1, (int)((mx.x - HM_ORIGIN) / HM_STEP) + 1);
        int j0 = std::max(0, (int)((mn.y - HM_ORIGIN) / HM_STEP)), j1 = std::min(HM_N - 1, (int)((mx.y - HM_ORIGIN) / HM_STEP) + 1);
        vec2 ab = B.pos - A.pos;
        float L2 = std::max(glm::dot(ab, ab), 1e-4f);
        float hw = e.width * 0.5f;
        for (int j = j0; j <= j1; j++)
            for (int i = i0; i <= i1; i++) {
                vec2 p(HM_ORIGIN + i * HM_STEP, HM_ORIGIN + j * HM_STEP);
                float t = saturate(glm::dot(p - A.pos, ab) / L2);
                float dist = glm::length(p - (A.pos + ab * t));
                // the road mesh's own profile (measured from the edge's node a, which may be B after the swap)
                float sA = t * std::sqrt(L2);
                float y = edgeHeight(g, e, &A == &g.w.nodes[e.a] ? sA : std::sqrt(L2) - sA);
                float inner = hw + 3.f, outer = hw + 10.f;
                if (dist > outer) continue;
                float& h = g.H(i, j);
                float k = 1.f - smoothstepf(inner, outer, dist);
                if (ramp) {
                    // full blend near the land end, fading out as the ramp climbs
                    k *= 1.f - smoothstepf(1.5f, 4.0f, y - A.y);
                    y -= 0.12f;
                }
                // embankments: raise low ground, cut high ground
                h = lerpf(h, y, k);
            }
    }
}

// ------------------------------------------------------------------ terrain meshes
void buildTerrain(Gen& g) {
    WorldData& w = g.w;
    auto colorAt = [&](int i, int j, float h) {
        float x = HM_ORIGIN + i * HM_STEP, z = HM_ORIGIN + j * HM_STEP;
        District d = (District)w.district[j * HM_N + i];
        vec3 sand = rgb(0xd9ccb0), wetSand = rgb(0xa89a7c), grass = rgb(0x5a7438), dry = rgb(0x7f8250), marsh = rgb(0x5f6a3a);
        float n = fbm2(x / 30.f, z / 30.f, 2, 3);
        if (h < 0.05f) return d == District::Glades ? rgb(0x7d7358) : wetSand;
        if (d == District::Glades) return glm::mix(rgb(0x6f6a4c), glm::mix(marsh, dry, saturate(n + 0.5f)), smoothstepf(0.05f, 0.35f, h + n * 0.1f));
        if (d == District::Ocean || h < 0.9f) return glm::mix(wetSand, sand, saturate(h / 0.9f));
        if (d == District::Beach && x > 1270) return sand;
        if (d == District::Brava && h > 6.f) { // bare rock where it is steep
            float dx = w.height[j * HM_N + std::min(i + 1, HM_N - 1)] - w.height[j * HM_N + std::max(i - 1, 0)], dz = w.height[std::min(j + 1, HM_N - 1) * HM_N + i] - w.height[std::max(j - 1, 0) * HM_N + i];
            float steep = std::sqrt(dx * dx + dz * dz) / (2 * HM_STEP);
            return glm::mix(glm::mix(rgb(0x4f6a34), rgb(0x747e4a), saturate(n * 0.8f + 0.3f)), rgb(0x8a7f70), smoothstepf(0.5f, 0.85f, steep + n * 0.12f));
        }
        if (d == District::Keys) return glm::mix(sand, grass, saturate((h - 1.0f) * 3.f) * 0.6f);
        return glm::mix(grass, dry, saturate(n * 0.8f + 0.3f));
    };
    auto normalAt = [&](int i, int j) {
        auto hs = [&](int a, int b) { a = std::clamp(a, 0, HM_N - 1); b = std::clamp(b, 0, HM_N - 1); return w.height[b * HM_N + a]; };
        return glm::normalize(vec3(hs(i - 1, j) - hs(i + 1, j), 2 * HM_STEP, hs(i, j - 1) - hs(i, j + 1)));
    };
    const int per = (int)(CHUNK_SIZE / HM_STEP); // 64 samples per chunk
    for (int cz = 0; cz < CHUNKS; cz++)
        for (int cx = 0; cx < CHUNKS; cx++) {
            ChunkData& ch = w.chunks[cz][cx];
            for (int lod = 0; lod < 2; lod++) {
                int step = lod == 0 ? 1 : 4;
                MeshBuilder& mb = ch.terrain[lod];
                int n = per / step;
                int i0 = cx * per, j0 = cz * per;
                std::vector<uint32_t> ids((n + 1) * (n + 1));
                std::vector<float> hv((n + 1) * (n + 1));
                for (int b = 0; b <= n; b++)
                    for (int a = 0; a <= n; a++) {
                        int i = std::min(i0 + a * step, HM_N - 1), j = std::min(j0 + b * step, HM_N - 1);
                        float h = w.height[j * HM_N + i];
                        vec3 p(HM_ORIGIN + (i0 + a * step) * HM_STEP, h, HM_ORIGIN + (j0 + b * step) * HM_STEP);
                        ids[b * (n + 1) + a] = mb.vertex(p, normalAt(i, j), colorAt(i, j, h), {p.x, p.z}, MatParams(MAT_TERRAIN));
                        hv[b * (n + 1) + a] = h;
                    }
                for (int b = 0; b < n; b++)
                    for (int a = 0; a < n; a++) {
                        uint32_t i00 = b * (n + 1) + a, i10 = i00 + 1, i01 = i00 + n + 1, i11 = i01 + 1;
                        if (std::max({hv[i00], hv[i10], hv[i01], hv[i11]}) < -0.9f) continue; // hidden under opaque water
                        mb.tri(ids[i00], ids[i01], ids[i11]); // cut along the same diagonal as the ground the wheels feel (Jolt's height field), or they sink into every hollow
                        mb.tri(ids[i00], ids[i11], ids[i10]);
                    }
                // skirts hide LOD cracks
                auto skirt = [&](int a0, int b0, int da, int db, bool flip) {
                    for (int k = 0; k < n; k++) {
                        int ia = a0 + da * k, ib = b0 + db * k, ja = ia + da, jb = ib + db;
                        uint32_t v0 = ids[ib * (n + 1) + ia], v1 = ids[jb * (n + 1) + ja];
                        if (std::max(hv[ib * (n + 1) + ia], hv[jb * (n + 1) + ja]) < -0.9f) continue;
                        Vertex s0 = mb.verts[v0], s1 = mb.verts[v1];
                        s0.pos[1] -= 4.f; s1.pos[1] -= 4.f;
                        mb.verts.push_back(s0); uint32_t d0 = (uint32_t)mb.verts.size() - 1;
                        mb.verts.push_back(s1); uint32_t d1 = (uint32_t)mb.verts.size() - 1;
                        if (flip) { mb.tri(v0, v1, d1); mb.tri(v0, d1, d0); }
                        else { mb.tri(v0, d1, v1); mb.tri(v0, d0, d1); }
                    }
                };
                skirt(0, 0, 1, 0, true); skirt(0, n, 1, 0, false);
                skirt(0, 0, 0, 1, false); skirt(n, 0, 0, 1, true);
            }
        }
}

// ------------------------------------------------------------------ minimap
void buildMinimap(Gen& g) {
    WorldData& w = g.w;
    const int R = WorldData::MAP_RES;
    w.mapImage.assign(R * R, 0);
    auto pack = [](vec3 c) {
        auto b = [](float v) { return (uint32_t)std::lround(saturate(v) * 255.f); };
        return b(c.r) | (b(c.g) << 8) | (b(c.b) << 16) | 0xff000000u;
    };
    float mpp = 2 * WORLD_HALF / R;
    for (int y = 0; y < R; y++)
        for (int x = 0; x < R; x++) {
            float wx = -WORLD_HALF + (x + 0.5f) * mpp, wz = -WORLD_HALF + (y + 0.5f) * mpp;
            float h = w.heightAt(wx, wz);
            vec3 c;
            if (h < 0.f) c = glm::mix(rgb(0x5cc8c8), rgb(0x123a66), smoothstepf(0.f, 14.f, -h));
            else {
                District d = w.districtAt(wx, wz);
                c = rgb(0x6f9a52);
                if ((h < 1.f && d != District::Glades) || (d == District::Beach && wx > 1275)) c = rgb(0xe8d9a8);
                else if (d == District::Glades) c = rgb(0x6a7d45);
                else if (d == District::Brava && h > 5.f) c = glm::mix(rgb(0x5f8c46), rgb(0x9a9a72), saturate(h / 55.f));
                else if (d == District::Downtown || d == District::Midtown || d == District::Meridian) c = rgb(0x8a9488);
                else if (d == District::Industrial || d == District::Port) c = rgb(0x8c8a80);
            }
            w.mapImage[y * R + x] = pack(c);
        }
    auto plot = [&](vec2 p, vec3 col) {
        int x = (int)((p.x + WORLD_HALF) / mpp), y = (int)((p.y + WORLD_HALF) / mpp);
        if (x >= 0 && y >= 0 && x < R && y < R) w.mapImage[y * R + x] = pack(col);
    };
    auto get = [&](vec2 p) -> uint32_t* { const int x = (int)((p.x + WORLD_HALF) / mpp), y = (int)((p.y + WORLD_HALF) / mpp); return x >= 0 && y >= 0 && x < R && y < R ? &w.mapImage[y * R + x] : nullptr; };
    // roads as wide as they are, darker at the edges; the big ones over the small ones
    auto road = [&](const RoadEdge& e, float half, vec3 col) {
        const vec2 a = w.nodes[e.a].pos, d = w.nodes[e.b].pos - a; const float len = glm::length(d); if (len < 0.1f) return; const vec2 f = d / len, s(-f.y, f.x);
        for (float t = -half * 0.6f; t <= len + half * 0.6f; t += mpp * 0.45f) {
            if (e.tunnel && w.tunnel.along(w.nodes[e.a].pos) > w.tunnel.cut - 1.f && w.tunnel.along(w.nodes[e.b].pos) < w.tunnel.len - w.tunnel.cut + 1.f && (int)(glm::length(a + f * t - w.tunnel.a) / 14.f) % 2) continue; // dashed under water
            for (float o = -half; o <= half; o += mpp * 0.45f) plot(a + f * t + s * o, col);
        }
    };
    auto rankOf = [](const RoadEdge& e) { return e.type == RoadType::Dirt ? 5 : e.tier ? (int)e.tier : e.type == RoadType::Highway ? 1 : e.type == RoadType::Avenue ? 2 : 4; };
    static const vec3 FILL[6] = {vec3(0), rgb(0xf3b95c), rgb(0xf7f0dc), rgb(0xe6e7e4), rgb(0xcdd2d2), rgb(0xb89c70)};
    const float rim = std::max(1.6f, mpp * 0.8f), least = mpp * 0.8f;
    for (int k = 5; k >= 1; k--) for (auto& e : w.edges) if (rankOf(e) == k && k < 5) road(e, std::max(e.width * 0.5f, least) + rim, rgb(0x59616a));
    for (int k : {5, 4, 3, 2, 1}) for (auto& e : w.edges) if (rankOf(e) == k) road(e, std::max(e.width * 0.5f, least), FILL[k]);
    // buildings: a shadow to the south-east, a roof, light on its north and west edges
    for (auto& f : g.footprints) for (float z = f.c.y - f.half.y; z <= f.c.y + f.half.y; z += mpp * 0.6f) for (float x = f.c.x - f.half.x; x <= f.c.x + f.half.x; x += mpp * 0.6f)
        if (uint32_t* q = get({x + 4.f, z + 4.f})) { const vec3 was = vec3(*q & 255, *q >> 8 & 255, *q >> 16 & 255) / 255.f; if (was.r + was.g + was.b > 1.05f && was.r + was.g + was.b < 2.0f) *q = pack(was * 0.66f); }
    for (auto& f : g.footprints) {
        const vec3 roof = glm::mix(rgb(0x7a828c), f.col, 0.30f); const float edge = std::min(mpp * 1.1f, std::min(f.half.x, f.half.y) * 0.5f);
        for (float z = f.c.y - f.half.y; z <= f.c.y + f.half.y; z += mpp * 0.6f) for (float x = f.c.x - f.half.x; x <= f.c.x + f.half.x; x += mpp * 0.6f) { const bool lit = x < f.c.x - f.half.x + edge || z < f.c.y - f.half.y + edge, dim = x > f.c.x + f.half.x - edge || z > f.c.y + f.half.y - edge; plot({x, z}, lit ? glm::min(roof * 1.22f, vec3(1)) : dim ? roof * 0.78f : roof); }
    }
}

} // namespace

// ------------------------------------------------------------------ WorldData
float WorldData::waterLevelAt(float x, float z, float y) const {
    float best = WATER_LEVEL; if (waters.empty()) return best; const float h = heightAt(x, z);
    for (auto& w : waters) { if (x < w.mn.x || x > w.mx.x || z < w.mn.y || z > w.mx.y) continue; const auto s = builder::nature::shape(w.body, {x, z}); if (s.inset > 0 && s.surface > h && s.surface > best && y < s.surface + 3.f) best = s.surface; }
    return best;
}
float WorldData::heightAt(float x, float z) const {
    float fx = (x - HM_ORIGIN) / HM_STEP, fz = (z - HM_ORIGIN) / HM_STEP;
    int i = (int)std::floor(fx), j = (int)std::floor(fz);
    if (i < 0 || j < 0 || i >= HM_N - 1 || j >= HM_N - 1) return -40.f;
    float tx = fx - i, tz = fz - j;
    const float* h = height.data();
    float a = h[j * HM_N + i], b = h[j * HM_N + i + 1], c = h[(j + 1) * HM_N + i], d = h[(j + 1) * HM_N + i + 1];
    return lerpf(lerpf(a, b, tx), lerpf(c, d, tx), tz);
}

District WorldData::districtAt(float x, float z) const {
    int i = std::clamp((int)std::lround((x - HM_ORIGIN) / HM_STEP), 0, HM_N - 1);
    int j = std::clamp((int)std::lround((z - HM_ORIGIN) / HM_STEP), 0, HM_N - 1);
    return (District)district[j * HM_N + i];
}

ChunkData& WorldData::chunkAt(float x, float z) {
    int cx = std::clamp((int)((x - HM_ORIGIN) / CHUNK_SIZE), 0, CHUNKS - 1);
    int cz = std::clamp((int)((z - HM_ORIGIN) / CHUNK_SIZE), 0, CHUNKS - 1);
    return chunks[cz][cx];
}

struct Cleared { int trees = 0, posts = 0, cars = 0; };
template <class In> Cleared clearWay(WorldData& w, In in) {
    Cleared n; int &trees = n.trees, &posts = n.posts, &cars = n.cars;
        for (auto& row : w.chunks) for (auto& ch : row) {
            for (size_t i = 0; i < ch.plants.size();) {
                const vec3 p = ch.plants[i].pos;
                if (!in(p.x, p.z, 0.f)) { i++; continue; }
                ch.plants.erase(ch.plants.begin() + i); trees++;
                std::erase_if(ch.boxes, [&](const CollisionBox& b) { return std::fabs(b.center.x - p.x) < 0.05f && std::fabs(b.center.z - p.z) < 0.05f; });
                auto& ix = ch.detail.idx; // and the pit it stood in
                auto pit = [&](uint32_t v) { const auto& q = ch.detail.verts[v].pos; return std::fabs(q[0] - p.x) < 1.1f && std::fabs(q[2] - p.z) < 1.1f && std::fabs(q[1] - p.y) < 0.06f; };
                size_t to = 0;
                for (size_t k = 0; k + 2 < ix.size(); k += 3) if (!(pit(ix[k]) && pit(ix[k + 1]) && pit(ix[k + 2]))) { for (int j = 0; j < 3; j++) ix[to + j] = ix[k + j]; to += 3; }
                ix.resize(to);
            }
            for (size_t i = 0; i < ch.lamps.size();) {
                const vec3 p = ch.lamps[i].pos;
                if (ch.lamps[i].node >= 0 || !in(p.x, p.z, 0.f)) { i++; continue; }
                ch.lamps.erase(ch.lamps.begin() + i); posts++;
                std::erase_if(ch.boxes, [&](const CollisionBox& b) { return b.half.x < 0.4f && b.half.z < 0.4f && std::fabs(b.center.x - p.x) < 0.25f && std::fabs(b.center.z - p.z) < 0.25f; });
            }
        }
        for (size_t i = 0; i < w.parking.size();) if (in(w.parking[i].pos.x, w.parking[i].pos.z, 1.5f)) { w.parking.erase(w.parking.begin() + i); cars++; } else i++;
    return n;
}

// Cars go in and out of a workshop: between its door and the road nothing may stand, lamp, tree, sign or parked car.
void clearGarageEntrances(Gen& g) {
    WorldData& w = g.w; const bool tell = getenv("BK_GARAGE_CLEAR") != nullptr;
    for (auto& l : w.landmarks) {
        if (l.type != LandmarkType::Garage) continue;
        const float z0 = l.pos.z - 1.6f; float z1 = z0 + 4.f;
        while (z1 < z0 + 26.f && !onRoad(g, vec2(l.pos.x, z1), 0.f)) z1 += 0.5f;
        const bool street = z1 < z0 + 26.f; const float kerb = z1; z1 += 3.f; // and the lane beside the kerb, where cars park
        auto in = [&](float x, float z, float pad = 0.f) { return z > z0 && z < z1 + pad && std::fabs(x - l.pos.x) < lerpf(5.5f, 9.f, saturate((z - z0) / std::max(kerb - z0, 1.f))) + pad; };
        const auto [trees, posts, cars] = clearWay(w, in); int other = 0;
        for (auto& row : w.chunks) for (auto& ch : row) {
            if (tell) for (auto& b : ch.boxes)
                if (b.half.y > 0.2f && b.center.y + b.half.y > l.pos.y + 0.3f && b.center.y - b.half.y < l.pos.y + 3.f && b.center.z + b.half.z > z0 + 0.6f && b.center.z - b.half.z < z1 && b.center.x + b.half.x > l.pos.x - 5.f && b.center.x - b.half.x < l.pos.x + 5.f) {
                    other++; LOGI("  still there: box %.1f,%.1f,%.1f half %.1f,%.1f,%.1f", b.center.x, b.center.y, b.center.z, b.half.x, b.half.y, b.half.z);
                }
        }
        if (tell) LOGI("garage %s at %.1f,%.1f: %s %.1f m off; took away %d trees, %d posts, %d parked cars; %d other things", l.name.c_str(), l.pos.x, l.pos.z, street ? "road" : "NO ROAD in front,", kerb - z0, trees, posts, cars, other);
    }
    Cleared all; for (auto& e : g.entrances) { // the same for every other way in, as wide as the curb is down and a little more
        const vec2 m = (e.cut.left + e.cut.right) * 0.5f, a = e.cut.spline[3]; const float l = glm::length(m - a), half = e.cut.width * 0.5f + 1.7f; const vec2 u = (m - a) / l;
        const Cleared n = clearWay(w, [&](float x, float z, float pad = 0.f) { const vec2 p = vec2(x, z) - a; const float t = glm::dot(p, u); return t > 0.5f && t < l + 1.2f + pad && std::fabs(p.x * u.y - p.y * u.x) < half + pad; }); all.trees += n.trees; all.posts += n.posts; all.cars += n.cars; }
    if (tell) LOGI("Entrances: took away %d trees, %d posts, %d parked cars", all.trees, all.posts, all.cars);
}

void generateWorld(WorldData& w, uint32_t seed, const MapEdits* edits) {
    Gen g(w, seed); g.edits = edits && !edits->empty() ? edits : nullptr;
    w.pools.clear();
    w.height.resize(HM_N * HM_N);
    w.district.resize(HM_N * HM_N);
    for (int j = 0; j < HM_N; j++)
        for (int i = 0; i < HM_N; i++) {
            District d;
            w.height[j * HM_N + i] = rawHeight(HM_ORIGIN + i * HM_STEP, HM_ORIGIN + j * HM_STEP, &d);
            w.district[j * HM_N + i] = (uint8_t)d;
        }

    // ---- road network ----
    auto nodeY = [&](vec2 p) {
        District d = districtFor(p.x, p.y, landSD(p.x, p.y).lm);
        return d == District::Glades ? 1.3f : baseHeight(d);
    };
    struct GridSpec { std::vector<float> xs, zs; std::vector<int> avenueX, avenueZ, tierX, tierZ; float margin; float mergeChance = 0; bool outer = false; /* on the outer islands */ };
    auto makeGrid = [&](const GridSpec& gs, std::vector<std::vector<int>>& ids) {
        const size_t NX = gs.xs.size(), NZ = gs.zs.size();
        ids.assign(NX, std::vector<int>(NZ, -1));
        for (size_t i = 0; i < NX; i++)
            for (size_t j = 0; j < NZ; j++) {
                vec2 p(gs.xs[i], gs.zs[j]);
                District d = districtFor(p.x, p.y, landSD(p.x, p.y).lm);
                if (g.roadable(p, gs.margin) && d != District::Glades && (d >= District::Brava) == gs.outer) ids[i][j] = g.node(p, nodeY(p));
            }
        auto widthX = [&](size_t i) { return gs.avenueX[i] ? 20.f : 14.f; };
        auto widthZ = [&](size_t j) { return gs.avenueZ[j] ? 20.f : 14.f; };
        // Superblocks: drop some interior street segments so pairs of cells merge (T-junctions, bigger lots).
        // removedX[i][j]: the segment of x-line i between z-lines j and j+1; removedZ[i][j]: z-line j between x-lines i and i+1.
        std::vector<std::vector<char>> removedX(NX, std::vector<char>(NZ, 0)), removedZ(NX, std::vector<char>(NZ, 0));
        std::vector<std::vector<char>> cellMerged(NX, std::vector<char>(NZ, 0)), nodeTouched(NX, std::vector<char>(NZ, 0));
        Rng mr(hash2i((int)gs.xs[0], (int)gs.zs[0], 4242));
        for (size_t i = 1; i + 1 < NX; i++)
            for (size_t j = 1; j + 1 < NZ; j++) {
                if (gs.mergeChance <= 0) break;
                // x-line segment i, (j..j+1): merges cells (i-1,j) and (i,j)
                if (!gs.avenueX[i] && j + 1 < NZ - 1 && mr.chance(gs.mergeChance) && !cellMerged[i - 1][j] && !cellMerged[i][j] &&
                    !nodeTouched[i][j] && !nodeTouched[i][j + 1]) {
                    removedX[i][j] = 1; cellMerged[i - 1][j] = cellMerged[i][j] = 1; nodeTouched[i][j] = nodeTouched[i][j + 1] = 1;
                    continue;
                }
                // z-line segment j, (i..i+1): merges cells (i,j-1) and (i,j)
                if (!gs.avenueZ[j] && i + 1 < NX - 1 && mr.chance(gs.mergeChance) && !cellMerged[i][j - 1] && !cellMerged[i][j] &&
                    !nodeTouched[i][j] && !nodeTouched[i + 1][j]) {
                    removedZ[i][j] = 1; cellMerged[i][j - 1] = cellMerged[i][j] = 1; nodeTouched[i][j] = nodeTouched[i + 1][j] = 1;
                }
            }
        for (size_t i = 0; i < NX; i++)
            for (size_t j = 0; j < NZ; j++) {
                if (ids[i][j] < 0) continue;
                if (i + 1 < NX && ids[i + 1][j] >= 0 && !removedZ[i][j] && g.roadable(vec2((gs.xs[i] + gs.xs[i + 1]) * 0.5f, gs.zs[j]), 12))
                    g.edge(ids[i][j], ids[i + 1][j], widthZ(j), gs.avenueZ[j] ? RoadType::Avenue : RoadType::Street, false), w.edges.back().tier = gs.tierZ.empty() ? 0 : gs.tierZ[j];
                if (j + 1 < NZ && ids[i][j + 1] >= 0 && !removedX[i][j] && g.roadable(vec2(gs.xs[i], (gs.zs[j] + gs.zs[j + 1]) * 0.5f), 12))
                    g.edge(ids[i][j], ids[i][j + 1], widthX(i), gs.avenueX[i] ? RoadType::Avenue : RoadType::Street, false), w.edges.back().tier = gs.tierX.empty() ? 0 : gs.tierX[i];
            }
        auto has = [&](int u, int v) { for (auto& e : w.edges) if ((e.a == u && e.b == v) || (e.a == v && e.b == u)) return true; return false; };
        // a cell is complete if its corners exist and each side is a road or a deliberately removed segment
        auto cellOk = [&](size_t i, size_t j) {
            int a = ids[i][j], b = ids[i + 1][j], c = ids[i][j + 1], d = ids[i + 1][j + 1];
            if (a < 0 || b < 0 || c < 0 || d < 0) return false;
            return (removedZ[i][j] || has(a, b)) && (removedX[i][j] || has(a, c)) && (removedX[i + 1][j] || has(b, d)) && (removedZ[i][j + 1] || has(c, d));
        };
        std::vector<std::vector<char>> done(NX, std::vector<char>(NZ, 0));
        for (size_t i = 0; i + 1 < NX; i++)
            for (size_t j = 0; j + 1 < NZ; j++) {
                if (done[i][j]) continue;
                size_t i1 = i + 1, j1 = j + 1; // far corner indices
                if (i + 2 < NX && removedX[i + 1][j]) i1 = i + 2;
                else if (j + 2 < NZ && removedZ[i][j + 1]) j1 = j + 2;
                bool ok = true;
                for (size_t ci = i; ci < i1; ci++) for (size_t cj = j; cj < j1; cj++) ok = ok && cellOk(ci, cj);
                for (size_t ci = i; ci < i1; ci++) for (size_t cj = j; cj < j1; cj++) done[ci][cj] = 1;
                if (!ok) continue;
                vec2 mn(gs.xs[i] + widthX(i) * 0.5f, gs.zs[j] + widthZ(j) * 0.5f);
                vec2 mx(gs.xs[i1] - widthX(i1) * 0.5f, gs.zs[j1] - widthZ(j1) * 0.5f);
                vec2 c2 = (mn + mx) * 0.5f;
                float y = (w.nodes[ids[i][j]].y + w.nodes[ids[i1][j]].y + w.nodes[ids[i][j1]].y + w.nodes[ids[i1][j1]].y) * 0.25f;
                g.blocks.push_back({mn, mx, y, districtFor(c2.x, c2.y, landSD(c2.x, c2.y).lm)});
            }
    };
    // Irregular spacing: random steps, rescaled so the grid keeps its overall extent.
    Rng lay(seed + 101);
    auto spacing = [&](float start, float total, int count) {
        std::vector<float> steps(count), out{start};
        float sum = 0;
        for (auto& st : steps) { st = lay.range(0.78f, 1.28f); sum += st; }
        float acc = start;
        for (auto st : steps) { acc += st / sum * total; out.push_back(std::round(acc)); }
        return out;
    };
    GridSpec mainGrid;
    mainGrid.xs = spacing(-840.f, 1440.f, 12);
    mainGrid.zs = spacing(-1860.f, 2760.f, 23);
    for (size_t i = 0; i < mainGrid.xs.size(); i++) mainGrid.avenueX.push_back(i % 3 == 0), mainGrid.tierX.push_back(2 + i % 3);
    for (size_t j = 0; j < mainGrid.zs.size(); j++) mainGrid.avenueZ.push_back(j % 3 == 0), mainGrid.tierZ.push_back(2 + j % 3);
    mainGrid.margin = 22;
    mainGrid.mergeChance = 0.13f;
    std::vector<std::vector<int>> mainIds;
    makeGrid(mainGrid, mainIds);

    GridSpec beachGrid;
    beachGrid.xs = {1100, 1190, 1275};
    beachGrid.avenueX = {0, 1, 0}; beachGrid.tierX = {3, 2, 3};
    beachGrid.zs = spacing(-1860.f, 2160.f, 18);
    for (size_t j = 0; j < beachGrid.zs.size(); j++) beachGrid.avenueZ.push_back(0), beachGrid.tierZ.push_back(j % 3 == 1 ? 3 : 4);
    beachGrid.margin = 18;
    std::vector<std::vector<int>> beachIds;
    makeGrid(beachGrid, beachIds);

    // Coral Way: a diagonal boulevard from the north-east of the city through downtown to the south-west.
    // Grid streets it crosses are split at the crossing; the boulevard runs straight over them.
    {
        auto gridNear = [&](vec2 p) {
            int best = -1; float bd = 1e9f;
            for (auto& col : mainIds) for (int id : col) if (id >= 0) { float d = glm::length(w.nodes[id].pos - p); if (d < bd) { bd = d; best = id; } }
            return best;
        };
        int na = gridNear({460, -1260}), nb = gridNear({-640, -60});
        vec2 A = w.nodes[na].pos, B = w.nodes[nb].pos;
        vec2 dir = glm::normalize(B - A);
        const float bw = 20.f;
        g.corridors.push_back({A, B, vec2(-dir.y, dir.x), bw * 0.5f + 3.5f, bw * 0.5f});
        struct Cross { float t; int node; };
        std::vector<Cross> crosses;
        size_t edgeCount = w.edges.size();
        for (size_t ei = 0; ei < edgeCount; ei++) {
            RoadEdge e = w.edges[ei];
            if (e.bridge || e.type == RoadType::Highway) continue;
            vec2 p = w.nodes[e.a].pos, q = w.nodes[e.b].pos;
            // segment–segment intersection
            vec2 r = q - p, sdir = B - A;
            float den = r.x * sdir.y - r.y * sdir.x;
            if (std::fabs(den) < 1e-4f) continue;
            vec2 ap = A - p;
            float u = (ap.x * sdir.y - ap.y * sdir.x) / den; // along edge
            float t = (ap.x * r.y - ap.y * r.x) / den;       // along boulevard
            if (u < 0 || u > 1 || t <= 0.001f || t >= 0.999f) continue;
            vec2 x = p + r * u;
            float len = glm::length(r);
            if (u * len < 3.f || (1 - u) * len < 3.f) {
                // crossing lands close to an existing intersection: route through that node
                int n = u < 0.5f ? e.a : e.b;
                if (getenv("BK_RAMP_TRACE")) LOGI("  snap crossing at %.0f,%.0f -> node %.0f,%.0f", x.x, x.y, w.nodes[n].pos.x, w.nodes[n].pos.y);
                crosses.push_back({glm::dot(w.nodes[n].pos - A, dir) / glm::length(B - A), n});
                continue;
            }
            float y = lerpf(w.nodes[e.a].y, w.nodes[e.b].y, u);
            w.nodes.push_back({x, y, 0, 0, false, true});
            int n = (int)w.nodes.size() - 1;
            int oldB = e.b;
            w.edges[ei].b = n;
            w.nodes[oldB].degree--;
            w.nodes[n].degree++;
            w.nodes[n].size = e.width;
            g.edge(n, oldB, e.width, e.type, false); w.edges.back().tier = e.tier;
            crosses.push_back({t, n});
        }
        std::sort(crosses.begin(), crosses.end(), [](const Cross& a, const Cross& b) { return a.t < b.t; });
        LOGI("Coral Way (%.0f,%.0f)->(%.0f,%.0f), %zu crossings", A.x, A.y, B.x, B.y, crosses.size());
        if (!crosses.empty()) { vec2 m = w.nodes[crosses[crosses.size() / 2].node].pos; LOGI("  mid crossing at %.0f,%.0f", m.x, m.y); }
        int prev = na;
        for (auto& c : crosses) {
            if (c.node == prev || c.node == na || c.node == nb) continue;
            g.edge(prev, c.node, bw, RoadType::Avenue, false);
            w.edges.back().boulevard = true;
            prev = c.node;
        }
        g.edge(prev, nb, bw, RoadType::Avenue, false);
        w.edges.back().boulevard = true;
        for (auto& blk : g.blocks) blk.crossed = g.rectHitsCorridor(blk.mn, blk.mx, 0.5f);
    }

    // Bridges: chains of raised nodes with ramps at both ends.
    auto bridge = [&](int a, int b, float deckY, float width, std::vector<int>* deckNodesOut = nullptr) {
        vec2 pa = w.nodes[a].pos, pb = w.nodes[b].pos;
        vec2 d = glm::normalize(pb - pa);
        float len = glm::length(pb - pa);
        float ramp = 75.f;
        int prev = a;
        std::vector<float> stops = {ramp};
        for (float s = ramp + 40.f; s < len - ramp - 20.f; s += 40.f) stops.push_back(s);
        stops.push_back(len - ramp);
        for (float s : stops) {
            int n = g.node(pa + d * s, deckY, true);
            if (deckNodesOut) deckNodesOut->push_back(n);
            g.edge(prev, n, width, RoadType::Highway, true);
            prev = n;
        }
        g.edge(prev, b, width, RoadType::Highway, true);
    };
    auto findNode = [&](vec2 p) {
        int best = -1; float bd = 1e9f;
        for (size_t i = 0; i < w.nodes.size(); i++) {
            if (w.nodes[i].bridge) continue;
            float dd = glm::length(w.nodes[i].pos - p);
            if (dd < bd) { bd = dd; best = (int)i; }
        }
        return best;
    };
    // Causeways to the beach: a mainland node, then the beach node most nearly due east of it.
    auto causeway = [&](vec2 target, std::vector<int>* deck) {
        int m = findNode(target);
        int b = findNode({1100.f, w.nodes[m].pos.y});
        bridge(m, b, 7.f, 16.f, deck);
    };
    causeway({600, -1140}, nullptr);
    std::vector<int> b2deck;
    causeway({600, -420}, &b2deck);
    // Palm Isle spur off the southern causeway
    {
        int spurFrom = -1; float bd = 1e9f;
        for (int n : b2deck) { float dd = std::fabs(w.nodes[n].pos.x - 850.f); if (dd < bd) { bd = dd; spurFrom = n; } }
        vec2 sp = w.nodes[spurFrom].pos;
        int m1 = g.node(sp + vec2(0, -70), 4.5f, true);
        int land = g.node(sp + vec2(0, -150), baseHeight(District::Islet));
        int end = g.node(sp + vec2(0, -205), baseHeight(District::Islet));
        g.edge(spurFrom, m1, 10, RoadType::Street, true);
        g.edge(m1, land, 10, RoadType::Street, true);
        g.edge(land, end, 10, RoadType::Street, false);
        w.nodes[spurFrom].bridge = true;
    }
    // Overseas highway: peninsula → K1 → K2 → K3
    {
        int start = findNode({0, 900});
        float ky = baseHeight(District::Keys);
        int k1a = g.node({300, 1107}, ky), k1b = g.node({560, 1258}, ky);
        int k2a = g.node({805, 1402}, ky), k2b = g.node({1068, 1538}, ky);
        int k3a = g.node({1310, 1634}, ky), k3b = g.node({1640, 1782}, ky);
        bridge(start, k1a, 5.5f, 14.f);
        g.edge(k1a, k1b, 14, RoadType::Highway, false);
        bridge(k1b, k2a, 5.5f, 14.f);
        g.edge(k2a, k2b, 14, RoadType::Highway, false);
        bridge(k2b, k3a, 5.5f, 14.f);
        g.edge(k3a, k3b, 14, RoadType::Highway, false);
    }
    // The outer islands
    IslandPlan isles;
    {
        // the tunnel runs straight south from the bottom of a city street
        int tn = -1;
        for (auto& col : mainIds) {
            int last = -1;
            for (int id : col) if (id >= 0 && w.nodes[id].pos.y < 440.f && w.nodes[id].degree >= 2) last = id;
            if (last >= 0 && w.nodes[last].pos.y > 200.f && (tn < 0 || std::fabs(w.nodes[last].pos.x + 725.f) < std::fabs(w.nodes[tn].pos.x + 725.f))) tn = last;
        }
        float tx = w.nodes[tn].pos.x;
        GridSpec brava;
        brava.xs = {tx - 170.f, tx - 86.f, tx, tx + 82.f};
        brava.zs = spacing(940.f, 480.f, 6);
        brava.avenueX = {0, 0, 1, 0}; brava.avenueZ = {0, 0, 1, 0, 0, 0, 0};
        brava.margin = 20; brava.outer = true;
        std::vector<std::vector<int>> ids;
        makeGrid(brava, ids);
        GridSpec meri;
        meri.xs = {1640, 1738, 1836}; meri.avenueX = {0, 1, 0};
        meri.zs = spacing(425.f, 620.f, 6); meri.avenueZ = {0, 0, 0, 1, 0, 0, 0};
        meri.margin = 18; meri.outer = true;
        std::vector<std::vector<int>> mids;
        makeGrid(meri, mids);
        layTunnel(g, tn, ids[2][0]);
        isles.hill = layHillRoad(g, ids[0][2] >= 0 ? ids[0][2] : findNode({tx - 170.f, 1100.f}));
        vec3 red = rgb(0xc4482c), white = rgb(0xdfe6ea);
        isles.bridges.push_back(laySuspension(g, findNode({-260, 760}), ids[3][3] >= 0 ? ids[3][3] : findNode({tx + 82.f, 1150.f}), 17.f, 16.f, red));
        isles.bridges.push_back(laySuspension(g, findNode({1275, 60}), mids[0][0] >= 0 ? mids[0][0] : findNode({1640, 430}), 18.f, 16.f, white));
        // the end of the keys: the road curls round to face north before it leaves the land
        int kp = findNode({1640, 1782});
        for (vec2 p : {vec2(1686, 1786), vec2(1718, 1766), vec2(1732, 1734)}) {
            int n = g.node(p, baseHeight(District::Keys));
            g.edge(kp, n, 14, RoadType::Highway, false); w.edges.back().rural = true;
            kp = n;
        }
        bridge(kp, mids[1][6] >= 0 ? mids[1][6] : findNode({1738, 1040}), 6.f, 14.f);
        int r0 = g.node({-292, 1560}, 3.2f), r1 = g.node({-236, 1566}, 3.2f);
        int se = findNode({tx + 82.f, 1420.f});
        bridge(se, r0, 5.5f, 12.f);
        g.edge(r0, r1, 10, RoadType::Street, false); w.edges.back().rural = true;
        isles.light = {{-212, 1576}, 3.2f, 26.f};
        for (auto& b : isles.bridges) { isles.aprons.push_back(b.a); isles.aprons.push_back(b.b); }
        isles.aprons.push_back(se);
    }
    // Glades: highway west and a north–south dirt road
    {
        int prev = findNode({-840, -540});
        int cross = -1;
        for (float x = -960; x >= -1800; x -= 120) {
            vec2 p(x, -540);
            if (!g.roadable(p, 10)) break;
            int n = g.node(p, 1.3f);
            g.edge(prev, n, 16, RoadType::Highway, false);
            if (std::fabs(x + 1320) < 1) cross = n;
            prev = n;
        }
        if (cross >= 0) {
            for (int dirz : {-1, 1}) {
                int pv = cross;
                for (float z = -540 + dirz * 120; z >= -1800 && z <= 300; z += dirz * 120) {
                    vec2 p(-1320, z);
                    if (!g.roadable(p, 10)) break;
                    int n = g.node(p, 1.3f);
                    g.edge(pv, n, 9, RoadType::Dirt, false);
                    pv = n;
                }
            }
        }
    }

    glades_homes::roads(g);
    tiers::rank(g); tiers::cut(g);
    workGround(g);
    if (!getenv("BK_MAP")) international::reserve(g);
    editRoads(g);
    flattenRoads(g); levelAreas(g);
    flattenRural(g);
    carveTunnel(g);
    planHill(g, isles);
    levelPads(g, {isles.lookout, isles.light});
    levelPads(g, isles.villas);
    if (!getenv("BK_MAP")) keepUnderRoads(g);
    // re-derive district map after flattening (heights changed only)

    // ---- landmarks: pick blocks nearest to target spots ----
    struct Want { LandmarkType t; vec2 target; int kind = 0; };
    Want wants[] = {
        {LandmarkType::Diner, {-560, -900}}, {LandmarkType::Safehouse, {-547, -900}}, {LandmarkType::Police, {-60, -560}}, {LandmarkType::Fire, {360, -900}},
        {LandmarkType::Hospital, {-420, -300}}, {LandmarkType::GunShop, {420, -620}}, {LandmarkType::Clothes, {1150, -560}},
        {LandmarkType::CarDealer, {300, -180}}, {LandmarkType::Garage, {-300, -1050}},
        // mission locations spread over the districts
        {LandmarkType::Bank, {-160, -760}}, {LandmarkType::Nightclub, {120, -520}}, {LandmarkType::Construction, {-330, -560}},
        {LandmarkType::GasStation, {-700, -240}}, {LandmarkType::Motel, {-760, -620}},
        {LandmarkType::Docks, {-480, -1760}}, {LandmarkType::Mansion, {850, -600}},
        // and the outer islands have their own
        {LandmarkType::GunShop, {-760, 1040}}, {LandmarkType::Clothes, {-680, 1250}}, {LandmarkType::GasStation, {-840, 1330}},
        {LandmarkType::Police, {1690, 480}}, {LandmarkType::Hospital, {1790, 560}}, {LandmarkType::Garage, {1690, 850}}, {LandmarkType::Construction, {1790, 700}}, {LandmarkType::Docks, {1790, 1000}},
        // shops, several of a kind: around the start, downtown, along Neon Beach and on the islands
        {LandmarkType::Store, {-440, -800}}, {LandmarkType::Barber, {-620, -760}}, {LandmarkType::Burger, {-440, -920}}, {LandmarkType::Clothes, {-620, -1000}},
        {LandmarkType::Sneakers, {-440, -680}}, {LandmarkType::GunShop, {-680, -860}}, {LandmarkType::Pharmacy, {-560, -620}}, {LandmarkType::Hats, {-330, -760}}, {LandmarkType::Tattoo, {-330, -900}},
        {LandmarkType::Electronics, {200, -640}}, {LandmarkType::Barber, {-60, -760}}, {LandmarkType::Sneakers, {200, -400}}, {LandmarkType::Burger, {60, -640}}, {LandmarkType::Pharmacy, {-60, -240}}, {LandmarkType::Clothes, {200, -520}}, {LandmarkType::Bar, {-180, -400}},
        {LandmarkType::Hats, {1230, -700}}, {LandmarkType::Tattoo, {1230, -900}}, {LandmarkType::Burger, {1230, -560}}, {LandmarkType::Electronics, {1140, -800}}, {LandmarkType::Barber, {1140, -960}}, {LandmarkType::Sneakers, {1230, -440}}, {LandmarkType::Bar, {1230, -1040}}, {LandmarkType::Pharmacy, {1140, -440}},
        {LandmarkType::Store, {-760, 1230}}, {LandmarkType::Burger, {-660, 1130}}, {LandmarkType::Tattoo, {-840, 1130}}, {LandmarkType::Hats, {-660, 1340}},
        {LandmarkType::Electronics, {1690, 640}}, {LandmarkType::Barber, {1790, 460}}, {LandmarkType::Burger, {1690, 760}}, {LandmarkType::Sneakers, {1790, 860}},
        // the other workshops, each its own trade, and more places to buy a car, a gun, a bandage or a tank of gas
        {LandmarkType::Garage, {60, -900}, 1}, {LandmarkType::Garage, {1140, -240}, 2}, {LandmarkType::Garage, {-660, -1560}, 3},
        {LandmarkType::Garage, {-760, 1130}, 2}, {LandmarkType::Garage, {1790, 1120}, 3}, {LandmarkType::Garage, {-680, -420}, 0},
        {LandmarkType::CarDealer, {-560, -1200}}, {LandmarkType::CarDealer, {1140, -1160}}, {LandmarkType::CarDealer, {1690, 960}},
        {LandmarkType::GunShop, {1230, -1240}}, {LandmarkType::GunShop, {1690, 1060}}, {LandmarkType::GunShop, {-60, -1300}},
        {LandmarkType::GasStation, {300, -1100}}, {LandmarkType::GasStation, {60, -160}}, {LandmarkType::GasStation, {1140, -1360}}, {LandmarkType::GasStation, {1790, 360}},
        {LandmarkType::Pharmacy, {-300, -1300}}, {LandmarkType::Pharmacy, {-760, 960}}, {LandmarkType::Pharmacy, {1690, 380}}, {LandmarkType::Hospital, {1140, -640}},
        {LandmarkType::Store, {300, -1300}}, {LandmarkType::Burger, {-560, -1400}}, {LandmarkType::Diner, {200, -1000}}, {LandmarkType::Electronics, {-560, -260}},
        {LandmarkType::Payday, {-680, -740}}, {LandmarkType::Payday, {300, -500}}, {LandmarkType::Payday, {-840, 1230}},
    };
    std::vector<int> landmarkFor(g.blocks.size(), -1);
    for (auto& wt : wants) {
        int best = -1; float bd = 1e9f;
        for (size_t i = 0; i < g.blocks.size(); i++) {
            if (landmarkFor[i] >= 0 || g.blocks[i].crossed) continue;
            float d = glm::length((g.blocks[i].mn + g.blocks[i].mx) * 0.5f - wt.target);
            if (d < bd) { bd = d; best = (int)i; }
        }
        if (best >= 0) landmarkFor[best] = (int)wt.t | wt.kind << 8;
    }
    for (size_t i = 0; i < g.blocks.size(); i++) buildBlock(g, g.blocks[i], landmarkFor[i]);
    layEntrances(g);
    if (getenv("BK_GARAGE_CLEAR")) for (auto& l : w.landmarks) if (l.type == LandmarkType::Motel || l.type == LandmarkType::GasStation || l.type == LandmarkType::Construction || l.type == LandmarkType::Docks || l.type == LandmarkType::CarDealer || l.type == LandmarkType::Garage) { float d = 1e9f; for (auto& e : g.entrances) d = std::min(d, glm::length((e.cut.left + e.cut.right) * 0.5f - vec2(l.pos.x, l.pos.z))); LOGI("%s at %.0f,%.0f: nearest way in %.0f m", l.name.c_str(), l.pos.x, l.pos.z, d); }

    planJunctions(g);
    for (auto& e : w.edges) buildRoadEdge(g, e);
    tiers::squares(g);
    hood::acrossCrossings(g);
    for (size_t i = 0; i < w.nodes.size(); i++) if (!g.coupled.count((int)i)) buildIntersection(g, w.nodes[i]);
    for (size_t i = 0; i < w.nodes.size(); i++) if (w.nodes[i].degree == 2 && !g.coupled.count((int)i) && !w.nodes[i].ring) { // two roads that meet in a corner too sharp to cut them along: a round over the wedge between them
        const RoadEdge* e[2] = {}; int k = 0; for (auto& o : w.edges) if (o.a == (int)i || o.b == (int)i) { if (k < 2) e[k] = &o; k++; } if (k != 2 || (!e[0]->drawn && !e[1]->drawn) || e[0]->tunnel || e[1]->tunnel) continue; auto way = [&](const RoadEdge* o) { return glm::normalize(w.nodes[o->a == (int)i ? o->b : o->a].pos - w.nodes[i].pos + vec2(1e-4f, 0)); }; if (glm::dot(way(e[0]), way(e[1])) < -0.3f) continue;
        const RoadNode& n = w.nodes[i]; disc(g.chunk(n.pos), vec3(n.pos.x, n.y + 0.047f, n.pos.y), std::max(e[0]->width, e[1]->width) * 0.5f, 20, vec3(1), MatParams(MAT_ROAD, 0, 3, 14), true); }
    aprons(g);
    buildJunctions(g);
    buildSigns(g); buildGores(g);
    {
        std::vector<std::vector<int>> inc(w.nodes.size());
        for (size_t i = 0; i < w.edges.size(); i++) { inc[w.edges[i].a].push_back((int)i); inc[w.edges[i].b].push_back((int)i); }
        for (size_t i = 0; i < w.nodes.size(); i++) {
            bool blv = false;
            for (int ei : inc[i]) blv |= w.edges[ei].boulevard;
            for (int ei : inc[i]) { // a bridge landing, or a street that comes in askew
                const RoadEdge& e = w.edges[ei]; vec2 d = glm::normalize(w.nodes[e.a].pos - w.nodes[e.b].pos);
                blv |= e.bridge || std::min(std::fabs(d.x), std::fabs(d.y)) > 0.03f;
            }
            if (blv && !g.coupled.count((int)i) && !w.nodes[i].bridge && !w.nodes[i].ring && inc[i].size() >= 3) buildJunctionApron(g, (int)i, inc[i]);
        }
    }

    ringIslands(g); g.scatter = true;
    // ---- beach: sand strip with palms east of Ocean Drive, lifeguard towers ----
    {
        Rng r(seed + 5);
        for (float z = -1820; z < 280; z += 14) {
            float x = 1292 + r.range(-2, 2);
            if (w.heightAt(x, z) < 0.6f || onRoad(g, {x, z}, 2.f)) continue;
            float y = w.heightAt(x, z);
            ChunkData& ch = w.chunkAt(x, z);
            addPalm(ch, vec3(x, y, z), r.range(7, 12), r);
            ch.boxes.push_back({vec3(x, y + 2, z), vec3(0.3f, 2, 0.3f)});
        }
        for (float z = -1700; z < 200; z += 260) {
            float x = 1318;
            float y = w.heightAt(x, z);
            if (y < 0.3f || onRoad(g, {x, z}, 4.f)) continue;
            unit(g, vec2(x, z) - vec2(2), vec2(x, z) + vec2(2), y, "Lifeguard tower", false, [&] {
            ChunkData& ch = w.chunkAt(x, z);
            vec3 c = rgb(PAL_PASTEL[(int)std::fabs(z) % 8]);
            ch.main.addBox(vec3(x, y + 2.6f, z), vec3(1.6f, 1.2f, 1.6f), c, MatParams());
            ch.main.addPrism(vec3(x, y + 3.8f, z), 1.9f, 1.9f, 1.0f, 0.2f, 0.2f, 0, rgb(0xff5050), MatParams());
            for (float sx : {-1.f, 1.f}) for (float sz : {-1.f, 1.f})
                ch.detail.addCylinder(vec3(x + sx * 1.3f, y, z + sz * 1.3f), 0.1f, 1.5f, 5, rgb(0xd8d0c0), MatParams(), -1, false);
            ch.boxes.push_back({vec3(x, y + 2.6f, z), vec3(1.6f, 1.2f, 1.6f)}); }, false);
        }
    }
    buildBeach(g, seed);
    buildTunnel(g);
    for (auto& b : isles.bridges) buildSuspension(g, b);
    buildIslandSights(g, isles, seed);
    // ---- keys: scattered stilt houses, palms, a bar ----
    {
        Rng r(seed + 9);
        vec2 bp = glm::mix(K2a, K2b, 0.5f) + vec2(-20, 40); // the bar's lot stays clear
        vec2 keySegs[3][2] = {{K1a, K1b}, {K2a, K2b}, {K3a, K3b}};
        // Houses first, each with a lot of its own: back from the road and its lamps, off the beach, clear of the next one.
        // Then the palms, in what is left.
        std::vector<vec2> homes; std::vector<vec2> trees;
        auto clear = [&](vec2 p, float from) { for (auto& h : homes) if (std::max(std::fabs(p.x - h.x), std::fabs(p.y - h.y)) < from) return false; return true; };
        for (int k = 0; k < 3; k++) {
            vec2 a = keySegs[k][0], b = keySegs[k][1];
            vec2 d = glm::normalize(b - a), s(-d.y, d.x);
            float len = glm::length(b - a);
            for (float t = 20; t < len - 10; t += 9) {
                for (float sd : {-1.f, 1.f}) {
                    vec2 p = a + d * t + s * (sd * r.range(14, 60));
                    const bool home = r.chance(0.16f), tree = r.chance(0.6f);
                    float y = w.heightAt(p.x, p.y);
                    if (y < 0.5f) continue;
                    if (std::fabs(p.x - bp.x) < 24.f && std::fabs(p.y - bp.y) < 22.f) continue;
                    if (home) {
                        const vec2 q = a + d * t + s * (sd * std::max(24.f, std::fabs(glm::dot(p - a, s)))); bool dry = true; float lo = 1e9f, hi = -1e9f;
                        for (vec2 o : {vec2(-10, -10), vec2(10, -10), vec2(-10, 10), vec2(10, 10)}) { const float hh = w.heightAt(q.x + o.x, q.y + o.y); lo = std::min(lo, hh); hi = std::max(hi, hh); dry = dry && hh > 0.9f; }
                        if (dry && hi - lo < 1.2f && !onRoad(g, q, 15.f) && clear(q, 21.f) && (std::fabs(q.x - bp.x) > 32.f || std::fabs(q.y - bp.y) > 28.f)) { homes.push_back(q); BuildCtx bc{g, w.chunkAt(q.x, q.y), hi - 0.15f, District::Keys, r}; unit(g, q - vec2(9), q + vec2(9), hi, "House", false, [&] { buildHouse(bc, q - vec2(9), q + vec2(9)); }, false); continue; }
                    }
                    if (tree && !onRoad(g, p, 4.f)) trees.push_back(p);
                }
            }
        }
        for (vec2 p : trees) if (clear(p, 11.f)) {
            const float y = w.heightAt(p.x, p.y); ChunkData& ch = w.chunkAt(p.x, p.y);
            addPalm(ch, vec3(p.x, y, p.y), r.range(6, 11), r); ch.boxes.push_back({vec3(p.x, y + 2, p.y), vec3(0.3f, 2, 0.3f)});
        }
        // The bar on K2
        float by = w.heightAt(bp.x, bp.y);
        ChunkData& ch = w.chunkAt(bp.x, bp.y);
        BuildCtx bc{g, ch, by - 0.15f, District::Keys, r};
        { vec2 la, lz; buildLandmark(bc, bp - vec2(12, 9), bp + vec2(12, 9), LandmarkType::Bar, la, lz); }
    }
    airfield::level(g); airfield::build(g, seed);
    if (!getenv("BK_MAP")) international::build(g,seed);
    glades_homes::lots(g,seed);

    // ---- glades: shacks and swamp trees ----
    {
        Rng r(seed + 13);
        for (int i = 0; i < 260; i++) {
            vec2 p(r.range(-1880, -880), r.range(-1880, 380));
            float y = w.heightAt(p.x, p.y);
            if (y < 0.4f) continue;
            if (airfield::reserved(p, 34.f)) continue; // nothing tall by the runway
            if (glades_homes::reserved(p)) continue;
            bool shack = r.chance(0.08f);
            if (onRoad(g, p, shack ? 6.f : 1.5f)) continue;
            ChunkData& ch = w.chunkAt(p.x, p.y);
            if (shack) unit(g, p - vec2(5), p + vec2(5), y, "Shack", false, [&] {
                float turn = r.range(0, PI);
                vec3 c = pick(r, PAL_INDUSTRIAL);
                ch.main.addBoxSides(vec3(p.x, y + 1.8f, p.y), vec3(4, 1.8f, 3), c, MatParams(), rgb(0x7a6a5a), MatParams(MAT_ROOF), turn);
                ch.boxes.push_back({vec3(p.x, y + 1.8f, p.y), vec3(4, 1.8f, 3), glm::angleAxis(turn, vec3(0, 1, 0))});
            }, false); else {
                // cypress-like tree: trunk + stacked foliage blobs
                float h = r.range(5, 11);
                addPlant(ch, PlantKind::Cypress, vec3(p.x, y - 0.1f, p.y), h * 1.25f, r, 9);
                ch.boxes.push_back({vec3(p.x, y + 2, p.y), vec3(0.35f, 2, 0.35f)});
            }
        }
    }

    if (getenv("BK_RAMP_TRACE"))
        for (auto& e : w.edges) {
            const RoadNode *A = &w.nodes[e.a], *B = &w.nodes[e.b];
            if (!e.bridge || A->bridge == B->bridge) continue;
            if (A->bridge) std::swap(A, B);
            std::string hs;
            for (int k = 0; k <= 8; k++) { vec2 q = glm::mix(A->pos, B->pos, k / 8.f); hs += " " + std::to_string(w.heightAt(q.x, q.y) - lerpf(A->y, B->y, k / 8.f)).substr(0, 5); }
            LOGI("after: ramp %.0f,%.0f terrain-road:%s", A->pos.x, A->pos.y, hs.c_str());
        }
    g.scatter = false; layAreas(g); clearProps(g); plantBrushed(g); surfaceWaters(g);
    buildTerrain(g);
    if (getenv("BK_RAMP_TRACE")) {
        vec2 q(620, -1125);
        ChunkData& ch = w.chunkAt(q.x, q.y);
        for (auto& v : ch.main.verts) if (glm::length(vec2(v.pos[0], v.pos[2]) - q) < 8.f) LOGI("main v %.1f %.2f %.1f mat=%d", v.pos[0], v.pos[1], v.pos[2], v.params[0]);
        for (auto& v : ch.terrain[0].verts) if (glm::length(vec2(v.pos[0], v.pos[2]) - q) < 3.f) LOGI("terr v %.1f %.2f %.1f", v.pos[0], v.pos[1], v.pos[2]);
        LOGI("heightAt %.2f", w.heightAt(q.x, q.y));
    }
    if (getenv("BK_SEAMS")) checkSeams(g);
    clearGarageEntrances(g);
    buildMinimap(g);
    w.nodeEdges.assign(w.nodes.size(), {});
    for (size_t i = 0; i < w.edges.size(); i++) { w.nodeEdges[w.edges[i].a].push_back((int)i); w.nodeEdges[w.edges[i].b].push_back((int)i); }

    // a second shop of a kind is told apart by where it is
    for (size_t i = 0; i < w.landmarks.size(); i++)
        for (size_t j = 0; j < i; j++)
            if (w.landmarks[j].type == w.landmarks[i].type) { w.landmarks[i].name += std::string(", ") + districtName(w.districtAt(w.landmarks[i].pos.x, w.landmarks[i].pos.z)); break; }

    // Spawn in front of the safehouse, a block from the diner and the first job.
    for (auto& l : w.landmarks)
        if (l.type == LandmarkType::Safehouse) { w.spawnPos = l.pos + vec3(0, 0.1f, 4.f); w.spawnYaw = 0; }
    if (w.spawnPos == vec3(0)) w.spawnPos = vec3(1230, 3, -800);
    LOGI("World: %zu road nodes, %zu edges, %zu blocks, %zu landmarks, %zu parking spots",
         w.nodes.size(), w.edges.size(), g.blocks.size(), w.landmarks.size(), w.parking.size());
    if (getenv("BK_PARK_TRACE"))
        for (auto& l : w.landmarks)
            for (size_t i = 0; i < w.parking.size(); i++) {
                vec3 p = w.parking[i].pos;
                if (l.areaMx.x > l.areaMn.x && p.x > l.areaMn.x && p.x < l.areaMx.x && p.z > l.areaMn.y && p.z < l.areaMx.y)
                    LOGI("parking %zu at %.1f,%.1f inside %s area %.0f,%.0f..%.0f,%.0f", i, p.x, p.z, l.name.c_str(), l.areaMn.x, l.areaMn.y, l.areaMx.x, l.areaMx.y);
            }
    if (getenv("BK_LOTS")) { // debug: every pool behind its house and clear of everything
        int bad = 0;
        for (auto& p : g.yards) {
            const bool x = p.front >= 2; const float toward = p.front % 2 == 0 ? 1.f : -1.f; std::string why;
            const float gap = x ? toward * (p.house.x - p.pool.x) - p.hh.x - p.half.x : toward * (p.house.y - p.pool.y) - p.hh.y - p.half.y; // from the back wall to the water
            if (gap < 0.9f) why += " not behind the house";
            for (auto& e : w.edges) { const vec2 A = w.nodes[e.a].pos, d = w.nodes[e.b].pos - A; const float t = saturate(glm::dot(p.pool - A, d) / std::max(1e-3f, glm::dot(d, d))); if (glm::length(A + d * t - p.pool) < e.width * 0.5f + std::max(p.half.x, p.half.y) + 3.f) { why += " by the road"; break; } }
            for (int cz = 0; cz < CHUNKS; cz++) for (int cx = 0; cx < CHUNKS; cx++) for (auto& b : w.chunks[cz][cx].boxes) if (b.half.y > 0.2f) { const vec3 l = glm::abs(glm::conjugate(b.rot) * (vec3(p.pool.x, b.center.y, p.pool.y) - b.center)); if (l.x < b.half.x + p.half.x + 0.3f && l.z < b.half.z + p.half.y + 0.3f) { why += " into something"; cz = cx = CHUNKS; break; } }
            if (!why.empty()) { bad++; LOGI("pool at %.0f,%.0f, front %d:%s", p.pool.x, p.pool.y, p.front, why.c_str()); }
        }
        { // and every building clear of lamps, signs, poles, trees and roads
            int lamps_ = 0, trees_ = 0, roads_ = 0, pairs = 0, told = 0; auto in = [](const Gen::Footprint& f, vec2 q, float pad) { return std::fabs(q.x - f.c.x) < f.half.x + pad && std::fabs(q.y - f.c.y) < f.half.y + pad; };
            auto say = [&](const char* what, vec2 q, const Gen::Footprint& f) { if (!(f.half.x == 8.f && f.half.y == 4.5f) && !(f.half.x == 6.5f && f.half.y == 7.f) && told++ < 200) LOGI("building %.0f,%.0f (%.1f x %.1f): %s at %.1f,%.1f", f.c.x, f.c.y, f.half.x * 2, f.half.y * 2, what, q.x, q.y); };
            for (auto& row : w.chunks) for (auto& c : row) for (auto& f : g.footprints) {
                for (auto& l : c.lamps) if (const vec2 q(l.pos.x, l.pos.z); in(f, q, 0.25f)) { lamps_++; say("lamp or sign", q, f); }
                for (auto& t : c.plants) if (const vec2 q(t.pos.x, t.pos.z); (t.kind == PlantKind::Street || t.kind == PlantKind::Flame || t.kind == PlantKind::Palm) && in(f, q, 0.2f)) { trees_++; static const char* KIND[] = {"palm", "tree", "cypress", "street tree", "banana", "flame"}; say(KIND[(int)t.kind], q, f); }
                for (auto& b : c.boxes) if (b.half.y > 1.2f && std::max(b.half.x, b.half.z) < 0.45f && in(f, vec2(b.center.x, b.center.z), 0.1f) && b.center.y < w.heightAt(f.c.x, f.c.y) + 4.f) { trees_++; say("pole or trunk", vec2(b.center.x, b.center.z), f); }
            }
            for (size_t i = 0; i < g.footprints.size(); i++) { auto& f = g.footprints[i];
                for (auto& e : w.edges) { const vec2 A = w.nodes[e.a].pos, d = w.nodes[e.b].pos - A; bool hit = false; if (e.bridge && std::min(w.nodes[e.a].y, w.nodes[e.b].y) > 6.f) continue;
                    for (float t = 0; t <= 1.f && !hit; t += 1.f / std::max(1.f, glm::length(d) / 2.f)) { const vec2 q = A + d * t, n = glm::clamp(q, f.c - f.half, f.c + f.half); hit = glm::length(q - n) < e.width * 0.5f + 0.3f; if (hit) say("road", q, f); } roads_ += hit; }
                for (size_t k = i + 1; k < g.footprints.size(); k++) { auto& o = g.footprints[k]; const vec2 gap = glm::abs(f.c - o.c) - f.half - o.half; if (gap.x < -0.4f && gap.y < -0.4f && glm::length(f.c - o.c) > 1.f) { // the storeys of a tower have the same middle
                    pairs++; say("another building", o.c, f); } } }
            LOGI("buildings: %zu; %d with a lamp or sign in them, %d with a trunk or pole, %d on a road, %d in each other", g.footprints.size(), lamps_, trees_, roads_, pairs);
        }
        LOGI("lots: %zu house pools, %d bad", g.yards.size(), bad); if (!g.yards.empty()) for (int i = 0; i < 3; i++) { auto& p = g.yards[g.yards.size() * i / 3]; LOGI("pool %d at %.0f,%.0f house %.0f,%.0f front %d", i, p.pool.x, p.pool.y, p.house.x, p.house.y, p.front); }
    }
    for (auto& l : w.landmarks)
        LOGI("  %-26s door %.0f,%.0f%s counter %.1f,%.1f", l.name.c_str(), l.pos.x, l.pos.z, l.enterable ? " (walk-in)" : "", l.counter.x, l.counter.z);
}

// What the lights at a junction show; they are put up in junctions.inl.
Signal WorldData::signalAt(int node, vec2 dir, float t) const {
    // seconds: main road green, amber, everyone red, then the same for the road across
    static const auto T = [] { std::array<float, 3> v{15.f, 14.f, 14.f}; if (const char* e = getenv("BK_WAVE")) sscanf(e, "%f,%f,%f", &v[0], &v[1], &v[2]); return v; }();
    const float G0 = T[0], G1 = T[1]; constexpr float Y = 3.2f, R = 1.4f; const float CYCLE = G0 + G1 + 2 * (Y + R);
    const RoadNode& n = nodes[node];
    float c = t - (std::fabs(n.main.x) * n.pos.x + std::fabs(n.main.y) * n.pos.y) / T[2]; // a green wave along the main road
    c -= std::floor(c / CYCLE) * CYCLE;
    bool main = std::fabs(glm::dot(dir, n.main)) > 0.85f; // a boulevard meets the streets at half a right angle
    float G = main ? G0 : G1, into = main ? c : c - (G0 + Y + R);
    if (into < 0) into += CYCLE;
    Signal s;
    s.light = into < G ? Signal::Green : into < G + Y ? Signal::Amber : Signal::Red;
    s.left = into < G ? G - into : into < G + Y ? G + Y - into : CYCLE - into;
    s.since = into < G ? into : into < G + Y ? into - G : into - G - Y;
    s.walk = into > 0.4f && into < 4.5f;
    s.hurry = !s.walk && into < G - 1.f;
    return s;
}

vec3 lampColour(vec3 p) {
    uint32_t h = hash2i((int)std::floor(p.x / 330.f), (int)std::floor(p.z / 330.f), 23) % 10;
    return h < 4 ? vec3(1.0f, 0.86f, 0.66f) : vec3(1.0f, 0.72f, 0.42f);
}
void buildStreetLamp(MeshBuilder& mb) { addStreetLamp(mb, vec3(0), vec3(1, 0, 0)); }

// ------------------------------------------------------------------ the World Builder's models (prefabs.h)
#include "world/prefabs.h"
#include "builder/document.h"
namespace {
#include "world/waterfront.inl"
#include "world/prefabs.inl"
}
namespace prefabs {
const std::vector<Info>& all() { static const std::vector<Info> v = [] { std::vector<Info> o; for (auto& i : shelf::items()) o.push_back(i.info); return o; }(); return v; }
const Info* find(const std::string& id) { for (auto& i : all()) if (id == i.id) return &i; return nullptr; }
static std::map<std::string, std::unique_ptr<Model>>& learned() { static std::map<std::string, std::unique_ptr<Model>> m; return m; }
const Model* model(const std::string& id) {
    static std::map<std::string, std::unique_ptr<Model>> made; auto it = made.find(id); if (it != made.end()) return it->second.get(); if (auto l = learned().find(id); l != learned().end()) return l->second.get();
    for (auto& i : shelf::items()) if (id == i.info.id) { auto m = std::make_unique<Model>(); if (!shelf::make(i, *m)) m.reset(); return (made[id] = std::move(m)).get(); }
    return nullptr;
}
void learn(const builder::Prefab& p) {
    if (find(p.id) || learned().count(p.id)) return; auto m = std::make_unique<Model>(); const vec3 lo(p.min[0], p.min[1], p.min[2]), hi(p.max[0], p.max[1], p.max[2]), c = (lo + hi) * 0.5f, h = (hi - lo) * 0.5f;
    if (!p.mesh.empty()) for (auto& f : p.faces) {
        auto at = [&](int i) { auto& v = p.vertices[f[i]]; return vec3(v[0], v[1], v[2]); }; const vec3 a = at(0), b = at(1), d = at(2), n = glm::cross(b - a, d - a); if (glm::length(n) < 1e-7f) continue;
        const uint32_t first = (uint32_t)m->near_.verts.size(); for (vec3 q : {a, b, d}) m->near_.vertex(q, glm::normalize(n), rgb(f[3]), vec2(0), MatParams()); m->near_.tri(first, first + 1, first + 2);
    } else {
        const bool shop = p.recipe == "workshop"; m->near_.addBox(c, h, shop ? vec3(0.74f, 0.69f, 0.57f) : vec3(0.58f, 0.37f, 0.2f), MatParams());
        if (shop) { m->near_.addBox(c + vec3(0, h.y, 0), h * vec3(1.04f, 0.055f, 1.04f), vec3(0.26f, 0.32f, 0.38f), MatParams()); m->near_.addBox(c + vec3(0, -0.2f * h.y, h.z), vec3(h.x * 0.44f, h.y * 0.8f, 0.05f), vec3(0.31f, 0.37f, 0.41f), MatParams()); }
    }
    if (p.collision == "box") m->boxes.push_back({c, h}); m->far_ = m->near_; m->mn = lo; m->mx = hi; learned()[p.id] = std::move(m);
}
float frontOf(const std::string& id) { const Info* i = find(id); return i ? i->front * PI / 180 : 0.f; }
vec3 bay(const Placed& p, int i) { const Model* m = model(p.model); return p.pos + p.rot * ((m && i < (int)m->bays.size() ? m->bays[i] : vec3(0)) * p.scale); }
bool blocks(const Placed& p, vec3 q, float pad, bool any) { // any: a small thing counts as well
    const Model* m = model(p.model); if (!m) return false; const vec3 lo = m->mn * p.scale, hi = m->mx * p.scale; if (!any && hi.x - lo.x < 3.f && hi.z - lo.z < 3.f) return false; const vec3 l = glm::conjugate(p.rot) * (q - p.pos); if (l.y < -4.f || l.y > hi.y + 1.f) return false;
    return (l.x > lo.x - pad && l.x < hi.x + pad && l.z > lo.z - pad && l.z < hi.z + pad) || (m->gate.y > m->gate.x && l.x > m->gate.x * p.scale.x && l.x < m->gate.y * p.scale.x && l.z > 0 && l.z < hi.z + 9.f);
}
void settle(WorldData& w, const Placed& p) {
    const Model* m = model(p.model); if (!m) { LOGE("No model %s", p.model.c_str()); return; }
    w.placed.push_back(p);
    std::erase_if(w.parking, [&](auto& s) { return blocks(p, s.pos, 1.8f, true); });
    for (auto& row : w.chunks) for (auto& c : row) for (size_t i = c.plants.size(); i-- > 0;) if (const vec3 at = c.plants[i].pos; glm::length(at - p.pos) < 60.f && blocks(p, at, 0.3f)) {
        for (int z = -1; z <= 1; z += 2) for (int x = -1; x <= 1; x += 2) std::erase_if(w.chunkAt(at.x + x, at.z + z).boxes, [&](auto& b) { return !b.placed && b.half.x < 0.5f && b.half.z < 0.5f && glm::length(vec2(b.center.x - at.x, b.center.z - at.z)) < 0.6f; }); // and its trunk
        c.plants.erase(c.plants.begin() + i); }
    for (auto b : m->boxes) { b.center = p.pos + p.rot * (b.center * p.scale); b.half *= p.scale; b.rot = p.rot * b.rot; b.placed = true; w.chunkAt(b.center.x, b.center.z).boxes.push_back(b); }
    for (auto& k : m->parks) { const vec3 f = p.rot * vec3(std::sin(k.w), 0, std::cos(k.w)); ParkingSpot s; s.pos = p.pos + p.rot * (vec3(k) * p.scale); s.yaw = std::atan2(f.x, f.z); s.district = District::Port; s.lot = s.import = true; w.parking.push_back(s); }
    for (auto t : m->plants) { t.pos = p.pos + p.rot * (t.pos * p.scale); t.height *= p.scale.y; w.chunkAt(t.pos.x, t.pos.z).plants.push_back(t); }
}
}
