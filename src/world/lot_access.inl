// The way in from the road to what people drive to: motels, gas stations, parking lots, workshops, yards. Included by worldgen.cpp.
// Where it goes is worked out by builder/lot_access.h; here the curb is dropped for it, the apron laid, and the sidewalk left open.
// A block's slab is therefore laid last, once it is known where it has to be cut.

constexpr float APRON = 1.5f, FLARE = 1.2f; // how deep into the sidewalk it slopes; how wide the curb takes to come up again on either side

// Asks for an entrance at the first of these places on the edge of a lot from which a road can be reached. way: out of the lot there.
struct Mouth { vec2 at, way; };
const Gen::Entrance* askEntrance(BuildCtx& b, const std::vector<Mouth>& tries, float width, vec3 col = rgb(0x3a3a3c)) {
    Gen& g = b.g; if (g.w.edges.empty()) return nullptr;
    for (auto& m : tries) {
        auto free_ = [&](const builder::access::Cut& c) {
            const vec2 curb = (c.left + c.right) * 0.5f, d = curb - m.at; const float l = glm::length(d); if (l < 0.5f || glm::dot(d / l, m.way) < 0.97f) return false; // square to the edge, and not across the lot itself
            for (auto& o : g.entrances) if (glm::length((o.cut.left + o.cut.right) * 0.5f - curb) < (o.cut.width + c.width) * 0.5f + 2.f * FLARE + 2.f) return false;
            const vec2 mid = (b.imn + b.imx) * 0.5f, h = (b.imx - b.imn) * 0.5f + 4.f, p = glm::abs(curb - mid); if (std::fabs(std::min(h.x - p.x, h.y - p.y)) > 1.5f) return false; // the road beside this block, not one beyond it
            return true; };
        const auto cuts = builder::access::generate(g.w, {{(unsigned)g.entrances.size(), m.at, b.y, width}}, free_);
        if (!cuts.empty()) { g.entrances.push_back({cuts[0], b.y, col}); return &g.entrances.back(); }
    }
    return nullptr;
}

// Is there anything solid between the lot and the curb?
bool entranceBlocked(Gen& g, const Gen::Entrance& e) {
    const vec2 curb = (e.cut.left + e.cut.right) * 0.5f, a = e.cut.spline[3], d = curb - a; const float l = glm::length(d); const vec2 u = d / l, s(-u.y, u.x); const vec2 c = (a + curb) * 0.5f;
    for (int dz = -1; dz <= 1; dz++) for (int dx = -1; dx <= 1; dx++) { const vec2 q = c + vec2(dx, dz) * 30.f; ChunkData& ch = g.chunk(q); if ((dx || dz) && &ch == &g.chunk(c)) continue;
        for (auto& b : ch.boxes) { if (b.post || b.half.y < 0.2f || b.center.y + b.half.y < e.y + 0.4f || b.center.y - b.half.y > e.y + 3.2f) continue;
            const vec3 X = b.rot * vec3(b.half.x, 0, 0), Z = b.rot * vec3(0, 0, b.half.z); const vec2 r(b.center.x - c.x, b.center.z - c.y); auto ext = [&](vec2 n) { return std::fabs(X.x * n.x + X.z * n.y) + std::fabs(Z.x * n.x + Z.z * n.y); };
            if (std::fabs(glm::dot(r, u)) < l * 0.5f - 0.35f + ext(u) && std::fabs(glm::dot(r, s)) < e.cut.width * 0.5f - 0.3f + ext(s)) return true; } }
    return false;
}

void slabPiece(ChunkData& ch, vec2 a, vec2 z, float y) {
    if (z.x - a.x < 0.01f || z.y - a.y < 0.01f) return; const vec3 c((a.x + z.x) * 0.5f, y + 0.075f, (a.y + z.y) * 0.5f), h((z.x - a.x) * 0.5f, 0.075f, (z.y - a.y) * 0.5f);
    ch.main.addBoxSides(c, h, rgb(0xb0aca4), MatParams(MAT_DEFAULT), rgb(0xc8c4bc), MatParams(MAT_SIDEWALK)); ch.boxes.push_back({c, h});
    ch.farMesh.addQuad(vec3(a.x, y + 0.15f, z.y), vec3(z.x, y + 0.15f, z.y), vec3(z.x, y + 0.15f, a.y), vec3(a.x, y + 0.15f, a.y), rgb(0xc8c4bc), MatParams(MAT_SIDEWALK));
}

