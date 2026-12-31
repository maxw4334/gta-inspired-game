#include "render/mesh.h"

static int8_t packSnorm(float v) { return (int8_t)std::lround(clampf(v, -1.f, 1.f) * 127.f); }
static uint8_t packUnorm(float v) { return (uint8_t)std::lround(saturate(v) * 255.f); }

uint32_t MeshBuilder::vertex(vec3 p, vec3 n, vec3 c, vec2 uv, MatParams m, float ao) {
    Vertex v;
    v.pos[0] = p.x; v.pos[1] = p.y; v.pos[2] = p.z;
    n = glm::length(n) > 0 ? glm::normalize(n) : vec3(0, 1, 0);
    v.normal[0] = packSnorm(n.x); v.normal[1] = packSnorm(n.y); v.normal[2] = packSnorm(n.z); v.normal[3] = 0;
    v.color[0] = packUnorm(c.r); v.color[1] = packUnorm(c.g); v.color[2] = packUnorm(c.b); v.color[3] = packUnorm(ao);
    v.uv[0] = uv.x; v.uv[1] = uv.y;
    v.params[0] = m.mat; v.params[1] = m.emissive; v.params[2] = m.style; v.params[3] = m.seed;
    bmin = glm::min(bmin, p); bmax = glm::max(bmax, p);
    verts.push_back(v);
    return (uint32_t)verts.size() - 1;
}

void MeshBuilder::addQuad(vec3 a, vec3 b, vec3 c, vec3 d, vec3 col, MatParams m, vec2 uva, vec2 uvb, vec2 uvc, vec2 uvd, float aoBottom) {
    vec3 n = glm::cross(b - a, d - a);
    if (glm::length(n) < 1e-9f) n = glm::cross(c - b, a - b);
    uint32_t i0 = vertex(a, n, col, uva, m, aoBottom), i1 = vertex(b, n, col, uvb, m, aoBottom);
    uint32_t i2 = vertex(c, n, col, uvc, m), i3 = vertex(d, n, col, uvd, m);
    quad(i0, i1, i2, i3);
}

void MeshBuilder::addBox(vec3 c, vec3 h, vec3 col, MatParams m, float yaw, bool bottom, bool worldUV) {
    float cs = std::cos(yaw), sn = std::sin(yaw);
    auto P = [&](float x, float y, float z) { return c + vec3(x * cs + z * sn, y, -x * sn + z * cs); };
    vec3 p[8] = {P(-h.x, -h.y, -h.z), P(h.x, -h.y, -h.z), P(h.x, -h.y, h.z), P(-h.x, -h.y, h.z),
                 P(-h.x, h.y, -h.z), P(h.x, h.y, -h.z), P(h.x, h.y, h.z), P(-h.x, h.y, h.z)};
    float W = 2 * h.x, H = 2 * h.y, D = 2 * h.z;
    auto uv = [&](float u, float v) { return worldUV ? vec2(u, v) : vec2(u > 0 ? 1.f : 0.f, v > 0 ? 1.f : 0.f); };
    // sides (CCW from outside): +z, -z, +x, -x
    addQuad(p[3], p[2], p[6], p[7], col, m, uv(0, 0), uv(W, 0), uv(W, H), uv(0, H));
    addQuad(p[1], p[0], p[4], p[5], col, m, uv(0, 0), uv(W, 0), uv(W, H), uv(0, H));
    addQuad(p[2], p[1], p[5], p[6], col, m, uv(0, 0), uv(D, 0), uv(D, H), uv(0, H));
    addQuad(p[0], p[3], p[7], p[4], col, m, uv(0, 0), uv(D, 0), uv(D, H), uv(0, H));
    addQuad(p[7], p[6], p[5], p[4], col, m, uv(0, 0), uv(W, 0), uv(W, D), uv(0, D));
    if (bottom) addQuad(p[0], p[1], p[2], p[3], col, m);
}

void MeshBuilder::addBoxSides(vec3 c, vec3 h, vec3 sideCol, MatParams sideM, vec3 topCol, MatParams topM, float yaw, float aoBase, float vb) {
    float cs = std::cos(yaw), sn = std::sin(yaw);
    auto P = [&](float x, float y, float z) { return c + vec3(x * cs + z * sn, y, -x * sn + z * cs); };
    vec3 p[8] = {P(-h.x, -h.y, -h.z), P(h.x, -h.y, -h.z), P(h.x, -h.y, h.z), P(-h.x, -h.y, h.z),
                 P(-h.x, h.y, -h.z), P(h.x, h.y, -h.z), P(h.x, h.y, h.z), P(-h.x, h.y, h.z)};
    float W = 2 * h.x, H = 2 * h.y, D = 2 * h.z;
    // facade uv: u = metres along the wall (offset by position for variety), v = metres up from the box base
    float y0 = c.y - h.y; (void)y0;
    addQuad(p[3], p[2], p[6], p[7], sideCol, sideM, {0, vb}, {W, vb}, {W, vb + H}, {0, vb + H}, aoBase);
    addQuad(p[1], p[0], p[4], p[5], sideCol, sideM, {0, vb}, {W, vb}, {W, vb + H}, {0, vb + H}, aoBase);
    addQuad(p[2], p[1], p[5], p[6], sideCol, sideM, {0, vb}, {D, vb}, {D, vb + H}, {0, vb + H}, aoBase);
    addQuad(p[0], p[3], p[7], p[4], sideCol, sideM, {0, vb}, {D, vb}, {D, vb + H}, {0, vb + H}, aoBase);
    addQuad(p[7], p[6], p[5], p[4], topCol, topM, {0, 0}, {W, 0}, {W, D}, {0, D});
}

