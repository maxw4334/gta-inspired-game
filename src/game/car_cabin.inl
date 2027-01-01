// Part of CarBuilder (car_mesh.cpp): the detailed cabin, drawn when the camera is near or in the car. The plain one in
// car_mesh.cpp stands in for it farther away. The steering wheel and the needles are meshes of their own, as they move.
// Surfaces use material style 78 (mesh_body.glsl); the seed picks the grain.
enum Grain : uint8_t { PLASTIC, CLOTH, LEATHER, CARPET, WOOD, METAL, SCREEN, CARBON };
static MatParams in(Grain g) { return MatParams(MAT_DEFAULT, 0, 78, g); }
// What the garage can change (CarInterior): mesh.vert swaps the colour and grain of these. MAKER_SEAT and BUCKET_SEAT are the two
// shapes of front seat; the one that is not fitted is folded away there. DOOR: the pattern runs along the car instead of across.
enum Role : uint8_t { SEAT = 1, INSERT, STITCH, TRIM, MAKER_SEAT = 8, BUCKET_SEAT = 16, DOOR = 32 };
static MatParams in(Grain g, int role) { return MatParams(MAT_DEFAULT, (uint8_t)role, 78, g); }

struct Face { vec3 o, X, U, N; }; // a flat face turned to the driver: X to their right, U up
void slab(MeshBuilder& t, const Face& f, float x, float y, float hw, float hh, float thick, vec3 col, MatParams m) const {
    t.addOrientedBox(f.o + f.X * x + f.U * y + f.N * (thick * 0.5f), vec3(hw, hh, thick * 0.5f), mat3(f.X, f.U, f.N), col, m);
}
void disc(MeshBuilder& t, const Face& f, float x, float y, float r0, float r1, float a0, float a1, float lift, vec3 col, MatParams m) const { // angles clockwise from up
    int n = std::max(1, (int)std::ceil((a1 - a0) / 0.30f));
    uint32_t b = (uint32_t)t.verts.size();
    for (int i = 0; i <= n; i++) {
        float a = lerpf(a0, a1, (float)i / n); vec3 dir = f.X * std::sin(a) + f.U * std::cos(a), c = f.o + f.X * x + f.U * y + f.N * lift;
        t.vertex(c + dir * r0, f.N, col, {0, 0}, m, 1.f); t.vertex(c + dir * r1, f.N, col, {0, 0}, m, 1.f);
    }
    bool ccw = glm::dot(glm::cross(f.X, f.U), f.N) > 0;
    for (int i = 0; i < n; i++) { uint32_t k = b + i * 2; if (ccw) t.quad(k, k + 2, k + 3, k + 1); else t.quad(k, k + 1, k + 3, k + 2); }
}
void knob(MeshBuilder& t, const Face& f, float x, float y, float r, float h, vec3 col, MatParams m) const {
    vec3 c = f.o + f.X * x + f.U * y;
    t.addTube(c, c + f.N * h, r * 1.08f, r, 14, col, m);
    disc(t, f, x, y, 0.f, r, 0, 2 * PI, h, col, m);
    disc(t, f, x, y, r * 0.86f, r, 0, 2 * PI, h + 0.0006f, CHROME, in(METAL));
    slab(t, {f.o + f.N * h, f.X, f.U, f.N}, x, y + r * 0.5f, r * 0.08f, r * 0.34f, 0.0015f, WHITE, in(PLASTIC));
}
void vent(MeshBuilder& t, const Face& f, float x, float y, float hw, float hh) const {
    slab(t, f, x, y, hw + 0.005f, hh + 0.005f, 0.004f, CHROME * 0.8f, in(METAL));
    slab(t, f, x, y, hw, hh, 0.0055f, rgb(0x0a0b0c), in(PLASTIC));
    int n = std::max(3, (int)(hh / 0.0055f));
    for (int i = 0; i < n; i++) slab(t, f, x, y - hh + (i + 0.5f) * 2 * hh / n, hw * 0.97f, hh / n * 0.42f, 0.010f, rgb(0x2c2e32), in(PLASTIC));
    slab(t, f, x, y, 0.004f, hh * 0.45f, 0.015f, rgb(0x55585c), in(PLASTIC));
}
// A smooth surface from a function; normals point away from core(p).
template <class F, class C> void surf(MeshBuilder& t, int nu, int nv, F f, C core, vec3 col, MatParams m, int sides = 1, float ao = 1.f) const {
    grid(t, nu, nv, [&](float u, float v) {
        const float e = 0.012f; vec3 p = f(u, v);
        vec3 n = glm::cross(f(std::min(1.f, u + e), v) - f(std::max(0.f, u - e), v), f(u, std::min(1.f, v + e)) - f(u, std::max(0.f, v - e)));
        n = glm::length(n) > 1e-9f ? glm::normalize(n) : vec3(0, 1, 0);
        if (glm::dot(n, p - core(p)) < 0) n = -n;
        return Pt{p, n};
    }, col, m, sides, ao);
}

// The inner face of the doors at a height and a place along the car. lift: how far in from it.
vec3 doorP(float z, float y, float lift) const {
    float a = 1.f, b = 2.f;
    for (int i = 0; i < 18; i++) { float m = (a + b) * 0.5f; if (houseP(m, 0.03f).z > z) a = m; else b = m; }
    return vec3(houseP(a, 0.03f).x - 0.025f - lift, y, z);
}
float waistY(float z) const { return topAt(clampf(z, ringR, ringF)); }

// What tells the driver things. Cheap electric cars have two screens side by side in one housing, dear ones a single bent pane from door
// to passenger, some nothing but a tablet; ordinary new cars a tablet over real dials; older ones a small map in the console or a radio.
enum Look { RADIO, NAV, TABLET, LONE, TWIN, PAIR, WRAP };
int look() const {
    if (is("police") || is("taxi") || is("van") || is("muscle") || form("nineties") || form("barge") || form("classic") || form("station") || form("avant") || form("box") || form("dune") || d.id == "quat") return RADIO;
    if (form("lakeland")) return TWIN;
    if (d.id == "exec" || d.id == "grand" || d.id == "slope" || d.id == "ix") return WRAP;
    if (d.id == "lift" || d.id == "facet") return LONE;
    return d.ev ? PAIR : modern() ? TABLET : NAV;
}
// A lit page on a face. Each car has up to three: the large one, the one behind the wheel and a strip on the radio, each at its own place in the picture.
void page(const Face& f, float x, float y, float hw, float hh, float lift, int which) const {
    vec2 size, at; if (which == 0) { size = hw / hh > 1024.f / 336 ? vec2(1024, 1024 * hh / hw) : vec2(336 * hw / hh, 336); at = vec2(0); out.wide = size; } else if (which == 1) { size = vec2(240 * hw / hh, 240); at = vec2(0, 344); out.dial = size; } else { size = vec2(400, 400 * hh / hw); at = vec2(620, 344); out.strip = size; }
    const vec2 k(1024, 768), a = at / k, b = (at + size) / k; auto p = [&](float u, float v) { return f.o + f.X * (x + u * hw) + f.U * (y + v * hh) + f.N * lift; };
    out.screen.addQuad(p(-1, -1), p(1, -1), p(1, 1), p(-1, 1), vec3(1), MatParams(MAT_EMISSIVE, 40), {a.x, b.y}, {b.x, b.y}, {b.x, a.y}, {a.x, a.y});
}
bool dear() const { return d.id == "exec" || d.id == "grand" || d.id == "slope" || d.id == "ix"; }
bool modern() const { return (dear() || d.ev || form("dart") || form("touring") || form("commuter")) && !is("police") && !is("taxi") && !is("van"); } // glass instead of dials, and next to no knobs
struct Style { vec3 seat, insert, dash, trim, stitch; Grain seatG, insertG, trimG; };
Style cabinStyle() const {
    vec3 dash = rgb(0x484a4f);
    if (form("lakeland")) return {rgb(0x25272b), rgb(0xb4b1aa), rgb(0x26282c), rgb(0x6f86a8), rgb(0x8f98a6), LEATHER, LEATHER, METAL};
    if (dear()) return {rgb(0x2a2a2c), rgb(0x3a3937), rgb(0x1d1e20), rgb(0x4a4038), rgb(0x9a958c), LEATHER, LEATHER, WOOD};
    if (modern()) return d.ev ? Style{rgb(0x2c2f34), rgb(0x565a60), rgb(0x3c3f45), rgb(0x24272c), rgb(0x8a9098), LEATHER, LEATHER, PLASTIC} : Style{rgb(0x34363a), rgb(0x4a4d52), dash, rgb(0x2a2c30), rgb(0x707478), CLOTH, CLOTH, PLASTIC};
    if (is("sports")) return {rgb(0x2a2a2d), rgb(0x8e2a22), dash, rgb(0x2a2c30), rgb(0xc03428), LEATHER, LEATHER, CARBON};
    if (is("muscle")) return {rgb(0x4a2c1c), rgb(0x5e3a24), rgb(0x423e3c), rgb(0x7a4a26), rgb(0xd0a070), LEATHER, LEATHER, WOOD};
    if (is("suv")) return {rgb(0xa08a6c), rgb(0xae997a), rgb(0x524d48), rgb(0x6a4428), rgb(0xe8dcc4), LEATHER, LEATHER, WOOD};
    if (is("pickup")) return {rgb(0x5a5a5c), rgb(0x74706a), rgb(0x515255), rgb(0x9a9da2), rgb(0x909090), CLOTH, CLOTH, METAL};
    if (is("taxi")) return {rgb(0x2e2c2a), rgb(0x3c3a36), dash, rgb(0x54565a), rgb(0x606060), LEATHER, LEATHER, PLASTIC};
    if (is("police") || is("van")) return {rgb(0x2f3338), rgb(0x3e4450), dash, rgb(0x4a4d52), rgb(0x505860), CLOTH, CLOTH, PLASTIC};
    return {rgb(0x6a6054), rgb(0x857a6a), rgb(0x54514d), rgb(0x9a9da2), rgb(0xb0a690), CLOTH, CLOTH, METAL};
}

void seatFine(MeshBuilder& t, vec3 h, float wide, const Style& c, int sides, bool rest = true, int shape = 0) const {
    MatParams A = in(c.seatG, SEAT | shape), B = in(c.insertG, INSERT | shape); const MatParams thread = in(CLOTH, STITCH | shape);
    const float an = -0.30f; mat3 lean = glm::mat3_cast(glm::angleAxis(an, vec3(1, 0, 0)));
    float in_ = wide - 0.062f;
    // cushion: a base, two bolsters, and an insert of stitched rolls
    pod(t, h + vec3(0, -0.150f, 0.09f), vec3(wide * 0.98f, 0.070f, 0.275f), c.seat, A, 0.35f, sides, mat3(1.f), 16);
    for (float s_ : {-1.f, 1.f}) pod(t, h + vec3(s_ * (wide - 0.036f), -0.090f, 0.09f), vec3(0.040f, 0.050f, 0.255f), c.seat, A, 0.55f, sides, mat3(1.f), 12);
    for (int i = 0; i < 5; i++) pod(t, h + vec3(0, -0.098f, -0.085f + i * 0.088f), vec3(in_, 0.026f, 0.046f), c.insert, B, 0.42f, sides, mat3(1.f), 12);
    box(t, h + vec3(0, -0.205f, 0.08f), vec3(wide * 0.86f, 0.035f, 0.22f), rgb(0x1c1d1f), in(PLASTIC, shape), sides);
    // backrest
    vec3 foot = h + vec3(0, -0.10f, -0.135f), up = lean * vec3(0, 1, 0), fw = lean * vec3(0, 0, 1);
    pod(t, foot + up * 0.315f - fw * 0.035f, vec3(wide * 0.95f, 0.335f, 0.058f), c.seat, A, 0.32f, sides, lean, 16);
    for (float s_ : {-1.f, 1.f}) pod(t, foot + up * 0.27f + fw * 0.022f + vec3(s_ * (wide - 0.040f), 0, 0), vec3(0.040f, 0.255f, 0.045f), c.seat, A, 0.55f, sides, lean, 12);
    for (int i = 0; i < 6; i++) pod(t, foot + up * (0.085f + i * 0.086f) + fw * 0.012f, vec3(in_, 0.045f, 0.026f), c.insert, B, 0.42f, sides, lean, 12);
    // piping
    for (float s_ : {-1.f, 1.f}) {
        vec3 a = foot + up * 0.06f + fw * 0.036f + vec3(s_ * in_, 0, 0), b = foot + up * 0.53f + fw * 0.036f + vec3(s_ * in_, 0, 0);
        for (int k = 0; k < (sides == 3 ? 2 : 1); k++) { vec3 m(k ? -1.f : 1.f, 1, 1); t.addTube(a * m, b * m, 0.0035f, 0.0035f, 5, c.stitch, thread); }
    }
    if (!rest) return;
    vec3 head = foot + up * 0.745f - fw * 0.022f;
    pod(t, head, vec3(std::min(wide * 0.56f, 0.135f), 0.082f, 0.043f), c.seat, A, 0.40f, sides, lean, 14);
    pod(t, head + fw * 0.020f, vec3(std::min(wide * 0.40f, 0.095f), 0.058f, 0.030f), c.insert, B, 0.45f, sides, lean, 12);
    for (float s_ : {-0.05f, 0.05f}) for (int k = 0; k < (sides == 3 ? 2 : 1); k++) { vec3 m(k ? -1.f : 1.f, 1, 1); t.addTube((foot + up * 0.60f - fw * 0.03f + vec3(s_, 0, 0)) * m, (head + vec3(s_, 0, 0) - fw * 0.005f) * m, 0.006f, 0.006f, 6, CHROME, in(METAL, shape)); }
}

