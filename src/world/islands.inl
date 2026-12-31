// The outer islands and what joins them to the city: the tunnel under the bay, two suspension bridges, the hill road,
// the lookout and the lighthouse. Included by worldgen.cpp inside its anonymous namespace.

constexpr float HILL_R = 235.f, HILL_H = 52.f;
float hillAt(float r) { return HILL_H * smoothstepf(0.f, 1.f, saturate(1.f - r / HILL_R)); }

// A box lying along a sloping run from p0 to p1 (deck height), offset sideways and up.
struct Run {
    vec2 p0, p1; float y0, y1;
    float len() const { return glm::length(p1 - p0); }
    quat rot() const {
        vec2 d = glm::normalize(p1 - p0);
        return glm::angleAxis(std::atan2(d.x, d.y), vec3(0, 1, 0)) * glm::angleAxis(-std::atan2(y1 - y0, len()), vec3(1, 0, 0));
    }
    vec3 at(float t, float side, float up) const {
        vec2 d = glm::normalize(p1 - p0), s(-d.y, d.x), p = glm::mix(p0, p1, t) + s * side;
        return vec3(p.x, lerpf(y0, y1, t) + up, p.y);
    }
};
void runBox(ChunkData& c, const Run& r, float side, float up, vec3 half, vec3 col, MatParams m, bool solidBox, bool far = false) {
    quat q = r.rot(); vec3 at = r.at(0.5f, side, up);
    half.z = r.len() * 0.5f + 0.06f;
    c.main.addOrientedBox(at, half, glm::mat3_cast(q), col, m);
    if (far) c.farMesh.addOrientedBox(at, half, glm::mat3_cast(q), col, m);
    if (solidBox) c.boxes.push_back({at, half, q});
}

// ------------------------------------------------------------------ tunnel
constexpr float TUNNEL_W = 14.f, TUNNEL_DEEP = -12.5f, TUNNEL_SLOPE = 0.075f, TUNNEL_LEAD = 14.f;
float tunnelY(const WorldData::Tunnel& t, float s) {
    return std::max({t.ya - std::max(0.f, s - TUNNEL_LEAD) * TUNNEL_SLOPE, t.yb - std::max(0.f, t.len - TUNNEL_LEAD - s) * TUNNEL_SLOPE, TUNNEL_DEEP});
}

void layTunnel(Gen& g, int na, int nb) {
    WorldData::Tunnel& t = g.w.tunnel;
    t.a = g.w.nodes[na].pos; t.b = g.w.nodes[nb].pos; t.ya = g.w.nodes[na].y; t.yb = g.w.nodes[nb].y;
    t.len = glm::length(t.b - t.a); t.half = TUNNEL_W * 0.5f + 0.6f;
    t.cut = TUNNEL_LEAD + (std::max(t.ya, t.yb) + 5.6f) / TUNNEL_SLOPE; // the roof starts once it can sit at the waterline
    std::vector<float> stops{TUNNEL_LEAD, t.cut, t.len - t.cut, t.len - TUNNEL_LEAD};
    float flat = TUNNEL_LEAD + (t.ya - TUNNEL_DEEP) / TUNNEL_SLOPE;
    stops.push_back(flat); stops.push_back(t.len - flat);
    for (float s = t.cut + 40.f; s < t.len - t.cut - 20.f; s += 40.f) if (std::fabs(s - flat) > 15.f && std::fabs(s - t.len + flat) > 15.f) stops.push_back(s);
    std::sort(stops.begin(), stops.end());
    int prev = na;
    for (float s : stops) {
        int n = g.node(glm::mix(t.a, t.b, s / t.len), tunnelY(t, s), true);
        g.edge(prev, n, TUNNEL_W, RoadType::Highway, true); g.w.edges.back().tunnel = true;
        prev = n;
    }
    g.edge(prev, nb, TUNNEL_W, RoadType::Highway, true); g.w.edges.back().tunnel = true;
    LOGI("Tunnel (%.0f,%.0f)->(%.0f,%.0f), %.0f m, roof from %.0f m in", t.a.x, t.a.y, t.b.x, t.b.y, t.len, t.cut);
}

// Dig the ground (and seabed) out from under the road and the tube. Runs after the roads have been flattened.
void carveTunnel(Gen& g) {
    const WorldData::Tunnel& t = g.w.tunnel;
    if (t.half <= 0) return;
    vec2 d = (t.b - t.a) / t.len, side(-d.y, d.x);
    const float lead = 9.f;
    for (int j = 0; j < HM_N; j++)
        for (int i = 0; i < HM_N; i++) {
            vec2 r = vec2(HM_ORIGIN + i * HM_STEP, HM_ORIGIN + j * HM_STEP) - t.a;
            float s = glm::dot(r, d), lat = std::fabs(glm::dot(r, side));
            if (s < lead || s > t.len - lead || lat > t.half + 4.5f) continue;
            float in = std::min(s, t.len - s) - lead;
            float& h = g.H(i, j);
            h = std::min(h, tunnelY(t, s) - lerpf(0.12f, 0.9f, saturate(in / 12.f)));
        }
}

// Lane signal: a black housing with a green arrow (this lane is yours) or a red cross (it is not).
void laneSignal(MeshBuilder& m, const Wall& w, float u, float v, bool go) {
    const float r = 0.36f; const vec3 c = go ? rgb(0x38f070) : rgb(0xff3a28); const MatParams on(MAT_EMISSIVE, 1);
    w.quad(m, u - 0.50f, u + 0.50f, v - 0.50f, v + 0.50f, 0.f, rgb(0x15171a), MatParams());
    auto bar = [&](vec2 a, vec2 b, float t) {
        const vec2 n = glm::normalize(vec2(-(b - a).y, (b - a).x)) * t;
        m.addQuad(w.at(u + a.x + n.x, v + a.y + n.y, 0.03f), w.at(u + a.x - n.x, v + a.y - n.y, 0.03f), w.at(u + b.x - n.x, v + b.y - n.y, 0.03f), w.at(u + b.x + n.x, v + b.y + n.y, 0.03f), c, on);
    };
    if (go) { bar({0, -r * 0.8f}, {0, r}, 0.065f); bar({0, -r}, {-r * 0.75f, -r * 0.1f}, 0.065f); bar({r * 0.75f, -r * 0.1f}, {0, -r}, 0.065f); }
    else { bar({-r * 0.8f, -r * 0.8f}, {r * 0.8f, r * 0.8f}, 0.07f); bar({r * 0.8f, -r * 0.8f}, {-r * 0.8f, r * 0.8f}, 0.07f); }
}

