// Who goes first where roads meet, included by worldgen.cpp: traffic lights where an avenue is crossed in town, stop signs
// elsewhere, with their stop lines and crossings. Each set of lights is one post on the far right corner of its approach,
// with an arm over the lanes, a lamp over the junction and a signal for people walking the same way.
// WorldData::signalAt says what they show; TrafficSystem and PedSystem keep to it.

constexpr float MAST_H = 5.7f;

void planJunctions(Gen& g) {
    WorldData& w = g.w;
    std::vector<std::vector<int>> inc(w.nodes.size());
    for (size_t i = 0; i < w.edges.size(); i++) { inc[w.edges[i].a].push_back((int)i); inc[w.edges[i].b].push_back((int)i); }
    int count[4] = {}, lone = 0;
    for (size_t i = 0; i < w.nodes.size(); i++) {
        RoadNode& n = w.nodes[i];
        if (inc[i].size() < 3) continue; // on a bridge deck as well: with nobody first, two cars wait for each other for good
        District d = w.districtAt(n.pos.x, n.pos.y);
        bool town = d != District::Glades && d != District::Keys && d != District::Rock && d != District::Ocean, coral = false, dirt = false;
        auto away = [&](const RoadEdge& e) { return glm::normalize(w.nodes[e.a == (int)i ? e.b : e.a].pos - n.pos); };
        float widest = 0, narrowest = 1e9f; int wide = 0, best = 9, worst = 0;
        for (int ei : inc[i]) {
            const RoadEdge& e = w.edges[ei];
            best = std::min<int>(best, e.tier); worst = std::max<int>(worst, e.tier);
            coral |= e.boulevard; dirt |= e.type == RoadType::Dirt; wide += e.width >= 16.f;
            if (e.width > widest || (e.width == widest && e.tier == best)) { widest = e.width; n.main = away(e); }
            narrowest = std::min(narrowest, e.width);
        }
        Rng q(hash2i((int)n.pos.x, (int)n.pos.y, 313));
        const bool centre = d == District::Downtown || d == District::Midtown;
        bool plain = coral; // a boulevard and one street across it: two phases will do
        if (coral) { vec2 o(0); for (int ei : inc[i]) if (!w.edges[ei].boulevard) { const vec2 u = away(w.edges[ei]); if (o != vec2(0) && std::fabs(glm::dot(o, u)) < 0.95f) plain = false; o = u; } else n.main = away(w.edges[ei]); int across = 9; for (int ei : inc[i]) if (!w.edges[ei].boulevard) across = std::min<int>(across, w.edges[ei].tier); plain = plain && across < 4; }
        if (n.ring) { n.control = RoadNode::Yield; for (int ei : inc[i]) if (w.edges[ei].ring) n.main = away(w.edges[ei]); }
        else if (n.bridge) n.control = RoadNode::Yield;
        else if (town && plain && !dirt) n.control = RoadNode::Lights;
        else if (town && !coral && !dirt && !n.through && wide && (best == 2 || narrowest >= 16.f || q.chance(centre ? 0.8f : 0.45f))) n.control = RoadNode::Lights;
        else if (static const bool stops = getenv("BK_STOPS") != nullptr; !stops && town && !coral && !dirt && !n.through && (centre || (best == 3 && worst == 3)) && inc[i].size() >= 4) n.control = RoadNode::Lights; // two busy streets: taking turns one by one holds everybody up
        else if (coral) n.control = RoadNode::Yield;
        else n.control = widest > narrowest + 1.f || best < worst ? RoadNode::Yield : RoadNode::AllWay;
        // A road goes first only where it runs on across. One wide arm among narrow ones has nothing opposite to hold its place with:
        // the other three would wait for it and for each other in the middle.
        if (n.control == RoadNode::Yield && !n.ring && !n.bridge && !coral && !dirt) {
            std::vector<vec2> first; for (int ei : inc[i]) { const RoadEdge& e = w.edges[ei]; if (widest > narrowest + 1.f ? e.width >= widest - 1.f : e.tier == best) first.push_back(away(e)); }
            bool through = false; for (size_t a = 0; a < first.size(); a++) for (size_t b = a + 1; b < first.size(); b++) through |= glm::dot(first[a], first[b]) < -0.5f;
            if (!through) { n.control = RoadNode::AllWay; lone++; }
        }
        bool loop = false; for (int ei : inc[i]) if (w.edges[ei].first) { if (!loop) n.main = away(w.edges[ei]); loop = true; } if (loop) n.control = RoadNode::Yield;
        if (g.edits && !n.ring) for (auto& o : g.edits->rules) if (glm::length(o.at - n.pos) < 6.f) n.control = (RoadNode::Control)o.control; // somebody has decided it
        count[n.control]++;
        for (int ei : inc[i]) {
            RoadEdge& e = w.edges[ei]; vec2 u = away(e);
            // back far enough to be clear of every road it crosses
            float back = 0;
            for (int oi : inc[i]) {
                if (oi == ei) continue;
                vec2 v = away(w.edges[oi]); float c = std::fabs(glm::dot(u, v)), s = std::fabs(u.x * v.y - u.y * v.x);
                if (s > 0.3f) back = std::max(back, (w.edges[oi].width * 0.5f + e.width * 0.5f * c) / s);
            }
            if (back <= 0) back = n.size * 0.5f;
            if (const auto* c = g.seam((int)i, e)) back = c->back;
            float len = glm::length(w.nodes[e.a == (int)i ? e.b : e.a].pos - n.pos);
            RoadEdge::End& end = e.a == (int)i ? e.endA : e.endB;
            bool major = n.ring ? e.ring : loop && n.control == RoadNode::Yield ? e.first : n.control == RoadNode::Yield && (coral ? e.boulevard : (widest > narrowest + 1.f ? e.width >= widest - 1.f : e.tier == best));
            end.halt = !major;
            end.crossing = town && !e.bridge && !e.rural && !e.boulevard && !coral && n.control != RoadNode::Yield && back + 6.f < len * 0.45f;
            end.back = back;
            end.stop = std::min(back + (end.crossing ? 4.85f : end.halt && (e.bridge || n.ring) ? 2.9f : 1.4f), len * (e.bridge && len < 20.f && w.nodes[e.a == (int)i ? e.b : e.a].degree == 2 ? 0.62f : 0.45f)); // a short last stretch with nothing at its other end: the line may lie further back on it, clear of the road across
            // on a deck the road across begins right at the line: no nose in it
        }
    }
    LOGI("Junctions: %d with lights, %d where the smaller road stops, %d all-way (%d because no road runs on across)", count[RoadNode::Lights], count[RoadNode::Yield], count[RoadNode::AllWay], lone);
}

