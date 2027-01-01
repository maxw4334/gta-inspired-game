// What makes a street of houses a place where people live: fences, awnings over small windows, plants with big leaves, poles with
// a web of wires, bins, chairs and litter. Included by worldgen.cpp. Everything draws its own random numbers from where it
// stands, so lots, missions and parked cars stay where they were whatever is changed here.
namespace hood {
// MAT_DEFAULT styles drawn in mesh_body.glsl
constexpr uint8_t PLANKS = 20, SIDING = 21, STUCCO = 22, PANE = 23, METAL = 24;
const bool BARE = getenv("BK_BARE") != nullptr; // debug: what the streets cost
constexpr float DEPTH = 1.45f; // of the green strip along the kerb

const uint32_t WALLS[] = {0xc8b48a, 0xd9cfb6, 0xc08a68, 0x9cab98, 0xa0684f, 0xcda25e, 0x8ea3ab, 0xcbc6ba, 0xb9a0a0, 0x7f9a90, 0xd8c08a, 0xb87c70};
const uint32_t ROOFS[] = {0x6a665f, 0x574f49, 0x7c7468, 0x8a8c8a, 0x5a5f63, 0x84584a, 0x74604e};
const uint32_t WOODS[] = {0x8a6c4a, 0x9a8a70, 0x6f5a44, 0xa07f52};

enum class Fence { None, Wood, Iron, Wall, Hedge };

// From a to b (along x or z), y the ground. Solid where it stands, so gates are left out of it, not cut into it.
void fence(ChunkData& ch, vec2 a, vec2 b, float y, Fence kind, vec3 col, float tall, Rng& q) {
    const float len = glm::length(b - a); if (len < 0.5f || kind == Fence::None) return;
    const vec2 d = (b - a) / len; const vec3 u(d.x, 0, d.y); const vec3 au = glm::abs(u), an(au.z, 0, au.x); const vec2 mid = (a + b) * 0.5f;
    const float thick = kind == Fence::Hedge ? 0.32f : kind == Fence::Wall ? 0.10f : 0.03f;
    if (kind == Fence::Hedge || kind == Fence::Wall) ch.boxes.push_back({vec3(mid.x, y + tall * 0.5f, mid.y), au * (len * 0.5f) + an * std::max(thick, 0.06f) + vec3(0, tall * 0.5f, 0)});
    if (kind == Fence::Hedge) { ch.detail.addBox(vec3(mid.x, y + tall * 0.5f, mid.y), au * (len * 0.5f) + an * thick + vec3(0, tall * 0.5f, 0), col, MatParams(MAT_FOLIAGE)); return; }
    if (kind == Fence::Wall) {
        ch.detail.addBox(vec3(mid.x, y + tall * 0.5f, mid.y), au * (len * 0.5f) + an * thick + vec3(0, tall * 0.5f, 0), col, MatParams(MAT_DEFAULT, 0, STUCCO));
        ch.detail.addBox(vec3(mid.x, y + tall + 0.03f, mid.y), au * (len * 0.5f + 0.03f) + an * (thick + 0.04f) + vec3(0, 0.04f, 0), col * 0.86f, MatParams()); return;
    }
    const int n = std::max(1, (int)std::lround(len / 2.4f)); const float w = len / n;
    for (int i = 0; i < n; i++) {
        const vec2 c = a + d * ((i + 0.5f) * w); Bay bay(ch);
        if (kind == Fence::Wood) {
            const float h = tall + q.range(-0.05f, 0.05f); // nobody put it up with a level
            ch.fence[0].addBox(vec3(c.x, y + h * 0.5f + 0.02f, c.y), au * (w * 0.5f - 0.01f) + an * thick + vec3(0, h * 0.5f, 0), col * q.range(0.86f, 1.10f), MatParams(MAT_DEFAULT, 0, PLANKS));
        } else {
            for (float v : {0.16f, tall - 0.12f}) ch.fence[0].addBox(vec3(c.x, y + v, c.y), au * (w * 0.5f) + an * 0.015f + vec3(0, 0.02f, 0), col, MatParams(MAT_PAINT));
            for (float s = 0.12f; s < w - 0.05f; s += 0.15f) { // one flat strip each, seen from both sides
                const vec2 p = a + d * (i * w + s); const vec3 o(p.x, y, p.y), e = u * 0.010f;
                ch.fence[1].addQuad(o - e, o + e, o + e + vec3(0, tall, 0), o - e + vec3(0, tall, 0), col, MatParams(MAT_PAINT)); ch.fence[1].addQuad(o + e, o - e, o - e + vec3(0, tall, 0), o + e + vec3(0, tall, 0), col, MatParams(MAT_PAINT));
            }
        }
        for (int e = i; e < (i == n - 1 ? n + 1 : i + 1); e++) { // posts
            const vec2 p = a + d * (e * w); const float r = kind == Fence::Wood ? 0.05f : 0.03f;
            ch.fence[0].addBox(vec3(p.x, y + tall * 0.5f + 0.03f, p.y), vec3(r, tall * 0.5f + 0.03f, r), kind == Fence::Wood ? col * 0.75f : col, MatParams(kind == Fence::Wood ? MAT_DEFAULT : MAT_PAINT));
        }
        const vec2 p = a + d * (i * w), e = a + d * ((i + 1) * w); bay.done({p.x, y, p.y}, {e.x, y, e.y}, tall, kind == Fence::Wood ? FenceBay::Wood : FenceBay::Iron);
    }
}

// A small window in a wall: pane, frame, sill, and a sheet-metal awning, shutters, or an air conditioner hanging out of it.
void window(ChunkData& ch, const Wall& w, float u, float v, float hw, float hh, int dress, vec3 trim, vec3 accent, uint8_t seed) {
    w.quad(ch.main, u - hw, u + hw, v - hh, v + hh, 0.012f, rgb(0x30383c), MatParams(MAT_DEFAULT, 0, PANE, seed));
    for (float s : {-1.f, 1.f}) { w.box(ch.front, u + s * (hw + 0.04f), v, 0.02f, 0.05f, hh + 0.08f, 0.03f, trim); w.box(ch.front, u, v + s * (hh + 0.04f), 0.02f, hw, 0.05f, s < 0 ? 0.07f : 0.03f, trim); }
    w.box(ch.trim, u, v, 0.02f, 0.02f, hh, 0.02f, trim); w.box(ch.trim, u, v, 0.02f, hw, 0.02f, 0.02f, trim);
    if (dress == 0) {
        const float a = u - hw - 0.14f, b = u + hw + 0.14f, top = v + hh + 0.20f, low = v + hh * 0.42f, out = 0.72f; const MatParams m(MAT_DEFAULT, 0, METAL);
        const vec3 A = w.at(a, low, out), B = w.at(b, low, out), C = w.at(b, top, 0.02f), D = w.at(a, top, 0.02f), E = w.at(a, low, 0.02f), F = w.at(b, low, 0.02f), drop(0, -0.012f, 0);
        ch.front.addQuad(A, B, C, D, accent, m, {0, 0}, {b - a, 0}, {b - a, 1}, {0, 1}); ch.front.addQuad(B + drop, A + drop, D + drop, C + drop, accent * 0.7f, m, {0, 0}, {b - a, 0}, {b - a, 1}, {0, 1});
        ch.front.addQuad(E, A, D, D, accent * 0.85f, m); ch.front.addQuad(B, F, C, C, accent * 0.85f, m);
    } else if (dress == 1) for (float s : {-1.f, 1.f}) w.box(ch.front, u + s * (hw + 0.30f), v, 0.02f, 0.22f, hh + 0.04f, 0.025f, accent, MatParams(MAT_DEFAULT, 0, SIDING));
    else if (dress == 2) { w.box(ch.front, u, v - hh + 0.20f, 0.20f, 0.33f, 0.20f, 0.24f, rgb(0xb8b4a6), MatParams(MAT_DEFAULT, 0, METAL), true); }
}

// The four walls of a house with their windows; the front leaves room for the door and the garage dressHouse() puts there.
void walls(BuildCtx& b, vec2 mn, vec2 mx, float y0, float hgt, int front, Rng& q) {
    vec3 trim = q.chance(0.7f) ? rgb(0xe4dfd2) : rgb(0x5a4a3c), accent = pick(q, PAL_AWNING); accent = glm::mix(accent, vec3(0.55f), 0.35f);
    if (q.chance(0.5f)) accent = rgb(0xcfd2cc);
    const int usual = q.chance(0.55f) ? 0 : q.chance(0.5f) ? 1 : 3;
    for (int side = 0; side < 4; side++) {
        const Wall w = wallOf(mn, mx, y0, side); const int n = std::max(1, (int)(w.len / 3.1f));
        for (int fl = 0; fl * 3.3f + 1.f < hgt; fl++) for (int i = 0; i < n; i++) {
            const float u = (i + 0.5f) * w.len / n, hw = q.range(0.52f, 0.78f);
            if (side == front && fl == 0) { const bool garage = w.len > 9.f; const float d = garage ? w.len * 0.33f : w.len * 0.5f; if (std::fabs(u - d) < 1.95f + hw || (garage && std::fabs(u - w.len * 0.74f) < 1.75f + hw)) continue; }
            else if (q.chance(0.22f)) continue; // a blank bit of wall
            window(b.c, w, u, fl * 3.3f + 1.62f, hw, 0.52f, side != front && q.chance(0.16f) ? 2 : usual, trim, accent, (uint8_t)q.next());
        }
        w.box(b.c.front, w.len * 0.5f, 0.14f, 0.02f, w.len * 0.5f, 0.14f, 0.03f, rgb(0x8f897c)); // the footing shows
    }
}

void chair(MeshBuilder& m, vec3 p, float yaw, vec3 col) {
    const vec3 f(std::sin(yaw), 0, std::cos(yaw)); m.addBox(p + vec3(0, 0.40f, 0), vec3(0.23f, 0.02f, 0.23f), col, MatParams(), yaw, true); m.addBox(p - f * 0.22f + vec3(0, 0.66f, 0), vec3(0.22f, 0.24f, 0.02f), col, MatParams(), yaw);
    const vec3 s(f.z, 0, -f.x); for (float a : {-0.19f, 0.19f}) for (float c : {-0.19f, 0.19f}) m.addBox(p + f * a + s * c + vec3(0, 0.20f, 0), vec3(0.018f, 0.20f, 0.018f), col * 0.9f, MatParams(), yaw);
}
void bin(ChunkData& ch, vec3 p, float yaw, vec3 col) {
    ch.detail.addBox(p + vec3(0, 0.52f, 0), vec3(0.27f, 0.47f, 0.31f), col, MatParams(MAT_PAINT), yaw); ch.detail.addBox(p + vec3(0, 1.02f, 0), vec3(0.30f, 0.035f, 0.35f), col * 0.8f, MatParams(MAT_PAINT), yaw, true);
    ch.boxes.push_back({p + vec3(0, 0.52f, 0), vec3(0.30f, 0.52f, 0.33f), glm::angleAxis(yaw, vec3(0, 1, 0))});
}

// The lot round a house. ext: how far it reaches past mn..mx to where the neighbour's begins.
void yard(BuildCtx& b, vec2 mn, vec2 mx, vec2 hmn, vec2 hmx, float y0, int front, float ext) {
    if (BARE) return;
    Rng q(hash2i((int)std::lround(mn.x * 3), (int)std::lround(mn.y * 3), 9127)); ChunkData& ch = b.c;
    const Wall lot = wallOf(mn - vec2(ext), mx + vec2(ext), y0, front), house = wallOf(hmn, hmx, y0, front);
    const float off = glm::dot(house.o0 - lot.o0, lot.u), deep = glm::dot(lot.o0 - house.o0, lot.n); // where the house begins along the front, and how far back
    const bool garage = house.len > 9.f; const float door = off + (garage ? house.len * 0.33f : house.len * 0.5f), drive = off + house.len * 0.74f;
    auto ground = [&](float u, float out) { const vec3 p = lot.at(u, 0, out); return vec2(p.x, p.z); };
    const float edge = ext > 0.5f ? -0.25f : -0.35f; // just inside the pavement
    const vec3 concrete = rgb(0xa9a498);
    if (deep > 1.5f) { // a path to the door and a drive to the garage
        auto slab = [&](float u, float hw, float to) { ch.main.addQuad(lot.at(u - hw, 0.012f, to), lot.at(u + hw, 0.012f, to), lot.at(u + hw, 0.012f, -deep), lot.at(u - hw, 0.012f, -deep), concrete, MatParams(MAT_SIDEWALK)); };
        slab(door, 0.6f, 0.f); if (garage) slab(drive, 1.7f, 0.f);
    }
    // ---- along the front, with a way in at the path and the drive; the sides and the back
    const float roll = q.f(); const Fence kind = roll < 0.26f ? Fence::Iron : roll < 0.42f ? Fence::Wall : roll < 0.56f ? Fence::Wood : roll < 0.68f ? Fence::Hedge : Fence::None;
    const vec3 wood = pick(q, WOODS), col = kind == Fence::Iron ? (q.chance(0.6f) ? rgb(0x23262a) : rgb(0xd8d6cc)) : kind == Fence::Wall ? pick(q, WALLS) : kind == Fence::Hedge ? rgb(0x4a6a30) : wood;
    if (deep > 2.4f) {
        const float tall = kind == Fence::Wood ? 1.05f : kind == Fence::Iron ? 1.25f : 0.85f; float at = 0.15f;
        std::vector<std::pair<float, float>> gaps{{door - 0.9f, door + 0.9f}}; if (garage) gaps.push_back({drive - 2.0f, drive + 2.0f});
        for (auto& [g0, g1] : gaps) { if (g0 > at) fence(ch, ground(at, edge), ground(g0, edge), y0, kind, col, tall, q); at = std::max(at, g1); }
        if (at < lot.len - 0.15f) fence(ch, ground(at, edge), ground(lot.len - 0.15f, edge), y0, kind, col, tall, q);
    }
    {
        const float back = glm::dot(lot.o0 - wallOf(mn - vec2(ext), mx + vec2(ext), y0, front ^ 1).o0, lot.n), from = -std::max(deep - 0.5f, 0.f); // the boards start level with the house
        const bool tall = q.chance(0.78f); const float h = tall ? 1.75f : 1.1f; const Fence side = tall ? Fence::Wood : Fence::Iron; const vec3 c = tall ? wood : rgb(0x3a3e40);
        if (from > -back + 1.f) { fence(ch, ground(0.02f, from), ground(0.02f, -back), y0, side, c, h, q); if (glm::dot(lot.at(lot.len, 0, 0) - vec3(b.imx.x, 0, b.imx.y), lot.u) > -2.f && glm::dot(lot.at(lot.len, 0, 0) - vec3(b.imn.x, 0, b.imn.y), lot.u) > -2.f) fence(ch, ground(lot.len - 0.02f, from), ground(lot.len - 0.02f, -back), y0, side, c, h, q); }
    }
    // ---- things people have
    if (garage) { const int n = q.irange(1, 2); for (int i = 0; i < n; i++) { const vec2 p = ground(drive + 2.35f + i * 0.72f, -deep + 0.55f); if (drive + 2.7f + i * 0.72f < lot.len - 0.4f) bin(ch, vec3(p.x, y0, p.y), std::atan2(lot.n.x, lot.n.z) + q.range(-0.15f, 0.15f), i ? rgb(0x2b5fa0) : rgb(0x2f4a34)); } }
    if (deep > 3.f && q.chance(0.45f)) { const float u = door + q.range(1.9f, 2.6f) * (garage ? -1.f : 1.f); const int n = q.irange(1, 3); const vec3 c = q.chance(0.6f) ? rgb(0xe9e6de) : rgb(0x3f7f6a); for (int i = 0; i < n; i++) { const vec2 p = ground(u + i * 0.75f, -deep + 1.5f + q.range(-0.3f, 0.3f)); chair(ch.trim, vec3(p.x, y0, p.y), std::atan2(lot.n.x, lot.n.z) + q.range(-0.7f, 0.7f), c); } }
    if (q.chance(0.35f)) { const vec2 p = ground(q.range(0.8f, 1.6f), -deep + q.range(0.4f, 1.6f)); ch.trim.addSphere(vec3(p.x, y0 + 0.80f, p.y), 0.26f, 7, rgb(0x1c1c1e), MatParams(MAT_PAINT)); for (float a : {0.f, 2.1f, 4.2f}) ch.trim.addTube(vec3(p.x + std::cos(a) * 0.28f, y0, p.y + std::sin(a) * 0.28f), vec3(p.x, y0 + 0.70f, p.y), 0.012f, 0.012f, 3, rgb(0x505254), MatParams(MAT_PAINT)); }
    if (deep > 2.4f) { const vec2 p = ground(door + 1.15f, edge + 0.55f); ch.trim.addBox(vec3(p.x, y0 + 0.52f, p.y), vec3(0.04f, 0.52f, 0.04f), wood, MatParams()); ch.trim.addBox(vec3(p.x, y0 + 1.12f, p.y), glm::abs(lot.n) * 0.24f + glm::abs(lot.u) * 0.10f + vec3(0, 0.10f, 0), q.chance(0.5f) ? rgb(0xd8d8d4) : rgb(0x2a2c30), MatParams(MAT_PAINT)); }
    // ---- plants: big leaves by the fence, shrubs under the windows, a red tree now and then
    auto plant = [&](PlantKind k, float u, float out, float h, float hard) {
        const vec2 p = ground(u, out); if (u < 0.6f || u > lot.len - 0.6f || std::fabs(u - door) < 1.2f || (garage && std::fabs(u - drive) < 2.4f)) return;
        for (auto& o : ch.plants) if (glm::length(vec2(o.pos.x, o.pos.z) - p) < (hard > 0 ? 4.f : 1.0f)) return;
        addPlant(ch, k, vec3(p.x, y0 - 0.02f, p.y), h, q, 0); if (hard > 0) ch.boxes.push_back({vec3(p.x, y0 + 1.6f, p.y), vec3(hard, 1.6f, hard)});
    };
    if (deep > 2.2f) {
        if (q.chance(0.55f)) { const bool left = q.chance(0.6f); const int n = q.irange(2, 4); for (int i = 0; i < n; i++) plant(PlantKind::Banana, (left ? 1.1f : lot.len - 1.1f) + (left ? 1.f : -1.f) * i * 1.25f, edge - q.range(0.9f, 2.0f), q.range(2.6f, 4.4f), 0); }
        if (q.chance(0.20f) && deep > 3.5f) plant(PlantKind::Flame, q.chance(0.5f) ? 2.6f : lot.len - 2.6f, -deep * 0.5f, q.range(5.f, 7.f), 0.2f);
    }
    if (q.chance(0.65f)) for (float u = off + 0.6f; u < off + house.len; u += q.range(0.9f, 1.7f)) if (q.chance(0.6f)) plant(PlantKind::Bush, u, -deep + 0.45f, q.range(0.7f, 1.25f), 0);
    const int weeds = q.irange(1, 5); for (int i = 0; i < weeds; i++) plant(PlantKind::Bush, q.range(0.7f, lot.len - 0.7f), kind == Fence::None ? edge - 0.3f : edge + 0.05f, q.range(0.35f, 0.7f), 0);
}

// ---- the street itself
struct PoleEnd { int node; vec3 top; vec2 u, side; }; // the last pole before a crossing: u points at the crossing
std::vector<PoleEnd> ends;
constexpr float POLE = 9.2f, ARM = 0.95f;

void wire(Gen& g, vec3 a, vec3 b, float sag, float r) {
    MeshBuilder& m = g.chunk((vec2(a.x, a.z) + vec2(b.x, b.z)) * 0.5f).front; const int n = glm::length(b - a) > 16.f ? 7 : 4; vec3 p = a;
    for (int i = 1; i <= n; i++) { const float t = i / (float)n; vec3 q = glm::mix(a, b, t) - vec3(0, sag * 4.f * t * (1 - t), 0); m.addTube(p, q, r, r, 3, rgb(0x15161a), MatParams()); p = q; }
}
void span(Gen& g, vec3 a, vec3 b, vec2 side, vec2 side2) { // three thin ones on the arm, the thick bundle below
    const float L = glm::length(b - a);
    for (float s : {-1.f, 0.05f, 1.f}) wire(g, a + vec3(side.x, 0.14f, side.y) * vec3(s * ARM, 1, s * ARM), b + vec3(side2.x, 0.14f, side2.y) * vec3(s * ARM, 1, s * ARM), L * L * 0.00055f, 0.023f);
    wire(g, a - vec3(0, 1.75f, 0), b - vec3(0, 1.75f, 0), L * L * 0.0008f, 0.034f);
}

bool quiet(const Gen& g, const RoadEdge& e, vec2 a, vec2 b) { // a street of houses
    const vec2 m = (a + b) * 0.5f; const District d = g.w.districtAt(m.x, m.y);
    return e.type == RoadType::Street && !e.bridge && !e.boulevard && !e.rural && (d == District::Residential || d == District::Islet || (d == District::Glades && glades_homes::reserved(m)));
}
// Which side of the road the poles are on: the same all the way along it. 0: none here.
float poleSide(vec2 dir, vec2 p) { const bool alongX = std::fabs(dir.x) > std::fabs(dir.y); const uint32_t h = hash2i((int)std::lround(alongX ? p.y : p.x), alongX, 613); return alongX || h % 5 < 2 ? (h >> 4 & 1 ? 1.f : -1.f) : 0.f; }

void street(Gen& g, const RoadEdge& e, vec2 pa, vec2 pb, float ya, float yb) {
    const float L = glm::length(pb - pa), hw = e.width * 0.5f; if (L < 24.f || BARE) return;
    const vec2 dir = (pb - pa) / L, side(-dir.y, dir.x); Rng q(hash2i((int)(pa.x + pb.x), (int)(pa.y + pb.y), 5519));
    const float from = 7.f, to = L - 7.f;
    for (float sg : {-1.f, 1.f}) for (float s = from; s < to - 0.5f; s += 6.f) { // grass along the kerb, worn to earth here and there
        const float s1 = std::min(s + 6.f, to); const vec2 m = pa + dir * ((s + s1) * 0.5f) + side * (sg * (hw + 0.8f));
        if (onRoad(g, m, 1.2f, &e) || q.chance(0.10f) || g.byEntrance(m, 1.9f)) continue;
        ChunkData& ch = g.chunk(m); const float y = lerpf(ya, yb, (s + s1) * 0.5f / L) + 0.162f; const vec2 a = pa + dir * s + side * (sg * (hw + 0.16f)), d = dir * (s1 - s), o = side * (sg * (DEPTH - 0.16f));
        const vec3 A(a.x, y, a.y), D(d.x, 0, d.y), O(o.x, 0, o.y); const vec3 c = q.chance(0.2f) ? rgb(0x7a6c4c) : rgb(0x55643a);
        if (sg > 0) ch.main.addQuad(A, A + O, A + O + D, A + D, c, MatParams(MAT_TERRAIN)); else ch.main.addQuad(A, A + D, A + D + O, A + O, c, MatParams(MAT_TERRAIN));
        const int junk = q.irange(-2, 4); // paper, cups, leaves
        for (int i = 0; i < junk; i++) { const vec2 p = pa + dir * q.range(s, s1) + side * (sg * (hw + q.range(-0.7f, 1.9f))); const bool low = std::fabs(glm::dot(p - pa, side)) < hw; static const uint32_t J[] = {0xd8d4c8, 0xb89a6a, 0xe8e4dc, 0x8a6a44, 0x3a6a9a, 0xa83a2c}; const float r = q.range(0.05f, 0.17f);
            ch.trim.addBox(vec3(p.x, y + (low ? -0.115f : 0.012f), p.y), vec3(r, 0.006f + 0.03f * q.f() * q.f(), r * q.range(0.5f, 1.f)), rgb(J[q.irange(0, 5)]), MatParams(), q.range(0, 3.f)); }
        if (q.chance(0.35f)) { const vec2 p = m + dir * q.range(-2.f, 2.f); addPlant(ch, PlantKind::Bush, vec3(p.x, y - 0.03f, p.y), q.range(0.3f, 0.6f), q, 0); }
    }
    const float ps = poleSide(dir, pa); if (ps == 0.f) return;
    std::vector<vec3> tops; const vec2 out = side * ps;
    for (float s = LAMP_FIRST + 18.f; s < L - 12.f; s += LAMP_EVERY * 1.5f) {
        const vec2 p = pa + dir * s + out * (hw + 1.05f); if (onRoad(g, p, 0.8f, &e)) continue;
        ChunkData& ch = g.chunk(p); const float y = lerpf(ya, yb, s / L) + 0.15f; const vec3 lean(q.range(-0.10f, 0.10f), 0, q.range(-0.10f, 0.10f)), foot(p.x, y - 0.1f, p.y), top = foot + vec3(0, POLE + 0.1f, 0) + lean; const vec3 brown = rgb(0x6b5744) * q.range(0.85f, 1.1f);
        ch.detail.addTube(foot, top + vec3(0, 0.35f, 0), 0.165f, 0.115f, 7, brown, MatParams(MAT_DEFAULT, 0, 7));
        const mat3 R(vec3(side.x, 0, side.y), vec3(0, 1, 0), vec3(dir.x, 0, dir.y)); ch.detail.addOrientedBox(top, vec3(ARM + 0.15f, 0.06f, 0.05f), R, brown * 0.9f, MatParams());
        for (float k : {-1.f, 0.05f, 1.f}) ch.trim.addCylinder(top + vec3(side.x, 0, side.y) * (k * ARM) + vec3(0, 0.05f, 0), 0.035f, 0.10f, 5, rgb(0x9aa2a0), MatParams(MAT_PAINT));
        if (q.chance(0.35f)) { const vec3 c = top - vec3(0, 1.35f, 0) + vec3(out.x, 0, out.y) * 0.36f; ch.detail.addCylinder(c - vec3(0, 0.45f, 0), 0.24f, 0.90f, 8, rgb(0x8d9290), MatParams(MAT_PAINT)); ch.trim.addTube(c + vec3(0, 0.45f, 0), top + vec3(side.x, 0, side.y) * 0.4f, 0.012f, 0.012f, 3, rgb(0x15161a), MatParams()); }
        ch.boxes.push_back({vec3(p.x, y + 2.2f, p.y), vec3(0.17f, 2.2f, 0.17f)}); tops.push_back(top);
        int lines = 0; for (auto& f : g.footprints) { // into the nearest houses
            const vec2 r = p - f.c, c = f.c + glm::clamp(r, -f.half, f.half); const float far_ = glm::length(p - c); if (lines > 2 || far_ > 24.f || far_ < 3.f || f.half.x > 9.f || f.half.y > 9.f) continue;
            wire(g, top - vec3(0, 1.75f, 0), vec3(c.x, y + 3.25f, c.y), 0.45f, 0.020f); lines++;
        }
    }
    for (size_t i = 0; i + 1 < tops.size(); i++) if (glm::length(tops[i + 1] - tops[i]) < 80.f) span(g, tops[i], tops[i + 1], side, side);
    if (!tops.empty()) { ends.push_back({e.a, tops.front(), -dir, side}); ends.push_back({e.b, tops.back(), dir, side}); }
}
void acrossCrossings(Gen& g) {
    for (size_t i = 0; i < ends.size(); i++) for (size_t j = i + 1; j < ends.size(); j++) {
        const PoleEnd &a = ends[i], &b = ends[j]; if (a.node != b.node || glm::dot(a.u, b.u) > -0.95f || glm::length(a.top - b.top) > 75.f) continue;
        span(g, a.top, b.top, a.side, glm::dot(a.side, b.side) < 0 ? -b.side : b.side);
    }
    ends.clear();
}
} // namespace hood
