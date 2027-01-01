// Road signs, included by worldgen.cpp. Those on posts are props like the lamps (a car knocks them flat); the ones over
// the road at bridges and the tunnel are built into the map. They face oncoming traffic, which keeps to the right.
// A sign's own space: it looks along +x, its post stands at the origin.

const char* const AVENUES[] = {"PELICAN AVE", "MANGROVE AVE", "HERON AVE", "CALUSA AVE", "CITRUS AVE", "MARLIN AVE", "HIBISCUS AVE", "OSPREY AVE", "LAGOON AVE", "TIDE AVE",
                               "CONCH AVE", "SABAL AVE", "JASMINE AVE", "ANCHOR AVE", "CORAL AVE", "BANYAN AVE", "PALMETTO AVE", "SANDBAR AVE"};
const vec3 SIGN_GREEN = rgb(0x0a6a44), SIGN_WHITE = rgb(0xf2f2ee), SIGN_YELLOW = rgb(0xf2b71c), SIGN_BLACK = rgb(0x16181a), SIGN_POST = rgb(0x8d9296);
const MatParams SIGN(MAT_SIGN), SIGN_LIT(MAT_SIGN, 1);

Wall signFace(float y, float out = 0.06f, bool back = false) { // u runs to the right as it is read, from the middle
    if (back) return {{-out, y, 0}, {0, 0, 1}, {-1, 0, 0}, 0};
    return {{out, y, 0}, {0, 0, -1}, {1, 0, 0}, 0};
}
void post(MeshBuilder& m, float h, float z = 0) { m.addBox(vec3(0, h * 0.5f, z), vec3(0.035f, h * 0.5f, 0.035f), SIGN_POST, MatParams(MAT_PAINT)); }
void plate(MeshBuilder& m, const Wall& w, float hu, float hv, vec3 col, vec3 rim) {
    w.quad(m, -hu, hu, -hv, hv, 0.f, rim, SIGN);
    w.quad(m, -hu + 0.03f, hu - 0.03f, -hv + 0.03f, hv - 0.03f, 0.006f, col, SIGN);
    w.sheet(m, -hu, hu, -hv, hv, -0.012f, SIGN_POST, MatParams(MAT_PAINT));
}

// Each kind of sign is made once and shared by all that look alike.
int signMesh(Gen& g, const std::string& key, const std::function<void(MeshBuilder&)>& build) {
    auto it = g.signIds.find(key);
    if (it != g.signIds.end()) return it->second;
    MeshBuilder m; build(m);
    g.w.signs.push_back(std::move(m));
    return g.signIds[key] = (int)g.w.signs.size() - 1;
}
void placeSign(Gen& g, vec2 at, float y, vec2 facing, int mesh) { g.chunk(at).lamps.push_back({vec3(at.x, y, at.y), facing, mesh}); }

