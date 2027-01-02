#include "world/world.h"
#include "world/nightlight.h"
#include "world/prefabs.h"
#include "world/harbor.h"
#include "builder/port.h"
#include "builder/layer.h"
#include "game/vehicle.h"
#include <SDL3/SDL.h>
#include <cstring>
#include <atomic>
#include <thread>

static uint16_t toHalf(float f) {
    uint32_t x; memcpy(&x, &f, 4);
    uint32_t sign = (x >> 16) & 0x8000;
    int32_t e = ((x >> 23) & 0xff) - 127 + 15;
    uint32_t m = x & 0x7fffff;
    if (e <= 0) return (uint16_t)sign;
    if (e >= 31) return (uint16_t)(sign | 0x7c00);
    return (uint16_t)(sign | (e << 10) | (m >> 13));
}

static uint64_t sum(const void* d, size_t n, uint64_t h) { const uint64_t* p = (const uint64_t*)d; for (size_t i = 0; i < n / 8; i++) { h ^= p[i]; h *= 0x9E3779B97F4A7C15ull; h ^= h >> 29; } return h; }
static uint64_t sum(const MeshBuilder& m) { return m.idx.empty() ? 0 : sum(m.idx.data(), m.idx.size() * 4 & ~size_t(7), sum(m.verts.data(), m.verts.size() * sizeof(Vertex), m.verts.size() * 31 + m.idx.size())); }
void World::weigh(const WorldData& d, std::vector<ChunkSum>& out) {
    out.clear(); for (auto& row : d.chunks) for (auto& c : row) { ChunkSum k; int i = 0; for (auto* m : {&c.terrain[0], &c.terrain[1], &c.main, &c.farMesh, &c.detail, &c.front, &c.trim, &c.fence[0], &c.fence[1]}) k.mesh[i++] = sum(*m); k.boxes = c.boxes.size(); for (auto& b : c.boxes) k.boxes = sum(&b.center, 40, k.boxes * 3 + b.post); out.push_back(k); }
}
std::unique_ptr<World::Next> World::build(uint32_t seed, const MapEdits& edits) { // any thread; touches nothing of the running world
    auto n = std::make_unique<Next>(); n->data = std::make_unique<WorldData>(); generateWorld(*n->data, seed, &edits); n->night = bakeNightLight(*n->data); weigh(*n->data, n->sums); return n;
}
// The city as it is now, put in place of the one that stands: only the blocks that differ are sent to the graphics card.
void World::replace(Renderer& r, Physics& p, Next& n) {
    const double t = nowMs(); const std::vector<Placed> keep = data.placed; for (auto id : placedBodies) p.removeBody(id); placedBodies.clear(); for (auto& v : vessels) p.removeBody(v.body); vessels.clear();
    for (auto& f : fallen) p.removeBody(f.body); fallen.clear(); for (auto& l : lamps) if (!l.gone && l.fallen < 0) p.removeBody(l.body); lamps.clear(); lampCells.assign(CHUNKS * CHUNKS, {}); for (auto* m : signMesh) r.destroyMesh(m); signMesh.clear();
    data = std::move(*n.data); for (auto& s : data.signs) signMesh.push_back(r.createMesh(s)); nightBase = std::move(n.night); mapCover(); int changed = 0; std::vector<int> stale;
    for (int z = 0; z < CHUNKS; z++) for (int x = 0; x < CHUNKS; x++) { const int i = z * CHUNKS + x; ChunkData& c = data.chunks[z][x]; ChunkGpu& g = gpu[z][x]; GpuMesh** to[7] = {&g.terrain[0], &g.terrain[1], &g.main, &g.farMesh, &g.detail, &g.front, &g.trim}; MeshBuilder* from[7] = {&c.terrain[0], &c.terrain[1], &c.main, &c.farMesh, &c.detail, &c.front, &c.trim}; bool any = false;
        for (int k = 0; k < 7; k++) if (n.sums[i].mesh[k] != sums[i].mesh[k]) { r.destroyMesh(*to[k]); *to[k] = r.createMesh(*from[k]); any = true; } if (any) { changed++; stale.push_back(i); }
        if (n.sums[i].boxes != sums[i].boxes || solid[i].parts != c.boxes.size()) { p.removeBody(solid[i].body); solid[i] = {p.addStaticBoxes(c.boxes), c.boxes.size()}; }
        for (auto& l : c.lamps) { lampCells[i].push_back((int)lamps.size()); lamps.push_back({l.pos, l.arm, {}, -1, l.sign, l.node}); lamps.back().body = standPost(p, lamps.back()); } }
#ifndef __ANDROID__
    if (r.quality.fineSky && !stale.empty()) { std::atomic<size_t> next{0}; std::vector<std::thread> pool; auto work = [&] { for (size_t i; (i = next++) < stale.size();) voxels.add(stale[i], data.chunks[stale[i] / CHUNKS][stale[i] % CHUNKS]); }; for (int i = 1; i < std::clamp((int)std::thread::hardware_concurrency(), 1, 12); i++) pool.emplace_back(work); work(); for (auto& th : pool) th.join(); voxels.ground(data); }
#endif
    while (!flat.empty()) dropFlat(r, flat.size() - 1); for (int i = 0; i < CHUNKS * CHUNKS; i++) if (n.sums[i].mesh[7] != sums[i].mesh[7] || n.sums[i].mesh[8] != sums[i].mesh[8]) takeFences(data.chunks[i / CHUNKS][i % CHUNKS], i); for (int i = 0; i < CHUNKS * CHUNKS; i++) { auto& f = fences[i]; if (!f.down.empty()) { std::fill(f.down.begin(), f.down.end(), 0); } raiseFences(r, p, i); data.chunks[i / CHUNKS][i % CHUNKS].fence[0] = {}; data.chunks[i / CHUNKS][i % CHUNKS].fence[1] = {}; } mapFences();
    for (auto& row : data.chunks) for (auto& c : row) { c.terrain[0] = {}; c.terrain[1] = {}; c.main = {}; c.farMesh = {}; c.detail = {}; c.front = {}; c.trim = {}; }
    p.removeBody(ground); ground = p.addHeightfield(data.height, HM_N, HM_ORIGIN, HM_STEP); std::vector<uint16_t> half(data.height.size()); for (size_t i = 0; i < half.size(); i++) half[i] = toHalf(data.height[i]); r.setHeightmap(half, HM_N, HM_ORIGIN, HM_N * HM_STEP, WATER_LEVEL);
    buildRoadCells(); for (auto& g : grassCells) g.x = INT_MIN; sums = std::move(n.sums); before.clear(); parkingBefore.clear(); setPlaced(r, p, keep); raiseWaters(r); drawPlaced(); r.setMapImage(data.mapImage, WorldData::MAP_RES, WorldData::MAP_RES); LOGI("World replaced in %.0f ms, %d blocks changed", nowMs() - t, changed);
}

