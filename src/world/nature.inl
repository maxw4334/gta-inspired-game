// Lakes, creeks and marsh drawn by hand, and trees brushed on. Included by worldgen.cpp. The shapes and depths are GPT's
// (builder/nature.h); here the ground is dug for them, the surface is made into triangles, and the plants find their places.

// Before the roads are laid. free: 0 where the ground must stay, as for the brush: under blocks and beside the city's own roads.
constexpr float SHELF = 5.8f; // a square of the ground from corner to corner: its edges never reach into the water
template <class Free> void digWaters(Gen& g, Free&& free) {
    if (g.edits) for (auto& w : g.edits->waters) {
        WorldData::Water o; o.body = waterBody(w); o.mn = vec2(1e9f); o.mx = vec2(-1e9f); float wide = 0; for (auto& n : o.body.nodes) { o.mn = glm::min(o.mn, vec2(n.p.x, n.p.z)); o.mx = glm::max(o.mx, vec2(n.p.x, n.p.z)); wide = std::max(wide, n.width * 0.5f); } o.mn -= wide; o.mx += wide;
        o.carve = w.carve; o.over = w.over; o.bank = w.bank; g.w.waters.push_back(std::move(o));
    }
    for (int pass = 0; pass < 2; pass++) for (auto& o : g.w.waters) { // first all the banks, then all the beds: a creek that runs into a lake runs into it
        if (o.carve) overCells(o.mn, o.mx, 16.f, [&](size_t k, vec2 p) {
            const auto s = builder::nature::shape(o.body, {p.x, p.y}); if (s.inset < -14.f) return; if (pass ? s.inset <= -SHELF : s.inset > -SHELF) return; const float f = o.over ? 1.f : free(p); if (f <= 0) return; float& h = g.w.height[k]; float to = h;
            // The ground crosses the surface a little outside the edge, so that what one sees is the rounded edge and not the squares of the ground.
            if (s.inset > -SHELF) to = std::min(h, s.surface - 0.14f - (s.depth - 0.14f) * smoothstepf(-1.f, std::max(1.f, s.depth / std::max(o.bank, 0.08f)), s.inset));
            else { const float away = saturate((-SHELF - s.inset) / (14.f - SHELF)); to = h > s.surface + 0.25f ? std::min(h, s.surface + 0.25f + (-SHELF - s.inset) * std::max(o.bank, 0.08f) * 1.6f) : lerpf(s.surface + 0.25f, h, smoothstepf(0.f, 1.f, away)); } // a bank, where the land lies lower than the water
            h = lerpf(h, to, f); });
    }
}

int waterKind(const std::string& p) { return p == "ocean_coastal" ? 0 : p == "marsh_tannic" ? 1 : p == "canal_murky" ? 2 : 3; }

// One mesh for each kind of water on the whole map. uv.x: meters in from the edge, uv.y: how deep; the normal leans the way it flows.
void surfaceWaters(Gen& g) {
    for (auto& w : g.w.waters) {
        const auto& N = w.body.nodes; const int kind = waterKind(w.body.preset); MeshBuilder& mb = g.w.waterMesh[kind]; const MatParams m(24, 0, (uint8_t)kind);
        auto put = [&](vec2 p, float y, float in, float deep, vec2 flow) { return mb.vertex({p.x, y, p.y}, glm::normalize(vec3(flow.x * 0.25f, 1, flow.y * 0.25f)), vec3(1), {in, deep}, m); };
        if (w.body.spline) { uint32_t was[4]{}; for (size_t i = 0; i < N.size(); i++) { const auto &a = N[i ? i - 1 : 0], &b = N[std::min(i + 1, N.size() - 1)]; const vec2 d = glm::normalize(vec2(b.p.x - a.p.x, b.p.z - a.p.z) + vec2(1e-5f, 0)), s(-d.y, d.x), c(N[i].p.x, N[i].p.z); const float h = N[i].width * 0.5f, in = std::min(1.6f, h * 0.5f);
                const float off[4] = {-h, -h + in, h - in, h}; uint32_t v[4]; for (int k = 0; k < 4; k++) v[k] = put(c + s * off[k], N[i].y, k == 0 || k == 3 ? 0.f : in, N[i].depth, d * N[i].speed); if (i) for (int k = 0; k < 3; k++) { mb.tri(was[k], v[k], v[k + 1]); mb.tri(was[k], v[k + 1], was[k + 1]); } std::copy(v, v + 4, was); } continue; }
        poly::Ring r; for (auto& n : N) r.push_back({n.p.x, n.p.z}); float area = 0; for (size_t i = 0; i < r.size(); i++) area += poly::cross2(r[i], r[(i + 1) % r.size()]); if (area < 0) std::reverse(r.begin(), r.end()); // now the inside is to the left
        poly::Ring inner; for (size_t i = 0; i < r.size(); i++) { const vec2 t = glm::normalize(r[(i + 1) % r.size()] - r[(i + r.size() - 1) % r.size()] + vec2(1e-5f, 0)), n(-t.y, t.x); vec2 q = r[i] + n * 1.6f; if (!poly::inside(r, q) || poly::edgeDist(r, q) < 0.5f) q = r[i] + n * 0.3f; inner.push_back(q); }
        const float y = N[0].y, deep = N[0].depth; std::vector<uint32_t> a, b; for (size_t i = 0; i < r.size(); i++) { a.push_back(put(r[i], y, 0, deep, vec2(0))); b.push_back(put(inner[i], y, 1.6f, deep, vec2(0))); }
        for (size_t i = 0; i < r.size(); i++) { const size_t k = (i + 1) % r.size(); mb.tri(a[i], a[k], b[k]); mb.tri(a[i], b[k], b[i]); }
        for (auto& t : poly::triangles(inner)) { uint32_t v[3]; for (int k = 0; k < 3; k++) v[k] = put(t[k], y, 1.6f, deep, vec2(0)); mb.tri(v[0], v[1], v[2]); }
    }
}