int speedSign(Gen& g, int mph) {
    return signMesh(g, "speed" + std::to_string(mph), [&](MeshBuilder& m) {
        post(m, 2.75f); Wall w = signFace(2.3f);
        plate(m, w, 0.38f, 0.48f, SIGN_WHITE, SIGN_BLACK);
        letters(m, w, "SPEED", 0, 0.25f, 0.012f, 0.13f, SIGN_BLACK, SIGN); letters(m, w, "LIMIT", 0, 0.06f, 0.012f, 0.13f, SIGN_BLACK, SIGN);
        letters(m, w, std::to_string(mph).c_str(), 0, -0.38f, 0.012f, 0.36f, SIGN_BLACK, SIGN);
    });
}
void stroke(MeshBuilder& m, const Wall& w, vec2 a, vec2 b, float half, vec3 col, float out = 0.014f) {
    vec2 d = glm::normalize(b - a), n = vec2(-d.y, d.x) * half;
    m.addQuad(w.at(a.x - n.x, a.y - n.y, out), w.at(b.x - n.x, b.y - n.y, out), w.at(b.x + n.x, b.y + n.y, out), w.at(a.x + n.x, a.y + n.y, out), col, SIGN);
}
int curveSign(Gen& g, bool right) {
    return signMesh(g, right ? "curveR" : "curveL", [&](MeshBuilder& m) {
        post(m, 2.5f); Wall w = signFace(2.3f); float s = right ? 1.f : -1.f, r = 0.55f;
        m.addQuad(w.at(0, -r, 0), w.at(r, 0, 0), w.at(0, r, 0), w.at(-r, 0, 0), SIGN_BLACK, SIGN);
        r -= 0.04f; m.addQuad(w.at(0, -r, 0.007f), w.at(r, 0, 0.007f), w.at(0, r, 0.007f), w.at(-r, 0, 0.007f), SIGN_YELLOW, SIGN);
        r = 0.55f; m.addQuad(w.at(r, 0, -0.01f), w.at(0, -r, -0.01f), w.at(-r, 0, -0.01f), w.at(0, r, -0.01f), SIGN_POST, MatParams(MAT_PAINT));
        stroke(m, w, {-0.10f * s, -0.27f}, {-0.10f * s, 0.02f}, 0.035f, SIGN_BLACK); stroke(m, w, {-0.11f * s, 0.f}, {0.12f * s, 0.17f}, 0.035f, SIGN_BLACK);
        stroke(m, w, {0.15f * s, 0.20f}, {-0.02f * s, 0.21f}, 0.03f, SIGN_BLACK); stroke(m, w, {0.14f * s, 0.21f}, {0.12f * s, 0.04f}, 0.03f, SIGN_BLACK);
    });
}
int chevronSign(Gen& g, bool right) {
    return signMesh(g, right ? "chevR" : "chevL", [&](MeshBuilder& m) {
        post(m, 1.75f); Wall w = signFace(1.4f); float s = right ? 1.f : -1.f;
        plate(m, w, 0.32f, 0.40f, SIGN_YELLOW, SIGN_BLACK);
        stroke(m, w, {-0.13f * s, -0.27f}, {0.15f * s, 0.02f}, 0.075f, SIGN_BLACK); stroke(m, w, {0.15f * s, -0.02f}, {-0.13f * s, 0.27f}, 0.075f, SIGN_BLACK);
    });
}
int wordSign(Gen& g, const std::string& a, const std::string& b, vec3 col, vec3 ink) { // a board by the road, two lines
    return signMesh(g, "word" + a + b, [&](MeshBuilder& m) {
        float cap = 0.24f, hu = std::max(stb_easy_font_width(const_cast<char*>(a.c_str())), stb_easy_font_width(const_cast<char*>(b.c_str()))) * cap / 14.f + 0.16f;
        for (float z : {-1.f, 1.f}) post(m, 2.5f, z * hu * 0.7f);
        Wall w = signFace(2.1f); plate(m, w, hu, b.empty() ? 0.28f : 0.46f, col, ink);
        letters(m, w, a.c_str(), 0, b.empty() ? -0.12f : 0.07f, 0.014f, cap, ink, SIGN);
        if (!b.empty()) letters(m, w, b.c_str(), 0, -0.31f, 0.014f, cap, ink, SIGN);
    });
}
// Two green blades at right angles, each read from both sides. The post faces along the first street's sign.
int nameSign(Gen& g, const std::string& along, const std::string& across) {
    return signMesh(g, "name" + along + "|" + across, [&](MeshBuilder& m) {
        post(m, 3.3f);
        int k = 0;
        for (auto& s : {along, across}) {
            float y = k ? 3.42f : 3.14f, cap = 0.15f, hu = stb_easy_font_width(const_cast<char*>(s.c_str())) * cap / 14.f + 0.09f;
            for (bool back : {false, true}) {
                Wall w = signFace(y, 0.012f, back);
                if (k) { w.u = vec3(w.u.z, 0, -w.u.x); w.n = vec3(w.n.z, 0, -w.n.x); w.o0 = vec3(w.o0.z, y, -w.o0.x); }
                w.quad(m, -hu, hu, -0.12f, 0.12f, 0.f, SIGN_GREEN, SIGN);
                letters(m, w, s.c_str(), 0, -0.07f, 0.006f, cap, SIGN_WHITE, SIGN);
            }
            k++;
        }
    });
}

