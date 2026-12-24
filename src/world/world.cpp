#include "world/world.h"
#include "game/vehicle.h"
#include <SDL3/SDL.h>
#include <cstring>

static uint16_t toHalf(float f) {
    uint32_t x; memcpy(&x, &f, 4);
    uint32_t sign = (x >> 16) & 0x8000;
    int32_t e = ((x >> 23) & 0xff) - 127 + 15;
    uint32_t m = x & 0x7fffff;
    if (e <= 0) return (uint16_t)sign;
    if (e >= 31) return (uint16_t)(sign | 0x7c00);
    return (uint16_t)(sign | (e << 10) | (m >> 13));
}

bool World::init(Renderer& r, Physics& p, uint32_t seed) {
    Uint64 t0 = SDL_GetTicks();
    generateWorld(data, seed);
    Uint64 t1 = SDL_GetTicks();
    size_t tris = 0;
    for (int z = 0; z < CHUNKS; z++)
        for (int x = 0; x < CHUNKS; x++) {
            ChunkData& c = data.chunks[z][x];
            ChunkGpu& g = gpu[z][x];
            g.mn = vec2(HM_ORIGIN + x * CHUNK_SIZE, HM_ORIGIN + z * CHUNK_SIZE);
            g.mx = g.mn + vec2(CHUNK_SIZE);
            for (int l = 0; l < 2; l++) g.terrain[l] = r.createMesh(c.terrain[l]);
            g.main = r.createMesh(c.main);
            g.farMesh = r.createMesh(c.farMesh);
            g.detail = r.createMesh(c.detail);
            tris += (c.terrain[0].idx.size() + c.main.idx.size() + c.detail.idx.size()) / 3;
            p.addStaticBoxes(c.boxes);
            // free CPU copies
            c.terrain[0] = {}; c.terrain[1] = {}; c.main = {}; c.farMesh = {}; c.detail = {};
            c.boxes.shrink_to_fit(); // kept: cover and foot pathfinding use them
        }
    p.addHeightfield(data.height, HM_N, HM_ORIGIN, HM_STEP);
    std::vector<uint16_t> half(data.height.size());
    for (size_t i = 0; i < half.size(); i++) half[i] = toHalf(data.height[i]);
    r.setHeightmap(half, HM_N, HM_ORIGIN, HM_N * HM_STEP, WATER_LEVEL);
    buildRoadCells();
    r.setTunnel(data.tunnel.a, data.tunnel.b, data.tunnel.half, data.tunnel.cut);
    r.setMapImage(data.mapImage, WorldData::MAP_RES, WorldData::MAP_RES);
    LOGI("World generated in %llu ms, uploaded in %llu ms, %zu full-detail triangles",
         (unsigned long long)(t1 - t0), (unsigned long long)(SDL_GetTicks() - t1), tris);
    return true;
}

void World::destroy(Renderer& r) {
    for (auto& row : gpu)
        for (auto& g : row) {
            for (auto* m : g.terrain) r.destroyMesh(m);
            r.destroyMesh(g.main); r.destroyMesh(g.farMesh); r.destroyMesh(g.detail);
            g = {};
        }
}

void World::submit(Renderer& r, dvec3 cam, const QualitySettings& q, bool tight) {
    InstanceData inst;
    vec3 t = -vec3(cam);
    inst.row0 = vec4(1, 0, 0, t.x); inst.row1 = vec4(0, 1, 0, t.y); inst.row2 = vec4(0, 0, 1, t.z);
    vec2 c2((float)cam.x, (float)cam.z);
    float scale = q.viewDistance / 2600.f;
    for (auto& row : gpu)
        for (auto& g : row) {
            vec2 cl = glm::clamp(c2, g.mn, g.mx);
            float d = glm::length(cl - c2);
            if (d > q.viewDistance) continue;
            bool nearLod = d < 520.f * std::max(scale, 0.6f);
            static const bool noTerrain = getenv("BK_NO_TERRAIN") != nullptr;
            if (!noTerrain) r.draw(nearLod ? g.terrain[0] : g.terrain[1], inst, d < q.shadowDistance, 0, d + 60.f); // after the buildings and roads that cover it
            if (d < 950.f * std::max(scale, 0.55f)) r.draw(g.main, inst, d < q.shadowDistance, tight && d < 2.f, d);
            else r.draw(g.farMesh, inst, false, 0, d);
            if (d < 380.f * std::max(scale, 0.6f)) r.draw(g.detail, inst, d < q.shadowDistance * 0.7f, d < 2.f, d);
        }
}

static constexpr float ROAD_CELL = 64.f;
static constexpr int ROAD_N = (int)(2 * WORLD_HALF / ROAD_CELL);

void World::buildRoadCells() {
    roadCells.assign(ROAD_N * ROAD_N, {});
    for (size_t i = 0; i < data.edges.size(); i++) {
        const RoadEdge& e = data.edges[i];
        if (e.type == RoadType::Dirt) continue;
        vec2 a = data.nodes[e.a].pos, b = data.nodes[e.b].pos;
        int steps = std::max(1, (int)(glm::length(b - a) / 16.f));
        for (int k = 0; k <= steps; k++) {
            vec2 q = glm::mix(a, b, k / (float)steps);
            for (int dz = -1; dz <= 1; dz++)
                for (int dx = -1; dx <= 1; dx++) {
                    int x = (int)((q.x + dx * 16.f + WORLD_HALF) / ROAD_CELL), z = (int)((q.y + dz * 16.f + WORLD_HALF) / ROAD_CELL);
                    if (x < 0 || z < 0 || x >= ROAD_N || z >= ROAD_N) continue;
                    auto& c = roadCells[z * ROAD_N + x];
                    if (c.empty() || c.back() != i) c.push_back((uint16_t)i);
                }
        }
    }
}

bool World::paved(vec2 p) const {
    int x = (int)((p.x + WORLD_HALF) / ROAD_CELL), z = (int)((p.y + WORLD_HALF) / ROAD_CELL);
    if (x < 0 || z < 0 || x >= ROAD_N || z >= ROAD_N || roadCells.empty()) return false;
    for (uint16_t i : roadCells[z * ROAD_N + x]) {
        const RoadEdge& e = data.edges[i];
        vec2 a = data.nodes[e.a].pos, ab = data.nodes[e.b].pos - a;
        float t = saturate(glm::dot(p - a, ab) / std::max(glm::dot(ab, ab), 1e-3f));
        if (glm::length(a + ab * t - p) < e.width * 0.5f + 4.f) return true;
    }
    for (auto& l : data.landmarks) if (l.type == LandmarkType::Airstrip && p.x > l.areaMn.x && p.x < l.areaMx.x && p.y > l.areaMn.y && p.y < l.areaMx.y) return true;
    District d = data.districtAt(p.x, p.y);
    return d == District::Downtown || d == District::Midtown || d == District::Industrial || d == District::Meridian || d == District::Port;
}

vec3 World::nearestRoadPoint(vec3 p) const {
    float best = 1e9f; vec3 out = data.spawnPos;
    for (auto& n : data.nodes) {
        if (n.bridge) continue;
        float d = glm::length(n.pos - vec2(p.x, p.z));
        if (d < best) { best = d; out = vec3(n.pos.x, n.y + 0.2f, n.pos.y); }
    }
    return out;
}