// One hard shell with deep sides, a smooth middle, belt slots and no separate headrest.
void bucketSeat(MeshBuilder& t, vec3 h, float wide, const Style& c, int sides) const {
    const MatParams A = in(c.seatG, SEAT | BUCKET_SEAT), B = in(c.insertG, INSERT | BUCKET_SEAT), thread = in(CLOTH, STITCH | BUCKET_SEAT), shell = in(CARBON, TRIM | BUCKET_SEAT), hard = in(PLASTIC, BUCKET_SEAT);
    const mat3 lean = glm::mat3_cast(glm::angleAxis(-0.30f, vec3(1, 0, 0))); const vec3 black = rgb(0x17181a);
    // cushion
    pod(t, h + vec3(0, -0.165f, 0.08f), vec3(wide * 0.98f, 0.060f, 0.275f), black, shell, 0.35f, sides, mat3(1.f), 16);
    for (float s_ : {-1.f, 1.f}) pod(t, h + vec3(s_ * (wide - 0.034f), -0.070f, 0.075f), vec3(0.042f, 0.080f, 0.262f), c.seat, A, 0.60f, sides, mat3(1.f), 14);
    pod(t, h + vec3(0, -0.104f, 0.090f), vec3(wide - 0.052f, 0.032f, 0.262f), c.insert, B, 0.30f, sides, mat3(1.f), 18);
    // back: widest at the shoulders, drawn in at the waist, closing over the head
    const vec3 foot = h + vec3(0, -0.10f, -0.135f), up = lean * vec3(0, 1, 0), fw = lean * vec3(0, 0, 1);
    auto half = [&](float v) { return wide * (v < 0.55f ? lerpf(0.90f, 1.04f, smoothstepf(0.10f, 0.50f, v)) : lerpf(1.04f, 0.60f, smoothstepf(0.55f, 0.92f, v))); };
    const float tall = 0.80f;
    auto sheet = [&](float lift, float in0, float bow, float v0, float v1, vec3 col, MatParams m, bool back) {
        for (int k = 0; k < (sides == 3 ? 2 : 1); k++) {
            const float side = k ? -1.f : 1.f;
            surf(t, 16, 18, [&](float u, float v) {
                const float V = lerpf(v0, v1, v), a = (u - 0.5f) * 2.f, x = a * (half(V) - in0);
                return (foot + up * (V * tall) + fw * (lift + bow * a * a) + vec3(x, 0, 0)) * vec3(side, 1, 1); },
                [&](vec3 p) { return p + fw * vec3(1, 1, 1) * (back ? 0.2f : -0.2f); }, col, m);
        }
    };
    sheet(-0.055f, 0.f, 0.055f, 0.f, 1.f, black, shell, true);
    sheet(0.022f, 0.040f, 0.012f, 0.03f, 0.95f, c.insert, B, false);
    // the padded edge: one roll up one side, over the head and down the other
    auto edge = [&](float q) { const float a = std::fabs(q), V = 0.965f * (1.f - std::pow(a, 3.4f)), x = half(V) - 0.026f; return vec2(std::copysign(a < 0.42f ? x * std::sin(a / 0.42f * PI * 0.5f) : x, q), V * tall); };
    for (int k = 0; k < (sides == 3 ? 2 : 1); k++) grid(t, 48, 12, [&](float u, float v) {
        const float q = lerpf(-1.f, 1.f, u), an = v * 2 * PI; const vec2 p = edge(q), d = glm::normalize(edge(std::min(1.f, q + 0.02f)) - edge(std::max(-1.f, q - 0.02f)));
        const float deep = lerpf(0.040f, 0.066f, smoothstepf(0.95f, 0.45f, p.y / tall)); const vec3 out_ = vec3(-d.y, 0, 0) + up * d.x, m(k ? -1.f : 1.f, 1, 1);
        return Pt{(foot + up * p.y + fw * 0.004f + vec3(p.x, 0, 0) + out_ * (std::cos(an) * 0.034f) + fw * (std::sin(an) * deep)) * m, glm::normalize((out_ * (std::cos(an) / 0.034f) + fw * (std::sin(an) / deep)) * m)}; }, c.seat, A, 1);
    for (float s_ : {-1.f, 1.f}) for (int k = 0; k < (sides == 3 ? 2 : 1); k++) { // belt slots, seams
        const vec3 m(k ? -1.f : 1.f, 1, 1);
        t.addOrientedBox((foot + up * (0.715f * tall) + fw * 0.030f + vec3(s_ * 0.062f, 0, 0)) * m, vec3(0.030f, 0.011f, 0.005f), k ? glm::mat3(lean[0], lean[1], lean[2]) : lean, rgb(0x08080a), hard);
        for (int i = 0; i < 18; i++) { auto at = [&](float V) { return (foot + up * (V * tall) + fw * 0.036f + vec3(s_ * (half(V) - 0.064f), 0, 0)) * m; }; const float a = lerpf(0.06f, 0.86f, i / 18.f), b = lerpf(0.06f, 0.86f, (i + 1) / 18.f); t.addTube(at(a), at(b), 0.0028f, 0.0028f, 5, c.stitch, thread); }
    }
}

