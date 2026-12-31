// The street side of buildings: doors, canopies, awnings, lettered signs, balconies, ledges and what stands on roofs.
// Only looks: nothing here collides, and it draws its own random numbers from the building's position, so the map
// (lots, missions, parked cars) stays the same whatever is changed here. Included by worldgen.cpp.
// The windows themselves are drawn by the shader; windowShape() has to agree with MAT_FACADE in mesh_body.glsl.

// One wall seen from outside: u metres to the right, v metres up from the pavement, o metres out from the wall.
struct Wall {
    vec3 o0, u, n; float len;
    vec3 at(float uu, float v, float out) const { return o0 + u * uu + n * out + vec3(0, v, 0); }
    vec3 half(float hu, float hv, float ho) const { return glm::abs(u) * hu + glm::abs(n) * ho + vec3(0, hv, 0); }
    void box(MeshBuilder& m, float uu, float v, float out, float hu, float hv, float ho, vec3 col, MatParams mp = MatParams(), bool under = false) const {
        // only the faces that can be seen: never the back, no ends on thin strips, no top on what is overhead and flat to the wall
        float a = uu - hu, b = uu + hu, lo = v - hv, hi = v + hv, in = out - ho, ot = out + ho;
        quad(m, a, b, lo, hi, ot, col, mp);
        if (ho > 0.07f || hu < 0.3f) { m.addQuad(at(b, lo, ot), at(b, lo, in), at(b, hi, in), at(b, hi, ot), col, mp); m.addQuad(at(a, lo, in), at(a, lo, ot), at(a, hi, ot), at(a, hi, in), col, mp); }
        if (v < 2.f || ho > 0.13f) m.addQuad(at(a, hi, ot), at(b, hi, ot), at(b, hi, in), at(a, hi, in), col, mp);
        if (under || (v > 2.f && ho > 0.13f)) m.addQuad(at(a, lo, in), at(b, lo, in), at(b, lo, ot), at(a, lo, ot), col, mp);
    }
    // a thin sheet standing free of the wall, seen from both sides
    void sheet(MeshBuilder& m, float u0, float u1, float v0, float v1, float out, vec3 col, MatParams mp) const {
        quad(m, u0, u1, v0, v1, out + 0.01f, col, mp);
        m.addQuad(at(u1, v0, out - 0.01f), at(u0, v0, out - 0.01f), at(u0, v1, out - 0.01f), at(u1, v1, out - 0.01f), col, mp);
    }
    void quad(MeshBuilder& m, float u0, float u1, float v0, float v1, float out, vec3 col, MatParams mp) const {
        m.addQuad(at(u0, v0, out), at(u1, v0, out), at(u1, v1, out), at(u0, v1, out), col, mp);
    }
};
Wall wallOf(vec2 mn, vec2 mx, float y, int side) { // the same four walls, in the same order, as addBoxSides
    switch (side) {
    case 0: return {{mn.x, y, mx.y}, {1, 0, 0}, {0, 0, 1}, mx.x - mn.x};
    case 1: return {{mx.x, y, mn.y}, {-1, 0, 0}, {0, 0, -1}, mx.x - mn.x};
    case 2: return {{mx.x, y, mx.y}, {0, 0, -1}, {1, 0, 0}, mx.y - mn.y};
    default: return {{mn.x, y, mn.y}, {0, 0, 1}, {-1, 0, 0}, mx.y - mn.y};
    }
}

struct WindowShape { float w, h, frame, sill; }; // cell width, storey height, wall beside the pane, height of its foot (parts of a cell)
WindowShape windowShape(uint8_t style, uint8_t seed) {
    static const float W[4][4] = {{2.2f, 1.7f, 3.0f, 2.6f}, {1.6f, 1.4f, 2.1f, 1.8f}, {2.2f, 2.8f, 1.8f, 3.2f}, {3.0f, 2.0f, 4.0f, 1.5f}};
    static const float F[4] = {0.16f, 0.24f, 0.09f, 0.20f}, S[4] = {0.25f, 0.20f, 0.30f, 0.08f};
    int k = seed & 3;
    return {W[style & 3][k], style == 2 ? 4.2f : 3.4f, style == 3 ? 0.04f : F[k], S[k]};
}

