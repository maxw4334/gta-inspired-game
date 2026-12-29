#pragma once
// CPU-side mesh building: merged static geometry and procedural primitives.
#include "core/common.h"

struct Vertex {
    float pos[3];
    int8_t normal[4];
    uint8_t color[4];   // rgb albedo (sRGB-ish authored, treated linear-ish), a = ambient occlusion
    float uv[2];
    uint8_t params[4];  // material, emissive mode, style, seed
};
static_assert(sizeof(Vertex) == 32, "vertex layout");

// Per-instance data, camera-relative 3x4 transform.
struct InstanceData {
    vec4 row0, row1, row2;
    vec4 color{1, 1, 1, 1};
    vec4 params{0, 0, 0, 0}; // x emissive add, y material override (+1), z headlight on
};

enum Material : uint8_t {
    MAT_DEFAULT = 0, MAT_FACADE = 1, MAT_ROAD = 2, MAT_TERRAIN = 3, MAT_GLASS = 4,
    MAT_EMISSIVE = 5, MAT_PAINT = 6, MAT_FOLIAGE = 7, MAT_SIDEWALK = 8, MAT_NEON = 9, MAT_ROOF = 10,
    MAT_SIGN = 11, // road signs: throw headlights back; emissive 1 = lit by lamps of its own
    MAT_WINDOW = 20, MAT_SKID = 21, MAT_PUFF = 22, MAT_GLOW = 23, // see-through: Renderer::drawTrans only
};

struct MatParams {
    uint8_t mat = MAT_DEFAULT, emissive = 0, style = 0, seed = 0;
    MatParams() = default;
    MatParams(uint8_t m, uint8_t e = 0, uint8_t s = 0, uint8_t sd = 0) : mat(m), emissive(e), style(s), seed(sd) {}
};

inline vec3 rgb(uint32_t hex) { return vec3(((hex >> 16) & 255) / 255.f, ((hex >> 8) & 255) / 255.f, (hex & 255) / 255.f); }

struct MeshBuilder {
    std::vector<Vertex> verts;
    std::vector<uint32_t> idx;
    vec3 bmin{1e30f}, bmax{-1e30f};

    uint32_t vertex(vec3 p, vec3 n, vec3 c, vec2 uv, MatParams m, float ao = 1.f);
    void tri(uint32_t a, uint32_t b, uint32_t c) { idx.push_back(a); idx.push_back(b); idx.push_back(c); }
    void quad(uint32_t a, uint32_t b, uint32_t c, uint32_t d) { tri(a, b, c); tri(a, c, d); }
    // Quad given 4 corners CCW seen from the front; uv per corner.
    void addQuad(vec3 a, vec3 b, vec3 c, vec3 d, vec3 col, MatParams m, vec2 uva = {0, 0}, vec2 uvb = {1, 0}, vec2 uvc = {1, 1}, vec2 uvd = {0, 1}, float aoBottom = 1.f);
    // Axis-aligned box (optionally rotated about Y by yaw). Facade uv in metres when worldUV.
    void addBox(vec3 center, vec3 half, vec3 col, MatParams m, float yaw = 0.f, bool bottom = false, bool worldUV = false);
    void addBoxSides(vec3 center, vec3 half, vec3 sideCol, MatParams sideM, vec3 topCol, MatParams topM, float yaw = 0.f, float aoBase = 0.7f, float vBase = 0.f);
    // Box with a general orientation.
    void addOrientedBox(vec3 center, vec3 half, const mat3& rot, vec3 col, MatParams m);
    void addCylinder(vec3 base, float radius, float height, int segs, vec3 col, MatParams m, float topRadius = -1.f, bool caps = true);
    // Cylinder along an arbitrary axis from a to b.
    void addTube(vec3 a, vec3 b, float ra, float rb, int segs, vec3 col, MatParams m);
    void addSphere(vec3 c, float r, int segs, vec3 col, MatParams m);
    // Trapezoid prism (car cabins, roofs): bottom rectangle (hx, hz) at y0, top (thx, thz offset tz) at y1.
    void addPrism(vec3 base, float hx, float hz, float y1, float thx, float thz, float tz, vec3 col, MatParams m, const mat3* rot = nullptr);
    void append(const MeshBuilder& o, const mat4& xf);
    bool empty() const { return idx.empty(); }
};