// Surfaces of the tube, painted by mesh_body.glsl; vUV = metres along, metres above the road (the ceiling: metres from the middle).
enum TubeStyle : uint8_t { TUBE_KERB = 30, TUBE_TILE = 31, TUBE_WALL = 32, TUBE_CEIL = 33 };
constexpr float TUBE_H = 5.4f, WALK_W = 0.55f, WALK_H = 0.92f; // inside height; the raised walkway along each wall
constexpr float TUNNEL_APRON = 30.f;                          // the first stretch of roof lies at the waterline: a quay covers it

void buildTunnel(Gen& g) {
    const WorldData::Tunnel& t = g.w.tunnel;
    if (t.half <= 0) return;
    vec2 d = (t.b - t.a) / t.len;
    const vec3 conc = rgb(0xb8b2a6), pale = rgb(0xd6cfc0), dark = rgb(0x3a3d40), steel = rgb(0x8c9094);
    const MatParams stained(MAT_DEFAULT, 0, 22), metal(MAT_PAINT), lamp(MAT_EMISSIVE, 1);
    auto run = [&](float s0, float s1) { return Run{t.a + d * s0, t.a + d * s1, tunnelY(t, s0), tunnelY(t, s1)}; };
    auto level = [&](float s0, float s1) { Run r = run(s0, s1); r.y0 = r.y1 = 0; return r; };
    // A flat face across the road at s, seen by whoever drives towards the far mouth (dir 1) or the near one (dir -1); u = 0 is the middle, v = 0 the road.
    auto face = [&](float s, float dir) {
        const vec3 n = vec3(-d.x, 0, -d.y) * dir, u = glm::cross(vec3(0, 1, 0), n); const vec2 p = t.a + d * s;
        return Wall{vec3(p.x, tunnelY(t, s), p.y), u, n, 0.f};
    };
    // open cuts: quay walls either side with grass on top and a parapet
    for (int end = 0; end < 2; end++)
        for (float s = 12.f; s < t.cut + 2.f; s += 20.f) {
            float e = std::min(s + 20.f, t.cut + 2.f);
            float s0 = end ? t.len - e : s, s1 = end ? t.len - s : e, top = (end ? t.yb : t.ya) + 0.4f;
            Run r = level(s0, s1);
            float bottom = std::min(tunnelY(t, s0), tunnelY(t, s1)) - 1.6f, mid = (top + bottom) * 0.5f, hh = (top - bottom) * 0.5f;
            for (float sg : {-1.f, 1.f}) {
                vec3 c = r.at(0.5f, sg * (t.half + 4.3f), mid);
                ChunkData& ch = g.chunk({c.x, c.z});
                float yaw = std::atan2(d.x, d.y);
                vec3 half(4.3f, hh, (s1 - s0) * 0.5f);
                ch.main.addBoxSides(c, half, conc, stained, rgb(0x5f7a3a), MatParams(MAT_TERRAIN), yaw, 0.85f);
                ch.farMesh.addBoxSides(c, half, conc, MatParams(), rgb(0x5f7a3a), MatParams(MAT_TERRAIN), yaw, 0.85f);
                ch.boxes.push_back({c, half, glm::angleAxis(yaw, vec3(0, 1, 0))});
                if (s > 20.f) runBox(ch, r, sg * (t.half + 0.25f), top + 0.45f, vec3(0.25f, 0.45f, 0), pale, MatParams(), true);
                if (s > 40.f) { // ribs in the wall, and a rubbing strip at the height of a bumper
                    for (float q = s0 + 5.f; q < s1; q += 10.f) runBox(ch, level(q - 0.2f, q + 0.2f), sg * (t.half - 0.05f), mid, vec3(0.10f, hh, 0), conc * 0.86f, stained, false);
                    runBox(ch, run(s0, s1), sg * (t.half - 0.04f), 0.62f, vec3(0.06f, 0.07f, 0), rgb(0xc9b088), MatParams(), false);
                }
            }
        }
    // portals: one plain slab with a stepped crown, fluted piers beside the opening, and what a driver has to read
    for (int end = 0; end < 2; end++) {
        const float s = end ? t.len - t.cut : t.cut, out = end ? 1.f : -1.f, road = tunnelY(t, s), y = road + TUBE_H, top = 4.3f;
        Run r = level(s - 0.9f, s + 0.9f);
        ChunkData& ch = g.chunk(r.p0);
        runBox(ch, r, 0, (y + top) * 0.5f, vec3(t.half + 8.6f, (top - y) * 0.5f, 0), pale, MatParams(), true, true);
        runBox(ch, r, 0, top + 0.12f, vec3(t.half + 8.9f, 0.16f, 0), rgb(0xe8e2d4), MatParams(), false, true);
        for (int k = 0; k < 2; k++) runBox(ch, r, 0, top + 0.28f + 0.35f + k * 0.7f, vec3(6.6f - k * 2.4f, 0.35f, 0), pale, MatParams(), false, true);
        const Wall w = face(s + out * 0.92f, -out); const float base = y - w.o0.y; // the lower edge of the slab, over the road under this face
        for (float sg : {-1.f, 1.f}) { // piers
            Run pr = level(s + out * 0.9f - 0.3f, s + out * 0.9f + 0.3f);
            for (int k = 0; k < 3; k++) runBox(ch, pr, sg * (t.half + 0.35f + k * 0.42f), (road - 0.4f + top) * 0.5f, vec3(0.13f, (top - road + 0.4f) * 0.5f, 0), rgb(0xe8e2d4), MatParams(), false);
            w.quad(ch.main, sg * (t.half - 0.30f) - 0.06f, sg * (t.half - 0.30f) + 0.06f, base + 0.35f, base + 3.4f, 0.06f, rgb(0xffb866), MatParams(MAT_EMISSIVE, 2)); // lit after dark
        }
        w.quad(ch.main, -t.half, t.half, base + 0.10f, base + 0.42f, 0.05f, rgb(0xf0c020), MatParams(MAT_SIGN));       // the edge that tall lorries find
        letters(ch.main, w, "CLEARANCE  16 FT 6 IN", 0, base + 0.16f, 0.08f, 0.22f, rgb(0x18181a), MatParams());
        letters(ch.main, w, end ? "PORT SOLACE" : "ISLA BRAVA", 0, base + 2.35f, 0.10f, 0.95f, rgb(0x24464a), MatParams());
        letters(ch.main, w, "BAY TUNNEL", 0, base + 1.55f, 0.10f, 0.42f, rgb(0x6a5c4c), MatParams());
        for (float u : {-5.2f, -1.9f, 1.9f, 5.2f}) laneSignal(ch.main, w, u, base + 1.05f, u > 0);
        // the quay over the first of the roof, with the house of the fans on it
        const float a0 = end ? s - TUNNEL_APRON : s, a1 = end ? s : s + TUNNEL_APRON;
        for (float q = a0; q < a1 - 0.1f; q += 10.f) {
            Run ar = level(q, q + 10.f); ChunkData& ac = g.chunk((ar.p0 + ar.p1) * 0.5f);
            runBox(ac, ar, 0, 1.15f, vec3(t.half + 8.6f, 0.45f, 0), rgb(0xc4beb0), stained, true, true);
            for (float sg : {-1.f, 1.f}) {
                runBox(ac, ar, sg * (t.half + 4.9f), -2.6f, vec3(3.7f, 3.35f, 0), conc, stained, true, true);
                runBox(ac, ar, sg * (t.half + 8.45f), 1.95f, vec3(0.15f, 0.35f, 0), pale, MatParams(), true);
            }
        }
        const float tip = end ? a0 : a1; Run er = level(tip - 0.4f, tip + 0.4f); ChunkData& ec = g.chunk(er.p0);
        runBox(ec, er, 0, -0.6f, vec3(t.half + 8.6f, 1.6f, 0), conc, stained, true, true);
        runBox(ec, er, 0, 1.95f, vec3(t.half + 8.6f, 0.35f, 0), pale, MatParams(), true);
        const float mid = (a0 + a1) * 0.5f; Run hr = level(mid - 5.f, mid + 5.f); ChunkData& hc = g.chunk((hr.p0 + hr.p1) * 0.5f);
        runBox(hc, hr, 6.5f, 4.6f, vec3(4.2f, 3.0f, 0), pale, MatParams(), true, true);
        runBox(hc, hr, 6.5f, 7.75f, vec3(4.6f, 0.18f, 0), rgb(0x2f7a78), MatParams(), false, true);
        for (int k = 0; k < 6; k++) runBox(hc, hr, 6.5f, 3.6f + k * 0.55f, vec3(4.26f, 0.09f, 0), dark, metal, false); // louvres
    }
    // the tube: walls, haunches and ceiling as one skin seen from inside, collision as plain boxes
    const float hw = t.half, L0 = t.cut, L1 = t.len - t.cut;
    int n = 0;
    for (float s = L0; s < L1 - 0.1f; s += 10.f, n++) {
        const float e = std::min(s + 10.f, L1), in0 = std::min(s - L0, L1 - e);
        const Run r = run(s, e);
        ChunkData& ch = g.chunk((r.p0 + r.p1) * 0.5f); MeshBuilder& m = ch.main;
        auto skin = [&](float sg, vec2 a, vec2 b, uint8_t style, vec3 col) { // a -> b goes up the wall and over; x = metres from the middle
            vec3 p0 = r.at(0, sg * a.x, a.y), p1 = r.at(1, sg * a.x, a.y), p2 = r.at(1, sg * b.x, b.y), p3 = r.at(0, sg * b.x, b.y);
            const bool ceil = style == TUBE_CEIL; const float v0 = ceil ? a.x : a.y, v1 = ceil ? b.x : b.y; const MatParams mp(MAT_DEFAULT, 0, style);
            if (sg < 0) m.addQuad(p0, p1, p2, p3, col, mp, {s, v0}, {e, v0}, {e, v1}, {s, v1}); else m.addQuad(p1, p0, p3, p2, col, mp, {e, v0}, {s, v0}, {s, v1}, {e, v1});
        };
        const vec3 tile = rgb(0xd9d4c4), raw = rgb(0x9c978c);
        for (float sg : {-1.f, 1.f}) {
            skin(sg, {hw - WALK_W, -0.15f}, {hw - WALK_W, WALK_H}, TUBE_KERB, raw);
            skin(sg, {hw - WALK_W, WALK_H}, {hw, WALK_H}, TUBE_WALL, raw);
            skin(sg, {hw, WALK_H}, {hw, 3.2f}, TUBE_TILE, tile);
            skin(sg, {hw, 3.2f}, {hw - 0.25f, 4.5f}, TUBE_WALL, raw);
            skin(sg, {hw - 0.25f, 4.5f}, {hw - 1.2f, TUBE_H}, TUBE_WALL, raw);
            skin(sg, {hw - 1.2f, TUBE_H}, {0, TUBE_H}, TUBE_CEIL, raw);
            const quat q = r.rot();
            ch.boxes.push_back({r.at(0.5f, sg * (hw + 0.3f), 2.4f), vec3(0.3f, 3.4f, r.len() * 0.5f + 0.06f), q});
            ch.boxes.push_back({r.at(0.5f, sg * (hw - WALK_W * 0.5f), 0.36f), vec3(WALK_W * 0.5f, 0.56f, r.len() * 0.5f + 0.06f), q});
            // handrail on the walkway
            for (float h : {0.55f, 1.0f}) runBox(ch, r, sg * (hw - WALK_W + 0.05f), WALK_H + h, vec3(0.022f, 0.022f, 0), steel, metal, false);
            for (float k : {0.25f, 0.75f}) ch.detail.addOrientedBox(r.at(k, sg * (hw - WALK_W + 0.05f), WALK_H + 0.5f), vec3(0.022f, 0.5f, 0.022f), glm::mat3_cast(q), steel, metal);
            // lamps: two unbroken rows near the mouths, a lamp every ten metres further in
            const float fill = in0 < 40.f ? 10.f : in0 < 80.f ? 6.5f : 4.f;
            const Run l = run(s + 5.f - fill * 0.5f, std::min(s + 5.f + fill * 0.5f, e));
            m.addOrientedBox(l.at(0.5f, sg * 3.4f, TUBE_H - 0.06f), vec3(0.16f, 0.06f, l.len() * 0.5f), glm::mat3_cast(l.rot()), in0 < 60.f ? rgb(0xfff6e6) : rgb(0xffe6bc), lamp);
            // studs: amber down the middle, white along the edge
            for (float k : {0.f, 0.5f}) {
                const Run st = run(s + k * 10.f + 0.9f, s + k * 10.f + 1.05f);
                ch.detail.addOrientedBox(st.at(0.5f, sg * (hw - WALK_W - 0.24f), 0.04f), vec3(0.06f, 0.025f, 0.05f), glm::mat3_cast(st.rot()), rgb(0xdfe8ff), lamp);
                if (sg > 0) ch.detail.addOrientedBox(st.at(0.5f, 0.f, 0.04f), vec3(0.07f, 0.025f, 0.05f), glm::mat3_cast(st.rot()), rgb(0xffa028), lamp);
            }
        }
        if (n % 2 == 0) { // expansion rib: a collar round the lining every 20 m
            const Run c = run(s - 0.22f, s + 0.22f); const vec3 k = rgb(0x807c73);
            for (float sg : {-1.f, 1.f}) { runBox(ch, c, sg * (hw - 0.05f), 2.85f, vec3(0.11f, 1.93f, 0), k, MatParams(), false); }
            runBox(ch, c, 0, TUBE_H - 0.06f, vec3(hw - 0.9f, 0.11f, 0), k, MatParams(), false);
        }
        if (n % 6 == 3) for (float sg : {-1.f, 1.f}) { // a pair of jet fans
            const Run f = run(s + 3.2f, s + 6.4f); const vec3 a = f.at(0, sg * 1.15f, TUBE_H - 0.50f), b = f.at(1, sg * 1.15f, TUBE_H - 0.50f), ax = glm::normalize(b - a);
            m.addTube(a, b, 0.40f, 0.40f, 10, rgb(0xa8acae), metal);
            for (float q : {0.f, 1.f}) { // the mouths: a dark throat behind a bright lip
                const vec3 at = glm::mix(a, b, q) + ax * (q > 0 ? -0.02f : 0.02f), u = glm::normalize(glm::cross(ax, vec3(0, 1, 0))), v = glm::cross(u, ax);
                for (int i = 0; i < 5; i++) { // half a fan of quads is a decagon
                    const float a0 = PI * i / 5, a1 = PI * (i + 1) / 5;
                    auto P = [&](float an) { return at + (u * std::cos(an) + v * std::sin(an)) * 0.39f; };
                    if (q > 0) m.addQuad(P(a0), P(a1), P(a0 + PI), P(a1 + PI), dark * 0.5f, MatParams()); else m.addQuad(P(a1), P(a0), P(a1 + PI), P(a0 + PI), dark * 0.5f, MatParams());
                }
            }
            for (float k : {0.2f, 0.8f}) m.addOrientedBox(f.at(k, sg * 1.15f, TUBE_H - 0.08f), vec3(0.28f, 0.09f, 0.05f), glm::mat3_cast(f.rot()), dark, metal);
        }
        if (n % 9 == 5) for (float dir : {-1.f, 1.f}) { // gantry: which lanes are whose
            const float at_ = n % 4 == 2 ? 8.6f : 5.f; // not beside a door: its sign would stand in front of the signals
            const Wall w = face(s + at_ - dir * 0.12f, dir);
            if (dir > 0) runBox(ch, run(s + at_ - 0.1f, s + at_ + 0.1f), 0, TUBE_H - 0.62f, vec3(5.9f, 0.04f, 0), steel, metal, false);
            for (float u : {-5.2f, -1.9f, 1.9f, 5.2f}) laneSignal(m, w, u, TUBE_H - 0.62f, u > 0);
        }
        if (n % 4 == 2) for (float sg : {-1.f, 1.f}) { // a way out, a hose and a telephone
            const Run dr = run(s + 4.4f, s + 5.6f), fr = run(s + 4.25f, s + 5.75f), cb = run(s + 6.6f, s + 7.4f);
            runBox(ch, fr, sg * hw, WALK_H + 1.12f, vec3(0.05f, 1.14f, 0), rgb(0x2f8f5a), MatParams(MAT_SIGN), false);
            runBox(ch, dr, sg * hw, WALK_H + 1.03f, vec3(0.08f, 1.02f, 0), rgb(0x4c5a58), metal, false);
            runBox(ch, cb, sg * hw, WALK_H + 1.0f, vec3(0.12f, 0.55f, 0), rgb(0xb02a22), metal, false);
            runBox(ch, run(s + 6.7f, s + 7.3f), sg * hw, WALK_H + 1.05f, vec3(0.13f, 0.30f, 0), rgb(0xd8dcdc), MatParams(), false);
            // the sign over the door stands out from the wall, read from both ways
            for (float dir : {-1.f, 1.f}) {
                const Wall w = face(s + 5.f - dir * 0.07f, dir); const float u = sg * dir * (hw - 0.62f);
                w.quad(m, u - 0.46f, u + 0.46f, 3.38f, 3.80f, 0.f, rgb(0x0f7a42), MatParams(MAT_EMISSIVE, 1));
                letters(m, w, "EXIT", u, 3.47f, 0.02f, 0.24f, rgb(0xf4fff8), lamp);
            }
        }
        if (n == 1 || s + 20.f > L1 - 10.f && s + 10.f < L1 - 10.f) for (float dir : {-1.f, 1.f}) { // speed limit just inside
            const Wall w = face(s + (n % 4 == 2 ? 1.2f : 5.f), dir); const float u = hw - 0.42f; // clear of the way out
            w.quad(m, u - 0.36f, u + 0.36f, 3.3f, 4.2f, 0.f, rgb(0xf2f2ee), MatParams(MAT_SIGN)); letters(m, w, "LIMIT", u, 3.98f, 0.02f, 0.13f, rgb(0x141414), MatParams()); letters(m, w, "45", u, 3.45f, 0.02f, 0.42f, rgb(0x141414), MatParams());
        }
    }
}

