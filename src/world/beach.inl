// Neon Beach, seaward of Ocean Drive: a belt of dune grass with paths through it, rows of parasols and loungers in the
// colours of the hotel opposite, towels, a drinks kiosk now and then, and somewhere for people to walk. Has its own random
// numbers, so nothing else on the map moves. Included by worldgen.cpp.

constexpr float DUNE_X = 1284.f, ROWS_X = 1312.f, BEACH_Z0 = -1700.f, BEACH_Z1 = 190.f, PATH_EVERY = 63.f;

// A clump of long grass: blades that rise, bend over and end in a point, seen from both sides.
void duneClump(MeshBuilder& m, vec3 at, float h, Rng& r) {
    const vec3 low = rgb(0x64753a), high = rgb(0xa5a35c); const MatParams leaf(MAT_FOLIAGE, 0, 3);
    for (int i = 0; i < 9; i++) {
        const float a = r.range(0, 2 * PI), lean = r.range(0.15f, 0.75f), hh = h * r.range(0.6f, 1.1f), w = 0.020f + 0.016f * r.f();
        const vec3 out(std::sin(a), 0, std::cos(a)), side(out.z * w, 0, -out.x * w), p = at + out * r.range(0.f, 0.16f);
        const vec3 k = p + out * lean * hh * 0.28f + vec3(0, hh * 0.62f, 0), t = p + out * lean * hh * 0.85f + vec3(0, hh * (1.05f - lean * 0.35f), 0);
        const vec3 c = glm::mix(low, high, r.f());
        const vec3 n = glm::normalize(vec3(out.x * 0.3f, 1.f, out.z * 0.3f)); // lit from above, like the turf round it
        const uint32_t v0 = m.vertex(p - side, n, c * 0.6f, {0, 0}, leaf), v1 = m.vertex(p + side, n, c * 0.6f, {1, 0}, leaf),
                       v2 = m.vertex(k + side * 0.8f, n, c, {1, 0.6f}, leaf), v3 = m.vertex(k - side * 0.8f, n, c, {0, 0.6f}, leaf), v4 = m.vertex(t, n, c * 1.1f, {0.5f, 1}, leaf);
        m.quad(v0, v1, v2, v3); m.quad(v3, v2, v1, v0); m.tri(v3, v2, v4); m.tri(v4, v2, v3);
    }
}

void parasol(ChunkData& ch, vec3 at, vec3 a, vec3 b, float lean, bool open) {
    MeshBuilder& m = ch.detail; const float H = 2.25f, R = open ? 1.45f : 0.16f, drop = open ? 0.42f : 1.25f; const vec3 top = at + vec3(lean * 0.35f, H, 0);
    m.addTube(at - vec3(0, 0.2f, 0), top, 0.026f, 0.026f, 5, rgb(0xe9e4d8), MatParams(MAT_PAINT));
    for (int i = 0; i < 8; i++) {
        const float s = 2 * PI * i / 8, e = 2 * PI * (i + 1) / 8;
        const vec3 p = top + vec3(std::cos(s) * R, -drop, std::sin(s) * R), q = top + vec3(std::cos(e) * R, -drop, std::sin(e) * R), hub = top + vec3(0, 0.05f, 0), c = i & 1 ? b : a;
        m.addQuad(q, p, hub, hub, c, MatParams(), {0, 0}, {1, 0}, {1, 1}, {0, 1}); m.addQuad(p, q, hub, hub, c * 0.55f, MatParams());
        if (open) { const vec3 d(0, 0.16f, 0); m.addQuad(q - d, p - d, p, q, c * 0.94f, MatParams()); m.addQuad(p - d, q - d, q, p, c * 0.6f, MatParams()); }
    }
    ch.boxes.push_back({at + vec3(0, 1.f, 0), vec3(0.05f, 1.f, 0.05f)});
}

// Slatted, its back up at one end; feet towards the water (+x).
void lounger(ChunkData& ch, vec3 at, float yaw, vec3 cloth, float back) {
    MeshBuilder& m = ch.detail; const vec3 wood = rgb(0xd9c7a2); const quat q = glm::angleAxis(yaw, vec3(0, 1, 0));
    auto box = [&](vec3 c, vec3 h, vec3 col, float tip = 0) { const quat k = q * glm::angleAxis(tip, vec3(0, 0, 1)); m.addOrientedBox(at + q * c, h, glm::mat3_cast(k), col, MatParams()); };
    box({0.28f, 0.30f, 0}, {0.66f, 0.03f, 0.31f}, wood); box({0.28f, 0.355f, 0}, {0.65f, 0.03f, 0.29f}, cloth);
    const float l = 0.36f; box({-0.36f - std::cos(back) * l, 0.31f + std::sin(back) * l, 0}, {l, 0.03f, 0.31f}, wood, -back); box({-0.34f - std::cos(back) * l, 0.365f + std::sin(back) * l, 0}, {l, 0.03f, 0.29f}, cloth, -back);
    for (float x : {-0.30f, 0.86f}) box({x, 0.13f, 0}, {0.03f, 0.15f, 0.29f}, wood * 0.8f);
    ch.boxes.push_back({at + q * vec3(0, 0.2f, 0), vec3(0.95f, 0.18f, 0.30f), q});
}