bool World::init(Renderer& r, Physics& p, uint32_t seed) {
    Uint64 t0 = SDL_GetTicks();
    { const MapEdits edits = builder::editsOf(builder::current()); generateWorld(data, seed, &edits); }
    if (editable) weigh(data, sums);
    if (const char* c = getenv("BK_CLOCK")) clock = (float)atof(c); // debug: where the ships and the lights have got to
    builder::prepare(data, seed);
    Uint64 t1 = SDL_GetTicks();
    size_t tris = 0;
    lampCells.assign(CHUNKS * CHUNKS, {}); fences = std::vector<Fences>(CHUNKS * CHUNKS);
    for (int k = 0; k < (int)PlantKind::COUNT; k++)
        for (int s = 0; s < PLANT_SHAPES; s++)
            for (int l = 0; l < PLANT_LODS; l++) plantMesh[k][s][l] = r.createMesh(buildPlant((PlantKind)k, s, l));
    for (int s = 0; s < GRASS_SHAPES; s++) grassMesh[s] = r.createMesh(buildGrassPatch(s));
    { MeshBuilder mb; buildStreetLamp(mb); lampMesh = r.createMesh(mb); }
    for (auto& s : data.signs) signMesh.push_back(r.createMesh(s));
    nightBase = bakeNightLight(data);
    mapCover();
#ifndef __ANDROID__
    if (r.quality.fineSky) { // blocks for bounced light, several chunks at a time
        const double t = nowMs(); std::atomic<int> next{0}; std::vector<std::thread> pool;
        auto work = [&] { for (int i; (i = next++) < CHUNKS * CHUNKS;) voxels.add(i, data.chunks[i / CHUNKS][i % CHUNKS]); };
        for (int i = 1; i < std::clamp((int)std::thread::hardware_concurrency(), 1, 12); i++) pool.emplace_back(work);
        work(); for (auto& th : pool) th.join();
        voxels.ground(data);
        LOGI("Blocks for bounced light: %.0f ms", nowMs() - t);
    }
#endif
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
            g.front = r.createMesh(c.front);
            g.trim = r.createMesh(c.trim);
            tris += (c.terrain[0].idx.size() + c.main.idx.size() + c.detail.idx.size() + c.front.idx.size() + c.trim.idx.size()) / 3;
            solid.push_back({p.addStaticBoxes(c.boxes), c.boxes.size()});
            takeFences(c, z * CHUNKS + x); raiseFences(r, p, z * CHUNKS + x); tris += (fences[z * CHUNKS + x].geo[0].idx.size() + fences[z * CHUNKS + x].geo[1].idx.size()) / 3;
            // free CPU copies
            c.terrain[0] = {}; c.terrain[1] = {}; c.main = {}; c.farMesh = {}; c.detail = {}; c.front = {}; c.trim = {};
            for (auto& l : c.lamps) { lampCells[z * CHUNKS + x].push_back((int)lamps.size()); lamps.push_back({l.pos, l.arm, {}, -1, l.sign, l.node}); lamps.back().body = standPost(p, lamps.back()); }
            c.boxes.shrink_to_fit(); // kept: cover and foot pathfinding use them
        }
    ground = p.addHeightfield(data.height, HM_N, HM_ORIGIN, HM_STEP);
    setPlaced(r, p, builder::placedOf(builder::current()));
    std::vector<uint16_t> half(data.height.size());
    for (size_t i = 0; i < half.size(); i++) half[i] = toHalf(data.height[i]);
    r.setHeightmap(half, HM_N, HM_ORIGIN, HM_N * HM_STEP, WATER_LEVEL);
    buildRoadCells();
    r.setTunnel(data.tunnel.a, data.tunnel.b, data.tunnel.half, data.tunnel.cut);
    raiseWaters(r); drawPlaced(); r.setMapImage(data.mapImage, WorldData::MAP_RES, WorldData::MAP_RES);
    LOGI("World generated in %llu ms, uploaded in %llu ms, %zu full-detail triangles",
         (unsigned long long)(t1 - t0), (unsigned long long)(SDL_GetTicks() - t1), tris);
    return true;
}