// ------------------------------------------------------------------ suspension bridges
struct BigBridge { int a, b; float len, deck, width; vec3 paint; };
float bigBridgeY(const Gen& g, const BigBridge& br, float s) {
    float ya = g.w.nodes[br.a].y, yb = g.w.nodes[br.b].y;
    float arch = 1.6f * (1.f - std::pow(2.f * s / br.len - 1.f, 2.f));
    return std::min({ya + std::max(0.f, s - 10.f) * 0.085f, yb + std::max(0.f, br.len - 10.f - s) * 0.085f, br.deck + arch});
}
BigBridge laySuspension(Gen& g, int a, int b, float deck, float width, vec3 paint) {
    BigBridge br{a, b, glm::length(g.w.nodes[b].pos - g.w.nodes[a].pos), deck, width, paint};
    vec2 pa = g.w.nodes[a].pos, pb = g.w.nodes[b].pos;
    int n = std::max(6, (int)std::lround(br.len / 34.f)), prev = a;
    for (int i = 1; i < n; i++) {
        float s = br.len * i / n;
        int id = g.node(glm::mix(pa, pb, s / br.len), bigBridgeY(g, br, s), true);
        g.edge(prev, id, width, RoadType::Highway, true); prev = id;
        float mid = br.len * (i - 0.5f) / n;
        g.w.edges.back().hung = mid > br.len * 0.24f && mid < br.len * 0.76f;
    }
    g.edge(prev, b, width, RoadType::Highway, true);
    LOGI("Suspension bridge (%.0f,%.0f)->(%.0f,%.0f), %.0f m", pa.x, pa.y, pb.x, pb.y, br.len);
    return br;
}
void buildSuspension(Gen& g, const BigBridge& br) {
    vec2 pa = g.w.nodes[br.a].pos, d = glm::normalize(g.w.nodes[br.b].pos - pa), sd(-d.y, d.x);
    float yaw = std::atan2(d.x, d.y), off = br.width * 0.5f + 2.3f, T0 = br.len * 0.27f, T1 = br.len * 0.73f;
    float tall = br.deck + clampf(br.len * 0.085f, 30.f, 48.f);
    MatParams paint(MAT_PAINT);
    auto at = [&](float s, float side, float y) { vec2 p = pa + d * s + sd * side; return vec3(p.x, y, p.y); };
    for (float s : {T0, T1}) {
        for (float sg : {-1.f, 1.f}) {
            vec3 p = at(s, sg * off, 0);
            ChunkData& ch = g.chunk({p.x, p.z});
            float gy = std::min(g.w.heightAt(p.x, p.z), 0.f) - 1.f;
            vec3 c(p.x, (gy + tall) * 0.5f, p.z), h(1.25f, (tall - gy) * 0.5f, 1.7f);
            ch.main.addBox(c, h, br.paint, paint, yaw); ch.farMesh.addBox(c, h, br.paint, paint, yaw);
            ch.boxes.push_back({c, h, glm::angleAxis(yaw, vec3(0, 1, 0))});
            ch.main.addBox(vec3(p.x, 1.2f, p.z), vec3(3.4f, 2.f, 4.4f), rgb(0xa8a49a), MatParams(), yaw);
            ch.boxes.push_back({vec3(p.x, 1.2f, p.z), vec3(3.4f, 2.f, 4.4f), glm::angleAxis(yaw, vec3(0, 1, 0))});
            ch.main.addBox(vec3(p.x, tall + 0.7f, p.z), vec3(0.4f, 0.7f, 0.4f), rgb(0xff2a20), MatParams(MAT_EMISSIVE, 2));
        }
        vec3 m = at(s, 0, 0);
        ChunkData& ch = g.chunk({m.x, m.z});
        float dy = bigBridgeY(g, br, s);
        for (float y : {dy + 9.f, (dy + 9.f + tall) * 0.5f, tall - 1.4f}) {
            ch.main.addBox(vec3(m.x, y, m.z), vec3(off, y > tall - 2.f ? 1.3f : 0.8f, 1.0f), br.paint, paint, yaw, true);
            ch.farMesh.addBox(vec3(m.x, y, m.z), vec3(off, 0.9f, 1.0f), br.paint, paint, yaw, true);
        }
        ch.main.addBox(vec3(m.x, dy - 1.8f, m.z), vec3(off, 0.7f, 1.2f), br.paint, paint, yaw, true);
    }
    // main cables: straight back to the anchorages, a parabola between the towers; hangers every 11 m
    float A0 = br.len * 0.05f, A1 = br.len * 0.95f;
    auto cable = [&](float s) {
        if (s < T0) return lerpf(bigBridgeY(g, br, A0) + 0.8f, tall, std::pow((s - A0) / (T0 - A0), 1.15f));
        if (s > T1) return lerpf(bigBridgeY(g, br, A1) + 0.8f, tall, std::pow((A1 - s) / (A1 - T1), 1.15f));
        float k = 2.f * (s - T0) / (T1 - T0) - 1.f, low = bigBridgeY(g, br, br.len * 0.5f) + 3.f;
        return low + (tall - low) * k * k;
    };
    for (float sg : {-1.f, 1.f})
        for (float s = A0; s < A1 - 0.1f;) {
            float e = std::min(s + 11.f, A1);
            for (float k : {T0, T1}) if (s < k - 0.1f && e > k) e = k;
            vec3 p = at(s, sg * off, cable(s)), q = at(e, sg * off, cable(e));
            ChunkData& ch = g.chunk({p.x, p.z});
            ch.main.addTube(p, q, 0.24f, 0.24f, 6, br.paint * 0.9f, paint);
            ch.farMesh.addTube(p, q, 0.3f, 0.3f, 4, br.paint * 0.9f, paint);
            float deck = bigBridgeY(g, br, e);
            if (q.y > deck + 1.f) ch.main.addTube(vec3(q.x, deck - 0.4f, q.z), q, 0.06f, 0.06f, 4, br.paint * 0.8f, paint);
            ch.main.addBox(q + vec3(0, 0.45f, 0), vec3(0.13f), rgb(0xfff0c8), MatParams(MAT_EMISSIVE, 2)); // a string of lights at night
            // deck edge beam out to the hangers, and a lamp on the rail
            Run r{pa + d * s, pa + d * e, bigBridgeY(g, br, s), deck};
            runBox(ch, r, sg * (br.width * 0.5f + 1.5f), -0.75f, vec3(1.f, 0.45f, 0), br.paint, paint, false, true);
            s = e;
        }
}