// One pane of glass from behind the wheel to past the middle, standing on the dashboard: dials for the driver, then the map, the
// music and the heater as pictures. A short row of switches under it.
void glassPanel(MeshBuilder& t, float sx, float dy, float dz, const Style& c) {
    const vec3 n = glm::normalize(vec3(0, 0.34f, -1.f)), u = glm::normalize(vec3(0, 1.f, 0.34f)), X(-1, 0, 0); const float half = 0.076f, a = sx + 0.168f, b = d.ev ? -0.215f : -0.150f; const vec3 o((a + b) * 0.5f, dy + 0.020f, dz - 0.19f); Face f{o, X, u, n}; const float w = (a - b) * 0.5f;
    auto at = [&](float x) { return -(x - o.x); }; // across the glass, by where it is in the car
    if (d.ev) { slab(t, {o - n * 0.016f, X, u, n}, 0, -0.002f, w + 0.006f, half + 0.007f, 0.014f, rgb(0x22252a), in(PLASTIC)); slab(t, f, 0, 0, w, half, 0.0035f, rgb(0x08090c), MatParams(MAT_DEFAULT, 0, 78, 0)); }
    else for (int k = 0; k < 2; k++) { const float m = k ? 0.005f : sx, h = k ? 0.145f : 0.160f; slab(t, {o - n * 0.016f, X, u, n}, at(m), k ? 0.012f : -0.004f, h + 0.005f, half + (k ? 0.012f : 0.003f), 0.014f, rgb(0x22252a), in(PLASTIC)); slab(t, f, at(m), k ? 0.012f : -0.004f, h, half + (k ? 0.006f : -0.003f), 0.0035f, rgb(0x08090c), MatParams(MAT_DEFAULT, 0, 78, 0)); } // two of them in the plainer cars
    { const Face s_{o + n * 0.0036f, X, u, n}; if (d.ev) { page(s_, at(sx), -0.001f, 0.148f, half - 0.010f, 0.0004f, 1); page(s_, at(-0.022f), -0.001f, 0.180f, half - 0.008f, 0.0004f, 0); } else page(s_, at(0.005f), 0.012f, 0.138f, half - 0.001f, 0.0004f, 0); }
    // what there is left to take hold of
    Face low{vec3(0, dy - 0.128f, dz - 0.125f), X, glm::normalize(vec3(0, 1, 0.12f)), glm::normalize(vec3(0, 0.12f, -1.f))}; slab(t, low, 0, 0, 0.135f, 0.017f, 0.014f, rgb(0x1a1c1f), in(PLASTIC)); for (int i = 0; i < 6; i++) slab(t, {low.o + low.N * 0.0142f, X, low.U, low.N}, -0.095f + i * 0.030f, 0, 0.0115f, 0.0085f, 0.004f, rgb(0x3a3d42), in(PLASTIC)); knob(t, {low.o + low.N * 0.014f, X, low.U, low.N}, 0.105f, 0, 0.0145f, 0.020f, CHROME * 0.55f, in(METAL));
}
// Two screens in one dark housing that wraps toward the driver: trip, speed and music behind the wheel; beside it the big one, with the
// volume knob standing on the glass between them. Slim vents and a heater bar with a knob at each end hang under it.
void twinGlass(MeshBuilder& t, float sx, float dy, float dz) {
    const MatParams LIT(MAT_EMISSIVE, 1), MATT(MAT_DEFAULT, 0, 78, 0); const vec3 n = glm::normalize(vec3(0, 0.30f, -1.f)), u = glm::normalize(vec3(0, 1.f, 0.30f)), X(-1, 0, 0); const float a = sx + 0.176f, b = -0.262f, w = (a - b) * 0.5f, H = 0.084f; const vec3 o((a + b) * 0.5f, dy + 0.030f, dz - 0.19f); auto at = [&](float x) { return o.x - x; };
    const vec3 blue = rgb(0x2f74ff);
    for (int k = 0; k < 2; k++) { const float g = k ? 0.f : 0.006f; const Face f{o - n * (0.018f - k * 0.003f), X, u, n}; slab(t, f, 0, 0, w + g - 0.018f, H + g, 0.014f, k ? rgb(0x07080b) : rgb(0x2a2c31), MATT); slab(t, f, 0, 0, w + g, H + g - 0.018f, 0.014f, k ? rgb(0x07080b) : rgb(0x2a2c31), MATT); for (float cx : {-1.f, 1.f}) for (float cy : {-1.f, 1.f}) disc(t, f, cx * (w - 0.018f), cy * (H - 0.018f), 0, 0.018f + g, 0, 2 * PI, 0.0138f, k ? rgb(0x07080b) : rgb(0x2a2c31), MATT); } // round corners
    slab(t, {o + n * 0.0005f - u * (H + 0.004f), X, u, n}, 0, 0, w - 0.01f, 0.0022f, 0.004f, rgb(0x6f86a8), in(METAL));
    const Face s_{o + n * 0.0002f, X, u, n}; const float cx = at(-0.035f); page(s_, at(sx), 0, 0.150f, 0.062f, 0.0006f, 1); page(s_, cx, 0, 0.205f, 0.076f, 0.0006f, 0);
    { const vec3 k = s_.o + X * (cx - 0.180f) + u * 0.044f; t.addTube(k, k + n * 0.014f, 0.0165f, 0.0150f, 18, rgb(0x17181b), in(METAL)); const Face q{k, X, u, n}; disc(t, q, 0, 0, 0.0118f, 0.0150f, 0, 2 * PI, 0.0143f, CHROME * 0.8f, in(METAL)); disc(t, q, 0, 0, 0, 0.0118f, 0, 2 * PI, 0.0142f, rgb(0x0a0b0d), in(PLASTIC)); }
    // vents, the light lip under them, then the bar with its two knobs
    const vec3 n2 = glm::normalize(vec3(0, 0.05f, -1.f)), u2 = glm::normalize(vec3(0, 1.f, 0.05f)); const Face v{vec3(-0.035f, dy - 0.083f, dz - 0.168f), X, u2, n2}; slab(t, v, 0, 0, 0.178f, 0.0190f, 0.016f, rgb(0x0b0c0e), in(PLASTIC)); for (int i = 0; i < 4; i++) slab(t, v, 0, -0.0115f + i * 0.0077f, 0.170f, 0.0012f, 0.0185f, rgb(0x2a2d31), in(PLASTIC)); for (float m : {-1.f, 1.f}) slab(t, v, m * 0.088f, 0, 0.016f, 0.0034f, 0.023f, CHROME * 0.6f, in(METAL)); slab(t, v, 0, 0, 0.0045f, 0.018f, 0.020f, rgb(0x1a1c1f), in(PLASTIC)); slab(t, v, 0, -0.0205f, 0.182f, 0.0018f, 0.021f, CHROME * 0.8f, in(METAL));
    pod(t, v.o - u2 * 0.0325f - n2 * 0.006f, vec3(0.190f, 0.0110f, 0.026f), rgb(0xb4b1aa), in(LEATHER), 0.5f, 1, mat3(1.f), 16);
    const Face h{vec3(-0.035f, dy - 0.146f, dz - 0.150f), X, glm::normalize(vec3(0, 1, 0.35f)), glm::normalize(vec3(0, 0.35f, -1.f))}; slab(t, h, 0, 0, 0.118f, 0.0100f, 0.014f, rgb(0x141518), in(PLASTIC)); for (int i = 0; i < 7; i++) slab(t, {h.o + h.N * 0.014f, X, h.U, h.N}, -0.066f + i * 0.022f, 0, 0.0080f, 0.0066f, 0.005f, CHROME * 0.45f, in(METAL)); slab(t, {h.o + h.N * 0.019f, X, h.U, h.N}, -0.066f, 0.0045f, 0.003f, 0.0010f, 0.0006f, rgb(0xff8a20) * 0.8f, LIT);
    for (float m : {-1.f, 1.f}) { const vec3 k = h.o + X * (m * 0.112f); t.addTube(k - h.N * 0.006f, k + h.N * 0.024f, 0.0195f, 0.0180f, 18, rgb(0x1b1c1f), in(METAL)); const Face q{k, X, h.U, h.N}; disc(t, q, 0, 0, 0.0150f, 0.0180f, 0, 2 * PI, 0.0244f, CHROME * 0.7f, in(METAL)); disc(t, q, 0, 0, 0, 0.0150f, 0, 2 * PI, 0.0242f, rgb(0x0a0b0d), in(PLASTIC)); disc(t, q, 0, 0, 0.0098f, 0.0125f, -2.2f, -0.1f, 0.0248f, blue * 0.8f, LIT); disc(t, q, 0, 0, 0.0098f, 0.0125f, 0.1f, 2.2f, 0.0248f, rgb(0xff3020) * 0.7f, LIT); }
}
// One pane that bends round the driver, pointed at its far end; dark wood under it, a slit of bright metal for the air, touch keys below.
void wrapGlass(MeshBuilder& t, float sx, float dy, float dz, const Style& c) {
    const vec3 u = glm::normalize(vec3(0, 1.f, 0.24f)), X(-1, 0, 0); const float a = sx + 0.215f, b = -0.315f, turn = sx - 0.17f, yc = dy + 0.026f, zc = dz - 0.185f; const MatParams gloss(MAT_DEFAULT, 0, 78, PLASTIC);
    auto back = [&](float x) { const float k = std::max(0.f, turn - x); return k * k * 0.30f / (k + 0.12f); }; // how far it has come round toward him
    auto at = [&](float x, float y, float lift) { const float e = 0.004f; const vec3 d_ = glm::normalize(vec3(-2 * e, 0, back(x + e) - back(x - e))), n = glm::normalize(glm::cross(d_, u)); return vec3(x, yc, zc - back(x)) + u * y + n * lift; };
    auto top = [&](float x) { const float q = smoothstepf(a, a - 0.10f, x), w = smoothstepf(b, b + 0.065f, x); return lerpf(0.020f, 0.080f + 0.008f * smoothstepf(sx - 0.1f, 0.0f, x), std::min(q, w)); }; auto low = [&](float x) { return -lerpf(0.030f, 0.088f, std::min(smoothstepf(a, a - 0.06f, x), smoothstepf(b - 0.01f, b + 0.05f, x))); };
    for (int k = 0; k < 2; k++) { const float g = k ? 0.f : 0.0035f, lift = k ? 0.f : -0.004f; surf(t, 56, 2, [&](float q, float v) { const float x = lerpf(a + g, b - g, q); return at(x, lerpf(low(x) - g, top(x) + g, v), lift); }, [&](vec3 p) { return p + vec3(0, 0, 0.5f); }, k ? rgb(0x07080a) : CHROME * 0.55f, k ? gloss : in(METAL)); }
    surf(t, 56, 2, [&](float q, float v) { const float x = lerpf(a, b, q); return at(x, v < 0.5f ? top(x) + 0.0035f : top(x) + 0.0035f, lerpf(-0.004f, -0.075f, v)); }, [&](vec3 p) { return p - vec3(0, 0.5f, 0); }, c.dash, in(LEATHER)); surf(t, 56, 1, [&](float q, float v) { const float x = lerpf(a, b, q); return at(x, low(x) - 0.0035f, lerpf(-0.004f, -0.075f, v)); }, [&](vec3 p) { return p + vec3(0, 0.5f, 0); }, c.dash, in(PLASTIC));
    auto lit = [&](float x0, float x1, float y0, float y1, int which) { const float aspect = (x0 - x1) / (y1 - y0); vec2 size = which ? vec2(240 * aspect, 240) : aspect > 1024.f / 336 ? vec2(1024, 1024 / aspect) : vec2(336 * aspect, 336), from = which ? vec2(0, 344) : vec2(0); (which ? out.dial : out.wide) = size; const int N = which ? 2 : 14;
        for (int i = 0; i < N; i++) { const float q0 = (float)i / N, q1 = (float)(i + 1) / N, xa = lerpf(x0, x1, q0), xb = lerpf(x0, x1, q1); const vec2 k(1024, 768); auto uv = [&](float q, float v) { return (from + size * vec2(q, v)) / k; }; out.screen.addQuad(at(xa, y0, 0.0012f), at(xb, y0, 0.0012f), at(xb, y1, 0.0012f), at(xa, y1, 0.0012f), vec3(1), MatParams(MAT_EMISSIVE, 40), uv(q0, 1), uv(q1, 1), uv(q1, 0), uv(q0, 0)); } };
    lit(sx + 0.150f, sx - 0.150f, -0.072f, 0.060f, 1); lit(sx - 0.172f, -0.268f, -0.078f, 0.072f, 0);
    surf(t, 40, 4, [&](float q, float v) { const float x = lerpf(a - 0.02f, b + 0.02f, q); return at(x, low(x) - 0.010f - v * 0.030f, -0.006f + 0.012f * std::sin(v * PI)); }, [&](vec3 p) { return p + vec3(0, 0, 0.3f); }, c.trim, in(c.trimG, TRIM)); // wood
    for (float m : {-1.f, 1.f}) { const Face f{at(-0.015f - m * 0.085f, -0.158f, -0.012f), X, u, glm::normalize(glm::cross(X, u))}; slab(t, f, 0, 0, 0.080f, 0.0085f, 0.008f, rgb(0x0a0b0c), in(PLASTIC)); slab(t, f, 0, 0.0095f, 0.081f, 0.0012f, 0.012f, CHROME * 0.8f, in(METAL)); slab(t, f, 0, 0, 0.078f, 0.0010f, 0.011f, rgb(0x303338), in(PLASTIC)); slab(t, f, 0, 0, 0.010f, 0.0030f, 0.016f, CHROME * 0.55f, in(METAL)); }
    const Face k{vec3(-0.015f, dy - 0.168f, dz - 0.150f), X, glm::normalize(vec3(0, 1, 0.5f)), glm::normalize(vec3(0, 0.5f, -1.f))}; slab(t, k, 0, 0, 0.130f, 0.020f, 0.012f, rgb(0x0b0c0e), in(SCREEN)); slab(t, k, 0, 0.0208f, 0.131f, 0.0010f, 0.014f, CHROME * 0.8f, in(METAL)); knob(t, {k.o + k.N * 0.012f, k.X, k.U, k.N}, 0.098f, 0, 0.0150f, 0.014f, rgb(0x1a1b1d), in(METAL)); for (int i = 0; i < 6; i++) slab(t, k, -0.105f + i * 0.030f, 0, 0.0055f, 0.0016f, 0.0126f, i == 3 ? rgb(0xe03020) : rgb(0xb8bcc2), in(PLASTIC));
}
// Nothing on the dashboard but a tablet on its foot.
void loneGlass(MeshBuilder& t, float sx, float dy, float dz) {
    const vec3 n = glm::normalize(vec3(sx * 0.30f, 0.22f, -1.f)), r_ = glm::normalize(glm::cross(n, vec3(0, 1, 0))), X = glm::dot(r_, vec3(-1, 0, 0)) > 0 ? r_ : -r_, u = glm::normalize(glm::cross(n, X)) * (glm::dot(glm::cross(n, X), vec3(0, 1, 0)) > 0 ? 1.f : -1.f); const Face f{vec3(0, dy - 0.020f, dz - 0.215f), X, u, n}; const float w = 0.196f, h = 0.112f, q = 0.012f;
    for (int k = 0; k < 2; k++) { const float g = k ? 0.f : 0.0025f, th = k ? 0.0105f : 0.0095f; const vec3 col = k ? rgb(0x07080a) : rgb(0x8a9096); const MatParams m = k ? in(SCREEN) : in(METAL); slab(t, {f.o - n * th, X, u, n}, 0, 0, w + g - q, h + g, th, col, m); slab(t, {f.o - n * th, X, u, n}, 0, 0, w + g, h + g - q, th, col, m); for (float a : {-1.f, 1.f}) for (float b : {-1.f, 1.f}) disc(t, {f.o - n * th, X, u, n}, a * (w - q), b * (h - q), 0, q + g, 0, 2 * PI, th - 0.0002f, col, m); }
    page(f, 0, 0, w - 0.007f, h - 0.007f, 0.0008f, 0); t.addTube(f.o - n * 0.012f - u * 0.03f, f.o - n * 0.10f - vec3(0, 0.05f, 0), 0.030f, 0.040f, 12, rgb(0x1c1e21), in(PLASTIC));
}
void fineCabin() {
    MeshBuilder& t = out.fine;
    const Style c = cabinStyle();
    const bool cargo = is("van"), pickup = is("pickup"), swat = d.id == "swat", cop = is("police") || swat, rear = sedanLike() || is("suv"), sporty = is("sports"), muscle = is("muscle");
    const float floor = Y(s.sill) + 0.05f, hw = W * 0.5f;
    const float sx = seatPos.x, hip = seatPos.y, zs = seatPos.z, dz = dashZ(), dy = topAt(ringF) - 0.03f;
    const bool glassy_ = modern(); const vec3 soft = c.dash, dark = rgb(0x2e3034), carpet = glassy_ ? rgb(0x1e2023) : is("suv") ? rgb(0x5a4c3c) : rgb(0x26272a), btn = rgb(0x17181b), glow = rgb(0x9fd4ff);

    // ---- floor and doors
    grid(t, 40, 1, [&](float u, float v) { vec3 e = houseP(u * 3, 0.f); return Pt{vec3(e.x * (1 - v), floor, e.z), vec3(0, 1, 0)}; }, carpet, in(CARPET), 3, 0.65f);
    grid(t, 40, 3, [&](float u, float v) { vec3 e = houseP(u * 3, 0.03f); vec3 p(e.x > 0.03f ? e.x - 0.025f : e.x, lerpf(e.y + 0.012f, floor, v), e.z); return Pt{p, glm::normalize(vec3(-e.x, 0.15f, (ringF + ringR) * 0.5f - e.z))}; }, soft, in(PLASTIC), 3, 0.85f);
    auto door = [&](float z0, float z1) { // from front to rear
        if (z0 - z1 < 0.35f) return;
        float w = waistY((z0 + z1) * 0.5f) - floor;
        auto patch = [&](float u0, float u1, float y0, float y1, float lift, vec3 col, MatParams m, float puff = 0.f) {
            surf(t, std::max(2, (int)((z0 - z1) * (u1 - u0) / 0.09f)), puff > 0 ? 5 : 1, [&](float u, float v) {
                float edge = puff > 0 ? std::pow(std::max(0.f, 1.f - std::pow(std::fabs(v * 2 - 1), 4.f)), 0.5f) : 0.f;
                float z = lerpf(z0, z1, lerpf(u0, u1, u)); return doorP(z, floor + w * lerpf(y0, y1, v), lift + puff * edge); },
                [&](vec3 p) { return p + vec3(0.2f, 0, 0); }, col, m, 3);
        };
        patch(0.f, 1.f, 0.88f, 0.985f, 0.006f, dark, in(PLASTIC), 0.020f);          // sill the elbow rests on
        patch(0.05f, 0.95f, 0.56f, 0.84f, 0.006f, form("lakeland") ? c.seat : c.insert, in(c.insertG, INSERT | DOOR), 0.012f); // upholstered panel
        patch(0.02f, 0.98f, 0.845f, 0.872f, 0.014f, c.trim, in(c.trimG, TRIM));           // trim strip
        patch(0.14f, 0.80f, 0.42f, 0.53f, 0.010f, form("lakeland") ? c.insert : c.seat, in(c.seatG, SEAT), 0.060f);     // armrest
        if (form("lakeland")) { patch(0.04f, 0.52f, 0.66f, 0.845f, 0.022f, c.trim, in(METAL, TRIM), 0.010f); patch(0.05f, 0.13f, 0.70f, 0.80f, 0.036f, rgb(0x6a38e0) * 0.16f, MatParams(MAT_EMISSIVE, 1)); }
        if (dear()) for (float m : {1.f, -1.f}) { vec3 was(0); for (int i = 0; i <= 14; i++) { const float k = i / 14.f; const vec3 q = doorP(lerpf(z0, z1, lerpf(0.16f, 0.52f, k)), floor + w * (0.56f + 0.24f * std::pow(1.f - k, 1.6f)), 0.045f + 0.030f * std::sin(k * PI)) * vec3(m, 1, 1); if (i) t.addTube(was, q, 0.0115f, 0.0115f, 8, rgb(0xb4b8bc), in(METAL)); was = q; } } // a bow of brushed metal to pull it shut by
        patch(0.12f, 0.88f, 0.05f, 0.24f, 0.010f, dark, in(PLASTIC), 0.040f);       // pocket
        patch(0.13f, 0.87f, 0.235f, 0.250f, 0.052f, soft * 1.3f, in(PLASTIC));
        for (int side = 0; side < 2; side++) {
            float m = side ? -1.f : 1.f; vec3 M(m, 1, 1);
            auto D = [&](float u, float y, float lift) { return doorP(lerpf(z0, z1, u), floor + w * y, lift) * M; };
            // speaker, handle, window switches on the armrest, lock pin
            Face f{D(0.13f, 0.30f, 0.008f), vec3(0, 0, m), vec3(0, 1, 0), vec3(-m, 0, 0)};
            float r = std::min(0.075f, w * 0.13f);
            disc(t, f, 0, 0, 0, r, 0, 2 * PI, 0.006f, rgb(0x101113), in(PLASTIC)); disc(t, f, 0, 0, r, r + 0.007f, 0, 2 * PI, 0.008f, CHROME * 0.7f, in(METAL));
            for (int i = 1; i < 5; i++) disc(t, f, 0, 0, r * i * 0.2f, r * i * 0.2f + 0.003f, 0, 2 * PI, 0.008f, rgb(0x3a3c40), in(PLASTIC));
            Face hf{D(0.22f, 0.70f, 0.016f), f.X, f.U, f.N};
            slab(t, hf, 0, 0, 0.060f, 0.020f, 0.006f, rgb(0x121315), in(PLASTIC)); slab(t, hf, 0.012f * m, 0, 0.040f, 0.008f, 0.020f, CHROME, in(METAL));
            for (int i = 0; i < 3; i++) t.addOrientedBox(D(0.24f + i * 0.055f, 0.535f, 0.045f), vec3(0.012f, 0.007f, 0.014f), mat3(1.f), btn, in(PLASTIC));
            vec3 pin = D(0.86f, 0.985f, 0.022f); t.addTube(pin, pin + vec3(0, 0.028f, 0), 0.005f, 0.006f, 6, rgb(0x101113), in(PLASTIC));
        }
    };
    const float pillar = doorB, cage = rear || is("suv") ? zs - 0.42f : std::max(zs - 0.45f, ringR + 0.08f); // the pillar the door closes against; what stands behind the seats
    door(std::min(dz - 0.17f, ringF - 0.2f), pillar);
    if (rear) door(pillar - 0.08f, ringR + (is("suv") ? 0.75f : 0.22f));

    // ---- toe-board, and housings where the wheels reach into the cabin
    {
        float top = dy - 0.20f, zt = dz + 0.10f, zf = std::min(dz + 0.34f, ringF + 0.04f);
        surf(t, 10, 8, [&](float u, float v) { float x = lerpf(-1.f, 1.f, u); float z = v < 0.5f ? lerpf(zt - 0.16f, zf, smoothstepf(0.f, 0.5f, v)) : lerpf(zf, zf - 0.20f, (v - 0.5f) * 2.f), y = lerpf(top, floor + 0.002f, v < 0.5f ? v * 0.5f : lerpf(0.25f, 1.f, (v - 0.5f) * 2.f)); return vec3(x * (doorP(std::min(z, ringF - 0.1f), y, 0.f).x), y, z); },
             [&](vec3 p) { return p + vec3(0, 0, 1); }, carpet * 1.15f, in(CARPET));
        float wy = Y(d.wheelRadius), R = d.wheelRadius + 0.055f, xi = d.track * 0.5f - d.wheelWidth * 0.5f - 0.045f;
        for (float wz : {d.wheelbase * 0.5f, -d.wheelbase * 0.5f}) {
            if (wz - R > ringF || wz + R < ringR) continue;
            auto rim = [&](float u) { float a = u * PI; vec3 q(0, wy + R * std::sin(a), wz + R * std::cos(a)); if (u <= 0.f || u >= 1.f) q.y = std::min(q.y, floor); return q; };
            surf(t, 18, 1, [&](float u, float v) { vec3 q = rim(u); q.x = lerpf(xi, hw - 0.05f, v); return q; }, [&](vec3 p) { return vec3(p.x, wy, wz); }, carpet * 1.1f, in(CARPET), 3);
            surf(t, 18, 1, [&](float u, float v) { vec3 q = rim(u); q.y = lerpf(std::min(floor, q.y), q.y, v); q.x = xi; return q; }, [&](vec3 p) { return p + vec3(1, 0, 0); }, carpet * 1.1f, in(CARPET), 3);
        }
    }

    // ---- mats and pedals
    for (float m : {1.f, -1.f}) {
        box(t, vec3(m * sx, floor + 0.006f, zs + 0.52f), vec3(0.20f, 0.006f, 0.24f), rgb(0x2a2b2e), in(CARPET));
        for (int i = 0; i < 6; i++) box(t, vec3(m * sx, floor + 0.014f, zs + 0.36f + i * 0.065f), vec3(0.17f, 0.003f, 0.010f), rgb(0x3a3b3f), in(PLASTIC));
    }
    {
        float pz = std::min(zs + 0.74f, dz + 0.10f);
        mat3 tip = glm::mat3_cast(glm::angleAxis(-0.55f, vec3(1, 0, 0)));
        auto pedal = [&](float x, vec3 half) {
            vec3 at(sx + x, floor + 0.13f, pz); t.addOrientedBox(at, half, tip, sporty ? rgb(0xa8acb0) : rgb(0x1a1b1d), in(sporty ? METAL : PLASTIC));
            for (int i = -1; i <= 1; i++) t.addOrientedBox(at + tip * vec3(0, i * half.y * 0.5f, -half.z - 0.002f), vec3(half.x * 0.85f, 0.004f, 0.003f), tip, rgb(0x0c0d0e), in(PLASTIC));
            t.addTube(at + vec3(0, 0.02f, 0.01f), at + vec3(0, 0.26f, 0.10f), 0.008f, 0.010f, 6, rgb(0x55585c), in(METAL));
        };
        pedal(0.02f, vec3(0.045f, 0.032f, 0.006f)); pedal(-0.11f, vec3(0.024f, 0.055f, 0.006f));
        box(t, vec3(sx + 0.17f, floor + 0.09f, pz + 0.02f), vec3(0.035f, 0.09f, 0.02f), rgb(0x1c1d1f), in(PLASTIC)); // foot rest
    }

    // ---- dashboard: one profile swept from door to door
    const float dw = doorP(dz - 0.10f, dy - 0.1f, 0.004f).x;
    const bool glassy = modern();
    static const float slim[][2] = {{.34f, -.040f}, {.22f, -.026f}, {.08f, -.018f}, {-.05f, -.020f}, {-.105f, -.030f}, {-.135f, -.050f}, {-.145f, -.078f}, {-.140f, -.100f}, {-.112f, -.108f}, {-.116f, -.122f}, {-.140f, -.190f}, {-.132f, -.262f}, {-.085f, -.315f}, {.02f, -.335f}}; // lower and thinner, drawn back under the edge
    static const float prof[][2] = {{.34f, -.035f}, {.22f, -.012f}, {.08f, .004f}, {-.07f, .002f}, {-.145f, -.012f}, {-.185f, -.042f}, {-.196f, -.085f}, {-.190f, -.125f}, {-.178f, -.135f}, {-.188f, -.150f}, {-.196f, -.215f}, {-.180f, -.280f}, {-.120f, -.325f}, {.02f, -.335f}};
    const int PN = (int)(sizeof(prof) / sizeof(prof[0]));
    auto dashP = [&](float x, float v, float lift) { // v 0 at the windscreen .. 1 under the knees
        auto at = [&](float w) { float f = clampf(w, 0.f, 1.f) * (PN - 1); int i = std::min((int)f, PN - 2); f -= i; const auto& q_ = glassy ? slim : prof; vec2 a(q_[i][0], q_[i][1]), b(q_[i + 1][0], q_[i + 1][1]); return glm::mix(a, b, f); };
        vec2 p = at(v), q = at(v + 0.02f) - at(v - 0.02f); q = glm::normalize(q); vec2 n(q.y, -q.x); if (n.x * -1.f + n.y < 0) n = -n;
        float ends = std::pow(std::fabs(x) / dw, 4.f), room = std::max(0.f, dz + p.x - (ringF - 0.05f - 0.10f * std::pow(std::fabs(x) / dw, 2.f)) - 0.12f * (1 - std::pow(std::fabs(x) / dw, 2.f)));
        return vec3(x, dy + p.y + n.y * lift, dz + p.x + n.x * lift - std::max(0.f, room) + ends * 0.035f * (p.x < 0 ? 1.f : 0.f));
    };
    auto core = [&](vec3 p) { return vec3(p.x, dy - 0.16f, dz + 0.06f); };
    surf(t, 36, 39, [&](float u, float v) { return dashP(lerpf(-dw, dw, u), v, 0.f); }, core, soft, in(c.seatG == CLOTH ? PLASTIC : LEATHER));
    auto onDash = [&](float x0, float x1, float v0, float v1, float lift, vec3 col, MatParams m) { surf(t, std::max(2, (int)(std::fabs(x1 - x0) / 0.06f)), std::max(1, (int)((v1 - v0) * 26)), [&](float u, float v) { return dashP(lerpf(x0, x1, u), lerpf(v0, v1, v), lift); }, core, col, m); };
    if (ringF - dz > 0.14f) grid(t, 12, 4, [&](float u, float v) { const float z = lerpf(dz + 0.30f, ringF + 0.10f, v), x = lerpf(-1.f, 1.f, u) * (doorP(std::min(z, ringF - 0.04f), dy - 0.05f, -0.01f).x); return Pt{vec3(x, dy - 0.040f + 0.01f * v, z), vec3(0, 1, 0)}; }, soft * 0.8f, in(PLASTIC), 1); // the deep shelf behind it
    auto V = [&](float i) { return i / (PN - 1); }; // by profile point
    if (form("lakeland")) { // a light pad across the whole front, and out of it toward the passenger a blade of brushed blue with a glow under its edge
        const vec3 pad = rgb(0xb4b1aa), blade = rgb(0x6f86a8), violet = rgb(0x7a3cff); onDash(-dw + 0.02f, dw - 0.02f, V(4.1f), V(7.9f), 0.004f, pad, in(LEATHER)); onDash(-dw + 0.03f, dw - 0.03f, V(7.55f), V(7.60f), 0.0055f, rgb(0x8f98a6), in(CLOTH, STITCH));
        surf(t, 16, 4, [&](float u, float v) { const float x = lerpf(-0.245f, -dw + 0.10f, u), k = std::sin(PI * std::min(1.f, 0.12f + u * 0.75f)); return dashP(x, lerpf(V(6.0f - 0.5f * k - 0.7f * u), V(6.5f + 0.55f * k - 1.0f * u), v), 0.010f + 0.010f * std::sin(v * PI)); }, core, blade, in(METAL));
        surf(t, 16, 1, [&](float u, float v) { const float x = lerpf(-0.255f, -dw + 0.11f, u), k = std::sin(PI * std::min(1.f, 0.12f + u * 0.75f)); return dashP(x, V(6.56f + 0.55f * k - 1.0f * u) + v * 0.006f, 0.008f); }, core, violet * 0.55f, MatParams(MAT_EMISSIVE, 1));
        for (float m : {1.f, -1.f}) { // round vents at the ends, three arms in a bright ring
            const vec3 o = dashP(m * (dw - 0.072f), V(5.9f), 0.012f), n = glm::normalize(vec3(-m * 0.28f, 0.12f, -1.f)), ux = glm::normalize(glm::cross(vec3(0, 1, 0), n)); const Face v{o, ux, glm::cross(n, ux), n}; t.addTube(o - n * 0.050f, o + n * 0.010f, 0.050f, 0.057f, 22, blade, in(METAL)); disc(t, v, 0, 0, 0, 0.0475f, 0, 2 * PI, 0.0105f, rgb(0x08090a), in(PLASTIC)); disc(t, v, 0, 0, 0.0465f, 0.0560f, 0, 2 * PI, 0.0125f, CHROME, in(METAL));
            for (int k = 0; k < 3; k++) { const float a = PI + k * 2 * PI / 3; const vec3 w = v.X * std::sin(a) + v.U * std::cos(a), q = o + n * 0.014f; t.addTube(q, q + w * 0.045f, 0.0042f, 0.0026f, 6, CHROME * 0.85f, in(METAL)); } slab(t, {o + n * 0.014f, v.X, v.U, n}, 0, 0, 0.013f, 0.0065f, 0.005f, CHROME * 0.7f, in(METAL)); for (int k = -3; k <= 3; k++) slab(t, v, 0, k * 0.0118f, std::sqrt(std::max(0.f, 0.0455f * 0.0455f - k * k * 0.0118f * 0.0118f)), 0.0012f, 0.0120f, rgb(0x24262a), in(PLASTIC)); }
    } else if (glassy) { // one long slot for the air with a bright edge under it, and a thread of light
        onDash(-dw + 0.02f, dw - 0.02f, V(5.55f), V(6.75f), 0.003f, rgb(0x0b0c0e), in(PLASTIC)); for (int i = 1; i < 4; i++) onDash(-dw + 0.03f, dw - 0.03f, V(5.55f + i * 0.30f), V(5.60f + i * 0.30f), 0.0045f, rgb(0x2a2d31), in(PLASTIC));
        for (float x = -dw + 0.12f; x < dw - 0.05f; x += 0.20f) onDash(x - 0.003f, x + 0.003f, V(5.6f), V(6.7f), 0.007f, CHROME * 0.6f, in(METAL)); onDash(-dw + 0.02f, dw - 0.02f, V(6.85f), V(6.97f), 0.006f, CHROME * 0.7f, in(METAL)); onDash(-dw + 0.02f, dw - 0.02f, V(7.45f), V(7.53f), 0.003f, glm::mix(rgb(0x2f8cff), c.stitch, 0.3f) * 0.35f, MatParams(MAT_EMISSIVE, 1));
    } else {
    onDash(-dw + 0.01f, -0.165f, V(6.05f), V(6.95f), 0.004f, c.trim, in(c.trimG, TRIM));       // the strip across the passenger side
    onDash(sx + 0.17f, dw - 0.01f, V(6.05f), V(6.95f), 0.004f, c.trim, in(c.trimG, TRIM));
    onDash(-dw + 0.01f, -0.165f, V(7.05f), V(7.15f), 0.006f, CHROME * 0.8f, in(METAL));
    }
    for (float v_ : {V(5.1f)}) onDash(-dw + 0.01f, dw - 0.01f, v_, v_ + 0.004f, 0.0015f, c.stitch, in(CLOTH, STITCH)); // stitching along the edge
    // glovebox: a gap round it, a latch
    {
        float x0 = -sx - 0.19f, x1 = -sx + 0.19f, v0 = V(9.2f), v1 = V(11.f);
        onDash(x0, x1, v0, v0 + 0.006f, 0.0012f, rgb(0x050506), in(PLASTIC)); onDash(x0, x1, v1 - 0.006f, v1, 0.0012f, rgb(0x050506), in(PLASTIC));
        for (float x : {x0, x1}) onDash(x - 0.002f, x + 0.002f, v0, v1, 0.0012f, rgb(0x050506), in(PLASTIC));
        onDash(-sx - 0.035f, -sx + 0.035f, v0 + 0.022f, v0 + 0.046f, 0.008f, CHROME * 0.8f, in(METAL));
    }
    for (float m : {1.f, -1.f}) { // demister slots at the screen, outer vents
        onDash(m * 0.12f, m * (dw - 0.12f), V(0.7f), V(1.05f), 0.002f, rgb(0x0a0b0c), in(PLASTIC));
        if (glassy) continue; vec3 p = dashP(m * (dw - 0.085f), V(5.7f), 0.002f);
        vent(t, {p, vec3(-1, 0, 0), glm::normalize(vec3(0, 1, 0.16f)), glm::normalize(vec3(0, 0.16f, -1))}, 0, 0, 0.055f, 0.026f);
    }
    // ---- centre stack
    const vec3 N = glm::normalize(vec3(0, 0.20f, -1)), U = glm::normalize(vec3(0, 1, 0.20f)), X(-1, 0, 0);
    out.look = look();
    if (out.look == TWIN) twinGlass(t, sx, dy, dz); else if (out.look == WRAP) wrapGlass(t, sx, dy, dz, c); else if (out.look == LONE) loneGlass(t, sx, dy, dz); else if (glassy) glassPanel(t, sx, dy, dz, c);
    else {
    Face st{vec3(0, dy - 0.135f, dz - 0.200f), X, U, N};
    pod(t, st.o - N * 0.035f + U * -0.03f, vec3(0.150f, 0.195f, 0.055f), soft, in(PLASTIC), 0.25f, 1, mat3(-X, U, -N), 16);
    slab(t, st, 0, -0.035f, 0.128f, 0.150f, 0.024f, muscle || sporty || is("suv") ? c.trim * 0.9f : rgb(0x1d1f22), muscle || sporty || is("suv") ? in(c.trimG, TRIM) : in(PLASTIC));
    Face sf{st.o + N * 0.024f, X, U, N};
    vent(t, sf, -0.064f, 0.088f, 0.050f, 0.021f); vent(t, sf, 0.064f, 0.088f, 0.050f, 0.021f);
    slab(t, sf, 0, 0.088f, 0.008f, 0.012f, 0.005f, rgb(0xc02018), in(PLASTIC)); // hazard switch
    if (muscle) { // three round gauges instead of a screen
        for (int i = -1; i <= 1; i++) {
            float x = i * 0.080f, y = 0.018f;
            disc(t, sf, x, y, 0, 0.031f, 0, 2 * PI, 0.004f, rgb(0x08090a), in(SCREEN)); disc(t, sf, x, y, 0.031f, 0.036f, 0, 2 * PI, 0.007f, CHROME, in(METAL));
            for (int k = 0; k <= 6; k++) { float a = -1.8f + k * 0.6f; disc(t, sf, x, y, 0.023f, 0.028f, a - 0.05f, a + 0.05f, 0.005f, rgb(0xd8c8a0), MatParams(MAT_EMISSIVE, 1)); }
            float a = -0.6f + i * 0.5f; disc(t, sf, x, y, 0.002f, 0.024f, a - 0.05f, a + 0.05f, 0.006f, rgb(0xe06020), MatParams(MAT_EMISSIVE, 1));
        }
    } else if (out.look == NAV) { // a small screen with a map on it
        slab(t, sf, 0, 0.016f, 0.098f, 0.044f, 0.006f, rgb(0x050607), in(SCREEN)); page(sf, 0, 0.016f, 0.090f, 0.038f, 0.0066f, 0);
    } else { // a radio of its time: a flap for the cassette with its label behind it, two rows of keys
        slab(t, sf, 0, 0.018f, 0.098f, 0.042f, 0.007f, rgb(0x121315), in(PLASTIC)); const Face m{sf.o + N * 0.007f, X, U, N}; slab(t, m, 0, 0.026f, 0.055f, 0.012f, 0.0012f, rgb(0x050506), in(SCREEN)); slab(t, m, 0, 0.0375f, 0.055f, 0.0008f, 0.002f, CHROME * 0.5f, in(METAL)); slab(t, m, 0, 0.022f, 0.040f, 0.0035f, 0.0016f, rgb(0xb8a888), in(PLASTIC));
        for (int i = 0; i < 6; i++) slab(t, m, -0.0625f + i * 0.025f, -0.006f, 0.0105f, 0.0060f, 0.005f, rgb(0x2b2d31), in(PLASTIC)); for (float q : {-1.f, 1.f}) knob(t, m, q * 0.080f, 0.026f, 0.0125f, 0.014f, btn, in(PLASTIC)); for (int i = 0; i < 6; i++) slab(t, m, -0.0625f + i * 0.025f, -0.006f, 0.0008f, 0.0024f, 0.0056f, rgb(0xd8b060) * 0.7f, MatParams(MAT_EMISSIVE, 1));
    }
    // the radio's display, a row of buttons, two knobs; then the heater
    slab(t, sf, 0, -0.052f, 0.066f, 0.0115f, 0.002f, rgb(0x04070a), in(SCREEN)); page(sf, 0, -0.052f, 0.063f, 0.0100f, 0.0024f, 2);
    for (int i = 0; i < 6; i++) slab(t, sf, -0.0475f + i * 0.019f, -0.075f, 0.0080f, 0.0058f, 0.005f, rgb(0x3c3f44), in(PLASTIC));
    knob(t, sf, -0.088f, -0.060f, 0.015f, 0.018f, btn, in(PLASTIC)); knob(t, sf, 0.088f, -0.060f, 0.015f, 0.018f, btn, in(PLASTIC));
    for (int i = -1; i <= 1; i++) {
        knob(t, sf, i * 0.070f, -0.122f, 0.021f, 0.020f, btn, in(PLASTIC));
        for (int k = 0; k <= 8; k++) { float a = -2.f + k * 0.5f; disc(t, sf, i * 0.070f, -0.122f, 0.0245f, 0.0285f, a - 0.05f, a + 0.05f, 0.0006f, i == 1 ? glm::mix(rgb(0x3070ff), rgb(0xff4020), k / 8.f) : WHITE * 0.7f, in(PLASTIC)); }
    }
    for (int i = 0; i < 4; i++) slab(t, sf, -0.054f + i * 0.036f, -0.165f, 0.014f, 0.007f, 0.006f, rgb(0x34373b), in(PLASTIC));
    }

    // ---- instruments
    const vec3 gn = glm::normalize(vec3(0, 0.45f, -1.f)), gu = glm::normalize(vec3(0, 1.f, 0.45f));
    const vec3 g(sx, dy + 0.020f, dz - 0.20f);
    Face gf{g + gn * 0.012f, X, gu, gn};
    if (!glassy) {
    pod(t, g + vec3(0, -0.02f, 0.128f), vec3(0.172f, 0.070f, 0.095f), dark, in(PLASTIC), 0.30f, 1, mat3(1.f), 16);
    surf(t, 18, 4, [&](float u, float v) { // the hood over the dials
        float a = (u - 0.5f) * 2.f, x = a * 0.170f, h = 0.096f * std::pow(std::max(0.f, 1 - std::pow(std::fabs(a), 3.2f)), 0.45f) - 0.030f;
        return g + X * x + gu * h + gn * lerpf(-0.10f, 0.042f - 0.02f * a * a, v); }, [&](vec3 p) { return g + X * glm::dot(p - g, X) * 0.8f - gu * 0.05f; }, dark, in(c.seatG == CLOTH ? PLASTIC : LEATHER));
    slab(t, {g, X, gu, gn}, 0, -0.004f, 0.150f, 0.054f, 0.012f, rgb(0x08090b), in(PLASTIC));
    }
    vec3 face = sporty ? rgb(0x14100e) : muscle ? rgb(0x1a1612) : rgb(0x0b0c0e), ink = muscle ? rgb(0xffd890) : rgb(0xdce8f0);
    const MatParams LIT(MAT_EMISSIVE, 1);
    if (out.look >= LONE) { const vec3 n = glm::normalize(vec3(0, 0.30f, -1.f)), u = glm::normalize(vec3(0, 1.f, 0.30f)); out.dialAt[0] = vec3(sx, dy + 0.030f, dz - 0.19f) - n * 0.07f - vec3(0, 0.05f, 0); out.dialAt[1] = out.dialAt[2] = out.dialAt[0]; out.dialX = X; out.dialU = u; out.dialN = n; } // no needles: all of it is on the glass
    else {
    for (int k = 0; k < 2; k++) { // speed on the left, revs on the right
        float x = k ? 0.062f : -0.062f; int ticks = k ? 14 : 32;
        disc(t, gf, x, 0, 0, 0.050f, 0, 2 * PI, 0.0010f, face, glassy ? in(PLASTIC) : in(SCREEN));
        if (glassy) disc(t, gf, x, 0, 0.0495f, 0.0510f, 0, 2 * PI, 0.0014f, rgb(0x3a8cff) * 0.35f, LIT); else disc(t, gf, x, 0, 0.0495f, 0.0550f, 0, 2 * PI, 0.0060f, sporty ? rgb(0x9a2018) : CHROME * 0.85f, in(METAL));
        for (int i = 0; i <= ticks; i++) { float a = -2.2f + 4.4f * i / ticks; bool big = i % (k ? 2 : 4) == 0; disc(t, gf, x, 0, big ? 0.0375f : 0.0425f, 0.0465f, a - (big ? 0.030f : 0.014f), a + (big ? 0.030f : 0.014f), 0.0016f, ink * (big ? 0.55f : 0.32f), LIT); }
        if (k && d.ev) { disc(t, gf, x, 0, 0.0400f, 0.0470f, -2.2f, -0.968f, 0.0018f, rgb(0x20d070) * 0.55f, LIT); disc(t, gf, x, 0, 0.0350f, 0.0475f, -0.990f, -0.945f, 0.0019f, ink * 0.8f, LIT); } // power, and below the mark what comes back
        else if (k) disc(t, gf, x, 0, 0.0400f, 0.0470f, 1.58f, 2.2f, 0.0018f, rgb(0xe02010) * 0.6f, LIT);
        slab(t, {gf.o + gn * 0.0012f, X, gu, gn}, x, -0.026f, 0.011f, 0.0045f, 0.0006f, glow * 0.10f, LIT);
        out.dialAt[k] = gf.o + X * x + gn * 0.0035f;
        disc(t, gf, x, 0, 0, 0.0075f, 0, 2 * PI, 0.0058f, rgb(0x0a0a0b), in(PLASTIC));
    }
    for (int k = 0; k < 2; k++) for (int i = 0; i < 5; i++) slab(t, gf, (k ? 0.126f : -0.126f), -0.024f + i * 0.0105f, 0.006f, 0.0034f, 0.0012f, i < (k ? 3 : 5) ? (i == 0 ? rgb(0xe04020) : ink) * 0.45f : rgb(0x202428) * 0.3f, LIT); // fuel, temperature
    out.dialAt[2] = gf.o - X * 0.126f + gn * 0.0035f; // the tank's pointer runs up and down beside its bars
    out.dialX = X; out.dialU = gu; out.dialN = gn;
    }
    { MeshBuilder& nb = out.needle; Face f{vec3(0), vec3(1, 0, 0), vec3(0, 1, 0), vec3(0, 0, 1)}; slab(nb, f, 0, 0.0155f, 0.0011f, 0.0250f, 0.0012f, rgb(0xff4a20), LIT); }
    // column, stalks, ignition
    vec3 wc = wheelCentre(); mat3 tilt = glm::mat3_cast(glm::angleAxis(-1.12f, vec3(1, 0, 0)));
    vec3 axis = tilt * vec3(0, 1, 0), wup = tilt * vec3(0, 0, 1);
    vec3 cb = wc - axis * 0.055f; t.addTube(cb, cb - axis * 0.24f, 0.040f, 0.055f, 12, dark, in(PLASTIC)); pod(t, cb - axis * 0.045f, vec3(0.050f, 0.060f, 0.040f), dark, in(PLASTIC), 0.5f, 1, tilt);
    for (float m : {1.f, -1.f}) {
        vec3 a = cb - axis * 0.035f + X * (m * 0.035f), b = a + X * (m * 0.105f) + wup * 0.022f + axis * 0.012f;
        t.addTube(a, b, 0.0055f, 0.0065f, 7, rgb(0x141517), in(PLASTIC)); pod(t, b, vec3(0.018f, 0.009f, 0.009f), rgb(0x141517), in(PLASTIC), 0.7f, 1);
    }
    if (!glassy) { vec3 k = cb - axis * 0.06f + X * 0.055f - wup * 0.045f; t.addTube(k, k + X * 0.012f + axis * 0.012f, 0.012f, 0.012f, 10, CHROME * 0.8f, in(METAL)); t.addTube(k + axis * 0.012f, k + axis * 0.045f, 0.004f, 0.004f, 5, CHROME, in(METAL)); box(t, k + axis * 0.055f, vec3(0.010f, 0.012f, 0.004f), rgb(0x121315), in(PLASTIC)); vec3 r = k + axis * 0.052f; t.addTube(r, r - vec3(0, 0.06f, 0), 0.003f, 0.003f, 4, c.stitch, in(CLOTH, STITCH)); pod(t, r - vec3(0, 0.068f, 0), vec3(0.012f, 0.014f, 0.004f), CHROME * 0.7f, in(METAL), 0.6f, 1); }

    // ---- console, or a bench in the pickup
    float ct = floor + 0.23f;
    if (pickup) {
        seatFine(t, vec3(0, hip, zs), 0.15f, c, 1, false);
        vec3 a = cb - axis * 0.10f - X * 0.03f, b = a + X * 0.19f + wup * 0.07f + axis * 0.07f; // column shifter
        t.addTube(a, b, 0.007f, 0.007f, 7, CHROME * 0.8f, in(METAL)); pod(t, b, vec3(0.016f), rgb(0x121315), in(PLASTIC), 0.9f, 1);
    } else {
        float z0 = dz - 0.14f, z1 = zs - 0.32f;
        surf(t, 14, 12, [&](float u, float v) { // a rounded ridge between the seats
            float z = lerpf(z0, z1, u), a = (v - 0.5f) * 2.f, h = ct - floor + 0.10f * smoothstepf(0.35f, 0.f, u);
            return vec3(0.122f * std::copysign(std::pow(std::fabs(std::sin(a * PI * 0.5f)), 0.6f), a), floor + h * std::pow(std::max(0.f, 1 - std::pow(std::fabs(a), 5.f)), 0.5f), z); },
            [&](vec3 p) { return vec3(0, floor, p.z); }, soft, in(PLASTIC));
        Face top{vec3(0, ct + 0.001f, 0), X, vec3(0, 0, 1), vec3(0, 1, 0)};
        slab(t, top, 0, zs + 0.13f, 0.090f, 0.225f, 0.005f, c.trim * (c.trimG == METAL ? 0.55f : 1.f), in(c.trimG, TRIM));
        // gear lever in a leather gaiter
        if (glassy) { slab(t, top, 0, zs + 0.25f, 0.078f, 0.095f, 0.0062f, rgb(0x0c0d0f), in(SCREEN)); slab(t, top, 0, zs + 0.25f, 0.082f, 0.099f, 0.0050f, CHROME * 0.5f, in(METAL)); knob(t, top, 0.052f, zs + 0.31f, 0.020f, 0.022f, rgb(0x24272b), in(METAL)); } // a phone lies on the charger
        else {
        vec3 gl(0, ct + 0.006f, zs + 0.24f);
        t.addTube(gl, gl + vec3(0, 0.050f, -0.006f), 0.042f, 0.013f, 12, rgb(0x1a1a1c), in(LEATHER)); disc(t, top, 0, gl.z, 0.040f, 0.048f, 0, 2 * PI, 0.008f, CHROME, in(METAL));
        vec3 gk = gl + vec3(0, 0.120f, -0.020f); t.addTube(gl + vec3(0, 0.04f, -0.005f), gk, 0.006f, 0.006f, 7, CHROME, in(METAL));
        pod(t, gk, sporty || muscle ? vec3(0.024f) : vec3(0.022f, 0.032f, 0.026f), sporty ? CHROME : muscle ? c.trim : rgb(0x161719), in(sporty ? METAL : muscle ? WOOD : LEATHER), 0.9f, 1);
        for (int i = 0; i < 4; i++) slab(t, top, 0.066f, zs + 0.205f + i * 0.020f, 0.0035f, 0.0045f, 0.0062f, i == 0 ? rgb(0xff7030) * 0.6f : WHITE * 0.35f, LIT);
        }
        // cup holders, one of them in use
        for (int i = 0; i < 2; i++) { float z = zs + 0.115f - i * 0.090f; disc(t, top, -0.030f, z, 0, 0.036f, 0, 2 * PI, 0.0058f, rgb(0x060607), in(PLASTIC)); disc(t, top, -0.030f, z, 0.036f, 0.041f, 0, 2 * PI, 0.0085f, CHROME * 0.7f, in(METAL)); }
        if (!sporty) { vec3 q(0.030f, ct - 0.02f, zs + 0.025f); t.addTube(q, q + vec3(0, 0.105f, 0), 0.027f, 0.035f, 14, rgb(0xe8e4da), in(PLASTIC)); t.addTube(q + vec3(0, 0.035f, 0), q + vec3(0, 0.080f, 0), 0.0305f, 0.0338f, 14, rgb(0x8a5230), in(CLOTH)); t.addTube(q + vec3(0, 0.105f, 0), q + vec3(0, 0.113f, 0), 0.0365f, 0.034f, 14, rgb(0x2a1c14), in(PLASTIC)); Face lid{q + vec3(0, 0.113f, 0), X, vec3(0, 0, 1), vec3(0, 1, 0)}; disc(t, lid, 0, 0, 0, 0.034f, 0, 2 * PI, 0.f, rgb(0x2a1c14), in(PLASTIC)); }
        // handbrake and armrest
        vec3 hb(0.060f, ct + 0.012f, zs - 0.08f); t.addTube(hb, hb + vec3(0, 0.055f, 0.17f), 0.010f, 0.011f, 8, rgb(0x2a2b2e), in(METAL)); t.addTube(hb + vec3(0, 0.026f, 0.08f), hb + vec3(0, 0.055f, 0.17f), 0.0155f, 0.0165f, 10, rgb(0x18191b), in(LEATHER)); pod(t, hb + vec3(0, 0.056f, 0.174f), vec3(0.008f), CHROME, in(METAL), 1.f, 1);
        pod(t, vec3(0, ct + 0.035f, zs - 0.235f), vec3(0.092f, 0.038f, 0.115f), form("lakeland") ? c.insert : c.seat, in(c.seatG, SEAT), 0.35f, 1, mat3(1.f), 14);
        for (float x : {-0.070f, 0.070f}) t.addTube(vec3(x, ct + 0.070f, zs - 0.33f), vec3(x, ct + 0.070f, zs - 0.14f), 0.002f, 0.002f, 4, c.stitch, in(CLOTH, STITCH));
    }

    // ---- seats, belts
    seatFine(t, seatPos, sporty ? 0.225f : 0.235f, c, 3, true, MAKER_SEAT);
    bucketSeat(t, seatPos, sporty ? 0.225f : 0.235f, c, 3);
    for (float m : {1.f, -1.f}) {
        vec3 top = houseP(1.f + clampf((ringF - pillar) / (ringF - ringR), 0.f, 1.f), 0.62f); top.x -= 0.05f; vec3 low = doorP(pillar + 0.05f, floor + 0.10f, 0.02f); vec3 M(m, 1, 1);
        t.addOrientedBox(top * M, vec3(0.010f, 0.035f, 0.018f), mat3(1.f), rgb(0x1a1b1d), in(PLASTIC));
        vec3 dirv = glm::normalize((low - top) * M), side(0, 0, 1), nn = glm::normalize(glm::cross(dirv, side)); side = glm::cross(nn, dirv);
        t.addOrientedBox((low + top) * 0.5f * M, vec3(glm::length(low - top) * 0.5f, 0.024f, 0.0012f), mat3(dirv, side, glm::cross(dirv, side)), rgb(0x141517), in(CLOTH));
        vec3 bk(m * (sx - 0.262f), hip - 0.09f, zs - 0.10f); t.addTube(bk - vec3(0, 0.08f, 0), bk, 0.007f, 0.007f, 5, rgb(0x141517), in(PLASTIC)); box(t, bk + vec3(0, 0.02f, 0), vec3(0.009f, 0.026f, 0.015f), rgb(0x141517), in(PLASTIC)); box(t, bk + vec3(0, 0.046f, 0), vec3(0.007f, 0.002f, 0.011f), rgb(0xc02818), in(PLASTIC));
    }
    const float zr = zs - (is("suv") ? 0.95f : 0.86f);
    if (rear) {
        float bw = hw - 0.24f; const mat3 lean = glm::mat3_cast(glm::angleAxis(-0.36f, vec3(1, 0, 0))); vec3 h(0, hip, zr);
        pod(t, h + vec3(0, -0.15f, 0.09f), vec3(bw, 0.075f, 0.26f), c.seat, in(c.seatG, SEAT), 0.25f, 1, mat3(1.f), 18);
        vec3 foot = h + vec3(0, -0.10f, -0.13f), up = lean * vec3(0, 1, 0), fw = lean * vec3(0, 0, 1);
        pod(t, foot + up * 0.30f - fw * 0.03f, vec3(bw, 0.32f, 0.06f), c.seat, in(c.seatG, SEAT), 0.25f, 1, lean, 18);
        for (int i = -1; i <= 1; i++) {
            float x = i * bw * 0.64f, w = i ? bw * 0.30f : bw * 0.26f;
            for (int k = 0; k < 4; k++) { pod(t, h + vec3(x, -0.092f, -0.05f + k * 0.095f), vec3(w, 0.026f, 0.049f), c.insert, in(c.insertG, INSERT), 0.4f, 1, mat3(1.f), 10); pod(t, foot + up * (0.13f + k * 0.115f) + fw * 0.012f + vec3(x, 0, 0), vec3(w, 0.058f, 0.028f), c.insert, in(c.insertG, INSERT), 0.4f, 1, lean, 10); }
            if (i || is("suv")) pod(t, foot + up * 0.665f - fw * 0.03f + vec3(x, 0, 0), vec3(0.12f, 0.060f, 0.040f), c.seat, in(c.seatG, SEAT), 0.45f, 1, lean, 12);
        }
        if (!is("suv")) { // shelf under the rear window, with speakers
            float z1 = zr - 0.30f, y = waistY(ringR) + 0.004f;
            grid(t, 8, 6, [&](float u, float v) { float x = lerpf(-1.f, 1.f, u) * (hw - 0.22f), z = lerpf(z1, ringR + 0.05f * u * (1 - u), v); return Pt{vec3(x, y, z), vec3(0, 1, 0)}; }, carpet * 1.2f, in(CARPET), 1);
            for (float m : {1.f, -1.f}) { Face f{vec3(m * 0.42f, y + 0.002f, (z1 + ringR) * 0.5f), X, vec3(0, 0, 1), vec3(0, 1, 0)}; disc(t, f, 0, 0, 0, 0.065f, 0, 2 * PI, 0.004f, rgb(0x101113), in(PLASTIC)); disc(t, f, 0, 0, 0.065f, 0.072f, 0, 2 * PI, 0.006f, rgb(0x4a4c50), in(METAL)); }
        }
    }

    // ---- overhead: visors, lamp, mirror, grab handles
    vec3 hd = houseP(0, 0.97f); float ry = hd.y - 0.012f, rz = hd.z - 0.14f;
    for (float m : {1.f, -1.f}) {
        pod(t, vec3(m * sx, ry - 0.008f, rz - 0.03f), vec3(0.165f, 0.009f, 0.070f), headlining() * 0.92f, in(CLOTH), 0.3f, 1, glm::mat3_cast(glm::angleAxis(0.10f, vec3(1, 0, 0))), 12);
        if (cargo || pickup) continue;
        vec3 a = houseP(1.32f, 0.93f) * vec3(m, 1, 1) - vec3(m * 0.055f, 0.012f, 0), b = a - vec3(0, 0, 0.17f); vec3 dn(-m * 0.02f, -0.035f, 0);
        t.addTube(a, a + dn - vec3(0, 0, 0.02f), 0.007f, 0.007f, 6, rgb(0x6a6762), in(PLASTIC)); t.addTube(b, b + dn + vec3(0, 0, 0.02f), 0.007f, 0.007f, 6, rgb(0x6a6762), in(PLASTIC)); t.addTube(a + dn - vec3(0, 0, 0.02f), b + dn + vec3(0, 0, 0.02f), 0.008f, 0.008f, 6, rgb(0x6a6762), in(PLASTIC));
    }
    box(t, vec3(0, ry - 0.004f, rz - 0.13f), vec3(0.070f, 0.010f, 0.045f), headlining() * 0.8f, in(PLASTIC)); box(t, vec3(0, ry - 0.016f, rz - 0.13f), vec3(0.035f, 0.004f, 0.022f), rgb(0xe8e4d8), in(PLASTIC));
    vec3 mr = houseP(0, 0.86f); vec3 mc(0, mr.y, mr.z - 0.10f);
    { mat3 turn = glm::mat3_cast(glm::angleAxis(-0.22f, vec3(0, 1, 0)) * glm::angleAxis(0.08f, vec3(1, 0, 0)));
      pod(t, mc, vec3(0.115f, 0.034f, 0.018f), rgb(0x141517), in(PLASTIC), 0.45f, 1, turn, 14); t.addTube(mc, vec3(0, houseP(0, 0.95f).y, houseP(0, 0.95f).z - 0.02f), 0.008f, 0.010f, 7, rgb(0x141517), in(PLASTIC));
      Face f{mc + turn * vec3(0, 0, -0.0175f), turn * X, turn * vec3(0, 1, 0), turn * vec3(0, 0, -1)}; // the glass: its normals are where it looks, out through the rear window
      grid(t, 6, 2, [&](float u, float v) { float x = u * 2 - 1, y = v * 2 - 1; return Pt{f.o + f.N * 0.0022f - f.X * (x * 0.104f) + f.U * (y * 0.026f), glm::normalize(vec3(x * 0.34f, y * 0.10f + 0.015f, -1))}; }, rgb(0x6c7884), MatParams(MAT_DEFAULT, 0, 78, 8), 1); }

    // ---- what makes each car its own
    if (cop) {
        // laptop on a stand beside the driver, radio with a handset, bars behind the seats, a shotgun in its rack
        vec3 lp(-0.17f, ct + 0.25f, zs + 0.30f); t.addTube(vec3(-0.10f, ct, lp.z), lp, 0.016f, 0.016f, 8, rgb(0x2a2b2e), in(METAL));
        mat3 turn = glm::mat3_cast(glm::angleAxis(-0.55f, vec3(0, 1, 0))); t.addOrientedBox(lp + vec3(0, 0.012f, 0), vec3(0.130f, 0.010f, 0.092f), turn, rgb(0x1a1b1e), in(PLASTIC));
        for (int r = 0; r < 4; r++) for (int k = 0; k < 9; k++) t.addOrientedBox(lp + turn * vec3(-0.100f + k * 0.025f, 0.024f, 0.040f - r * 0.022f), vec3(0.0095f, 0.002f, 0.0085f), turn, rgb(0x34373c), in(PLASTIC));
        mat3 lid = turn * glm::mat3_cast(glm::angleAxis(0.30f, vec3(1, 0, 0))); vec3 lc = lp + turn * vec3(0, 0.110f, 0.115f); t.addOrientedBox(lc, vec3(0.130f, 0.092f, 0.006f), lid, rgb(0x1a1b1e), in(PLASTIC));
        Face f{lc + lid * vec3(0, 0, -0.0062f), lid * X, lid * vec3(0, 1, 0), lid * vec3(0, 0, -1)};
        slab(t, f, 0, 0, 0.117f, 0.078f, 0.0006f, rgb(0x103060) * 0.45f, LIT); slab(t, f, 0, 0.066f, 0.117f, 0.010f, 0.001f, rgb(0x3080e0) * 0.45f, LIT);
        for (int i = 0; i < 6; i++) slab(t, f, -0.035f + (i % 2) * 0.008f, 0.040f - i * 0.018f, 0.070f - (i % 3) * 0.014f, 0.0036f, 0.001f, rgb(0xa0c8f0) * 0.4f, LIT);
        slab(t, f, 0.080f, 0.012f, 0.026f, 0.034f, 0.001f, rgb(0x60707c) * 0.5f, LIT);
        Face rf{vec3(0.03f, ct + 0.055f, zs + 0.36f), X, glm::normalize(vec3(0, 1, 0.5f)), glm::normalize(vec3(0, 0.5f, -1))}; slab(t, rf, 0, 0, 0.078f, 0.040f, 0.030f, rgb(0x15161a), in(METAL)); Face r2{rf.o + rf.N * 0.030f, rf.X, rf.U, rf.N};
        slab(t, r2, -0.028f, 0.020f, 0.036f, 0.010f, 0.001f, rgb(0xe07818) * 0.5f, LIT); for (int i = 0; i < 6; i++) slab(t, r2, -0.055f + i * 0.022f, -0.012f, 0.008f, 0.007f, 0.004f, i == 0 ? rgb(0xc02018) : i == 1 ? rgb(0x2050d0) : rgb(0x50545a), in(PLASTIC)); knob(t, r2, 0.050f, 0.018f, 0.011f, 0.012f, btn, in(PLASTIC));
        vec3 hs = dashP(-0.19f, V(6.f), 0.02f); pod(t, hs, vec3(0.022f, 0.036f, 0.014f), rgb(0x101113), in(PLASTIC), 0.5f, 1); vec3 pv = hs - vec3(0, 0.03f, 0); for (int i = 1; i <= 40; i++) { float k = i / 40.f, a = i * 1.9f; vec3 q = glm::mix(hs - vec3(0, 0.03f, 0), rf.o + vec3(-0.05f, 0, 0), k) + vec3(std::cos(a) * 0.007f, -0.10f * 4 * k * (1 - k) * 0.6f, std::sin(a) * 0.007f - 0.03f * std::sin(k * PI)); t.addTube(pv, q, 0.0022f, 0.0022f, 4, rgb(0x0c0d0e), in(PLASTIC)); pv = q; }
        float pz = cage + 0.02f, py = houseP(1.5f, 0.9f).y - 0.05f, pw = hw - 0.30f;
        for (float y : {hip + 0.10f, hip + 0.42f, py}) t.addTube(vec3(-pw, y, pz), vec3(pw, y, pz), 0.012f, 0.012f, 7, rgb(0x2c2e31), in(METAL));
        for (int i = 0; i <= 18; i++) { float x = lerpf(-pw, pw, i / 18.f); t.addTube(vec3(x, hip + 0.10f, pz), vec3(x, py, pz), i % 9 == 0 ? 0.011f : 0.0035f, i % 9 == 0 ? 0.011f : 0.0035f, 5, rgb(0x34373b), in(METAL)); }
        for (int i = 1; i < 7; i++) { float y = lerpf(hip + 0.42f, py, i / 7.f); t.addTube(vec3(-pw, y, pz), vec3(pw, y, pz), 0.0030f, 0.0030f, 4, rgb(0x34373b), in(METAL)); }
        vec3 gu0(0.02f, ct + 0.02f, zs - 0.40f), gu1(0.02f, std::min(ct + 0.86f, py - 0.02f), zs - 0.33f); vec3 gd = glm::normalize(gu1 - gu0); t.addTube(gu0 + gd * 0.28f, gu1, 0.012f, 0.012f, 8, rgb(0x17181a), in(METAL)); t.addTube(gu0 + gd * 0.34f + vec3(0, 0, 0.026f), gu0 + gd * 0.56f + vec3(0, 0, 0.026f), 0.017f, 0.017f, 8, rgb(0x232427), in(PLASTIC)); t.addTube(gu0, gu0 + gd * 0.26f, 0.026f, 0.019f, 8, rgb(0x1c1d1f), in(PLASTIC)); box(t, gu0 + gd * 0.30f, vec3(0.018f, 0.034f, 0.030f), rgb(0x1a1b1d), in(METAL));
        // radar on top of the dashboard: a red, an amber and a green window, and its aerial against the glass
        auto digit = [&](const Face& q, float x, float y, int n, vec3 col) {
            static const int seg[10] = {0x3f, 0x06, 0x5b, 0x4f, 0x66, 0x6d, 0x7d, 0x07, 0x7f, 0x6f}; const int b = seg[n];
            for (int k = 0; k < 7; k++) if (b >> k & 1) {
                static const float at[7][3] = {{0, 1, 0}, {1, .5f, 1}, {1, -.5f, 1}, {0, -1, 0}, {-1, -.5f, 1}, {-1, .5f, 1}, {0, 0, 0}};
                bool up = at[k][2] > 0; slab(t, q, x + at[k][0] * 0.0040f, y + at[k][1] * 0.0072f, up ? 0.0008f : 0.0034f, up ? 0.0030f : 0.0008f, 0.0005f, col, LIT);
            }
        };
        {
            vec3 at = dashP(-0.02f, V(1.6f), 0.030f), rn = glm::normalize(vec3(sx * 0.55f, 0.28f, -1)), rx_ = glm::normalize(glm::cross(vec3(0, 1, 0), rn)), ru = glm::cross(rn, rx_); // turned to the driver
            Face rd{at, -rx_, ru, rn}; if (glm::dot(rd.X, X) < 0) rd.X = -rd.X;
            slab(t, {at - rn * 0.055f, rd.X, ru, rn}, 0, 0, 0.082f, 0.024f, 0.055f, rgb(0x1a1b1e), in(PLASTIC));
            slab(t, {at - rn * 0.045f - ru * 0.030f, rd.X, ru, rn}, 0, 0, 0.030f, 0.010f, 0.030f, rgb(0x101113), in(METAL));
            const vec3 lamp[3] = {rgb(0xff2a14), rgb(0xffa018), rgb(0x30e060)}; const int num[3][2] = {{4, 7}, {5, 2}, {3, 8}};
            Face q{at + rn * 0.0032f, rd.X, ru, rn};
            for (int w = 0; w < 3; w++) { float x = (w - 1) * 0.050f; slab(t, rd, x, 0.004f, 0.021f, 0.0125f, 0.003f, rgb(0x050506), in(SCREEN)); for (int k = 0; k < 2; k++) digit(q, x + (k ? 0.0075f : -0.0075f), 0.004f, num[w][k], lamp[w] * 0.75f); slab(t, rd, x, -0.0165f, 0.012f, 0.0016f, 0.0015f, rgb(0xb8bcc0), in(PLASTIC)); }
            vec3 ae = dashP(-0.21f, V(1.1f), 0.045f); t.addTube(ae - vec3(0, 0, 0.045f), ae + vec3(0, 0, 0.060f), 0.026f, 0.032f, 14, rgb(0x24262a), in(PLASTIC)); box(t, ae - vec3(0, 0.035f, 0), vec3(0.012f, 0.016f, 0.020f), rgb(0x101113), in(METAL));
        }
        // camera behind the mirror, its red lamp toward the crew
        { vec3 c0(-0.135f, mc.y + 0.004f, mc.z + 0.045f); box(t, c0, vec3(0.034f, 0.024f, 0.022f), rgb(0x141517), in(PLASTIC)); Face cf{c0 - vec3(0, 0, 0.022f), X, vec3(0, 1, 0), vec3(0, 0, -1)}; slab(t, cf, 0.004f, 0.002f, 0.022f, 0.014f, 0.001f, rgb(0x1c3444) * 0.5f, LIT); disc(t, cf, -0.026f, 0.014f, 0, 0.0032f, 0, 2 * PI, 0.002f, rgb(0xff2010), LIT); }
        // the handle that turns the spotlight outside, on the driver's pillar
        { vec3 a = houseP(0.93f, 0.16f) + vec3(-0.050f, 0, -0.020f), b = a + vec3(-0.055f, -0.020f, -0.120f); t.addTube(a + vec3(0.04f, 0.005f, 0.03f), b, 0.0085f, 0.0085f, 8, CHROME * 0.8f, in(METAL)); pod(t, b - vec3(0, 0.030f, 0.004f), vec3(0.015f, 0.042f, 0.017f), rgb(0x17181a), in(PLASTIC), 0.6f, 1); disc(t, {b + vec3(0, 0.004f, -0.014f), X, vec3(0, 1, 0), vec3(0, 0, -1)}, 0, 0, 0, 0.005f, 0, 2 * PI, 0.002f, rgb(0xc02018), in(PLASTIC)); }
        // switches for the lights and siren along the bottom of the dashboard's middle, lit from behind
        {
            Face sw{dashP(-0.24f, V(5.f), 0.006f), X, glm::normalize(vec3(0, 1, 0.30f)), glm::normalize(vec3(0, 0.30f, -1))};
            slab(t, sw, 0, 0, 0.070f, 0.030f, 0.014f, rgb(0x141518), in(METAL)); Face s2{sw.o + sw.N * 0.014f, sw.X, sw.U, sw.N};
            const vec3 key[8] = {rgb(0xff3020), rgb(0x3070ff), rgb(0xffa020), rgb(0xe8ecf0), rgb(0xe8ecf0), rgb(0xe8ecf0), rgb(0x40d070), rgb(0xe8ecf0)};
            for (int i = 0; i < 8; i++) { float x = -0.051f + (i % 4) * 0.034f, y = i < 4 ? 0.012f : -0.012f; slab(t, s2, x, y, 0.0130f, 0.0085f, 0.004f, rgb(0x2c2e33), in(PLASTIC)); slab(t, {s2.o + s2.N * 0.004f, s2.X, s2.U, s2.N}, x, y, 0.0075f, 0.0022f, 0.0006f, key[i] * 0.55f, LIT); }
        }
    } else if (cargo) { // bulkhead
        float pz = zs - 0.46f, py = houseP(1.4f, 0.98f).y - 0.05f;
        grid(t, 14, 6, [&](float u, float v) { float x = lerpf(-1.f, 1.f, u), y = lerpf(floor, py, v); return Pt{vec3(x * (doorP(pz, y, 0.f).x - 0.20f * smoothstepf(0.5f, 1.f, v)), y, pz + 0.006f * std::sin(u * 14 * PI)), vec3(0, 0, 1)}; }, rgb(0x70747a), in(METAL), 1);
        slab(t, {dashP(-0.30f, V(3.f), 0.f), X, vec3(0, 0.15f, 1), vec3(0, 1, -0.15f)}, 0, 0, 0.11f, 0.15f, 0.012f, rgb(0xb08a58), in(WOOD)); slab(t, {dashP(-0.30f, V(3.f), 0.012f), X, vec3(0, 0.15f, 1), vec3(0, 1, -0.15f)}, 0, -0.01f, 0.098f, 0.13f, 0.003f, rgb(0xf0eee6), in(CLOTH)); // clipboard
    }
    if (is("taxi")) {
        vec3 m = dashP(-0.02f, V(3.6f), 0.034f); Face f{m, X, glm::normalize(vec3(0, 1, 0.25f)), glm::normalize(vec3(0, 0.25f, -1))};
        slab(t, {f.o - f.N * 0.05f, f.X, f.U, f.N}, 0, 0, 0.082f, 0.032f, 0.052f, rgb(0x141518), in(PLASTIC)); slab(t, f, 0, 0.004f, 0.070f, 0.019f, 0.003f, rgb(0x100404), in(SCREEN));
        Face q{f.o + f.N * 0.0032f, f.X, f.U, f.N}; static const int seg[4] = {0x5b, 0x4f, 0x6d, 0x3f}; // 23.50
        for (int k = 0; k < 4; k++) { float x = -0.048f + k * 0.030f + (k > 1 ? 0.006f : 0); int b = seg[k]; vec3 r = rgb(0xff2010) * 0.8f; auto hz = [&](float y) { slab(t, q, x, 0.004f + y, 0.0062f, 0.0012f, 0.0005f, r, LIT); }; auto vt = [&](float dx, float y) { slab(t, q, x + dx, 0.004f + y, 0.0012f, 0.0052f, 0.0005f, r, LIT); };
            if (b & 1) hz(0.013f); if (b & 2) vt(0.0075f, 0.0065f); if (b & 4) vt(0.0075f, -0.0065f); if (b & 8) hz(-0.013f); if (b & 16) vt(-0.0075f, -0.0065f); if (b & 32) vt(-0.0075f, 0.0065f); if (b & 64) hz(0.f); }
        slab(t, q, 0.0135f, -0.009f, 0.0014f, 0.0014f, 0.0005f, rgb(0xff2010) * 0.8f, LIT);
        Face id{dashP(-0.42f, V(4.0f), 0.05f), X, glm::normalize(vec3(0, 1, 0.3f)), glm::normalize(vec3(0, 0.3f, -1))}; slab(t, id, 0, 0, 0.055f, 0.038f, 0.003f, rgb(0xf0ece0), in(CLOTH)); slab(t, id, -0.030f, -0.002f, 0.016f, 0.022f, 0.004f, rgb(0x6a7a88), in(PLASTIC)); for (int i = 0; i < 4; i++) slab(t, id, 0.018f, 0.018f - i * 0.011f, 0.024f, 0.002f, 0.0036f, rgb(0x303438), in(PLASTIC)); slab(t, id, 0, 0.031f, 0.055f, 0.006f, 0.0036f, rgb(0xe0a010), in(PLASTIC));
        float pz = cage + 0.02f, py = houseP(1.5f, 0.9f).y - 0.05f, pw = hw - 0.30f; for (float y : {hip + 0.36f, py}) t.addTube(vec3(-pw, y, pz), vec3(pw, y, pz), 0.010f, 0.010f, 7, CHROME * 0.7f, in(METAL)); for (float x : {-pw, -0.12f, 0.12f, pw}) t.addTube(vec3(x, hip + 0.36f, pz), vec3(x, py, pz), 0.009f, 0.009f, 7, CHROME * 0.7f, in(METAL)); pod(t, vec3(0, hip + 0.10f, pz), vec3(pw, 0.27f, 0.02f), dark, in(PLASTIC), 0.2f, 1);
    }
    if (is("taxi") || muscle || pickup) { // something swinging from the mirror
        vec3 a = mc - vec3(0, 0.030f, 0), b = a - vec3(0, 0.075f, 0); t.addTube(a, b, 0.0014f, 0.0014f, 4, WHITE * 0.8f, in(CLOTH));
        if (muscle) for (float x : {-0.020f, 0.020f}) pod(t, b + vec3(x, -0.018f, x * 0.4f), vec3(0.017f), rgb(0xe8e4dc), in(CLOTH), 0.3f, 1, glm::mat3_cast(glm::angleAxis(0.5f + x * 9, glm::normalize(vec3(1, 1, 0.3f)))), 10); // dice
        else { vec3 col = is("taxi") ? rgb(0xf0b818) : rgb(0x2a8a4a); pod(t, b - vec3(0, 0.030f, 0), vec3(0.024f, 0.030f, 0.0025f), col, in(CLOTH), 0.9f, 1); pod(t, b - vec3(0, 0.030f, 0), vec3(0.012f, 0.015f, 0.0032f), WHITE, in(CLOTH), 0.9f, 1); }
    }
    steeringWheel(c, sporty, muscle);
}