// One head: housing, visors and three lenses, looking along +x. at: its middle.
void signalHead(MeshBuilder& m, vec3 at) {
    const vec3 yellow = rgb(0xd8a024), black = rgb(0x1a1c1e), lens[3] = {rgb(0xff0c08), rgb(0xff9008), rgb(0x10e068)};
    m.addBox(at, vec3(0.13f, 0.56f, 0.19f), black, MatParams(MAT_PAINT));
    m.addBox(at + vec3(-0.10f, 0, 0), vec3(0.015f, 0.70f, 0.34f), yellow, MatParams(MAT_PAINT)); // backboard: yellow round the edge and behind, so that one lying in the road is still a traffic light
    m.addBox(at + vec3(-0.08f, 0, 0), vec3(0.012f, 0.64f, 0.28f), black, MatParams());
    m.addBox(at + vec3(-0.15f, 0, 0), vec3(0.045f, 0.54f, 0.17f), yellow * 0.8f, MatParams(MAT_PAINT));
    for (int k = 0; k < 3; k++) {
        vec3 c = at + vec3(0.135f, 0.36f - 0.36f * k, 0);
        const int N = 10; const float r = 0.145f;
        for (int i = 0; i < N; i += 2) { // the disc, as quads that share its middle
            auto p = [&](int j) { float a = 2 * PI * j / N; return c + vec3(0, std::cos(a) * r, -std::sin(a) * r); };
            m.addQuad(c, p(i + 2), p(i + 1), p(i), lens[k], MatParams(MAT_SIGN, (uint8_t)(8 + k)));
        }
        m.addBox(c + vec3(0.10f, r + 0.015f, 0), vec3(0.11f, 0.012f, r), black, MatParams(MAT_PAINT)); // visor
        for (float s : {-1.f, 1.f}) m.addBox(c + vec3(0.07f, 0.05f, s * (r + 0.01f)), vec3(0.07f, r * 0.75f, 0.01f), black, MatParams(MAT_PAINT));
    }
}

