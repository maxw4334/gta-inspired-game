// Edits of the map inside the generator, included by worldgen.cpp: see edits.h.

// ---- things that can be taken away one by one
struct Mark { // how far everything had got round here
    struct Of { ChunkData* c; size_t n[20]; vec3 mn[7], mx[7]; }; std::vector<Of> at; size_t foot, yards, pools, parking, chargers, ways;
    Mark(Gen& g, vec2 p) : foot(g.footprints.size()), yards(g.yards.size()), pools(g.w.pools.size()), parking(g.w.parking.size()), chargers(g.w.chargers.size()), ways(g.entrances.size()) {
        const int cx = std::clamp((int)((p.x - HM_ORIGIN) / CHUNK_SIZE), 0, CHUNKS - 1), cz = std::clamp((int)((p.y - HM_ORIGIN) / CHUNK_SIZE), 0, CHUNKS - 1);
        for (int z = std::max(0, cz - 1); z <= std::min(CHUNKS - 1, cz + 1); z++) for (int x = std::max(0, cx - 1); x <= std::min(CHUNKS - 1, cx + 1); x++) {
            ChunkData& c = g.w.chunks[z][x]; Of o{&c, {}, {}, {}}; int k = 0; for (auto* m : {&c.main, &c.farMesh, &c.detail, &c.front, &c.trim, &c.fence[0], &c.fence[1]}) { o.mn[k / 2] = m->bmin; o.mx[k / 2] = m->bmax; o.n[k++] = m->verts.size(); o.n[k++] = m->idx.size(); }
            o.n[14] = c.boxes.size(); o.n[15] = c.lamps.size(); o.n[16] = c.plants.size(); o.n[17] = c.lawns.size(); o.n[18] = c.bays.size(); at.push_back(o); }
    }
    float top(float y) const { for (auto& o : at) for (size_t i = o.n[14]; i < o.c->boxes.size(); i++) y = std::max(y, o.c->boxes[i].center.y + o.c->boxes[i].half.y); return y; }
    void back(Gen& g) const {
        for (auto& o : at) { int k = 0; for (auto* m : {&o.c->main, &o.c->farMesh, &o.c->detail, &o.c->front, &o.c->trim, &o.c->fence[0], &o.c->fence[1]}) { m->bmin = o.mn[k / 2]; m->bmax = o.mx[k / 2]; m->verts.resize(o.n[k++]); m->idx.resize(o.n[k++]); }
            o.c->boxes.resize(o.n[14]); o.c->lamps.resize(o.n[15]); o.c->plants.resize(o.n[16]); o.c->lawns.resize(o.n[17]); o.c->bays.resize(o.n[18]); }
        g.footprints.resize(foot); g.yards.resize(yards); g.w.pools.resize(pools); g.w.parking.resize(parking); g.w.chargers.resize(chargers); g.entrances.erase(g.entrances.begin() + std::min(ways, g.entrances.size()), g.entrances.end());
    }
};
// How near the middle line of a drawn road comes to this rectangle, less half the road (under 0: it runs through).
float drawnRoom(const Gen& g, vec2 a, vec2 z, bool levelOnly) {
    float best = 1e9f; if (!g.drawn) return best; const vec2 c = (a + z) * 0.5f, h = (z - a) * 0.5f;
    for (auto& e : g.w.edges) { if (!e.drawn || (levelOnly && e.bridge)) continue; const vec2 p = g.w.nodes[e.a].pos, d = g.w.nodes[e.b].pos - p; const float len = glm::length(d);
        if (glm::length((p + d * 0.5f) - c) > len * 0.5f + glm::length(h) + 40.f) continue;
        float from = 0, to = len; if (levelOnly && !g.coupled.empty()) { if (const auto* c = g.seam(e.a, e)) from = c->back; if (const auto* c = g.seam(e.b, e)) to = len - c->back; } // the junction itself is asked about apart: onApron
        for (float s = from; s <= to + 0.01f; s += std::max(1.f, len / std::ceil(len / 2.f))) { const vec2 q = glm::max(glm::abs(p + d * (s / std::max(len, 0.01f)) - c) - h, vec2(0)); best = std::min(best, glm::length(q) - e.width * 0.5f); } }
    return best;
}
bool isGone(const Gen& g, MapEdits::Gone::What what, vec2 at, float near_) { if (g.edits) for (auto& o : g.edits->gone) if (o.what == what && glm::length(o.at - at) < near_) return true; return false; }

// Builds one lot and writes it down; or leaves the ground bare, if it has been taken away or a drawn road needs the room. The
// building is made in any case, and unmade: whatever is drawn at random after it stays as it was.
bool onApron(const Gen& g, vec2 p);
int fillOf(const Gen& g, vec2 key); void layGround(Gen& g, vec2 a, vec2 z, float y, int kind);
float areaOff(const MapEdits::Area& o, vec2 p); void layPolygon(Gen& g, const MapEdits::Area& o, float y); void upgradeRoads(Gen& g);
bool inArea(const Gen& g, vec2 a, vec2 z) { if (g.edits) for (auto& o : g.edits->areas) if (a.x < o.mx.x - 0.5f && z.x > o.mn.x + 0.5f && a.y < o.mx.y - 0.5f && z.y > o.mn.y + 0.5f) { if (o.ring.empty()) return true; for (auto& p : o.ring) if (p.x > a.x && p.x < z.x && p.y > a.y && p.y < z.y) return true; for (int i = 0; i <= 6; i++) for (int k = 0; k <= 6; k++) if (areaOff(o, {lerpf(a.x, z.x, i / 6.f), lerpf(a.y, z.y, k / 6.f)}) < -0.5f) return true; } return false; }
template <class F> void unit(Gen& g, vec2 a, vec2 z, float y, const char* what, bool fixed, F&& build, bool lawn) {
    const Mark m(g, (a + z) * 0.5f); build(); const vec2 c = (a + z) * 0.5f, h = (z - a) * 0.5f; const float top = std::max(m.top(y), y + 1.f);
    WorldData::Lot l{vec3(c.x, (y + top) * 0.5f, c.y), vec3(h.x, (top - y) * 0.5f, h.y), what, fixed, false, g.lotKey ? *g.lotKey : c};
    if (!fixed && (isGone(g, MapEdits::Gone::Building, l.key, 1.f) || drawnRoom(g, a, z) < 1.5f || inArea(g, a, z))) {
        m.back(g); l.gone = true; l.center.y = y + 0.5f; l.half.y = 0.5f;
        if (const int k = fillOf(g, l.key); k >= 0 && !inArea(g, a, z)) layGround(g, a, z, y, k);
        else if (lawn) { ChunkData& ch = g.chunk(c); auto grass = [&](vec2 p, vec2 q, float up) { for (auto* b : {&ch.main, &ch.farMesh}) b->addQuad(vec3(p.x, up, q.y), vec3(q.x, up, q.y), vec3(q.x, up, p.y), vec3(p.x, up, p.y), rgb(0x5d7a3a), MatParams(MAT_TERRAIN)); ch.lawns.push_back({p, q, up}); };
            if (drawnRoom(g, a, z) > 3.4f) grass(a, z, y + 0.17f);
            else for (float x = a.x; x < z.x - 0.01f; x += 1.f) { const float x1 = std::min(z.x, x + 1.f); float from = 0; bool open = false; for (float t = a.y; ; t += 1.f) { const float t1 = std::min(z.y, t + 1.f); const bool ok = t < z.y - 0.01f && drawnRoom(g, {x, t}, {x1, t1}) > 1.f && !onApron(g, {(x + x1) * 0.5f, (t + t1) * 0.5f}); if (ok && !open) { open = true; from = t; } else if (!ok && open) { grass({x, from}, {x1, std::min(t, z.y)}, y + 0.156f); open = false; } if (t >= z.y - 0.01f) break; } } } // runs in under the sidewalk of the road, which gives it its edge
    }
    g.w.lots.push_back(l);
}