// Its own mesh, centred on the hub: x across, y toward the driver, z up the rim.
void steeringWheel(const Style& c, bool sporty, bool muscle) {
    MeshBuilder& t = out.steering;
    if (form("lakeland") || dear()) { // flat at the bottom, a six-sided boss, switches framed in bright metal, the lowest spoke split
        const vec3 black = rgb(0x1d1e21), satin = rgb(0xaab0b8); const Face f{vec3(0), vec3(-1, 0, 0), vec3(0, 0, 1), vec3(0, 1, 0)}; constexpr float R = 0.180f, r0 = 0.0160f; auto rim = [&](float a) { vec3 p(std::cos(a) * R, 0, std::sin(a) * R * 0.97f); p.z = p.z < -0.148f ? -0.148f - (-0.148f - p.z) * 0.22f : p.z; return p; };
        auto ring = [&](float a0, float a1, int n, float grow, vec3 col, MatParams m) { grid(t, n, 10, [&](float u, float v) { const float a = lerpf(a0, a1, u), b = v * 2 * PI; const vec3 p = rim(a), q = glm::normalize(rim(a + 0.02f) - rim(a - 0.02f)), k = glm::normalize(glm::cross(q, vec3(0, 1, 0))), out_ = glm::dot(k, p) < 0 ? -k : k; const vec3 nn = out_ * std::cos(b) + vec3(0, std::sin(b), 0); return Pt{p + nn * (r0 + grow), nn}; }, col, m, 1); };
        ring(0, 2 * PI, 56, 0, black, in(LEATHER)); ring(PI * 0.5f - 0.62f, PI * 0.5f + 0.62f, 18, 0.0008f, rgb(0x08090b), MatParams(MAT_PAINT)); if (!dear()) slab(t, f, 0, R * 0.97f, 0.011f, 0.0022f, r0 + 0.0022f, rgb(0x8a40ff) * 0.8f, MatParams(MAT_EMISSIVE, 1));
        auto plate = [&](std::vector<vec2> p, float y0, float y1, vec3 col, MatParams m) { const int n = (int)p.size(); for (int i = 0; i < n; i++) { const vec2 a = p[i], b = p[(i + 1) % n]; const vec3 A(-a.x, y1, a.y), B(-b.x, y1, b.y), dn(0, y1 - y0, 0); t.addQuad(A, B, B - dn, A - dn, col, m); t.addQuad(B, A, A - dn, B - dn, col, m); const uint32_t o = t.vertex({0, y1, 0}, {0, 1, 0}, col, {0, 0}, m), q = t.vertex(A, {0, 1, 0}, col, {0, 0}, m), w = t.vertex(B, {0, 1, 0}, col, {0, 0}, m); t.tri(o, q, w); t.tri(o, w, q); } }; // about the middle, seen by the driver
        plate({{-0.066f, 0.012f}, {-0.046f, 0.044f}, {0.046f, 0.044f}, {0.066f, 0.012f}, {0.048f, -0.046f}, {-0.048f, -0.046f}}, -0.012f, 0.026f, rgb(0x242629), in(LEATHER)); plate({{-0.052f, 0.010f}, {-0.037f, 0.034f}, {0.037f, 0.034f}, {0.052f, 0.010f}, {0.038f, -0.036f}, {-0.038f, -0.036f}}, 0.020f, 0.031f, rgb(0x2b2d31), in(LEATHER)); slab(t, f, 0, 0.002f, 0.0160f, 0.0060f, 0.0325f, satin, in(METAL)); slab(t, f, 0, 0.002f, 0.0130f, 0.0036f, 0.0330f, rgb(0x1b2c58), in(METAL));
        for (float m : {-1.f, 1.f}) { const Face g_{vec3(0, 0.004f, 0), f.X, f.U, f.N}; slab(t, g_, m * 0.112f, 0.004f, 0.056f, 0.0270f, 0.0060f, satin, in(METAL)); slab(t, g_, m * 0.110f, 0.004f, 0.0480f, 0.0215f, 0.0085f, rgb(0x17181b), in(PLASTIC)); for (int i = 0; i < 2; i++) for (int k = -1; k < 2; k += 2) slab(t, g_, m * (0.092f + i * 0.036f), 0.004f + k * 0.0140f, 0.0160f, 0.0062f, 0.0100f, rgb(0x2a2c30), in(PLASTIC)); slab(t, g_, m * 0.110f, 0.004f, 0.0300f, 0.0034f, 0.0120f, satin * 0.9f, in(METAL));
            const vec3 a(-m * 0.022f, 0.002f, -0.040f), b(-m * 0.046f, 0.000f, -0.150f), d_ = b - a; const float l = glm::length(d_); const vec3 w = d_ / l, sd = glm::normalize(glm::cross(w, vec3(0, 1, 0))); t.addOrientedBox((a + b) * 0.5f, vec3(0.0105f, 0.0060f, l * 0.5f), mat3(sd, vec3(0, 1, 0), w), satin * 0.85f, in(METAL)); }
        return;
    }
    const float R = 0.178f, r = muscle ? 0.0125f : 0.0150f; const vec3 leather = rgb(0x2b2c30), dark = rgb(0x303237);
    Face f{vec3(0), vec3(-1, 0, 0), vec3(0, 0, 1), vec3(0, 1, 0)};
    grid(t, 44, 10, [&](float u, float v) {
        float a = u * 2 * PI, b = v * 2 * PI, rr = r * (1.f + (muscle ? 0.08f * std::cos(a * 22) : 0.14f * std::exp(-std::pow((std::fabs(std::sin(a)) - 0.42f) * 6, 2.f))) * (std::cos(b) < 0 ? 1.f : 0.3f)); // thumb rests
        vec3 k(std::cos(a), 0, std::sin(a)), n = k * std::cos(b) + vec3(0, std::sin(b), 0); return Pt{k * R + n * rr, n};
    }, muscle ? c.trim : leather, in(muscle ? WOOD : LEATHER), 1);
    if (!muscle) grid(t, 44, 1, [&](float u, float v) { float a = u * 2 * PI; vec3 k(std::cos(a), 0, std::sin(a)); return Pt{k * (R - r - 0.0008f) + vec3(0, (v - 0.5f) * 0.003f, 0), -k}; }, c.stitch, in(CLOTH, STITCH), 1);
    if (sporty) disc(t, f, 0, R, 0, 0.0085f, 0, 2 * PI, r + 0.001f, rgb(0xc03428), in(LEATHER));
    auto spoke = [&](float a, float w0, float w1, vec3 col, MatParams m) { // a from the driver's right, anticlockwise
        vec3 out_(-std::cos(a), 0, std::sin(a)), sd(std::sin(a), 0, std::cos(a));
        surf(t, 6, 6, [&](float u, float v) { float q = v * 2 * PI, l = lerpf(0.040f, R - r * 0.6f, u), w = lerpf(w0, w1, u); return out_ * l + sd * (std::cos(q) * w) + vec3(0, -0.012f + 0.012f * u + std::sin(q) * 0.0065f, 0); }, [&](vec3 p) { return out_ * glm::dot(p, out_) + vec3(0, -0.012f + 0.012f * (glm::dot(p, out_) - 0.04f) / (R - 0.04f), 0); }, col, m);
    };
    vec3 metal = rgb(0xa8acb2);
    if (muscle) for (float a : {0.12f, PI - 0.12f, -PI * 0.5f}) { spoke(a, 0.020f, 0.013f, CHROME, in(METAL)); for (int i = 0; i < 3; i++) disc(t, f, std::cos(a) * (0.080f + i * 0.030f), std::sin(a) * (0.080f + i * 0.030f), 0, 0.0065f - i * 0.0008f, 0, 2 * PI, 0.0010f + i * 0.0022f, rgb(0x0a0a0b), in(PLASTIC)); }
    else { for (float a : {0.f, PI}) spoke(a, 0.034f, 0.024f, dark, in(PLASTIC)); if (sporty) spoke(-PI * 0.5f, 0.024f, 0.016f, metal, in(METAL)); else for (float a : {-PI * 0.5f - 0.32f, -PI * 0.5f + 0.32f}) spoke(a, 0.014f, 0.012f, metal, in(METAL)); }
    vec3 hub = muscle ? vec3(0.042f, 0.020f, 0.042f) : vec3(sporty ? 0.052f : 0.066f, 0.024f, sporty ? 0.050f : 0.054f);
    pod(t, vec3(0), hub, muscle ? rgb(0x141416) : dark, in(LEATHER), 0.55f, 1, mat3(1.f), 20);
    disc(t, f, 0, 0, 0.0135f, 0.0165f, 0, 2 * PI, hub.y + 0.0008f, CHROME, in(METAL)); disc(t, f, 0, 0, 0, 0.0135f, 0, 2 * PI, hub.y + 0.0004f, sporty ? rgb(0xc03428) : rgb(0x203a5c), in(SCREEN)); disc(t, f, 0, 0, 0, 0.0075f, -0.5f, 0.5f, hub.y + 0.0010f, CHROME, in(METAL)); // badge
    if (!muscle) for (float m : {1.f, -1.f}) for (int i = 0; i < 4; i++) slab(t, f, m * (0.088f + (i & 1) * 0.020f), (i & 2 ? 0.0095f : -0.0095f), 0.0085f, 0.0075f, 0.0065f + (i & 1) * 0.001f, rgb(0x3c3f44), in(PLASTIC));
}
