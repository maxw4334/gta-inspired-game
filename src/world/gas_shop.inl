// The shop of a gas station, all of it walked into: sales floor and counter in front, storeroom and office behind, a back door on
// the alley. Included by worldgen.cpp. The street is +z. It draws its own random numbers.
namespace gas_shop {
constexpr float WIDE = 16.f, DEEP = 9.f, HIGH = 4.4f, CEIL = 3.1f, DOOR = 2.15f, T = 0.25f;

void build(BuildCtx& b, vec2 a, float y0, Landmark& lm) {
    const vec2 z = a + vec2(WIDE, DEEP), ia = a + vec2(T), iz = z - vec2(T);
    MeshBuilder &m = b.c.main, &d = b.c.detail, &f = b.c.front;
    const MatParams im(MAT_DEFAULT, 0, 9), ip(MAT_PAINT, 0, 9), lit(MAT_EMISSIVE, 1), plaster(MAT_DEFAULT, 0, hood::STUCCO);
    const vec3 out = rgb(0xe9e4d6), in = rgb(0xd9d6cb), backs = rgb(0xb9b6a6), red = rgb(0xc8281e), dark = rgb(0x26292d), steel = rgb(0x8f979c);
    Rng r(hash2i((int)(a.x * 3), (int)(a.y * 3), 4711));
    const float zp = ia.y + 3.0f, xo = ia.x + 8.6f, y = y0 + 0.02f, top = y0 + CEIL, roof = y0 + HIGH; // the wall behind the counter; the one between storeroom and office
    auto box = [&](MeshBuilder& mb, vec3 lo, vec3 hi, vec3 col, MatParams mp, bool solid = false) {
        mb.addBox((lo + hi) * 0.5f, (hi - lo) * 0.5f, col, mp); if (solid) addCollisionBox(b.c, (lo + hi) * 0.5f, (hi - lo) * 0.5f);
    };
    // a stretch of outer wall: plaster outside, painted inside, solid right through
    auto outer = [&](vec2 p, vec2 q, float ya, float yb, vec2 inward) {
        const vec2 half = inward * (T * 0.5f), pi = p + glm::max(half, vec2(0)), qi = q + glm::min(half, vec2(0)), po = p + glm::max(-half, vec2(0)), qo = q + glm::min(-half, vec2(0));
        box(m, vec3(po.x, ya, po.y), vec3(qo.x, yb, qo.y), out, plaster); if (ya < top) box(m, vec3(pi.x, ya, pi.y), vec3(qi.x, std::min(yb, top), qi.y), pi.y < zp ? backs : in, im);
        addCollisionBox(b.c, vec3((p.x + q.x) * 0.5f, (ya + yb) * 0.5f, (p.y + q.y) * 0.5f), vec3((q.x - p.x) * 0.5f, (yb - ya) * 0.5f, (q.y - p.y) * 0.5f));
    };
    auto inner = [&](vec3 lo, vec3 hi) { box(m, lo, hi, backs, im, true); };

    auto pack = [&] { static const uint32_t C[] = {0xb23a2e, 0xd98a2b, 0xe0c25a, 0x5f8f4e, 0x3d6f94, 0x7a4a72, 0xe6e0d2, 0xcfc4ae, 0x8c5a3a, 0x2f4a5a, 0xd46a5a, 0xf0efe8}; return rgb(C[r.irange(0, 11)]) * r.range(0.8f, 1.05f); }; // what is printed on packets and boxes

    // ---- floor, ceiling, roof
    m.addQuad({ia.x, y, iz.y}, {iz.x, y, iz.y}, {iz.x, y, zp}, {ia.x, y, zp}, rgb(0xc9c6bb), MatParams(MAT_SIDEWALK, 0, 9)); m.addQuad({ia.x, y, zp}, {iz.x, y, zp}, {iz.x, y, ia.y}, {ia.x, y, ia.y}, rgb(0x8f8c84), MatParams(MAT_SIDEWALK, 0, 9));
    m.addQuad({ia.x, top, ia.y}, {iz.x, top, ia.y}, {iz.x, top, iz.y}, {ia.x, top, iz.y}, rgb(0xe4e2da), im);
    m.addQuad({a.x, roof, z.y}, {z.x, roof, z.y}, {z.x, roof, a.y}, {a.x, roof, a.y}, rgb(0x9a9a98), MatParams(MAT_ROOF));
    addCollisionBox(b.c, vec3((a.x + z.x) * 0.5f, (top + roof) * 0.5f, (a.y + z.y) * 0.5f), vec3(WIDE * 0.5f, (roof - top) * 0.5f, DEEP * 0.5f));
    b.c.farMesh.addBoxSides(vec3((a.x + z.x) * 0.5f, y0 + HIGH * 0.5f, (a.y + z.y) * 0.5f), vec3(WIDE * 0.5f, HIGH * 0.5f, DEEP * 0.5f), out, MatParams(MAT_FACADE, 0, 0, 7), rgb(0x9a9a98), MatParams(MAT_ROOF), 0, 0.75f);
    b.g.footprints.push_back({(a + z) * 0.5f, vec2(WIDE, DEEP) * 0.5f, out});
    for (float x : {ia.x + 2.5f, ia.x + 7.f, ia.x + 11.5f}) for (float s : {-0.62f, 0.62f}) box(m, vec3(x - 1.1f, top - 0.05f, zp + 2.7f + s - 0.10f), vec3(x + 1.1f, top - 0.01f, zp + 2.7f + s + 0.10f), rgb(0xf4f6ea), lit);
    box(m, vec3(ia.x + 3.4f, top - 0.05f, ia.y + 1.4f), vec3(ia.x + 5.4f, top - 0.01f, ia.y + 1.6f), rgb(0xe8dcae), lit); box(m, vec3(xo + 2.6f, top - 0.05f, ia.y + 1.4f), vec3(xo + 4.0f, top - 0.01f, ia.y + 1.6f), rgb(0xffe6b8), lit);

    // ---- outside walls: the front is mostly window
    const float d0 = ia.x + 4.0f, d1 = d0 + 1.9f, b0 = ia.x + 1.6f, b1 = b0 + 1.0f, sill = y0 + 0.75f, head = y0 + 2.55f;
    outer(vec2(a.x, a.y), vec2(b0, ia.y), y0, roof, vec2(0, 1)); outer(vec2(b1, a.y), vec2(z.x, ia.y), y0, roof, vec2(0, 1)); outer(vec2(b0, a.y), vec2(b1, ia.y), y0 + DOOR, roof, vec2(0, 1));
    outer(vec2(a.x, ia.y), vec2(ia.x, iz.y), y0, roof, vec2(1, 0)); outer(vec2(iz.x, ia.y), vec2(z.x, iz.y), y0, roof, vec2(-1, 0));
    const float wins[2][2] = {{a.x + 0.5f, d0 - 0.25f}, {d1 + 0.25f, z.x - 0.5f}};
    outer(vec2(a.x, iz.y), vec2(z.x, z.y), head, roof, vec2(0, -1));
    for (vec2 e : {vec2(a.x, wins[0][0]), vec2(wins[0][1], d0), vec2(d1, wins[1][0]), vec2(wins[1][1], z.x)}) outer(vec2(e.x, iz.y), vec2(e.y, z.y), y0, head, vec2(0, -1));
    for (auto& w : wins) {
        outer(vec2(w[0], iz.y), vec2(w[1], z.y), y0, sill, vec2(0, -1)); addCollisionBox(b.c, vec3((w[0] + w[1]) * 0.5f, (sill + head) * 0.5f, z.y - T * 0.5f), vec3((w[1] - w[0]) * 0.5f, (head - sill) * 0.5f, 0.04f)); // the pane: seen through, not walked through
        const int n = std::max(1, (int)std::lround((w[1] - w[0]) / 1.9f)); for (int i = 0; i <= n; i++) { const float x = lerpf(w[0], w[1], i / (float)n); box(m, vec3(x - 0.03f, sill, z.y - 0.16f), vec3(x + 0.03f, head, z.y - 0.09f), dark, MatParams(MAT_PAINT)); }
        for (float v : {sill, head}) box(m, vec3(w[0], v - 0.03f, z.y - 0.17f), vec3(w[1], v + 0.03f, z.y - 0.06f), dark, MatParams(MAT_PAINT));
        for (int i = 0; i < n; i++) if (r.chance(0.55f)) { const float x = lerpf(w[0], w[1], (i + r.range(0.3f, 0.7f)) / n), v = r.range(sill + 0.35f, sill + 0.6f); box(d, vec3(x - 0.26f, v - 0.2f, z.y - 0.13f), vec3(x + 0.26f, v + 0.34f, z.y - 0.12f), pack(), im); } // offers stuck to the glass
    }
    for (float x : {d0 - 0.03f, d1 + 0.03f}) box(m, vec3(x - 0.06f, y0, iz.y - 0.03f), vec3(x + 0.06f, y0 + 2.545f, z.y + 0.03f), dark, MatParams(MAT_PAINT)); // the front door stands open
    box(m, vec3(d0 - 0.06f, y0 + 0.02f, z.y), vec3(d0 - 0.01f, y0 + 2.3f, z.y + 0.92f), dark, MatParams(MAT_PAINT), true);
    box(f, vec3(a.x - 0.04f, y0 + 3.2f, z.y), vec3(z.x + 0.04f, y0 + 4.15f, z.y + 0.12f), rgb(0xff4020), MatParams(MAT_NEON, 0, 0, 3));
    for (vec2 e : {vec2(a.x - 0.02f, b0), vec2(b1, z.x + 0.02f)}) box(m, vec3(e.x, y0, a.y - 0.02f), vec3(e.y, y0 + 0.35f, a.y + 0.02f), rgb(0x9a3a30), plaster); // a painted plinth, back and sides
    for (float x : {a.x, z.x}) box(m, vec3(x - 0.02f, y0, a.y), vec3(x + 0.02f, y0 + 0.35f, z.y), rgb(0x9a3a30), plaster);
    // out the back: a lamp over the door, a step, crates, a gas meter
    box(m, vec3(b0 - 0.3f, y0, a.y - 0.8f), vec3(b1 + 0.3f, y0 + 0.02f, a.y), rgb(0x8a8880), MatParams()); box(m, vec3(b0 + 0.35f, y0 + 2.45f, a.y - 0.22f), vec3(b1 - 0.35f, y0 + 2.6f, a.y), rgb(0xffd9a0), MatParams(MAT_EMISSIVE, 2));
    for (int i = 0; i < 4; i++) box(d, vec3(b1 + 0.9f + (i % 2) * 0.55f, y0 + (i / 2) * 0.32f, a.y - 0.5f), vec3(b1 + 1.4f + (i % 2) * 0.55f, y0 + 0.30f + (i / 2) * 0.32f, a.y - 0.06f), pack(), im);
    addCollisionBox(b.c, vec3(b1 + 1.43f, y0 + 0.31f, a.y - 0.28f), vec3(0.53f, 0.31f, 0.22f)); box(d, vec3(xo, y0 + 0.5f, a.y - 0.2f), vec3(xo + 0.5f, y0 + 1.1f, a.y), steel, ip);

    // ---- walls inside, each with a gap for a door
    const float s0 = ia.x + 7.0f, s1 = s0 + 1.0f, o0 = ia.y + 1.5f, o1 = o0 + 1.0f, h = 0.06f, lintel = y0 + DOOR;
    inner(vec3(ia.x, y0, zp - h), vec3(s0, top, zp + h)); inner(vec3(s1, y0, zp - h), vec3(iz.x, top, zp + h)); inner(vec3(s0, lintel, zp - h), vec3(s1, top, zp + h));
    inner(vec3(xo - h, y0, ia.y), vec3(xo + h, top, o0)); inner(vec3(xo - h, y0, o1), vec3(xo + h, top, zp - h)); inner(vec3(xo - h, lintel, o0), vec3(xo + h, top, o1));
    for (float x : {s0, s1}) box(m, vec3(x - 0.04f, y, zp - 0.09f), vec3(x + 0.04f, lintel, zp + 0.09f), rgb(0x6f6a5c), im); box(m, vec3(s0, lintel - 0.04f, zp - 0.09f), vec3(s1, lintel + 0.04f, zp + 0.09f), rgb(0x6f6a5c), im);
    for (float q : {o0, o1}) box(m, vec3(xo - 0.09f, y, q - 0.04f), vec3(xo + 0.09f, lintel, q + 0.04f), rgb(0x6f6a5c), im);
    box(d, vec3(s0 + 0.25f, lintel + 0.10f, zp + h), vec3(s1 - 0.25f, lintel + 0.28f, zp + h + 0.02f), red, im); // staff only
    for (int i = 0; i < 6; i++) if (i != 2) box(d, vec3(s0 + 0.05f + i * 0.155f, y0 + 1.55f - (i % 2) * 0.1f, zp - 0.01f), vec3(s0 + 0.17f + i * 0.155f, lintel, zp + 0.01f), rgb(0xb8c2bc), ip); // a short strip curtain
    box(m, vec3(xo - 0.92f, y, o0 - 0.05f), vec3(xo - 0.10f, lintel - 0.03f, o0 - 0.01f), rgb(0x7a5a3c), im, true); // the office door, left open

    // ---- the counter, with everything on it and behind it
    const float c0 = ia.x + 9.4f, cz = zp + 1.55f, cx = ia.x + 11.6f;
    box(m, vec3(c0, y, cz - 0.33f), vec3(iz.x, y + 1.02f, cz + 0.33f), rgb(0xb8342a), ip, true); box(m, vec3(c0 - 0.05f, y + 1.02f, cz - 0.38f), vec3(iz.x, y + 1.07f, cz + 0.38f), rgb(0xd8d4c8), ip);
    box(m, vec3(cx - 0.21f, y + 1.07f, cz - 0.30f), vec3(cx + 0.21f, y + 1.19f, cz + 0.12f), dark, im); box(m, vec3(cx - 0.17f, y + 1.19f, cz - 0.10f), vec3(cx + 0.17f, y + 1.44f, cz - 0.04f), dark, im); box(m, vec3(cx - 0.14f, y + 1.23f, cz - 0.105f), vec3(cx + 0.14f, y + 1.41f, cz - 0.10f), rgb(0x9fd0e0), lit); // the till
    box(d, vec3(cx + 0.45f, y + 1.07f, cz - 0.05f), vec3(cx + 0.55f, y + 1.16f, cz + 0.12f), dark, im);
    for (int i = 0; i < 9; i++) { const float x = cx + 0.95f + (i % 3) * 0.24f; box(d, vec3(x, y + 1.07f + (i / 3) * 0.10f, cz - 0.02f + (i / 3) * 0.05f), vec3(x + 0.20f, y + 1.15f + (i / 3) * 0.10f, cz + 0.12f + (i / 3) * 0.05f), pack(), im); }
    for (int row = 0; row < 4; row++) { const float v = y + 1.15f + row * 0.34f; box(m, vec3(c0 + 0.2f, v, zp + h), vec3(iz.x - 0.2f, v + 0.02f, zp + h + 0.17f), steel, ip); for (float x = c0 + 0.25f; x < iz.x - 0.35f; x += 0.13f) if (r.chance(0.92f)) box(d, vec3(x, v + 0.02f, zp + h + 0.02f), vec3(x + 0.10f, v + 0.02f + r.range(0.13f, 0.26f), zp + h + 0.13f), r.chance(0.5f) ? rgb(0xe8e6e0) : pack(), im); }
    for (int i = 0; i < 4; i++) { // the menu boards over the shelves
        const float x = c0 + 0.5f + i * 1.42f; box(d, vec3(x, top - 0.56f, zp + h), vec3(x + 1.34f, top - 0.12f, zp + h + 0.05f), dark, im); box(d, vec3(x + 0.03f, top - 0.53f, zp + h + 0.05f), vec3(x + 1.31f, top - 0.15f, zp + h + 0.055f), i % 2 ? rgb(0x7c3a22) : rgb(0x8a8468), lit);
        for (int k = 0; k < 4; k++) box(d, vec3(x + 0.52f, top - 0.48f + k * 0.082f, zp + h + 0.056f), vec3(x + r.range(0.95f, 1.24f), top - 0.448f + k * 0.082f, zp + h + 0.058f), i % 2 ? rgb(0xe8d8b0) : rgb(0x3a3428), im); box(d, vec3(x + 0.12f, top - 0.45f, zp + h + 0.056f), vec3(x + 0.40f, top - 0.22f, zp + h + 0.060f), pack(), im); }
    // ---- the sales floor: cold cabinets along the back, shelves, coffee, magazines
    for (int i = 0; i < 4; i++) { const float x = ia.x + 0.15f + i * 1.65f; box(m, vec3(x, y, zp + h), vec3(x + 1.6f, y + 2.15f, zp + 0.72f), dark, ip, true); box(m, vec3(x + 0.07f, y + 0.18f, zp + 0.72f), vec3(x + 1.53f, y + 2.0f, zp + 0.735f), rgb(0xa9cfdf), lit);
        for (int row = 0; row < 5; row++) for (int k = 0; k < 9; k++) { const vec3 at(x + 0.14f + k * 0.157f, y + 0.22f + row * 0.36f, zp + 0.735f); box(d, at, at + vec3(0.10f, 0.24f, 0.05f), pack(), im); } }
    auto gondola = [&](vec2 lo, vec2 hi) {
        box(m, vec3(lo.x, y, lo.y), vec3(hi.x, y + 0.14f, hi.y), rgb(0xc8cac6), ip); const bool wide = hi.x - lo.x > hi.y - lo.y; const vec2 mid = (lo + hi) * 0.5f; addCollisionBox(b.c, vec3(mid.x, y + 0.7f, mid.y), vec3((hi.x - lo.x) * 0.5f, 0.7f, (hi.y - lo.y) * 0.5f));
        if (wide) box(m, vec3(lo.x, y, mid.y - 0.03f), vec3(hi.x, y + 1.42f, mid.y + 0.03f), rgb(0xd8dad6), ip); else box(m, vec3(mid.x - 0.03f, y, lo.y), vec3(mid.x + 0.03f, y + 1.42f, hi.y), rgb(0xd8dad6), ip);
        for (int row = 0; row < 3; row++) { const float v = y + 0.16f + row * 0.42f; if (row) box(m, vec3(lo.x, v - 0.02f, lo.y + (wide ? 0.05f : 0)), vec3(hi.x, v, hi.y - (wide ? 0.05f : 0)), rgb(0xc8cac6), ip);
            for (float u = 0.06f; u < (wide ? hi.x - lo.x : hi.y - lo.y) - 0.2f; u += 0.135f) for (int s = 0; s < 2; s++) if (r.chance(0.93f)) { const float tall = r.range(0.13f, 0.27f); const vec3 col = pack();
                if (wide) box(d, vec3(lo.x + u, v, s ? hi.y - 0.27f : lo.y + 0.07f), vec3(lo.x + u + 0.115f, v + tall, s ? hi.y - 0.07f : lo.y + 0.27f), col, im); else box(d, vec3(s ? hi.x - 0.27f : lo.x + 0.07f, v, lo.y + u), vec3(s ? hi.x - 0.07f : lo.x + 0.27f, v + tall, lo.y + u + 0.115f), col, im); } }
    };
    gondola(vec2(ia.x + 0.9f, zp + 2.35f), vec2(ia.x + 3.3f, zp + 3.15f)); gondola(vec2(ia.x + 6.9f, zp + 2.6f), vec2(ia.x + 7.7f, zp + 4.5f));
    box(m, vec3(iz.x - 2.6f, y, iz.y - 0.62f), vec3(iz.x - 0.1f, y + 0.9f, iz.y - 0.02f), rgb(0x5f4a38), im, true); for (float x : {iz.x - 2.2f, iz.x - 1.5f}) box(m, vec3(x, y + 0.9f, iz.y - 0.5f), vec3(x + 0.42f, y + 1.45f, iz.y - 0.14f), dark, ip); // coffee
    for (int i = 0; i < 5; i++) m.addCylinder(vec3(iz.x - 0.95f + i * 0.13f, y + 0.9f, iz.y - 0.3f), 0.04f, 0.16f, 8, rgb(0xf0ece2), im);
    // ---- the storeroom
    for (int bay = 0; bay < 2; bay++) { const float x = ia.x + 3.3f + bay * 2.1f; for (float e : {0.f, 1.96f}) for (float q : {0.02f, 0.50f}) box(m, vec3(x + e, y, ia.y + q), vec3(x + e + 0.04f, y + 2.1f, ia.y + q + 0.04f), steel, ip);
        for (int row = 0; row < 4; row++) { const float v = y + 0.15f + row * 0.58f; box(m, vec3(x, v, ia.y + 0.02f), vec3(x + 2.f, v + 0.03f, ia.y + 0.54f), steel, ip); for (float u = 0.05f; u < 1.6f; u += 0.46f) if (r.chance(0.85f)) box(m, vec3(x + u, v + 0.03f, ia.y + 0.06f), vec3(x + u + 0.40f, v + 0.03f + r.range(0.2f, 0.42f), ia.y + 0.48f), r.chance(0.7f) ? rgb(0xa8845a) * r.range(0.8f, 1.1f) : pack(), im); }
        addCollisionBox(b.c, vec3(x + 1.f, y + 1.05f, ia.y + 0.28f), vec3(1.f, 1.05f, 0.28f)); }
    for (int i = 0; i < 6; i++) { const float x = ia.x + 0.08f + (i % 2) * 0.52f, q = zp - 0.62f; box(m, vec3(x, y + (i / 2) * 0.36f, q), vec3(x + 0.48f, y + 0.34f + (i / 2) * 0.36f, zp - h), i % 3 == 0 ? rgb(0x2a62a8) : rgb(0xa8845a), im); }
    addCollisionBox(b.c, vec3(ia.x + 0.58f, y + 0.54f, zp - 0.34f), vec3(0.52f, 0.54f, 0.28f));
    for (int i = 0; i < 4; i++) { const float x = ia.x + 3.1f + i * 0.42f; box(m, vec3(x, y, zp - 0.50f), vec3(x + 0.40f, y + 1.85f, zp - h), i % 2 ? rgb(0x4a6a78) : rgb(0x52727f), ip); box(m, vec3(x + 0.31f, y + 0.9f, zp - 0.53f), vec3(x + 0.34f, y + 1.05f, zp - 0.50f), steel, ip); } addCollisionBox(b.c, vec3(ia.x + 3.93f, y + 0.92f, zp - 0.28f), vec3(0.83f, 0.92f, 0.22f)); // lockers
    m.addTube(vec3(ia.x + 6.3f, y, zp - 0.35f), vec3(ia.x + 6.4f, y + 1.5f, zp - 0.10f), 0.015f, 0.015f, 6, rgb(0x9a7a50), im); m.addCylinder(vec3(ia.x + 6.1f, y, zp - 0.4f), 0.16f, 0.30f, 12, rgb(0xd8b020), im);
    // ---- the office: a desk with a cash box and the cameras' screen, a chair, a cabinet, the plinth the safe stands on
    box(m, vec3(iz.x - 0.80f, y + 0.72f, ia.y + 0.75f), vec3(iz.x - 0.02f, y + 0.77f, ia.y + 2.35f), rgb(0x7a5a3c), im); for (float q : {ia.y + 0.77f, ia.y + 1.95f}) box(m, vec3(iz.x - 0.76f, y, q), vec3(iz.x - 0.04f, y + 0.72f, q + 0.38f), rgb(0x6f5034), im);
    addCollisionBox(b.c, vec3(iz.x - 0.41f, y + 0.4f, ia.y + 1.55f), vec3(0.40f, 0.4f, 0.80f));
    box(m, vec3(iz.x - 0.30f, y + 0.77f, ia.y + 1.75f), vec3(iz.x - 0.24f, y + 1.17f, ia.y + 2.27f), dark, im); box(m, vec3(iz.x - 0.305f, y + 0.81f, ia.y + 1.79f), vec3(iz.x - 0.30f, y + 1.13f, ia.y + 2.23f), rgb(0x3f5a5f), lit);
    box(d, vec3(iz.x - 0.62f, y + 0.77f, ia.y + 1.35f), vec3(iz.x - 0.36f, y + 0.79f, ia.y + 1.65f), rgb(0xe8e6da), im); box(m, vec3(iz.x - 1.42f, y + 0.42f, ia.y + 1.3f), vec3(iz.x - 0.98f, y + 0.49f, ia.y + 1.74f), rgb(0x2a3a44), im); box(m, vec3(iz.x - 1.46f, y + 0.55f, ia.y + 1.3f), vec3(iz.x - 1.40f, y + 1.0f, ia.y + 1.74f), rgb(0x2a3a44), im); m.addCylinder(vec3(iz.x - 1.2f, y, ia.y + 1.52f), 0.04f, 0.42f, 8, steel, ip);
    box(m, vec3(xo + 0.12f, y, zp - 0.62f), vec3(xo + 0.62f, y + 1.32f, zp - h), rgb(0x7d8a80), ip, true); for (int i = 0; i < 4; i++) box(d, vec3(xo + 0.30f, y + 0.20f + i * 0.32f, zp - 0.64f), vec3(xo + 0.44f, y + 0.23f + i * 0.32f, zp - 0.62f), steel, ip);
    const vec3 safe(xo + 2.7f, y, ia.y + 0.36f); addCollisionBox(b.c, safe + vec3(0, 0.45f, 0), vec3(0.36f, 0.45f, 0.32f)); // the safe itself is drawn by the game: its door opens
    for (int i = 0; i < 5; i++) { const float x = xo + 0.5f + i * 0.33f; box(d, vec3(x, y + r.range(1.4f, 1.6f), ia.y), vec3(x + 0.24f, y + r.range(1.75f, 1.95f), ia.y + 0.01f), r.chance(0.6f) ? rgb(0xe8e6da) : pick(r, PAL_PASTEL), im); }

    lm.enterable = true; lm.inMn = ia; lm.inMx = iz; lm.floorY = y; lm.ceilY = top;
    lm.counter = vec3(cx, y, cz + 1.15f); lm.clerk = vec3(cx, y, zp + 0.72f);
    lm.shop.resize(Landmark::SHOP_SPOTS);
    auto at = [&](Landmark::ShopSpot s, float x, float q) { lm.shop[s] = vec3(x, y, q); };
    at(Landmark::BackDoor, (b0 + b1) * 0.5f, a.y + T * 0.5f); at(Landmark::Alley, (b0 + b1) * 0.5f, a.y - 0.75f); at(Landmark::Store, ia.x + 2.2f, ia.y + 1.6f); at(Landmark::StaffIn, (s0 + s1) * 0.5f, zp - 0.75f);
    at(Landmark::StaffOut, (s0 + s1) * 0.5f, zp + 0.85f); at(Landmark::OfficeOut, xo - 0.7f, (o0 + o1) * 0.5f); at(Landmark::Office, xo + 0.9f, (o0 + o1) * 0.5f); at(Landmark::Safe, safe.x, safe.z); at(Landmark::AtSafe, safe.x, safe.z + 0.85f);
    at(Landmark::CashBox, iz.x - 0.50f, ia.y + 1.10f); at(Landmark::Till, cx, cz - 0.10f); at(Landmark::Snacks, ia.x + 4.2f, ia.y + 0.45f); at(Landmark::FrontIn, (d0 + d1) * 0.5f, iz.y - 0.7f); at(Landmark::FrontOut, (d0 + d1) * 0.5f + 0.2f, z.y + 2.2f);
    at(Landmark::Browse1, ia.x + 2.0f, zp + 1.45f); at(Landmark::Browse2, ia.x + 5.6f, zp + 2.0f); at(Landmark::Aisle, c0 - 0.5f, zp + 2.35f); at(Landmark::Browse3, iz.x - 1.7f, iz.y - 1.15f);
    at(Landmark::Keypad, b1 + 0.32f, ia.y); lm.shop[Landmark::Keypad].y = y + 1.38f; at(Landmark::Recorder, xo + 0.37f, zp - 0.35f); lm.shop[Landmark::Recorder].y = y + 1.37f;
    at(Landmark::Case0, cx + 2.15f, cz); at(Landmark::Case1, cx + 3.1f, cz);
}
}
