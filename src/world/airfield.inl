// Glades Airstrip, included by worldgen.cpp. The runway lies north to south (18/36), so that planes come in over the swamp.
//   x -1494..-1466 runway   -1452..-1440 taxiway   -1440..-1402 apron   -1401..-1367 three open hangars, the terminal, the tower
// The gate is on the east side at z -670, on a spur from the Glades road. Ground heights: everything at GROUND.
namespace airfield {
constexpr float GROUND = 1.3f, Y0 = GROUND + 0.02f, RX = -1480, RW = 14, RZ0 = -1098, RZ1 = -578, TX = -1446, TW = 6;
const vec2 SITE_MN(-1506, -1112), SITE_MX(-1342, -562);
constexpr float HANGARS[3] = {-846, -806, -766}; // middles, along z
constexpr float GATE_Z = -670;

ChunkData& at(Gen& g, float x, float z) { return g.w.chunkAt(x, z); }
void slab(Gen& g, float x0, float x1, float z0, float z1, vec3 col, float up = 0) { // tarmac in pieces of one chunk each
    for (float z = z0; z < z1 - 0.01f; z += 40.f) { const float e = std::min(z + 40.f, z1); auto& ch = at(g, (x0 + x1) * 0.5f, (z + e) * 0.5f);
        for (MeshBuilder* m : {&ch.main, &ch.farMesh}) m->addQuad(vec3(x0, Y0 + up, e), vec3(x1, Y0 + up, e), vec3(x1, Y0 + up, z), vec3(x0, Y0 + up, z), col, MatParams(MAT_ROAD, 0, 3, 0), {x0, e}, {x1, e}, {x1, z}, {x0, z}); }
}
void mark(Gen& g, float x, float z, float hx, float hz, vec3 col) { at(g, x, z).main.addBox(vec3(x, Y0 + 0.012f, z), vec3(hx, 0.008f, hz), col, MatParams()); }
void line(Gen& g, vec2 a, vec2 b, float half, vec3 col) { // a painted line; in short pieces, each in its own chunk
    const float len = glm::length(b - a); const vec2 d = (b - a) / len; const int n = std::max(1, (int)std::ceil(len / 24.f));
    for (int i = 0; i < n; i++) { const vec2 m = a + d * (len * (i + 0.5f) / n); at(g, m.x, m.y).main.addBox(vec3(m.x, Y0 + 0.012f, m.y), vec3(half, 0.008f, len * 0.5f / n + half * 0.5f), col, MatParams(), std::atan2(d.x, d.y)); }
}
void digits(Gen& g, const char* s, float z, bool south) { // read by whoever lands: bars like those of a clock, 9 m tall
    static const uint8_t SEG[10] = {0x3f, 0x06, 0x5b, 0x4f, 0x66, 0x6d, 0x7d, 0x07, 0x7f, 0x6f}; const float w = 1.5f, h = 4.5f, t = 0.38f, f = south ? 1.f : -1.f;
    for (int i = 0; s[i]; i++) { const float cx = RX + f * (i ? 2.6f : -2.6f); const uint8_t m = SEG[s[i] - '0'];
        auto seg = [&](int bit, float x, float up, float hx, float hz) { if (m >> bit & 1) mark(g, cx + f * x, z - f * up, hx, hz, rgb(0xeeeeea)); };
        seg(0, 0, h, w + t, t); seg(1, w, h * 0.5f, t, h * 0.5f); seg(2, w, -h * 0.5f, t, h * 0.5f); seg(3, 0, -h, w + t, t); seg(4, -w, -h * 0.5f, t, h * 0.5f); seg(5, -w, h * 0.5f, t, h * 0.5f); seg(6, 0, 0, w, t); }
}
void solidBox(ChunkData& ch, MeshBuilder& m, vec3 c, vec3 h, vec3 col, MatParams mp = MatParams()) { m.addBox(c, h, col, mp, 0, true); ch.boxes.push_back({c, h}); }

void level(Gen& g) {
    auto flat = [&](vec2 mn, vec2 mx, float blend) {
        for (int j = 0; j < HM_N; j++) { const float z = HM_ORIGIN + j * HM_STEP; if (z < mn.y - blend || z > mx.y + blend) continue;
            for (int i = 0; i < HM_N; i++) { const float x = HM_ORIGIN + i * HM_STEP; if (x < mn.x - blend || x > mx.x + blend) continue;
                const float dx = std::max({mn.x - x, x - mx.x, 0.f}), dz = std::max({mn.y - z, z - mx.y, 0.f}), k = 1.f - saturate(std::sqrt(dx * dx + dz * dz) / blend);
                g.H(i, j) = lerpf(g.H(i, j), GROUND, smoothstepf(0.f, 1.f, k)); } } };
    flat(SITE_MN - vec2(6), SITE_MX + vec2(6), 14.f); flat(vec2(SITE_MX.x - 4, GATE_Z - 12), vec2(-1318, GATE_Z + 12), 10.f);
}

// Corrugated sheet over a steel frame, a curved roof, open to the west: a plane, a car or a man can go in.
void hangar(Gen& g, float cz, vec3 col, const char* name) {
    const float x0 = -1401, x1 = -1367, hz = 15.f, wall = 6.6f, rise = 3.6f; const float cx = (x0 + x1) * 0.5f; auto& ch = at(g, cx, cz); const MatParams tin(MAT_DEFAULT, 0, 21), steel(MAT_PAINT); const vec3 frame = rgb(0x8c9298);
    const float y = Y0;
    slab(g, x0 - 1.f, x0 + 2.f, cz - hz, cz + hz, rgb(0x9a9a96), 0.015f);
    { const MatParams in(MAT_DEFAULT, 0, 9); const vec3 pale = glm::mix(col, vec3(0.8f), 0.35f); const float a = x0 + 2.f, b = x1 - 0.12f, z0 = cz - hz + 0.12f, z1 = cz + hz - 0.12f; // the inside is lit by its own lamps
      ch.main.addQuad({a, y + 0.016f, z1}, {b, y + 0.016f, z1}, {b, y + 0.016f, z0}, {a, y + 0.016f, z0}, rgb(0x8c8c88), in); ch.main.addQuad({b, y, z1}, {b, y, z0}, {b, y + wall, z0}, {b, y + wall, z1}, pale, in);
      ch.main.addQuad({a, y, z0}, {b, y, z0}, {b, y + wall, z0}, {a, y + wall, z0}, pale, in); ch.main.addQuad({b, y, z1}, {a, y, z1}, {a, y + wall, z1}, {b, y + wall, z1}, pale, in); ch.main.addQuad({b, y + wall, z1}, {b, y + wall, z0}, {b, y + wall + rise * 0.8f, cz - 6.f}, {b, y + wall + rise * 0.8f, cz + 6.f}, pale, in); }
    for (float s : {-1.f, 1.f}) solidBox(ch, ch.main, vec3(cx, y + wall * 0.5f, cz + s * hz), vec3((x1 - x0) * 0.5f, wall * 0.5f, 0.10f), col, tin);
    solidBox(ch, ch.main, vec3(x1, y + wall * 0.5f, cz), vec3(0.10f, wall * 0.5f, hz), col, tin);
    const int N = 10; auto arc = [&](int i, float in) { const float a = PI * i / N; return vec2(cz - std::cos(a) * (hz + 0.35f - in), y + wall + std::sin(a) * (rise - in)); };
    for (int i = 0; i < N; i++) { const vec2 a = arc(i, 0), b = arc(i + 1, 0), c = arc(i, 0.12f), d = arc(i + 1, 0.12f); const vec3 rc = glm::mix(col, vec3(0.62f), 0.5f);
        for (MeshBuilder* m : {&ch.main, &ch.farMesh}) { m->addQuad({x0 - 0.8f, a.y, a.x}, {x1 + 0.3f, a.y, a.x}, {x1 + 0.3f, b.y, b.x}, {x0 - 0.8f, b.y, b.x}, rc, tin, {0, 0}, {35, 0}, {35, 3}, {0, 3}); m->addQuad({x0 - 0.8f, b.y, b.x}, {x1 + 0.3f, b.y, b.x}, {x1 + 0.3f, a.y, a.x}, {x0 - 0.8f, a.y, a.x}, rc, tin, {0, 0}, {35, 0}, {35, 3}, {0, 3}); }
        ch.main.addQuad({x0 + 0.1f, d.y, d.x}, {x1, d.y, d.x}, {x1, c.y, c.x}, {x0 + 0.1f, c.y, c.x}, rgb(0x9ea4a8), MatParams(MAT_DEFAULT, 0, 9)); // the inside
        // gables: the back one shut, the front one down to the head of the doors
        for (float x : {x1, x0}) for (int k = 0; k < 2; k++) { vec3 p(x, y + wall, a.x), q(x, y + wall, b.x), r(x, b.y, b.x), t(x, a.y, a.x); if (k) { std::swap(p, q); std::swap(r, t); } ch.main.addQuad(p, q, r, t, col, tin, {p.z, 0}, {q.z, 0}, {r.z, 3}, {t.z, 3}); }
    }
    ch.boxes.push_back({vec3(cx, y + wall + rise * 0.6f, cz), vec3((x1 - x0) * 0.5f, rise * 0.5f, hz * 0.8f)});
    for (float x = x0 + 0.4f; x < x1; x += 8.2f) { // frames
        for (float s : {-1.f, 1.f}) ch.detail.addBox(vec3(x, y + wall * 0.5f, cz + s * (hz - 0.25f)), vec3(0.09f, wall * 0.5f, 0.14f), frame, steel);
        ch.detail.addBox(vec3(x, y + wall, cz), vec3(0.08f, 0.13f, hz - 0.2f), frame, steel, 0, true); for (int i = 1; i < 6; i++) ch.trim.addTube(vec3(x, y + wall, cz - hz + i * 5.f), vec3(x, y + wall + rise * 0.86f, cz - hz + i * 5.f + (i < 3 ? 2.2f : i > 3 ? -2.2f : 0.f)), 0.05f, 0.05f, 5, frame, steel);
        if (x < x1 - 4) for (float s : {-6.f, 6.f}) ch.detail.addBox(vec3(x + 3.f, y + wall - 0.18f, cz + s), vec3(0.8f, 0.05f, 0.16f), rgb(0xfff6e4), MatParams(MAT_EMISSIVE, 2), 0, true);
    }
    for (float s : {-1.f, 1.f}) for (int k = 0; k < 2; k++) solidBox(ch, ch.main, vec3(x0 - 0.12f - 0.22f * k, y + wall * 0.5f, cz + s * (hz + 2.2f - 3.4f * k)), vec3(0.08f, wall * 0.5f, 2.2f), glm::mix(col, vec3(0.3f), 0.25f), tin); // doors, run back on their rails
    ch.detail.addBox(vec3(x0 - 0.25f, y + wall + 0.1f, cz), vec3(0.22f, 0.12f, hz + 4.4f), frame, steel, 0, true);
    { Wall w{vec3(x0 - 0.95f, y, cz), vec3(0, 0, 1), vec3(-1, 0, 0), 0}; const float hw = stb_easy_font_width(const_cast<char*>(name)) * 0.80f / 14.f + 0.5f; w.quad(ch.detail, -hw, hw, 7.15f, 8.55f, 0.f, rgb(0x1d3a5a), SIGN); letters(ch.detail, w, name, 0, 7.45f, 0.02f, 0.80f, SIGN_WHITE, SIGN_LIT); }
    // a workbench, drums, a tool chest and a ladder along the back
    Rng q(hash2i((int)cz, 7, 77)); solidBox(ch, ch.detail, vec3(x1 - 0.8f, y + 0.46f, cz - 6.f), vec3(0.45f, 0.46f, 2.6f), rgb(0x6a4c30)); solidBox(ch, ch.detail, vec3(x1 - 0.7f, y + 0.55f, cz - 1.6f), vec3(0.35f, 0.55f, 0.7f), rgb(0xb8261c), steel);
    for (int i = 0; i < 4; i++) { const vec3 d(x1 - 0.9f - (i & 1) * 0.7f, y, cz + 5.f + (i / 2) * 0.72f); ch.detail.addCylinder(d, 0.3f, 0.9f, 12, i % 3 ? rgb(0x2a5a8a) : rgb(0xc8a028), steel); ch.boxes.push_back({d + vec3(0, 0.45f, 0), vec3(0.28f, 0.45f, 0.28f)}); }
    ch.detail.addBox(vec3(x1 - 0.14f, y + 2.3f, cz - 6.f), vec3(0.03f, 0.7f, 2.4f), rgb(0xc0a070), MatParams());
    g.footprints.push_back({vec2(cx, cz), vec2((x1 - x0) * 0.5f, hz), col});
}

void terminal(Gen& g) { // low, white, a deep porch on the field side
    const vec3 c(-1384, Y0, -716); const vec3 h(9.f, 2.1f, 14.f); auto& ch = at(g, c.x, c.z); const vec3 white = rgb(0xeae4d6), teal = rgb(0x2a7a78);
    for (MeshBuilder* m : {&ch.main, &ch.farMesh}) { m->addBoxSides(c + vec3(0, h.y, 0), h, white, MatParams(MAT_DEFAULT, 0, 22), rgb(0xb0aca4), MatParams(MAT_ROOF)); m->addBox(c + vec3(-1.4f, 4.38f, 0), vec3(h.x + 2.4f, 0.18f, h.z + 0.8f), rgb(0xf4f0e6), MatParams(), 0, true); }
    ch.boxes.push_back({c + vec3(0, h.y, 0), h}); g.footprints.push_back({vec2(c.x, c.z), vec2(h.x, h.z), white});
    ch.detail.addBox(c + vec3(-1.4f, 4.38f, 0), vec3(h.x + 2.43f, 0.07f, h.z + 0.83f), teal, MatParams(MAT_PAINT), 0, true);
    for (float side : {-1.f, 1.f}) { Wall w{c + vec3(side * h.x, 0, 0), vec3(0, 0, -side), vec3(side, 0, 0), h.z * 2};
        for (float u = -11.2f; u < 11.5f; u += 2.8f) { const bool door = std::fabs(u) < 0.1f; w.quad(ch.detail, u - 1.2f, u + 1.2f, door ? 0.1f : 0.7f, 3.0f, 0.02f, rgb(0x26343c), MatParams(MAT_GLASS)); for (float k : {-1.25f, door ? 0.f : -1.25f, 1.25f}) w.box(ch.detail, u + k, 1.65f, 0.05f, 0.05f, 1.5f, 0.05f, teal, MatParams(MAT_PAINT)); w.box(ch.detail, u, 3.05f, 0.05f, 1.3f, 0.05f, 0.05f, teal, MatParams(MAT_PAINT)); } 
        w.quad(ch.detail, -6.f, 6.f, 3.25f, 4.05f, 0.03f, teal, SIGN); letters(ch.detail, w, "GLADES AIRSTRIP", 0, 3.42f, 0.05f, 0.46f, SIGN_WHITE, SIGN_LIT); }
    for (float z = -13.f; z <= 13.1f; z += 6.5f) { const vec3 p = c + vec3(-h.x - 2.9f, 0, z); ch.main.addCylinder(p, 0.11f, 4.2f, 8, white, MatParams()); ch.boxes.push_back({p + vec3(0, 2.1f, 0), vec3(0.11f, 2.1f, 0.11f)}); }
    for (float z : {-9.f, -3.f, 4.f, 9.5f}) { ch.detail.addBox(c + vec3(-h.x - 1.f, 0.44f, z), vec3(0.24f, 0.04f, 1.1f), rgb(0x8a5a34), MatParams()); ch.detail.addBox(c + vec3(-h.x - 1.f, 0.2f, z), vec3(0.2f, 0.2f, 0.06f), rgb(0x50545a), MatParams()); }
    for (int i = 0; i < 4; i++) ch.detail.addBox(c + vec3(2.f, 4.9f, -9.f + i * 6.f), vec3(0.9f, 0.4f, 0.7f), rgb(0xa8aca8), MatParams());
}

void tower(Gen& g) { // a square shaft with a stair window, a glazed cab whose panes lean out, a gallery round it
    const vec3 b(-1360, Y0, -697); auto& ch = at(g, b.x, b.z); const vec3 conc = rgb(0xd8d2c4), steel = rgb(0x4a5258); const float H = 14.5f; const MatParams P_(MAT_PAINT);
    solidBox(ch, ch.main, b + vec3(0, 1.7f, 0), vec3(6.f, 1.7f, 4.6f), rgb(0xe4ded0), MatParams(MAT_DEFAULT, 0, 22)); solidBox(ch, ch.main, b + vec3(0, H * 0.5f, 0), vec3(1.9f, H * 0.5f, 1.9f), conc, MatParams(MAT_DEFAULT, 0, 22)); ch.farMesh.addBox(b + vec3(0, H * 0.5f, 0), vec3(1.9f, H * 0.5f, 1.9f), conc, MatParams());
    ch.detail.addBox(b + vec3(-1.92f, H * 0.52f, 0), vec3(0.03f, H * 0.40f, 0.45f), rgb(0x22303a), MatParams(MAT_GLASS)); for (float s : {-1.f, 1.f}) ch.detail.addBox(b + vec3(-6.02f, 1.9f, s * 2.2f), vec3(0.03f, 0.7f, 1.2f), rgb(0x22303a), MatParams(MAT_GLASS)); ch.detail.addBox(b + vec3(-6.03f, 1.1f, 0), vec3(0.04f, 1.1f, 0.5f), rgb(0x2a7a78), P_);
    g.footprints.push_back({vec2(b.x, b.z), vec2(6.f, 4.6f), conc});
    const float f = b.y + H; ch.main.addBox(vec3(b.x, f, b.z), vec3(4.2f, 0.16f, 4.2f), conc, MatParams(), 0, true);
    for (int i = 0; i < 8; i++) { const float a0 = PI / 4 * i + PI / 8, a1 = a0 + PI / 4, r0 = 2.75f, r1 = 3.55f, y0 = f + 0.95f, y1 = f + 3.05f; auto p = [&](float a, float r, float y) { return vec3(b.x + std::cos(a) * r, y, b.z + std::sin(a) * r); };
        for (MeshBuilder* m : {&ch.main, &ch.farMesh}) { m->addQuad(p(a1, r0, f), p(a0, r0, f), p(a0, r0, y0), p(a1, r0, y0), rgb(0xe8e2d4), MatParams()); m->addQuad(p(a1, r0, y0), p(a0, r0, y0), p(a0, r1, y1), p(a1, r1, y1), rgb(0x24404c), MatParams(MAT_GLASS)); m->addQuad(p(a1, r1 + 0.35f, y1 + 0.35f), p(a0, r1 + 0.35f, y1 + 0.35f), vec3(b.x, y1 + 0.75f, b.z), vec3(b.x, y1 + 0.75f, b.z), rgb(0xc8c4b8), MatParams(MAT_ROOF)); }
        ch.main.addQuad(p(a1, r1 + 0.35f, y1), p(a0, r1 + 0.35f, y1), p(a0, r1 + 0.35f, y1 + 0.35f), p(a1, r1 + 0.35f, y1 + 0.35f), rgb(0xe8e2d4), MatParams()); ch.main.addQuad(p(a0, r1 + 0.35f, y1), p(a1, r1 + 0.35f, y1), p(a1, r1 - 0.1f, y1), p(a0, r1 - 0.1f, y1), rgb(0xb8b2a4), MatParams());
        ch.detail.addTube(p(a0, r0, y0), p(a0, r1, y1), 0.05f, 0.05f, 6, steel, P_); // mullions
        ch.detail.addTube(p(a0, 4.f, f + 0.1f), p(a0, 4.f, f + 1.1f), 0.03f, 0.03f, 5, steel, P_); for (float k : {0.6f, 1.1f}) ch.detail.addTube(p(a0, 4.f, f + k), p(a1, 4.f, f + k), 0.025f, 0.025f, 5, steel, P_); }
    ch.detail.addBox(vec3(b.x, f + 2.95f, b.z), vec3(1.1f, 0.05f, 1.1f), rgb(0xffe8c0), MatParams(MAT_EMISSIVE, 1), 0, true); ch.detail.addBox(vec3(b.x, f + 0.75f, b.z), vec3(1.5f, 0.35f, 1.5f), rgb(0x3a4046), MatParams());
    ch.boxes.push_back({vec3(b.x, f + 1.6f, b.z), vec3(2.9f, 1.6f, 2.9f)});
    const vec3 top(b.x + 1.4f, f + 3.6f, b.z + 1.2f); ch.detail.addTube(top, top + vec3(0, 6.f, 0), 0.06f, 0.03f, 6, rgb(0xd84030), P_); for (int i = 1; i < 5; i++) for (float s : {-1.f, 1.f}) ch.detail.addTube(top + vec3(0, i * 1.1f, 0), top + vec3(s * 0.7f, i * 1.1f, 0), 0.015f, 0.015f, 4, steel, P_);
    for (int i = 0; i < 3; i++) { const float a = i * 2.1f; ch.trim.addTube(top + vec3(0, 5.f, 0), vec3(b.x + std::cos(a) * 3.4f, f + 3.4f, b.z + std::sin(a) * 3.4f), 0.008f, 0.008f, 4, steel, P_); }
    g.w.air.radar = vec3(b.x - 0.6f, f + 3.75f, b.z - 0.6f); g.w.air.beacon = top + vec3(0, 6.1f, 0);
}

void truck(ChunkData& ch, vec3 p, float yaw, int kind) { // 0 fuel bowser, 1 baggage tug with carts, 2 stairs on wheels, 3 ground power
    const quat q = glm::angleAxis(yaw, vec3(0, 1, 0)); const mat3 R = glm::mat3_cast(q); const MatParams P_(MAT_PAINT), M_; const vec3 yellow = rgb(0xe0b020), white = rgb(0xece8dc), dark = rgb(0x202326);
    auto b = [&](vec3 c, vec3 h, vec3 col, MatParams m) { ch.main.addOrientedBox(p + R * c, h, R, col, m); };
    auto w = [&](float x, float z, float r) { ch.detail.addTube(p + R * vec3(x - 0.12f, r, z), p + R * vec3(x + 0.12f, r, z), r, r, 14, dark, M_); ch.detail.addTube(p + R * vec3(x - 0.13f, r, z), p + R * vec3(x + 0.13f, r, z), r * 0.5f, r * 0.5f, 10, rgb(0xb8bcc0), P_); };
    auto solid_ = [&](vec3 c, vec3 h) { ch.boxes.push_back({p + R * c, h, q}); };
    if (kind == 0) {
        b({0, 0.62f, -0.4f}, {0.55f, 0.12f, 3.6f}, dark, M_); b({0, 1.25f, 2.55f}, {1.05f, 0.62f, 0.85f}, white, P_); mat3 I = R; const vec3 cab = p + R * vec3(0, 1.86f, 2.45f); ch.main.addPrism(cab, 1.05f, 0.75f, 0.62f, 0.92f, 0.55f, -0.08f, rgb(0x1c2a33), MatParams(MAT_GLASS), &I); b({0, 2.51f, 2.36f}, {0.93f, 0.04f, 0.56f}, white, P_);
        ch.main.addTube(p + R * vec3(0, 1.72f, -3.7f), p + R * vec3(0, 1.72f, 1.4f), 1.0f, 1.0f, 20, white, P_); ch.main.addTube(p + R * vec3(0, 1.72f, -0.6f), p + R * vec3(0, 1.72f, -0.2f), 1.012f, 1.012f, 20, rgb(0xc42c22), P_); b({0, 2.76f, -1.2f}, {0.3f, 0.04f, 2.1f}, rgb(0x8a8e92), M_); b({0, 0.72f, 3.45f}, {1.06f, 0.16f, 0.08f}, dark, M_);
        b({1.06f, 1.0f, -2.6f}, {0.05f, 0.35f, 0.5f}, rgb(0x70757a), P_); for (float x : {-0.95f, 0.95f}) { w(x, 2.3f, 0.48f); w(x, -1.7f, 0.48f); w(x, -2.75f, 0.48f); } solid_({0, 1.4f, -0.2f}, {1.08f, 1.3f, 3.7f});
    } else if (kind == 1) {
        b({0, 0.62f, 0}, {0.65f, 0.26f, 1.15f}, yellow, P_); b({0, 0.98f, -0.55f}, {0.6f, 0.14f, 0.3f}, dark, M_); b({0, 1.3f, -0.85f}, {0.6f, 0.3f, 0.05f}, dark, M_); for (float x : {-0.6f, 0.6f}) { w(x, 0.75f, 0.28f); w(x, -0.75f, 0.28f); } solid_({0, 0.7f, 0}, {0.72f, 0.7f, 1.2f});
        for (int i = 0; i < 2; i++) { const float z = -2.9f - i * 2.7f; b({0, 0.48f, z}, {0.75f, 0.05f, 1.05f}, rgb(0x60666c), P_); for (float x : {-0.72f, 0.72f}) for (float k : {-1.f, 1.f}) b({x, 0.95f, z + k}, {0.02f, 0.45f, 0.02f}, rgb(0x9aa0a4), P_); b({0, 1.42f, z}, {0.78f, 0.03f, 1.08f}, rgb(0x2a7a78), P_); b({-0.1f, 0.78f, z - 0.3f}, {0.5f, 0.24f, 0.4f}, rgb(0x5a3a2a), M_); b({0.15f, 0.72f, z + 0.5f}, {0.4f, 0.18f, 0.35f}, rgb(0x24344c), M_); for (float x : {-0.66f, 0.66f}) { w(x, z + 0.7f, 0.2f); w(x, z - 0.7f, 0.2f); } b({0, 0.42f, z + 1.35f}, {0.03f, 0.03f, 0.35f}, dark, M_); solid_({0, 0.75f, z}, {0.8f, 0.7f, 1.1f}); }
    } else if (kind == 2) {
        for (int i = 0; i < 9; i++) b({0, 0.35f + i * 0.2f, 1.2f - i * 0.26f}, {0.55f, 0.03f, 0.15f}, rgb(0xb0b4b8), P_); b({0, 2.0f, -1.5f}, {0.6f, 0.04f, 0.5f}, rgb(0xb0b4b8), P_); for (float x : {-0.6f, 0.6f}) { ch.detail.addTube(p + R * vec3(x, 1.25f, 1.3f), p + R * vec3(x, 2.95f, -1.1f), 0.03f, 0.03f, 6, yellow, P_); ch.detail.addTube(p + R * vec3(x, 2.95f, -1.1f), p + R * vec3(x, 2.95f, -1.95f), 0.03f, 0.03f, 6, yellow, P_); for (float z : {1.25f, -1.1f, -1.95f}) ch.detail.addTube(p + R * vec3(x, 0.25f, z), p + R * vec3(x, z > 0 ? 1.25f : 2.95f, z), 0.03f, 0.03f, 6, yellow, P_); w(x, 0.9f, 0.2f); w(x, -1.5f, 0.2f); } solid_({0, 1.0f, -0.4f}, {0.62f, 1.0f, 1.6f});
    } else { b({0, 0.75f, 0}, {0.55f, 0.42f, 0.95f}, yellow, P_); b({0, 0.85f, 0.96f}, {0.4f, 0.22f, 0.02f}, dark, M_); for (float x : {-0.5f, 0.5f}) { w(x, 0.6f, 0.22f); w(x, -0.6f, 0.22f); } b({0, 0.36f, 1.4f}, {0.03f, 0.03f, 0.5f}, dark, M_); solid_({0, 0.7f, 0}, {0.6f, 0.6f, 1.f}); }
}

void parked(Gen& g, int kind, vec3 p, float yaw, vec3 paint, vec3 trim, bool in = false) { // stands there for good: part of the scenery, with something solid inside
    MeshBuilder m; aircraft::build(kind, m, paint, trim); const auto& s = aircraft::spec(kind); if (s.props) { MeshBuilder pr; aircraft::buildProp(kind, pr, false); for (int i = 0; i < s.props; i++) m.append(pr, glm::translate(mat4(1.f), s.prop[i]) * glm::rotate(mat4(1.f), 0.5f + i, vec3(0, 0, 1))); }
    if (in) for (auto& v : m.verts) v.params[2] = 9;
    auto& ch = at(g, p.x, p.z); const quat q = glm::angleAxis(yaw, vec3(0, 1, 0)); ch.main.append(m, glm::translate(mat4(1.f), p) * glm::mat4_cast(q));
    const float mid = kind == aircraft::Jet ? 1.8f : kind == aircraft::Twin ? 1.6f : 1.35f; ch.boxes.push_back({p + q * vec3(0, mid, -0.2f), vec3(0.62f, 0.75f, s.length * 0.44f), q}); const bool high = kind == aircraft::Prop || kind == aircraft::Sea;
    ch.boxes.push_back({p + q * vec3(0, high ? s.height * 0.8f : 1.35f, kind == aircraft::Jet ? -0.6f : 0.4f), vec3(s.span * 0.48f, 0.14f, 0.7f), q});
}

void fence(Gen& g, vec2 a, vec2 b) { // chain link on posts, three strands of wire on top
    const float len = glm::length(b - a); const vec2 d = (b - a) / len; const int n = std::max(1, (int)std::round(len / 3.f)); const float step = len / n; const vec3 zinc = rgb(0x9aa0a2); const MatParams P_(MAT_PAINT);
    for (int i = 0; i <= n; i++) { const vec2 p = a + d * (step * i); const float y = std::min(GROUND, g.w.heightAt(p.x, p.y)); auto& ch = g.chunk(p); ch.detail.addBox(vec3(p.x, y + 1.15f, p.y), vec3(0.03f, 1.25f, 0.03f), zinc, P_); if (i == n) break;
        const vec2 q = p + d * step; const vec3 A(p.x, GROUND, p.y), B(q.x, GROUND, q.y); auto pt = [&](float t, float h) { return glm::mix(A, B, t) + vec3(0, h, 0); };
        ch.detail.addTube(pt(0, 2.15f), pt(1, 2.15f), 0.022f, 0.022f, 4, zinc, P_); for (float h : {2.27f, 2.38f}) ch.trim.addTube(pt(0, h), pt(1, h), 0.007f, 0.007f, 3, zinc, P_);
        for (int k = -5; k < 8; k++) for (float s : {1.f, -1.f}) { float t0 = k * 0.125f, t1 = t0 + 0.68f, h0 = 0.05f, h1 = 2.12f; if (t0 < 0) { h0 += (h1 - h0) * (-t0 / 0.68f); t0 = 0; } if (t1 > 1) { h1 -= (2.07f) * ((t1 - 1) / 0.68f); t1 = 1; } if (h1 <= h0) continue; if (s < 0) { t0 = 1 - t0; t1 = 1 - t1; } ch.trim.addTube(pt(t0, h0), pt(t1, h1), 0.006f, 0.006f, 3, zinc, P_); } }
    const vec2 m = (a + b) * 0.5f; const int pieces = std::max(1, (int)std::ceil(len / 60.f)); (void)m;
    for (int i = 0; i < pieces; i++) { const vec2 c = a + d * (len * (i + 0.5f) / pieces); const float half = len * 0.5f / pieces; g.chunk(c).boxes.push_back({vec3(c.x, GROUND + 1.1f, c.y), std::fabs(d.x) > 0.5f ? vec3(half, 1.1f, 0.05f) : vec3(0.05f, 1.1f, half)}); }
}

void build(Gen& g, uint32_t seed) {
    Rng r(seed + 21); const vec3 tar = rgb(0x46464a), old = rgb(0x5e5e60), white = rgb(0xeeeeea), yellow = rgb(0xe6b422);
    slab(g, RX - RW, RX + RW, RZ0, RZ1, tar); slab(g, TX - TW, TX + TW, RZ0 + 4, RZ1 - 4, old); for (float z : {RZ0 + 12.f, -838.f, RZ1 - 12.f}) slab(g, RX + RW, TX - TW, z - 8.f, z + 8.f, old); slab(g, TX + TW, -1401, -864, -596, old); slab(g, -1401, -1346, -686, -640, old); slab(g, -1346, -1318, GATE_Z - 8, GATE_Z + 8, old);
    // the runway: edges, middle, thresholds, numbers, touchdown bars
    for (float s : {-1.f, 1.f}) line(g, {RX + s * (RW - 0.7f), RZ0 + 2}, {RX + s * (RW - 0.7f), RZ1 - 2}, 0.22f, white);
    for (float z = RZ0 + 48; z < RZ1 - 50; z += 24.f) mark(g, RX, z + 6.f, 0.28f, 6.f, white);
    for (float e : {-1.f, 1.f}) { const float z = e < 0 ? RZ0 : RZ1; for (int i = 0; i < 4; i++) for (float s : {-1.f, 1.f}) mark(g, RX + s * (1.9f + i * 2.7f), z - e * 14.f, 0.85f, 9.f, white); digits(g, e < 0 ? "18" : "36", z - e * 32.f, e > 0); for (float s : {-1.f, 1.f}) { mark(g, RX + s * 5.4f, z - e * 92.f, 1.5f, 11.f, white); for (int i = 0; i < 2; i++) mark(g, RX + s * (4.4f + i * 1.9f), z - e * 140.f, 0.6f, 9.f, white); } }
    // the taxiway: a yellow line all the way, curving into each link; bars to hold at
    line(g, {TX, RZ0 + 12}, {TX, RZ1 - 12}, 0.1f, yellow); for (float z : {RZ0 + 12.f, -838.f, RZ1 - 12.f}) { line(g, {RX + 6, z}, {TX, z}, 0.1f, yellow); for (float k : {0.f, 0.7f}) mark(g, RX + RW + 6.f + k, z, 0.12f, 7.4f, yellow); }
    for (float z : HANGARS) line(g, {TX, z}, {-1390, z}, 0.1f, yellow); line(g, {TX, -716}, {-1412, -716}, 0.1f, yellow); for (float z = -748; z < -690; z += 16.f) { mark(g, -1414, z, 0.1f, 3.f, yellow); mark(g, -1417, z, 3.f, 0.1f, yellow); }
    // lights: small, on stalks. White along the runway, green and red at its ends, blue by the taxiway
    auto light = [&](float x, float z, vec3 c) { auto& ch = at(g, x, z); ch.detail.addCylinder(vec3(x, Y0, z), 0.05f, 0.16f, 6, rgb(0xd8a020), MatParams()); ch.detail.addCylinder(vec3(x, Y0 + 0.16f, z), 0.075f, 0.11f, 8, c, MatParams(MAT_EMISSIVE, 2), 0.05f); };
    for (float z = RZ0; z <= RZ1 + 1; z += 26.f) for (float s : {-1.f, 1.f}) light(RX + s * (RW + 1.2f), z, rgb(0xfff0c8)); for (float i = -5; i <= 5; i++) { light(RX + i * 2.5f, RZ0 - 1.5f, i < 0 ? rgb(0x30ff70) : rgb(0xff3020)); light(RX + i * 2.5f, RZ1 + 1.5f, i < 0 ? rgb(0xff3020) : rgb(0x30ff70)); }
    for (float z = RZ0 + 30; z < RZ1 - 20; z += 26.f) if (std::fabs(z + 838.f) > 12.f) light(TX - TW - 0.6f, z, rgb(0x3060ff));
    const vec3 cols[3] = {rgb(0x9fb0b4), rgb(0xb8ab90), rgb(0x8ea48e)}; const char* names[3] = {"BAYOU AIR CARGO", "GLADES FLYING CLUB", "HALCYON CHARTER"}; for (int i = 0; i < 3; i++) hangar(g, HANGARS[i], cols[i], names[i]);
    terminal(g); tower(g);
    const vec3 cream = rgb(0xf0ece0); // the planes
    parked(g, aircraft::Twin, {-1384.5f, Y0 + 0.015f, HANGARS[0]}, -PI * 0.5f, rgb(0xc8c4b4), rgb(0x5a3428), true); parked(g, aircraft::Prop, {-1383, Y0 + 0.015f, HANGARS[1] + 5.5f}, -PI * 0.5f, cream, rgb(0xb03024), true); 
    g.w.air.stands = {{aircraft::Prop, {-1420, Y0, -740}, -PI * 0.42f, cream, rgb(0x2a6a9a)}, {aircraft::Prop, {-1419, Y0, -724}, -PI * 0.55f, rgb(0xf0d060), rgb(0x28282c)}, {aircraft::Twin, {-1420, Y0, -616}, -PI * 0.5f, rgb(0xe6e2d6), rgb(0x2a7a58)}, {aircraft::Prop, {-1383, Y0 + 0.015f, HANGARS[2]}, -PI * 0.5f, rgb(0xf4f4f2), rgb(0x1e4a7a)}}; // stand there until somebody takes them: game_flight.cpp
    if (getenv("BK_SEAPLANE")) parked(g, aircraft::Sea, {-1430, Y0, -660}, -PI * 0.5f, rgb(0xf0d048), rgb(0x1c4a70)); // debug: a look at it, until it has docks
    // fuel: two tanks lying in a walled basin, pumps in front
    { const vec3 f(-1378, Y0, -612); auto& ch = at(g, f.x, f.z); for (float s : {-1.f, 1.f}) { solidBox(ch, ch.main, f + vec3(0, 0.4f, s * 6.f), vec3(8.f, 0.4f, 0.15f), rgb(0xb8b2a4)); solidBox(ch, ch.main, f + vec3(s * 8.f, 0.4f, 0), vec3(0.15f, 0.4f, 6.f), rgb(0xb8b2a4)); const vec3 t = f + vec3(0, 2.3f, s * 2.8f);
            for (MeshBuilder* m : {&ch.main, &ch.farMesh}) m->addTube(t - vec3(6.2f, 0, 0), t + vec3(6.2f, 0, 0), 1.55f, 1.55f, 22, rgb(0xe8e6de), MatParams(MAT_PAINT)); ch.boxes.push_back({t, vec3(6.2f, 1.4f, 1.3f)}); for (float x : {-4.f, 4.f}) ch.main.addBox(t + vec3(x, -1.6f, 0), vec3(0.3f, 0.75f, 1.2f), rgb(0x8a8e90), MatParams());
            ch.detail.addTube(t - vec3(5.f, 0, 0), t - vec3(4.6f, 0, 0), 1.565f, 1.565f, 22, s > 0 ? rgb(0xc42c22) : rgb(0x2a5aa0), MatParams(MAT_PAINT)); Wall w{t + vec3(0, -2.3f, s * 1.57f), vec3(s, 0, 0), vec3(0, 0, s), 0}; letters(ch.detail, w, s > 0 ? "JET A" : "AVGAS", 0, 2.05f, 0.f, 0.55f, rgb(0x222426), SIGN); }
        ch.detail.addTube(f + vec3(-6.4f, 0.8f, -2.8f), f + vec3(-9.4f, 0.8f, -2.8f), 0.06f, 0.06f, 8, rgb(0x70757a), MatParams(MAT_PAINT)); solidBox(ch, ch.main, f + vec3(-9.6f, 0.75f, 0), vec3(0.35f, 0.75f, 0.5f), rgb(0xc42c22), MatParams(MAT_PAINT)); g.footprints.push_back({vec2(f.x, f.z), vec2(8, 6), rgb(0xd0ccc0)}); }
    truck(at(g, -1406, -634), {-1406, Y0, -634}, 0.3f, 0); truck(at(g, -1409, -697), {-1409, Y0, -697}, 1.2f, 1); truck(at(g, -1405, -788), {-1405, Y0, -786.5f}, PI, 2); truck(at(g, -1411, -752), {-1411, Y0, -752}, -0.8f, 3);
    { const vec3 p(-1459, Y0, -716); auto& ch = at(g, p.x, p.z); ch.main.addCylinder(p, 0.09f, 6.2f, 8, rgb(0xe8e4dc), MatParams(MAT_PAINT), 0.05f); ch.boxes.push_back({p + vec3(0, 3, 0), vec3(0.1f, 3.f, 0.1f)}); for (int i = 0; i < 16; i++) { const float a = 2 * PI * i / 16; ch.detail.addBox(p + vec3(std::cos(a) * 4.f, 0.03f, std::sin(a) * 4.f), vec3(0.3f, 0.03f, 0.3f), i & 1 ? rgb(0xe06020) : white, MatParams(), -a); } g.w.air.sock = p + vec3(0, 6.1f, 0); }
    // the fence, a gate with one half standing open and the other shut: six panels that a car knocks flat
    fence(g, {SITE_MN.x, SITE_MN.y}, {SITE_MX.x, SITE_MN.y}); fence(g, {SITE_MN.x, SITE_MN.y}, {SITE_MN.x, SITE_MX.y}); fence(g, {SITE_MN.x, SITE_MX.y}, {SITE_MX.x, SITE_MX.y}); fence(g, {SITE_MX.x, SITE_MN.y}, {SITE_MX.x, GATE_Z - 7.5f}); fence(g, {SITE_MX.x, GATE_Z + 7.5f}, {SITE_MX.x, SITE_MX.y});
    const int panel = signMesh(g, "gatepanel", [&](MeshBuilder& m) { const vec3 zinc = rgb(0xa8aeb0); const MatParams P_(MAT_PAINT); for (float z : {-1.18f, 1.18f}) m.addBox({0, 1.15f, z}, {0.03f, 1.05f, 0.03f}, zinc, P_); for (float y : {0.14f, 1.15f, 2.2f}) m.addBox({0, y, 0}, {0.022f, 0.022f, 1.2f}, zinc, P_); for (int k = 0; k < 9; k++) for (float s : {-1.f, 1.f}) { const float z = -1.1f + k * 0.275f; const vec3 a(0, 0.15f, s * z), b(0, std::min(2.2f, 0.15f + 2.05f * std::min(1.f, (1.15f - z) / 1.2f)), s * std::min(1.15f, z + 1.2f)); m.addTube(a, b, 0.007f, 0.007f, 3, zinc, P_); } });
    const int keep = wordSign(g, "GLADES AIRSTRIP", "AUTHORIZED AIRCRAFT ONLY", rgb(0x1d3a5a), SIGN_WHITE);
    for (int i = 0; i < 3; i++) placeSign(g, {SITE_MX.x, GATE_Z - 6.2f + i * 2.4f}, GROUND, {1, 0}, panel); for (int i = 0; i < 3; i++) placeSign(g, {SITE_MX.x - 1.4f - i * 2.4f, GATE_Z + 7.5f}, GROUND, {0, -1}, panel); placeSign(g, {SITE_MX.x + 4.f, GATE_Z + 12.f}, GROUND, {1, 0}, keep);
    // cars by the terminal
    for (int i = 0; i < 5; i++) { const float x = -1392.f + i * 3.4f; for (float s : {-1.f, 1.f}) mark(g, x + s * 1.7f, -645, 0.06f, 2.6f, white); g.w.parking.push_back({vec3(x, GROUND, -645), 0.f, District::Glades}); }
    for (float x : {-1398.f, -1372.f, -1350.f}) g.chunk({x, -661}).lamps.push_back({vec3(x, GROUND, -661), {0, -1}});
    Landmark lm{LandmarkType::Airstrip, "Glades Airstrip", vec3(-1408, GROUND + 0.05f, -670), rgb(0xc0c0c0)}; lm.areaMn = vec2(TX - TW, -864); lm.areaMx = vec2(SITE_MX.x - 2, -596); g.w.air.mn = SITE_MN; g.w.air.mx = SITE_MX; // jobs happen on the apron side
    for (vec3 p : {vec3(-1406, Y0, -838), vec3(-1406, Y0, -774), vec3(-1364, Y0, -688), vec3(-1420, Y0, -734), vec3(-1412, Y0, -724), vec3(-1412, Y0, -612), vec3(-1390, Y0, -618), vec3(-1390, Y0, -604), vec3(-1404, Y0, -628), vec3(-1398, Y0, -700)}) lm.spots.push_back(p);
    g.w.landmarks.push_back(lm);
    g.footprints.push_back({vec2(RX, (RZ0 + RZ1) * 0.5f), vec2(RW, (RZ1 - RZ0) * 0.5f), rgb(0x505054)}); g.footprints.push_back({vec2(TX, (RZ0 + RZ1) * 0.5f), vec2(3.f, (RZ1 - RZ0) * 0.5f - 8.f), rgb(0x707074)}); // on the map
}
bool reserved(vec2 p, float pad) { return (p.x > SITE_MN.x - pad && p.x < SITE_MX.x + pad && p.y > SITE_MN.y - pad && p.y < SITE_MX.y + pad) || (p.x > SITE_MX.x - 10 && p.x < -1310 && std::fabs(p.y - GATE_Z) < 30.f); }
}