// ------------------------------------------------------------------ hill road
// Shape the ground to winding roads. Each spot follows only the piece of road nearest to it: taking the pieces in turn, as the
// street grid does, would leave the start of one piece as a step across the end of the last.
void flattenRural(Gen& g) {
    std::vector<const RoadEdge*> es;
    vec2 lo(1e9f), hi(-1e9f);
    std::vector<float> dist(HM_N * HM_N, 1e9f), want(HM_N * HM_N, 0.f);
    for (auto& e : g.w.edges) {
        if (!e.rural || e.bridge) continue;
        vec2 A = g.w.nodes[e.a].pos, ab = g.w.nodes[e.b].pos - A;
        float L = std::max(glm::length(ab), 0.01f), reach = e.width * 0.5f + 11.f;
        vec2 mn = glm::min(A, A + ab) - vec2(reach), mx = glm::max(A, A + ab) + vec2(reach);
        for (int j = std::max(0, (int)((mn.y - HM_ORIGIN) / HM_STEP)); j <= std::min(HM_N - 1, (int)((mx.y - HM_ORIGIN) / HM_STEP) + 1); j++)
            for (int i = std::max(0, (int)((mn.x - HM_ORIGIN) / HM_STEP)); i <= std::min(HM_N - 1, (int)((mx.x - HM_ORIGIN) / HM_STEP) + 1); i++) {
                vec2 p(HM_ORIGIN + i * HM_STEP, HM_ORIGIN + j * HM_STEP);
                float t = saturate(glm::dot(p - A, ab) / (L * L)), d = glm::length(p - A - ab * t) - e.width * 0.5f;
                if (d < dist[j * HM_N + i]) { dist[j * HM_N + i] = d; want[j * HM_N + i] = edgeHeight(g, e, t * L); }
            }
    }
    for (size_t k = 0; k < dist.size(); k++)
        if (dist[k] < 11.f) g.w.height[k] = lerpf(g.w.height[k], want[k] - 0.03f, 1.f - smoothstepf(4.f, 11.f, dist[k]));
}