void World::setPlaced(Renderer& r, Physics& p, const std::vector<Placed>& all) {
    builder::models(); // makes sure that those from files are known
    if (before.empty()) { if (editable) { for (auto& row : data.chunks) for (auto& c : row) before.push_back({c.boxes, c.plants}); parkingBefore = data.parking; } }
    else { size_t i = 0; for (auto& row : data.chunks) for (auto& c : row) { c.boxes = before[i].boxes; c.plants = before[i].plants; i++; } data.parking = parkingBefore; }
    for (auto id : placedBodies) p.removeBody(id); placedBodies.clear(); for (auto& v : vessels) p.removeBody(v.body); vessels.clear(); data.placed.clear();
    std::vector<uint8_t> redo(CHUNKS * CHUNKS, 0); while (!flat.empty()) { redo[flat.back().at.chunk] = 1; dropFlat(r, flat.size() - 1); }
    for (int i = 0; i < (int)fences.size(); i++) { auto& f = fences[i]; std::fill(f.down.begin(), f.down.end(), 0); if (f.bays.size() == f.own) continue; redo[i] = 1; f.bays.resize(f.own); for (int k = 0; k < 2; k++) { f.geo[k].verts.resize(f.verts[k]); f.geo[k].idx.resize(f.idx[k]); } }
    for (Placed o : all) {
        const prefabs::Model* m = prefabs::model(o.model); if (!m) continue;
        if (const float land = std::max(data.heightAt(o.pos.x, o.pos.z), 0.f); o.pos.y < land - 8.f) { LOGI("%s was %.0f m under the ground: put back on it", o.id.c_str(), land - o.pos.y); o.pos.y = land; } // pulled down by a slip of the mouse
        prefabs::settle(data, o);
        if (o.model.rfind("port.crane", 0) == 0) for (const char* part : {"moving.trolley", "moving.spreader", "moving.rope", "moving.box0", "moving.box1", "moving.box2", "moving.box3", "moving.box4", "moving.box5"}) shapeOf(r, part);
        for (size_t i = 0; i < o.slips.size(); i++) if (o.slips[i].every > 0) { for (auto* b : {"boat.white", "boat.blue", "boat.red"}) shapeOf(r, b); vessels.push_back({data.placed.size() - 1, 0, p.addMovingBoxes(prefabs::model("boat.white")->boxes, vec3(o.pos.x, -300.f - 40.f * vessels.size(), o.pos.z), quat(1, 0, 0, 0)), (int)i}); }
        if (harbor::berth(o.model)) { shapeOf(r, o.model); const char* other = o.model == "port.berth" ? "moving.ship" : "moving.coaster"; shapeOf(r, other); for (int k = 0; k < 2; k++) vessels.push_back({data.placed.size() - 1, k, p.addMovingBoxes(prefabs::model(k ? other : o.model.c_str())->boxes, vec3(o.pos.x, -300.f - 40.f * vessels.size(), o.pos.z), o.rot)}); continue; }
        std::vector<CollisionBox> mine = m->boxes; for (auto& b : mine) { b.center = o.pos + o.rot * (b.center * o.scale); b.half *= o.scale; b.rot = o.rot * b.rot; }
        if (!m->fences.empty()) { const int i = std::clamp((int)((o.pos.z - HM_ORIGIN) / CHUNK_SIZE), 0, CHUNKS - 1) * CHUNKS + std::clamp((int)((o.pos.x - HM_ORIGIN) / CHUNK_SIZE), 0, CHUNKS - 1); auto& f = fences[i]; redo[i] = 1; const mat4 at = glm::translate(mat4(1.f), o.pos) * glm::mat4_cast(o.rot) * glm::scale(mat4(1.f), o.scale); uint32_t was[2]; for (int k = 0; k < 2; k++) { was[k] = (uint32_t)f.geo[k].verts.size(); if (!m->fence[k].empty()) f.geo[k].append(m->fence[k], at); }
            for (FenceBay b : m->fences) { b.a = vec3(at * vec4(b.a, 1)); b.b = vec3(at * vec4(b.b, 1)); b.height *= o.scale.y; b.box.center = vec3(at * vec4(b.box.center, 1)); b.box.half *= o.scale; b.box.rot = o.rot * b.box.rot; for (int k = 0; k < 2; k++) { b.from[k] += was[k]; b.to[k] += was[k]; } f.bays.push_back(b); } }
        if (const JPH::BodyID id = p.addStaticBoxes(mine); !id.IsInvalid()) placedBodies.push_back(id);
        if (!shapes.count(o.model)) shapes[o.model] = {m->near_.empty() ? nullptr : r.createMesh(m->near_), m->far_.empty() ? nullptr : r.createMesh(m->far_), std::max(glm::length(m->mn), glm::length(m->mx))};
    }
    { bool any = false; for (int i = 0; i < (int)redo.size(); i++) if (redo[i]) { raiseFences(r, p, i); any = true; } if (any || fenceCells.empty()) mapFences(); }
    if (!nightBase.empty()) { auto lit = nightBase; lightPlaced(lit, data); r.setNightLight(lit, NIGHT_N); if (!editable) nightBase = {}; }
    size_t k = 0; for (auto& row : data.chunks) for (auto& c : row) { // where a tree has gone or come back
        std::vector<CollisionBox> own; for (auto& b : c.boxes) if (!b.placed) own.push_back(b); if (k < solid.size() && own.size() != solid[k].parts) { if (!solid[k].body.IsInvalid()) p.removeBody(solid[k].body); solid[k] = {p.addStaticBoxes(own), own.size()}; } k++; }
    for (auto& l : lamps) if (l.node < 0) { bool gone = false; for (auto& o : data.placed) gone = gone || (glm::length(o.pos - l.pos) < 60.f && prefabs::blocks(o, l.pos, 0.3f)); if (gone != l.gone) { l.gone = gone; if (l.fallen < 0) { if (gone) { p.removeBody(l.body); l.body = {}; } else l.body = standPost(p, l); } } }
}

GpuMesh* World::shapeOf(Renderer& r, const std::string& model) {
    if (auto it = shapes.find(model); it != shapes.end()) return it->second.whole; const prefabs::Model* m = prefabs::model(model); if (!m) return nullptr;
    shapes[model] = {m->near_.empty() ? nullptr : r.createMesh(m->near_), m->far_.empty() ? nullptr : r.createMesh(m->far_), std::max(glm::length(m->mn), glm::length(m->mx))}; return shapes[model].whole;
}

void World::destroy(Renderer& r) {
    while (!flat.empty()) dropFlat(r, flat.size() - 1); for (auto& f : fences) for (auto*& m : f.mesh) { r.destroyMesh(m); m = nullptr; }
    for (auto& [id, s] : shapes) { r.destroyMesh(s.whole); r.destroyMesh(s.plain); } shapes.clear(); placedBodies.clear();
    for (auto*& m : waterMesh) { r.destroyMesh(m); m = nullptr; }
    r.destroyMesh(lampMesh); lampMesh = nullptr;
    for (auto m : signMesh) r.destroyMesh(m);
    signMesh.clear();
    for (auto& kind : plantMesh) for (auto& shape : kind) for (auto& m : shape) { r.destroyMesh(m); m = nullptr; }
    for (auto& m : grassMesh) { r.destroyMesh(m); m = nullptr; }
    for (auto& row : gpu)
        for (auto& g : row) {
            for (auto* m : g.terrain) r.destroyMesh(m);
            r.destroyMesh(g.main); r.destroyMesh(g.farMesh); r.destroyMesh(g.detail); r.destroyMesh(g.front); r.destroyMesh(g.trim);
            g = {};
        }
}

void World::nightLamps(vec3 focus, std::vector<Lighting::Lamp>& out) const {
    out.clear();
    const int cx = (int)((focus.x + WORLD_HALF) / CHUNK_SIZE), cz = (int)((focus.z + WORLD_HALF) / CHUNK_SIZE); const float R = 75.f;
    for (int z = std::max(0, cz - 1); z <= std::min(CHUNKS - 1, cz + 1); z++)
        for (int x = std::max(0, cx - 1); x <= std::min(CHUNKS - 1, cx + 1); x++)
            for (int i : lampCells[z * CHUNKS + x]) {
                const Lamp& l = lamps[i];
                if (l.thin() || l.gone || l.fallen >= 0) continue;
                // where the lamp head hangs: the same places as in nightlight.cpp
                const bool node = l.node >= 0;
                vec2 at = vec2(l.pos.x, l.pos.z) + (node ? glm::normalize(l.arm + vec2(-l.arm.y, l.arm.x)) * 4.f : l.arm * 1.8f);
                if (glm::length(at - vec2(focus.x, focus.z)) + std::max(0.f, std::fabs(l.pos.y - focus.y) - 8.f) * 3.f > R) continue;
                vec3 c = lampColour(l.pos); const float h2 = node ? 60.f : 52.f;
                out.push_back({vec3(at.x, l.pos.y + std::sqrt(h2), at.y), std::max(c.x, std::max(c.y, c.z)) * (node ? 0.8f : 1.f), h2, c});
            }
}

