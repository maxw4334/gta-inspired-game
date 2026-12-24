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

void buildTunnel(Gen& g) {
    const WorldData::Tunnel& t = g.w.tunnel;
    if (t.half <= 0) return;
    vec2 d = (t.b - t.a) / t.len, sd(-d.y, d.x);
    vec3 conc = rgb(0xb4b0a6), tile = rgb(0xd8d6cc), band = rgb(0x1f7f8c);
    MatParams lit(MAT_DEFAULT, 0, 9), litPaint(MAT_PAINT, 0, 9);
    auto run = [&](float s0, float s1) { return Run{t.a + d * s0, t.a + d * s1, tunnelY(t, s0), tunnelY(t, s1)}; };
    // open cuts: quay walls either side with grass on top and a parapet
    for (int end = 0; end < 2; end++)
        for (float s = 12.f; s < t.cut + 2.f; s += 20.f) {
            float e = std::min(s + 20.f, t.cut + 2.f);
            float s0 = end ? t.len - e : s, s1 = end ? t.len - s : e, top = (end ? t.yb : t.ya) + 0.4f;
            Run r = run(s0, s1); r.y0 = r.y1 = 0; // level tops
            float bottom = std::min(tunnelY(t, s0), tunnelY(t, s1)) - 1.6f, mid = (top + bottom) * 0.5f, hh = (top - bottom) * 0.5f;
            for (float sg : {-1.f, 1.f}) {
                vec3 c = r.at(0.5f, sg * (t.half + 4.3f), mid);
                ChunkData& ch = g.chunk({c.x, c.z});
                float yaw = std::atan2(d.x, d.y);
                vec3 half(4.3f, hh, (s1 - s0) * 0.5f);
                ch.main.addBoxSides(c, half, conc, MatParams(), rgb(0x6d9440), MatParams(MAT_TERRAIN), yaw, 0.85f);
                ch.farMesh.addBoxSides(c, half, conc, MatParams(), rgb(0x6d9440), MatParams(MAT_TERRAIN), yaw, 0.85f);
                ch.boxes.push_back({c, half, glm::angleAxis(yaw, vec3(0, 1, 0))});
                if (s > 20.f) runBox(ch, r, sg * (t.half + 0.25f), top + 0.45f, vec3(0.25f, 0.45f, 0), rgb(0xd0ccc4), MatParams(), true);
            }
        }
    // portals
    for (int end = 0; end < 2; end++) {
        float s = end ? t.len - t.cut : t.cut, out = end ? 1.f : -1.f;
        float y = tunnelY(t, s) + 5.4f, top = 5.2f;
        Run r = run(s - 0.9f, s + 0.9f); r.y0 = r.y1 = 0;
        ChunkData& ch = g.chunk(r.p0);
        runBox(ch, r, 0, (y + top) * 0.5f, vec3(t.half + 8.6f, (top - y) * 0.5f, 0), conc, MatParams(), true, true);
        runBox(ch, r, 0, top + 0.2f, vec3(t.half + 9.1f, 0.25f, 0), rgb(0xe4e0d6), MatParams(), false, true);
        Run f = run(s + out * 0.95f - 0.06f, s + out * 0.95f + 0.06f); f.y0 = f.y1 = 0;
        runBox(ch, f, 0, 2.7f, vec3(6.2f, 0.55f, 0), band, MatParams(MAT_NEON, 0, 0, 5), false, true);
        for (float sg : {-1.f, 1.f}) runBox(ch, f, sg * t.half * 0.55f, y + 0.55f, vec3(0.9f, 0.22f, 0), rgb(0x40ff70), MatParams(MAT_EMISSIVE, 1), false);
    }
    // the tube
    for (float s = t.cut; s < t.len - t.cut - 0.1f; s += 10.f) {
        float e = std::min(s + 10.f, t.len - t.cut);
        Run r = run(s, e);
        ChunkData& ch = g.chunk((r.p0 + r.p1) * 0.5f);
        for (float sg : {-1.f, 1.f}) {
            runBox(ch, r, sg * (t.half + 0.3f), 2.4f, vec3(0.3f, 3.4f, 0), tile, lit, true);
            runBox(ch, r, sg * (t.half - 0.02f), 1.7f, vec3(0.04f, 0.22f, 0), band, litPaint, false);
            Run l = run(s + 2.f, std::min(s + 6.f, e));
            ch.main.addOrientedBox(l.at(0.5f, sg * 3.4f, 5.32f), vec3(0.22f, 0.06f, l.len() * 0.5f), glm::mat3_cast(l.rot()), rgb(0xfff0d0), MatParams(MAT_EMISSIVE, 1));
        }
        runBox(ch, r, 0, 5.7f, vec3(t.half + 0.6f, 0.3f, 0), rgb(0x9a988f), lit, true);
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
    ch.detail.addCylinder(p, 0.28f, h * 0.7f, 5, rgb(0x5a4a3a), MatParams(), 0.14f, false);
    for (int k = 0; k < 3; k++)
        ch.detail.addSphere(p + vec3(r.range(-1, 1), h * (0.6f + k * 0.15f), r.range(-1, 1)), r.range(1.5f, 2.6f), 6, glm::mix(rgb(0x3f6a2c), rgb(0x5a8238), r.f()), MatParams(MAT_FOLIAGE));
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

struct IslandPlan { std::vector<int> hill; std::vector<Pad> villas; Pad lookout{}, light{}; std::vector<BigBridge> bridges; std::vector<int> aprons, bends; };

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
    for (int i : pl.bends) { const RoadNode& n = w.nodes[i]; disc(g.chunk(n.pos), vec3(n.pos.x, n.y + 0.025f, n.pos.y), 7.f, 18, vec3(1), MatParams(MAT_ROAD, 0, 3, 14), true); }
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
            else { addPalm(ch.detail, vec3(p.x, y - 0.1f, p.y), r.range(6, 11), r); ch.boxes.push_back({vec3(p.x, y + 2, p.y), vec3(0.3f, 2, 0.3f)}); }
        }
    };
    scatter({-1430, 840}, {-960, 1520}, 620, 0.85f);
    scatter({-960, 840}, {-560, 1520}, 260, 0.25f);
    scatter({1560, 330}, {1920, 1140}, 260, 0.f);
    scatter({-330, 1490}, {-140, 1650}, 30, 0.1f);
}