// Winds up from the west side of the town to the lookout. Bends are made of short straights with a round patch over each joint.
std::vector<int> layHillRoad(Gen& g, int from) {
    std::vector<int> ids{from};
    const float r0 = 200.f, r1 = 52.f, turns = 1.7f;
    int n = 40;
    for (int i = 0; i <= n; i++) {
        float t = (float)i / n, r = lerpf(r0, r1, t), a = t * turns * 2.f * PI;
        vec2 p = HILL_C + vec2(std::cos(a), std::sin(a)) * r;
        ids.push_back(g.node(p, 2.5f + hillAt(r)));
    }
    float a = turns * 2.f * PI + 0.5f;
    ids.push_back(g.node(HILL_C + vec2(std::cos(a), std::sin(a)) * 30.f, 2.5f + hillAt(r1)));
    for (size_t i = 1; i < ids.size(); i++) { g.edge(ids[i - 1], ids[i], 10.f, RoadType::Street, false); g.w.edges.back().rural = true; }
    return ids;
}
void disc(ChunkData& ch, vec3 c, float r, int segs, vec3 col, MatParams m, bool far) {
    for (MeshBuilder* mb : {&ch.main, far ? &ch.farMesh : nullptr}) {
        if (!mb) continue;
        uint32_t mid = mb->vertex(c, vec3(0, 1, 0), col, {0, 0}, m), first = 0, last = 0;
        for (int i = 0; i <= segs; i++) {
            float a = -2.f * PI * i / segs; // counter-clockwise from above
            uint32_t v = mb->vertex(c + vec3(std::cos(a), 0, std::sin(a)) * r, vec3(0, 1, 0), col, {std::cos(a) * r, std::sin(a) * r}, m);
            if (i) mb->tri(mid, last, v); else first = v;
            last = v;
        }
        (void)first;
    }
}
void addTree(ChunkData& ch, vec3 p, float h, Rng& r) {
    addPlant(ch, PlantKind::Tree, p, h * 1.2f, r, 12);
    ch.boxes.push_back({p + vec3(0, 2, 0), vec3(0.35f, 2, 0.35f)});
}