void World::submit(Renderer& r, dvec3 cam, const QualitySettings& q, bool tight, float alpha) {
    if (q.gi > 0) { std::vector<uint32_t> blocks; dvec3 corner; if (voxels.follow(data, cam, blocks, corner)) r.setVoxels(std::move(blocks), Voxels::NX, Voxels::NY, Voxels::NZ, Voxels::SIZE, corner); }
    InstanceData inst;
    vec3 t = -vec3(cam);
    inst.row0 = vec4(1, 0, 0, t.x); inst.row1 = vec4(0, 1, 0, t.y); inst.row2 = vec4(0, 0, 1, t.z);
    vec2 c2((float)cam.x, (float)cam.z);
    float scale = q.viewDistance / 2600.f;
    static const float treeSwap = getenv("BK_TREESWAP") ? (float)atof(getenv("BK_TREESWAP")) : 62.f;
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
            const float ts = std::max(scale, 0.55f), wood = 720.f * ts;
            if (d < wood) for (auto& p : data.chunks[&row - gpu][&g - row].plants) {
                float pd = glm::length(vec2(p.pos.x, p.pos.z) - c2);
                if (pd > (p.kind == PlantKind::Bush ? wood * 0.13f : p.kind == PlantKind::Reed ? wood * 0.17f : p.kind == PlantKind::Banana ? wood * 0.40f : wood)) continue;
                float s = p.height / PLANT_H, cs = std::cos(p.yaw) * s, sn = std::sin(p.yaw) * s; vec3 o = p.pos + t;
                InstanceData pi;
                pi.row0 = vec4(cs, 0, sn, o.x); pi.row1 = vec4(0, s, 0, o.y); pi.row2 = vec4(-sn, 0, cs, o.z); pi.color = vec4(p.tint, 1);
                // broad-leaved trees are the heavy ones, and streets are full of them: phones keep every leaf only right beside the
                // camera. The shadow keeps one leafy shape to where only the coarse shadow map is left: swapped any nearer, it would jump as the camera moves
                const bool light = q.streets < 2 && (p.kind == PlantKind::Street || p.kind == PlantKind::Flame || p.kind == PlantKind::Bush || p.kind == PlantKind::Mangrove || p.kind == PlantKind::Reed);
                const int lod = light ? (q.streets == 0 ? (pd < 22.f ? 1 : 2) : pd < 11.f ? 0 : pd < 48.f ? 1 : 2) : pd < 44.f * ts ? 0 : pd < 150.f * ts ? 1 : 2;
                const bool casts = pd < q.shadowDistance * (p.kind == PlantKind::Reed ? 0.12f : 0.8f) && (q.streets > 0 || !light || pd < 45.f), plain = light;
                r.draw(plantMesh[(int)p.kind][p.shape][lod], pi, casts && !plain, pd < 7.f, pd);
                if (pd < 62.f) r.castsInLamplight(plantMesh[(int)p.kind][p.shape][light ? 2 : 1]);
                if (casts && plain) r.drawShadow(plantMesh[(int)p.kind][p.shape][q.streets == 1 && pd < treeSwap ? 1 : 2], pi); // a low sun throws a crown's shadow a long way: swapped at 34 m, it jumped in plain sight whenever the camera swung round
            }
            float reach = 380.f * std::max(scale, 0.6f);
            if (d >= reach) continue;
            r.draw(g.detail, inst, d < q.shadowDistance * 0.7f, d < 2.f, d);
            const Fences& fc = fences[(&row - gpu) * CHUNKS + (&g - row)]; r.draw(fc.mesh[0], inst, d < q.shadowDistance * 0.7f, d < 2.f, d);
            const bool phone = !q.fineSky;
            if (d < (phone ? 130.f : reach)) r.draw(g.front, inst, !phone && d < q.shadowDistance * 0.7f, d < 2.f, d);
            if (d < (phone ? 35.f : 150.f * std::max(scale, 0.5f))) r.draw(g.trim, inst, !phone && d < 20.f, d < 2.f, d);
            if (d < (q.fineSky ? 150.f * std::max(scale, 0.5f) : 35.f)) r.draw(fc.mesh[1], inst, q.fineSky && d < 20.f, d < 2.f, d);
            for (int i : lampCells[(&row - gpu) * CHUNKS + (&g - row)]) {
                const Lamp& l = lamps[i];
                float ld = glm::length(vec2(l.pos.x, l.pos.z) - c2);
                if (l.gone || l.fallen >= 0 || ld > (!l.thin() ? reach * (l.node >= 0 && phone ? 0.75f : 1.f) : std::min(reach, phone ? 90.f : 170.f))) continue;
                InstanceData li; vec3 o = l.pos + t;
                li.row0 = vec4(l.arm.x, 0, -l.arm.y, o.x); li.row1 = vec4(0, 1, 0, o.y); li.row2 = vec4(l.arm.y, 0, l.arm.x, o.z);
                if (l.node >= 0) { // which lenses are lit: red, amber, green, walk, hand
                    Signal s = data.signalAt(l.node, -l.arm, clock);
                    int bits = s.light == Signal::Red ? 32 : s.light == Signal::Amber ? 64 : 128;
                    bits |= s.walk ? 256 : !s.hurry || std::fmod(clock, 1.f) < 0.55f ? 512 : 0;
                    li.params.w = (float)bits;
                }
                r.draw(l.sign < 0 ? lampMesh : signMesh[l.sign], li, ld < q.shadowDistance * 0.7f, ld < 9.f, ld);
                if (ld < 62.f) r.castsInLamplight();
            }
        }
    auto stand = [&](const std::string& model, vec3 at, quat rot, vec3 size) {
        auto it = shapes.find(model); if (it == shapes.end()) return; const float d = std::max(0.f, glm::length(at + t) - it->second.radius); if (d > q.viewDistance) return;
        const bool little = it->second.radius < 4.f, whole = d < 420.f * std::max(scale, 0.6f); if (little && d > 260.f * std::max(scale, 0.6f)) return;
        const mat3 m = glm::mat3_cast(rot); const vec3 p = at + t, a = m[0] * size.x, b = m[1] * size.y, c = m[2] * size.z; InstanceData oi;
        oi.row0 = vec4(a.x, b.x, c.x, p.x); oi.row1 = vec4(a.y, b.y, c.y, p.y); oi.row2 = vec4(a.z, b.z, c.z, p.z);
        if (GpuMesh* g = whole ? it->second.whole : it->second.plain) r.draw(g, oi, d < q.shadowDistance, tight && d < 2.f, d);
    };
    const double now = clock + (alpha - 1.0) / 60.0;
    for (auto& o : data.placed) { // put there by hand
        if (harbor::berth(o.model)) { const auto s = harbor::ship(o, now); stand(s.which ? o.model == "port.berth" ? "moving.ship" : "moving.coaster" : o.model, s.pos, o.rot, o.scale); continue; }
        for (auto& s : o.slips) if (const auto b = harbor::boat(o, s, minute); b.here) { static const char* B[3] = {"boat.white", "boat.blue", "boat.red"}; stand(B[b.which], b.pos, glm::angleAxis(b.yaw, vec3(0, 1, 0)), vec3(1)); }
        stand(o.model, o.pos, o.rot, o.scale); if (o.model.rfind("port.crane", 0) != 0 || glm::length(o.pos + t) > 700.f) continue;
        const auto k = harbor::crane(data.placed, o, now); auto at = [&](vec3 v) { return o.pos + o.rot * v; }; const float hook = 25.4f - k.low; static const char* BOX[6] = {"moving.box0", "moving.box1", "moving.box2", "moving.box3", "moving.box4", "moving.box5"};
        stand("moving.trolley", at({0, 26.4f, -k.out}), o.rot, vec3(1)); stand("moving.spreader", at({0, hook, -k.out}), o.rot, vec3(1)); if (k.loaded) stand(BOX[k.color], at({0, hook - 2.78f, -k.out}), o.rot, vec3(1)); else if (k.onQuay) stand(BOX[k.color], at({0, 0.02f, 0}), o.rot, vec3(1));
        for (float x : {-0.6f, 0.6f}) stand("moving.rope", at({x, hook + 0.4f, -k.out}), o.rot, vec3(1, std::max(0.05f, 26.2f - hook - 0.4f), 1));
    }
    for (auto* m : waterMesh) if (m) { InstanceData li; li.row0 = vec4(1, 0, 0, t.x); li.row1 = vec4(0, 1, 0, t.y); li.row2 = vec4(0, 0, 1, t.z); li.color = vec4(1); r.drawTrans(m, li); } // one for each kind of water, however many lakes there are
    if (q.grass > 0) submitGrass(r, cam, q.grass);
    for (auto& f : flat) { // it goes over slowly at first and then all at once, and rocks once
        const float k = saturate(f.age / 0.42f), turn = f.to * (k < 1 ? k * k : 1.f - 0.07f * std::max(0.f, std::sin((f.age - 0.42f) * 14.f)) * std::exp(-(f.age - 0.42f) * 7.f)); const vec3 at = f.foot + t; const float far_ = glm::length(at); if (far_ > 380.f * std::max(scale, 0.6f)) continue;
        const mat3 m = glm::mat3_cast(glm::angleAxis(turn, f.axis)); InstanceData li; li.row0 = vec4(m[0].x, m[1].x, m[2].x, at.x); li.row1 = vec4(m[0].y, m[1].y, m[2].y, at.y); li.row2 = vec4(m[0].z, m[1].z, m[2].z, at.z); li.color = vec4(1);
        r.draw(f.mesh[0], li, far_ < 60.f, 1, far_); if (far_ < 90.f) r.draw(f.mesh[1], li, false, 1, far_);
    }
    for (auto& f : fallen) {
        const Lamp& l = lamps[f.lamp];
        vec3 p = glm::mix(f.prevP, f.p, alpha) + t; mat3 m = glm::mat3_cast(glm::slerp(f.prevQ, f.q, alpha));
        if (glm::length(p) > 380.f * std::max(scale, 0.6f)) continue;
        mat3 turn(vec3(l.arm.x, 0, l.arm.y), vec3(0, 1, 0), vec3(-l.arm.y, 0, l.arm.x)); m = m * turn;
        p -= m * vec3(0, l.height() * 0.5f, 0);
        InstanceData li;
        li.row0 = vec4(m[0].x, m[1].x, m[2].x, p.x); li.row1 = vec4(m[0].y, m[1].y, m[2].y, p.y); li.row2 = vec4(m[0].z, m[1].z, m[2].z, p.z);
        li.color = vec4(vec3(0.45f), 1); // its light is out
        r.draw(l.sign < 0 ? lampMesh : signMesh[l.sign], li, true, 1, glm::length(p));
    }
}