void layEntrances(Gen& g) {
    const size_t asked = g.entrances.size(); std::erase_if(g.entrances, [&](auto& e) { return entranceBlocked(g, e); });
    std::vector<uint8_t> dropped(g.entrances.size(), 0);
    for (auto& s : g.slabs) {
        std::vector<std::pair<float, float>> open[4]; // along each edge: z at mn.x, z at mx.x, x at mn.y, x at mx.y
        for (size_t i = 0; i < g.entrances.size(); i++) { const auto& e = g.entrances[i]; const vec2 m = (e.cut.left + e.cut.right) * 0.5f, a = e.cut.spline[3]; if (dropped[i] || a.x < s.mn.x || a.x > s.mx.x || a.y < s.mn.y || a.y > s.mx.y) continue;
            const float off[4] = {std::fabs(m.x - s.mn.x), std::fabs(m.x - s.mx.x), std::fabs(m.y - s.mn.y), std::fabs(m.y - s.mx.y)}; int k = 0; for (int j = 1; j < 4; j++) if (off[j] < off[k]) k = j; if (off[k] > 1.5f) continue;
            const float at = k < 2 ? m.y : m.x, w = e.cut.width * 0.5f + FLARE; if (at - w < (k < 2 ? s.mn.y : s.mn.x) + APRON || at + w > (k < 2 ? s.mx.y : s.mx.x) - APRON) continue; open[k].push_back({at - w, at + w}); dropped[i] = 1; }
        if (open[0].empty() && open[1].empty() && open[2].empty() && open[3].empty()) { slabPiece(*s.c, s.mn, s.mx, s.y); continue; }
        slabPiece(*s.c, s.mn + APRON, s.mx - APRON, s.y);
        for (int k = 0; k < 4; k++) { auto& o = open[k]; std::sort(o.begin(), o.end()); const bool onX = k < 2; float from = onX ? s.mn.y : s.mn.x + APRON; const float end = onX ? s.mx.y : s.mx.x - APRON; // the two along z have the corners
            auto piece = [&](float p, float q) { const float e0 = k == 0 ? s.mn.x : k == 1 ? s.mx.x - APRON : k == 2 ? s.mn.y : s.mx.y - APRON; if (onX) slabPiece(*s.c, {e0, p}, {e0 + APRON, q}, s.y); else slabPiece(*s.c, {p, e0}, {q, e0 + APRON}, s.y); };
            for (auto& [p, q] : o) { piece(from, p); from = q; } piece(from, end); }
    }
    const MatParams tar(MAT_ROAD, 0, 3, 0), stone; int cut = 0;
    for (size_t i = 0; i < g.entrances.size(); i++) { // the apron; where the curb could not be cut (a block that a boulevard runs through) a ramp leads up to it instead
        const auto& e = g.entrances[i]; const vec2 m = (e.cut.left + e.cut.right) * 0.5f, a = e.cut.spline[3]; const float l = glm::length(m - a), w = e.cut.width * 0.5f; const vec2 u = (m - a) / l, r(-u.y, u.x); ChunkData& ch = g.chunk(m); cut += dropped[i];
        const float top = e.y + 0.163f, low = e.y + 0.052f, in = dropped[i] ? l - APRON : l, out = dropped[i] ? l + 0.25f : l + 1.15f;
        auto at = [&](float along, float side, float h) { const vec2 p = a + u * along + r * side; return vec3(p.x, h, p.y); };
        auto quad = [&](vec3 A, vec3 B, vec3 C, vec3 D, vec3 col, MatParams mat) { if (glm::cross(B - A, C - A).y < 0) std::swap(B, D); ch.main.addQuad(A, B, C, D, col, mat); };
        quad(at(-0.3f, -w, top), at(-0.3f, w, top), at(in, w, top), at(in, -w, top), e.col, tar); quad(at(in, -w, top), at(in, w, top), at(out, w, low), at(out, -w, low), e.col * 1.15f, tar);
        ch.farMesh.addQuad(at(-0.3f, -w, top + 0.02f), at(-0.3f, w, top + 0.02f), at(out, w, top + 0.02f), at(out, -w, top + 0.02f), e.col, tar);
        for (float s : {-1.f, 1.f}) { const float f = w + (dropped[i] ? FLARE : 0.5f); const vec3 A = at(in, s * w, top - 0.008f), B = at(in, s * f, e.y + 0.149f), C = at(dropped[i] ? l : out, s * f, dropped[i] ? e.y + 0.149f : low - 0.03f), D = at(dropped[i] ? l : out, s * w, low - (dropped[i] ? 0.f : 0.f)); quad(A, B, C, D, rgb(0xb8b2a6), stone); }
        const float run = out - in, fall = top - low, half = std::sqrt(run * run + fall * fall) * 0.5f; const quat turn = glm::angleAxis(std::atan2(u.x, u.y), vec3(0, 1, 0)) * glm::angleAxis(std::atan2(fall, run), vec3(1, 0, 0)); const vec3 n = turn * vec3(0, 1, 0);
        ch.boxes.push_back({at((in + out) * 0.5f, 0, (top + low) * 0.5f) - n * 0.09f, vec3(w + FLARE, 0.08f, half), turn});
    }
    if (getenv("BK_GARAGE_CLEAR")) for (size_t i = 0; i < g.entrances.size(); i++) { const auto& c = g.entrances[i].cut; LOGI("entrance %d at %.0f,%.0f to %.0f,%.0f cut %d", (int)i, (c.left.x + c.right.x) * 0.5f, (c.left.y + c.right.y) * 0.5f, c.spline[3].x, c.spline[3].y, dropped[i]); }
    LOGI("Entrances from the road: %d, %d of them with the curb cut, %d had no room", (int)g.entrances.size(), cut, int(asked - g.entrances.size()));
}