// Letters out of flat strips; cap: height of the capitals. Returns the width.
float letters(MeshBuilder& m, const Wall& w, const char* s, float u, float v, float out, float cap, vec3 col, MatParams mp) {
    struct V { float x, y, z; uint32_t c; };
    static std::vector<V> buf(4 * 400);
    int n = stb_easy_font_print(0, 0, const_cast<char*>(s), nullptr, buf.data(), (int)(buf.size() * sizeof(V)));
    float k = cap / 7.f, wide = stb_easy_font_width(const_cast<char*>(s)) * k;
    for (int i = 0; i < n; i++) {
        const V &a = buf[i * 4], &b = buf[i * 4 + 2];
        w.quad(m, u - wide * 0.5f + a.x * k, u - wide * 0.5f + b.x * k, v + (7.f - b.y) * k, v + (7.f - a.y) * k, out, col, mp);
    }
    return wide;
}

// By trade, in the order of shopRoom() in mesh_body.glsl, which paints the matching room behind the glass.
const char* const SHOPS[6][6] = {
    {"COASTLINE", "SOL SURF", "THRIFT", "LUCIA MODA", "KICKS", "DENIM & CO"},                    // clothes
    {"MINI MART", "LIQUOR", "PHARMACY", "BAIT & TACKLE", "PET CORNER", "FRESH FRUIT"},           // shelves of goods
    {"CAFE ALBA", "PIZZERIA", "NOODLE BAR", "TACOS", "BAKERY", "JUICE BAR"},                     // tables and a counter
    {"ELECTRONICS", "PHONES", "ARCADE", "HI-FI", "CAMERAS", "GAME VAULT"},                       // screens
    {"GALLERY", "RECORDS", "FRAMES", "TATTOO", "TRAVEL", "REALTY"},                              // pictures on white walls
    {"LAUNDRY", "BARBER", "DENTIST", "NAILS", "COPY SHOP", "OPTICIAN"}};                         // machines and mirrors
const char* const SHOPS_BRAVA[6][6] = { // the island dresses for the evening: same trades, other names
    {"CORAL ROOM", "LINEN & SALT", "BRAVA SWIM", "MAREA MODA", "PALMA HATS", "SANDALIA"},
    {"ISLAND RUM CO", "MANGO MARKET", "CIGARROS", "REEF & TACKLE", "SUN APOTHECARY", "FLORES"},
    {"BAR NEPTUNO", "CASA OSTRA", "CEVICHE 88", "THE LIME HOUSE", "GELATO MIRO", "CAFE CORAL"},
    {"CLUB AZURA", "NEON LAGOON", "JUKEBOX", "SALON DISCO", "KARAOKE KAI", "VELVET TIDE"},
    {"GALERIA SOL", "DECO PRINTS", "PEARL DIVER", "ISLA TATTOO", "BOAT CHARTERS", "VINYL BAY"},
    {"BRISA SPA", "CORTE BARBER", "SHELL NAILS", "SURF WAX", "SUNSET SALON", "LA LAVANDA"}};
const uint32_t PAL_BRAVA[] = {0xe8735a, 0x2fa8a0, 0xf0a83c, 0xe98aa0, 0x3f8fb0, 0xf2c878, 0xd85a4a};       // coral, turquoise, amber, rose
const uint32_t NEON_BRAVA[] = {0xff7a5c, 0x3ce0d0, 0xffb040, 0xff6aa8};
inline int shopTrade(int bay, uint8_t seed) { return (bay * 5 + bay / 3 * 2 + seed) % 6; } // the same sum as in the shader
const char* const HOTELS[] = {"THE CORALINE", "HOTEL AZUL", "SEAGRASS", "THE FLAMENCO", "TIDEWATER", "HOTEL MARLIN", "PALMERA", "THE LAGUNA", "SUNDIAL", "HOTEL MIRA"};
const char* const FIRMS[] = {"CALUSA", "ORBEX", "GULFCO", "MERIDIAN", "TIDELINE", "NOVAPORT", "HALCYON", "SOLACE LIFE", "BRICKELL & ROWE", "ARGENT", "KEYSTAR", "PELICAN AIR"};
const char* const BOARDS[] = {"DRINK SOLA COLA", "INJURED? CALL LOU", "ORBEX PHONES", "CALUSA BANK", "RADIO TIDE 98.1", "PELICAN AIR", "SUNSET MOTORS", "STARLITE DINER"};
template <size_t N> const char* pickName(Rng& q, const char* const (&a)[N]) { return a[q.next() % N]; }

