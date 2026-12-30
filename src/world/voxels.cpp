#include "world/voxels.h"
#include "render/mesh.h"
#include <algorithm>
#include <climits>

static int cell(float v) { return (int)std::floor(v / Voxels::SIZE); }

void Voxels::add(int chunk, const ChunkData& c) {
    struct Hit { uint64_t key; uint32_t rgba; }; std::vector<Hit> hits;
    auto take = [&](const MeshBuilder& m) {
        for (size_t i = 0; i + 2 < m.idx.size(); i += 3) {
            const Vertex &a = m.verts[m.idx[i]], &b = m.verts[m.idx[i + 1]], &d = m.verts[m.idx[i + 2]];
            if (a.params[0] >= MAT_WINDOW || a.params[0] == MAT_FOLIAGE) continue;
            const vec3 p(a.pos[0], a.pos[1], a.pos[2]), u = vec3(b.pos[0], b.pos[1], b.pos[2]) - p, v = vec3(d.pos[0], d.pos[1], d.pos[2]) - p;
            const vec3 n = glm::cross(u, v); const float area = glm::length(n); if (area < 0.35f) continue; // twice its size, really: crumbs don't throw light about
            const vec3 in = n / area * -0.35f; // a little way in, so that a wall on the line between two blocks falls into the one behind it
            const int nu = std::max(1, (int)std::ceil(glm::length(u) / 1.3f)), nv = std::max(1, (int)std::ceil(glm::length(v) / 1.3f));
            const uint32_t kind = a.params[0] == MAT_NEON || a.params[0] == MAT_EMISSIVE ? 96u : a.params[0] == MAT_FACADE ? 160u : 255u;
            const uint32_t rgba = a.color[0] | a.color[1] << 8 | a.color[2] << 16 | kind << 24;
            for (int y = 0; y < nv; y++) for (int x = 0; x < nu; x++) {
                float s = (x + 0.5f) / nu, t = (y + 0.5f) / nv; if (s + t > 1.f) { if (nu > 1 && nv > 1) continue; s = t = 0.333f; }
                const vec3 q = p + u * s + v * t + in; const int X = cell(q.x + WORLD_HALF), Y = cell(q.y) + 64, Z = cell(q.z + WORLD_HALF);
                if (X < 0 || Z < 0 || Y < 0 || Y > 1023 || X > 4095 || Z > 4095) continue;
                hits.push_back({(uint64_t)Y << 40 | (uint64_t)Z << 20 | (uint64_t)X, rgba});
            }
        }
    };
    take(c.main); take(c.front);
    std::sort(hits.begin(), hits.end(), [](const Hit& a, const Hit& b) { return a.key < b.key; });
    auto& out = lists[chunk]; out.clear();
    for (size_t i = 0; i < hits.size();) {
        uint32_t s[3] = {}, n = 0, kind = 255; const uint64_t k = hits[i].key;
        for (; i < hits.size() && hits[i].key == k; i++, n++) { for (int c2 = 0; c2 < 3; c2++) s[c2] += hits[i].rgba >> (c2 * 8) & 255; kind = std::min(kind, hits[i].rgba >> 24); }
        out.push_back({(int16_t)(k & 0xfffff), (int16_t)((int)(k >> 40) - 64), (int16_t)(k >> 20 & 0xfffff), s[0] / n | s[1] / n << 8 | s[2] / n << 16 | kind << 24});
    }
    out.shrink_to_fit();
}

void Voxels::ground(const WorldData& w) {
    soil.assign((size_t)HM_N * HM_N, 0xff3a7a5d);
    for (auto& row : w.chunks) for (auto& c : row) for (auto& v : c.terrain[0].verts) {
        const int x = (int)std::lround((v.pos[0] - HM_ORIGIN) / HM_STEP), z = (int)std::lround((v.pos[2] - HM_ORIGIN) / HM_STEP);
        if (x >= 0 && z >= 0 && x < HM_N && z < HM_N) soil[(size_t)z * HM_N + x] = v.color[0] | v.color[1] << 8 | v.color[2] << 16 | 0xff000000u;
    }
}