// ---- roads
int splitEdge(Gen& g, int ei, vec2 at) { // a junction in the middle of a road: the new node
    WorldData& w = g.w; const RoadEdge e = w.edges[ei]; const RoadNode A = w.nodes[e.a], B = w.nodes[e.b]; const float t = saturate(glm::dot(at - A.pos, B.pos - A.pos) / std::max(glm::dot(B.pos - A.pos, B.pos - A.pos), 0.01f));
    RoadNode n; n.pos = glm::mix(A.pos, B.pos, t); n.y = lerpf(A.y, B.y, t); n.size = e.width; n.degree = 2; n.bridge = e.bridge; n.through = e.boulevard; w.nodes.push_back(n); const int id = (int)w.nodes.size() - 1;
    RoadEdge f = e; w.edges[ei].b = id; f.a = id; f.run = e.run + glm::length(n.pos - A.pos); w.edges.push_back(f); return id;
}
void takeRoads(Gen& g) {
    WorldData& w = g.w; if (!g.edits) return; int n = 0;
    for (size_t i = w.edges.size(); i-- > 0;) { const RoadEdge e = w.edges[i]; if (e.tunnel || e.hung) continue; const vec2 m = (w.nodes[e.a].pos + w.nodes[e.b].pos) * 0.5f; if (!isGone(g, MapEdits::Gone::Road, m, 1.5f)) continue;
        w.edges.erase(w.edges.begin() + i); n++; for (int k : {e.a, e.b}) { w.nodes[k].degree--; std::erase_if(g.squares, [&](auto& s) { return w.nodes[k].degree <= 0 && glm::length(s.b - w.nodes[k].pos) < 1.f; }); } }
    if (!n) return; for (auto& q : w.nodes) q.size = 0; for (auto& e : w.edges) for (int k : {e.a, e.b}) w.nodes[k].size = std::max(w.nodes[k].size, e.width); LOGI("Edits: %d stretches of road taken away", n);
}
struct Stop { vec2 p; float y; int node = -1; bool deck = false; };
// Is it a bridge there, or a road on a bank? Over a dip or a shallow the ground is brought up to it: only real water, or real height, asks for a deck.
bool hangs(float y, float land) { return y - land > 1.3f && (land < -0.9f || y - land > 3.2f); }
// The end of a bridge that leads nowhere (what lay beyond it is gone) is not a wall to build up to: it comes down, or goes up, to
// lie on an even line between the deck behind it and wherever the new road is going.
void fitEnds(Gen& g, std::vector<Stop>& s, float slope) {
    WorldData& w = g.w; for (int end = 0; end < 2; end++) { Stop& q = end ? s.back() : s.front(); if (q.node < 0) continue; RoadNode& n = w.nodes[q.node]; if (!n.bridge || n.degree != 1) continue; int behind = -1; for (auto& e : w.edges) if (!e.hung && !e.tunnel && (e.a == q.node || e.b == q.node)) behind = e.a == q.node ? e.b : e.a; if (behind < 0) continue;
        float run = 0, far_ = 0, to = q.y; vec2 last = q.p; for (size_t k = 1; k < s.size(); k++) { const Stop& o = s[end ? s.size() - 1 - k : k]; run += glm::length(o.p - last); last = o.p; far_ = run; to = o.y; if (o.node >= 0 || o.y - w.heightAt(o.p.x, o.p.y) < 1.3f) break; } if (far_ < 1.f) continue; // to the shore, or the road it joins
        const float back = glm::length(n.pos - w.nodes[behind].pos), from = w.nodes[behind].y; float y = lerpf(from, to, back / (back + far_)); y = std::max(y, w.heightAt(n.pos.x, n.pos.y) + 0.3f); if (std::fabs(y - n.y) < 0.05f) continue; n.y = q.y = y; n.bridge = q.deck = hangs(y, w.heightAt(n.pos.x, n.pos.y)); }
    // and what is not tied down follows
    for (int pass = 0; pass < 3; pass++) { for (size_t i = 1; i < s.size(); i++) if (s[i].node < 0) s[i].y = clampf(s[i].y, s[i - 1].y - slope * glm::length(s[i].p - s[i - 1].p), s[i - 1].y + slope * glm::length(s[i].p - s[i - 1].p)); for (size_t i = s.size() - 1; i-- > 0;) if (s[i].node < 0) s[i].y = clampf(s[i].y, s[i + 1].y - slope * glm::length(s[i].p - s[i + 1].p), s[i + 1].y + slope * glm::length(s[i].p - s[i + 1].p)); }
    for (auto& q : s) if (q.node < 0) q.y = std::max(q.y, std::max(w.heightAt(q.p.x, q.p.y), 1.1f));
}
// A bridge climbs and comes down in a curve, not in corners: laid out finer, and rounded off, beginning at the slope of the road it goes on from.
void softenGrade(Gen& g, std::vector<Stop>& s) {
    WorldData& w = g.w; bool any = false; for (auto& q : s) any |= q.deck; if (!any || s.size() < 2) return; std::vector<Stop> f{s[0]};
    for (size_t i = 0; i + 1 < s.size(); i++) { const int n = std::max(1, (int)std::ceil(glm::length(s[i + 1].p - s[i].p) / 13.f)); for (int k = 1; k <= n; k++) { if (k == n) { f.push_back(s[i + 1]); break; } const float t = (float)k / n; Stop m; m.p = glm::mix(s[i].p, s[i + 1].p, t); m.y = lerpf(s[i].y, s[i + 1].y, t); f.push_back(m); } } if (f.size() < 4) return;
    for (int end = 0; end < 2; end++) { const size_t a = end ? f.size() - 1 : 0, b = end ? a - 1 : 1; if (f[a].node < 0) continue; const RoadNode& n = w.nodes[f[a].node]; const vec2 on = glm::normalize(f[b].p - f[a].p + vec2(1e-4f, 0)); float grade = 0, best = 0.6f; for (auto& e : w.edges) if (e.a == f[a].node || e.b == f[a].node) { const RoadNode& o = w.nodes[e.a == f[a].node ? e.b : e.a]; const vec2 d = n.pos - o.pos; const float l = std::max(glm::length(d), 1.f), c = glm::dot(d / l, on); if (c > best) { best = c; grade = (n.y - o.y) / l; } } const float l = glm::length(f[b].p - f[a].p); f[b].y = lerpf(f[b].y, f[a].y + grade * l, 0.65f); }
    for (int pass = 0; pass < 10; pass++) { const std::vector<Stop> o = f; for (size_t i = 1; i + 1 < f.size(); i++) if (f[i].node < 0) f[i].y = (o[i - 1].y + 2 * o[i].y + o[i + 1].y) * 0.25f; }
    for (auto& q : f) if (q.node < 0) { const float land = w.heightAt(q.p.x, q.p.y); q.y = std::max(q.y, land < -1.2f ? 1.8f : std::max(land, 1.1f)); q.deck = hangs(q.y, land); }
    // no deck for a few metres, and no road for a few metres between two of them
    for (int want = 1; want >= 0; want--) for (size_t i = 0; i < f.size();) { if (f[i].deck != (want == 0)) { i++; continue; } size_t j = i; float len = 0, deep = 0; while (j < f.size() && f[j].deck == (want == 0)) { deep = std::max(deep, f[j].y - w.heightAt(f[j].p.x, f[j].p.y)); if (j > i) len += glm::length(f[j].p - f[j - 1].p); j++; } bool tied = i == 0 || j == f.size(); for (size_t k = i; k < j; k++) tied |= f[k].node >= 0; if (!tied && len < (want ? 40.f : 16.f) && (want || deep < 3.2f)) for (size_t k = i; k < j; k++) f[k].deck = want == 1; i = j; }
    s = f;
}
// Heights set by hand; the free stretches beside them follow, so that nothing gets steeper than one in nine.
void setLevels(Gen& g) {
    if (!g.edits || g.edits->levels.empty()) return; WorldData& w = g.w;
    for (auto& o : g.edits->levels) { bool there = false; for (auto& n : w.nodes) there |= n.degree > 0 && glm::length(n.pos - o.at) < 2.5f; if (there) continue; for (size_t k = 0; k < w.edges.size(); k++) { const RoadEdge& e = w.edges[k]; if (e.hung || e.tunnel || e.ring || !(e.bridge || e.drawn)) continue; const vec2 A = w.nodes[e.a].pos, d = w.nodes[e.b].pos - A; const float l = glm::length(d), t = glm::dot(o.at - A, d) / std::max(l * l, 0.01f); if (t * l > 8 && (1 - t) * l > 8 && glm::length(A + d * t - o.at) < 2.5f) { splitEdge(g, (int)k, o.at); break; } } } // the point it was set at may have been smoothed away since
    std::vector<uint8_t> held(w.nodes.size(), 0); int n_ = 0; for (auto& o : g.edits->levels) for (size_t i = 0; i < w.nodes.size(); i++) if (w.nodes[i].degree > 0 && !w.nodes[i].ring && glm::length(w.nodes[i].pos - o.at) < 2.5f) { auto& n = w.nodes[i]; n.y = std::max(o.y, std::max(w.heightAt(n.pos.x, n.pos.y) + 0.1f, 1.1f)); held[i] = 1; n_++; } if (!n_) return;
    for (auto& e : w.edges) if (e.hung || e.tunnel) held[e.a] = held[e.b] = 2; auto loose = [&](int i) { return !held[i] && w.nodes[i].bridge && !w.nodes[i].ring; }; for (int pass = 0; pass < 60; pass++) for (auto& e : w.edges) { if (e.hung || e.tunnel) continue; const float most = 0.11f * glm::length(w.nodes[e.a].pos - w.nodes[e.b].pos), d = w.nodes[e.b].y - w.nodes[e.a].y; if (std::fabs(d) <= most) continue; const float over = d > 0 ? d - most : d + most; const bool A = loose(e.a), B = loose(e.b); if (A && B) { w.nodes[e.a].y += over * 0.5f; w.nodes[e.b].y -= over * 0.5f; } else if (A) w.nodes[e.a].y += over; else if (B) w.nodes[e.b].y -= over; }
    for (size_t i = 0; i < w.nodes.size(); i++) { auto& n = w.nodes[i]; if (held[i] != 1 && !loose((int)i)) continue; const float land = w.heightAt(n.pos.x, n.pos.y); n.y = std::max(n.y, std::max(land + 0.1f, 1.1f)); n.bridge = n.y - land > 1.3f; } for (auto& e : w.edges) if (!e.hung && !e.tunnel && (held[e.a] == 1 || held[e.b] == 1 || e.bridge)) e.bridge = w.nodes[e.a].bridge || w.nodes[e.b].bridge;
}
int splitEdge(Gen& g, int ei, vec2 at);
// Where a bridge changes its slope it does so over some length: a crest or a dip, not a corner.
void roundCrests(Gen& g) {
    WorldData& w = g.w; const size_t many = w.nodes.size(); for (size_t i = 0; i < many; i++) {
        if (!w.nodes[i].bridge || w.nodes[i].degree != 2 || w.nodes[i].ring || w.nodes[i].eased) continue; int e[2], n = 0; bool fine = true; for (size_t k = 0; k < w.edges.size(); k++) if (w.edges[k].a == (int)i || w.edges[k].b == (int)i) { if (n < 2) e[n] = (int)k; n++; fine &= !w.edges[k].hung && !w.edges[k].tunnel && !w.edges[k].ring && !w.edges[k].boulevard; } if (n != 2 || !fine) continue;
        const vec2 P = w.nodes[i].pos; const float y = w.nodes[i].y; vec2 dir[2]; float len[2], up[2]; for (int k = 0; k < 2; k++) { const RoadNode& o = w.nodes[w.edges[e[k]].a == (int)i ? w.edges[e[k]].b : w.edges[e[k]].a]; len[k] = glm::length(o.pos - P); dir[k] = (o.pos - P) / std::max(len[k], 0.1f); up[k] = (o.y - y) / std::max(len[k], 0.1f); }
        const float bend = up[0] + up[1]; if (std::fabs(bend) < 0.025f) continue; const float L = std::min({std::max(26.f, std::fabs(bend) * 260.f), len[0] * 0.45f, len[1] * 0.45f, 60.f}); if (L < 15.f) continue; // both slopes seen from here: their sum is the corner between them
        const int parts = std::max(2, (int)std::lround(L / 12.f)); auto at = [&](float x, int k) { return y + up[k] * x + bend * (L - x) * (L - x) / (4 * L); };
        for (int k = 0; k < 2; k++) for (int j = parts; j >= 1; j--) { const float x = L * j / parts; int on = -1; for (size_t q = 0; q < w.edges.size() && on < 0; q++) if (w.edges[q].a == (int)i || w.edges[q].b == (int)i) { const vec2 o = w.nodes[w.edges[q].a == (int)i ? w.edges[q].b : w.edges[q].a].pos - P; if (glm::dot(o, dir[k]) > 0.99f * glm::length(o)) on = (int)q; } if (on < 0) break; const int m = splitEdge(g, on, P + dir[k] * x); w.nodes[m].y = at(x, k); w.nodes[m].eased = true; }
        w.nodes[i].y = at(0, 0); }
}
inline vec2 flat2(vec3 p) { return {p.x, p.z}; }
void drawRoad(Gen& g, const MapEdits::Road& R) {
    WorldData& w = g.w; const RoadKind* K = roadKind(R.kind); if (!K || R.points.size() < 2) return; 
    // A hand that stops leaves points on top of each other: those, and any that turn back on the way there, are left out.
    std::vector<vec3> pts = R.points; { const vec2 last(pts.back().x, pts.back().z); auto flat = [](vec3 p) { return vec2(p.x, p.z); };
        for (size_t i = 1; i + 1 < pts.size();) { const vec2 a = flat(pts[i - 1]), b = flat(pts[i]), c = flat(pts[i + 1]); const float ab = glm::length(b - a), bc = glm::length(c - b); const bool back = glm::dot(b - a, c - b) < -0.1f * ab * bc; if (ab < 6.f || glm::length(b - last) < 6.f || (back && std::min(ab, bc) < 20.f)) pts.erase(pts.begin() + i); else i++; } }
        // A line drawn freehand has the tremble of the hand in it: eased out, without leaving the line by more than a couple of metres.
    if (pts.size() > 6) { const std::vector<vec3> was = pts; for (int pass = 0; pass < 12; pass++) { const std::vector<vec3> o = pts; for (size_t i = 1; i + 1 < pts.size(); i++) { vec2 q = (flat2(o[i - 1]) + flat2(o[i]) * 2.f + flat2(o[i + 1])) * 0.25f, off = q - flat2(was[i]); if (const float l = glm::length(off); l > 2.5f) q = flat2(was[i]) + off * (2.5f / l); pts[i].x = q.x; pts[i].z = q.y; } } }
    const int N = (int)pts.size(); constexpr float SLOPE = 0.10f, APART = 2.4f;
    std::vector<Stop> s(N); for (int i = 0; i < N; i++) { const vec2 p(pts[i].x, pts[i].z); const float land = w.heightAt(p.x, p.y); s[i] = {p, std::max(land, 0.f) + std::max(0.f, pts[i].y), -1, false}; if (land < 0.5f) s[i].y = std::max(s[i].y, land < -1.2f ? 5.f : 2.2f); else s[i].y = std::max(s[i].y, 1.1f); }
    // its ends take hold of what is there
    auto hold = [&](Stop& q) {
        int best = -1; float bd = 1e9f; for (size_t i = 0; i < w.nodes.size(); i++) { auto& n = w.nodes[i]; if (n.degree <= 0) continue; const float d = glm::length(n.pos - q.p); if (d < std::max(9.f, n.size * 0.5f + 5.f) && d < bd && std::fabs(n.y - q.y) < 4.f) { bd = d; best = (int)i; } }
        if (best < 0) { int on = -1; bd = 1e9f; vec2 at(0); for (size_t i = 0; i < w.edges.size(); i++) { auto& e = w.edges[i]; if (e.tunnel || e.hung) continue; const vec2 a = w.nodes[e.a].pos, d = w.nodes[e.b].pos - a; const float t = saturate(glm::dot(q.p - a, d) / std::max(glm::dot(d, d), 0.01f)), l = glm::length(a + d * t - q.p); if (l < e.width * 0.5f + 5.f && l < bd && std::fabs(lerpf(w.nodes[e.a].y, w.nodes[e.b].y, t) - q.y) < 4.f) { bd = l; on = (int)i; at = a + d * t; } }
            if (on >= 0) { const RoadEdge e = w.edges[on]; for (int k : {e.a, e.b}) if (glm::length(w.nodes[k].pos - at) < (w.nodes[k].degree > 2 ? 24.f : 14.f)) best = k; if (best < 0) best = splitEdge(g, on, at); } }
        if (best >= 0) { q.node = best; q.p = w.nodes[best].pos; q.y = w.nodes[best].y; q.deck = w.nodes[best].bridge; }
    };
    hold(s[0]); hold(s[N - 1]); if (N == 2 && s[0].node >= 0 && s[0].node == s[1].node) return;
    // Over water it goes from shore to shore in one even line, unless somebody asked for more height, or the water needs it.
    for (int i = 0; i < N; i++) { auto tied = [&](int k) { return s[k].node >= 0 || w.heightAt(s[k].p.x, s[k].p.y) >= 0.5f; }; if (tied(i)) continue; int a = i, b = i; float da = 0, db = 0; while (a > 0 && !tied(a)) { da += glm::length(s[a].p - s[a - 1].p); a--; } while (b + 1 < N && !tied(b)) { db += glm::length(s[b + 1].p - s[b].p); b++; } if (!tied(a) || !tied(b) || da + db < 1) continue; s[i].y = std::max(s[i].y, lerpf(s[a].y, s[b].y, da / (da + db)) + std::max(0.f, pts[i].y)); }
    // no steeper than a tenth: up early for what lies ahead, and never off the ends
    for (int pass = 0; pass < 2; pass++) { for (int i = 1; i < N; i++) if (s[i].node < 0) s[i].y = std::max(s[i].y, s[i - 1].y - SLOPE * glm::length(s[i].p - s[i - 1].p)); for (int i = N - 2; i >= 0; i--) if (s[i].node < 0) s[i].y = std::max(s[i].y, s[i + 1].y - SLOPE * glm::length(s[i].p - s[i + 1].p)); }
    for (int end : {0, N - 1}) if (s[end].node >= 0) { float d = 0; for (int k = 1; k < N; k++) { const int i = end ? N - 1 - k : k, j = end ? i + 1 : i - 1; d += glm::length(s[i].p - s[j].p); if (s[i].node < 0) s[i].y = std::min(s[i].y, s[end].y + SLOPE * d); } }
    fitEnds(g, s, SLOPE);
    for (auto& q : s) if (q.node < 0) q.deck = hangs(q.y, w.heightAt(q.p.x, q.p.y));
    softenGrade(g, s);
    // Where a bridge comes ashore it is a road again: railings no further than the water's edge needs them.
    for (size_t i = 0; i + 1 < s.size(); i++) { if (s[i].deck == s[i + 1].deck) continue; const Stop A = s[i], B = s[i + 1]; const float len = glm::length(B.p - A.p); if (len < 34.f) continue; float at = -1;
        for (float d = 14.f; d < len - 14.f; d += 2.f) { const float t = (A.deck ? d : len - d) / len; const vec2 p = glm::mix(A.p, B.p, t); const float up = lerpf(A.y, B.y, t) - w.heightAt(p.x, p.y); if (up > 1.1f) at = -1; else if (at < 0) at = t; }
        if (at < 0) continue; Stop m; m.p = glm::mix(A.p, B.p, at); m.y = lerpf(A.y, B.y, at); m.deck = false; s.insert(s.begin() + i + 1, m); i++; }
    // what it meets on the way
    std::vector<Stop> way{s[0]};
    for (int i = 0; i + 1 < (int)s.size(); i++) {
        const vec2 P = s[i].p, Q = s[i + 1].p, d = Q - P; struct Hit { float t; Stop s; }; std::vector<Hit> hits; const size_t many = w.edges.size();
        for (size_t k = 0; k < many; k++) { const RoadEdge e = w.edges[k]; if (e.tunnel || e.hung) continue; bool own = false; for (int n : {e.a, e.b}) own |= n == s[i].node || n == s[i + 1].node; if (own) continue; const vec2 a = w.nodes[e.a].pos, r = w.nodes[e.b].pos - a; const float den = d.x * r.y - d.y * r.x; if (std::fabs(den) < 1e-4f) continue;
            const vec2 ap = a - P; const float t = (ap.x * r.y - ap.y * r.x) / den, u = (ap.x * d.y - ap.y * d.x) / den; if (t < 0 || t > 1 || u < 0 || u > 1) continue; const float mine = lerpf(s[i].y, s[i + 1].y, t), theirs = lerpf(w.nodes[e.a].y, w.nodes[e.b].y, u); if (std::fabs(mine - theirs) > APART) continue; // over or under it
            int n = -1; const float len = glm::length(r); if (u * len < (w.nodes[e.a].degree > 2 ? 24.f : 14.f)) n = e.a; else if ((1 - u) * len < (w.nodes[e.b].degree > 2 ? 24.f : 14.f)) n = e.b; else n = splitEdge(g, (int)k, a + r * u); hits.push_back({t, {w.nodes[n].pos, w.nodes[n].y, n, w.nodes[n].bridge}}); }
        std::sort(hits.begin(), hits.end(), [](auto& a, auto& b) { return a.t < b.t; }); for (auto& h : hits) if (way.back().node != h.s.node) way.push_back(h.s); way.push_back(s[i + 1]);
    }
    // Plain points within what a junction needs for its corners go: the sharper the angle, the more. Then straight runs become one piece.
    auto needs = [&](int node, vec2 to) { const vec2 u = glm::normalize(to - w.nodes[node].pos + vec2(1e-4f, 0)); const float hw = K->width * 0.5f; float most = 10.f; for (auto& e : w.edges) if (e.a == node || e.b == node) { const vec2 v = glm::normalize(w.nodes[e.a == node ? e.b : e.a].pos - w.nodes[node].pos + vec2(1e-4f, 0)); const float c = glm::dot(u, v), sn = std::fabs(u.x * v.y - u.y * v.x); if (sn > 0.2f) most = std::max(most, (e.width * 0.5f + hw * c) / sn + 6.f); } return std::min(most, 60.f) + 7.f; };
    for (size_t i = 1; i + 1 < way.size();) { bool near_ = false; if (way[i].node < 0) for (size_t k : {i - 1, i + 1}) near_ |= way[k].node >= 0 && glm::length(way[k].p - way[i].p) < needs(way[k].node, way[i].p); if (near_ || (way[i].node >= 0 && way[i].node == way[i - 1].node)) way.erase(way.begin() + i); else i++; }
    for (size_t i = 1; i + 1 < way.size();) { const Stop &a = way[i - 1], &q = way[i], &z = way[i + 1]; const vec2 d = z.p - a.p; const float len = glm::length(d), t = glm::dot(q.p - a.p, d) / std::max(len * len, 0.01f); if (q.node < 0 && len < 130.f && t > 0 && t < 1 && glm::length(a.p + d * t - q.p) < 0.3f && std::fabs(lerpf(a.y, z.y, t) - q.y) < 0.25f && q.deck == z.deck && q.deck == a.deck) way.erase(way.begin() + i); else i++; }
    float run = 0; int prev = -1; std::vector<int> mine;
    for (auto& q : way) {
        int n = q.node; if (n < 0) { RoadNode o; o.pos = q.p; o.y = q.y; o.bridge = q.deck; w.nodes.push_back(o); n = (int)w.nodes.size() - 1; } mine.push_back(n);
        if (prev >= 0 && prev != n) { const size_t was = w.edges.size(); const bool deck = w.nodes[prev].bridge || w.nodes[n].bridge; g.edge(prev, n, K->width, K->dirt ? RoadType::Dirt : K->tier == 1 ? RoadType::Highway : K->tier == 2 ? RoadType::Avenue : RoadType::Street, deck);
            if (w.edges.size() > was) { RoadEdge& e = w.edges.back(); e.tier = K->tier; e.drawn = true; e.median = K->median; e.walk = K->walk; e.run = run; e.oneWay = K->oneWay > 0; e.lanes = K->oneWay; e.kind = K->id; if (e.a != prev) std::swap(e.a, e.b); } run += glm::length(w.nodes[n].pos - w.nodes[prev].pos); }
        prev = n;
    }
    g.drawn = true;
}
// A ring on the spot of a junction: every road that comes in ends on it; within it there is an island. One way, the island on the left.
void drawRing(Gen& g, const MapEdits::Ring& O) {
    WorldData& w = g.w; const float R = std::clamp(O.radius, 14.f, 40.f); struct Arm { float a; int node; }; std::vector<Arm> arms; float y = 0; int many = 0; bool deck = false;
    // A road drawn up to the ring ends on its edge, or a step short of it: it comes in all the same.
    for (auto& n : w.nodes) if (const float d = glm::length(n.pos - O.at); n.degree == 1 && d > R * 0.8f && d < R + 9.f) n.pos = O.at + (n.pos - O.at) / d * (R * 0.75f);
    for (auto& n : w.nodes) if (n.degree > 0 && glm::length(n.pos - O.at) < R * 0.8f) { y = many ? (y * many + n.y) / (many + 1) : n.y; many++; deck |= n.bridge; } if (!many) y = std::max(w.heightAt(O.at.x, O.at.y), 1.1f);
    auto spot = [&](float a) { RoadNode n; n.pos = O.at + vec2(std::cos(a), std::sin(a)) * R; n.y = y; n.bridge = deck; n.ring = true; n.size = 10; w.nodes.push_back(n); return (int)w.nodes.size() - 1; };
    auto arm = [&](float a) { for (auto& k : arms) if (std::fabs(std::remainder(k.a - a, 2 * PI)) * R < 9.f) return k.node; arms.push_back({a, spot(a)}); return arms.back().node; };
    for (size_t i = w.edges.size(); i-- > 0;) { RoadEdge e = w.edges[i]; if (e.tunnel || e.hung) continue; const vec2 A = w.nodes[e.a].pos, d = w.nodes[e.b].pos - A, f = A - O.at; if (std::fabs(lerpf(w.nodes[e.a].y, w.nodes[e.b].y, 0.5f) - y) > 6.f) continue;
        const float a = glm::dot(d, d), b = 2 * glm::dot(f, d), c = glm::dot(f, f) - R * R, disc = b * b - 4 * a * c; if (disc <= 0 || a < 0.01f) continue; const float t0 = (-b - std::sqrt(disc)) / (2 * a), t1 = (-b + std::sqrt(disc)) / (2 * a); const bool inA = c < 0, inB = glm::length(w.nodes[e.b].pos - O.at) < R;
        if (!inA && !inB && (t0 < 0 || t1 > 1)) continue; w.edges.erase(w.edges.begin() + i); w.nodes[e.a].degree--; w.nodes[e.b].degree--; auto angle = [&](float t) { const vec2 q = f + d * t; return std::atan2(q.y, q.x); };
        auto keep = [&](int far_, float t) { const int n = arm(angle(t)); if (glm::length(w.nodes[far_].pos - w.nodes[n].pos) < 6.f) return; RoadEdge k = e; const bool aFar = far_ == e.a; k.a = aFar ? far_ : n; k.b = aFar ? n : far_; k.boulevard = false; if (!aFar) k.run = e.run + glm::length(w.nodes[n].pos - A); w.edges.push_back(k); w.nodes[k.a].degree++; w.nodes[k.b].degree++; w.nodes[n].size = std::max(w.nodes[n].size, 10.f); };
        if (!inA) keep(e.a, t0); if (!inB) keep(e.b, t1); }
    std::sort(arms.begin(), arms.end(), [](auto& a, auto& b) { return a.a > b.a; }); if (arms.empty()) arms.push_back({0, spot(0)});
    std::vector<int> round; for (size_t i = 0; i < arms.size(); i++) { round.push_back(arms[i].node); float to = i + 1 < arms.size() ? arms[i + 1].a : arms[0].a - 2 * PI; const float gap = arms[i].a - to; const int n = std::max(1, (int)std::ceil(gap / 0.62f)); for (int k = 1; k < n; k++) round.push_back(spot(arms[i].a - gap * k / n)); }
    float run = 0; for (size_t i = 0; i < round.size(); i++) { const int a = round[i], b = round[(i + 1) % round.size()]; if (a == b) continue; RoadEdge e{a, b, 10.f, RoadType::Street, deck}; e.tier = 3; e.drawn = e.oneWay = e.ring = true; e.run = run; run += glm::length(w.nodes[b].pos - w.nodes[a].pos); w.edges.push_back(e); w.nodes[a].degree++; w.nodes[b].degree++; }
    for (auto& s : g.squares) if (glm::length(s.b - O.at) < R + 8) s.b = s.a; std::erase_if(g.squares, [](auto& s) { return s.a == s.b; }); g.rings.push_back({O.at, R, y, deck, {}}); for (auto& k : arms) for (auto& e : w.edges) if (!e.ring && (e.a == k.node || e.b == k.node)) g.rings.back().arms.push_back({k.a, e.width}); g.drawn = true;
}
// How the roads meet: builder/coupling.h works it out from their directions and widths, for every junction a drawn road is part of,
// and for places where a road goes on as one of another width.
const char* kindOf(const RoadEdge& e) { return e.kind ? e.kind : e.type == RoadType::Dirt ? "dirt" : e.median ? "boulevard" : e.tier == 1 ? "highway" : e.width >= 19.f ? "avenue" : e.width < 13.f ? "alley" : e.tier == 3 ? "main" : "street"; }
void couple(Gen& g) {
    WorldData& w = g.w; std::vector<std::vector<int>> inc(w.nodes.size()); for (size_t i = 0; i < w.edges.size(); i++) { inc[w.edges[i].a].push_back((int)i); inc[w.edges[i].b].push_back((int)i); } int made = 0, left = 0;
    for (size_t i = 0; i < w.nodes.size(); i++) {
        const RoadNode& n = w.nodes[i]; if (n.ring || n.through || inc[i].size() < 2) continue; bool drawn = false, differ = false, odd = false; for (int k : inc[i]) { const RoadEdge& e = w.edges[k]; drawn |= e.drawn; differ |= std::strcmp(kindOf(e), kindOf(w.edges[inc[i][0]])) != 0; odd |= e.tunnel || e.hung || e.ring || e.boulevard; } if (!drawn || odd || (inc[i].size() == 2 && !differ)) continue;
        std::vector<builder::coupling::Arm> arms; for (int k : inc[i]) { const RoadEdge& e = w.edges[k]; const bool atA = e.a == (int)i; const vec2 d = w.nodes[atA ? e.b : e.a].pos - n.pos; builder::coupling::Arm a; a.edge = k; a.dir = d; a.available = glm::length(d) - 4.f; a.kind = kindOf(e); a.atA = atA; a.width = e.width; arms.push_back(a); }
        for (int go = 0; go < 2; go++) try { g.coupled[(int)i] = builder::coupling::build(n.pos, arms); made++; break; } catch (const std::exception& e) { if (!go) { for (auto& a : arms) a.available = 999.f; continue; } // a stub too short for its corner lies under it altogether
            left++; LOGI("Junction %.0f,%.0f as before: %s", n.pos.x, n.pos.y, e.what()); }
    }
    for (size_t k = 0; k < w.edges.size(); k++) { const RoadEdge& e = w.edges[k]; const auto *a = g.seam(e.a, e), *z = g.seam(e.b, e); if (a && z && a->back + z->back > glm::length(w.nodes[e.a].pos - w.nodes[e.b].pos) - 2.f) { LOGI("Junctions %.0f,%.0f and %.0f,%.0f too near each other", w.nodes[e.a].pos.x, w.nodes[e.a].pos.y, w.nodes[e.b].pos.x, w.nodes[e.b].pos.y); g.coupled.erase(a->back > z->back ? e.a : e.b); left++; made--; } }
    for (auto& [i, p] : g.coupled) { float most = 0; for (auto& e : p.ends) most = std::max(most, e.back); (void)most; w.nodes[i].coupled = true; for (auto& e : p.ends) (w.edges[e.arm.edge].a == i ? w.edges[e.arm.edge].endA : w.edges[e.arm.edge].endB).back = e.back; } if (made + left) LOGI("Coupled %d junctions, %d left as before", made, left);
}
bool onApron(const Gen& g, vec2 p) { for (auto& [i, c] : g.coupled) { if (glm::length(g.w.nodes[i].pos - p) > 45.f) continue; bool in = false; for (size_t k = 0, j = c.apron.size() - 1; k < c.apron.size(); j = k++) { const vec2 a = c.apron[k], b = c.apron[j]; if ((a.y > p.y) != (b.y > p.y) && p.x < (b.x - a.x) * (p.y - a.y) / (b.y - a.y) + a.x) in = !in; } if (in) return true; } return false; }
void aprons(Gen& g) {
    for (auto& [i, c] : g.coupled) {
        const RoadNode& n = g.w.nodes[i]; ChunkData& ch = g.chunk(n.pos); const bool deck = n.bridge; const float y = n.y + (deck ? 0.f : 0.042f); const MatParams road(MAT_ROAD, deck ? 1 : 0, 3, 14), paint(MAT_ROAD, 0, 4), stone, walk(MAT_SIDEWALK); const vec3 concrete = rgb(0xb8b4aa);
        for (auto* set : {&c.triangles, &c.gorePaving}) for (auto& t : *set) for (auto* m : {&ch.main, &ch.farMesh}) { uint32_t v[3]; for (int k = 0; k < 3; k++) v[k] = m->vertex(vec3(t[k].x, y, t[k].y), vec3(0, 1, 0), vec3(1), t[k] - n.pos, road); m->tri(v[0], v[2], v[1]); }
        auto stripe = [&](vec2 a, vec2 b, float half, vec3 col) { const vec2 d = b - a; const float l = glm::length(d); if (l < 0.02f) return; const vec2 s = vec2(-d.y, d.x) / l * half; auto at = [&](vec2 p) { return vec3(p.x, y + 0.012f, p.y); }; ch.detail.addQuad(at(a - s), at(a + s), at(b + s), at(b - s), col, paint); };
        for (auto& l : c.markings) for (size_t k = 0; k + 1 < l.size(); k++) stripe(l[k], l[k + 1], 0.07f, vec3(1));
        const vec3 curb = rgb(0xb0aca4), paved = rgb(0xc8c4bc);
        auto own = [&](const std::vector<vec2>& l) { for (auto& e : c.ends) if (g.w.edges[e.arm.edge].drawn && (glm::length(e.seam.a - l.back()) < 0.2f || glm::length(e.seam.b - l.front()) < 0.2f)) return true; return deck; }; // between two of the city's own roads there is a corner already
        for (auto* set : {&c.curbs, &c.shoulders}) for (auto& l : *set) if (own(l)) for (size_t k = 0; k + 1 < l.size(); k++) { // the corner: its curb and the sidewalk behind; on a deck the parapet
            const vec2 a = l[k], b = l[k + 1], d = b - a; const float len = glm::length(d); if (len < 0.02f) continue; auto away = [&](size_t j) { const vec2 q = l[std::min(j + 1, l.size() - 1)] - l[j ? j - 1 : 0]; return glm::normalize(vec2(q.y, -q.x)); }; vec2 na = away(k), nb = away(k + 1); if (glm::dot(na, a - n.pos) < 0 && l.size() < 4) { na = -na; nb = -nb; }
            const quat q = glm::angleAxis(std::atan2(d.x, d.y), vec3(0, 1, 0)); const vec2 m = (a + b) * 0.5f + (na + nb) * 0.5f * (deck ? 0.3f : 1.55f);
            if (deck) { ch.main.addOrientedBox(vec3(m.x, n.y + 0.5f, m.y), vec3(0.25f, 0.5f, len * 0.5f + 0.1f), glm::mat3_cast(q), rgb(0xd0ccc4), stone); ch.boxes.push_back({vec3(m.x, n.y + 0.8f, m.y), vec3(0.25f, 0.8f, len * 0.5f + 0.1f), q}); continue; } if (set == &c.shoulders) continue;
            const float top = n.y + 0.165f; auto at = [&](vec2 p, float h) { return vec3(p.x, h, p.y); }; const vec2 oa = a + na * 3.1f, ob = b + nb * 3.1f; for (auto* mb : {&ch.main, &ch.farMesh}) { const vec3 A = at(a, top), B = at(b, top), C = at(ob, top), D = at(oa, top); if (glm::cross(B - A, D - A).y > 0) mb->addQuad(A, B, C, D, paved, walk, a, b, ob, oa); else mb->addQuad(B, A, D, C, paved, walk, b, a, oa, ob); }
            for (int side = 0; side < 2; side++) { const vec3 A = at(a, n.y), B = at(b, n.y), C = at(b, top), D = at(a, top); if (side) ch.main.addQuad(A, B, C, D, curb, stone); else ch.main.addQuad(B, A, D, C, curb, stone); } ch.boxes.push_back({at(m, n.y + 0.08f), vec3(1.55f, 0.085f, len * 0.5f + 0.3f), q}); }
        if (deck) { for (auto& t : c.triangles) { uint32_t v[3]; for (int k = 0; k < 3; k++) v[k] = ch.main.vertex(vec3(t[k].x, n.y - 1.2f, t[k].y), vec3(0, -1, 0), concrete, t[k], stone); ch.main.tri(v[0], v[1], v[2]); }
            for (size_t k = 0; k < c.apron.size(); k++) { const vec2 a = c.apron[k], b = c.apron[(k + 1) % c.apron.size()]; const vec3 A(a.x, n.y, a.y), B(b.x, n.y, b.y), dn(0, 1.2f, 0); ch.main.addQuad(A, B, B - dn, A - dn, concrete, stone); ch.main.addQuad(B, A, A - dn, B - dn, concrete, stone); }
            for (auto& e : c.ends) { const vec2 m = n.pos + e.arm.dir * e.back * 0.5f; ch.boxes.push_back({vec3(m.x, n.y - 0.6f, m.y), vec3(e.half + 1.2f, 0.588f, e.back * 0.5f + 0.4f), glm::angleAxis(std::atan2(e.arm.dir.x, e.arm.dir.y), vec3(0, 1, 0))}); } const float gy = g.w.heightAt(n.pos.x, n.pos.y) - 1.f, h = (n.y - 1.2f - gy) * 0.5f; if (h > 1) { ch.main.addBox(vec3(n.pos.x, gy + h, n.pos.y), vec3(1.1f, h, 1.1f), rgb(0xa8a49a), stone); ch.boxes.push_back({vec3(n.pos.x, gy + h, n.pos.y), vec3(1.1f, h, 1.1f)}); } }
    }
}
// A junction lies flat as far as its corners reach, so the climb between two of them has only what is left: where that would be too
// steep, the ends that belong to drawn roads alone come nearer to each other. The ground follows (flattenRoads).
void edgeTrim(const Gen& g, const RoadEdge& e, float& ta, float& tb);
void gentle(Gen& g) {
    WorldData& w = g.w; constexpr float MOST = 0.10f; std::vector<uint8_t> tied(w.nodes.size(), 0); for (auto& e : w.edges) if (!e.drawn || e.ring || e.tunnel || e.hung) tied[e.a] = tied[e.b] = 1; for (size_t i = 0; i < w.nodes.size(); i++) { if (w.nodes[i].ring) tied[i] = 1; for (auto& o : g.edits->levels) if (glm::length(w.nodes[i].pos - o.at) < 2.5f) tied[i] = 1; }
    struct Run { int a, b; float most; }; std::vector<Run> runs; for (auto& e : w.edges) { if (!e.drawn || e.ring || e.tunnel || e.hung) continue; float ta, tb; edgeTrim(g, e, ta, tb); const float l = glm::length(w.nodes[e.a].pos - w.nodes[e.b].pos), span = l - ta - tb; runs.push_back({e.a, e.b, span < 0.5f ? 0.02f : MOST * span}); }
    const auto before = w.nodes; for (int pass = 0; pass < 200; pass++) { float worst = 0; for (auto& q : runs) { const float d = w.nodes[q.b].y - w.nodes[q.a].y; if (std::fabs(d) <= q.most + 0.005f) continue; const float over = d > 0 ? d - q.most : d + q.most; const bool A = !tied[q.a], B = !tied[q.b]; if (A && B) { w.nodes[q.a].y += over * 0.5f; w.nodes[q.b].y -= over * 0.5f; } else if (A) w.nodes[q.a].y += over; else if (B) w.nodes[q.b].y -= over; else continue; worst = std::max(worst, std::fabs(over)); } if (worst < 0.01f) break; }
    int n = 0; for (size_t i = 0; i < w.nodes.size(); i++) if (!tied[i] && std::fabs(w.nodes[i].y - before[i].y) > 0.02f) { w.nodes[i].y = std::max(w.nodes[i].y, 1.1f); n++; } if (n) LOGI("Roads: %d points moved so that nothing climbs more than one in ten", n);
}
// Country roads and the ways onto bridges bend in curves: the corner is cut, and what is left of it lies inside. New points go to the
// end of the lists, so nothing that was there is numbered anew.
void easeBends(Gen& g) {
    WorldData& w = g.w; const size_t many = w.nodes.size(); int n = 0; for (size_t i = 0; i < many; i++) {
        if (w.nodes[i].degree != 2 || w.nodes[i].ring) continue; int e[2], k = 0; bool fine = true, open = false; for (size_t q = 0; q < w.edges.size(); q++) { const RoadEdge& o = w.edges[q]; if (o.a != (int)i && o.b != (int)i) continue; if (k < 2) e[k] = (int)q; k++; fine &= !o.hung && !o.tunnel && !o.boulevard && !o.ring && !o.median && o.type != RoadType::Dirt; open |= o.rural || o.bridge; } if (k != 2 || !fine || !open || std::fabs(w.edges[e[0]].width - w.edges[e[1]].width) > 2.1f) continue;
        const vec2 P = w.nodes[i].pos; auto far_ = [&](int q) { return w.nodes[w.edges[q].a == (int)i ? w.edges[q].b : w.edges[q].a].pos - P; }; const vec2 A = far_(e[0]), B = far_(e[1]); const float la = glm::length(A), lb = glm::length(B); const float bend = std::acos(clampf(-glm::dot(A, B) / std::max(la * lb, 0.01f), -1.f, 1.f)); if (bend < 0.25f || bend > 1.4f) continue;
        const float L = std::min({26.f, la * 0.42f, lb * 0.42f}); if (L < 9.f) continue; const vec2 a = P + A / la * L, b = P + B / lb * L; splitEdge(g, e[0], a); int on = -1; for (size_t q = 0; q < w.edges.size(); q++) if ((w.edges[q].a == (int)i || w.edges[q].b == (int)i) && glm::dot(glm::normalize(far_((int)q)), B / lb) > 0.999f) on = (int)q; if (on >= 0) splitEdge(g, on, b); w.nodes[i].pos = P + ((a + b) * 0.5f - P) * 0.5f; n++; }
    if (n) LOGI("Roads: %d corners in the country eased", n);
}
void editRoads(Gen& g) {
    g.baseEdges = g.w.edges; for (auto& e : g.w.edges) { const auto &a = g.w.nodes[e.a], &b = g.w.nodes[e.b]; g.w.streets.push_back({a.pos, b.pos, (a.y + b.y) * 0.5f, e.width, e.tunnel || e.hung}); } takeRoads(g); upgradeRoads(g); if (!getenv("BK_MAP")) easeBends(g); /* a survey made earlier keeps its numbers */ if (!g.edits) return; for (auto& r : g.edits->roads) drawRoad(g, r); for (auto& r : g.edits->rings) drawRing(g, r); setLevels(g); roundCrests(g); couple(g); gentle(g);
}