// Level pads for the lookout and the hillside villas; before the terrain mesh is made.
struct Pad { vec2 c; float y, r; };
void levelPads(Gen& g, const std::vector<Pad>& pads) {
    for (auto& p : pads) {
        const float blend = 9.f;
        int i0 = std::max(0, (int)((p.c.x - p.r - blend - HM_ORIGIN) / HM_STEP)), i1 = std::min(HM_N - 1, (int)((p.c.x + p.r + blend - HM_ORIGIN) / HM_STEP) + 1);
        int j0 = std::max(0, (int)((p.c.y - p.r - blend - HM_ORIGIN) / HM_STEP)), j1 = std::min(HM_N - 1, (int)((p.c.y + p.r + blend - HM_ORIGIN) / HM_STEP) + 1);
        for (int j = j0; j <= j1; j++)
            for (int i = i0; i <= i1; i++) {
                vec2 q(HM_ORIGIN + i * HM_STEP, HM_ORIGIN + j * HM_STEP);
                float k = 1.f - smoothstepf(p.r, p.r + blend, glm::length(q - p.c));
                if (k > 0 && !onRoad(g, q, 4.5f)) g.H(i, j) = lerpf(g.H(i, j), p.y, k);
            }
    }
}

struct IslandPlan { std::vector<int> hill; std::vector<Pad> villas; Pad lookout{}, light{}; std::vector<BigBridge> bridges; std::vector<int> aprons; };