// A green board across the road, read from both sides: big and small for those setting out, home and local for those arriving. at: the middle of the road; dir: which way the traffic that reads it is going.
void gantry(Gen& g, vec2 at, float y, vec2 dir, float width, const std::string& big_, const std::string& small_, const std::string& home, const std::string& local, float shift = 0) { // shift: the boards hang over the lanes this far to the right of the middle
    if (getenv("BK_SIGNS")) LOGI("gantry %s / %s %.1f %.1f %.1f %.2f %.2f", big_.c_str(), small_.c_str(), at.x, y, at.y, dir.x, dir.y);
    ChunkData& ch = g.chunk(at);
    vec2 side(-dir.y, dir.x); float half = width * 0.5f + 1.3f, yaw = std::atan2(side.x, side.y);
    vec3 c(at.x, y, at.y), s3(side.x, 0, side.y), n(-dir.x, 0, -dir.y); MatParams paint(MAT_PAINT);
    for (float s : {-1.f, 1.f}) {
        vec3 f = c + s3 * (s * half); float foot = std::min(y, g.w.heightAt(f.x, f.z)) - 0.5f, top = y + 7.6f;
        ch.main.addBox(vec3(f.x, (foot + top) * 0.5f, f.z), vec3(0.16f, (top - foot) * 0.5f, 0.16f), SIGN_POST, paint, yaw);
        ch.boxes.push_back({vec3(f.x, y + 2.f, f.z), vec3(0.18f, 2.5f, 0.18f), glm::angleAxis(yaw, vec3(0, 1, 0))});
    }
    for (float h : {6.0f, 7.5f}) ch.main.addBox(c + vec3(0, h, 0), vec3(0.09f, 0.09f, half), SIGN_POST, paint, yaw);
    auto wide = [&](const std::string& b, const std::string& l) { const int px = stb_easy_font_width(const_cast<char*>(b.c_str())); return std::max(px * std::min(0.88f, (width - 1.6f) * 7.f / std::max(px, 1)) / 14.f, stb_easy_font_width(const_cast<char*>(l.c_str())) * 0.52f / 14.f) + 0.75f; };
    if (shift > 0) width *= 0.5f; const float hu = std::max(wide(big_, small_), wide(home, local)); // one board, two faces
    for (bool back : {false, true}) {
        const std::string &big = back ? home : big_, &small = back ? local : small_; const vec3 nn = back ? -n : n;
        float cap = 0.88f; int px = stb_easy_font_width(const_cast<char*>(big.c_str())); cap = std::min(cap, (width - 1.6f) * 7.f / std::max(px, 1));
        const vec3 u = vec3(side.x, 0, side.y) * (back ? -1.f : 1.f); // to the right of someone driving along dir (x east, z south)
        Wall w{c + nn * 0.2f + vec3(0, 7.0f, 0) + s3 * (back ? -shift : shift), u, nn, 0};
        w.quad(ch.main, -hu, hu, -1.3f, 1.3f, 0.f, SIGN_WHITE, SIGN_LIT);
        w.quad(ch.main, -hu + 0.07f, hu - 0.07f, -1.23f, 1.23f, 0.02f, SIGN_GREEN, SIGN_LIT);
        w.sheet(ch.main, -hu, hu, -1.3f, 1.3f, -0.04f, rgb(0x6a6e72), MatParams());
        letters(ch.main, w, big.c_str(), 0, 0.06f, 0.04f, cap, SIGN_WHITE, SIGN_LIT);
        letters(ch.main, w, small.c_str(), -0.4f, -0.86f, 0.04f, 0.50f, SIGN_WHITE, SIGN_LIT);
        float ax = stb_easy_font_width(const_cast<char*>(small.c_str())) * 0.50f / 14.f + 0.12f; // an arrow up: straight on
        auto bar = [&](vec2 a, vec2 b) { vec2 d = glm::normalize(b - a), q = vec2(-d.y, d.x) * 0.06f;
            ch.main.addQuad(w.at(a.x - q.x, a.y - q.y, 0.04f), w.at(b.x - q.x, b.y - q.y, 0.04f), w.at(b.x + q.x, b.y + q.y, 0.04f), w.at(a.x + q.x, a.y + q.y, 0.04f), SIGN_WHITE, SIGN_LIT); };
        bar({ax, -0.88f}, {ax, -0.33f}); bar({ax - 0.21f, -0.57f}, {ax, -0.32f}); bar({ax, -0.32f}, {ax + 0.21f, -0.57f});
        for (float s : {-0.5f, 0.5f}) w.box(ch.main, s * hu, -1.42f, 0.5f, 0.28f, 0.05f, 0.1f, rgb(0xfff2d8), MatParams(MAT_EMISSIVE, 2), true); // lamps along its foot
    }
}