void MeshBuilder::addOrientedBox(vec3 c, vec3 h, const mat3& r, vec3 col, MatParams m) {
    auto P = [&](float x, float y, float z) { return c + r * vec3(x, y, z); };
    vec3 p[8] = {P(-h.x, -h.y, -h.z), P(h.x, -h.y, -h.z), P(h.x, -h.y, h.z), P(-h.x, -h.y, h.z),
                 P(-h.x, h.y, -h.z), P(h.x, h.y, -h.z), P(h.x, h.y, h.z), P(-h.x, h.y, h.z)};
    addQuad(p[3], p[2], p[6], p[7], col, m);
    addQuad(p[1], p[0], p[4], p[5], col, m);
    addQuad(p[2], p[1], p[5], p[6], col, m);
    addQuad(p[0], p[3], p[7], p[4], col, m);
    addQuad(p[7], p[6], p[5], p[4], col, m);
    addQuad(p[0], p[1], p[2], p[3], col, m);
}

void MeshBuilder::addCylinder(vec3 base, float r, float hgt, int segs, vec3 col, MatParams m, float topR, bool caps) {
    if (topR < 0) topR = r;
    addTube(base, base + vec3(0, hgt, 0), r, topR, segs, col, m);
    if (caps) {
        uint32_t c = vertex(base + vec3(0, hgt, 0), {0, 1, 0}, col, {0, 0}, m);
        uint32_t first = (uint32_t)verts.size();
        for (int i = 0; i < segs; i++) {
            float a = 2 * PI * i / segs;
            vertex(base + vec3(std::cos(a) * topR, hgt, std::sin(a) * topR), {0, 1, 0}, col, {0, 0}, m);
        }
        for (int i = 0; i < segs; i++) tri(c, first + (i + 1) % segs, first + i);
    }
}

void MeshBuilder::addTube(vec3 a, vec3 b, float ra, float rb, int segs, vec3 col, MatParams m) {
    vec3 axis = glm::normalize(b - a);
    vec3 t = std::fabs(axis.y) < 0.95f ? vec3(0, 1, 0) : vec3(1, 0, 0);
    vec3 u = glm::normalize(glm::cross(axis, t));
    vec3 v = glm::cross(axis, u);
    uint32_t first = (uint32_t)verts.size();
    float len = glm::length(b - a);
    for (int i = 0; i <= segs; i++) {
        float ang = 2 * PI * i / segs;
        vec3 dir = u * std::cos(ang) + v * std::sin(ang);
        vertex(a + dir * ra, dir, col, {(float)i / segs, 0}, m, 0.85f);
        vertex(b + dir * rb, dir, col, {(float)i / segs, len}, m);
    }
    for (int i = 0; i < segs; i++) {
        uint32_t i0 = first + i * 2, i1 = i0 + 1, i2 = i0 + 2, i3 = i0 + 3;
        tri(i0, i2, i1); tri(i1, i2, i3);
    }
}

void MeshBuilder::addSphere(vec3 c, float r, int segs, vec3 col, MatParams m) {
    int rings = segs / 2;
    uint32_t first = (uint32_t)verts.size();
    for (int y = 0; y <= rings; y++) {
        float v = PI * y / rings;
        for (int x = 0; x <= segs; x++) {
            float u = 2 * PI * x / segs;
            vec3 n(std::sin(v) * std::cos(u), std::cos(v), std::sin(v) * std::sin(u));
            vertex(c + n * r, n, col, {(float)x / segs, (float)y / rings}, m);
        }
    }
    for (int y = 0; y < rings; y++)
        for (int x = 0; x < segs; x++) {
            uint32_t a = first + y * (segs + 1) + x, b = a + segs + 1;
            tri(a, a + 1, b); tri(a + 1, b + 1, b);
        }
}

void MeshBuilder::addPrism(vec3 base, float hx, float hz, float y1, float thx, float thz, float tz, vec3 col, MatParams m, const mat3* rot) {
    mat3 R = rot ? *rot : mat3(1.f);
    auto P = [&](float x, float y, float z) { return base + R * vec3(x, y, z); };
    vec3 b0 = P(-hx, 0, -hz), b1 = P(hx, 0, -hz), b2 = P(hx, 0, hz), b3 = P(-hx, 0, hz);
    vec3 t0 = P(-thx, y1, -thz + tz), t1 = P(thx, y1, -thz + tz), t2 = P(thx, y1, thz + tz), t3 = P(-thx, y1, thz + tz);
    addQuad(b3, b2, t2, t3, col, m);
    addQuad(b1, b0, t0, t1, col, m);
    addQuad(b2, b1, t1, t2, col, m);
    addQuad(b0, b3, t3, t0, col, m);
    addQuad(t3, t2, t1, t0, col, m);
    addQuad(b0, b1, b2, b3, col * 0.72f, MatParams()); // the underside of the eaves, or one looks through them at the sky
}

void MeshBuilder::append(const MeshBuilder& o, const mat4& xf) {
    uint32_t base = (uint32_t)verts.size();
    mat3 nm = glm::transpose(glm::inverse(mat3(xf)));
    for (auto v : o.verts) {
        vec3 p = vec3(xf * vec4(v.pos[0], v.pos[1], v.pos[2], 1));
        vec3 n = glm::normalize(nm * vec3(v.normal[0], v.normal[1], v.normal[2]));
        v.pos[0] = p.x; v.pos[1] = p.y; v.pos[2] = p.z;
        v.normal[0] = packSnorm(n.x); v.normal[1] = packSnorm(n.y); v.normal[2] = packSnorm(n.z);
        bmin = glm::min(bmin, p); bmax = glm::max(bmax, p);
        verts.push_back(v);
    }
    for (auto i : o.idx) idx.push_back(base + i);
}