// What each of GPT's species is made of here.
struct Species { PlantKind kind; float low, high, trunk; vec3 tint; };
Species species(const std::string& s) {
    if (s == "cypress") return {PlantKind::Cypress, 8, 14, 0.35f, {1, 1, 1}}; if (s == "mangrove") return {PlantKind::Mangrove, 3.5f, 6.5f, 0.35f, {1, 1, 1}}; if (s == "palm") return {PlantKind::Palm, 6, 11, 0.25f, {1, 1, 1}};
    if (s == "oak") return {PlantKind::Tree, 7, 11, 0.35f, {1, 1, 1}}; if (s == "pine") return {PlantKind::Pine, 9, 16, 0.3f, {1, 1, 1}}; if (s == "reeds") return {PlantKind::Reed, 1.8f, 2.8f, 0, {0.95f, 1.05f, 0.85f}};
    if (s == "sawgrass") return {PlantKind::Reed, 0.9f, 1.5f, 0, {1.15f, 1.05f, 0.75f}}; if (s == "sea_oats") return {PlantKind::Reed, 0.7f, 1.2f, 0, {1.45f, 1.25f, 0.85f}}; return {PlantKind::Bush, 0.6f, 1.3f, 0, {0.95f, 0.98f, 0.9f}};
}

void plantBrushed(Gen& g) {
    if (!g.edits) return; int n = 0, gone = 0;
    for (auto& s : g.edits->foliage) {
        if (s.path.empty()) continue; vec2 a(1e9f), z(-1e9f); for (auto& p : s.path) { a = glm::min(a, p); z = glm::max(z, p); } a -= s.radius; z += s.radius;
        auto off = [&](vec2 p) { float d = 1e9f; for (size_t i = 0; i < s.path.size(); i++) { const vec2 o = s.path[i], e = i + 1 < s.path.size() ? s.path[i + 1] - o : vec2(0); d = std::min(d, glm::length(p - o - e * saturate(glm::dot(p - o, e) / std::max(glm::dot(e, e), 0.01f)))); } return d; };
        if (s.erase) { for (auto& row : g.w.chunks) for (auto& c : row) std::erase_if(c.plants, [&](const Plant& p) { const vec2 q(p.pos.x, p.pos.z); if (q.x < a.x || q.x > z.x || q.y < a.y || q.y > z.y || off(q) > s.radius || hash2f((int)(q.x * 9), (int)(q.y * 9), 77) > s.density) return false; std::erase_if(c.boxes, [&](const CollisionBox& b) { return b.half.x < 0.45f && b.half.z < 0.45f && std::fabs(b.center.x - q.x) < 0.1f && std::fabs(b.center.z - q.y) < 0.1f; }); gone++; return true; }); continue; }
        const auto it = builder::nature::biomes.find(s.biome); if (it == builder::nature::biomes.end()) continue; const auto& list = it->second;
        uint32_t seed = 5381; for (char c : s.id) seed = seed * 33 + (uint8_t)c; const float cell = std::max(s.spacing, 0.6f); // one place in each square as big as the least spacing, somewhere in it
        std::map<std::pair<int, int>, vec2> taken; int here = 0;
        for (int j = (int)std::floor(a.y / cell); j <= (int)(z.y / cell); j++) for (int i = (int)std::floor(a.x / cell); i <= (int)(z.x / cell); i++) {
            Rng r(hash2i(i, j, (int)seed)); const vec2 p((i + r.f()) * cell, (j + r.f()) * cell); const float pick = r.f(), k = r.f(), yaw = r.range(0, 2 * PI), tone = r.range(0.88f, 1.1f); const int shape = r.irange(0, PLANT_SHAPES - 1); if (r.f() > s.density || off(p) > s.radius) continue;
            bool close = false; for (int q = -1; q <= 1; q++) for (int o = -1; o <= 1; o++) if (auto t = taken.find({i + o, j + q}); t != taken.end()) close |= glm::length(t->second - p) < s.spacing * 0.8f; if (close || here > 6000) continue;
            const float h = g.w.heightAt(p.x, p.y), level = g.w.waterLevelAt(p.x, p.y, h), wet = level - h; bool channel = false; float shore = 1e9f; for (auto& w : g.w.waters) { if (p.x < w.mn.x - 12 || p.x > w.mx.x + 12 || p.y < w.mn.y - 12 || p.y > w.mx.y + 12) continue; const auto q = builder::nature::shape(w.body, {p.x, p.y}); channel |= q.channel && q.inset > 0; shore = std::min(shore, std::fabs(q.inset)); }
            if (std::fabs(h) < 0.6f) shore = std::min(shore, std::fabs(h) * 6.f);
            const std::string& name = list[std::min((size_t)(pick * list.size()), list.size() - 1)]; const Species sp = species(name); const bool wetland = name == "mangrove" || name == "reeds" || name == "cypress" || name == "sawgrass"; // GPT's rule, and sawgrass stands in the wet as well
            if (channel || wet > 0.7f || (wet > 0.02f && !wetland) || (s.hug && (!wetland || shore > 5.f))) continue;
            const float e = 2.f, sx = g.w.heightAt(p.x + e, p.y) - g.w.heightAt(p.x - e, p.y), sz = g.w.heightAt(p.x, p.y + e) - g.w.heightAt(p.x, p.y - e); if (std::sqrt(sx * sx + sz * sz) / (2 * e) > std::tan(glm::radians(s.slope))) continue;
            const float pad = sp.trunk > 0 ? 1.8f : 0.6f; if (onRoad(g, p, pad) || g.built(p, pad + 0.6f) || g.byEntrance(p, 1.f) || airfield::reserved(p, sp.trunk > 0 ? 34.f : 1.f)) continue; bool paved = false; for (auto& b : g.w.sidewalks) paved |= p.x > b.mn.x - 2.5f && p.x < b.mx.x + 2.5f && p.y > b.mn.y - 2.5f && p.y < b.mx.y + 2.5f; ChunkData& ch = g.chunk(p);
            if (paved) { bool lawn = false; for (auto& l : ch.lawns) lawn |= p.x > l.mn.x + 0.5f && p.x < l.mx.x - 0.5f && p.y > l.mn.y + 0.5f && p.y < l.mx.y - 0.5f; if (!lawn) continue; } bool blocked = false; for (auto& b : ch.boxes) { if (b.half.y < 0.2f) continue; const vec3 q = glm::conjugate(b.rot) * (vec3(p.x, b.center.y, p.y) - b.center); if (std::fabs(q.x) < b.half.x + pad * 0.5f && std::fabs(q.z) < b.half.z + pad * 0.5f) { blocked = true; break; } } if (blocked) continue;
            const float tall = lerpf(sp.low, sp.high, k) * lerpf(s.small_, s.big, r.f()); ch.plants.push_back({vec3(p.x, h - 0.05f, p.y), tall, yaw, sp.kind, (uint8_t)shape, sp.tint * tone}); if (sp.trunk > 0) ch.boxes.push_back({vec3(p.x, h + 2, p.y), vec3(sp.trunk, 2, sp.trunk)}); taken[{i, j}] = p; here++; n++;
        }
    }
    if (!g.edits->foliage.empty()) LOGI("Brushed plants: %d, %d taken away", n, gone);
}