const char* aheadOf(District d) { // what one drives into, coming off a bridge
    switch (d) {
    case District::Residential: return "CITY CENTER"; case District::Beach: return "OCEAN DRIVE"; case District::Midtown: case District::Downtown: return "CITY CENTER";
    case District::Brava: return "HILL ROAD"; case District::Meridian: case District::Industrial: case District::Port: return "DOCKS"; case District::Keys: return "OVERSEAS HWY";
    case District::Rock: return "LIGHTHOUSE"; case District::Islet: return "LOCAL TRAFFIC"; default: return "ALL ROUTES";
    }
}
std::string upper(const char* s) { std::string t(s); for (char& c : t) c = (char)std::toupper((unsigned char)c); return t; }

void buildSigns(Gen& g) {
    WorldData& w = g.w;
    std::vector<std::vector<int>> inc(w.nodes.size());
    for (size_t i = 0; i < w.edges.size(); i++) { inc[w.edges[i].a].push_back((int)i); inc[w.edges[i].b].push_back((int)i); }
    auto other = [&](int e, int n) { return w.edges[e].a == n ? w.edges[e].b : w.edges[e].a; };
    auto away = [&](int e, int n) { return glm::normalize(w.nodes[other(e, n)].pos - w.nodes[n].pos); };
    auto town = [&](vec2 p) { District d = w.districtAt(p.x, p.y); return d != District::Glades && d != District::Keys && d != District::Rock && d != District::Ocean; };
    auto mph = [&](const RoadEdge& e) { return e.tier == 1 ? 65 : e.tier == 2 ? 45 : e.tier == 3 ? 35 : 25; };
    auto clear = [&](vec2 p, const RoadEdge* self) {
        if (onRoad(g, p, 0.25f, self) || g.built(p, 0.4f)) return false;
        for (auto& l : g.chunk(p).lamps) if (glm::length(vec2(l.pos.x, l.pos.z) - p) < 1.4f) return false;
        return true;
    };

    // names: streets that run east to west are numbered from the north, avenues have names
    std::vector<float> rows, cols;
    auto line = [](std::vector<float>& v, float x) { for (float o : v) if (std::fabs(o - x) < 12.f) return; v.push_back(x); };
    auto named = [&](const RoadEdge& e) { return !e.bridge && !e.rural && !e.boulevard && e.type != RoadType::Dirt && e.type != RoadType::Highway; };
    for (auto& e : w.edges) {
        if (!named(e)) continue;
        vec2 a = w.nodes[e.a].pos, d = w.nodes[e.b].pos - a;
        if (std::fabs(d.x) < 1.f) line(cols, a.x); else if (std::fabs(d.y) < 1.f) line(rows, a.y);
    }
    std::sort(rows.begin(), rows.end()); std::sort(cols.begin(), cols.end());
    auto nameOf = [&](const RoadEdge& e) -> std::string {
        if (e.boulevard) return "CORAL WAY";
        if (!named(e)) return "";
        vec2 a = w.nodes[e.a].pos, d = w.nodes[e.b].pos - a;
        if (std::fabs(d.x) < 1.f) { if (std::fabs(a.x - 1275.f) < 12.f) return "OCEAN DRIVE"; for (size_t i = 0; i < cols.size(); i++) if (std::fabs(cols[i] - a.x) < 12.f) return AVENUES[i % std::size(AVENUES)]; }
        if (std::fabs(d.y) < 1.f) for (size_t i = 0; i < rows.size(); i++) if (std::fabs(rows[i] - a.y) < 12.f) {
            int n = (int)i + 1; const char* th = n % 100 / 10 == 1 ? "TH" : n % 10 == 1 ? "ST" : n % 10 == 2 ? "ND" : n % 10 == 3 ? "RD" : "TH";
            return std::to_string(n) + th + " ST"; }
        return "";
    };
    int nNames = 0, nSpeed = 0, nCurve = 0, nOver = 0;
    for (size_t i = 0; i < w.nodes.size(); i++) { // street names on a corner of every junction
        const RoadNode& n = w.nodes[i];
        if (n.bridge || inc[i].size() < 3 || !town(n.pos)) continue;
        std::string ns, ew; bool odd = false;
        for (int e : inc[i]) { std::string s = nameOf(w.edges[e]); if (s.empty()) continue; vec2 d = away(e, (int)i); if (w.edges[e].boulevard) odd = true; (std::fabs(d.x) < std::fabs(d.y) ? ns : ew) = s; }
        if (ns.empty() || ew.empty() || (odd && ns == ew)) continue;
        Rng q(hash2i((int)n.pos.x, (int)n.pos.y, 911)); int first = q.irange(0, 3);
        for (int k = 0; k < 4; k++) {
            int c = (first + k) & 3; vec2 at = n.pos + vec2(c & 1 ? 1.f : -1.f, c & 2 ? 1.f : -1.f) * (n.size * 0.5f + (odd ? 6.f : 0.8f));
            if (!clear(at, nullptr)) continue;
            // a blade lies along its own street: the first, seen from east and west, belongs to the one running north to south
            placeSign(g, at, n.y + 0.15f, {1, 0}, nameSign(g, ns, ew)); nNames++; break;
        }
    }
    for (auto& e : w.edges) { // speed limits, for both directions
        if (e.bridge || e.type == RoadType::Dirt) continue;
        vec2 a = w.nodes[e.a].pos, d = w.nodes[e.b].pos - a; float len = glm::length(d); if (len < 64.f) continue; d /= len;
        bool pave = town(a + d * len * 0.5f) && !e.rural;
        for (float s : {1.f, -1.f}) {
            vec2 dir = d * s, right(-dir.y, dir.x), start = s > 0 ? a : a + d * len;
            Rng q(hash2i((int)start.x, (int)start.y, 77 + (int)s));
            if (!q.chance(e.type == RoadType::Street ? 0.22f : 0.55f)) continue;
            for (float along : {26.f, 31.f, 36.f}) {
                vec2 at = start + dir * along + right * (e.width * 0.5f + (pave ? 0.7f : 1.3f));
                if (!clear(at, &e)) continue;
                float y = lerpf(w.nodes[e.a].y, w.nodes[e.b].y, s > 0 ? along / len : 1 - along / len) + (pave ? 0.15f : 0.f);
                placeSign(g, at, y, -dir, speedSign(g, mph(e))); nSpeed++; break;
            }
        }
    }
    for (size_t i = 0; i < w.nodes.size(); i++) { // bends out of town: a warning ahead of it, arrows round the outside
        const RoadNode& n = w.nodes[i];
        if (n.bridge || inc[i].size() != 2) continue;
        for (int k = 0; k < 2; k++) {
            int in = inc[i][k], outE = inc[i][1 - k]; const RoadEdge& e = w.edges[in]; if (e.bridge || e.type == RoadType::Dirt || w.edges[outE].bridge) continue;
            vec2 dir = -away(in, (int)i), next = away(outE, (int)i), right(-dir.y, dir.x);
            float bend = std::atan2(dir.x * next.y - dir.y * next.x, glm::dot(dir, next)); if (std::fabs(bend) < 0.2f) continue;
            bool toRight = bend > 0; vec2 outward = glm::normalize(dir - next) * (e.width * 0.5f + 1.2f);
            vec2 at = n.pos + outward; float y = std::max(w.heightAt(at.x, at.y), n.y - 0.3f);
            if (clear(at, nullptr)) { placeSign(g, at, y, -dir, chevronSign(g, toRight)); nCurve++; }
            int from = other(in, (int)i); float len = glm::length(w.nodes[from].pos - n.pos);
            // only before the first bend of a run
            bool first = inc[from].size() != 2;
            if (!first) { int pe = inc[from][0] == in ? inc[from][1] : inc[from][0]; first = std::fabs(glm::dot(-away(pe, from), dir)) > 0.985f; }
            if (!first || len < 14.f) continue;
            vec2 p = n.pos - dir * std::min(len - 6.f, 45.f) + right * (e.width * 0.5f + 1.3f);
            if (clear(p, &e)) { placeSign(g, p, std::max(w.heightAt(p.x, p.y), std::min(n.y, w.nodes[from].y) - 0.3f), -dir, curveSign(g, toRight)); nCurve++; }
        }
    }
    for (size_t i = 0; i < w.nodes.size(); i++) { // where a road leaves land: what lies on the other side
        const RoadNode& n = w.nodes[i];
        if (n.bridge) continue;
        for (int e0 : inc[i]) {
            const RoadEdge& e = w.edges[e0]; if (!e.bridge || (e.drawn && e.tier > 1)) continue;
            int at = (int)i, e1 = e0; float len = 0; bool tube = false;
            for (int guard = 0; guard < 200; guard++) { // along the deck to its other end, keeping straight on
                len += glm::length(w.nodes[other(e1, at)].pos - w.nodes[at].pos); tube |= w.edges[e1].tunnel;
                vec2 going = away(e1, at); at = other(e1, at);
                if (!w.nodes[at].bridge) break;
                int best = -1; float bd = 0.f;
                for (int o : inc[at]) if (o != e1) { float dd = glm::dot(away(o, at), going); if (dd > bd) { bd = dd; best = o; } }
                if (best < 0) break;
                e1 = best;
            }
            District there = w.districtAt(w.nodes[at].pos.x, w.nodes[at].pos.y);
            if (there == District::Ocean) continue;
            vec2 dir = away(e0, (int)i); char far_[32]; snprintf(far_, sizeof far_, "%s %.1f MILE%s", tube ? "TUNNEL" : "BRIDGE", len / 1609.34f, len > 1700.f ? "S" : "");
            float s = std::max(n.size * 0.5f + 3.f, 7.f), el = glm::length(w.nodes[other(e0, (int)i)].pos - n.pos);
            for (vec2 sd = vec2(-dir.y, dir.x) * (e.width * 0.5f + 1.3f); s < 40.f; s += 2.f) // both posts clear of the roads that meet here
                if (!onRoad(g, n.pos + dir * s + sd, 0.8f, &e) && !onRoad(g, n.pos + dir * s - sd, 0.8f, &e)) break;
            vec2 p = n.pos + dir * s; float y = lerpf(n.y, w.nodes[other(e0, (int)i)].y, s / std::max(el, s));
            { const District here = w.districtAt(n.pos.x, n.pos.y); gantry(g, p, y, dir, e.width, upper(districtName(there)), far_, upper(districtName(here)), aheadOf(here)); } nOver++;
            // and a welcome for those coming off it
            vec2 back = -dir, right(-back.y, back.x), q = p + right * (e.width * 0.5f + 4.2f);
            if (town(n.pos) || w.districtAt(n.pos.x, n.pos.y) == District::Keys)
                if (clear(q, &e) && w.heightAt(q.x, q.y) > 0.5f) placeSign(g, q, w.heightAt(q.x, q.y), dir, wordSign(g, "WELCOME TO", upper(districtName(w.districtAt(n.pos.x, n.pos.y))), rgb(0x1c5a8c), SIGN_WHITE));
        }
    }
    if (getenv("BK_SIGNS")) for (auto& row : w.chunks) for (auto& ch : row) for (auto& l : ch.lamps) if (l.sign >= 0) for (auto& [k, id] : g.signIds) if (id == l.sign) LOGI("sign %s %.1f %.1f %.1f %.2f %.2f", k.c_str(), l.pos.x, l.pos.y, l.pos.z, l.arm.x, l.arm.y);
    LOGI("Signs: %d street names, %d speed limits, %d on bends, %d over the road, %zu kinds", nNames, nSpeed, nCurve, nOver, w.signs.size());
}