const uint32_t PAL_AWNING[] = {0xa83a34, 0x2f6a5a, 0x31527a, 0xc79a3a, 0x7a3a5a, 0x3a3d42, 0xd8d0bc};

// A door with its frame, glass and handles, the step in front and a canopy over it.
void entrance(BuildCtx& b, const Wall& w, float u, vec3 trim, Rng& q, bool grand) {
    MeshBuilder& t = b.c.trim;
    float hw = grand ? 1.7f : 1.0f, hgt = grand ? 2.75f : 2.35f;
    vec3 dark = rgb(0x2a2c30);
    w.box(t, u, hgt * 0.5f + 0.1f, 0.05f, hw + 0.28f, hgt * 0.5f + 0.22f, 0.07f, trim);            // surround
    w.box(t, u, hgt * 0.5f, 0.10f, hw, hgt * 0.5f, 0.05f, dark, MatParams(MAT_PAINT));
    int leaves = grand ? 4 : 2;
    for (int i = 0; i < leaves; i++) {
        float lw = 2.f * hw / leaves, c = u - hw + lw * (i + 0.5f);
        w.quad(t, c - lw * 0.42f, c + lw * 0.42f, 0.28f, hgt - 0.12f, 0.158f, rgb(0x28323a), MatParams(MAT_GLASS));
        w.box(t, c + (i & 1 ? -1.f : 1.f) * lw * 0.32f, 1.05f, 0.19f, 0.018f, 0.26f, 0.018f, rgb(0xb8b4a8), MatParams(MAT_PAINT));
    }
    w.box(t, u, 0.03f, 0.55f, hw + 0.3f, 0.03f, 0.5f, rgb(0x6a6660));                               // mat
    float out = grand ? 1.5f : 0.75f;
    w.box(b.c.front, u, hgt + 0.42f, out, hw + (grand ? 0.9f : 0.4f), 0.10f, out, grand ? dark : trim * 0.9f, MatParams(), true);
    w.box(t, u, hgt + 0.31f, out, hw * 0.7f, 0.015f, out * 0.35f, rgb(0xffe6bc), MatParams(MAT_EMISSIVE, 2), true); // its lamp
    if (grand) for (float s : {-1.f, 1.f}) w.box(t, u + s * (hw + 0.55f), (hgt + 0.32f) * 0.5f, 2.6f, 0.07f, (hgt + 0.32f) * 0.5f, 0.07f, rgb(0x8c9094), MatParams(MAT_PAINT));
    if (q.chance(0.6f)) for (float s : {-1.f, 1.f}) { // planters
        w.box(t, u + s * (hw + 0.75f), 0.28f, 0.45f, 0.28f, 0.28f, 0.28f, rgb(0x8a8276));
        w.box(t, u + s * (hw + 0.75f), 0.80f, 0.45f, 0.24f, 0.26f, 0.24f, rgb(0x4a6a34), MatParams(MAT_FOLIAGE));
    }
}