// The paved ground of a block, laid in strips up to the sidewalk of a drawn road.
void stripSlab(Gen& g, ChunkData& ch, vec2 mn, vec2 mx, float y) {
    for (float x = mn.x; x < mx.x - 0.01f; x += 2.f) { const float x1 = std::min(mx.x, x + 2.f); float from = 0; bool open = false; auto close = [&](float z) { if (open && z - from > 0.4f) { const vec3 c((x + x1) * 0.5f, y + 0.075f, (from + z) * 0.5f), h((x1 - x) * 0.5f, 0.075f, (z - from) * 0.5f); ch.main.addBoxSides(c, h, rgb(0xb0aca4), MatParams(MAT_DEFAULT), rgb(0xc8c4bc), MatParams(MAT_SIDEWALK)); ch.farMesh.addQuad(vec3(x, y + 0.15f, z), vec3(x1, y + 0.15f, z), vec3(x1, y + 0.15f, from), vec3(x, y + 0.15f, from), rgb(0xc8c4bc), MatParams(MAT_SIDEWALK)); ch.boxes.push_back({c, h}); } open = false; };
        for (float z = mn.y; z < mx.y; z += 1.f) { const bool ok = drawnRoom(g, {x, z}, {x1, std::min(mx.y, z + 1.f)}, true) > 1.0f && !onApron(g, {(x + x1) * 0.5f, z + 0.5f}) && !onApron(g, {x, z}) && !onApron(g, {x1, z}) && !onApron(g, {x, z + 1.f}) && !onApron(g, {x1, z + 1.f}); if (ok && !open) { open = true; from = z; } else if (!ok) close(z); } close(mx.y); }
}
// The sidewalk of a drawn road, along both its sides, open where another road comes in. cut: how the ends lean, at half a road's width.
void ribbon(Gen& g, const RoadEdge& e, vec2 pa, vec2 pb, float ya, float yb, vec2 cutA, vec2 cutB) {
    const float len = glm::length(pb - pa), hw = e.width * 0.5f, W = 3.1f; if (len < 1) return; const vec2 d = (pb - pa) / len, r(-d.y, d.x); const vec3 top = rgb(0xc8c4bc), side = rgb(0xb0aca4); const MatParams sw(MAT_SIDEWALK);
    for (float sg : {-1.f, 1.f}) { const float ca = (sg > 0 ? cutA.y : cutA.x) / hw, cb = (sg > 0 ? cutB.y : cutB.x) / hw; auto at = [&](float t, float o, float up) { const float s = lerpf(ca * o, len + cb * o, t); const vec2 p = pa + d * s + r * (sg * o); return vec3(p.x, lerpf(ya, yb, saturate(s / len)) + up, p.y); };
        const int n = std::max(1, (int)std::ceil(len)); int from = -1; for (int k = 0; k <= n; k++) { bool ok = k < n; if (ok) { const vec3 q = at((k + 0.5f) / n, hw + 1.5f, 0); ok = !onRoad(g, {q.x, q.z}, 0.9f, &e); } if (ok && from < 0) from = k; if (ok || from < 0) continue; const float t0 = (float)from / n, t1 = (float)k / n; from = -1;
            ChunkData& ch = g.chunk((vec2(at(t0, hw, 0).x, at(t0, hw, 0).z) + vec2(at(t1, hw, 0).x, at(t1, hw, 0).z)) * 0.5f); const vec3 a = at(t0, hw, 0.165f), b = at(t1, hw, 0.165f), c = at(t1, hw + W, 0.165f), e2 = at(t0, hw + W, 0.165f), dn(0, 0.165f, 0);
            for (auto* m : {&ch.main, &ch.farMesh}) if (sg > 0) m->addQuad(e2, c, b, a, top, sw, {a.x, a.z}, {b.x, b.z}, {c.x, c.z}, {e2.x, e2.z}); else m->addQuad(a, b, c, e2, top, sw, {a.x, a.z}, {b.x, b.z}, {c.x, c.z}, {e2.x, e2.z});
            for (int f = 0; f < 2; f++) { if (sg > 0) ch.main.addQuad(a - dn, a, b, b - dn, side, MatParams()); else ch.main.addQuad(b - dn, b, a, a - dn, side, MatParams()); if (sg > 0) ch.main.addQuad(c - dn, c, e2, e2 - dn, side, MatParams()); else ch.main.addQuad(e2 - dn, e2, c, c - dn, side, MatParams()); break; }
            const vec3 m = (a + b + c + e2) * 0.25f; const float l = (glm::length(b - a) + glm::length(c - e2)) * 0.25f; ch.boxes.push_back({m - vec3(0, 0.0825f, 0), vec3(W * 0.5f, 0.0825f, l), glm::angleAxis(std::atan2(d.x, d.y), vec3(0, 1, 0)) * glm::angleAxis(-std::atan2(yb - ya, len), vec3(1, 0, 0))}); } }
}
// The planted strip down the middle of a divided boulevard, short of the junctions.
void median(Gen& g, const RoadEdge& e, vec2 pa, vec2 pb, float ya, float yb) {
    if (!e.median || e.bridge) return; const float len = glm::length(pb - pa); const vec2 d = (pb - pa) / std::max(len, 0.1f); const float a0 = g.w.nodes[e.a].degree >= 3 ? 8.f : -0.1f, a1 = g.w.nodes[e.b].degree >= 3 ? len - 8.f : len + 0.1f; if (a1 - a0 < 3.f) return;
    const mat3 R = glm::mat3_cast(glm::angleAxis(std::atan2(d.x, d.y), vec3(0, 1, 0))); Rng q(hash2i((int)(pa.x + pb.x), (int)(pa.y + pb.y), 734));
    for (float s = a0; s < a1 - 0.1f;) { const float l = std::min(16.f, a1 - s); const vec2 m = pa + d * (s + l * 0.5f); const float y = lerpf(ya, yb, saturate((s + l * 0.5f) / len)) + 0.04f; ChunkData& ch = g.chunk(m); const vec3 h(0.95f, 0.16f, l * 0.5f + 0.02f);
        ch.main.addOrientedBox(vec3(m.x, y, m.y), h, R, rgb(0xc4beb0), MatParams()); ch.main.addOrientedBox(vec3(m.x, y + 0.012f, m.y), h - vec3(0.16f, 0, 0), R, rgb(0x5a6a34), MatParams(MAT_TERRAIN)); ch.boxes.push_back({vec3(m.x, y, m.y), h, glm::quat_cast(R)});
        for (float k = 1.2f; k < l - 0.8f; k += q.range(1.5f, 2.6f)) { const vec2 p = pa + d * (s + k); addPlant(ch, PlantKind::Bush, vec3(p.x, y + 0.14f, p.y), q.range(0.6f, 0.95f), q, 0); } if (l > 12) { const vec2 p = pa + d * (s + l * 0.5f); addPalm(ch, vec3(p.x, y + 0.14f, p.y), q.range(7, 10), q); ch.boxes.push_back({vec3(p.x, y + 2, p.y), vec3(0.25f, 2, 0.25f)}); } s += l; }
}
void ringIslands(Gen& g) {
    for (auto& o : g.rings) {
        ChunkData& ch = g.chunk(o.at); const float in = o.r - 5.2f, out = o.r + 5.2f, top = o.y + (o.deck ? -0.012f : 0.03f); constexpr int N = 60; auto at = [&](float a, float r, float y) { return vec3(o.at.x + std::cos(a) * r, y, o.at.y + std::sin(a) * r); };
        auto open = [&](float a, float r, float more) { for (auto& k : o.arms) { const float d = std::remainder(a - k.a, 2 * PI); if (std::cos(d) > 0 && std::fabs(std::sin(d)) * r < k.width * 0.5f + more) return true; } return false; };
        const MatParams road(MAT_ROAD, o.deck ? 1 : 0, 3, 14), paint(MAT_ROAD, 0, 4), walk(MAT_SIDEWALK), stone; const vec3 concrete = rgb(0xb8b4aa), curb = rgb(0xb0aca4), paved = rgb(0xc8c4bc); const District di = g.w.districtAt(o.at.x, o.at.y); const bool town = !o.deck && ((di != District::Glades && di != District::Keys && di != District::Rock && di != District::Ocean) || glades_homes::reserved(o.at));
        auto face = [&](MeshBuilder& m, vec3 a, vec3 b, vec3 c, vec3 d, vec3 col, MatParams p) { m.addQuad(a, b, c, d, col, p, {a.x - o.at.x, a.z - o.at.y}, {b.x - o.at.x, b.z - o.at.y}, {c.x - o.at.x, c.z - o.at.y}, {d.x - o.at.x, d.z - o.at.y}); };
        for (int i = 0; i < N; i++) { const float a = i * 2 * PI / N, b = (i + 1) * 2 * PI / N, m = (a + b) * 0.5f; for (auto* mb : {&ch.main, &ch.farMesh}) face(*mb, at(b, in - 0.3f, top), at(b, out, top), at(a, out, top), at(a, in - 0.3f, top), vec3(1), road);
            if (i % 2 == 0 && !open(m, o.r, 0.f)) continue; if (open(m, out, 0.2f)) { if (i % 2) face(ch.detail, at(b, out - 0.45f, top + 0.013f), at(b, out - 0.15f, top + 0.013f), at(a, out - 0.15f, top + 0.013f), at(a, out - 0.45f, top + 0.013f), vec3(1), paint); } }
        for (int i = 0; i < N; i++) { const float a = i * 2 * PI / N, b = (i + 1) * 2 * PI / N, m = (a + b) * 0.5f, hold = out * PI / N; const quat q = glm::angleAxis(-m, vec3(0, 1, 0));
            if (o.deck) { face(ch.main, at(a, out, top), at(b, out, top), at(b, out, o.y - 1.2f), at(a, out, o.y - 1.2f), concrete, stone); face(ch.main, at(a, 0.1f, o.y - 1.2f), at(a, out, o.y - 1.2f), at(b, out, o.y - 1.2f), at(b, 0.1f, o.y - 1.2f), concrete, stone); }
            if (o.deck && !open(m, out, 0.5f)) { const vec3 c = at(m, out + 0.05f, o.y + 0.5f); ch.main.addOrientedBox(c, vec3(0.25f, 0.5f, hold + 0.06f), glm::mat3_cast(q), rgb(0xd0ccc4), stone); ch.boxes.push_back({c + vec3(0, 0.3f, 0), vec3(0.25f, 0.8f, hold + 0.06f), q}); }
            if (town && !open(m, out + 1.5f, 0.3f)) { for (auto* mb : {&ch.main, &ch.farMesh}) face(*mb, at(b, out, o.y + 0.165f), at(b, out + 3.1f, o.y + 0.165f), at(a, out + 3.1f, o.y + 0.165f), at(a, out, o.y + 0.165f), paved, walk); ch.main.addQuad(at(a, out, o.y), at(b, out, o.y), at(b, out, o.y + 0.165f), at(a, out, o.y + 0.165f), curb, stone); ch.main.addQuad(at(b, out + 3.1f, o.y - 0.2f), at(a, out + 3.1f, o.y - 0.2f), at(a, out + 3.1f, o.y + 0.165f), at(b, out + 3.1f, o.y + 0.165f), curb, stone); ch.boxes.push_back({at(m, out + 1.55f, o.y + 0.08f), vec3(1.55f, 0.085f, hold * 1.25f), q}); } }
        if (o.deck) { for (int k = 0; k < 12; k++) { const quat q = glm::angleAxis(k * PI / 12, vec3(0, 1, 0)); ch.boxes.push_back({vec3(o.at.x, o.y - 0.6f, o.at.y), vec3(out, 0.588f, out * 0.135f), q}); } for (int k = 0; k < 6; k++) { const vec3 p = at(k * PI / 3 + 0.3f, o.r, 0); const float gy = g.w.heightAt(p.x, p.z) - 1.f, h = (o.y - 1.2f - gy) * 0.5f; ch.main.addBox(vec3(p.x, gy + h, p.z), vec3(0.9f, h, 0.9f), rgb(0xa8a49a), stone); ch.boxes.push_back({vec3(p.x, gy + h, p.z), vec3(0.9f, h, 0.9f)}); } }
        for (int k = 0; k < 24; k++) { const float a = k * 2 * PI / 24; if (k % 4 || open(a, out, 1.5f)) continue; const vec3 p = at(a, out + (o.deck ? 0.05f : 1.f), o.y + (o.deck ? 0.9f : town ? 0.165f : 0.f)); ch.lamps.push_back({p, -vec2(std::cos(a), std::sin(a))}); if (!o.deck) { CollisionBox post{p + vec3(0, 2, 0), vec3(0.15f, 2.f, 0.15f)}; post.post = true; ch.boxes.push_back(post); } }
        // the island: a curb, grass, palms and a ring of bushes
        const float y = o.y + 0.02f, r = in; if (r < 1) continue;
        for (auto* m : {&ch.main, &ch.farMesh}) { m->addCylinder(vec3(o.at.x, y, o.at.y), r, 0.24f, 40, rgb(0xc4beb0), MatParams()); m->addCylinder(vec3(o.at.x, y + 0.02f, o.at.y), r - 0.35f, 0.26f, 40, rgb(0x5d7a3a), MatParams(MAT_TERRAIN)); }
        for (int k = 0; k < 8; k++) ch.boxes.push_back({vec3(o.at.x, y + 0.12f, o.at.y), vec3(r * 0.98f, 0.12f, r * 0.2f), glm::angleAxis(k * PI / 8, vec3(0, 1, 0))}); Rng q(hash2i((int)o.at.x, (int)o.at.y, 91));
        for (int k = 0; k < 3; k++) { const float a = k * 2.1f + 0.4f, d = r * 0.3f; const vec3 p(o.at.x + std::cos(a) * d, y + 0.26f, o.at.y + std::sin(a) * d); addPalm(ch, p, q.range(7, 10), q); ch.boxes.push_back({p + vec3(0, 2, 0), vec3(0.25f, 2, 0.25f)}); } for (int k = 0; k < 14; k++) { const float a = k * 2 * PI / 14; addPlant(ch, PlantKind::Bush, vec3(o.at.x + std::cos(a) * r * 0.72f, y + 0.26f, o.at.y + std::sin(a) * r * 0.72f), 0.8f, q, 0); }
    }
}
// Last of all: single things taken away, and whatever the scatter left standing on a drawn road.
void clearProps(Gen& g) {
    if (!g.edits) return; auto on = [&](vec2 p) { if (!g.drawn) return false; for (auto& e : g.w.edges) if (e.drawn && !e.bridge) { const vec2 a = g.w.nodes[e.a].pos, d = g.w.nodes[e.b].pos - a; const float t = saturate(glm::dot(p - a, d) / std::max(glm::dot(d, d), 0.01f)); if (glm::length(a + d * t - p) < e.width * 0.5f - (e.median ? 8.6f : e.ring ? 0.f : -0.2f) && glm::length(a + d * t - p) > (e.median ? 1.1f : -1.f)) return true; } return false; };
    for (auto& row : g.w.chunks) for (auto& c : row) { std::vector<vec2> gone; auto take = [&](vec3 p) { const vec2 q(p.x, p.z); if (!isGone(g, MapEdits::Gone::Prop, q, 0.4f) && !on(q)) return false; gone.push_back(q); return true; };
        std::erase_if(c.plants, [&](auto& p) { if (take(p.pos)) return true; const vec2 q(p.pos.x, p.pos.z); if (g.drawn) for (auto& e : g.w.edges) if (e.drawn && e.bridge) { const RoadNode &A = g.w.nodes[e.a], &B = g.w.nodes[e.b]; const vec2 d = B.pos - A.pos; const float t = saturate(glm::dot(q - A.pos, d) / std::max(glm::dot(d, d), 0.01f)); if (glm::length(A.pos + d * t - q) < e.width * 0.5f + 1.5f && p.pos.y + p.height > lerpf(A.y, B.y, t) - 1.2f) { gone.push_back(q); return true; } } return false; }); /* nor may a tree come up through a deck */ std::erase_if(c.lamps, [&](auto& l) { return l.node < 0 && isGone(g, MapEdits::Gone::Prop, {l.pos.x, l.pos.z}, 0.4f) && take(l.pos); });
        if (!gone.empty()) std::erase_if(c.boxes, [&](auto& b) { if (b.half.x > 0.5f || b.half.z > 0.5f) return false; for (vec2 q : gone) if (glm::length(vec2(b.center.x, b.center.z) - q) < 0.7f) return true; return false; }); }
}

