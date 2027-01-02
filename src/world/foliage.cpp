#include "world/foliage.h"

namespace {
constexpr uint8_t LEAF = 1; // MAT_FOLIAGE style: lit from both sides, normals follow the crown

// A flat piece seen from both sides: the shader does not flip the normals of leaves, so both windings share the corners.
void tri2(MeshBuilder& mb, uint32_t a, uint32_t b, uint32_t c) { mb.tri(a, b, c); mb.tri(a, c, b); }

void bark(MeshBuilder& mb, vec3 a, vec3 b, float ra, float rb, int segs, vec3 col) { mb.addTube(a, b, ra, rb, segs, col, MatParams(MAT_DEFAULT, 0, 7)); }

// A trunk in one piece: rings of points that share their corners, so there is no edge or gap between one length and the next.
// kind 1: a palm, whose leaf scars are drawn by the shader (uv.y = metres along).
struct Ring { vec3 at; float r; vec3 col; float ao; };
void stem(MeshBuilder& mb, const std::vector<Ring>& rings, int sides, uint8_t kind = 0) {
    const uint32_t first = (uint32_t)mb.verts.size(); const int n = (int)rings.size(); float along = 0;
    for (int i = 0; i < n; i++) {
        const Ring &lo = rings[std::max(i - 1, 0)], &hi = rings[std::min(i + 1, n - 1)], &g = rings[i];
        const vec3 axis = glm::normalize(hi.at - lo.at), u = glm::normalize(glm::cross(vec3(0, 0, 1), axis)), v = glm::cross(u, axis);
        const float slope = (lo.r - hi.r) / std::max(glm::length(hi.at - lo.at), 0.01f);
        if (i) along += glm::length(g.at - rings[i - 1].at);
        for (int k = 0; k <= sides; k++) {
            const float a = 2 * PI * (k % sides) / sides; const vec3 d = u * std::cos(a) + v * std::sin(a);
            mb.vertex(g.at + d * g.r, d + axis * slope, g.col, {(float)k / sides, along}, MatParams(MAT_DEFAULT, 0, 7, kind), g.ao);
        }
    }
    for (int i = 0; i + 1 < n; i++)
        for (int k = 0; k < sides; k++) {
            uint32_t a = first + i * (sides + 1) + k, b = a + 1, c = a + sides + 1, d = c + 1;
            mb.tri(a, c, b); mb.tri(b, c, d);
        }
}

// A lumpy ball: the dark inside of a crown, and all there is of it far away.
void lump(MeshBuilder& mb, vec3 c, vec3 r, int rings, vec3 col, Rng& rng, float rough, vec3 crown) {
    int seg = rings * 2;
    std::vector<uint32_t> id((rings + 1) * (seg + 1));
    float ph[4] = {rng.range(0, 6.28f), rng.range(0, 6.28f), rng.range(0, 6.28f), rng.range(0, 6.28f)};
    for (int i = 0; i <= rings; i++)
        for (int j = 0; j <= seg; j++) {
            float t = PI * i / rings, p = 2 * PI * (j % seg) / seg;
            vec3 d(std::sin(t) * std::cos(p), std::cos(t), std::sin(t) * std::sin(p));
            float k = 1.f + rough * (std::sin(p * 3 + ph[0] + t * 2) * 0.5f + std::sin(t * 5 + ph[1] + p) * 0.35f + std::sin(p * 5 - t * 4 + ph[2]) * 0.3f);
            vec3 q = c + d * r * k;
            float ao = 0.45f + 0.55f * saturate(0.5f + 0.5f * d.y);
            id[i * (seg + 1) + j] = mb.vertex(q, glm::normalize(glm::normalize(q - crown) + d * 0.6f), col * (0.8f + 0.3f * k * saturate(0.6f + 0.4f * d.y)), {0, 0}, MatParams(MAT_FOLIAGE, 0, LEAF), ao);
        }
    for (int i = 0; i < rings; i++)
        for (int j = 0; j < seg; j++) {
            uint32_t a = id[i * (seg + 1) + j], b = id[i * (seg + 1) + j + 1], e = id[(i + 1) * (seg + 1) + j], f = id[(i + 1) * (seg + 1) + j + 1];
            if (i) mb.tri(a, b, e);
            if (i < rings - 1) mb.tri(b, f, e);
        }
}

// A twig's worth of leaves round a point: pointed ovals, each folded out of two triangles.
void sprig(MeshBuilder& mb, vec3 at, vec3 out, vec3 crown, float size, int leaves, vec3 col, Rng& r) {
    vec3 n = glm::normalize(glm::normalize(at - crown) + vec3(0, 0.25f, 0));
    float ao = 0.62f + 0.38f * saturate(0.5f + 0.5f * n.y);
    for (int i = 0; i < leaves; i++) {
        vec3 d = glm::normalize(out + vec3(r.range(-1, 1), r.range(-0.9f, 0.7f), r.range(-1, 1)) * 1.1f);
        vec3 s = glm::normalize(glm::cross(d, glm::normalize(vec3(r.range(-1, 1), 1.2f, r.range(-1, 1))) + vec3(0.01f)));
        float l = size * r.range(0.75f, 1.3f), w = l * r.range(0.24f, 0.34f);
        vec3 b = at + d * l * 0.12f, c = col * r.range(0.72f, 1.25f);
        MatParams m(MAT_FOLIAGE, 0, LEAF);
        uint32_t v0 = mb.vertex(b, n, c * 0.8f, {0, 0}, m, ao * 0.8f), v1 = mb.vertex(b + d * l * 0.45f + s * w, n, c, {1, 0}, m, ao),
                 v2 = mb.vertex(b + d * l - vec3(0, l * 0.12f, 0), n, c * 1.1f, {1, 1}, m, ao), v3 = mb.vertex(b + d * l * 0.45f - s * w, n, c, {0, 1}, m, ao);
        tri2(mb, v0, v1, v2); tri2(mb, v0, v2, v3);
    }
}

MeshBuilder palm(int shape, int lod) {
    MeshBuilder mb; Rng r(700 + shape);
    float lean = 0.35f + 0.55f * shape, la = r.range(0, 2 * PI);
    vec3 ld(std::cos(la) * lean, 0, std::sin(la) * lean);
    auto spine = [&](float t) { return ld * (t * t * 1.3f - t * 0.3f) + vec3(0, PLANT_H * 0.86f * t, 0); };
    vec3 trunk = rgb(0x8a7a66);
    int segs = lod == 0 ? 11 : lod == 1 ? 6 : 3, sides = lod == 0 ? 10 : lod == 1 ? 6 : 4;
    auto rad = [](float t) { return 0.15f + 0.05f * (1 - t) + 0.13f * std::exp(-t * 14.f); };
    std::vector<Ring> rings;
    for (int i = 0; i <= segs; i++) {
        float t = std::pow(i / (float)segs, 1.35f); // closer together at the foot, where it flares
        rings.push_back({spine(t), rad(t), trunk * (0.76f + 0.19f * t), 0.72f + 0.28f * saturate(t * 8.f)});
    }
    if (lod < 2) { // the green crownshaft grows out of it
        const vec3 green = rgb(0x6f8a4a), end = spine(1); rings.back().at = end - vec3(0, 0.30f, 0);
        rings.push_back({end - vec3(0, 0.22f, 0), 0.172f, green * 0.85f, 1.f});
        rings.push_back({end + vec3(0, 0.15f, 0), 0.150f, green, 1.f});
        rings.push_back({end + vec3(0, 0.55f, 0), 0.085f, green, 0.8f});
    }
    stem(mb, rings, sides, 1);
    vec3 top = spine(1);
    if (lod == 0) for (int i = 0; i < 5; i++) { float a = i * 1.26f; mb.addSphere(top + vec3(std::cos(a) * 0.24f, -0.22f, std::sin(a) * 0.24f), 0.11f, 4, rgb(0x7a6a34), MatParams()); }
    int fronds = lod == 0 ? 19 : lod == 1 ? 15 : 9;
    for (int i = 0; i < fronds; i++) {
        float u = (i + 0.5f) / fronds; // 0: hanging below, 1: standing up in the middle
        float a = i * 2.39996f + r.range(-0.2f, 0.2f), el = lerpf(-0.45f, 1.15f, std::pow(u, 0.8f)) + r.range(-0.1f, 0.1f);
        float len = r.range(2.7f, 3.4f) * (1.f - 0.18f * std::fabs(u - 0.45f));
        bool dead = i < (lod == 2 ? 0 : 2);
        if (dead) { el = -1.15f; len *= 0.75f; }
        vec3 h(std::cos(a), 0, std::sin(a)), side(-h.z, 0, h.x);
        vec3 col = dead ? rgb(0x8a7048) : glm::mix(rgb(0x4d6b2c), rgb(0x7f9440), r.f() * (0.35f + 0.65f * u));
        float droop = dead ? 0.2f : r.range(1.0f, 1.5f) * (0.55f + 0.45f * u);
        auto arc = [&](float t) { float e = el - droop * t * t * 0.55f; (void)e; return top + vec3(0, 0.35f, 0) + (h * std::cos(el) + vec3(0, std::sin(el), 0)) * (len * t) - vec3(0, droop * len * 0.42f * t * t, 0); };
        MatParams m(MAT_FOLIAGE, 0, LEAF);
        auto nrm = [&](vec3 p) { return glm::normalize(glm::normalize(p - (top - vec3(0, 1.1f, 0))) + vec3(0, 0.5f, 0)); };
        if (lod == 0) {
            const int S = 8;
            for (int k = 0; k < S; k++) { // the rib
                vec3 p = arc(k / (float)S), q = arc((k + 1) / (float)S); float w = 0.035f * (1.f - k / (float)S) + 0.008f;
                uint32_t v0 = mb.vertex(p - side * w, nrm(p), col * 1.25f, {0, 0}, m), v1 = mb.vertex(p + side * w, nrm(p), col * 1.25f, {0, 0}, m), v2 = mb.vertex(q + side * w, nrm(q), col * 1.25f, {0, 0}, m), v3 = mb.vertex(q - side * w, nrm(q), col * 1.25f, {0, 0}, m);
                tri2(mb, v0, v1, v2); tri2(mb, v0, v2, v3);
            }
            const int L = 24;
            for (int k = 2; k < L; k++)
                for (int sd = -1; sd <= 1; sd += 2) { // leaflets hang off either side, longest in the middle
                    float t = (k + 0.5f * (sd > 0) + r.range(-0.2f, 0.2f)) / L;
                    vec3 p = arc(t), along = glm::normalize(arc(std::min(t + 0.05f, 1.05f)) - p);
                    float l = 0.78f * std::pow(std::sin(PI * std::min(0.12f + t * 0.86f, 1.f)), 0.6f) * r.range(0.85f, 1.12f);
                    vec3 d = glm::normalize(side * (float)sd + along * (0.45f + 0.9f * t) + vec3(0, -0.28f - (dead ? 1.f : 0.25f * r.f()), 0));
                    vec3 tip = p + d * l - vec3(0, 0.16f * l, 0), c = col * r.range(0.78f, 1.18f), nn = nrm(p);
                    float ao = 0.6f + 0.4f * u;
                    uint32_t v0 = mb.vertex(p - along * 0.035f, nn, c * 0.85f, {0, 0}, m, ao), v1 = mb.vertex(p + along * 0.045f, nn, c * 0.85f, {0, 0}, m, ao), v2 = mb.vertex(tip, nn, c * 1.1f, {1, 1}, m, ao);
                    tri2(mb, v0, v1, v2);
                }
        } else { // two folded strips with a ragged edge
            const int S = lod == 1 ? 6 : 3;
            for (int sd = -1; sd <= 1; sd += 2) {
                uint32_t prevIn = 0, prevOut = 0;
                for (int k = 0; k <= S; k++) {
                    float t = k / (float)S; vec3 p = arc(t), nn = nrm(p);
                    float w = 0.62f * std::pow(std::sin(PI * clampf(0.10f + t * 0.9f, 0.f, 1.f)), 0.7f) * (lod == 1 && (k & 1) ? 0.72f : 1.f);
                    vec3 o = p + side * (sd * w * 0.86f) + h * (w * 0.4f) - vec3(0, w * 0.45f, 0);
                    float ao = 0.55f + 0.4f * u;
                    uint32_t in = mb.vertex(p, nn, col * 0.72f, {0, 0}, m, ao), out = mb.vertex(o, nn, col * 0.66f, {1, 0}, m, ao);
                    if (k) { tri2(mb, prevIn, prevOut, out); tri2(mb, prevIn, out, in); }
                    prevIn = in; prevOut = out;
                }
            }
        }
    }
    return mb;
}

MeshBuilder tree(bool cypress, int shape, int lod, bool street = false) { // street: a clean trunk with a wide, open crown above head height
    MeshBuilder mb; Rng r(900 + shape + (cypress ? 50 : street ? 80 : 0));
    vec3 trunk = cypress ? rgb(0x83796c) : rgb(0x6b5a48), green = cypress ? rgb(0x5a6e3c) : shape == 1 ? rgb(0x55702f) : rgb(0x4a6630);
    if (street) green = shape == 0 ? rgb(0x47632f) : shape == 1 ? rgb(0x546b33) : rgb(0x3f5c36);
    const float H = PLANT_H;
    float fork = H * (cypress ? 0.45f : street ? 0.40f : 0.30f);
    vec3 bend(r.range(-0.3f, 0.3f), fork, r.range(-0.3f, 0.3f));
    int sides = lod == 0 ? 8 : lod == 1 ? 5 : 3;
    const float foot = cypress ? 0.55f : street ? 0.22f : 0.34f, mid = street ? 0.17f : 0.24f;
    const vec3 knee = bend * vec3(0.3f, 0.18f, 0.3f);
    if (lod == 2) stem(mb, {{vec3(0), foot, trunk * 0.85f, 0.85f}, {knee, mid, trunk * 0.93f, 1.f}, {bend, street ? 0.13f : 0.17f, trunk, 1.f}}, 4);
    else stem(mb, {{vec3(0), foot, trunk * 0.80f, 0.75f}, {knee * vec3(0.4f, 0.45f, 0.4f), lerpf(foot, mid, 0.68f), trunk * 0.87f, 0.9f}, {knee, mid, trunk * 0.92f, 1.f},
                   {glm::mix(knee, bend, 0.55f), lerpf(mid, street ? 0.13f : 0.17f, 0.6f), trunk, 1.f}, {bend + vec3(0, 0.05f, 0), street ? 0.13f : 0.17f, trunk, 1.f}}, lod == 0 ? 9 : 6);
    vec3 crown(bend.x, H * (cypress ? 0.70f : street ? 0.71f : 0.64f), bend.z);
    int n = cypress ? 5 : street ? 7 : 6;
    std::vector<std::pair<vec3, vec3>> lumps;
    for (int i = 0; i < n; i++) {
        float a = i * 2.39996f + shape, k = i / (float)(n - 1);
        vec3 c = cypress ? vec3(std::cos(a) * 0.75f, lerpf(-1.6f, 1.75f, k), std::sin(a) * 0.75f) : vec3(std::cos(a) * 1.55f, lerpf(-0.75f, 1.45f, k * k), std::sin(a) * 1.55f);
        if (street) { float out = i % 2 ? 1.15f : 1.75f; c = vec3(std::cos(a) * out, i % 2 ? 0.75f : -0.35f + 0.5f * r.f(), std::sin(a) * out); }
        if (i == n - 1) { c.x *= 0.2f; c.z *= 0.2f; }
        vec3 rr = cypress ? vec3(1.25f - 0.45f * k, 0.95f, 1.25f - 0.45f * k) : vec3(1.55f, 1.12f, 1.55f) * r.range(0.86f, 1.12f);
        if (street) rr = vec3(1.35f, 0.85f, 1.35f) * r.range(0.85f, 1.15f);
        lumps.push_back({crown + c, rr});
        if (lod < 2) bark(mb, bend, crown + c * 0.8f, 0.12f, 0.04f, std::max(4, sides - 3), trunk * 0.9f);
    }
    for (auto& [c, rr] : lumps) {
        if (street && lod == 2) rr.y *= 1.35f;
        lump(mb, c, rr * (lod == 0 ? (street ? 0.44f : 0.80f) : lod == 1 ? (street ? 0.60f : 0.90f) : 1.02f), lod == 0 ? 6 : lod == 1 ? 5 : 4, green * (lod == 0 ? 0.42f : lod == 1 ? 0.62f : street ? 1.15f : 0.80f), r, lod == 2 ? 0.16f : 0.11f, crown);
        int s = lod == 0 ? 52 : lod == 1 ? 26 : 0;
        for (int i = 0; i < s; i++) { // twigs even over the outside
            float y = 1.f - 2.f * (i + 0.5f) / s, a = i * 2.39996f + r.range(-0.3f, 0.3f), q = std::sqrt(std::max(0.f, 1.f - y * y));
            vec3 d(std::cos(a) * q, y, std::sin(a) * q), at = c + d * rr * r.range(0.78f, 1.04f);
            bool inside = false;
            for (auto& [c2, r2] : lumps) if (c2 != c && glm::length((at - c2) / r2) < 0.72f) inside = true;
            if (inside) continue;
            vec3 hang = cypress ? vec3(0, -0.7f, 0) : vec3(0);
            sprig(mb, at, d + hang, crown, lod == 0 ? 0.40f : 0.72f, lod == 0 ? 7 : 3, green * (0.80f + 0.35f * saturate(0.5f + 0.5f * y)), r);
        }
    }
    return mb;
}

// Big torn paddles arching out of a short thick stem: bananas and their cousins by every fence.
MeshBuilder banana(int shape, int lod) {
    MeshBuilder mb; Rng r(1300 + shape); const float H = PLANT_H; const vec3 stalk = rgb(0x7a7a48), green = rgb(0x4f7a2e);
    const int stems = lod == 2 ? 1 : 2 + (shape & 1), S = lod == 0 ? 7 : lod == 1 ? 4 : 2;
    for (int st = 0; st < stems; st++) {
        const float a0 = st * 2.3f + shape, tall = H * (st ? r.range(0.32f, 0.45f) : 0.50f); const vec3 foot(st ? std::cos(a0) * 1.1f : 0, 0, st ? std::sin(a0) * 1.1f : 0), top = foot * 1.25f + vec3(0, tall, 0);
        stem(mb, {{foot, 0.42f, stalk * 0.7f, 0.7f}, {glm::mix(foot, top, 0.5f), 0.32f, stalk * 0.9f, 0.9f}, {top, 0.20f, glm::mix(stalk, green, 0.5f), 1.f}}, lod == 0 ? 8 : 5);
        const int n = (lod == 2 ? 7 : 8) - st;
        for (int i = 0; i < n; i++) {
            const float a = i * 2.39996f + shape + st, el = lerpf(0.35f, 1.25f, (i + 0.5f) / n), len = H * r.range(0.44f, 0.58f) * (st ? 0.75f : 1.f), drop = r.range(0.7f, 1.2f), wide = len * r.range(0.13f, 0.17f); const bool dead = i == 0 && lod < 2;
            const vec3 h(std::cos(a), 0, std::sin(a)), sd(-h.z, 0, h.x), col = dead ? rgb(0x8a6c3c) : glm::mix(green, rgb(0x86a03c), r.f() * 0.6f);
            auto arc = [&](float t) { return top + (h * std::cos(el) + vec3(0, std::sin(el), 0)) * (len * t) - vec3(0, (dead ? 1.7f : drop) * len * 0.55f * t * t, 0); };
            for (int side = -1; side <= 1; side += 2) { uint32_t in0 = 0, out0 = 0;
                for (int k = 0; k <= S; k++) { const float t = 0.10f + 0.90f * k / S, w = wide * std::pow(std::sin(PI * clampf(0.08f + (t - 0.1f) * 0.98f, 0.f, 0.985f)), 0.55f); const vec3 p = arc(t), nn = glm::normalize(vec3(0, 1, 0) + h * 0.35f + sd * (side * 0.45f));
                    const vec3 o = p + sd * (side * w) + vec3(0, w * 0.28f - (lod == 0 && (k & 1) ? w * 0.22f : 0.f), 0); const float ao = 0.6f + 0.4f * t; const MatParams m(MAT_FOLIAGE, 0, LEAF);
                    const uint32_t in = mb.vertex(p, nn, col * 1.25f, {0, 0}, m, ao), out = mb.vertex(o, nn, col * (0.80f + 0.12f * (k & 1)), {1, 0}, m, ao); if (k) { tri2(mb, in0, out0, out); tri2(mb, in0, out, in); } in0 = in; out0 = out; } }
        }
    }
    return mb;
}

// A flame tree: a low fork and a crown as flat and wide as a parasol, red all over the top.
MeshBuilder flame(int shape, int lod) {
    MeshBuilder mb; Rng r(1400 + shape); const vec3 trunk = rgb(0x85786a), fork(0.2f, PLANT_H * 0.34f, 0.1f * shape); const int n = 7;
    stem(mb, {{vec3(0), 0.36f, trunk * 0.8f, 0.75f}, {fork * vec3(0.4f, 0.5f, 0.4f), 0.25f, trunk * 0.9f, 1.f}, {fork, 0.19f, trunk, 1.f}}, lod == 0 ? 8 : 5);
    const vec3 crown(0, PLANT_H * 0.55f, 0), red = rgb(0xb02a14), green = rgb(0x4f6a2c);
    for (int i = 0; i < n; i++) {
        const float a = i * 2.39996f + shape, out = i ? 2.0f + 0.9f * (i % 2) : 0.2f; const vec3 c(std::cos(a) * out, PLANT_H * 0.76f - out * 0.18f, std::sin(a) * out), rr(1.6f, 0.62f, 1.6f);
        if (lod < 2) bark(mb, fork, c - vec3(0, 0.2f, 0), 0.11f, 0.035f, lod == 0 ? 5 : 4, trunk * 0.9f);
        lump(mb, c, rr * (lod == 0 ? 0.62f : lod == 1 ? 0.8f : 1.f), lod == 0 ? 5 : 4, lod == 2 ? glm::mix(green, red, 0.62f) : green * 0.5f, r, 0.25f, crown);
        const int s = lod == 0 ? 46 : lod == 1 ? 20 : 0;
        for (int k = 0; k < s; k++) { const float y = 1.f - 1.7f * (k + 0.5f) / s, b = k * 2.39996f, q = std::sqrt(std::max(0.f, 1.f - y * y)); const vec3 d(std::cos(b) * q, y, std::sin(b) * q); const bool bloom = y > -0.25f && r.chance(0.72f);
            sprig(mb, c + d * rr * r.range(0.8f, 1.05f), d, crown, lod == 0 ? 0.36f : 0.66f, lod == 0 ? 6 : 3, bloom ? glm::mix(red, rgb(0xd8501c), r.f() * 0.6f) : green, r); }
    }
    return mb;
}

MeshBuilder bush(int shape, int lod) { // built 8 m high like the rest, used at knee to chest height
    MeshBuilder mb; Rng r(1500 + shape); const vec3 green = shape == 0 ? rgb(0x4d6b2e) : shape == 1 ? rgb(0x6a7a38) : rgb(0x3f6038), crown(0, 1.5f, 0); const float H = PLANT_H;
    for (int i = 0; i < 3; i++) { const float a = i * 2.1f + shape; const vec3 c(std::cos(a) * 1.7f, H * (0.42f + 0.10f * (i == shape)), std::sin(a) * 1.7f), rr(3.0f, H * 0.42f, 3.0f);
        lump(mb, c, rr * (lod == 0 ? 0.78f : 0.95f), lod == 0 ? 5 : 3, green * (lod == 0 ? 0.45f : 0.75f), r, 0.3f, crown);
        const int s = lod == 0 ? 34 : lod == 1 ? 12 : 0; for (int k = 0; k < s; k++) { const float y = 1.f - 1.6f * (k + 0.5f) / s, b = k * 2.39996f, q = std::sqrt(std::max(0.f, 1.f - y * y)); const vec3 d(std::cos(b) * q, y, std::sin(b) * q);
            sprig(mb, c + d * rr * r.range(0.85f, 1.08f), d, crown, lod == 0 ? 1.5f : 2.3f, lod == 0 ? 5 : 3, shape == 2 && r.chance(0.18f) ? rgb(0xc8487a) : green * r.range(0.85f, 1.2f), r); } }
    return mb;
}
// Sawgrass, reeds, sea oats: a tuft of long blades. 8 m high like the rest, used at a meter or two.
MeshBuilder reed(int shape, int lod) {
    MeshBuilder mb; Rng r(1600 + shape); const MatParams m(MAT_FOLIAGE, 0, LEAF); const int n = lod == 0 ? 34 : lod == 1 ? 15 : 7; const float H = PLANT_H, fat = lod == 0 ? 1.f : lod == 1 ? 1.9f : 3.4f;
    for (int i = 0; i < n; i++) { const float a = i * 2.39996f + r.range(-0.4f, 0.4f), out = r.range(0.1f, 2.3f), h = H * r.range(0.62f, 1.02f), lean = r.range(0.4f, 2.2f), w = r.range(0.07f, 0.12f) * fat; const vec3 d(std::cos(a), 0, std::sin(a)), s(-d.z, 0, d.x), foot = d * out, n_ = glm::normalize(d * 0.4f + vec3(0, 1, 0)), col = glm::mix(rgb(0x6f8038), rgb(0xa3985a), r.f());
        uint32_t v[2]{}; const int S = lod == 0 ? 3 : 2; for (int k = 0; k <= S; k++) { const float t = k / (float)S, q = w * (1.f - 0.85f * t); const vec3 p = foot + d * (lean * t * t) + vec3(0, h * t, 0); const uint32_t a0 = mb.vertex(p - s * q, n_, col * (0.55f + 0.6f * t), {0, t}, m, 0.5f + 0.5f * t), a1 = mb.vertex(p + s * q, n_, col * (0.55f + 0.6f * t), {1, t}, m, 0.5f + 0.5f * t); if (k) { tri2(mb, v[0], v[1], a1); tri2(mb, v[0], a1, a0); } v[0] = a0; v[1] = a1; } }
    return mb;
}

// Red mangrove: a low dense crown on a cage of arching roots.
MeshBuilder mangrove(int shape, int lod) {
    MeshBuilder mb; Rng r(1700 + shape); const vec3 wood = rgb(0x6a5848), green = shape == 1 ? rgb(0x4f6b34) : rgb(0x43602f), crown(0, PLANT_H * 0.5f, 0), fork(0.1f, PLANT_H * 0.36f, 0); const int roots = lod == 0 ? 9 : lod == 1 ? 6 : 3;
    for (int i = 0; i < roots; i++) { const float a = i * 2.39996f + shape, out = r.range(1.3f, 2.5f); const vec3 foot(std::cos(a) * out, -0.5f, std::sin(a) * out), knee(foot.x * 0.62f, PLANT_H * r.range(0.17f, 0.24f), foot.z * 0.62f); if (lod < 2) { bark(mb, foot, knee, 0.09f, 0.10f, lod == 0 ? 5 : 3, wood * 0.75f); bark(mb, knee, fork, 0.10f, 0.14f, lod == 0 ? 5 : 3, wood); } else bark(mb, foot, fork, 0.10f, 0.14f, 3, wood * 0.85f); }
    for (int i = 0; i < 6; i++) { const float a = i * 2.39996f + shape, out = i ? 1.9f : 0.f; const vec3 c(std::cos(a) * out, PLANT_H * (0.60f + 0.10f * (i % 3)), std::sin(a) * out), rr(1.9f, 1.35f, 1.9f); if (lod < 2) bark(mb, fork, c, 0.12f, 0.05f, 4, wood);
        lump(mb, c, rr * (lod == 0 ? 0.74f : lod == 1 ? 0.88f : 1.02f), lod == 0 ? 5 : 4, green * (lod == 0 ? 0.42f : lod == 1 ? 0.62f : 0.85f), r, 0.28f, crown); const int s = lod == 0 ? 40 : lod == 1 ? 16 : 0; for (int k = 0; k < s; k++) { const float y = 1.f - 1.8f * (k + 0.5f) / s, b = k * 2.39996f, q = std::sqrt(std::max(0.f, 1.f - y * y)); const vec3 d(std::cos(b) * q, y, std::sin(b) * q); sprig(mb, c + d * rr * r.range(0.8f, 1.04f), d, crown, lod == 0 ? 0.55f : 0.95f, lod == 0 ? 6 : 3, green * r.range(0.85f, 1.2f), r); } }
    return mb;
}

// Slash pine: a tall bare trunk and its needles in flat clouds near the top.
MeshBuilder pine(int shape, int lod) {
    MeshBuilder mb; Rng r(1800 + shape); const vec3 trunk = rgb(0x7a5a44), green = rgb(0x4a6238); const float H = PLANT_H; const vec3 top(r.range(-0.25f, 0.25f), H * 0.94f, r.range(-0.25f, 0.25f)), crown(0, H * 0.70f, 0);
    stem(mb, {{vec3(0), 0.24f, trunk * 0.75f, 0.75f}, {top * vec3(0.3f, 0.35f, 0.3f), 0.17f, trunk * 0.9f, 1.f}, {top * vec3(0.7f, 0.72f, 0.7f), 0.11f, trunk, 1.f}, {top, 0.04f, trunk, 1.f}}, lod == 0 ? 8 : lod == 1 ? 5 : 3);
    const int n = lod == 2 ? 5 : 8; for (int i = 0; i < n; i++) { const float t = (i + 0.5f) / n, a = i * 2.39996f + shape, out = lerpf(1.45f, 0.25f, t); const vec3 c(std::cos(a) * out, H * lerpf(0.56f, 0.97f, t), std::sin(a) * out), rr(lerpf(1.15f, 0.75f, t), 0.42f, lerpf(1.15f, 0.75f, t)); if (lod < 2) bark(mb, top * vec3(0.8f, 0.f, 0.8f) + vec3(0, c.y - 0.25f, 0), c, 0.05f, 0.025f, 3, trunk * 0.9f);
        lump(mb, c, rr * (lod == 0 ? 0.55f : lod == 1 ? 0.8f : vec3(1.15f, 1.5f, 1.15f).x), lod == 0 ? 4 : 3, green * (lod == 0 ? 0.5f : 0.8f), r, 0.3f, crown); const int s = lod == 0 ? 30 : lod == 1 ? 12 : 0; for (int k = 0; k < s; k++) { const float y = 1.f - 1.7f * (k + 0.5f) / s, b = k * 2.39996f, q = std::sqrt(std::max(0.f, 1.f - y * y)); const vec3 d(std::cos(b) * q, y, std::sin(b) * q); sprig(mb, c + d * rr * 0.85f, d + vec3(0, 0.3f, 0), crown, lod == 0 ? 0.42f : 0.8f, lod == 0 ? 7 : 3, green * r.range(0.8f, 1.25f), r); } }
    return mb;
}
} // namespace