void awning(MeshBuilder& m, const Wall& w, float u, float hw, float top, vec3 col) {
    const int S = std::max(2, (int)(hw * 2.f / 0.95f)); const float drop = 0.75f, out = 1.25f;
    for (int i = 0; i < S; i++) {
        float a = u - hw + 2 * hw * i / S, c = u - hw + 2 * hw * (i + 1) / S;
        vec3 k = i & 1 ? rgb(0xe6e0d2) : col;
        vec3 p0 = w.at(a, top, 0.03f), p1 = w.at(c, top, 0.03f), q0 = w.at(a, top - drop, out), q1 = w.at(c, top - drop, out);
        m.addQuad(q0, q1, p1, p0, k, MatParams());
        w.quad(m, a, c, top - drop - 0.22f, top - drop, out, k * 0.95f, MatParams());
    }
    m.addQuad(w.at(u - hw, top - 0.01f, 0.03f), w.at(u + hw, top - 0.01f, 0.03f), w.at(u + hw, top - drop - 0.01f, out), w.at(u - hw, top - drop - 0.01f, out), col * 0.5f, MatParams()); // from below
}

// A barrel of canvas over a window: a quarter circle out from the wall, with half-round ends.
void archAwning(MeshBuilder& m, const Wall& w, float u, float hw, float top, vec3 col) {
    const float R = 1.05f, foot = top - 0.92f; const int S = 5; const vec3 pale = rgb(0xf4ead8);
    for (int i = 0; i < S; i++) {
        const float a = PI * 0.5f * i / S, b = PI * 0.5f * (i + 1) / S;
        const float o0 = R * std::cos(a), v0 = foot + 0.92f * std::sin(a), o1 = R * std::cos(b), v1 = foot + 0.92f * std::sin(b);
        m.addQuad(w.at(u - hw, v0, o0), w.at(u + hw, v0, o0), w.at(u + hw, v1, o1 + 0.02f), w.at(u - hw, v1, o1 + 0.02f), i == 0 ? pale : col * (0.86f + 0.05f * i), MatParams());
        for (float s : {-1.f, 1.f}) { // the ends, a fan of thin slices
            const vec3 c = w.at(u + s * hw, foot, 0.02f), p = w.at(u + s * hw, v0, o0), q = w.at(u + s * hw, v1, o1);
            if (s > 0) m.addQuad(c, p, q, c, col * 0.8f, MatParams()); else m.addQuad(c, q, p, c, col * 0.8f, MatParams());
        }
    }
    w.quad(m, u - hw, u + hw, foot - 0.16f, foot, R, col * 0.95f, MatParams());
    m.addQuad(w.at(u - hw, foot, 0.03f), w.at(u + hw, foot, 0.03f), w.at(u + hw, foot, R), w.at(u - hw, foot, R), col * 0.5f, MatParams());
}