// ---- ground laid out as something: a cleared lot, or a piece drawn on open land
int fillOf(const Gen& g, vec2 key) { int k = -1; if (g.edits) for (auto& o : g.edits->gone) if (o.what == MapEdits::Gone::Building && glm::length(o.at - key) < 1.f) k = std::max(k, o.fill); return k; }
void layGround(Gen& g, vec2 a, vec2 z, float y, int kind) { // y: the street's level; the block's paving lies 15 cm over it
    const vec2 in(0.6f); vec2 p = a + in, q = z - in;
    if (drawnRoom(g, p, q) < 3.4f) { float best = 0; vec2 np = p, nq = q; for (int side = 0; side < 4; side++) for (float f = 0.1f; f < 0.8f; f += 0.1f) { vec2 u = p, v = q; const vec2 d = (q - p) * f; if (side == 0) u.x += d.x; else if (side == 1) v.x -= d.x; else if (side == 2) u.y += d.y; else v.y -= d.y; const vec2 k = v - u; if (k.x * k.y > best && drawnRoom(g, u, v) > 3.4f) { best = k.x * k.y; np = u; nq = v; } } if (best <= 0) return; p = np; q = nq; } // what a drawn road leaves of it
    if (std::min(q.x - p.x, q.y - p.y) < 4.f) return; const vec2 c = (p + q) * 0.5f, h = (q - p) * 0.5f; ChunkData& ch = g.chunk(c); Rng r(hash2i((int)c.x, (int)c.y, 4711)); BuildCtx b{g, ch, y, g.w.districtAt(c.x, c.y), r}; const float up = y + 0.17f; const MatParams stone, walk(MAT_SIDEWALK);
    auto sheet = [&](vec2 u, vec2 v, float at, vec3 col, MatParams m) { for (auto* mb : {&ch.main, &ch.farMesh}) mb->addQuad(vec3(u.x, at, v.y), vec3(v.x, at, v.y), vec3(v.x, at, u.y), vec3(u.x, at, u.y), col, m); };
    auto palm = [&](vec2 at) { const vec3 f(at.x, up, at.y); addPalm(ch, f, r.range(6, 10), r); ch.boxes.push_back({f + vec3(0, 2, 0), vec3(0.25f, 2, 0.25f)}); };
    if (kind == 1) { buildPark(b, p, q); for (int i = 0; i < (int)(h.x * h.y / 22.f); i++) addPlant(ch, PlantKind::Bush, vec3(r.range(p.x + 1, q.x - 1), up, r.range(p.y + 1, q.y - 1)), r.range(0.6f, 1.1f), r, 6); return; }
    if (kind == 3) { sheet(p, q, up, rgb(0x5d7a3a), MatParams(MAT_TERRAIN)); ch.lawns.push_back({p, q, up}); return; }
    if (kind == 2) { sheet(p, q, up, rgb(0xd8cbb4), walk); const int nx = std::max(1, (int)(h.x / 6.f)), nz = std::max(1, (int)(h.y / 6.f));
        for (int i = 0; i < nx; i++) for (int k = 0; k < nz; k++) { const vec2 at = p + (q - p) * vec2((i + 0.5f) / nx, (k + 0.5f) / nz); ch.main.addBox(vec3(at.x, up + 0.22f, at.y), vec3(1.1f, 0.22f, 1.1f), rgb(0xb8b0a0), stone); ch.main.addBox(vec3(at.x, up + 0.42f, at.y), vec3(0.95f, 0.04f, 0.95f), rgb(0x5d7a3a), MatParams(MAT_TERRAIN)); ch.boxes.push_back({vec3(at.x, up + 0.22f, at.y), vec3(1.1f, 0.22f, 1.1f)}); if ((i + k) % 2 == 0) palm(at);
            for (float s : {-1.f, 1.f}) { const vec3 seat(at.x + s * 1.75f, up + 0.44f, at.y); ch.detail.addBox(seat, vec3(0.22f, 0.035f, 0.85f), rgb(0x7a5638), stone); for (float t : {-0.65f, 0.65f}) ch.detail.addBox(seat + vec3(0, -0.23f, t), vec3(0.18f, 0.2f, 0.04f), rgb(0x3a3d40), stone); ch.boxes.push_back({seat - vec3(0, 0.2f, 0), vec3(0.22f, 0.22f, 0.85f)}); } }
        return; }
    // Parking: the bays, a low curb round it, lamps, palms at the corners, and the way in from the nearest road
    buildParkingLot(b, p, q); ch.farMesh.addQuad(vec3(p.x, y + 0.16f, q.y), vec3(q.x, y + 0.16f, q.y), vec3(q.x, y + 0.16f, p.y), vec3(p.x, y + 0.16f, p.y), rgb(0x3a3a3c), MatParams(MAT_ROAD, 0, 3, 0));
    const vec2 dir[4] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}}; int way = -1; float far_ = 26.f; for (int s = 0; s < 4; s++) { const vec2 from = c + dir[s] * h; for (float d = 0.5f; d < far_; d += 0.5f) { const vec2 at = from + dir[s] * d, side(-dir[s].y, dir[s].x); if (onRoad(g, at, 0.f) && onRoad(g, at + side * 3.f, 0.f) && onRoad(g, at - side * 3.f, 0.f)) { far_ = d; way = s; break; } } }
    const float gate = 3.4f; for (int s = 0; s < 4; s++) { const vec2 side(-dir[s].y, dir[s].x), at = c + dir[s] * h; const float half = std::fabs(glm::dot(side, h)); auto kerb = [&](float t0, float t1) { if (t1 - t0 < 0.4f) return; const vec2 m = at + side * ((t0 + t1) * 0.5f); const vec3 size(std::fabs(side.x) * (t1 - t0) * 0.5f + 0.09f, 0.07f, std::fabs(side.y) * (t1 - t0) * 0.5f + 0.09f); ch.main.addBox(vec3(m.x, y + 0.23f, m.y), size, rgb(0xc4bfb2), stone); ch.boxes.push_back({vec3(m.x, y + 0.23f, m.y), size}); }; if (s == way) { kerb(-half, -gate); kerb(gate, half); } else kerb(-half, half); }
    if (way >= 0) { const vec2 d = dir[way], side(-d.y, d.x), from = c + d * (h - vec2(0.1f)); const float len = far_ + 0.2f, flat = std::max(0.f, len - 1.3f); auto at = [&](float t, float s, float v) { const vec2 k = from + d * t + side * (s * gate); return vec3(k.x, v, k.y); }; const vec3 tar = rgb(0x3a3a3c); const MatParams road(MAT_ROAD, 0, 3, 0);
        auto strip = [&](float t0, float t1, float y0, float y1) { for (auto* mb : {&ch.main, &ch.farMesh}) { const vec3 A = at(t0, -1, y0), B = at(t0, 1, y0), C = at(t1, 1, y1), D = at(t1, -1, y1); if (glm::cross(B - A, D - A).y > 0) mb->addQuad(A, B, C, D, tar, road); else mb->addQuad(B, A, D, C, tar, road); } }; strip(0, flat, y + 0.172f, y + 0.172f); strip(flat, len, y + 0.172f, y + 0.05f);
        const vec3 m = at((flat + len) * 0.5f, 0, y + 0.02f); ch.boxes.push_back({m, vec3(gate, 0.08f, 0.72f), glm::angleAxis(std::atan2(d.x, d.y), vec3(0, 1, 0)) * glm::angleAxis(0.092f, vec3(1, 0, 0))}); }
    for (float sx : {-1.f, 1.f}) for (float sz : {-1.f, 1.f}) if (h.x > 8 && h.y > 8) { const vec2 k = c + h * vec2(sx, sz) - vec2(sx, sz) * 0.9f; if (sx == sz) palm(k); else { ch.lamps.push_back({vec3(k.x, up, k.y), glm::normalize(-vec2(sx, sz))}); CollisionBox post{vec3(k.x, up + 2, k.y), vec3(0.15f, 2.f, 0.15f)}; post.post = true; ch.boxes.push_back(post); } }
}
const Gen::Block* blockAt(const Gen& g, vec2 p) { for (auto& b : g.blocks) if (p.x > b.mn.x && p.x < b.mx.x && p.y > b.mn.y && p.y < b.mx.y) return &b; return nullptr; }
float areaLevelNow_(const Gen& g, const MapEdits::Area& o, bool& paved);
float areaLevel(Gen& g, const MapEdits::Area& o, bool& paved) { // asked before the ground is worked on for the last time, and the same ever after
    const size_t me = &o - g.edits->areas.data(); if (g.areaY.size() <= me) g.areaY.resize(g.edits->areas.size(), {1e9f, false}); if (g.areaY[me].first < 1e8f) { paved = g.areaY[me].second; return g.areaY[me].first; } const float y = areaLevelNow_(g, o, paved); g.areaY[me] = {y, paved}; return y; }
