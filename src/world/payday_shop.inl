// A payday lender: a lobby with a cash machine and a row of chairs, two windows of armoured glass, a staff door into the office and
// the bay behind the glass, and a steel door to the stockroom with the safe. Included by worldgen.cpp. The street is +z; places in it
// are given as u from the left (-x) wall and v from the back.
namespace payday_shop {
constexpr float WIDE = 13.f, DEEP = 14.f, HIGH = 4.6f, CEIL = 3.0f, DOOR = 2.12f, T = 0.25f, H = 0.07f;
constexpr float COUNTER = 8.6f, BACK = 4.6f, BAY = 7.6f; // v of the teller wall and of the wall to the stockroom; u of the one between bay and office

void build(BuildCtx& b, vec2 a, float y0, Landmark& lm) {
    MeshBuilder &m = b.c.main, &d = b.c.detail; const vec2 z = a + vec2(WIDE, DEEP), ia = a + vec2(T), iz = z - vec2(T);
    const MatParams im(MAT_DEFAULT, 0, 9), ip(MAT_PAINT, 0, 9), lit(MAT_EMISSIVE, 1), plaster(MAT_DEFAULT, 0, hood::STUCCO), paint(MAT_PAINT);
    const vec3 out = rgb(0xe2c14a), in = rgb(0xdcd8c8), back = rgb(0xa9a698), green = rgb(0x1f6b45), dark = rgb(0x24272b), steel = rgb(0x8d959b), wood = rgb(0x6a4a30);
    Rng r(hash2i((int)(a.x * 3), (int)(a.y * 3), 9127)); const float y = y0 + 0.02f, top = y0 + CEIL, roof = y0 + HIGH, lintel = y0 + DOOR;
    auto X = [&](float u) { return a.x + u; }; auto Z = [&](float v) { return a.y + v; };
    auto box = [&](MeshBuilder& mb, vec3 lo, vec3 hi, vec3 col, MatParams mp, bool solid_ = false) { mb.addBox((lo + hi) * 0.5f, (hi - lo) * 0.5f, col, mp); if (solid_) addCollisionBox(b.c, (lo + hi) * 0.5f, (hi - lo) * 0.5f); };
    auto put = [&](MeshBuilder& mb, float u0, float u1, float h0, float h1, float v0, float v1, vec3 col, MatParams mp, bool solid_ = false) { box(mb, vec3(X(u0), y + h0, Z(v0)), vec3(X(u1), y + h1, Z(v1)), col, mp, solid_); };
    // outer wall: plaster outside, paint inside
    auto outer = [&](vec2 p, vec2 q, float ya, float yb, vec2 inward) {
        const vec2 half = inward * (T * 0.5f), pi = p + glm::max(half, vec2(0)), qi = q + glm::min(half, vec2(0)), po = p + glm::max(-half, vec2(0)), qo = q + glm::min(-half, vec2(0));
        box(m, vec3(po.x, ya, po.y), vec3(qo.x, yb, qo.y), out, plaster); if (ya < top) box(m, vec3(pi.x, ya, pi.y), vec3(qi.x, std::min(yb, top), qi.y), pi.y < Z(COUNTER) ? back : in, im);
        addCollisionBox(b.c, vec3((p.x + q.x) * 0.5f, (ya + yb) * 0.5f, (p.y + q.y) * 0.5f), vec3((q.x - p.x) * 0.5f, (yb - ya) * 0.5f, (q.y - p.y) * 0.5f)); };

    // ---- floor, ceiling, roof
    m.addQuad({ia.x, y, iz.y}, {iz.x, y, iz.y}, {iz.x, y, Z(COUNTER)}, {ia.x, y, Z(COUNTER)}, rgb(0x6d7f78), MatParams(MAT_SIDEWALK, 0, 9)); m.addQuad({ia.x, y, Z(COUNTER)}, {iz.x, y, Z(COUNTER)}, {iz.x, y, ia.y}, {ia.x, y, ia.y}, rgb(0x8f8c84), MatParams(MAT_SIDEWALK, 0, 9));
    m.addQuad({ia.x, top, ia.y}, {iz.x, top, ia.y}, {iz.x, top, iz.y}, {ia.x, top, iz.y}, rgb(0xe4e2da), im);
    m.addQuad({a.x, roof, z.y}, {z.x, roof, z.y}, {z.x, roof, a.y}, {a.x, roof, a.y}, rgb(0x8a8a88), MatParams(MAT_ROOF));
    addCollisionBox(b.c, vec3((a.x + z.x) * 0.5f, (top + roof) * 0.5f, (a.y + z.y) * 0.5f), vec3(WIDE * 0.5f, (roof - top) * 0.5f, DEEP * 0.5f));
    b.c.farMesh.addBoxSides(vec3((a.x + z.x) * 0.5f, y0 + HIGH * 0.5f, (a.y + z.y) * 0.5f), vec3(WIDE * 0.5f, HIGH * 0.5f, DEEP * 0.5f), out, MatParams(MAT_FACADE, 0, 0, 7), rgb(0x8a8a88), MatParams(MAT_ROOF), 0, 0.75f);
    b.g.footprints.push_back({(a + z) * 0.5f, vec2(WIDE, DEEP) * 0.5f, out});
    for (float u : {3.f, 6.5f, 10.f}) put(m, u - 0.9f, u + 0.9f, CEIL - 0.07f, CEIL - 0.03f, 11.0f, 11.3f, rgb(0xf2f6ee), lit);
    put(m, 2.6f, 4.8f, CEIL - 0.07f, CEIL - 0.03f, 6.4f, 6.6f, rgb(0xf0f0e2), lit); put(m, 9.4f, 11.f, CEIL - 0.07f, CEIL - 0.03f, 6.5f, 6.7f, rgb(0xf0f0e2), lit); for (float u : {3.f, 9.f}) put(m, u - 0.8f, u + 0.8f, CEIL - 0.07f, CEIL - 0.03f, 2.3f, 2.45f, rgb(0xe8dcae), lit);

    // ---- outside: windows papered with offers, the door between them; a push-bar door at the back
    const float d0 = 5.6f, d1 = 7.4f, e0 = 11.35f, e1 = 12.35f, sill = 0.75f, head = 2.5f;
    outer(vec2(a.x, a.y), vec2(X(e0), ia.y), y0, roof, vec2(0, 1)); outer(vec2(X(e1), a.y), vec2(z.x, ia.y), y0, roof, vec2(0, 1)); outer(vec2(X(e0), a.y), vec2(X(e1), ia.y), lintel, roof, vec2(0, 1));
    outer(vec2(a.x, ia.y), vec2(ia.x, iz.y), y0, roof, vec2(1, 0)); outer(vec2(iz.x, ia.y), vec2(z.x, iz.y), y0, roof, vec2(-1, 0)); outer(vec2(a.x, iz.y), vec2(z.x, z.y), y0 + head, roof, vec2(0, -1));
    const float W[2][2] = {{0.7f, 5.1f}, {7.9f, 12.3f}}; for (vec2 e : {vec2(0, W[0][0]), vec2(W[0][1], d0), vec2(d1, W[1][0]), vec2(W[1][1], WIDE)}) outer(vec2(X(e.x), iz.y), vec2(X(e.y), z.y), y0, y0 + head, vec2(0, -1));
    const Wall front{vec3(a.x, y0, z.y), vec3(1, 0, 0), vec3(0, 0, 1), WIDE};
    for (auto& w : W) {
        outer(vec2(X(w[0]), iz.y), vec2(X(w[1]), z.y), y0, y0 + sill, vec2(0, -1)); addCollisionBox(b.c, vec3(X((w[0] + w[1]) * 0.5f), y0 + (sill + head) * 0.5f, z.y - T * 0.5f), vec3((w[1] - w[0]) * 0.5f, (head - sill) * 0.5f, 0.04f));
        for (int i = 0; i <= 3; i++) { const float u = lerpf(w[0], w[1], i / 3.f); put(m, u - 0.03f, u + 0.03f, sill, head, DEEP - 0.16f, DEEP - 0.09f, dark, paint); } for (float h : {sill, head}) put(m, w[0], w[1], h - 0.03f, h + 0.03f, DEEP - 0.17f, DEEP - 0.06f, dark, paint);
        for (int i = 0; i < 9; i++) { const float u = w[0] + 0.02f + i * 0.487f; put(m, u, u + 0.02f, sill, head, DEEP - 0.10f, DEEP - 0.08f, rgb(0xd8dade), paint); } // bars
    }
    auto poster = [&](float u, float h, const char* big, const char* small_, vec3 col) { put(d, u - 0.55f, u + 0.55f, h - 0.36f, h + 0.36f, DEEP - 0.135f, DEEP - 0.115f, col, im); letters(d, front, big, u, y - y0 + h, -0.105f, 0.22f, rgb(0xfff4d0), paint); letters(d, front, small_, u, y - y0 + h - 0.22f, -0.105f, 0.10f, rgb(0xfff4d0), paint); };
    poster(1.5f, 1.9f, "$500", "TODAY", rgb(0xb8302a)); poster(4.2f, 1.6f, "NO CHECK", "NO PROBLEM", green); poster(8.8f, 1.75f, "CASH", "TILL FRIDAY", green); poster(11.4f, 1.95f, "$1 FEE", "ASK INSIDE", rgb(0xb8302a));
    for (float u : {d0 - 0.03f, d1 + 0.03f}) put(m, u - 0.06f, u + 0.06f, 0, 2.5f, DEEP - T - 0.03f, DEEP + 0.03f, dark, paint); put(m, d0 - 0.06f, d0 - 0.01f, 0.f, 2.3f, DEEP, DEEP + 0.92f, dark, paint, true); // stands open
    box(b.c.front, vec3(a.x - 0.05f, y0 + 3.05f, z.y), vec3(z.x + 0.05f, y0 + 4.2f, z.y + 0.14f), green, paint); letters(b.c.front, front, "TILL FRIDAY LOANS", WIDE * 0.5f, 3.42f, 0.16f, 0.62f, rgb(0xffe27a), MatParams(MAT_NEON, 0, 0, 7)); cashSign(b, front, (d0 + d1) * 0.5f, 2.78f, 0.05f);
    for (float x : {a.x, z.x}) box(m, vec3(x - 0.02f, y0, a.y), vec3(x + 0.02f, y0 + 0.5f, z.y), green, plaster); box(m, vec3(a.x - 0.02f, y0, z.y - 0.02f), vec3(X(d0), y0 + 0.5f, z.y + 0.02f), green, plaster); box(m, vec3(X(d1), y0, z.y - 0.02f), vec3(z.x + 0.02f, y0 + 0.5f, z.y + 0.02f), green, plaster);
    put(m, e0 + 0.3f, e1 - 0.3f, 2.4f, 2.55f, -0.2f, 0.f, rgb(0xffd9a0), MatParams(MAT_EMISSIVE, 2)); put(m, e0 - 0.3f, e1 + 0.3f, -0.01f, 0.01f, -0.9f, 0.f, rgb(0x8a8880), MatParams());

    // ---- walls inside. The teller wall is glass from the counter up to head height; the game draws the panes
    auto wall = [&](float u0, float u1, float h0, float h1, float v0, float v1) { put(m, u0, u1, h0, h1, v0, v1, back, im, true); };
    const float s0 = 9.4f, s1 = 10.4f, q0 = 10.2f, q1 = 11.2f, g0 = 5.3f, g1 = 6.3f;
    wall(T, 8.4f, 0, 1.0f, COUNTER - H, COUNTER + H); wall(T, 8.4f, 2.25f, CEIL, COUNTER - H, COUNTER + H); wall(8.4f, s0, 0, CEIL, COUNTER - H, COUNTER + H); wall(s1, WIDE - T, 0, CEIL, COUNTER - H, COUNTER + H); wall(s0, s1, DOOR, CEIL, COUNTER - H, COUNTER + H);
    addCollisionBox(b.c, vec3(X((T + 8.4f) * 0.5f), y + 1.62f, Z(COUNTER)), vec3((8.4f - T) * 0.5f, 0.63f, 0.05f)); // the armoured glass
    wall(BAY - H, BAY + H, 0, CEIL, BACK + H, g0); wall(BAY - H, BAY + H, 0, CEIL, g1, COUNTER - H); wall(BAY - H, BAY + H, DOOR, CEIL, g0, g1);
    wall(T, q0, 0, CEIL, BACK - 0.10f, BACK + 0.10f); wall(q1, WIDE - T, 0, CEIL, BACK - 0.10f, BACK + 0.10f); wall(q0, q1, DOOR, CEIL, BACK - 0.10f, BACK + 0.10f);
    put(m, T, 8.4f, 0, 0.95f, COUNTER + H, COUNTER + H + 0.02f, green, im); for (float u : {T + 0.02f, 2.95f, 5.7f, 8.4f}) put(m, u - 0.04f, u + 0.04f, 1.0f, 2.27f, COUNTER - 0.09f, COUNTER + 0.09f, steel, ip); // frame of the glass
    put(m, T, 8.4f, 1.0f, 1.05f, COUNTER - 0.42f, COUNTER + 0.34f, rgb(0xb9b4a4), im); addCollisionBox(b.c, vec3(X(4.3f), y + 0.55f, Z(COUNTER - 0.03f)), vec3(4.07f, 0.5f, 0.36f));
    const Wall inside{vec3(ia.x, y, Z(COUNTER + H)), vec3(1, 0, 0), vec3(0, 0, 1), WIDE - 2 * T};
    for (float u : {s0, s1}) put(m, u - 0.05f, u + 0.05f, 0, DOOR, COUNTER - 0.11f, COUNTER + 0.11f, wood, im); letters(d, inside, "STAFF ONLY", (s0 + s1) * 0.5f - T, DOOR + 0.12f, 0.02f, 0.15f, rgb(0xb8302a), paint);
    for (float u : {q0, q1}) put(m, u - 0.06f, u + 0.06f, 0, DOOR, BACK - 0.16f, BACK + 0.16f, steel, ip); put(m, q0, q1, DOOR - 0.02f, DOOR + 0.08f, BACK - 0.16f, BACK + 0.16f, steel, ip);

    // ---- lobby: cash machine, chairs, a rate board, a rack of leaflets, a rope to queue behind
    put(m, T, 0.95f, 0, 1.75f, 11.8f, 12.6f, rgb(0x2f5da0), ip, true); put(m, 0.95f, 0.97f, 1.05f, 1.42f, 11.98f, 12.42f, rgb(0x8fd6e8), lit); put(m, 0.93f, 1.05f, 0.92f, 0.98f, 12.0f, 12.4f, dark, ip); put(m, 0.95f, 0.975f, 1.5f, 1.68f, 11.9f, 12.5f, rgb(0xf2f4f6), im);
    const Wall side{vec3(X(0.976f), y, Z(12.6f)), vec3(0, 0, -1), vec3(1, 0, 0), 0.8f}; letters(d, side, "ATM", 0.4f, 1.53f, 0.f, 0.13f, rgb(0x2f5da0), paint);
    for (int i = 0; i < 4; i++) { const float v = 9.6f + i * 0.72f; put(m, 12.0f, 12.5f, 0.40f, 0.46f, v, v + 0.52f, green, ip); put(m, 12.5f, 12.56f, 0.5f, 0.95f, v, v + 0.52f, green, ip); put(m, 12.05f, 12.09f, 0, 0.40f, v + 0.04f, v + 0.48f, steel, ip); put(m, 12.45f, 12.49f, 0, 0.40f, v + 0.04f, v + 0.48f, steel, ip); } addCollisionBox(b.c, vec3(X(12.3f), y + 0.4f, Z(10.95f)), vec3(0.32f, 0.4f, 1.4f));
    put(m, 1.0f, 3.4f, 2.32f, 2.85f, COUNTER + H, COUNTER + H + 0.04f, dark, im); put(m, 5.0f, 7.4f, 2.32f, 2.85f, COUNTER + H, COUNTER + H + 0.04f, dark, im);
    letters(d, inside, "LOANS FROM $50", 2.2f - T, 2.60f, 0.05f, 0.15f, rgb(0xffe27a), MatParams(MAT_NEON, 0, 0, 7)); letters(d, inside, "TITLE  CHECK  GOLD", 2.2f - T, 2.40f, 0.05f, 0.10f, rgb(0xd8f0e0), paint); letters(d, inside, "HAVE ID READY", 6.2f - T, 2.60f, 0.05f, 0.15f, rgb(0xffe27a), MatParams(MAT_NEON, 0, 0, 7)); letters(d, inside, "CAMERAS IN USE", 6.2f - T, 2.40f, 0.05f, 0.10f, rgb(0xd8f0e0), paint);
    for (int i = 0; i < 5; i++) { const float v = 9.7f + i * 0.62f, h = r.range(1.45f, 1.65f); put(d, 12.735f, 12.745f, h, h + 0.55f, v, v + 0.42f, i % 2 ? rgb(0xb8302a) : i % 4 ? rgb(0x2f5da0) : green, im); put(d, 12.728f, 12.735f, h + 0.30f, h + 0.42f, v + 0.06f, v + 0.36f, rgb(0xfff4d0), im); }
    for (int i = 0; i < 3; i++) { const float u = 2.4f + i * 2.0f; m.addCylinder(vec3(X(u), y, Z(10.6f)), 0.14f, 0.03f, 14, steel, ip); m.addCylinder(vec3(X(u), y, Z(10.6f)), 0.025f, 0.95f, 8, steel, ip); if (i < 2) for (int k = 0; k < 6; k++) { auto P = [&](int j) { const float t = j / 6.f; return vec3(X(u + 2.0f * t), y + 0.90f - 0.45f * t * (1 - t), Z(10.6f)); }; m.addTube(P(k), P(k + 1), 0.016f, 0.016f, 6, rgb(0x7a1f2a), im); } }
    m.addCylinder(vec3(X(7.9f), y, Z(13.1f)), 0.16f, 0.42f, 14, rgb(0xb0603a), im); for (int i = 0; i < 9; i++) { const float q = i * 0.7f; m.addTube(vec3(X(7.9f), y + 0.4f, Z(13.1f)), vec3(X(7.9f) + std::cos(q) * 0.28f, y + 0.95f + 0.05f * (i % 3), Z(13.1f) + std::sin(q) * 0.28f), 0.012f, 0.03f, 5, rgb(0x3f7a3a), im); }

    // ---- behind the glass: two places to sit, screens, drawers, filing cabinets
    for (float u : {1.7f, 4.6f}) { put(m, u + 0.45f, u + 0.51f, 1.06f, 1.42f, COUNTER - 0.42f, COUNTER - 0.05f, dark, ip); put(m, u + 0.44f, u + 0.45f, 1.10f, 1.39f, COUNTER - 0.38f, COUNTER - 0.09f, rgb(0x9fd0e0), lit); put(m, u - 0.25f, u + 0.22f, 1.05f, 1.075f, COUNTER - 0.36f, COUNTER - 0.18f, rgb(0x34383c), im); put(m, u - 0.28f, u + 0.28f, 1.0f, 1.03f, COUNTER - 0.10f, COUNTER + 0.18f, steel, ip); // the tray under the glass
        m.addCylinder(vec3(X(u - 0.75f), y, Z(6.9f)), 0.22f, 0.04f, 14, dark, ip); m.addCylinder(vec3(X(u - 0.75f), y, Z(6.9f)), 0.03f, 0.55f, 8, dark, ip); put(m, u - 0.97f, u - 0.53f, 0.52f, 0.60f, 6.7f, 7.12f, rgb(0x2a3a44), im); put(m, u - 0.97f, u - 0.53f, 0.62f, 1.10f, 6.66f, 6.72f, rgb(0x2a3a44), im); }
    for (int i = 0; i < 6; i++) { const float u = 0.5f + i * 0.56f; put(m, u, u + 0.53f, 0, 1.32f, BACK + 0.10f, BACK + 0.62f, i % 2 ? rgb(0x6d7a72) : rgb(0x7d8a80), ip); for (int k = 0; k < 4; k++) put(d, u + 0.18f, u + 0.35f, 0.24f + k * 0.32f, 0.27f + k * 0.32f, BACK + 0.62f, BACK + 0.64f, steel, ip); } addCollisionBox(b.c, vec3(X(2.17f), y + 0.66f, Z(BACK + 0.36f)), vec3(1.69f, 0.66f, 0.27f));
    // ---- the office: desk, a plant that has given up, a board with rotas on it, the alarm panel
    put(m, 11.75f, 12.7f, 0.72f, 0.77f, 5.4f, 7.0f, wood, im); for (float v : {5.42f, 6.6f}) put(m, 11.8f, 12.68f, 0, 0.72f, v, v + 0.38f, wood * 0.85f, im); addCollisionBox(b.c, vec3(X(12.22f), y + 0.4f, Z(6.2f)), vec3(0.48f, 0.4f, 0.80f)); put(m, 12.2f, 12.26f, 0.77f, 1.15f, 5.9f, 6.45f, dark, ip); put(m, 12.19f, 12.2f, 0.81f, 1.11f, 5.94f, 6.41f, rgb(0x6f8f9f), lit);
    put(d, 7.68f, 7.70f, 1.2f, 2.0f, 6.8f, 8.0f, rgb(0xb89a70), im); for (int i = 0; i < 7; i++) { const float v = 6.88f + (i % 4) * 0.27f, h = 1.28f + (i / 4) * 0.34f; put(d, 7.70f, 7.71f, h, h + 0.26f, v, v + 0.20f, r.chance(0.6f) ? rgb(0xeeece2) : pick(r, PAL_PASTEL), im); }
    // ---- the stockroom: what people left as security, on shelves; boxes; the plinth of the safe
    for (int bay = 0; bay < 3; bay++) { const float u = 4.4f + bay * 2.05f; for (float e : {0.f, 1.92f}) for (float v : {0.28f, 0.80f}) put(m, u + e, u + e + 0.04f, 0, 2.1f, v, v + 0.04f, steel, ip);
        for (int row = 0; row < 4; row++) { const float h = 0.15f + row * 0.56f; put(m, u, u + 1.96f, h, h + 0.03f, 0.28f, 0.84f, steel, ip); for (float w = 0.05f; w < 1.5f; w += 0.44f) if (r.chance(0.85f)) { const float hh = r.range(0.16f, 0.40f); put(m, u + w, u + w + r.range(0.26f, 0.40f), h + 0.03f, h + 0.03f + hh, 0.32f, 0.76f, r.chance(0.5f) ? rgb(0xa8845a) : r.chance(0.5f) ? dark : pick(r, PAL_PASTEL) * 0.8f, im); } }
        addCollisionBox(b.c, vec3(X(u + 0.98f), y + 1.05f, Z(0.56f)), vec3(0.98f, 1.05f, 0.28f)); }
    for (int i = 0; i < 5; i++) put(m, 0.35f + (i % 2) * 0.56f, 0.87f + (i % 2) * 0.56f, (i / 2) * 0.40f, 0.38f + (i / 2) * 0.40f, 3.75f, 4.35f, i % 3 ? rgb(0xa8845a) : rgb(0x9a764c), im); addCollisionBox(b.c, vec3(X(0.90f), y + 0.55f, Z(4.05f)), vec3(0.56f, 0.55f, 0.32f));
    put(m, 5.2f, 7.4f, 0.86f, 0.90f, 3.2f, 4.0f, wood, im); for (float u : {5.25f, 7.3f}) for (float v : {3.24f, 3.92f}) put(m, u, u + 0.05f, 0, 0.86f, v, v + 0.05f, dark, ip); addCollisionBox(b.c, vec3(X(6.3f), y + 0.45f, Z(3.6f)), vec3(1.1f, 0.45f, 0.4f)); // a table to sort things on
    const vec3 safe(X(2.0f), y, Z(0.62f)); addCollisionBox(b.c, safe + vec3(0, 0.62f, 0), vec3(0.46f, 0.62f, 0.36f));

    lm.enterable = true; lm.inMn = ia; lm.inMx = iz; lm.floorY = y; lm.ceilY = top; lm.counter = vec3(X(1.7f), y, Z(9.5f)); lm.clerk = vec3(X(1.7f), y, Z(7.75f)); lm.pay.resize(Landmark::PAY_SPOTS);
    auto at = [&](Landmark::PaySpot s, float u, float v, float h = 0) { lm.pay[s] = vec3(X(u), y + h, Z(v)); };
    at(Landmark::PFrontOut, 6.6f, 16.f); at(Landmark::PFrontIn, 6.5f, 13.1f); at(Landmark::PWindow0, 1.7f, 9.35f); at(Landmark::PWindow1, 4.6f, 9.35f); at(Landmark::PTeller0, 1.7f, 7.70f); at(Landmark::PTeller1, 4.6f, 7.70f); at(Landmark::PGuard, 11.35f, 9.25f);
    at(Landmark::PStaffDoor, (s0 + s1) * 0.5f, COUNTER); at(Landmark::PStaffOut, (s0 + s1) * 0.5f, 9.4f); at(Landmark::PStaffIn, (s0 + s1) * 0.5f, 7.7f); at(Landmark::POffice, 9.3f, 5.8f); at(Landmark::PBay, 6.6f, 5.8f); at(Landmark::PDrawer0, 2.5f, COUNTER - 0.35f, 0.80f); at(Landmark::PDrawer1, 5.4f, COUNTER - 0.35f, 0.80f);
    at(Landmark::PPanel, 12.74f, 7.75f, 1.38f); at(Landmark::PSteel, (q0 + q1) * 0.5f, BACK); at(Landmark::PSteelOut, (q0 + q1) * 0.5f, 5.55f); at(Landmark::PStockIn, (q0 + q1) * 0.5f, 3.5f); at(Landmark::PSafe, 2.0f, 0.62f); at(Landmark::PAtSafe, 2.0f, 1.55f); at(Landmark::PLoot0, 5.8f, 3.6f, 0.90f); at(Landmark::PLoot1, 6.8f, 3.6f, 0.90f);
    at(Landmark::PKeeper, 3.6f, 2.6f); at(Landmark::PBackDoor, (e0 + e1) * 0.5f, T * 0.5f); at(Landmark::PBackIn, (e0 + e1) * 0.5f, 1.2f); at(Landmark::PAlley, (e0 + e1) * 0.5f, -1.4f); at(Landmark::PGlass, (T + 8.4f) * 0.5f, COUNTER, 1.64f);
}
}

