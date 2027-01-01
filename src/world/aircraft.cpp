// Aircraft built from curves: a body lofted through rings, wings and tails with a real section, glass let into the skin,
// flaps and rudders standing off it by a finger's width, legs, tires, struts, floats, engines.
#include "world/aircraft.h"
#include <algorithm>
#include <array>
#include <functional>
#include "stb_easy_font.h"

namespace aircraft {
namespace {
struct Ring { float z, y, w, up, down, box; }; // middle height, half width, height above and below it, 2 = ellipse, more = squarer
const MatParams P(MAT_PAINT), G(MAT_GLASS), M;
const vec3 GLASS = rgb(0x16222b), STEEL = rgb(0x8e9498), DARK = rgb(0x1b1d1f), TIRE = rgb(0x141414);

vec3 on(const Ring& r, float a) {
    const float c = std::cos(a), s = std::sin(a), e = 2.f / r.box; auto f = [&](float v) { return (v < 0 ? -1.f : 1.f) * std::pow(std::fabs(v), e); };
    return vec3(r.w * f(c), r.y + (s > 0 ? r.up : r.down) * f(s), r.z);
}
void face(MeshBuilder& m, vec3 a, vec3 b, vec3 c, vec3 d, vec3 out, vec3 col, MatParams mp) {
    if (glm::dot(glm::cross(b - a, d - a) + glm::cross(c - b, d - b) * 0.5f, out) < 0) std::swap(b, d);
    m.addQuad(a, b, c, d, col, mp);
}
Ring blend(const std::vector<Ring>& R, float t) { // a smooth line through all the rings
    const int n = (int)R.size(), i = std::clamp((int)t, 0, n - 2); const float u = t - i; const Ring &p0 = R[std::max(i - 1, 0)], &p1 = R[i], &p2 = R[i + 1], &p3 = R[std::min(i + 2, n - 1)];
    auto c = [&](float a, float b, float cc, float d) { return 0.5f * (2 * b + (cc - a) * u + (2 * a - 5 * b + 4 * cc - d) * u * u + (3 * b - a - 3 * cc + d) * u * u * u); };
    return {lerpf(p1.z, p2.z, u), c(p0.y, p1.y, p2.y, p3.y), std::max(0.005f, c(p0.w, p1.w, p2.w, p3.w)), std::max(0.005f, c(p0.up, p1.up, p2.up, p3.up)), std::max(0.005f, c(p0.down, p1.down, p2.down, p3.down)), std::max(1.6f, lerpf(p1.box, p2.box, u))};
}
using Skin = std::function<void(float z, float deg, vec3& col, MatParams& mp)>; // deg: 0 the side, 90 the top, -90 the belly
void loft(MeshBuilder& m, const std::vector<Ring>& R, vec3 shift, const Skin& skin, int around = 28, int fine = 5) {
    const int N = ((int)R.size() - 1) * fine; std::vector<Ring> r(N + 1); for (int i = 0; i <= N; i++) r[i] = blend(R, std::min(i / (float)fine, R.size() - 1.001f));
    auto at = [&](int i, int k) { return on(r[std::clamp(i, 0, N)], 2 * PI * k / around); };
    auto nor = [&](int i, int k) { const vec3 v = glm::cross(at(i, k + 1) - at(i, k - 1), at(i + 1, k) - at(i - 1, k)); return glm::length(v) > 1e-9f ? glm::normalize(v) : vec3(0, 0, i ? 1 : -1); };
    float sign = 1; { const vec3 p = at(N / 2, around / 4); const vec3 n = nor(N / 2, around / 4); sign = n.y * (p.y - r[N / 2].y) > 0 ? 1.f : -1.f; }
    for (int i = 0; i < N; i++) for (int k = 0; k < around; k++) {
        vec3 col(1); MatParams mp = P; float deg = 360.f * (k + 0.5f) / around; if (deg > 180.f) deg -= 360.f; if (deg > 90.f) deg = 180.f - deg; if (deg < -90.f) deg = -180.f - deg;
        skin((r[i].z + r[i + 1].z) * 0.5f, deg, col, mp);
        uint32_t v[4]; const int I[4] = {i, i, i + 1, i + 1}, K[4] = {k, k + 1, k + 1, k};
        for (int j = 0; j < 4; j++) v[j] = m.vertex(at(I[j], K[j]) + shift, nor(I[j], K[j]) * sign, col, vec2(0), mp);
        if (glm::dot(glm::cross(at(i, k + 1) - at(i, k), at(i + 1, k) - at(i, k)), nor(i, k) * sign) > 0) m.quad(v[0], v[1], v[2], v[3]); else m.quad(v[3], v[2], v[1], v[0]);
    }
    for (int e = 0; e < 2; e++) { // ends that are not points are closed
        const Ring& q = r[e ? N : 0]; if (q.w < 0.02f) continue; vec3 col(1); MatParams mp = P; skin(q.z, 0, col, mp);
        for (int k = 0; k < around; k += 2) face(m, vec3(0, q.y, q.z) + shift, on(q, 2 * PI * k / around) + shift, on(q, 2 * PI * (k + 1) / around) + shift, on(q, 2 * PI * (k + 2) / around) + shift, vec3(0, 0, e ? 1 : -1), col, mp);
    }
}
// A wing, a tail or a fin: from the front edge of its root to that of its tip. up: which way its upper side looks.
void wing(MeshBuilder& m, vec3 root, vec3 tip, float cr, float ct, float thick, vec3 up, vec3 col, vec3 tipCol, vec3 flap, float droop = 0) {
    constexpr int N = 7; const float X[N] = {0, 0.04f, 0.14f, 0.32f, 0.55f, 0.74f, 1.f}, U[N] = {0, 0.34f, 0.60f, 0.68f, 0.50f, 0.30f, 0.02f}, D[N] = {0, 0.22f, 0.32f, 0.32f, 0.22f, 0.13f, 0.02f};
    auto P_ = [&](float s, int i, bool top) { const float c = lerpf(cr, ct, s); return glm::mix(root, tip, s) + vec3(0, 0, -X[i] * c) + up * ((top ? U[i] : -D[i]) * thick * c); };
    const int S = 6;
    for (int j = 0; j < S; j++) for (int i = 0; i + 1 < N; i++) for (bool top : {true, false}) {
        const float a = j / (float)S, b = (j + 1) / (float)S; const bool moving = i == N - 2;
        const vec3 c = moving ? flap : b > 0.999f ? tipCol : col; const vec3 lower = moving ? -up * droop * lerpf(cr, ct, a) : vec3(0);
        face(m, P_(a, i, top), P_(b, i, top), P_(b, i + 1, top) + lower, P_(a, i + 1, top) + lower, (top ? up : -up) + vec3(0, 0, i == 0 ? 1.5f : 0.f), c, P);
    }
    for (int i = 0; i + 1 < N; i++) face(m, P_(1, i, true), P_(1, i + 1, true), P_(1, i + 1, false), P_(1, i, false), tip - root, tipCol, P); // the end
    for (bool top : {true, false}) { // the gap in front of the flap and the aileron, and the one between them
        const vec3 o = (top ? up : -up) * 0.006f; auto line = [&](vec3 a, vec3 b, vec3 w) { face(m, a + o, b + o, b + o + w, a + o + w, top ? up : -up, DARK, M); };
        line(P_(0.05f, N - 2, top), P_(0.96f, N - 2, top), vec3(0, 0, 0.022f));
        const vec3 along = glm::normalize(tip - root) * 0.02f; line(P_(0.55f, N - 2, top), P_(0.55f, N - 1, top), along);
    }
}
void wheel(MeshBuilder& m, vec3 c, float r, float half) {
    m.addTube(c - vec3(half, 0, 0), c + vec3(half, 0, 0), r, r, 18, TIRE, M); m.addTube(c - vec3(half + 0.008f, 0, 0), c + vec3(half + 0.008f, 0, 0), r * 0.52f, r * 0.52f, 12, rgb(0xc8ccd0), P);
}
void leg(MeshBuilder& m, vec3 top, vec3 hub, float r) {
    m.addTube(top, glm::mix(top, hub, 0.62f), r * 1.35f, r * 1.35f, 10, rgb(0xd8dadc), P); m.addTube(glm::mix(top, hub, 0.55f), hub + vec3(0, 0.02f, 0), r * 0.8f, r * 0.8f, 10, STEEL, P);
    m.addTube(glm::mix(top, hub, 0.45f) + vec3(0, 0, r * 2.4f), hub + vec3(0, 0.10f, r * 1.4f), r * 0.4f, r * 0.4f, 6, STEEL, P);
}
void lamp(MeshBuilder& m, vec3 c, vec3 col) { m.addSphere(c, 0.055f, 6, col, MatParams(MAT_EMISSIVE, 2)); }
Skin livery(vec3 paint, vec3 trim, std::vector<std::array<float, 4>> glass, float band = 12.f, float bandAt = -8.f) { // glass: from z, to z, from deg, to deg
    return [=](float z, float deg, vec3& col, MatParams& mp) {
        col = std::fabs(deg - bandAt) < band ? trim : deg < bandAt - band ? glm::mix(paint, vec3(0.45f), 0.25f) : paint; mp = P;
        for (auto& g : glass) if (z > g[0] && z < g[1] && deg > g[2] && deg < g[3]) { col = GLASS; mp = G; }
    };
}
void engine(MeshBuilder& m, vec3 c, float len, float r, vec3 paint, vec3 trim) { // a piston engine in its cowling; c: the hub
    loft(m, {{-len, 0.02f, r * 0.22f, r * 0.3f, r * 0.2f, 2}, {-len * 0.62f, 0, r * 0.75f, r * 0.8f, r * 0.75f, 2.2f}, {-len * 0.25f, 0, r, r, r * 1.05f, 2.4f}, {-0.16f, 0, r * 0.94f, r * 0.9f, r, 2.4f}, {-0.05f, 0, r * 0.62f, r * 0.6f, r * 0.66f, 2.1f}}, c,
         [&](float z, float deg, vec3& col, MatParams& mp) { col = z > -0.24f ? trim : paint; mp = P; (void)deg; }, 20, 4);
    for (float s : {-1.f, 1.f}) m.addOrientedBox(c + vec3(s * r * 0.48f, 0.02f, -0.052f), vec3(r * 0.2f, r * 0.22f, 0.03f), mat3(1.f), DARK, M); // air intakes
    m.addTube(c + vec3(r * 0.5f, -r * 0.95f, -len * 0.3f), c + vec3(r * 0.56f, -r * 1.25f, -len * 0.42f), 0.05f, 0.05f, 8, rgb(0x5a4a40), M);
}
// A twin with its engines under the wings, for about eighty people. Thirty meters long and as wide; the wheels stand where the physics has them.
void airliner(MeshBuilder& m, vec3 paint, vec3 trim, bool gear) {
    const vec3 Y(0, 1, 0), flap = glm::mix(paint, vec3(0.5f), 0.20f), metal = rgb(0xaab0b6), wingCol = rgb(0xb4babf), red = rgb(0xff2010), green = rgb(0x18ff50);
    const std::vector<Ring> R = {{-14.5f, 5.02f, 0.14f, 0.16f, 0.18f, 2}, {-12.f, 4.72f, 0.74f, 0.76f, 0.86f, 2}, {-9.f, 4.34f, 1.24f, 1.30f, 1.36f, 2}, {-6.f, 4.06f, 1.50f, 1.58f, 1.60f, 2}, {-3.f, 4.f, 1.54f, 1.62f, 1.64f, 2}, {6.f, 4.f, 1.54f, 1.62f, 1.64f, 2}, {9.f, 3.98f, 1.52f, 1.58f, 1.62f, 2}, {11.f, 3.86f, 1.38f, 1.32f, 1.48f, 2}, {12.6f, 3.62f, 1.04f, 0.86f, 1.12f, 2}, {13.7f, 3.40f, 0.60f, 0.48f, 0.68f, 2}, {14.3f, 3.28f, 0.12f, 0.10f, 0.14f, 2}};
    auto ring = [&](float z) { int i = 0; while (i + 2 < (int)R.size() && R[i + 1].z < z) i++; return blend(R, i + saturate((z - R[i].z) / (R[i + 1].z - R[i].z))); };
    const float line = -15.f; // below the cabin windows: the color comes up from the belly toward the tail
    loft(m, R, vec3(0), [&](float z, float deg, vec3& c, MatParams& mp) { c = deg < line - 12.f || z < -13.4f ? trim : paint; if (deg < -52.f && z > -9.f) c = rgb(0x9aa0a6); mp = P; }, 36, 6);
    // A piece of something lying on the skin: z from, to; angle from, to (0 the left side, 90 the top, 180 the right)
    auto patch = [&](float z0, float z1, float a0, float a1, float lift, vec3 col, MatParams mp, int nz = 2, int na = 3) { auto at = [&](float u, float v) { const Ring r = ring(lerpf(z0, z1, u)); const float a = glm::radians(lerpf(a0, a1, v)); const vec3 q = on(r, a), o(0, r.y, r.z); return q + glm::normalize(q - o) * lift; }; for (int i = 0; i < nz; i++) for (int k = 0; k < na; k++) { const vec3 a = at((float)i / nz, (float)k / na), c = at((i + 1.f) / nz, (k + 1.f) / na); face(m, a, at((float)i / nz, (k + 1.f) / na), c, at((i + 1.f) / nz, (float)k / na), (a + c) * .5f - vec3(0, 4.f, (a.z + c.z) * .5f), col, mp); } };
    { // the color along the side, its edge a smooth curve that climbs to the fin; a thin bright line over it
        auto edge = [&](float z) { return line - 8.f + 112.f * smoothstepf(-5.f, -13.4f, z); }; auto at = [&](float z, float d, bool r, float lift) { const Ring q = ring(z); const float a = glm::radians(r ? 180.f - d : d); const vec3 p = on(q, a), o(0, q.y, q.z); return p + glm::normalize(p - o) * lift; };
        const int N = 60; for (bool r : {false, true}) for (int i = 0; i < N; i++) { const float a = lerpf(-13.5f, 13.2f, i / (float)N), b = lerpf(-13.5f, 13.2f, (i + 1.f) / N), ea = edge(a), eb = edge(b); for (int k = 0; k < 8; k++) { const float u = k / 8.f, v = (k + 1) / 8.f; const vec3 p = at(a, lerpf(-34.f, ea, u), r, .012f); face(m, p, at(a, lerpf(-34.f, ea, v), r, .012f), at(b, lerpf(-34.f, eb, v), r, .012f), at(b, lerpf(-34.f, eb, u), r, .012f), p - vec3(0, 4.f, p.z), trim, P); } const vec3 p = at(a, ea, r, .014f); face(m, p, at(a, ea + 3.5f, r, .014f), at(b, eb + 3.5f, r, .014f), at(b, eb, r, .014f), p - vec3(0, 4.f, p.z), metal, P); }
    }
    for (float z = -9.4f; z < 7.9f; z += 0.53f) for (bool r : {false, true}) { if (std::fabs(z - 0.7f) < 0.3f) continue; const float a = r ? 180 - 20.f : 20.f, h = r ? -5.6f : 5.6f; patch(z - 0.15f, z + 0.15f, a - h * 1.25f, a + h * 1.25f, 0.016f, rgb(0xd2d6d8), P, 1, 2); patch(z - 0.11f, z + 0.11f, a - h, a + h, 0.022f, GLASS, G, 1, 2); }
    for (auto& w : {vec4(11.85f, 12.52f, 54, 88), vec4(11.85f, 12.52f, 92, 126), vec4(11.45f, 12.32f, 29, 51), vec4(11.45f, 12.32f, 129, 151), vec4(10.86f, 11.38f, 25, 46), vec4(10.86f, 11.38f, 134, 155)}) { patch(w.x - .05f, w.y + .05f, w.z - 2.f, w.w + 2.f, 0.008f, DARK, M, 3, 4); patch(w.x, w.y, w.z, w.w, 0.016f, GLASS, G, 3, 4); }
    for (float z : {8.75f, -10.2f}) for (bool r : {false, true}) { const float s = r ? -1.f : 1.f, mid = r ? 180.f : 0.f; auto A = [&](float d) { return mid + s * d; }; for (float e : {-0.44f, 0.44f}) patch(z + e - 0.018f, z + e + 0.018f, A(-32), A(36), 0.017f, DARK, M, 1, 6); for (float d : {-32.f, 36.f}) patch(z - 0.44f, z + 0.44f, A(d - .6f), A(d + .6f), 0.017f, DARK, M, 1, 1); patch(z - 0.08f, z + 0.08f, A(16), A(25), 0.012f, GLASS, G, 1, 2); patch(z - 0.30f, z - 0.14f, A(-3), A(1), 0.02f, metal, P, 1, 1); } // doors
    for (float z : {3.9f, -6.2f}) patch(z - 0.7f, z + 0.7f, 218, 246, 0.008f, rgb(0x868c92), P, 2, 3); // holds
    { // the name along the cabin, over the windows
        static char buf[20000]; const char* name = "SOLACE"; const int n = stb_easy_font_print(0, 0, const_cast<char*>(name), nullptr, buf, sizeof buf); struct V { float x, y, z; unsigned char c[4]; }; const V* v = (const V*)buf; const float k = 0.115f;
        for (bool r : {false, true}) for (int q = 0; q < n; q++) { const V& a = v[q * 4]; const V& b = v[q * 4 + 2]; const float w = (float)stb_easy_font_width(const_cast<char*>(name)); auto Z = [&](float x) { return r ? 3.0f - w * k * .5f + x * k : 3.0f + w * k * .5f - x * k; }; auto D = [&](float y) { const float d = 62.f - y * 3.2f; return r ? 180.f - d : d; }; patch(std::min(Z(a.x), Z(b.x)), std::max(Z(a.x), Z(b.x)), D(a.y), D(b.y), 0.010f, trim, P, 1, 2); } }
    loft(m, {{-4.6f, 2.62f, 0.30f, 0.3f, 0.10f, 2.4f}, {-3.f, 2.60f, 1.30f, 0.5f, 0.42f, 2.6f}, {1.f, 2.60f, 1.52f, 0.5f, 0.50f, 2.6f}, {3.4f, 2.62f, 1.30f, 0.5f, 0.42f, 2.6f}, {4.8f, 2.66f, 0.30f, 0.3f, 0.12f, 2.4f}}, vec3(0), [&](float, float, vec3& c, MatParams& mp) { c = rgb(0x9aa0a6); mp = P; }, 24, 4); // where the wings go through
    for (float s : {-1.f, 1.f}) {
        wing(m, vec3(s * 1.1f, 2.72f, 3.5f), vec3(s * 4.9f, 3.08f, 1.15f), 5.9f, 3.55f, 0.125f, Y, wingCol, wingCol, flap); wing(m, vec3(s * 4.9f, 3.08f, 1.15f), vec3(s * 14.5f, 3.98f, -3.9f), 3.55f, 1.45f, 0.105f, Y, wingCol, wingCol, flap);
        wing(m, vec3(s * 14.5f, 3.98f, -3.9f), vec3(s * 15.15f, 5.75f, -5.25f), 1.42f, 0.55f, 0.07f, glm::normalize(vec3(-s, 0.35f, 0)), trim, trim, trim); lamp(m, vec3(s * 14.62f, 4.02f, -4.0f), s > 0 ? red : green);
        for (float k : {0.10f, 0.42f, 0.70f}) { const float x = lerpf(4.9f, 14.5f, k), y = lerpf(3.08f, 3.98f, k) - 0.12f, z = lerpf(1.15f, -3.9f, k) - lerpf(3.55f, 1.45f, k); loft(m, {{-0.55f, 0.02f, 0.02f, 0.03f, 0.03f, 2}, {-0.1f, -0.03f, 0.09f, 0.10f, 0.12f, 2}, {0.8f, -0.02f, 0.10f, 0.10f, 0.13f, 2}, {1.3f, 0.04f, 0.02f, 0.03f, 0.03f, 2}}, vec3(s * x, y, z), [&](float, float, vec3& c, MatParams& mp) { c = wingCol; mp = P; }, 10, 3); }
        // the engine: a bright lip, the fan behind it, the hot end and its cone
        const vec3 e(s * 4.9f, 1.82f, 2.6f);
        loft(m, {{-2.05f, 0, 0.66f, 0.66f, 0.66f, 2}, {-1.2f, 0, 0.84f, 0.84f, 0.84f, 2}, {0.3f, 0, 0.93f, 0.93f, 0.95f, 2}, {1.2f, 0, 0.91f, 0.91f, 0.90f, 2}, {1.62f, 0, 0.80f, 0.80f, 0.79f, 2}}, e, [&](float z, float, vec3& c, MatParams& mp) { c = z > 1.28f ? rgb(0xd6dade) : z > 0.95f ? paint : trim; mp = P; }, 28, 5);
        m.addTube(e + vec3(0, 0, 1.615f), e + vec3(0, 0, 1.635f), 0.72f, 0.72f, 26, rgb(0x101214), M); for (int k = 0; k < 18; k++) { const float a = 2 * PI * k / 18; m.addOrientedBox(e + vec3(std::cos(a), std::sin(a), 0) * 0.45f + vec3(0, 0, 1.645f), vec3(0.25f, 0.055f, 0.005f), glm::mat3_cast(glm::angleAxis(a, vec3(0, 0, 1)) * glm::angleAxis(0.55f, vec3(1, 0, 0))), rgb(0x6c7278), P); } m.addTube(e + vec3(0, 0, 1.64f), e + vec3(0, 0, 1.90f), 0.20f, 0.02f, 14, rgb(0x2a2d31), P); m.addOrientedBox(e + vec3(0.07f, 0.06f, 1.75f), vec3(0.035f, 0.012f, 0.05f), mat3(1.f), rgb(0xf0f0f0), M);
        m.addTube(e + vec3(0, 0, -2.0f), e + vec3(0, 0, -2.55f), 0.46f, 0.36f, 20, rgb(0x5a5650), P); m.addTube(e + vec3(0, 0, -2.5f), e + vec3(0, 0, -3.0f), 0.24f, 0.03f, 14, rgb(0x3a3733), P);
        for (int k = 0; k < 6; k++) { const float u = k / 6.f, z = lerpf(0.9f, -2.6f, u); m.addOrientedBox(e + vec3(0, lerpf(0.92f, 1.02f, u), z), vec3(0.10f, lerpf(0.10f, 0.26f, std::min(1.f, u * 2)), 0.32f), mat3(1.f), paint, P); } // what it hangs from
        wing(m, vec3(s * 0.45f, 5.15f, -10.3f), vec3(s * 5.1f, 5.55f, -12.75f), 2.9f, 1.25f, 0.095f, Y, wingCol, wingCol, flap);
        if (gear) { leg(m, vec3(s * 3.15f, 2.85f, -1.55f), vec3(s * 3.41f, 0.70f, -1.76f), 0.12f); m.addTube(vec3(s * 1.7f, 2.45f, -1.7f), vec3(s * 3.35f, 1.35f, -1.72f), 0.06f, 0.06f, 8, STEEL, P); for (float k : {-0.26f, 0.26f}) wheel(m, vec3(s * 3.41f + k, 0.66f, -1.76f), 0.66f, 0.15f); m.addOrientedBox(vec3(s * 3.72f, 1.85f, -1.65f), vec3(0.02f, 0.72f, 0.42f), mat3(1.f), rgb(0x9aa0a6), P); }
        m.addSphere(vec3(s * 1.5f, 2.78f, 3.55f), 0.11f, 8, rgb(0xfff6e0), MatParams(MAT_EMISSIVE, 2)); // landing lights in the roots
    }
    wing(m, vec3(0, 5.35f, -8.6f), vec3(0, 9.42f, -12.55f), 4.5f, 1.85f, 0.095f, vec3(1, 0, 0), trim, trim, glm::mix(trim, vec3(0.1f), 0.25f)); wing(m, vec3(0, 5.35f, -6.6f), vec3(0, 6.45f, -9.55f), 3.2f, 0.9f, 0.05f, vec3(1, 0, 0), trim, trim, trim);
    for (float s : {-1.f, 1.f}) for (int k = 0; k < 3; k++) { const float y = 6.7f + k * 0.42f, z = -10.9f - k * 0.42f; m.addOrientedBox(vec3(s * 0.155f - s * k * 0.008f, y, z), vec3(0.008f, 0.10f, 0.95f - k * 0.16f), glm::mat3_cast(glm::angleAxis(0.35f, vec3(1, 0, 0))), paint, P); } // three waves on the fin
    if (gear) { leg(m, vec3(0, 2.5f, 9.55f), vec3(0, 0.52f, 9.72f), 0.085f); for (float k : {-0.17f, 0.17f}) wheel(m, vec3(k, 0.46f, 9.72f), 0.46f, 0.10f); for (float s : {-1.f, 1.f}) m.addOrientedBox(vec3(s * 0.34f, 2.1f, 9.9f), vec3(0.015f, 0.35f, 0.7f), mat3(1.f), rgb(0x9aa0a6), P); m.addSphere(vec3(0, 1.35f, 9.78f), 0.09f, 8, rgb(0xfff6e0), MatParams(MAT_EMISSIVE, 2)); }
    lamp(m, vec3(0, 5.68f, 0.5f), red); lamp(m, vec3(0, 2.02f, 0.5f), red); lamp(m, vec3(0, 5.05f, -14.62f), rgb(0xffffff)); m.addOrientedBox(vec3(0, 5.78f, 3.2f), vec3(0.02f, 0.16f, 0.16f), mat3(1.f), paint, P);
}
}

const Spec& spec(int k) {
    static const Spec S[KINDS] = {
        {"Marlow 172", 8.3f, 11.0f, 2.8f, 27.f, 52.f, 1, {vec3(0, 1.32f, 3.78f), vec3(0)}, 0.95f},
        {"Corsair Twin Eighteen", 10.6f, 14.4f, 3.2f, 38.f, 72.f, 2, {vec3(2.15f, 1.72f, 2.62f), vec3(-2.15f, 1.72f, 2.62f)}, 1.12f},
        {"Pelican Floatplane", 9.2f, 13.4f, 3.9f, 28.f, 50.f, 1, {vec3(0, 2.22f, 4.30f), vec3(0)}, 1.10f},
        {"Meridian Private Business Jet", 13.6f, 13.8f, 4.3f, 46.f, 105.f, 0, {vec3(0), vec3(0)}, 0.f},
        {"Solace 230 Commercial Airliner", 29.92f,30.36f,9.46f,71.f,151.f,0,{vec3(0),vec3(0)},0.f}};
    return S[k];
}

void build(int kind, MeshBuilder& m, vec3 paint, vec3 trim, bool gear) {
    const vec3 Y(0, 1, 0), flap = glm::mix(paint, vec3(0.5f), 0.16f), red = rgb(0xff2010), green = rgb(0x18ff50);
    if(kind==Airliner){
        airliner(m,paint,trim,gear);
        return;
    }
    switch (kind) {
    case Prop: { // high wing on struts, a cabin for four, fixed wheels in spats
        loft(m, {{-4.45f, 1.72f, 0.05f, 0.10f, 0.10f, 2}, {-3.2f, 1.58f, 0.20f, 0.20f, 0.26f, 2.2f}, {-1.7f, 1.42f, 0.42f, 0.42f, 0.46f, 2.5f}, {-0.6f, 1.36f, 0.56f, 0.74f, 0.58f, 2.9f}, {0.6f, 1.34f, 0.58f, 0.78f, 0.62f, 3.0f}, {1.45f, 1.32f, 0.57f, 0.66f, 0.62f, 2.9f}, {2.05f, 1.30f, 0.54f, 0.40f, 0.58f, 2.6f}, {3.1f, 1.28f, 0.48f, 0.34f, 0.50f, 2.5f}, {3.62f, 1.30f, 0.34f, 0.27f, 0.36f, 2.2f}}, vec3(0),
             livery(paint, trim, {{1.36f, 2.02f, 26, 91}, {0.52f, 1.26f, 14, 58}, {-0.42f, 0.40f, 16, 56}, {-1.28f, -0.62f, 22, 62}}));
        for (float s : {-1.f, 1.f}) {
            wing(m, vec3(s * 0.42f, 2.12f, 1.25f), vec3(s * 5.5f, 2.24f, 1.02f), 1.62f, 1.12f, 0.125f, Y, paint, trim, flap, 0.02f);
            m.addTube(vec3(s * 0.55f, 0.88f, 0.62f), vec3(s * 2.75f, 2.10f, 0.72f), 0.045f, 0.045f, 8, paint, P); // the strut
            wing(m, vec3(s * 0.10f, 1.70f, -3.35f), vec3(s * 1.72f, 1.72f, -3.62f), 1.02f, 0.68f, 0.10f, Y, paint, trim, flap);
            for (float k : {-0.17f, 0.17f}) m.addOrientedBox(vec3(s * 0.38f + k * 0.f, 1.12f, 3.53f), vec3(0.09f, 0.08f, 0.04f), mat3(1.f), DARK, M);
            lamp(m, vec3(s * 5.52f, 2.24f, 0.7f), s > 0 ? red : green);
            if (gear) { m.addTube(vec3(s * 0.45f, 0.82f, -0.1f), vec3(s * 1.24f, 0.34f, -0.16f), 0.05f, 0.035f, 8, paint, P); wheel(m, vec3(s * 1.30f, 0.24f, -0.16f), 0.24f, 0.07f);
                loft(m, {{-0.55f, 0.28f, 0.02f, 0.04f, 0.02f, 2}, {-0.1f, 0.30f, 0.12f, 0.16f, 0.12f, 2.2f}, {0.22f, 0.30f, 0.11f, 0.14f, 0.12f, 2.2f}, {0.42f, 0.27f, 0.03f, 0.05f, 0.05f, 2}}, vec3(s * 1.30f, 0.02f, -0.12f), [&](float, float, vec3& c, MatParams& mp) { c = trim; mp = P; }, 14, 3); }
        }
        wing(m, vec3(0, 1.72f, -3.15f), vec3(0, 2.86f, -3.98f), 1.22f, 0.62f, 0.09f, vec3(1, 0, 0), trim, trim, paint);
        if (gear) { leg(m, vec3(0, 0.80f, 2.72f), vec3(0, 0.22f, 2.90f), 0.045f); wheel(m, vec3(0, 0.21f, 2.90f), 0.21f, 0.06f); }
        lamp(m, vec3(0, 2.92f, -4.2f), red); m.addTube(vec3(0, 2.2f, -0.3f), vec3(0, 2.52f, -0.5f), 0.008f, 0.004f, 5, DARK, M); break;
    }
    case Twin: { // low wing, round engines, twin fins, a cargo door: what comes in at night without lights
        loft(m, {{-5.6f, 1.98f, 0.06f, 0.08f, 0.10f, 2}, {-4.0f, 1.86f, 0.34f, 0.32f, 0.36f, 2.2f}, {-2.0f, 1.72f, 0.62f, 0.62f, 0.60f, 2.4f}, {0.2f, 1.66f, 0.72f, 0.80f, 0.66f, 2.5f}, {1.6f, 1.64f, 0.70f, 0.82f, 0.64f, 2.5f}, {2.5f, 1.56f, 0.62f, 0.62f, 0.58f, 2.4f}, {3.6f, 1.44f, 0.42f, 0.34f, 0.44f, 2.2f}, {4.5f, 1.36f, 0.20f, 0.17f, 0.22f, 2}, {4.85f, 1.34f, 0.04f, 0.04f, 0.05f, 2}}, vec3(0),
             livery(paint, trim, {{1.92f, 2.62f, 24, 91}, {1.18f, 1.80f, 14, 52}, {0.42f, 0.92f, 16, 46}, {-0.36f, 0.14f, 16, 46}, {-1.14f, -0.64f, 16, 46}, {-1.92f, -1.42f, 18, 48}}, 7.f, 2.f));
        for (float s : {-1.f, 1.f}) {
            wing(m, vec3(s * 0.5f, 1.18f, 1.5f), vec3(s * 2.15f, 1.26f, 1.40f), 2.45f, 2.2f, 0.15f, Y, paint, paint, flap, 0.02f);
            wing(m, vec3(s * 2.15f, 1.26f, 1.40f), vec3(s * 7.2f, 1.74f, 0.55f), 2.2f, 1.05f, 0.135f, Y, paint, trim, flap);
            engine(m, vec3(s * 2.15f, 1.72f, 2.60f), 3.5f, 0.52f, paint, trim);
            wing(m, vec3(s * 0.12f, 2.02f, -4.25f), vec3(s * 2.15f, 2.06f, -4.40f), 1.25f, 1.0f, 0.10f, Y, paint, paint, flap);
            wing(m, vec3(s * 2.18f, 1.52f, -4.40f), vec3(s * 2.18f, 3.12f, -4.72f), 1.30f, 0.72f, 0.09f, vec3(s, 0, 0), trim, trim, paint);
            lamp(m, vec3(s * 7.22f, 1.75f, 0.25f), s > 0 ? red : green);
            if (gear) { leg(m, vec3(s * 2.15f, 1.34f, 0.92f), vec3(s * 2.15f, 0.40f, 0.98f), 0.06f); wheel(m, vec3(s * 2.15f, 0.38f, 0.98f), 0.38f, 0.10f); for (float k : {-1.f, 1.f}) m.addOrientedBox(vec3(s * 2.15f + k * 0.24f, 0.98f, 0.9f), vec3(0.012f, 0.24f, 0.42f), mat3(1.f), paint, P); }
        }
        m.addOrientedBox(vec3(-0.71f, 1.62f, -1.95f), vec3(0.012f, 0.52f, 0.50f), glm::mat3_cast(glm::angleAxis(0.09f, Y)), flap, P); // the cargo door
        if (gear) { leg(m, vec3(0, 1.12f, 3.35f), vec3(0, 0.30f, 3.46f), 0.05f); wheel(m, vec3(0, 0.29f, 3.46f), 0.29f, 0.08f); } break;
    }
    case Sea: { // a bush plane on two long floats, with ladders, struts and wires
        const float up = 0.95f; // how far it stands above a wheeled one
        loft(m, {{-4.9f, 1.82f, 0.05f, 0.10f, 0.12f, 2}, {-3.4f, 1.64f, 0.26f, 0.26f, 0.32f, 2.2f}, {-1.8f, 1.48f, 0.50f, 0.52f, 0.54f, 2.6f}, {-0.4f, 1.40f, 0.66f, 0.82f, 0.64f, 3.0f}, {1.2f, 1.36f, 0.68f, 0.86f, 0.66f, 3.0f}, {2.0f, 1.32f, 0.64f, 0.66f, 0.64f, 2.8f}, {2.6f, 1.29f, 0.58f, 0.44f, 0.58f, 2.5f}, {3.6f, 1.27f, 0.52f, 0.42f, 0.52f, 2.3f}, {4.12f, 1.27f, 0.42f, 0.36f, 0.40f, 2.1f}}, vec3(0, up, 0),
             livery(paint, trim, {{1.92f, 2.56f, 26, 91}, {1.06f, 1.82f, 14, 56}, {0.16f, 0.90f, 16, 52}, {-0.76f, -0.02f, 18, 54}}, 14.f, -14.f));
        for (float s : {-1.f, 1.f}) {
            wing(m, vec3(s * 0.5f, 2.26f + up, 1.65f), vec3(s * 6.7f, 2.40f + up, 1.55f), 1.78f, 1.52f, 0.13f, Y, paint, trim, flap, 0.03f);
            m.addTube(vec3(s * 0.62f, 0.92f + up, 0.95f), vec3(s * 3.4f, 2.24f + up, 1.05f), 0.055f, 0.055f, 8, trim, P); m.addTube(vec3(s * 0.62f, 0.92f + up, 0.2f), vec3(s * 3.4f, 2.22f + up, 0.4f), 0.045f, 0.045f, 8, trim, P);
            wing(m, vec3(s * 0.12f, 1.80f + up, -3.55f), vec3(s * 2.0f, 1.82f + up, -3.75f), 1.15f, 0.85f, 0.10f, Y, paint, trim, flap);
            loft(m, {{-3.5f, 0.24f, 0.10f, 0.14f, 0.06f, 2.4f}, {-2.0f, 0.10f, 0.28f, 0.26f, 0.20f, 2.6f}, {-0.2f, 0.02f, 0.36f, 0.32f, 0.36f, 2.6f}, {1.6f, 0.04f, 0.36f, 0.32f, 0.38f, 2.4f}, {3.0f, 0.18f, 0.24f, 0.22f, 0.32f, 2.2f}, {3.75f, 0.36f, 0.05f, 0.05f, 0.08f, 2}}, vec3(s * 1.28f, 0.12f, 0.15f),
                 [&](float, float deg, vec3& c, MatParams& mp) { c = deg > 48.f ? rgb(0x4a4e50) : deg < -20.f ? glm::mix(paint, vec3(0.5f), 0.3f) : trim; mp = P; }, 18, 4);
            for (float z : {1.75f, -0.45f}) { m.addTube(vec3(s * 1.28f, 0.42f, z + 0.1f), vec3(s * 0.52f, 0.80f + up, z), 0.05f, 0.05f, 8, STEEL, P); m.addTube(vec3(s * 1.28f, 0.40f, z), vec3(-s * 1.28f, 0.40f, z), 0.035f, 0.035f, 8, STEEL, P); }
            m.addTube(vec3(s * 1.28f, 0.42f, -0.4f), vec3(s * 0.54f, 0.80f + up, 1.7f), 0.012f, 0.012f, 5, DARK, M);
            for (int k = 0; k < 4; k++) m.addTube(vec3(s * (0.74f + 0.10f * (3 - k)), 0.70f + 0.27f * k, 0.55f), vec3(s * (0.74f + 0.10f * (3 - k)), 0.70f + 0.27f * k, 0.95f), 0.014f, 0.014f, 5, STEEL, P); // steps up to the door
            m.addOrientedBox(vec3(s * 1.28f, 0.10f, -3.62f), vec3(0.012f, 0.24f, 0.16f), mat3(1.f), STEEL, P); // water rudder
            lamp(m, vec3(s * 6.74f, 2.40f + up, 1.0f), s > 0 ? red : green);
        }
        wing(m, vec3(0, 1.80f + up, -3.2f), vec3(0, 3.06f + up, -4.10f), 1.42f, 0.78f, 0.09f, vec3(1, 0, 0), trim, trim, paint);
        break;
    }
    default: { // engines on the tail, a high tailplane, swept wings, winglets
        loft(m, {{-6.9f, 2.28f, 0.05f, 0.06f, 0.08f, 2}, {-5.6f, 2.12f, 0.32f, 0.34f, 0.40f, 2}, {-3.6f, 1.90f, 0.68f, 0.70f, 0.72f, 2.1f}, {-1.4f, 1.82f, 0.82f, 0.84f, 0.82f, 2.1f}, {1.6f, 1.82f, 0.82f, 0.84f, 0.82f, 2.1f}, {3.2f, 1.76f, 0.78f, 0.80f, 0.76f, 2.1f}, {4.4f, 1.62f, 0.62f, 0.52f, 0.60f, 2.1f}, {5.6f, 1.48f, 0.38f, 0.30f, 0.38f, 2}, {6.5f, 1.38f, 0.10f, 0.09f, 0.10f, 2}}, vec3(0),
             livery(paint, trim, {{3.45f, 4.42f, 26, 91}, {2.02f, 2.44f, 14, 40}, {1.22f, 1.64f, 14, 40}, {0.42f, 0.84f, 14, 40}, {-0.38f, 0.04f, 14, 40}, {-1.18f, -0.76f, 14, 40}}, 5.f, -6.f), 32, 5);
        for (float s : {-1.f, 1.f}) {
            wing(m, vec3(s * 0.55f, 1.18f, 1.05f), vec3(s * 6.7f, 1.62f, -1.45f), 3.0f, 1.0f, 0.115f, Y, paint, trim, flap);
            wing(m, vec3(s * 6.7f, 1.62f, -1.45f), vec3(s * 6.98f, 2.42f, -2.05f), 0.98f, 0.42f, 0.08f, glm::normalize(vec3(s, 0.35f, 0)), trim, trim, trim);
            loft(m, {{-1.35f, 0, 0.22f, 0.22f, 0.22f, 2}, {-0.7f, 0, 0.36f, 0.36f, 0.36f, 2}, {0.2f, 0, 0.42f, 0.42f, 0.42f, 2}, {0.85f, 0, 0.42f, 0.42f, 0.42f, 2}, {1.02f, 0, 0.36f, 0.36f, 0.36f, 2}}, vec3(s * 1.28f, 2.36f, -3.6f), [&](float z, float, vec3& c, MatParams& mp) { c = z > 0.88f ? STEEL : z < -1.1f ? rgb(0x3a3a3c) : paint; mp = P; }, 22, 4);
            m.addTube(vec3(s * 1.28f, 2.36f, -2.565f), vec3(s * 1.28f, 2.36f, -2.55f), 0.33f, 0.33f, 18, DARK, M); m.addTube(vec3(s * 1.28f, 2.36f, -2.60f), vec3(s * 1.28f, 2.36f, -2.38f), 0.10f, 0.01f, 10, STEEL, P);
            for (int k = 0; k < 10; k++) { const float a = 2 * PI * k / 10; m.addOrientedBox(vec3(s * 1.28f, 2.36f, -2.54f) + vec3(std::cos(a), std::sin(a), 0) * 0.2f, vec3(0.12f, 0.03f, 0.006f), glm::mat3_cast(glm::angleAxis(a, vec3(0, 0, 1)) * glm::angleAxis(0.6f, vec3(1, 0, 0))), rgb(0x60666a), P); }
            m.addOrientedBox(vec3(s * 0.86f, 2.30f, -3.6f), vec3(0.22f, 0.06f, 0.55f), mat3(1.f), paint, P);
            wing(m, vec3(s * 0.04f, 4.10f, -5.95f), vec3(s * 2.35f, 4.14f, -6.55f), 1.30f, 0.70f, 0.09f, Y, paint, trim, flap);
            lamp(m, vec3(s * 6.98f, 2.0f, -1.7f), s > 0 ? red : green);
            if (gear) { leg(m, vec3(s * 1.55f, 1.18f, -0.75f), vec3(s * 1.55f, 0.32f, -0.80f), 0.06f); for (float k : {-0.13f, 0.13f}) wheel(m, vec3(s * 1.55f + k, 0.30f, -0.80f), 0.30f, 0.06f); }
        }
        wing(m, vec3(0, 2.35f, -4.05f), vec3(0, 4.16f, -5.75f), 2.35f, 1.35f, 0.10f, vec3(1, 0, 0), trim, trim, paint);
        if (gear) { leg(m, vec3(0, 1.02f, 4.35f), vec3(0, 0.24f, 4.42f), 0.05f); for (float k : {-0.09f, 0.09f}) wheel(m, vec3(k, 0.23f, 4.42f), 0.23f, 0.045f); }
        lamp(m, vec3(0, 4.26f, -6.0f), red); break;
    }
    }
}

void buildProp(int kind, MeshBuilder& m, bool turning) {
    const float R = spec(kind).propR; if (R <= 0) return; const int blades = kind == Prop ? 2 : 3; const vec3 blade = rgb(0x24262a), tip = rgb(0xe8c030);
    m.addTube(vec3(0, 0, -0.10f), vec3(0, 0, 0.10f), 0.15f, 0.13f, 14, rgb(0xd8dcde), P); m.addTube(vec3(0, 0, 0.10f), vec3(0, 0, 0.34f), 0.13f, 0.02f, 14, rgb(0xd8dcde), P); // the spinner
    const int copies = turning ? 5 : 1; // while it turns each blade is seen in several places at once
    for (int b = 0; b < blades; b++) for (int c = 0; c < copies; c++) {
        const quat q = glm::angleAxis(2 * PI * b / blades + c * 0.17f, vec3(0, 0, 1)); const float thin = turning ? 0.35f : 1.f;
        for (int i = 0; i < 6; i++) {
            const float a = 0.12f + (R - 0.12f) * i / 6.f, e = 0.12f + (R - 0.12f) * (i + 1) / 6.f, mid = (a + e) * 0.5f, w = (0.055f + 0.05f * std::sin(PI * std::min(1.f, mid / R * 1.05f))) * thin, twist = lerpf(0.95f, 0.30f, mid / R);
            m.addOrientedBox(q * vec3(0, mid, 0), vec3(w, (e - a) * 0.5f + 0.004f, 0.010f), glm::mat3_cast(q * glm::angleAxis(twist, vec3(0, 1, 0))), i == 5 ? tip : blade, P);
        }
    }
}
}