int mastMesh(Gen& g, float half, bool two, bool walk, vec3 light) {
    char key[64]; snprintf(key, sizeof key, "mast%.1f%d%d%.2f", half, two, walk, light.g);
    return signMesh(g, key, [&](MeshBuilder& m) {
        const MatParams paint(MAT_PAINT); const vec3 grey = rgb(0x70777c);
        m.addBox(vec3(0, 0.2f, 0), vec3(0.17f, 0.2f, 0.17f), grey, paint);
        m.addBox(vec3(0, 3.8f, 0), vec3(0.09f, 3.8f, 0.09f), grey, paint);
        const float post = half + 0.95f, reach = post - (two ? (half > 8.5f && half < 9.5f ? 2.1f : half * 0.25f) : half < 6.5f ? 2.3f : half * 0.5f);
        m.addBox(vec3(0, MAST_H + 0.75f, reach * 0.5f), vec3(0.055f, 0.055f, reach * 0.5f + 0.2f), grey, paint); // the arm, to the left as the driver sees it
        signalHead(m, vec3(0.12f, MAST_H, reach));
        if (two) signalHead(m, vec3(0.12f, MAST_H, post - (half > 8.5f && half < 9.5f ? 5.0f : half * 0.75f)));
        signalHead(m, vec3(0.22f, 3.3f, 0));
        // the lamp over the junction
        vec3 out = glm::normalize(vec3(1, 0, 1)); float yaw = std::atan2(out.x, out.z);
        m.addBox(vec3(0, 7.5f, 0) + out * 0.9f, vec3(0.045f, 0.045f, 0.95f), grey, paint, yaw);
        m.addBox(vec3(0, 7.45f, 0) + out * 2.0f, vec3(0.16f, 0.05f, 0.34f), grey, paint, yaw);
        m.addBox(vec3(0, 7.39f, 0) + out * 2.0f, vec3(0.13f, 0.02f, 0.28f), light, MatParams(MAT_EMISSIVE, 2), yaw);
        if (walk) { // a walking figure, or a raised hand
            vec3 c(0.24f, 2.25f, 0.12f);
            m.addBox(c, vec3(0.09f, 0.2f, 0.2f), rgb(0x24272a), paint);
            Wall f{c + vec3(0.095f, 0, 0), {0, 0, -1}, {1, 0, 0}, 0};
            const vec3 white = rgb(0xf4f8ff), hand = rgb(0xff5a14); const MatParams W(MAT_SIGN, 11), H(MAT_SIGN, 12);
            f.quad(m, -0.03f, 0.03f, 0.10f, 0.155f, 0.002f, white, W); f.quad(m, -0.035f, 0.035f, -0.03f, 0.085f, 0.002f, white, W);
            f.quad(m, 0.035f, 0.10f, 0.02f, 0.05f, 0.002f, white, W); f.quad(m, -0.10f, -0.035f, -0.01f, 0.02f, 0.002f, white, W);
            f.quad(m, 0.02f, 0.06f, -0.15f, -0.035f, 0.002f, white, W); f.quad(m, -0.075f, -0.02f, -0.15f, -0.035f, 0.002f, white, W);
            f.quad(m, -0.07f, 0.06f, -0.13f, 0.01f, 0.004f, hand, H);
            for (int k = 0; k < 4; k++) f.quad(m, -0.07f + 0.034f * k, -0.043f + 0.034f * k, 0.015f, 0.13f - 0.015f * (k == 0 || k == 3), 0.004f, hand, H);
            f.quad(m, 0.065f, 0.095f, -0.07f, 0.03f, 0.004f, hand, H);
        }
    });
}