void placePayday(BuildCtx& b, vec2 a, vec2 z, Landmark& lm) {
    const float y0 = b.y + 0.15f, cx = (a.x + z.x) * 0.5f; const vec2 at(cx - payday_shop::WIDE * 0.5f, z.y - 7.5f - payday_shop::DEEP);
    b.c.main.addQuad(vec3(a.x, y0 + 0.01f, z.y), vec3(z.x, y0 + 0.01f, z.y), vec3(z.x, y0 + 0.01f, a.y), vec3(a.x, y0 + 0.01f, a.y), rgb(0x48484a), MatParams(MAT_ROAD, 0, 3, 0));
    payday_shop::build(b, at, y0, lm);
    for (int i = 0; i < 6; i++) { const float x = cx - 9.f + i * 3.2f + (i > 2 ? 2.2f : 0.f); if (i != 2) b.c.detail.addBox(vec3(x - 1.5f, y0 + 0.018f, z.y - 4.1f), vec3(0.05f, 0.004f, 2.2f), rgb(0xe8e6dc), MatParams()); if (i == 0 || i == 5) b.g.w.parking.push_back({vec3(x + (i ? -3.1f : 0.1f), y0, z.y - 4.0f), 0.f, b.d}); }
    solid(b, vec3(z.x - 2.2f, y0 + 0.6f, at.y - 1.6f), vec3(1.1f, 0.6f, 0.7f), rgb(0x2f5a3a), MatParams(MAT_PAINT)); b.c.main.addBox(vec3(z.x - 2.2f, y0 + 1.24f, at.y - 1.6f), vec3(1.14f, 0.04f, 0.74f), rgb(0x24282a), MatParams(MAT_PAINT)); // bins
    { const float px = z.x - 1.6f, pz = z.y - 1.2f; b.c.main.addCylinder(vec3(px, y0, pz), 0.12f, 6.2f, 10, rgb(0x6a6e72), MatParams(MAT_PAINT)); addCollisionBox(b.c, vec3(px, y0 + 3.f, pz), vec3(0.12f, 3.f, 0.12f)); for (float s : {-1.f, 1.f}) { const Wall w{vec3(px - s * 1.5f, y0, pz + s * 0.17f), vec3(s, 0, 0), vec3(0, 0, s), 3.f}; letters(b.c.main, w, "PAYDAY", 1.5f, 5.55f, 0.01f, 0.52f, rgb(0xffe27a), MatParams(MAT_NEON, 0, 0, 7)); letters(b.c.main, w, "LOANS", 1.5f, 4.85f, 0.01f, 0.52f, rgb(0x30e070), MatParams(MAT_NEON, 0, 0, 7)); }
      b.c.main.addBox(vec3(px, y0 + 5.45f, pz), vec3(1.6f, 0.85f, 0.16f), rgb(0x1b3a2a), MatParams(MAT_PAINT)); }
    lm.spots = {vec3(cx, y0, z.y - 3.f), vec3(a.x + 3.f, y0, at.y + 4.f), vec3(z.x - 3.f, y0, at.y + 4.f)};
    lm.pos = vec3(cx, y0, z.y - 1.f);
}