// Does grass grow here, and at what height? On lawns, or on open ground that is neither road, sand, rock nor built on.
void World::growGrass(GrassCell& c) const {
    vec2 p((c.x + 0.5f) * GRASS_CELL, (c.z + 0.5f) * GRASS_CELL);
    c.on = false; c.tall = 1.f;
    int cx = (int)((p.x - HM_ORIGIN) / CHUNK_SIZE), cz = (int)((p.y - HM_ORIGIN) / CHUNK_SIZE);
    if (p.x < HM_ORIGIN || p.y < HM_ORIGIN || cx >= CHUNKS || cz >= CHUNKS) return;
    bool lawn = false;
    const int CN = (int)(CHUNKS * CHUNK_SIZE / COVER_CELL), gx = (int)((p.x - HM_ORIGIN) / COVER_CELL), gz = (int)((p.y - HM_ORIGIN) / COVER_CELL);
    const uint8_t cov = cover.empty() ? 2 : cover[gz * CN + gx];
    if (cov == 2) return;
    for (int z = std::max(0, cz - 1); z <= std::min(CHUNKS - 1, cz + 1) && !lawn; z++) // a block belongs to the chunk of its middle
        for (int x = std::max(0, cx - 1); x <= std::min(CHUNKS - 1, cx + 1) && !lawn; x++)
            for (auto& l : data.chunks[z][x].lawns)
                if (p.x > l.mn.x + 0.6f && p.x < l.mx.x - 0.6f && p.y > l.mn.y + 0.6f && p.y < l.mx.y - 0.6f) { lawn = true; c.y = l.y; c.n = vec3(0, 1, 0); break; }
    if (!lawn) {
        District d = data.districtAt(p.x, p.y);
        if (cov || d == District::Ocean || d == District::Beach || d == District::Keys) return;
        float h = data.heightAt(p.x, p.y);
        if (h < (d == District::Glades ? 0.25f : 1.2f)) return;
        c.y = h; c.n = glm::normalize(vec3(data.heightAt(p.x - 1, p.y) - data.heightAt(p.x + 1, p.y), 2.f, data.heightAt(p.x, p.y - 1) - data.heightAt(p.x, p.y + 1)));
        if (c.n.y < 0.86f) return;
        c.tall = d == District::Glades ? 2.3f : 1.2f;
    }
    for (int z = std::max(0, cz - 1); z <= std::min(CHUNKS - 1, cz + 1); z++)
        for (int x = std::max(0, cx - 1); x <= std::min(CHUNKS - 1, cx + 1); x++)
            for (auto& b : data.chunks[z][x].boxes) {
                vec3 q = glm::conjugate(b.rot) * vec3(p.x - b.center.x, 0, p.y - b.center.z);
                if (std::fabs(q.x) < b.half.x + 0.55f && std::fabs(q.z) < b.half.z + 0.55f && b.half.x > 0.5f && b.center.y + b.half.y > c.y + 0.02f && b.center.y - b.half.y < c.y + 1.f) return;
            }
    c.on = true;
}