// Shops, doors and signs along the pavement. The shader paints a pane in every 6 m bay from the left end of the wall.
void groundFloor(BuildCtx& b, const Wall& w, vec3 col, vec3 trim, Rng& q, bool shops, uint8_t seed) {
    MeshBuilder& t = b.c.trim;
    int bays = std::max(1, (int)(w.len / 6.f)), door = q.irange(0, bays - 1);
    const bool brava = b.d == District::Brava;
    w.box(b.c.front, w.len * 0.5f, 0.28f, 0.03f, w.len * 0.5f, 0.28f, 0.05f, brava ? rgb(PAL_BRAVA[seed % 7]) * 0.8f : trim * 0.62f); // plinth
    if (brava && shops) { // three thin lines run round the front above the shops, the top one lit after dark
        const vec3 line = rgb(NEON_BRAVA[seed % 4]);
        for (int k = 0; k < 2; k++) w.box(b.c.front, w.len * 0.5f, 4.12f + k * 0.16f, 0.05f, w.len * 0.5f, 0.035f, 0.06f, rgb(PAL_BRAVA[(seed + 1) % 7]));
        w.box(b.c.front, w.len * 0.5f, 4.48f, 0.07f, w.len * 0.5f, 0.05f, 0.06f, line, MatParams(MAT_NEON, 0, 0, seed));
    }
    for (int i = 0; i < bays; i++) {
        float c = std::min(i * 6.f + 3.f, w.len - 1.6f);
        if (i == door) { entrance(b, w, c, trim, q, false); continue; }
        if (!shops) continue;
        const float hw = 2.5f;
        for (float s : {-1.f, 0.f, 1.f}) w.box(t, c + s * hw, 1.8f, 0.04f, 0.05f, 1.2f, 0.05f, rgb(0x34363a), MatParams(MAT_PAINT)); // window bars
        vec3 ac = pick(q, PAL_AWNING);
        bool lit = q.chance(0.45f); int look = q.irange(0, 5);
        const char* name = pickName(q, brava ? SHOPS_BRAVA[shopTrade(i, seed)] : SHOPS[shopTrade(i, seed)]);
        if (brava) ac = rgb(PAL_BRAVA[(seed + i * 3) % 7]); // colours by the house, not by the draw, so the draws stay the same
        vec3 back = lit ? rgb(0x1c1e22) : ac, ink = lit ? pick(q, PAL_NEON) : rgb(0xf0e8d6);
        if (brava) { if (lit) ink = rgb(NEON_BRAVA[(seed + i) % 4]); back = lit ? rgb(0x223438) : ac; }
        if (look < 5) {
            w.box(b.c.front, c, 3.62f, 0.12f, hw, 0.38f, 0.10f, back);
            letters(t, w, name, c, 3.40f, 0.235f, 0.42f, ink, lit ? MatParams(MAT_NEON, 0, 0, (uint8_t)q.next()) : MatParams());
        }
        if (look > 1) {
            if (brava && look != 3) archAwning(b.c.front, w, c, hw, 3.12f, ac); else awning(b.c.front, w, c, hw, 3.12f, ac);
            const vec3 lo = w.at(c - hw, 2.20f, 0.f), hi = w.at(c + hw, 3.12f, 1.25f); // so the camera stays out from under it
            b.c.boxes.push_back({(lo + hi) * 0.5f, glm::abs(hi - lo) * 0.5f});
        }
        if (q.chance(0.22f)) { // a small sign that sticks out over the pavement, read from both sides
            float at = c + hw + 0.25f;
            w.box(t, at, 3.0f, 0.62f, 0.05f, 0.42f, 0.55f, back);
            for (float s : {-1.f, 1.f}) {
                Wall f{w.at(at + s * 0.06f, 0, s > 0 ? 1.17f : 0.07f), w.n * -s, w.u * s, 1.1f};
                letters(t, f, q.chance(0.5f) ? "OPEN" : "SALE", 0.55f, 2.88f, 0.f, 0.26f, ink, MatParams(MAT_NEON, 0, 0, 3));
            }
        }
    }
}

// Balconies run along a few windows of every storey above the first.
void balconies(BuildCtx& b, const Wall& w, float height, const WindowShape& s, vec3 col, Rng& q) {
    int cols = (int)(w.len / s.w), run = std::max(1, (int)std::lround(q.range(2.4f, 5.0f) / s.w)), gap = q.irange(1, 2), glass = q.chance(0.5f);
    if (cols < run) return;
    int first = q.irange(0, std::min(1, cols - run)); float out = q.range(0.5f, 0.75f);
    vec3 rail = glass ? rgb(0x9ab4bc) : rgb(0x3a3d42);
    int left = 70;
    for (int fl = 1; (fl + 1) * s.h < height - 0.6f; fl++)
        for (int c = first; c + run <= cols && left > 0; c += run + gap, left--) {
            float u = (c + run * 0.5f) * s.w, hu = run * s.w * 0.5f - 0.12f, v = fl * s.h + s.sill * s.h * 0.3f - 0.05f;
            w.box(b.c.front, u, v, out, hu, 0.08f, out, col * 0.92f, MatParams(), true);
            float edge = out * 2 - 0.03f; MatParams paint(MAT_PAINT);
            if (glass) w.sheet(b.c.front, u - hu, u + hu, v + 0.12f, v + 1.0f, edge, rail, paint);
            else {
                w.sheet(b.c.front, u - hu, u + hu, v + 0.95f, v + 1.03f, edge, rail, paint);
                if (fl <= 4) for (float k = -hu; k <= hu + 0.01f; k += 0.42f) w.quad(b.c.trim, u + k - 0.015f, u + k + 0.015f, v + 0.08f, v + 0.95f, edge, rail, MatParams());
                else w.sheet(b.c.front, u - hu, u + hu, v + 0.45f, v + 0.49f, edge, rail, paint);
            }
            if (fl <= 8) for (float e : {-1.f, 1.f}) { // the ends
                Wall side{w.at(u + e * hu, 0, e > 0 ? edge : 0.f), w.n * -e, w.u * e, edge};
                side.sheet(b.c.trim, 0, edge, glass ? v + 0.12f : v + 0.93f, v + 1.0f, 0, rail, paint);
            }
        }
}