float areaLevelNow_(const Gen& g, const MapEdits::Area& o, bool& paved) { const vec2 c = (o.mn + o.mx) * 0.5f; const Gen::Block* b = blockAt(g, c); paved = b || glades_homes::reserved(c); if (b) return b->y; if (paved) return glades_homes::grade; float s = 0; int n = 0; for (int i = 0; i <= 4; i++) for (int k = 0; k <= 4; k++) { s += g.w.heightAt(lerpf(o.mn.x, o.mx.x, i / 4.f), lerpf(o.mn.y, o.mx.y, k / 4.f)); n++; } 
    float near_ = 26.f, road = 0; const vec2 h = (o.mx - o.mn) * 0.5f; for (auto& e : g.w.edges) { if (e.bridge || e.tunnel || e.hung) continue; const vec2 A = g.w.nodes[e.a].pos, d = g.w.nodes[e.b].pos - A; const float l = glm::length(d); for (float t = 0; t <= l; t += 3) { const float f = t / std::max(l, 0.01f), k = glm::length(glm::max(glm::abs(A + d * f - c) - h, vec2(0))) - e.width * 0.5f; if (k < near_) { near_ = k; road = lerpf(g.w.nodes[e.a].y, g.w.nodes[e.b].y, f); } } }
    return near_ < 26.f ? road : std::max(s / n, 0.9f); } // on a level with the road it is entered from