// What lies on the ground, read off the finished meshes: every upward face of roads, blocks, lots and pads close to the soil.
void World::mapCover() {
#if !defined(SDL_PLATFORM_ANDROID) // no blades of grass on phones
    const int N = (int)(CHUNKS * CHUNK_SIZE / COVER_CELL);
    std::vector<float> hard(N * N, -1e9f), soft(N * N, -1e9f);
    for (auto& row : data.chunks) for (auto& ch : row) {
        auto& vs = ch.main.verts; auto& ix = ch.main.idx;
        for (size_t i = 0; i + 2 < ix.size(); i += 3) {
            const Vertex &a = vs[ix[i]], &b = vs[ix[i + 1]], &c = vs[ix[i + 2]];
            if (a.normal[1] < 100) continue;
            vec2 A(a.pos[0], a.pos[2]), B(b.pos[0], b.pos[2]), C(c.pos[0], c.pos[2]);
            float area = (B.x - A.x) * (C.y - A.y) - (B.y - A.y) * (C.x - A.x);
            if (std::fabs(area) < 1e-4f) continue;
            vec2 mn = glm::min(A, glm::min(B, C)), mx = glm::max(A, glm::max(B, C));
            auto& top = a.params[0] == MAT_TERRAIN ? soft : hard;
            for (int z = std::max(0, (int)std::floor(mn.y - HM_ORIGIN)); z <= std::min(N * 2 - 1, (int)(mx.y - HM_ORIGIN)); z++)
                for (int x = std::max(0, (int)std::floor(mn.x - HM_ORIGIN)); x <= std::min(N * 2 - 1, (int)(mx.x - HM_ORIGIN)); x++) {
                    vec2 p(HM_ORIGIN + x + 0.5f, HM_ORIGIN + z + 0.5f);
                    float u = ((p.x - A.x) * (C.y - A.y) - (p.y - A.y) * (C.x - A.x)) / area, v = ((B.x - A.x) * (p.y - A.y) - (B.y - A.y) * (p.x - A.x)) / area;
                    if (u < -0.01f || v < -0.01f || u + v > 1.01f) continue;
                    float y = a.pos[1] + (b.pos[1] - a.pos[1]) * u + (c.pos[1] - a.pos[1]) * v;
                    if (y > data.heightAt(p.x, p.y) + 1.6f) continue; // bridges, roofs
                    float& t = top[(z / 2) * N + x / 2]; t = std::max(t, y);
                }
        }
    }
    cover.assign(N * N, 0);
    for (int i = 0; i < N * N; i++) if (hard[i] > -1e8f || soft[i] > -1e8f) cover[i] = hard[i] > soft[i] - 0.004f ? 2 : 1;
#endif
}

void World::submitGrass(Renderer& r, dvec3 cam, float radius) {
    constexpr int N = 128; // more than the widest radius needs
    if (grassCells.empty()) grassCells.resize(N * N);
    int cx = (int)std::floor(cam.x / GRASS_CELL), cz = (int)std::floor(cam.z / GRASS_CELL), R = std::min((int)(radius / GRASS_CELL) + 1, N / 2 - 1), budget = 600;
    for (int z = cz - R; z <= cz + R; z++)
        for (int x = cx - R; x <= cx + R; x++) {
            float d = glm::length(vec2((x + 0.5f) * GRASS_CELL - cam.x, (z + 0.5f) * GRASS_CELL - cam.z));
            if (d > radius) continue;
            GrassCell& c = grassCells[(z & (N - 1)) * N + (x & (N - 1))];
            if (c.x != x || c.z != z) { if (budget-- <= 0) continue; c.x = x; c.z = z; growGrass(c); }
            if (!c.on) continue;
            uint32_t h = hash2i(x, z, 77);
            float edge = saturate((radius - d) / (radius * 0.45f));
            if ((h & 255) / 255.f > 0.25f + edge * 0.85f) continue; // thins out before it ends
            float yaw = ((h >> 8) & 3) * PI * 0.5f, tall = c.tall * (0.75f + 0.6f * ((h >> 10) & 255) / 255.f) * (0.35f + 0.65f * edge);
            vec3 f(std::cos(yaw), 0, std::sin(yaw)); f = glm::normalize(f - c.n * glm::dot(f, c.n)); vec3 s = glm::cross(f, c.n), u = c.n * tall;
            InstanceData gi; vec3 o((float)((x + 0.5) * GRASS_CELL - cam.x), (float)(c.y - cam.y), (float)((z + 0.5) * GRASS_CELL - cam.z));
            gi.row0 = vec4(f.x, u.x, s.x, o.x); gi.row1 = vec4(f.y, u.y, s.y, o.y); gi.row2 = vec4(f.z, u.z, s.z, o.z);
            r.draw(grassMesh[(h >> 18) & (GRASS_SHAPES - 1)], gi, false, d < 4.f, d);
        }
}

int World::lampHit(vec3 at, quat rot, vec3 half, vec3 step) const {
    quat inv = glm::conjugate(rot);
    vec3 mv = inv * step;
    int x0 = (int)((at.x - HM_ORIGIN) / CHUNK_SIZE), z0 = (int)((at.z - HM_ORIGIN) / CHUNK_SIZE);
    for (int z = std::max(0, z0 - 1); z <= std::min(CHUNKS - 1, z0 + 1); z++)
        for (int x = std::max(0, x0 - 1); x <= std::min(CHUNKS - 1, x0 + 1); x++)
            for (int i : lampCells[z * CHUNKS + x]) {
                const Lamp& l = lamps[i];
                vec3 d = l.pos - at;
                if (l.gone || l.fallen >= 0 || std::fabs(d.x) > 9.f || std::fabs(d.z) > 9.f || at.y < l.pos.y - 1.5f || at.y > l.pos.y + 5.f) continue;
                vec3 q = inv * vec3(d.x, 0, d.z); // the pole against the box and where the box will be a step from now
                vec3 lo = glm::min(vec3(0), mv) - half - vec3(0.16f), hi = glm::max(vec3(0), mv) + half + vec3(0.16f);
                if (q.x > lo.x && q.x < hi.x && q.z > lo.z && q.z < hi.z) return i;
            }
    return -1;
}

JPH::BodyID World::standPost(Physics& p, const Lamp& l) const {
    float h = l.thin() ? SIGN_H * 0.5f : 2.f, r = l.thin() ? 0.05f : 0.13f;
    return p.addPost(l.pos + vec3(0, h, 0), vec3(r, h, r));
}

bool World::gantryNear(vec3 p, vec3 way, float behind, float ahead) const {
    const vec2 f = glm::normalize(vec2(way.x, way.z) + vec2(1e-5f, 0)); for (auto& g : data.gantries) { const vec2 d(g.at.x - p.x, g.at.z - p.z); const float on = glm::dot(d, f); if (on > -behind && on < ahead && std::fabs(d.x * f.y - d.y * f.x) < g.half + 2.f && std::fabs(g.at.y - p.y) < 5.f && std::fabs(glm::dot(f, g.dir)) > 0.7f) return true; } return false;
}