void roofBoard(BuildCtx& b, const Wall& w, float roof, Rng& q) { // an advertising board on legs
    if (w.len < 13.f) return;
    float c = w.len * 0.5f, v = roof + 3.1f; vec3 bg = pick(q, PAL_AWNING);
    w.box(b.c.front, c, v, -1.2f, 5.6f, 1.6f, 0.12f, bg);
    w.sheet(b.c.front, c - 5.6f, c + 5.6f, v - 1.6f, v + 1.6f, -1.33f, rgb(0x55585c), MatParams());
    w.box(b.c.front, c, v - 1.7f, -1.2f, 5.7f, 0.08f, 0.2f, rgb(0x404448));
    for (float s : {-4.f, 0.f, 4.f}) w.box(b.c.front, c + s, roof + 0.8f, -1.4f, 0.1f, 0.8f, 0.1f, rgb(0x404448));
    const char* s = pickName(q, BOARDS);
    float cap = std::min(1.3f, 10.2f / std::max(1.f, stb_easy_font_width(const_cast<char*>(s)) / 7.f));
    letters(b.c.front, w, s, c, v - cap * 0.5f, -1.07f, cap, bg.x + bg.y + bg.z > 1.2f ? rgb(0x2a2622) : rgb(0xf6efdc), MatParams());
    for (float k : {-3.f, 3.f}) w.box(b.c.trim, c + k, v - 1.9f, -0.5f, 0.35f, 0.06f, 0.14f, rgb(0xfff0c8), MatParams(MAT_EMISSIVE, 2));
}

void waterTank(BuildCtx& b, vec3 p) {
    for (float x : {-0.8f, 0.8f}) for (float z : {-0.8f, 0.8f}) b.c.front.addBox(p + vec3(x, 0.9f, z), vec3(0.08f, 0.9f, 0.08f), rgb(0x4a4642), MatParams());
    b.c.front.addCylinder(p + vec3(0, 1.8f, 0), 1.35f, 2.2f, 10, rgb(0x7a5f48), MatParams());
    b.c.front.addCylinder(p + vec3(0, 4.0f, 0), 1.45f, 0.8f, 10, rgb(0x55504a), MatParams(), 0.05f);
}