void planHill(Gen& g, IslandPlan& pl) {
    pl.lookout = {HILL_C, 2.5f + hillAt(52.f), 40.f};
    // a villa every so often on the outside of the bends, where the view is
    for (size_t i = 4; i + 8 < pl.hill.size(); i += 2) {
        const RoadNode& n = g.w.nodes[pl.hill[i]];
        vec2 out = glm::normalize(n.pos - HILL_C), c = n.pos + out * 20.f;
        if (onRoad(g, c, 12.f) || g.w.heightAt(c.x, c.y) < 1.5f) continue;
        bool clash = false;
        for (auto& v : pl.villas) clash |= glm::length(v.c - c) < 28.f;
        if (!clash) pl.villas.push_back({c, n.y - 0.1f, 12.f});
    }
}

void buildIslandSights(Gen& g, const IslandPlan& pl, uint32_t seed) {
    WorldData& w = g.w;
    Rng r(seed + 77);
    for (size_t i = 1; i < pl.hill.size(); i++) {
        const RoadNode& n = w.nodes[pl.hill[i]];
        disc(g.chunk(n.pos), vec3(n.pos.x, n.y + 0.025f, n.pos.y), 5.f, 14, vec3(1), MatParams(MAT_ROAD, 0, 3, 10), true);
    }
    // crash barrier on the drop side of the upper road
    for (size_t i = 8; i + 2 < pl.hill.size(); i++) {
        const RoadNode &a = w.nodes[pl.hill[i]], &b = w.nodes[pl.hill[i + 1]];
        vec2 oa = glm::normalize(a.pos - HILL_C) * 6.2f, ob = glm::normalize(b.pos - HILL_C) * 6.2f;
        Run rn{a.pos + oa, b.pos + ob, a.y, b.y};
        ChunkData& ch = g.chunk(rn.p0);
        runBox(ch, rn, 0, 0.62f, vec3(0.06f, 0.17f, 0), rgb(0xc4c8cc), MatParams(MAT_PAINT), false);
        ch.boxes.push_back({rn.at(0.5f, 0, 0.5f), vec3(0.12f, 0.5f, rn.len() * 0.5f), rn.rot()});
        for (float t : {0.f, 0.5f}) ch.detail.addBox(rn.at(t, 0, 0.3f), vec3(0.08f, 0.4f, 0.08f), rgb(0x8a8e92), MatParams());
    }
    for (auto& v : pl.villas) {
        ChunkData& ch = g.chunk(v.c);
        BuildCtx bc{g, ch, v.y - 0.12f, District::Brava, r};
        buildHouse(bc, v.c - vec2(10), v.c + vec2(10));
    }
    { // lookout: paved top, parapet, radio mast with warning lights
        vec3 c(pl.lookout.c.x, pl.lookout.y, pl.lookout.c.y);
        ChunkData& ch = g.chunk(pl.lookout.c);
        disc(ch, c + vec3(0, 0.02f, 0), 24.f, 32, vec3(1), MatParams(MAT_ROAD, 0, 3, 10), true);
        vec2 way = glm::normalize(w.nodes[pl.hill.back()].pos - pl.lookout.c);
        for (int i = 0; i < 28; i++) {
            float a = 2 * PI * i / 28, b = 2 * PI * (i + 1) / 28; vec2 p(std::cos(a), std::sin(a)), q(std::cos(b), std::sin(b));
            if (glm::dot(glm::normalize(p + q), way) > 0.86f) continue; // the way in
            Run rn{pl.lookout.c + p * 25.f, pl.lookout.c + q * 25.f, c.y, c.y};
            runBox(ch, rn, 0, 0.45f, vec3(0.22f, 0.5f, 0), rgb(0xd8d2c4), MatParams(), true);
        }
        vec3 m = c - vec3(way.x, 0, way.y) * 12.f;
        ch.main.addBox(m + vec3(0, 0.6f, 0), vec3(3.f, 0.7f, 3.f), rgb(0xa8a49a), MatParams()); ch.boxes.push_back({m + vec3(0, 0.6f, 0), vec3(3.f, 0.7f, 3.f)});
        const float H = 46.f;
        for (int k = 0; k < 4; k++) {
            float sx = k & 1 ? 1.f : -1.f, sz = k & 2 ? 1.f : -1.f;
            vec3 a = m + vec3(sx * 2.2f, 1.2f, sz * 2.2f), b = m + vec3(sx * 0.35f, H, sz * 0.35f);
            for (MeshBuilder* mb : {&ch.main, &ch.farMesh}) mb->addTube(a, b, 0.14f, 0.09f, 4, rgb(0xd04030), MatParams(MAT_PAINT));
        }
        for (float h = 5.f; h < H; h += 5.f) {
            float t = h / H, hw = lerpf(2.2f, 0.35f, t);
            vec3 q[4] = {m + vec3(-hw, h, -hw), m + vec3(hw, h, -hw), m + vec3(hw, h, hw), m + vec3(-hw, h, hw)};
            for (int k = 0; k < 4; k++) {
                ch.main.addTube(q[k], q[(k + 1) & 3], 0.05f, 0.05f, 4, rgb(0xf0f0f0), MatParams(MAT_PAINT));
                float h2 = std::min(h + 5.f, H), hw2 = lerpf(2.2f, 0.35f, h2 / H);
                vec3 up = m + vec3(((k + 1) & 3) == 1 || ((k + 1) & 3) == 2 ? hw2 : -hw2, h2, ((k + 1) & 3) >= 2 ? hw2 : -hw2);
                ch.detail.addTube(q[k], up, 0.04f, 0.04f, 4, rgb(0xd04030), MatParams(MAT_PAINT));
            }
        }
        for (float h : {H * 0.5f, H + 0.4f}) for (MeshBuilder* mb : {&ch.main, &ch.farMesh}) mb->addBox(m + vec3(0, h, 0), vec3(0.45f), rgb(0xff2018), MatParams(MAT_EMISSIVE, 2));
        vec2 across(-way.y, way.x);
        for (float o : {-13.f, -9.5f, 9.5f, 13.f}) {
            vec2 p = pl.lookout.c + across * o + way * 6.f;
            w.parking.push_back({vec3(p.x, c.y + 0.05f, p.y), std::atan2(way.x, way.y), District::Brava});
        }
    }
    { // lighthouse on Beacon Rock
        vec3 c(pl.light.c.x, pl.light.y, pl.light.c.y);
        ChunkData& ch = g.chunk(pl.light.c);
        const float H = 27.f;
        for (int i = 0; i < 6; i++) { // red and white bands
            float y0 = H * i / 6, y1 = H * (i + 1) / 6, r0 = lerpf(3.6f, 2.2f, i / 6.f), r1 = lerpf(3.6f, 2.2f, (i + 1) / 6.f);
            for (MeshBuilder* mb : {&ch.main, &ch.farMesh}) mb->addCylinder(c + vec3(0, y0, 0), r0, y1 - y0, 14, i & 1 ? rgb(0xf4f2ec) : rgb(0xc83428), MatParams(MAT_PAINT), r1, false);
        }
        ch.boxes.push_back({c + vec3(0, H * 0.5f, 0), vec3(2.7f, H * 0.5f, 2.7f)});
        ch.main.addCylinder(c + vec3(0, H, 0), 3.2f, 0.35f, 14, rgb(0x303438), MatParams(MAT_PAINT));
        for (MeshBuilder* mb : {&ch.main, &ch.farMesh}) mb->addCylinder(c + vec3(0, H + 0.35f, 0), 1.6f, 2.4f, 10, rgb(0xfff2c0), MatParams(MAT_EMISSIVE, 2));
        ch.main.addCylinder(c + vec3(0, H + 2.75f, 0), 2.1f, 1.5f, 10, rgb(0xc83428), MatParams(MAT_PAINT), 0.2f);
        for (int i = 0; i < 12; i++) { float a = 2 * PI * i / 12; ch.detail.addBox(c + vec3(std::cos(a) * 3.f, H + 0.9f, std::sin(a) * 3.f), vec3(0.05f, 0.55f, 0.05f), rgb(0x303438), MatParams()); }
        BuildCtx bc{g, ch, c.y - 0.12f, District::Rock, r};
        buildHouse(bc, pl.light.c + vec2(-13, 8), pl.light.c + vec2(7, 26));
        w.parking.push_back({c + vec3(-9.f, 0.05f, -7.f), PI * 0.5f, District::Rock});
    }
    // green along the shores and up the hill
    auto scatter = [&](vec2 mn, vec2 mx, int n, float treeShare) {
        for (int i = 0; i < n; i++) {
            vec2 p(r.range(mn.x, mx.x), r.range(mn.y, mx.y));
            float y = w.heightAt(p.x, p.y);
            if (y < 0.9f || onRoad(g, p, 2.5f)) continue;
            const auto& t = w.tunnel;
            if (t.half > 0 && std::fabs(p.x - t.a.x) < t.half + 14.f && p.y > t.a.y && p.y < t.b.y + 5.f) continue;
            bool built = glm::length(p - pl.lookout.c) < 29.f || glm::length(p - pl.light.c - vec2(-3, 10)) < 22.f;
            for (auto& b : g.blocks) if (p.x > b.mn.x - 1 && p.x < b.mx.x + 1 && p.y > b.mn.y - 1 && p.y < b.mx.y + 1) { built = true; break; }
            for (auto& v : pl.villas) built |= glm::length(p - v.c) < 15.f;
            if (built) continue;
            ChunkData& ch = g.chunk(p);
            if (r.chance(treeShare)) addTree(ch, vec3(p.x, y - 0.1f, p.y), r.range(5, 10), r);
            else { addPalm(ch, vec3(p.x, y - 0.1f, p.y), r.range(6, 11), r); ch.boxes.push_back({vec3(p.x, y + 2, p.y), vec3(0.3f, 2, 0.3f)}); }
        }
    };
    scatter({-1430, 840}, {-960, 1520}, 620, 0.85f);
    scatter({-960, 840}, {-560, 1520}, 260, 0.25f);
    scatter({1560, 330}, {1920, 1140}, 260, 0.f);
    scatter({-330, 1490}, {-140, 1650}, 30, 0.1f);
}