float World::poleAcross(vec3 from, vec3 to, float room) const {
    float first = 2.f; const vec2 a(from.x, from.z), d(to.x - from.x, to.z - from.z); const float l2 = std::max(glm::dot(d, d), 1e-4f);
    for (auto& l : lamps) { if (l.gone || l.fallen >= 0) continue; const vec2 o(l.pos.x - a.x, l.pos.z - a.y); if (glm::dot(o, o) > 400.f) continue;
        auto hit = [&](vec2 p, float low, float high, float r) { const float t = glm::clamp(glm::dot(p, d) / l2, 0.f, 1.f), y = from.y + (to.y - from.y) * t; if (y > low && y < high && glm::length(p - d * t) < r) first = std::min(first, t); };
        hit(o, l.pos.y - 0.5f, l.pos.y + (l.sign >= 0 && l.node < 0 ? 3.6f : 8.f), room);
        if (l.node >= 0) for (float k = 1.5f; k < 9.f; k += 1.2f) hit(o + vec2(-l.arm.y, l.arm.x) * k, l.pos.y + 4.6f, l.pos.y + 7.2f, room + 0.35f); } // the arm over the road, and the lights that hang on it
    return first;
}

void World::knockLamp(Physics& p, int i, vec3 vel) {
    Lamp& l = lamps[i];
    if (l.gone || l.fallen >= 0) return;
    p.removeBody(l.body);
    vel.y = 0;
    float s = std::min(glm::length(vel), 30.f); vec3 d = vel / std::max(glm::length(vel), 0.1f);
    // struck near the foot: the bottom goes with the car and the top is left behind
    FallenLamp f{i, p.addFallingPost(l.pos + vec3(0, 0.15f, 0), l.height(), d * s * 0.42f + vec3(0, 1.f + s * 0.05f, 0), glm::cross(d, vec3(0, 1, 0)) * std::min(s * 0.13f, 2.8f), l.thin()), vec3(0), vec3(0), quat(1, 0, 0, 0), quat(1, 0, 0, 0)};
    p.bodyPose(f.body, f.p, f.q); f.prevP = f.p; f.prevQ = f.q;
    l.fallen = 1;
    fallen.push_back(f);
}