enum class Front { Tower, Midrise, Hotel };
// Dress the sides of a building that face a street. mn, mx, height: its lowest box; roof: where that box ends.
void dressFront(BuildCtx& b, vec2 mn, vec2 mx, float height, vec3 col, uint8_t style, uint8_t seed, Front kind, bool roof = true) {
    Rng q(hash2i((int)std::lround(mn.x * 3), (int)std::lround(mn.y * 3), 5171));
    const float y = b.y + 0.15f;
    WindowShape s = windowShape(style, seed);
    vec3 trim = glm::mix(col, q.chance(0.5f) ? rgb(0xe8e2d4) : rgb(0x6a645c), 0.55f);
    bool homes = kind == Front::Hotel || (kind == Front::Midrise && style != 3 && q.chance(0.6f)), shops = kind != Front::Hotel;
    bool ledges = q.chance(0.55f), named = q.chance(0.4f), board = roof && kind == Front::Midrise && height < 30 && q.chance(0.22f);
    const char* firm = pickName(q, FIRMS); int best = -1; float bestLen = 0;
    bool street[4];
    for (int i = 0; i < 4; i++) {
        Wall w = wallOf(mn, mx, y, i);
        float gap = i == 0 ? b.imx.y - mx.y : i == 1 ? mn.y - b.imn.y : i == 2 ? b.imx.x - mx.x : mn.x - b.imn.x;
        street[i] = (gap < 3.f || b.open) && w.len > 7.f;
        if (street[i] && w.len > bestLen) { bestLen = w.len; best = i; }
    }
    for (int i = 0; i < 4; i++) {
        if (!street[i]) continue;
        Wall w = wallOf(mn, mx, y, i);
        if (kind == Front::Hotel && i == b.front) continue; // the hotel does that side itself
        if (style == 3) { // glass from the ground up: one tall lobby
            entrance(b, w, w.len * 0.5f, rgb(0xb8bcc0), q, true);
            w.box(b.c.front, w.len * 0.5f, 4.6f, 0.12f, w.len * 0.5f, 0.35f, 0.16f, col * 0.6f);
            for (float u = 0.25f; u < w.len; u += s.w * 2) w.box(b.c.front, u, height * 0.5f, 0.05f, 0.05f, height * 0.5f, 0.09f, col * 0.55f + vec3(0.03f), MatParams(MAT_PAINT)); // mullions
        } else {
            groundFloor(b, w, col, trim, q, shops, seed);
            w.box(b.c.front, w.len * 0.5f, 4.06f, 0.09f, w.len * 0.5f + 0.1f, 0.09f, 0.14f, trim);
            w.box(b.c.front, w.len * 0.5f, height - 0.22f, 0.14f, w.len * 0.5f + 0.2f, 0.22f, 0.20f, trim);
            if (kind == Front::Tower) for (float u = 0; u <= w.len + 0.01f; u += w.len / std::max(2, (int)(w.len / 7.f))) w.box(b.c.front, u, height * 0.5f + 2, 0.08f, 0.32f, height * 0.5f - 2, 0.12f, glm::mix(col, trim, 0.4f)); // piers
            else if (homes) balconies(b, w, height, s, col, q);
            else {
                if (ledges) for (int f = 2; f * s.h < height - 2; f += 2) w.box(b.c.front, w.len * 0.5f, f * s.h - 0.06f, 0.05f, w.len * 0.5f, 0.07f, 0.08f, trim);
                for (int f = 1; (f + 1) * s.h < std::min(height, 26.f); f++) // air conditioners in some of the windows
                    for (int c = 0; (c + 1) * s.w < w.len; c++)
                        if (q.chance(0.13f)) w.box(b.c.trim, (c + 0.5f) * s.w, (f + s.sill) * s.h + 0.22f, 0.16f, 0.36f, 0.21f, 0.24f, rgb(0xc4c2ba), MatParams(), true);
            }
        }
    }
    if (best < 0) return;
    Wall w = wallOf(mn, mx, y, best);
    if (kind == Front::Tower && named) {
        float cap = clampf(height * 0.028f, 1.5f, 2.6f), wide = stb_easy_font_width(const_cast<char*>(firm)) * cap / 7.f;
        if (wide < w.len * 0.92f) {
            w.box(b.c.front, w.len * 0.5f, height - cap * 1.1f, 0.16f, wide * 0.5f + 0.6f, cap * 0.85f, 0.12f, col * 0.35f);
            letters(b.c.front, w, firm, w.len * 0.5f, height - cap * 1.6f, 0.31f, cap, rgb(0xf4f1e8), MatParams(MAT_NEON, 0, 0, seed));
        }
    }
    if (board) roofBoard(b, w, height, q);
    else if (roof && kind == Front::Midrise && height > 14 && q.chance(0.35f)) waterTank(b, vec3(lerpf(mn.x, mx.x, 0.3f), y + height, lerpf(mn.y, mx.y, 0.65f)));
}