MeshBuilder buildPlant(PlantKind k, int shape, int lod) { if (k == PlantKind::Reed) return reed(shape, lod); if (k == PlantKind::Mangrove) return mangrove(shape, lod); if (k == PlantKind::Pine) return pine(shape, lod);  if (k == PlantKind::Banana) return banana(shape, lod); if (k == PlantKind::Flame) return flame(shape, lod); if (k == PlantKind::Bush) return bush(shape, lod); return k == PlantKind::Palm ? palm(shape, lod) : tree(k == PlantKind::Cypress, shape, lod, k == PlantKind::Street); }

MeshBuilder buildGrassPatch(int shape) {
    MeshBuilder mb; Rng r(1500 + shape);
    MatParams m(MAT_FOLIAGE, 0, 2); // style 2: short, so it only shivers
    for (int i = 0; i < 9; i++) {
        vec3 c(r.range(-0.5f, 0.5f) * GRASS_CELL, 0, r.range(-0.5f, 0.5f) * GRASS_CELL);
        float tall = r.range(0.10f, 0.24f) * (r.chance(0.12f) ? 1.7f : 1.f);
        vec3 col = glm::mix(rgb(0x5d7a3a), rgb(0x8c8f55), r.f() * r.f());
        for (int b = 0; b < 7; b++) {
            float a = r.range(0, 2 * PI), out = r.range(0.02f, 0.10f), h = tall * r.range(0.6f, 1.1f), w = r.range(0.006f, 0.011f);
            vec3 d(std::cos(a), 0, std::sin(a)), s(-d.z, 0, d.x), p = c + d * out * 0.5f, n = glm::normalize(d * 0.35f + vec3(0, 1, 0));
            uint32_t v0 = mb.vertex(p - s * w - vec3(0, 0.03f, 0), n, col * 0.62f, {0, 0}, m, 0.55f), v1 = mb.vertex(p + s * w - vec3(0, 0.03f, 0), n, col * 0.62f, {1, 0}, m, 0.55f),
                     v2 = mb.vertex(p + d * (h * r.range(0.25f, 0.75f)) + vec3(0, h, 0), n, col * r.range(0.95f, 1.2f), {0.5f, 1}, m, 1.f);
            tri2(mb, v0, v1, v2);
        }
    }
    return mb;
}
