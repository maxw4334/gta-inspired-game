// What each road is for, included by worldgen.cpp. RoadEdge::tier, from the biggest to the smallest:
//   1 highway    no lights and no driveways: causeways, the keys road, the road west into the glades
//   2 arterial   the avenues: two lanes a side and a turning lane in the middle, no parking, lights only where a collector crosses
//   3 collector  one lane a side, marked parking, bus bays; the only streets that meet the arterials
//   4 local      streets of houses and back streets. They meet collectors and each other and end short of the arterials,
//                in a little square with bollards that one can walk through and not drive through
// The town's lines come in threes: avenue, collector, local, avenue ...

namespace tiers {
constexpr float END = 23.f; // from the middle of the avenue to the end of a local street

bool rank(Gen& g) {
    for (auto& e : g.w.edges) {
        if (e.type == RoadType::Highway) e.tier = 1;
        else if (e.type == RoadType::Avenue || e.boulevard) e.tier = 2;
        else if (e.type == RoadType::Dirt || e.rural || e.width < 14.f) e.tier = 4;
        else if (!e.tier) e.tier = 3;
    }
    return true;
}

// Local streets stop before the avenues. A street is left as it is where stopping it would cut somebody off.
void cut(Gen& g) {
    WorldData& w = g.w;
    std::vector<std::vector<int>> inc(w.nodes.size());
    for (size_t i = 0; i < w.edges.size(); i++) { inc[w.edges[i].a].push_back((int)i); inc[w.edges[i].b].push_back((int)i); }
    auto big = [&](int n) { bool two = false, one = false; for (int e : inc[n]) { two |= w.edges[e].tier == 2; one |= w.edges[e].tier == 1; } return two && !one; };
    int cuts = 0, kept = 0;
    const size_t count = w.edges.size();
    for (size_t i = 0; i < count; i++) {
        if (w.edges[i].tier != 4 || w.edges[i].width != 14.f) continue;
        for (int side = 0; side < 2; side++) {
            const RoadEdge e = w.edges[i]; const int n = side ? e.b : e.a, o = side ? e.a : e.b;
            if (!big(n)) continue;
            const vec2 d = w.nodes[o].pos - w.nodes[n].pos; const float len = glm::length(d); const vec2 u = d / std::max(len, 0.1f), end = w.nodes[n].pos + u * END;
            bool ok = len > END + 22.f && !w.nodes[n].through && !w.nodes[n].bridge;
            for (auto& c : g.corridors) for (float t : {8.f, END, END + 10.f}) if (std::fabs(g.corridorDist(w.nodes[n].pos + u * t, c)) < c.hw + 9.f && glm::dot(w.nodes[n].pos + u * t - c.a, glm::normalize(c.b - c.a)) > -20.f && glm::dot(w.nodes[n].pos + u * t - c.b, glm::normalize(c.b - c.a)) < 20.f) ok = false;
            if (ok) { // can one still drive from the other end to an avenue?
                std::vector<char> seen(w.nodes.size(), 0); std::vector<int> open{o}; seen[o] = 1; bool out = false;
                while (!open.empty() && !out) { const int m = open.back(); open.pop_back(); if (big(m)) { out = true; break; } for (int k : inc[m]) if (k != (int)i) { const int q = w.edges[k].a == m ? w.edges[k].b : w.edges[k].a; if (!seen[q]) { seen[q] = 1; open.push_back(q); } } }
                ok = out;
            }
            if (!ok) { kept++; continue; }
            RoadNode q; q.pos = end; q.y = lerpf(w.nodes[n].y, w.nodes[o].y, END / len); q.size = e.width; q.degree = 1;
            w.nodes.push_back(q); const int id = (int)w.nodes.size() - 1; inc.push_back({(int)i});
            (side ? w.edges[i].b : w.edges[i].a) = id;
            w.nodes[n].degree--; std::erase(inc[n], (int)i);
            g.squares.push_back({w.nodes[n].pos + u * 10.f, end, w.nodes[n].y, q.y}); cuts++;
        }
    }
    int many[5] = {}; for (auto& e : w.edges) many[e.tier]++;
    LOGI("Road tiers: %d highway, %d arterial, %d collector, %d local; %d local streets end short of an avenue, %d still meet one", many[1], many[2], many[3], many[4], cuts, kept);
}

// The square between the end of a street and the avenue: paving, a kerb all round, bollards, green tubs and a bench.
void squares(Gen& g) {
    const MatParams paint(MAT_PAINT);
    for (auto& s : g.squares) {
        const vec2 m = (s.a + s.b) * 0.5f, d = glm::normalize(s.b - s.a), r(-d.y, d.x); const float half = glm::length(s.b - s.a) * 0.5f, y = std::max(s.ya, s.yb);
        ChunkData& ch = g.chunk(m); Rng q(hash2i((int)m.x, (int)m.y, 8181));
        const bool x = std::fabs(d.x) > 0.5f; const vec2 h = x ? vec2(half, 7.f) : vec2(7.f, half);
        ch.main.addBoxSides(vec3(m.x, y + 0.02f, m.y), vec3(h.x, 0.13f, h.y), rgb(0xb0aca4), MatParams(MAT_DEFAULT), rgb(0xbcab98), MatParams(MAT_SIDEWALK));
        ch.farMesh.addQuad(vec3(m.x - h.x, y + 0.15f, m.y + h.y), vec3(m.x + h.x, y + 0.15f, m.y + h.y), vec3(m.x + h.x, y + 0.15f, m.y - h.y), vec3(m.x - h.x, y + 0.15f, m.y - h.y), rgb(0xbcab98), MatParams(MAT_SIDEWALK));
        ch.boxes.push_back({vec3(m.x, y + 0.02f, m.y), vec3(h.x, 0.13f, h.y)});
        auto put = [&](float along, float across) { const vec2 p = m + d * along + r * across; return vec3(p.x, y + 0.15f, p.y); };
        for (float e : {-1.f, 1.f}) for (float c = -6.f; c <= 6.1f; c += 2.f) {
            const vec3 p = put(e * (half - 0.7f), c);
            ch.detail.addBox(p + vec3(0, 0.45f, 0), vec3(0.075f, 0.45f, 0.075f), rgb(0x2c3438), paint); ch.detail.addBox(p + vec3(0, 0.80f, 0), vec3(0.08f, 0.04f, 0.08f), rgb(0xe8e4d4), paint);
            ch.boxes.push_back({p + vec3(0, 0.45f, 0), vec3(0.1f, 0.45f, 0.1f)});
        }
        for (float c : {-4.4f, 4.4f}) {
            const vec3 p = put(0, c); const vec3 hh = x ? vec3(1.7f, 0.26f, 0.75f) : vec3(0.75f, 0.26f, 1.7f);
            ch.main.addBox(p + vec3(0, 0.26f, 0), hh, rgb(0xc9c3b6), MatParams()); ch.main.addBox(p + vec3(0, 0.27f, 0), hh - vec3(0.12f, 0, 0.12f), rgb(0x4a3a28), MatParams());
            ch.boxes.push_back({p + vec3(0, 0.26f, 0), hh});
            for (float a : {-1.1f, 0.f, 1.1f}) { const vec3 b = put(a, c); addPlant(ch, PlantKind::Bush, b + vec3(0, 0.45f, 0), q.range(0.7f, 1.0f), q, 0); }
        }
        const vec3 b = put(0, q.chance(0.5f) ? 2.6f : -2.6f), sz = x ? vec3(0.9f, 0.04f, 0.24f) : vec3(0.24f, 0.04f, 0.9f);
        ch.detail.addBox(b + vec3(0, 0.44f, 0), sz, rgb(0x8a5a34), MatParams()); ch.detail.addBox(b + vec3(0, 0.21f, 0), sz * vec3(0.8f, 5.f, 0.7f), rgb(0x54585c), MatParams());
        ch.boxes.push_back({b + vec3(0, 0.24f, 0), vec3(sz.x, 0.24f, sz.z)});
    }
}

// Down the middle of a long arterial block the turning lane gives way to a low planted island, clear of both sets of lights.
void islands(Gen& g, const RoadEdge& e, vec2 pa, vec2 pb, float ya, float yb) {
    const float len = glm::length(pb - pa); if (e.tier != 2 || e.boulevard || e.bridge || len < 118.f) return;
    const vec2 d = (pb - pa) / len, r(-d.y, d.x); if (std::min(std::fabs(d.x), std::fabs(d.y)) > 0.02f) return;
    const float from = 52.f, to = len - 52.f; Rng q(hash2i((int)(pa.x + pb.x), (int)(pa.y + pb.y), 733));
    const bool x = std::fabs(d.x) > 0.5f;
    for (float s = from; s < to; ) {
        const float l = std::min(12.f, to - s); if (l < 5.f) break;
        const vec2 m = pa + d * (s + l * 0.5f); const float y = lerpf(ya, yb, (s + l * 0.5f) / len) + 0.04f; ChunkData& ch = g.chunk(m);
        const vec3 h = x ? vec3(l * 0.5f, 0.16f, 0.95f) : vec3(0.95f, 0.16f, l * 0.5f);
        ch.main.addBox(vec3(m.x, y, m.y), h, rgb(0xc4beb0), MatParams()); ch.main.addBox(vec3(m.x, y + 0.012f, m.y), h - vec3(0.16f, 0, 0.16f), rgb(0x5a6a34), MatParams(MAT_TERRAIN));
        ch.boxes.push_back({vec3(m.x, y, m.y), h});
        for (float a = 1.2f; a < l - 0.8f; a += q.range(1.3f, 2.3f)) { const vec2 p = pa + d * (s + a) + r * q.range(-0.35f, 0.35f); addPlant(ch, PlantKind::Bush, vec3(p.x, y + 0.14f, p.y), q.range(0.6f, 0.95f), q, 0); }
        s += l;
    }
}

// A bay for buses on a collector: a yellow box by the kerb, a shelter behind it. True: no parking there.
bool busBay(const Gen& g, const RoadEdge& e, float len, float& at, float& side) {
    if (e.tier != 3 || e.bridge || len < 82.f) return false;
    const vec2 m = (g.w.nodes[e.a].pos + g.w.nodes[e.b].pos) * 0.5f; const District d = g.w.districtAt(m.x, m.y);
    if (d == District::Glades || d == District::Keys || d == District::Rock || d == District::Ocean) return false;
    const uint32_t h = hash2i((int)m.x, (int)m.y, 929); if (h % 3) return false;
    side = h & 64 ? 1.f : -1.f; at = side > 0 ? 30.f : len - 30.f; return true; // just past the junction behind it: a bus pulls in after the lights
}
void buildBay(Gen& g, const RoadEdge& e, vec2 pa, vec2 pb, float ya, float yb) {
    const float len = glm::length(pb - pa); float at, sg; if (!busBay(g, e, len, at, sg)) return;
    const vec2 d = (pb - pa) / len, r(-d.y, d.x); const float hw = e.width * 0.5f; const mat3 R(vec3(-r.x, 0, -r.y), vec3(0, 1, 0), vec3(d.x, 0, d.y));
    auto spot = [&](float s, float o, float up) { const vec2 p = pa + d * s + r * (sg * o); return vec3(p.x, lerpf(ya, yb, s / len) + up, p.y); };
    ChunkData& ch = g.chunk(pa + d * at); const vec3 yellow = rgb(0xe0b030); const MatParams M(MAT_ROAD, 0, 4);
    auto box = [&](MeshBuilder& mb, float s, float o, float up, vec3 h, vec3 c, MatParams mp) { mb.addOrientedBox(spot(s, o, up), h, R, c, mp); };
    box(ch.main, at, hw - 2.75f, 0.053f, vec3(0.07f, 0.006f, 7.5f), yellow, MatParams()); for (float k : {-7.5f, 7.5f}) box(ch.main, at + k, hw - 1.5f, 0.053f, vec3(1.25f, 0.006f, 0.07f), yellow, MatParams());
    for (int k = -3; k <= 3; k++) box(ch.main, at + k * 2.1f, hw - 1.5f, 0.053f, vec3(0.9f, 0.006f, 0.06f), yellow * 0.9f, MatParams());
    // the shelter: a back, one end, a roof and a seat
    const vec3 steel = rgb(0x4a5258); const MatParams P(MAT_PAINT); const float o = hw + 2.9f;
    if (g.built(vec2(spot(at, o, 0).x, spot(at, o, 0).z), 1.0f)) return;
    box(ch.main, at, o, 2.52f, vec3(0.80f, 0.05f, 2.1f), steel, P); box(ch.main, at, o + 0.70f, 1.35f, vec3(0.02f, 0.95f, 1.95f), rgb(0x9ac0cc), MatParams(MAT_GLASS)); box(ch.main, at + 2.0f, o, 1.35f, vec3(0.65f, 0.95f, 0.03f), rgb(0xe8e2d0), MatParams());
    for (float k : {-2.f, 2.f}) for (float z : {-0.7f, 0.7f}) box(ch.main, at + k, o + z, 1.32f, vec3(0.035f, 1.17f, 0.035f), steel, P);
    box(ch.detail, at, o + 0.42f, 0.60f, vec3(0.2f, 0.03f, 1.4f), rgb(0x8a5a34), MatParams());
    ch.boxes.push_back({spot(at, o + 0.7f, 1.3f), vec3(0.06f, 1.15f, 2.0f), glm::quat_cast(R)}); ch.boxes.push_back({spot(at + 2.f, o, 1.3f), vec3(0.65f, 1.15f, 0.06f), glm::quat_cast(R)});
}
}