std::vector<uint32_t> Voxels::build(const WorldData& w, glm::ivec3 o) const { // o: first block, counted from the corner of the world (y: from 0 m)
    std::vector<uint32_t> v((size_t)NX * NY * NZ, 0);
    auto put = [&](int x, int y, int z, uint32_t c) { v[((size_t)z * NY + y) * NX + x] = c; };
    for (int z = 0; z < NZ; z++) for (int x = 0; x < NX; x++) { // the ground, three blocks thick; the sea is flat and dark
        const int hx = std::clamp((int)((o.x + x) * SIZE / HM_STEP), 0, HM_N - 1), hz = std::clamp((int)((o.z + z) * SIZE / HM_STEP), 0, HM_N - 1);
        const float h = w.height[(size_t)hz * HM_N + hx]; const bool sea = h < WATER_LEVEL;
        const int top = cell((sea ? WATER_LEVEL : h) - 0.35f) - o.y;
        for (int y = std::max(0, top - 2); y <= std::min(top, NY - 1); y++) put(x, y, z, sea ? 0xff4a3418u : soil[(size_t)hz * HM_N + hx]);
    }
    const int c0x = std::max(0, (int)(o.x * SIZE / CHUNK_SIZE)), c1x = std::min(CHUNKS - 1, (int)((o.x + NX) * SIZE / CHUNK_SIZE)), c0z = std::max(0, (int)(o.z * SIZE / CHUNK_SIZE)), c1z = std::min(CHUNKS - 1, (int)((o.z + NZ) * SIZE / CHUNK_SIZE));
    for (int cz = c0z; cz <= c1z; cz++) for (int cx = c0x; cx <= c1x; cx++) {
        for (auto& b : w.chunks[cz][cx].boxes) { // houses are solid, or the dark inside them would leak out
            if (b.post || std::min({b.half.x, b.half.y, b.half.z}) < 1.8f) continue;
            const mat3 R = glm::mat3_cast(b.rot); const vec3 e = glm::abs(R[0]) * b.half.x + glm::abs(R[1]) * b.half.y + glm::abs(R[2]) * b.half.z; const quat back = glm::conjugate(b.rot);
            const vec3 lo = b.center - e + vec3(WORLD_HALF, 0, WORLD_HALF), hi = b.center + e + vec3(WORLD_HALF, 0, WORLD_HALF);
            for (int z = std::max(0, cell(lo.z) - o.z); z <= std::min(NZ - 1, cell(hi.z) - o.z); z++) for (int y = std::max(0, cell(lo.y) - o.y); y <= std::min(NY - 1, cell(hi.y) - o.y); y++) for (int x = std::max(0, cell(lo.x) - o.x); x <= std::min(NX - 1, cell(hi.x) - o.x); x++) {
                const vec3 q = glm::abs(back * (vec3(o + glm::ivec3(x, y, z)) * SIZE + SIZE * 0.5f - vec3(WORLD_HALF, 0, WORLD_HALF) - b.center));
                if (q.x < b.half.x && q.y < b.half.y && q.z < b.half.z) put(x, y, z, 0xff707070u);
            }
        }
        for (auto& b : lists[cz * CHUNKS + cx]) { const glm::ivec3 q = glm::ivec3(b.x, b.y, b.z) - o; if (q.x >= 0 && q.y >= 0 && q.z >= 0 && q.x < NX && q.y < NY && q.z < NZ) put(q.x, q.y, q.z, b.rgba); }
    }
    return v;
}

bool Voxels::follow(const WorldData& w, dvec3 cam, std::vector<uint32_t>& out, dvec3& corner) {
    if (soil.empty()) return false;
    const glm::ivec3 want(cell((float)cam.x + WORLD_HALF) - NX / 2, cell((float)cam.y) - 12, cell((float)cam.z + WORLD_HALF) - NZ / 2);
    if (job.valid()) {
        if (job.wait_for(std::chrono::seconds(0)) != std::future_status::ready) return false;
        out = job.get(); at = next; corner = dvec3(at) * (double)SIZE - dvec3(WORLD_HALF, 0, WORLD_HALF);
        return true;
    }
    const glm::ivec3 d = glm::abs(want - at);
    if (at.x != INT_MIN && d.x < 8 && d.z < 8 && d.y < 5) return false;
    next = want; job = std::async(std::launch::async, [this, &w, o = want] { return build(w, o); });
    return false;
}