// kind 0: STOP alone, 1: everybody stops, 2: the road across does not. The plaques follow the American manual (R1-3P, W4-4aP).
int stopSign(Gen& g, int kind) {
    static const char* KEY[] = {"stop", "stop4", "stop2"};
    return signMesh(g, KEY[kind], [&](MeshBuilder& m) {
        post(m, 2.75f); Wall w = signFace(2.4f); const vec3 red = rgb(0xb3141c);
        auto octagon = [&](float r, float out, vec3 col, MatParams p, bool back) {
            for (int i = 0; i < 8; i += 2) {
                auto at = [&](int j) { float a = PI * (2 * j + 1) / 8.f; return w.at(std::sin(a) * r, std::cos(a) * r, out); };
                if (back) m.addQuad(w.at(0, 0, out), at(i), at(i + 1), at(i + 2), col, p); else m.addQuad(w.at(0, 0, out), at(i + 2), at(i + 1), at(i), col, p);
            }
        };
        octagon(0.42f, 0.f, SIGN_WHITE, SIGN, false); octagon(0.385f, 0.006f, red, SIGN, false); octagon(0.42f, -0.012f, SIGN_POST, MatParams(MAT_PAINT), true);
        Wall narrow = w; narrow.u *= 0.62f; // tall, narrow capitals: as wide as the red allows
        letters(m, narrow, "STOP", 0, -0.125f, 0.012f, 0.25f, SIGN_WHITE, SIGN);
        if (kind == 1) { w.o0.y = 1.84f; plate(m, w, 0.36f, 0.12f, red, SIGN_WHITE); letters(m, w, "ALL-WAY", 0, -0.065f, 0.014f, 0.13f, SIGN_WHITE, SIGN); }
        if (kind == 2) { w.o0.y = 1.72f; plate(m, w, 0.42f, 0.24f, SIGN_YELLOW, SIGN_BLACK); letters(m, w, "CROSS TRAFFIC", 0, 0.085f, 0.014f, 0.085f, SIGN_BLACK, SIGN); letters(m, w, "DOES NOT", 0, -0.045f, 0.014f, 0.085f, SIGN_BLACK, SIGN); letters(m, w, "STOP", 0, -0.175f, 0.014f, 0.085f, SIGN_BLACK, SIGN); }
    });
}
int yieldSign(Gen& g) { // on the way into a roundabout, and where a road joins another on a bridge
    return signMesh(g, "yield", [&](MeshBuilder& m) {
        post(m, 2.6f); Wall w = signFace(2.3f);
        auto tri = [&](float r, float out, vec3 col, MatParams p, bool back) { const vec3 a = w.at(-r, r * 0.58f, out), b = w.at(0, -r * 1.15f, out), c = w.at(r, r * 0.58f, out), t = w.at(0, r * 0.58f, out); if (back) m.addQuad(a, t, c, b, col, p); else m.addQuad(a, b, c, t, col, p); };
        tri(0.50f, 0.f, SIGN_WHITE, SIGN, false); tri(0.455f, 0.006f, rgb(0xb3141c), SIGN, false); tri(0.27f, 0.011f, SIGN_WHITE, SIGN, false); tri(0.50f, -0.012f, SIGN_POST, MatParams(MAT_PAINT), true);
        letters(m, w, "YIELD", 0, 0.03f, 0.015f, 0.085f, rgb(0xb3141c), SIGN);
    });
}

int oneWaySign(Gen& g) { // beside the way in: a white arrow on black
    return signMesh(g, "oneway", [&](MeshBuilder& m) { post(m, 2.6f); Wall w = signFace(2.2f); plate(m, w, 0.46f, 0.17f, rgb(0x16181a), SIGN_WHITE); letters(m, w, "ONE WAY", 0, -0.075f, 0.014f, 0.16f, SIGN_WHITE, SIGN); });
}
int noEntrySign(Gen& g) { // for whoever would come in at the wrong end
    return signMesh(g, "noentry", [&](MeshBuilder& m) { post(m, 2.7f); Wall w = signFace(2.3f); plate(m, w, 0.38f, 0.38f, rgb(0xb3141c), SIGN_WHITE); w.quad(m, -0.28f, 0.28f, -0.055f, 0.055f, 0.016f, SIGN_WHITE, SIGN); letters(m, w, "DO NOT", 0, 0.13f, 0.016f, 0.11f, SIGN_WHITE, SIGN); letters(m, w, "ENTER", 0, -0.24f, 0.016f, 0.11f, SIGN_WHITE, SIGN); });
}