void dressHotel(BuildCtx& b, vec2 mn, vec2 mx, float height, vec3 col, vec3 neon, uint8_t seed, int side) {
    Rng q(hash2i((int)std::lround(mn.x * 3), (int)std::lround(mn.y * 3), 6203));
    Wall w = wallOf(mn, mx, b.y + 0.15f, side); WindowShape s = windowShape(0, seed);
    entrance(b, w, w.len * 0.5f - 3.6f, rgb(0xf0ebe0), q, false);
    const char* name = pickName(q, HOTELS);
    letters(b.c.front, w, name, w.len * 0.5f, 3.42f, 3.02f, 0.75f, neon, MatParams(MAT_NEON, 0, 0, seed)); // standing on the awning's edge
    w.box(b.c.front, w.len * 0.5f, height - 0.2f, 0.16f, w.len * 0.5f + 0.2f, 0.2f, 0.22f, rgb(0xf4efe4));
    Wall l = w, r = w; l.len = w.len * 0.5f - 2.2f; r.o0 = w.at(std::ceil((w.len * 0.5f + 2.2f) / s.w) * s.w, 0, 0); r.len = w.len - std::ceil((w.len * 0.5f + 2.2f) / s.w) * s.w;
    balconies(b, l, height - 1.2f, s, col, q); balconies(b, r, height - 1.2f, s, col, q);
}

void dressHouse(BuildCtx& b, vec2 mn, vec2 mx, vec2 lotMn, vec2 lotMx, float y0, float hgt, vec3 col) {
    Rng q(hash2i((int)std::lround(mn.x * 3), (int)std::lround(mn.y * 3), 7411));
    float gap[4] = {b.imx.y - lotMx.y, lotMn.y - b.imn.y, b.imx.x - lotMx.x, lotMn.x - b.imn.x};
    int side = 0; for (int i = 1; i < 4; i++) if (gap[i] < gap[side]) side = i;
    Wall w = wallOf(mn, mx, y0, side); MeshBuilder& t = b.c.trim;
    vec3 white = rgb(0xeee8dc), door = pick(q, PAL_AWNING);
    bool garage = w.len > 9.f; float d = garage ? w.len * 0.33f : w.len * 0.5f;
    w.box(t, d, 1.08f, 0.05f, 0.62f, 1.12f, 0.06f, white); w.box(t, d, 1.02f, 0.10f, 0.48f, 1.02f, 0.05f, door);
    w.box(t, d + 0.36f, 1.0f, 0.17f, 0.03f, 0.03f, 0.03f, rgb(0xc8a860), MatParams(MAT_PAINT));
    w.quad(t, d - 0.26f, d + 0.26f, 1.4f, 1.85f, 0.155f, rgb(0x28323a), MatParams(MAT_GLASS));
    w.box(b.c.front, d, 0.07f, 0.95f, 1.7f, 0.07f, 0.95f, rgb(0xa8a298));                       // porch
    w.box(b.c.front, d, 2.72f, 0.95f, 1.85f, 0.09f, 1.05f, white, MatParams(), true);
    for (float s : {-1.55f, 1.55f}) w.box(t, d + s, 1.38f, 1.7f, 0.07f, 1.28f, 0.07f, white);
    w.box(t, d + 0.85f, 1.95f, 0.13f, 0.07f, 0.13f, 0.09f, rgb(0xffe2b0), MatParams(MAT_EMISSIVE, 2));
    if (garage) {
        float g = w.len * 0.74f; w.box(t, g, 1.2f, 0.04f, 1.55f, 1.22f, 0.06f, white);
        for (int i = 0; i < 4; i++) w.box(t, g, 0.32f + i * 0.56f, 0.09f, 1.38f, 0.26f, 0.05f, rgb(0xd6d2c8));
    }
    w.box(b.c.front, w.len * 0.5f, hgt - 0.08f, 0.16f, w.len * 0.5f + 0.3f, 0.10f, 0.2f, white); // gutter
    if (q.chance(0.4f)) b.c.front.addBox(vec3(lerpf(mn.x, mx.x, 0.28f), y0 + hgt + 1.3f, lerpf(mn.y, mx.y, 0.35f)), vec3(0.4f, 1.3f, 0.4f), rgb(0x9a6a54), MatParams());
    (void)col;
}