void levelAreas(Gen& g) { if (!g.edits) return; for (auto& o : g.edits->areas) { bool paved; const float y = areaLevel(g, o, paved); if (paved) continue; const vec2 c = (o.mn + o.mx) * 0.5f, h = (o.mx - o.mn) * 0.5f; for (int j = 0; j < HM_N; j++) for (int i = 0; i < HM_N; i++) { const vec2 p(HM_ORIGIN + i * HM_STEP, HM_ORIGIN + j * HM_STEP), d = glm::max(glm::abs(p - c) - h, vec2(0)); float l = glm::length(d); if (l > 24.f) continue; if (!o.ring.empty()) l = std::max(0.f, areaOff(o, p)); if (l > 24.f || onRoad(g, p, 3.f)) continue; float& v = g.H(i, j); v = lerpf(y, v, smoothstepf(10.f, 24.f, l)); } } }
void layAreas(Gen& g) { if (!g.edits) return; for (auto& o : g.edits->areas) { bool paved; const float y = areaLevel(g, o, paved); if (o.kind >= GROUND_LOTS || !o.ring.empty()) layPolygon(g, o, paved ? y : y - 0.11f); else layGround(g, o.mn, o.mx, paved ? y : y - 0.11f, o.kind); } }
template <class F> void overCells(vec2 mn, vec2 mx, float pad, F&& f) { const int i0 = std::max(0, (int)((mn.x - pad - HM_ORIGIN) / HM_STEP)), i1 = std::min(HM_N - 1, (int)((mx.x + pad - HM_ORIGIN) / HM_STEP) + 1), j0 = std::max(0, (int)((mn.y - pad - HM_ORIGIN) / HM_STEP)), j1 = std::min(HM_N - 1, (int)((mx.y + pad - HM_ORIGIN) / HM_STEP) + 1); for (int j = j0; j <= j1; j++) for (int i = i0; i <= i1; i++) f((size_t)j * HM_N + i, vec2(HM_ORIGIN + i * HM_STEP, HM_ORIGIN + j * HM_STEP)); }
void edgeTrim(const Gen& g, const RoadEdge& e, float& ta, float& tb);
// The last word on the ground: whatever shaped it before, it lies just under every road and junction, out to where its net could still
// lift an edge of the asphalt, and rises or falls to the land beside it over a shoulder. The road that runs over a spot decides; beside
// several, the lowest does.
void keepUnderRoads(Gen& g) {
    constexpr float NET = HM_STEP * 1.5f, SHOULDER = 3.f; const size_t many = (size_t)HM_N * HM_N; std::vector<float> out(many, 1e9f), level(many, 0), cap(many, 1e9f), under(many, 1e9f);
    auto lay = [&](size_t k, float d, float y, bool over) { if (d <= NET) { float& c = over ? under[k] : cap[k]; c = std::min(c, y); } if (over) return; if (d < 0 && out[k] < 0) { level[k] = std::min(level[k], y); out[k] = std::min(out[k], d); } else if (d < out[k] - 0.01f || (std::fabs(d - out[k]) <= 0.01f && y < level[k])) { out[k] = d; level[k] = y; } };
    std::vector<float> dip(g.w.nodes.size(), 0); { std::vector<int> n(dip.size(), 0); for (auto& e : g.w.edges) { const float l = std::max(glm::length(g.w.nodes[e.a].pos - g.w.nodes[e.b].pos), 0.1f), up = (g.w.nodes[e.b].y - g.w.nodes[e.a].y) * std::min(1.f, HM_STEP / l); dip[e.a] += up; dip[e.b] -= up; n[e.a]++; n[e.b]++; } for (size_t i = 0; i < dip.size(); i++) dip[i] = n[i] == 2 ? std::max(0.f, dip[i] * 0.5f) : 0.f; } // where a fall turns into a climb the net would span the hollow
    for (auto& e : g.w.edges) { if (e.tunnel || e.hung) continue; const RoadNode &A = g.w.nodes[e.a], &B = g.w.nodes[e.b]; const vec2 a = A.pos, d = B.pos - a; const float l = std::max(glm::length(d), 0.1f), hw = e.width * 0.5f; float ta, tb; edgeTrim(g, e, ta, tb); const float span = l - ta - tb; auto rise = [&](float s) { return lerpf(A.y, B.y, span < 0.5f ? s / l : saturate((s - ta) / span)); }; // as edgeHeight()
        overCells(glm::min(a, a + d), glm::max(a, a + d), hw + NET + SHOULDER, [&](size_t k, vec2 p) { const float t = saturate(glm::dot(p - a, d) / (l * l)), off = glm::length(p - a - d * t) - hw; if (off > NET + SHOULDER) return; const float s = t * l; // where the slope changes the net would cut the corner: lowest of what is round about, less the slope itself
            float y = rise(s) - (e.rural ? 0.06f : 0.f); const float sag = (rise(std::max(0.f, s - 3)) + rise(std::min(l, s + 3))) * 0.5f - y; if (s > 3 && s < l - 3 && sag > 0.01f) y -= sag; y -= std::max(dip[e.a] * saturate(1 - s / 6), dip[e.b] * saturate(1 - (l - s) / 6)); if (e.bridge && ((glm::dot(p - a, d) < 0 && !A.bridge) || (glm::dot(p - a, d) > l * l && !B.bridge))) return; lay(k, off, e.bridge ? y - 0.10f : y, e.bridge); }); }
    for (auto& [i, c] : g.coupled) { const RoadNode& n = g.w.nodes[i]; vec2 mn(1e9f), mx(-1e9f); for (auto& p : c.apron) { mn = glm::min(mn, p); mx = glm::max(mx, p); } overCells(mn, mx, NET + SHOULDER, [&](size_t k, vec2 p) { float off = 1e9f; bool in = false; for (size_t q = 0, o = c.apron.size() - 1; q < c.apron.size(); o = q++) { const vec2 a = c.apron[q], d = c.apron[o] - a; off = std::min(off, glm::length(p - a - d * saturate(glm::dot(p - a, d) / std::max(glm::dot(d, d), 1e-4f)))); if ((a.y > p.y) != (a.y + d.y > p.y) && p.x < d.x * (p.y - a.y) / d.y + a.x) in = !in; } lay(k, in ? -off - 2 : off, n.bridge ? n.y - 0.10f : n.y, n.bridge); }); }
    if (g.edits) for (auto& o : g.edits->areas) { bool paved; const float y = areaLevel(g, o, paved); if (!paved) overCells(o.mn, o.mx, NET, [&](size_t k, vec2 p) { const vec2 d = glm::max(glm::max(o.mn - p, p - o.mx), vec2(0)); if (glm::length(d) <= NET && (o.ring.empty() || areaOff(o, p) <= NET) && out[k] > 0) cap[k] = std::min(cap[k], y); }); }
    int moved = 0; for (size_t k = 0; k < many; k++) { float h = g.w.height[k]; const float was = h; if (out[k] <= NET) { h = level[k]; if (out[k] > 0) h = std::min(h, cap[k]); } else { if (out[k] < NET + SHOULDER) h = lerpf(level[k], h, smoothstepf(0.f, 1.f, (out[k] - NET) / SHOULDER)); h = std::min(h, cap[k]); } h = std::min(h, under[k]); if (std::fabs(h - was) > 0.03f) moved++; g.w.height[k] = h; }
    LOGI("Ground kept under the roads: %d spots moved", moved);
}
// The strokes of the brush, before any road is drawn. Under the city's blocks the ground stays.
template <class Free> void digWaters(Gen& g, Free&& free); // nature.inl
void workGround(Gen& g) {
    if (!g.edits || (g.edits->ground.empty() && g.edits->waters.empty())) return; const std::vector<float> was = g.w.height; auto block = [&](vec2 p) { float f = 1; for (auto& b : g.blocks) if (p.x > b.mn.x - 15 && p.x < b.mx.x + 15 && p.y > b.mn.y - 15 && p.y < b.mx.y + 15) f = std::min(f, terrain::keepOff(p, b.mn, b.mx)); if (glades_homes::reserved(p)) f = 0; return f; };
    // The city's own roads stay as they were laid, shoulders and all; those drawn by hand are laid anew on whatever comes of this.
    std::vector<float> kept(HM_N * HM_N, 1.f); for (auto& e : g.w.edges) { if (e.tunnel || e.bridge) continue; const vec2 a = g.w.nodes[e.a].pos, d = g.w.nodes[e.b].pos - a; const float l2 = std::max(glm::dot(d, d), 0.01f), hw = e.width * 0.5f; overCells(glm::min(a, a + d), glm::max(a, a + d), hw + 16, [&](size_t k, vec2 p) { kept[k] = std::min(kept[k], smoothstepf(4.f, 14.f, glm::length(p - a - d * saturate(glm::dot(p - a, d) / l2)) - hw)); }); }
    auto free = [&](vec2 p) { const int i = (int)std::lround((p.x - HM_ORIGIN) / HM_STEP), j = (int)std::lround((p.y - HM_ORIGIN) / HM_STEP); return std::min(block(p), kept[(size_t)std::clamp(j, 0, HM_N - 1) * HM_N + std::clamp(i, 0, HM_N - 1)]); };
    for (auto& s : g.edits->ground) terrain::apply(g.w.height, {s.id, s.kind, s.path, s.radius, s.value}, free);
    digWaters(g, free);
    // New land belongs to whatever it was joined to, not to the sea.
    for (int j = 0; j < HM_N; j++) for (int i = 0; i < HM_N; i++) { const size_t k = (size_t)j * HM_N + i; if (g.w.height[k] < 0.2f || was[k] >= 0.2f || (District)g.w.district[k] != District::Ocean) continue; for (int r = 4; r < 80; r += 4) { bool done = false; for (int q = 0; q < 12 && !done; q++) { const int x = std::clamp(i + (int)(std::cos(q * PI / 6) * r), 0, HM_N - 1), y = std::clamp(j + (int)(std::sin(q * PI / 6) * r), 0, HM_N - 1); const size_t o = (size_t)y * HM_N + x; if ((District)g.w.district[o] != District::Ocean && was[o] > 0.2f) { g.w.district[k] = g.w.district[o]; done = true; } } if (done) break; } }
}