void buildJunctions(Gen& g) {
    WorldData& w = g.w;
    const MatParams paint(MAT_ROAD, 0, 4);
    int masts = 0, stops = 0, missed = 0, yieldsUp = 0;
    std::vector<std::vector<int>> inc(w.nodes.size());
    for (size_t i = 0; i < w.edges.size(); i++) { inc[w.edges[i].a].push_back((int)i); inc[w.edges[i].b].push_back((int)i); }
    for (size_t i = 0; i < w.nodes.size(); i++) {
        const RoadNode& n = w.nodes[i];
        if (n.control == RoadNode::None) continue;
        for (int ei : inc[i]) {
            const RoadEdge& e = w.edges[ei]; const RoadEdge::End& end = e.a == (int)i ? e.endA : e.endB;
            const RoadNode& o = w.nodes[e.a == (int)i ? e.b : e.a];
            float len = glm::length(o.pos - n.pos), hw = e.width * 0.5f;
            vec2 u = (o.pos - n.pos) / len, dir = -u, right(-dir.y, dir.x);
            ChunkData& ch = g.chunk(n.pos + u * end.stop);
            // the road's surface: level across the junction, then a straight line to the other end
            float ta, tb; edgeTrim(g, e, ta, tb); if (e.b == (int)i) std::swap(ta, tb);
            auto ground = [&](float s) { return lerpf(n.y, o.y, saturate((s - ta) / std::max(len - ta - tb, 1.f))) + (e.bridge ? 0.f : e.boulevard ? 0.07f : 0.04f) + 0.013f; };
            auto bar = [&](float s0, float s1, float r0, float r1) { // from s0 to s1 out from the junction, r0 to r1 to the driver's right
                auto p = [&](float s, float r) { vec2 q = n.pos + u * s + right * r; return vec3(q.x, ground(s), q.y); };
                vec3 a = p(s0, r0), b = p(s0, r1), c = p(s1, r1), d = p(s1, r0);
                if (glm::cross(b - a, d - a).y >= 0) ch.detail.addQuad(a, b, c, d, vec3(1), paint); else ch.detail.addQuad(d, c, b, a, vec3(1), paint);
            };
            const bool leaves = e.oneWay && e.a == (int)i; // nobody comes in by this one
            if (e.type != RoadType::Dirt && end.halt && !leaves) bar(end.stop - 0.25f, end.stop + 0.25f, e.oneWay ? 0.7f - hw : 0.35f, hw - 0.7f);
            if (e.oneWay && !e.ring && !n.ring) { const vec2 at = n.pos + u * (end.back + 1.2f) + right * (leaves ? -1.f : 1.f) * (hw + 0.75f); if (!n.bridge && !onRoad(g, at, 0.2f)) { const float up = std::max(ground(end.back) + (e.walk ? 0.08f : 0.f), w.heightAt(at.x, at.y)); if (leaves) placeSign(g, at, up, -u, oneWaySign(g)); else placeSign(g, n.pos + u * (end.back + 1.2f) - right * (hw + 0.75f), up, -u, noEntrySign(g)); } }
            if (leaves) continue;
            if (end.crossing) for (float r = -hw + 0.75f; r < hw - 0.5f; r += 1.15f) bar(end.back + 0.7f, end.back + 3.3f, r - 0.27f, r + 0.27f);
            if (n.control == RoadNode::Lights) {
                // the far right corner, clear of the pavement's middle where people wait
                bool placed = false;
                for (float more : {0.f, 0.8f, 1.8f, 3.2f, 5.f}) {
                    vec2 at = n.pos + dir * (end.back + 0.95f + more) + right * (hw + 0.95f);
                    if (onRoad(g, at, 0.35f)) continue;
                    g.chunk(at).lamps.push_back({vec3(at.x, n.y + 0.12f, at.y), u, mastMesh(g, hw, e.width >= 16.f, end.crossing, lampColour(vec3(at.x, 0, at.y))), (int)i});
                    placed = true; masts++; break;
                }
                missed += !placed;
            } else if (end.halt && e.type != RoadType::Dirt) {
                const bool yields = n.ring || n.bridge;
                for (float more : {0.f, 1.5f, 3.f}) {
                    vec2 at = n.pos + u * (end.stop + 0.3f + more) + right * (hw + 0.75f);
                    if (yields && e.bridge) at = n.pos + u * (end.stop + 0.3f + more) + right * (hw - 0.25f); // on the deck, against the rail
                    else if (onRoad(g, at, 0.3f)) continue;
                    placeSign(g, at, std::max(ground(end.stop) + (e.bridge ? 0.f : 0.08f), w.heightAt(at.x, at.y)), u, yields ? yieldSign(g) : stopSign(g, n.control == RoadNode::AllWay ? 1 : inc[i].size() >= 4 ? 2 : 0)); (yields ? yieldsUp : stops)++; break;
                }
            }
        }
    }
    LOGI("Junctions: %d sets of lights (%d without room), %d stop signs, %d yield signs", masts, missed, stops, yieldsUp);
}