void World::drawPlaced() { // wharves and piers on the map
    constexpr int R = WorldData::MAP_RES; const float mpp = 2 * WORLD_HALF / R;
    for (auto& o : data.placed) { const auto* i = prefabs::find(o.model); if (!i || (std::string(i->category) != "Harbor" && std::string(i->category) != "Piers and moorings" && std::string(i->category) != "Canals") || harbor::berth(o.model)) continue; const auto* m = prefabs::model(o.model); if (!m) continue;
        for (auto& b : m->boxes) { const vec3 h = b.half * o.scale; const float top = b.center.y + b.half.y; if (h.x * h.z < 3 || top > 3) continue; const quat q = o.rot * b.rot; const vec3 c = o.pos + o.rot * (b.center * o.scale); const uint32_t col = h.y > 2 ? 0xff8a8e90u : 0xff5a7890u; const float s = mpp * 0.5f;
            for (float x = -h.x; x <= h.x + s; x += s) for (float z = -h.z; z <= h.z + s; z += s) { const vec3 p = c + q * vec3(std::min(x, h.x), 0, std::min(z, h.z)); const int u = (int)((p.x + WORLD_HALF) / mpp), v = (int)((p.z + WORLD_HALF) / mpp); if (u >= 0 && v >= 0 && u < R && v < R) data.mapImage[v * R + u] = col; } } }
}
void World::sail(Physics& p, float dt) {
    for (auto& v : vessels) { const Placed& o = data.placed[v.placed]; if (v.slip >= 0) { const auto b = harbor::boat(o, o.slips[v.slip], minute); p.moveBody(v.body, b.here ? b.pos : vec3(o.pos.x, -300.f - 40.f * (&v - vessels.data()), o.pos.z), glm::angleAxis(b.yaw, vec3(0, 1, 0)), dt); continue; } const auto s = harbor::ship(o, clock); const bool here = s.which == v.which; p.moveBody(v.body, here ? s.pos : vec3(o.pos.x, -300.f - 40.f * (&v - vessels.data()), o.pos.z), o.rot, dt); }
}
void World::updateLamps(Physics& p, vec3 player) {
    for (size_t k = 0; k < fallen.size();) {
        FallenLamp& f = fallen[k];
        Lamp& l = lamps[f.lamp];
        f.prevP = f.p; f.prevQ = f.q;
        p.bodyPose(f.body, f.p, f.q);
        if (glm::length(l.pos - player) > (l.node >= 0 ? 150.f : 320.f) || (fallen.size() > 24 && k == 0 && glm::length(l.pos - player) > 90.f)) {
            p.removeBody(f.body);
            l.fallen = -1; if (!l.gone) l.body = standPost(p, l);
            fallen.erase(fallen.begin() + k);
        } else k++;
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
    if (p.x > data.air.mn.x && p.x < data.air.mx.x && p.y > data.air.mn.y && p.y < data.air.mx.y) return true; // the airfield
    District d = data.districtAt(p.x, p.y);
    return d == District::Downtown || d == District::Midtown || d == District::Industrial || d == District::Meridian || d == District::Port;
}

vec3 World::nearestRoadPoint(vec3 p) const {
    float best = 1e9f; vec3 out = data.spawnPos;
    for (auto& n : data.nodes) {
        if (n.bridge || n.degree <= 0) continue;
        float d = glm::length(n.pos - vec2(p.x, p.z));
        if (d < best) { best = d; out = vec3(n.pos.x, n.y + 0.2f, n.pos.y); }
    }
    return out;
}

// ---- fences
void World::takeFences(ChunkData& c, int chunk) { auto& f = fences[chunk]; f.bays = std::move(c.bays); c.bays.clear(); f.own = f.bays.size(); f.down.assign(f.own, 0); for (int k = 0; k < 2; k++) { f.geo[k] = std::move(c.fence[k]); c.fence[k] = {}; f.verts[k] = f.geo[k].verts.size(); f.idx[k] = f.geo[k].idx.size(); } }
void World::fenceBody(Physics& p, int chunk) {
    auto& f = fences[chunk]; p.removeBody(f.body); f.body = {}; std::vector<CollisionBox> up; for (size_t i = 0; i < f.bays.size(); i++) if (!f.down[i]) { up.push_back(f.bays[i].box); up.back().fence = false; } f.body = p.addStaticBoxes(up);
}
void World::raiseFences(Renderer& r, Physics& p, int chunk) { auto& f = fences[chunk]; f.down.assign(f.bays.size(), 0); for (int k = 0; k < 2; k++) { r.destroyMesh(f.mesh[k]); f.mesh[k] = f.geo[k].empty() ? nullptr : r.createMesh(f.geo[k]); } fenceBody(p, chunk); }
void World::mapFences() {
    fenceCells.assign(FENCE_N * FENCE_N, {}); for (size_t c = 0; c < fences.size(); c++) for (size_t i = 0; i < fences[c].bays.size(); i++) { const vec3 m = fences[c].bays[i].box.center; const int x = std::clamp((int)((m.x - HM_ORIGIN) / FENCE_CELL), 0, FENCE_N - 1), z = std::clamp((int)((m.z - HM_ORIGIN) / FENCE_CELL), 0, FENCE_N - 1); fenceCells[z * FENCE_N + x].push_back((uint32_t)c << 20 | (uint32_t)i); }
}
World::FencePos World::fenceHit(vec3 at, quat rot, vec3 half, vec3 step) const {
    const quat inv = glm::conjugate(rot); const float reach = half.z + glm::length(step) + 2.5f; auto cell = [&](float v) { return std::clamp((int)((v - HM_ORIGIN) / FENCE_CELL), 0, FENCE_N - 1); };
    const vec3 mv = inv * step; const vec2 lo = glm::min(vec2(0), vec2(mv.x, mv.z)) - vec2(half.x, half.z) - 0.14f, hi = glm::max(vec2(0), vec2(mv.x, mv.z)) + vec2(half.x, half.z) + 0.14f;
    for (int z = cell(at.z - reach); z <= cell(at.z + reach); z++) for (int x = cell(at.x - reach); x <= cell(at.x + reach); x++) for (uint32_t k : fenceCells[z * FENCE_N + x]) {
        const FencePos f{int(k >> 20), int(k & 0xfffff)}; if (fences[f.chunk].down[f.bay]) continue; const FenceBay& b = fenceAt(f); if (b.a.y > at.y + half.y || std::max(b.a.y, b.b.y) + b.height < at.y - half.y - 0.1f) continue;
        const vec3 p = inv * (b.a - at), q = inv * (b.b - at); float t0 = 0, t1 = 1; const vec2 o(p.x, p.z), d(q.x - p.x, q.z - p.z); bool in = true; // the bay seen from above, cut to where the car is and will be
        for (int i = 0; i < 2 && in; i++) { if (std::fabs(d[i]) < 1e-5f) { in = o[i] > lo[i] && o[i] < hi[i]; continue; } float u = (lo[i] - o[i]) / d[i], v = (hi[i] - o[i]) / d[i]; if (u > v) std::swap(u, v); t0 = std::max(t0, u); t1 = std::min(t1, v); in = t0 < t1; }
        if (in) return f;
    }
    return {};
}
void World::hideFlat(Renderer& r, int chunk) { // those that are down are drawn by themselves: here they shrink to nothing
    auto& f = fences[chunk]; for (int k = 0; k < 2; k++) if (f.mesh[k]) { std::vector<Vertex> v = f.geo[k].verts; for (size_t i = 0; i < f.bays.size(); i++) if (f.down[i]) for (uint32_t j = f.bays[i].from[k]; j < f.bays[i].to[k]; j++) { v[j].pos[0] = f.bays[i].a.x; v[j].pos[1] = f.bays[i].a.y; v[j].pos[2] = f.bays[i].a.z; } r.updateVertices(f.mesh[k], v); }
}
void World::layFence(Renderer& r, Physics& p, FencePos at, vec3 vel, vec3 where) {
    auto& f = fences[at.chunk]; if (f.down[at.bay]) return; const FenceBay& b = f.bays[at.bay]; f.down[at.bay] = 1; fenceBody(p, at.chunk); hideFlat(r, at.chunk);
    const vec3 along = glm::normalize(vec3(b.b.x - b.a.x, 0, b.b.z - b.a.z) + vec3(1e-5f, 0, 0)), n(-along.z, 0, along.x); const float side = glm::dot(vel, n) < 0 ? -1.f : 1.f, hit = glm::dot(where - b.a, along); // n * side: the way it falls
    FlatBay o; o.at = at; o.foot = (b.a + b.b) * 0.5f; o.axis = glm::cross(vec3(0, 1, 0), n * side); const vec3 top = o.foot + n * side * b.height; const RayHit g = p.castRay(top + vec3(0, 1.2f, 0), vec3(0, -1, 0), 3.f, true); const float rise = g.hit ? g.point.y - o.foot.y : 0.f; o.to = glm::radians(88.f) - std::atan2(clampf(rise, -0.8f, 0.8f), b.height);
    for (int k = 0; k < 2; k++) { // bent in where the car went through it
        MeshBuilder m; const MeshBuilder& s = f.geo[k]; const uint32_t from = b.from[k], to = b.to[k]; m.verts.assign(s.verts.begin() + from, s.verts.begin() + to);
        for (auto& v : m.verts) { vec3 q = vec3(v.pos[0], v.pos[1], v.pos[2]) - o.foot; const float u = glm::dot(q, along) + glm::dot(o.foot - b.a, along), h = saturate(q.y / b.height), dent = std::exp(-(u - hit) * (u - hit) * 0.55f); q += n * side * (-0.10f * h * (1.f - dent) + 0.03f * std::sin(u * 5.1f + b.a.x) * h); q.y *= 1.f - 0.07f * dent; v.pos[0] = q.x; v.pos[1] = q.y; v.pos[2] = q.z; m.bmin = glm::min(m.bmin, q); m.bmax = glm::max(m.bmax, q); }
        for (size_t i = 0; i + 2 < s.idx.size(); i += 3) if (s.idx[i] >= from && s.idx[i] < to) for (int j = 0; j < 3; j++) m.idx.push_back(s.idx[i + j] - from);
        o.mesh[k] = m.idx.empty() ? nullptr : r.createMesh(m);
    }
    flat.push_back(o);
}
void World::dropFlat(Renderer& r, size_t i) { for (auto* m : flat[i].mesh) r.destroyMesh(m); flat.erase(flat.begin() + i); }
void World::updateFences(Renderer& r, Physics& p, vec3 player, float dt) {
    for (size_t i = 0; i < flat.size();) { FlatBay& f = flat[i]; f.age += dt; const float d = glm::length(f.foot - player); if (d < 320.f && !(flat.size() > 90 && i == 0 && d > 110.f)) { i++; continue; }
        const FencePos at = f.at; fences[at.chunk].down[at.bay] = 0; dropFlat(r, i); fenceBody(p, at.chunk); hideFlat(r, at.chunk); return; } // one a frame is plenty
}