void buildBeach(Gen& g, uint64_t seed) {
    WorldData& w = g.w; Rng r(seed + 5150);
    static const uint32_t CLOTH[] = {0xd8553f, 0x2f8fa8, 0xe8b04a, 0x3f7f62, 0xd97b8e, 0x355c8a};
    const vec3 white = rgb(0xf1ebdc);
    auto put = [&](float x, float z) { return vec3(x, w.heightAt(x, z), z); };
    auto dry = [&](float x, float z, float low) { return w.heightAt(x, z) > low && !onRoad(g, {x, z}, 2.f); };
    // dune grass, thick towards the road, thin towards the sand; a path of boards through it every so often
    for (float z = BEACH_Z0 - 80.f; z < BEACH_Z1 + 60.f; z += 0.95f) {
        const float path = std::fabs(std::fmod(z - BEACH_Z0 + 1000 * PATH_EVERY, PATH_EVERY) - PATH_EVERY * 0.5f);
        const float bed = 0.5f + 0.5f * fbm2(z * 0.045f, 7.3f, 2, 77); // some stretches are bare
        if (path < 2.6f || bed < 0.42f) continue;
        for (int k = 0; k < 4; k++) {
            const float x = DUNE_X + r.range(-3.6f, 4.6f) + 2.2f * std::sin(z * 0.09f), zz = z + r.range(-0.5f, 0.5f);
            if (r.f() < 0.30f || !dry(x, zz, 0.8f)) continue;
            duneClump(w.chunkAt(x, zz).detail, put(x, zz), r.range(0.6f, 1.2f), r);
        }
        if (r.chance(0.05f)) { const float x = DUNE_X + r.range(-2.f, 1.5f); if (dry(x, z, 0.8f)) w.chunkAt(x, z).plants.push_back({put(x, z), r.range(0.9f, 1.5f), r.range(0, 2 * PI), PlantKind::Bush, (uint8_t)r.irange(0, 2), rgb(0x6f8a48)}); }
    }
    for (float z = BEACH_Z0 + PATH_EVERY * 0.5f; z < BEACH_Z1; z += PATH_EVERY) {
        bool clear = true; for (float x = 1280; x < 1298; x += 3) clear &= dry(x, z, 0.6f);
        if (!clear) continue;
        ChunkData& ch = w.chunkAt(1288, z);
        for (float x = 1277.f; x < 1298.f; x += 0.62f) ch.detail.addBox(put(x, z) + vec3(0, 0.03f, 0), vec3(0.28f, 0.035f, 1.25f), rgb(0xa8937a) * r.range(0.82f, 1.08f), MatParams());
        for (float sg : {-1.f, 1.f}) {
            for (float x = 1278.f; x < 1298.f; x += 2.8f) ch.detail.addBox(put(x, z + sg * 1.45f) + vec3(0, 0.4f, 0), vec3(0.05f, 0.45f, 0.05f), rgb(0x8f7c64), MatParams());
            for (float x = 1278.f; x < 1292.f; x += 2.8f) { const vec3 a = put(x, z + sg * 1.45f) + vec3(0, 0.74f, 0), b = put(x + 2.8f, z + sg * 1.45f) + vec3(0, 0.74f, 0), mid = (a + b) * 0.5f - vec3(0, 0.10f, 0); ch.detail.addTube(a, mid, 0.018f, 0.018f, 4, rgb(0xcbb891), MatParams()); ch.detail.addTube(mid, b, 0.018f, 0.018f, 4, rgb(0xcbb891), MatParams()); }
        }
    }
    // a hotel's stretch of beach: two rows of parasols with a pair of loungers each
    int set = 0;
    for (float z = BEACH_Z0 + 8.f; z < BEACH_Z1 - 44.f; z += 52.f + r.range(0.f, 22.f), set++) {
        const vec3 cloth = rgb(CLOTH[set % 6]), alt = r.chance(0.5f) ? white : cloth;
        const int along = r.irange(5, 9); const bool two = r.chance(0.7f);
        for (int row = 0; row < (two ? 2 : 1); row++) for (int i = 0; i < along; i++) {
            const float x = ROWS_X + row * 5.4f + r.range(-0.15f, 0.15f), zz = z + i * 4.1f + r.range(-0.15f, 0.15f);
            if (!dry(x + 2, zz, 0.75f)) continue;
            bool tower = false; for (float t = -1700; t < 200; t += 260) tower |= std::fabs(zz - t) < 5.f; // a lifeguard's hut
            const float lane = std::fmod(zz - BEACH_Z0 + 1260.f, 126.f); tower |= lane < 3.6f || lane > 122.4f; // where the walkers come down to the water
            if (tower) continue;
            ChunkData& ch = w.chunkAt(x, zz);
            parasol(ch, put(x - 0.3f, zz), cloth, alt, r.range(-0.4f, 0.4f), !r.chance(0.12f));
            for (float s : {-1.f, 1.f}) if (!r.chance(0.08f)) { const vec3 at = put(x + 0.3f, zz + s * 0.85f); const float back = r.chance(0.25f) ? 0.12f : r.range(0.6f, 0.95f), yaw = r.range(-0.07f, 0.07f); lounger(ch, at, yaw, white, back); w.bathers.push_back({at, yaw + PI * 0.5f, back < 0.3f ? WorldData::Bather::Flat : WorldData::Bather::Lounger}); }
            if (r.chance(0.35f)) ch.detail.addCylinder(put(x - 0.7f, zz + 0.1f), 0.2f, 0.42f, 7, rgb(0xd9c7a2), MatParams()); // a small table
        }
        // beside it: the kiosk that hires them out, or towels on the sand
        const float kz = z + along * 4.1f + 4.f;
        if (set % 3 == 1 && dry(ROWS_X, kz, 0.9f)) {
            ChunkData& ch = w.chunkAt(ROWS_X, kz); const vec3 c = put(ROWS_X, kz); MeshBuilder& m = ch.main;
            m.addBox(c + vec3(0, 0.55f, 0), vec3(1.5f, 0.55f, 1.5f), white * 0.95f, MatParams()); m.addBox(c + vec3(0, 1.13f, 0), vec3(1.72f, 0.05f, 1.72f), rgb(0x8a6a4a), MatParams());
            for (float a : {-1.f, 1.f}) for (float b : {-1.f, 1.f}) m.addBox(c + vec3(a * 1.4f, 1.7f, b * 1.4f), vec3(0.06f, 0.65f, 0.06f), white, MatParams());
            m.addBox(c + vec3(0, 1.55f, 0), vec3(0.75f, 0.42f, 0.75f), rgb(0x5a4a3c), MatParams());
            m.addPrism(c + vec3(0, 2.32f, 0), 2.35f, 2.35f, 0.75f, 0.9f, 0.9f, 0, cloth, MatParams()); m.addPrism(c + vec3(0, 3.12f, 0), 1.2f, 1.2f, 0.45f, 0.1f, 0.1f, 0, cloth * 1.08f, MatParams());
            ch.farMesh.addPrism(c + vec3(0, 2.32f, 0), 2.35f, 2.35f, 1.2f, 0.1f, 0.1f, 0, cloth, MatParams());
            ch.boxes.push_back({c + vec3(0, 0.6f, 0), vec3(1.6f, 0.6f, 1.6f)});
        }
        for (int i = r.irange(1, 4); i > 0; i--) {
            const float x = ROWS_X + r.range(-7.f, 9.f), zz = kz + 6.f + r.range(-3.f, 5.f); if (!dry(x, zz, 0.7f) || (x > ROWS_X - 3 && set % 3 == 1 && std::fabs(zz - kz) < 3.f)) continue;
            ChunkData& ch = w.chunkAt(x, zz); const vec3 c = put(x, zz); const float yaw = r.range(-0.5f, 0.5f); const vec3 k = rgb(CLOTH[r.irange(0, 5)]);
            ch.detail.addBox(c + vec3(0, 0.03f, 0), vec3(0.9f, 0.012f, 0.42f), k, MatParams(), yaw);
            for (float b : {-0.6f, 0.f, 0.6f}) ch.detail.addBox(c + vec3(std::cos(yaw) * b, 0.045f, -std::sin(yaw) * b), vec3(0.12f, 0.003f, 0.42f), white, MatParams(), yaw);
            w.bathers.push_back({c + vec3(0, 0.04f, 0), yaw + PI * 0.5f, set % 2 ? WorldData::Bather::Towel : WorldData::Bather::Sat});
            if (r.chance(0.6f)) { const vec3 e = c + vec3(-1.25f, 0.17f, 0.3f); ch.detail.addBox(e, vec3(0.24f, 0.17f, 0.17f), rgb(CLOTH[r.irange(0, 5)]), MatParams(MAT_PAINT)); ch.detail.addBox(e + vec3(0, 0.19f, 0), vec3(0.25f, 0.025f, 0.18f), white, MatParams(MAT_PAINT)); }
        }
    }
    // people stroll between the palms and the parasols, and along the water's edge
    for (float z = BEACH_Z0; z < BEACH_Z1 - 60.f; z += 126.f) {
        float shore = 1322.f; while (shore < 1345.f && w.heightAt(shore + 1.f, z + 60.f) > 0.45f) shore += 1.f;
        for (int k = 0; k < 7; k++) { Rng q(hash2i((int)z, k, 611)); const float zz = z + q.range(4.f, 122.f); float x = 1310.f; while (x < 1365.f && w.heightAt(x, zz) > q.range(-0.7f, 0.25f)) x += 0.5f; w.bathers.push_back({vec3(x, w.heightAt(x, zz), zz), q.range(-PI, PI), WorldData::Bather::Shore}); } // in the shallows and along them
        if (w.heightAt(1300, z + 60) < 0.8f) continue;
        w.sidewalks.push_back({{1299.f, z + 2.f}, {shore, z + 124.f}, w.heightAt(1300, z + 60), District::Beach, true});
    }
}
