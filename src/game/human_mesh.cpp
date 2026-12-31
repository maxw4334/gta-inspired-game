// Generated people. Every body part and garment is a smooth volume (blended ellipsoids, cones and lofts) turned into a
// triangle mesh at start-up, in four levels of detail, with skin weights taken from the shapes that made each point.
#include "game/human.h"
#include "game/weapons.h"
#include "game/vehicle.h" // makeInstance
#include <algorithm>
#include <atomic>
#include <cstring>
#include <functional>
#include <thread>

namespace {
constexpr int LODS = 4;
enum : uint8_t { CM_SKIN = 11, CM_CLOTH = 12, CM_HAIR = 13, CM_GEAR = 14 };
enum Slot : uint8_t { SL_SKIN, SL_SHIRT, SL_SHIRT2, SL_PANTS, SL_SHOES, SL_HAIR, SL_HAT, SL_EYES };

float smin(float a, float b, float k) {
    float h = std::max(k - std::fabs(a - b), 0.f) / k;
    return std::min(a, b) - h * h * k * 0.25f;
}
float smax(float a, float b, float k) { return -smin(-a, -b, k); }

struct Field {
    float d = 1e3f;
    bool collect = false;
    int n = 0;
    struct { int bone; float d; } tag[48];
    void add(float v, float k, int bone) {
        d = smin(d, v, k);
        if (collect && n < 48) tag[n++] = {bone, v};
    }
    void cut(float v, float k) { d = smax(d, -v, k); }
    void clip(float v, float k) { d = smax(d, v, k); }
};
constexpr int TORSO = -1; // weights follow the height: pelvis, spine, chest, neck

float ell(vec3 p, vec3 r) {
    float k0 = glm::length(p / r), k1 = glm::length(p / (r * r));
    return k1 > 1e-6f ? k0 * (k0 - 1.f) / k1 : -std::min(r.x, std::min(r.y, r.z));
}
float cone(vec3 p, vec3 a, vec3 b, float ra, float rb) { // round cone, close enough for these radii
    vec3 ab = b - a;
    float t = saturate(glm::dot(p - a, ab) / glm::dot(ab, ab));
    return glm::length(p - a - ab * t) - lerpf(ra, rb, t);
}
float rbox(vec3 p, vec3 h, float r) {
    vec3 q = glm::abs(p) - h + vec3(r);
    return glm::length(glm::max(q, vec3(0))) + std::min(std::max(q.x, std::max(q.y, q.z)), 0.f) - r;
}

struct Ring { float y, w, f, b; };
const Ring TORSO_M[] = {{0.80f, 0.116f, 0.070f, 0.083f}, {0.88f, 0.152f, 0.096f, 0.104f}, {0.95f, 0.161f, 0.105f, 0.107f}, {1.03f, 0.155f, 0.105f, 0.093f},
                        {1.11f, 0.152f, 0.105f, 0.086f}, {1.20f, 0.169f, 0.114f, 0.098f}, {1.30f, 0.191f, 0.123f, 0.114f}, {1.38f, 0.182f, 0.110f, 0.114f},
                        {1.43f, 0.138f, 0.086f, 0.098f}, {1.47f, 0.087f, 0.061f, 0.078f}, {1.56f, 0.054f, 0.043f, 0.058f}};
const Ring TORSO_F[] = {{0.80f, 0.125f, 0.070f, 0.085f}, {0.88f, 0.172f, 0.094f, 0.112f}, {0.95f, 0.180f, 0.100f, 0.114f}, {1.03f, 0.158f, 0.094f, 0.092f},
                        {1.11f, 0.127f, 0.084f, 0.072f}, {1.20f, 0.133f, 0.088f, 0.078f}, {1.30f, 0.150f, 0.095f, 0.090f}, {1.38f, 0.138f, 0.084f, 0.090f},
                        {1.43f, 0.104f, 0.066f, 0.078f}, {1.47f, 0.066f, 0.046f, 0.060f}, {1.56f, 0.042f, 0.034f, 0.045f}};

float cr4(float a, float b, float c, float d, float t) { // Catmull-Rom
    return b + 0.5f * t * (c - a + t * (2 * a - 5 * b + 4 * c - d + t * (3 * (b - c) + d - a)));
}
float loft(vec3 p, const Ring* k, int n, float off, float power = 2.35f) {
    int i = 0;
    while (i < n - 2 && p.y > k[i + 1].y) i++;
    float t = saturate((p.y - k[i].y) / (k[i + 1].y - k[i].y));
    const Ring &a = k[std::max(i - 1, 0)], &b = k[i], &c = k[i + 1], &d = k[std::min(i + 2, n - 1)];
    float w = cr4(a.w, b.w, c.w, d.w, t) + off, z = (p.z > 0 ? cr4(a.f, b.f, c.f, d.f, t) : cr4(a.b, b.b, c.b, d.b, t)) + off;
    float qx = std::fabs(p.x) / w, qz = std::fabs(p.z) / z;
    float r = std::pow(std::pow(qx, power) + std::pow(qz, power), 1.f / power);
    // distance along the ray from the axis, softened toward the true distance on the flat sides
    float e = (r - 1.f) * glm::length(vec2(p.x, p.z)) / std::max(r, 0.05f);
    return r > 0.05f ? e : -std::min(w, z);
}
float torso(vec3 p, bool f, float off) {
    float d = f ? loft(p, TORSO_F, 11, off) : loft(p, TORSO_M, 11, off);
    if (f) {
        float b = ell(p - vec3(0.066f, 1.318f, 0.080f), vec3(0.060f, 0.060f, 0.050f) + off);
        d = smin(d, b, 0.035f);
    } else d = smin(d, ell(p - vec3(0.068f, 1.335f, 0.066f), vec3(0.080f, 0.056f, 0.050f) + off), 0.05f);
    d = smin(d, ell(p - vec3(0.058f, 0.925f, -0.050f), vec3(0.080f, 0.075f, f ? 0.074f : 0.066f) + off), 0.045f); // seat
    return d;
}

struct Rad { float y, r; };
float limb(vec3 l, const Rad* k, int n, float off, vec2 c = vec2(0)) { // limb along -y with a radius profile (y = distance down)
    float s = -l.y;
    int i = 0;
    while (i < n - 2 && s > k[i + 1].y) i++;
    float t = smoothstepf(k[i].y, k[i + 1].y, s);
    float r = lerpf(k[i].r, k[i + 1].r, t) + off;
    return glm::length(vec2(l.x, l.z) - c) - r;
}

struct Face { float width, jaw, chinY, chinZ, cheek, noseLen, noseW, brow, lips; };
const Face FACES[2][3] = {
    {{0.061f, 0.021f, 1.563f, 0.076f, 0.022f, 0.117f, 0.0100f, 0.0110f, 0.0052f},
     {0.064f, 0.027f, 1.560f, 0.078f, 0.020f, 0.113f, 0.0122f, 0.0125f, 0.0058f},
     {0.057f, 0.018f, 1.558f, 0.073f, 0.024f, 0.121f, 0.0090f, 0.0100f, 0.0046f}},
    {{0.057f, 0.015f, 1.570f, 0.072f, 0.024f, 0.112f, 0.0082f, 0.0075f, 0.0064f},
     {0.060f, 0.018f, 1.568f, 0.071f, 0.026f, 0.109f, 0.0095f, 0.0078f, 0.0072f},
     {0.055f, 0.014f, 1.566f, 0.074f, 0.022f, 0.115f, 0.0078f, 0.0072f, 0.0058f}}};
const vec3 SKULL_C(0, 1.703f, -0.008f), SKULL_R(0.0745f, 0.092f, 0.095f);

void head(vec3 p, bool fem, int variant, Field& f) {
    const Face& a = FACES[fem][variant];
    const int H = B_HEAD;
    f.add(ell(p - SKULL_C, SKULL_R), 0.01f, H);
    f.add(ell(p - vec3(0, 1.638f, 0.022f), vec3(a.width, 0.084f, 0.073f)), 0.035f, H);
    f.add(cone(p, vec3(0.046f, 1.628f, -0.002f), vec3(0.014f, a.chinY + 0.004f, a.chinZ - 0.012f), a.jaw, 0.019f), 0.028f, H);
    f.add(glm::length(p - vec3(0, a.chinY + 0.002f, a.chinZ)) - 0.0165f, 0.02f, H);
    f.add(ell(p - vec3(0.041f, 1.641f, 0.062f), vec3(0.023f, 0.016f, a.cheek)), 0.028f, H);
    f.add(ell(p - vec3(0.033f, 1.612f, 0.047f), vec3(0.027f, 0.030f, 0.030f)), 0.020f, H);
    f.add(ell(p - vec3(0, 1.604f, 0.077f), vec3(0.028f, 0.021f, 0.020f)), 0.025f, H);
    f.add(cone(p, vec3(0.006f, 1.692f, 0.089f), vec3(0.047f, 1.692f, 0.066f), a.brow, 0.009f), 0.018f, H);
    f.cut(ell(p - vec3(0.032f, 1.668f, 0.107f), vec3(0.022f, 0.0125f, 0.017f)), 0.014f);
    f.add(glm::length(p - vec3(0.0315f, 1.667f, 0.0775f)) - 0.0148f, 0.005f, H); // eyeball under its lids
    f.add(cone(p, vec3(0, 1.684f, 0.089f), vec3(0, 1.639f, a.noseLen), 0.0080f, 0.0105f), 0.011f, H);
    f.add(ell(p - vec3(a.noseW, 1.6335f, a.noseLen - 0.011f), vec3(0.0078f, 0.0070f, 0.0105f)), 0.006f, H);
    f.cut(ell(p - vec3(0.0062f, 1.6262f, a.noseLen - 0.006f), vec3(0.0036f, 0.0032f, 0.0050f)), 0.003f);
    f.add(cone(p, vec3(0, 1.6075f, 0.0965f), vec3(0.022f, 1.6025f, 0.0865f), a.lips, 0.0028f), 0.005f, H);
    f.add(cone(p, vec3(0, 1.5970f, 0.0945f), vec3(0.020f, 1.6005f, 0.0855f), a.lips + 0.0010f, 0.0030f), 0.005f, H);
    f.cut(cone(p, vec3(0, 1.6025f, 0.1035f), vec3(0.025f, 1.6015f, 0.0905f), 0.0022f, 0.0012f), 0.003f);
    vec3 e = glm::angleAxis(-0.35f, vec3(0, 1, 0)) * (p - vec3(0.0775f, 1.653f, -0.008f));
    f.add(ell(e, vec3(0.0095f, 0.031f, 0.0185f)), 0.008f, H);
    f.cut(ell(e - vec3(0.009f, 0.002f, 0.003f), vec3(0.0060f, 0.019f, 0.0100f)), 0.006f);
    f.add(cone(p, vec3(0, 1.47f, -0.024f), vec3(0, 1.615f, -0.012f), fem ? 0.047f : 0.061f, fem ? 0.043f : 0.056f), 0.028f, B_NECK);
    if (!fem) f.add(ell(p - vec3(0, 1.535f, 0.036f), vec3(0.010f, 0.014f, 0.010f)), 0.02f, B_NECK);
    f.add(cone(p, vec3(0.01f, 1.492f, -0.034f), vec3(fem ? 0.066f : 0.082f, 1.452f, -0.026f), 0.036f, 0.022f), 0.045f, TORSO);
    f.add(ell(p - vec3(0, 1.41f, 0.018f), vec3(fem ? 0.085f : 0.100f, 0.060f, fem ? 0.046f : 0.055f)), 0.04f, TORSO); // upper chest in an open collar
    f.clip(1.375f - p.y, 0.004f);
}

// Hair keeps behind this line: z of the hairline at a height.
float hairFront(float y, bool low) {
    static const vec2 K[] = {{1.50f, -0.055f}, {1.60f, -0.030f}, {1.640f, -0.016f}, {1.655f, 0.010f}, {1.690f, 0.026f}, {1.715f, 0.050f}, {1.738f, 0.078f}, {1.752f, 0.30f}};
    float yy = low ? y + 0.020f * smoothstepf(1.66f, 1.72f, y) : y;
    for (int i = 0; i < 7; i++) if (yy < K[i + 1].x) return lerpf(K[i].y, K[i + 1].y, saturate((yy - K[i].x) / (K[i + 1].x - K[i].x)));
    return 0.3f;
}
// Locks: ridges that run back from the forehead and down the sides.
float locks(vec3 p, float n) {
    vec3 q = p - SKULL_C;
    float a = std::atan2(q.x, q.y + 0.05f) * n + 2.2f * std::sin(q.z * 38.f + q.y * 21.f);
    return std::fabs(std::sin(a)) - 0.6f + 0.35f * std::sin(a * 2.3f + q.z * 60.f);
}
float lumps(vec3 p, float f) { return std::sin(p.x * f + 1.3f) * std::sin(p.y * f * 1.1f + 0.4f) * std::sin(p.z * f * 0.93f + 2.1f); }

void hair(vec3 p, int style, Field& f) {
    auto shell = [&](float off) { return smin(ell(p - SKULL_C, SKULL_R + off), ell(p - vec3(0, 1.655f, -0.018f), vec3(0.066f, 0.075f, 0.070f) + off), 0.03f); };
    auto line = [&](bool low) { f.clip((p.z - hairFront(p.y, low) + 0.0035f * std::sin(p.x * 310.f + p.y * 170.f)) * 0.75f, 0.010f); f.clip(1.598f - p.y, 0.012f); };
    const int H = B_HEAD;
    switch (style) {
    case HAIR_BUZZ: f.add(shell(0.0035f), 0.01f, H); line(false); break;
    case HAIR_SHORT: f.add(shell(0.009f) - 0.0022f * locks(p, 7.f), 0.01f, H); f.add(ell(p - vec3(0, 1.772f, 0.016f), vec3(0.066f, 0.036f, 0.082f)) - 0.0040f * locks(p, 6.f), 0.02f, H); line(false); break;
    case HAIR_QUIFF:
        f.add(shell(0.007f), 0.01f, H);
        f.add(ell(p - vec3(0.004f, 1.786f, 0.030f), vec3(0.060f, 0.040f, 0.070f)) - 0.0055f * locks(p, 6.f), 0.022f, H);
        line(false); break;
    case HAIR_CURLY: f.add(shell(0.019f) - 0.007f * lumps(p, 150.f), 0.01f, H); f.add(ell(p - vec3(0, 1.775f, 0.02f), vec3(0.078f, 0.044f, 0.085f)) - 0.006f * lumps(p, 140.f), 0.02f, H); line(false); break;
    case HAIR_AFRO: f.add(ell(p - vec3(0, 1.742f, -0.020f), vec3(0.128f, 0.122f, 0.125f)) - 0.004f * lumps(p, 170.f), 0.01f, H); f.clip((p.z - hairFront(p.y, false) - 0.02f) * 0.75f, 0.012f); break;
    case HAIR_UNDER: // clipped at the sides, long on top
        f.add(shell(0.0030f), 0.01f, H);
        f.add(ell(p - vec3(0.003f, 1.779f, 0.012f), vec3(0.053f, 0.043f, 0.086f)) - 0.0050f * locks(p, 5.f), 0.010f, H);
        line(false); break;
    case HAIR_RECEDE: f.add(shell(0.0065f) - 0.0015f * locks(p, 7.f), 0.01f, H); line(false); f.clip(p.y - 1.728f + p.z * 0.35f, 0.012f); break;
    case HAIR_CURLS: // a big loose head of curls to the shoulders
        f.add(shell(0.020f) - 0.006f * lumps(p, 130.f), 0.01f, H);
        f.add(ell(p - vec3(0, 1.655f, -0.046f), vec3(0.128f, 0.165f, 0.092f)) - 0.009f * lumps(p, 105.f), 0.03f, H);
        if (f.collect && p.y < 1.58f) { float w = smoothstepf(1.48f, 1.58f, p.y); f.n = 0; if (w > 0.01f) f.tag[f.n++] = {H, -std::log(w) * 0.02f}; if (w < 0.99f) f.tag[f.n++] = {B_NECK, -std::log(1 - w) * 0.02f}; }
        f.clip((p.z - (p.y < 1.655f ? 0.020f : hairFront(p.y, false) + 0.004f)) * 0.75f, 0.010f); break;
    case HAIR_LONG: case HAIR_BOB: case HAIR_LOCS: {
        bool lng = style != HAIR_BOB, locs = style == HAIR_LOCS;
        f.add(shell(0.013f) - 0.0022f * locks(p, 7.f), 0.01f, H);
        float bottom = locs ? 1.440f : lng ? 1.375f : 1.545f;
        // curtain round the back and sides
        vec3 q = p - vec3(0, 1.62f, lng ? -0.040f : -0.028f);
        float flare = lng ? 0.012f * smoothstepf(1.55f, 1.40f, p.y) : 0.014f * smoothstepf(1.66f, 1.57f, p.y);
        float rr = glm::length(vec2(q.x / (0.090f + flare - 0.016f * smoothstepf(1.62f, 1.73f, p.y)), (q.z + 0.012f) / (0.088f + flare * 0.4f)));
        float wavy = 0.0035f * std::sin(std::atan2(q.x, -q.z) * 11.f + 1.2f * std::sin(p.y * 26.f));
        if (locs) wavy = 0.0095f * std::fabs(std::sin(std::atan2(q.x, -q.z) * 9.f + 0.35f * std::sin(p.y * 40.f))) - 0.006f; // ropes, side by side
        float curtain = std::fabs(rr - 0.90f) * 0.080f - 0.013f - wavy - 0.006f * smoothstepf(1.70f, 1.60f, p.y);
        curtain = std::max(curtain, std::max((p.y - 1.715f) * 0.45f, bottom + 0.012f * std::sin(p.x * 70.f + p.z * 40.f) + p.x * p.x * 3.f - p.y));
        curtain = std::max(curtain, (p.z - lerpf(-0.012f, 0.030f, smoothstepf(1.55f, 1.68f, p.y))) * 0.8f);
        f.add(curtain, 0.040f, H);
        if (f.collect && p.y < 1.60f) { // follows the head at the top, the back further down
            float wh = smoothstepf(1.42f, 1.60f, p.y), wc = (1 - wh) * smoothstepf(1.52f, 1.40f, p.y);
            f.n = 0;
            for (auto [b, w] : {std::pair<int, float>{H, wh}, {B_CHEST, wc}, {B_NECK, 1 - wh - wc}})
                if (w > 0.01f) f.tag[f.n++] = {b, -std::log(w) * 0.02f};
        }
        f.clip((p.z - (p.y < 1.655f ? 0.030f : hairFront(p.y, false) + 0.004f)) * 0.75f, 0.008f);
        break;
    }
    case HAIR_PONY: case HAIR_BUN:
        f.add(shell(0.008f), 0.01f, H); line(true);
        if (style == HAIR_PONY) {
            f.add(cone(p, vec3(0, 1.742f, -0.108f), vec3(0, 1.735f, -0.128f), 0.016f, 0.020f), 0.012f, H);
            f.add(cone(p, vec3(0, 1.735f, -0.132f), vec3(0, 1.61f, -0.150f), 0.024f, 0.026f), 0.02f, H);
            f.add(cone(p, vec3(0, 1.61f, -0.150f), vec3(0, 1.49f, -0.128f), 0.026f, 0.008f), 0.02f, B_NECK);
        } else f.add(glm::length(p - vec3(0, 1.770f, -0.098f)) - 0.034f - 0.002f * std::sin(p.y * 260.f + p.x * 120.f), 0.010f, H);
        break;
    default: break;
    }
}

void hat(vec3 p, int kind, Field& f) {
    const int H = B_HEAD;
    switch (kind) {
    case HAT_CAP:
        f.add(ell(p - SKULL_C - vec3(0, 0.004f, 0), SKULL_R + 0.018f), 0.01f, H);
        f.clip(1.716f - p.y + p.z * 0.08f, 0.004f);
        f.add(std::max(ell(p - vec3(0, 1.728f, 0.105f), vec3(0.074f, 0.022f, 0.085f)), std::fabs(p.y - 1.726f + p.x * p.x * 3.2f + (p.z - 0.09f) * 0.12f) - 0.0045f), 0.004f, H);
        f.add(glm::length(p - vec3(0, 1.817f, -0.008f)) - 0.006f, 0.004f, H);
        break;
    case HAT_POLICE: {
        vec3 q = p - vec3(0, 0, -0.004f);
        float band = std::max((glm::length(vec2(q.x / 0.090f, q.z / 0.108f)) - 1.f) * 0.095f, std::fabs(p.y - 1.738f) - 0.022f);
        f.add(band, 0.004f, H);
        vec3 t = glm::angleAxis(0.12f, vec3(1, 0, 0)) * (p - vec3(0, 1.783f, 0.002f));
        f.add(ell(t, vec3(0.128f, 0.032f, 0.140f)), 0.018f, H);
        f.add(std::max(ell(p - vec3(0, 1.722f, 0.092f), vec3(0.078f, 0.030f, 0.066f)), std::fabs(p.y - 1.720f + p.x * p.x * 3.5f + (p.z - 0.09f) * 0.45f) - 0.0045f), 0.003f, H);
        f.add(ell(p - vec3(0, 1.768f, 0.128f), vec3(0.014f, 0.017f, 0.008f)), 0.003f, H);
        break;
    }
    case HAT_HELMET: {
        f.add(ell(p - vec3(0, 1.712f, -0.010f), vec3(0.108f, 0.120f, 0.130f)), 0.01f, H);
        f.clip(lerpf(1.628f, 1.722f, smoothstepf(0.015f, 0.055f, p.z)) - p.y, 0.008f);
        f.add(rbox(p - vec3(0, 1.768f, 0.118f), vec3(0.022f, 0.018f, 0.014f), 0.005f), 0.004f, H);
        f.add(rbox(p - vec3(0.104f, 1.705f, -0.005f), vec3(0.010f, 0.012f, 0.045f), 0.005f), 0.004f, H);
        float strap = std::max(std::fabs(ell(p - vec3(0, 1.640f, 0.018f), vec3(0.070f, 0.088f, 0.070f))) - 0.0035f, std::fabs(p.z - 0.020f - (1.64f - p.y) * 0.25f) - 0.009f);
        f.add(std::max(strap, p.y - 1.68f), 0.003f, H);
        break;
    }
    case HAT_BEANIE:
        f.add(ell(p - SKULL_C - vec3(0, 0.010f, -0.004f), SKULL_R + vec3(0.017f, 0.022f, 0.018f)), 0.01f, H);
        f.clip(1.708f - p.y + p.z * 0.22f, 0.006f);
        f.add(std::max(std::fabs(ell(p - SKULL_C, SKULL_R + 0.016f)) - 0.006f, std::fabs(p.y - 1.720f - p.z * 0.22f) - 0.015f), 0.006f, H);
        break;
    case HAT_BUCKET: {
        f.add(ell(p - SKULL_C - vec3(0, 0.006f, 0), SKULL_R + vec3(0.019f, 0.014f, 0.019f)), 0.01f, H);
        f.clip(1.712f - p.y, 0.004f);
        float r = glm::length(vec2(p.x / 0.94f, p.z + 0.004f));
        f.add(std::max(std::max(std::fabs(p.y - 1.722f + (r - 0.095f) * 0.62f) - 0.0045f, r - 0.148f), 0.084f - r), 0.008f, H);
        break;
    }
    case HAT_STRAW: {
        f.add(ell(p - SKULL_C - vec3(0, 0.012f, 0), SKULL_R + vec3(0.020f, 0.022f, 0.020f)), 0.01f, H);
        f.clip(1.722f - p.y, 0.004f);
        f.cut(ell(p - vec3(0, 1.838f, 0.004f), vec3(0.020f, 0.020f, 0.066f)), 0.020f);
        float r = glm::length(vec2(p.x / 0.92f, p.z + 0.004f));
        f.add(std::max(std::max(std::fabs(p.y - 1.727f + 0.020f * std::sin(clampf((r - 0.09f) / 0.09f, 0.f, 1.f) * 2.6f) - p.x * p.x * 0.8f) - 0.0040f, r - 0.180f), 0.084f - r), 0.006f, H);
        break;
    }
    case HAT_PHONES:
        f.add(ell(p - vec3(0.093f, 1.652f, -0.006f), vec3(0.021f, 0.037f, 0.031f)), 0.01f, H);
        f.add(std::max(std::max(std::fabs(glm::length(vec2(p.x / 0.101f, (p.y - 1.690f) / 0.130f)) - 1.f) * 0.11f - 0.0050f, std::fabs(p.z + 0.006f) - 0.012f), 1.662f - p.y), 0.004f, H);
        break;
    default: break;
    }
}

void frames(vec3 p, Field& f) { // clear glasses
    vec3 q = glm::angleAxis(-0.22f, vec3(0, 1, 0)) * (p - vec3(0.0325f, 1.666f, 0.0985f));
    f.add(std::max(rbox(q, vec3(0.0265f, 0.0195f, 0.0026f), 0.0024f), -rbox(q, vec3(0.0215f, 0.0145f, 0.02f), 0.009f)), 0.001f, B_HEAD);
    f.add(cone(p, vec3(0, 1.674f, 0.1055f), vec3(0.010f, 1.674f, 0.103f), 0.0026f, 0.0026f), 0.002f, B_HEAD);
    f.add(cone(p, vec3(0.057f, 1.676f, 0.090f), vec3(0.083f, 1.670f, -0.010f), 0.0030f, 0.0026f), 0.002f, B_HEAD);
}
void chain(vec3 p, bool fem, Field& f) {
    float d = std::min(torso(p, fem, 0.012f), cone(p, vec3(0, 1.47f, -0.024f), vec3(0, 1.615f, -0.012f), fem ? 0.052f : 0.062f, fem ? 0.048f : 0.057f));
    f.add(std::max(std::fabs(d - 0.002f) - 0.0042f, std::fabs(p.y + 1.25f * p.z - 1.482f) * 0.62f - 0.0042f), 0.002f, TORSO);
}
void backpack(vec3 p, bool fem, Field& f) {
    f.add(rbox(p - vec3(0, 1.245f, -0.205f), vec3(0.132f, 0.195f, 0.066f), 0.050f), 0.01f, TORSO);
    f.add(rbox(p - vec3(0, 1.165f, -0.272f), vec3(0.098f, 0.090f, 0.028f), 0.026f), 0.012f, TORSO);
    float s = std::min(torso(p, fem, 0.030f), cone(p, vec3(0.01f, 1.492f, -0.034f), vec3(fem ? 0.100f : 0.136f, 1.444f, -0.022f), 0.060f, 0.052f));
    f.add(std::max(std::max(std::fabs(s) - 0.006f, std::fabs(p.x - (fem ? 0.088f : 0.105f)) - 0.019f), std::max(1.13f - p.y, -0.15f - p.z)), 0.004f, TORSO);
}

void shades(vec3 p, Field& f) {
    vec3 q = glm::angleAxis(-0.22f, vec3(0, 1, 0)) * (p - vec3(0.0325f, 1.667f, 0.0985f));
    f.add(rbox(q, vec3(0.0265f, 0.0180f, 0.0028f), 0.0026f) , 0.002f, B_HEAD);
    f.add(cone(p, vec3(0, 1.674f, 0.1055f), vec3(0.012f, 1.674f, 0.103f), 0.0026f, 0.0026f), 0.003f, B_HEAD);
    f.add(cone(p, vec3(0.057f, 1.676f, 0.090f), vec3(0.083f, 1.670f, -0.010f), 0.0030f, 0.0026f), 0.003f, B_HEAD);
}
void bandana(vec3 p, Field& f) { // folded over the nose, hanging to a point under the chin, knotted behind
    const float d = std::min(ell(p - vec3(0, 1.625f, 0.018f), vec3(0.074f, 0.090f, 0.088f)), cone(p, vec3(0, 1.655f, 0.075f), vec3(0, 1.560f, 0.080f), 0.034f, 0.024f));
    f.add(std::max(std::max(std::fabs(d - 0.004f) - 0.0040f, p.y - 1.652f + 0.12f * std::max(0.f, -p.z)), 1.520f + 1.1f * std::fabs(p.x) - 0.55f * std::max(0.f, 0.03f - p.z) - p.y), 0.003f, B_HEAD);
    f.add(ell(p - vec3(0, 1.625f, -0.088f), vec3(0.024f, 0.017f, 0.015f)), 0.006f, B_HEAD);
}
void goggles(vec3 p, Field& f) {
    f.add(rbox(p - vec3(0, 1.670f, 0.090f), vec3(0.066f, 0.026f, 0.022f), 0.014f), 0.004f, B_HEAD);
    f.add(std::max(std::fabs(ell(p - vec3(0, 1.69f, -0.01f), vec3(0.108f, 0.14f, 0.128f))) - 0.004f, std::fabs(p.y - 1.690f) - 0.011f), 0.004f, B_HEAD);
}

// ---- arms (p already mirrored to the left side; l = arm space, -y toward the hand)
vec3 armSpace(vec3 p, const Skeleton& sk) { return glm::conjugate(sk.bind[B_UARM_L].q) * (p - sk.bind[B_UARM_L].p); }
void armTags(Field& f, float d, float k, const Skeleton& sk, vec3 l) {
    // split one long limb into its bones by distance along it
    float s = -l.y;
    f.add(d, k, B_UARM_L);
    if (!f.collect) return;
    f.n--;
    float wF = smoothstepf(sk.upperArm - 0.035f, sk.upperArm + 0.035f, s), wT = smoothstepf(sk.upperArm + 0.06f, sk.upperArm + sk.foreArm - 0.03f, s);
    auto put = [&](int b, float w) { if (w > 0.01f && f.n < 48) f.tag[f.n++] = {b, d - std::log(w) * 0.02f}; };
    put(B_UARM_L, 1 - wF); put(B_FARM_L, wF * (1 - wT)); put(B_TWIST_L, wF * wT);
}
const Rad ARM_M[] = {{0.0f, 0.054f}, {0.10f, 0.054f}, {0.19f, 0.050f}, {0.275f, 0.042f}, {0.34f, 0.046f}, {0.45f, 0.033f}, {0.53f, 0.026f}, {0.56f, 0.026f}};
const Rad ARM_F[] = {{0.0f, 0.040f}, {0.10f, 0.038f}, {0.19f, 0.036f}, {0.26f, 0.033f}, {0.32f, 0.035f}, {0.42f, 0.027f}, {0.50f, 0.021f}, {0.53f, 0.021f}};
// part: 0 whole arm, 1 hand and wrist, 2 from just inside a short sleeve down
void bareArm(vec3 p, bool fem, int part, Field& f) {
    bool handOnly = part == 1;
    const Skeleton& sk = skeleton(fem);
    vec3 l = armSpace(p, sk);
    float W = sk.upperArm + sk.foreArm, g = fem ? 0.90f : 1.f;
    float arm = limb(l, fem ? ARM_F : ARM_M, 8, 0.f, vec2(0, 0.004f));
    arm = std::max(arm, std::max(l.y - 0.02f, -W - 0.012f - l.y));
    armTags(f, arm, 0.01f, sk, l);
    if (part == 2) f.clip(l.y + (fem ? 0.095f : 0.130f), 0.004f);
    if (part == 0) {
        f.add(glm::length(l - vec3(-0.004f, -0.020f, 0)) - (fem ? 0.043f : 0.055f), 0.03f, B_UARM_L);
        // shoulder blades and chest, seen round the edges of a vest top
        f.add(std::max(torso(p, fem, -0.005f), 1.20f - p.y), 0.035f, TORSO);
        f.add(cone(p, vec3(0.01f, 1.492f, -0.034f), vec3(fem ? 0.100f : 0.136f, 1.444f, -0.022f), 0.027f, 0.021f), 0.04f, TORSO);
    }
    if (handOnly) f.clip(l.y + W - 0.09f, 0.004f);
    vec3 h = (l - vec3(0, -W, 0)) / g;
    auto add = [&](float d, float k, int b) { f.add(d * g, k, b); };
    add(rbox(h - vec3(0, -0.052f, 0), vec3(0.0135f, 0.046f, 0.0400f), 0.0130f), 0.022f, B_HAND_L);
    add(cone(h, vec3(-0.006f, -0.030f, 0.022f), vec3(-0.009f, -0.052f, 0.030f), 0.0165f, 0.012f), 0.015f, B_HAND_L);
    static const float Z[] = {0.0300f, 0.0102f, -0.0098f, -0.0285f}, LEN[] = {0.072f, 0.081f, 0.075f, 0.058f};
    for (int i = 0; i < 4; i++) {
        vec3 a(0.001f, -0.090f, Z[i]), b(-0.004f, -0.092f - LEN[i] * 0.45f, Z[i] * 1.06f), c(-0.013f, -0.092f - LEN[i], Z[i] * 1.03f);
        float r = i == 3 ? 0.0078f : 0.0090f;
        // hard minimum between neighbours keeps the fingers apart
        add(cone(h, a, b, r + 0.0008f, r), 0.004f, B_FING1_L);
        add(cone(h, b, c, r, r - 0.0014f), 0.004f, B_FING2_L);
    }
    add(cone(h, vec3(-0.006f, -0.038f, 0.034f), vec3(-0.012f, -0.068f, 0.058f), 0.0120f, 0.0105f), 0.010f, B_THUMB_L);
    add(cone(h, vec3(-0.012f, -0.068f, 0.058f), vec3(-0.016f, -0.094f, 0.066f), 0.0105f, 0.0085f), 0.004f, B_THUMB_L);
}

enum TopGeo { TG_TEE, TG_LONG, TG_HOODIE, TG_TANK, TG_JACKET, TG_COUNT };
void topShape(vec3 p, bool fem, int geo, Field& f) {
    const Skeleton& sk = skeleton(fem);
    static const float OFF[] = {0.010f, 0.010f, 0.019f, 0.006f, 0.017f};
    float off = OFF[geo] - (fem ? 0.002f : 0.f);
    // cloth hangs from the chest instead of following the waist in
    float hang = smoothstepf(1.24f, 1.02f, p.y) * (fem ? 0.020f : 0.021f);
    if (geo == TG_JACKET) hang *= 0.35f; // cut to the waist, not a bell
    float crease = 0.0030f * std::sin(p.y * 62.f + 9.f * p.x + 3.f * std::sin(p.x * 31.f + p.z * 17.f)) * smoothstepf(1.24f, 1.05f, p.y);
    float d = torso(p, fem, off + hang) + crease * (geo == TG_TANK ? 0.4f : 1.f);
    f.add(d, 0.01f, TORSO);
    vec3 l = armSpace(p, sk);
    if (geo == TG_TANK) f.add(cone(p, vec3(0.01f, 1.492f, -0.034f), vec3(fem ? 0.100f : 0.136f, 1.444f, -0.022f), 0.034f + off, 0.027f + off), 0.04f, TORSO);
    if (geo != TG_TANK) {
        f.add(cone(p, vec3(0.01f, 1.492f, -0.034f), vec3(fem ? 0.100f : 0.136f, 1.444f, -0.022f), 0.037f + off, 0.029f + off), 0.04f, TORSO);
        bool lng = geo != TG_TEE;
        float W = sk.upperArm + sk.foreArm, end = lng ? W - 0.012f : (fem ? 0.135f : 0.185f);
        float s = -l.y;
        float loose = off + (lng ? 0.002f + 0.004f * smoothstepf(0.25f, W, s) + (geo == TG_LONG ? 0.004f : 0.f) : 0.002f + 0.045f * smoothstepf(0.f, 0.20f, s) * (fem ? 0.35f : 0.5f));
        float wr = 0.0028f * std::sin(s * 95.f + 5.f * l.x * 20.f) * std::exp(-std::pow((s - sk.upperArm) / 0.06f, 2.f)) * (lng ? 1.f : 0.f);
        float arm = limb(l, fem ? ARM_F : ARM_M, 8, loose, vec2(0, 0.003f)) + wr;
        if (lng) arm = smin(arm, std::max(glm::length(vec2(l.x, l.z)) - (fem ? 0.030f : 0.036f) - off * 0.4f, std::fabs(s - W + 0.03f) - 0.018f), 0.006f); // cuff
        arm = smax(std::max(arm, l.y - 0.02f), s - end, 0.014f);
        armTags(f, arm, 0.035f, sk, l);
        f.add(glm::length(l - vec3(-0.004f, -0.022f, 0)) - (fem ? 0.041f : 0.052f) - off * 0.8f, 0.03f, B_UARM_L);
    }
    float hem = geo == TG_JACKET ? 0.855f : (geo == TG_HOODIE ? 0.900f : (geo == TG_TANK ? 0.930f : 0.905f));
    if (geo == TG_HOODIE) f.add(std::max(torso(p, fem, 0.018f), std::fabs(p.y - 0.925f) - 0.024f), 0.006f, TORSO);
    f.clip(hem - p.y, 0.014f);
    if (geo == TG_TANK) {
        f.cut(ell(p - vec3(0, 1.500f, 0.075f), vec3(0.060f, fem ? 0.115f : 0.100f, 0.11f)), 0.008f);
        f.cut(ell(p - vec3(0, 1.505f, -0.09f), vec3(0.060f, 0.075f, 0.09f)), 0.008f);
// (straps: what the neck and arm holes leave of the shoulder)
        f.cut(ell(p - vec3(sk.shoulderX + 0.030f, 1.405f, -0.01f), vec3(0.070f, 0.115f, 0.16f)), 0.008f);
    } else {
        // neck opening, lower at the front
        f.clip((p.y - (geo == TG_HOODIE ? 1.492f : 1.493f)) * 0.90f + (p.z + 0.02f) * 0.42f, 0.008f);
        if (geo == TG_HOODIE) {
            f.add(ell(p - vec3(0, 1.445f, -0.092f), vec3(0.096f, 0.058f, 0.044f)), 0.02f, TORSO);
            f.add(std::max(std::fabs(glm::length(vec2(p.x / 0.084f, (p.z + 0.018f) / 0.082f)) - 1.f) * 0.08f - 0.013f, std::fabs(p.y - 1.470f + p.z * 0.42f) - 0.020f), 0.014f, TORSO);
        }
    }
}
void collar(vec3 p, bool fem, bool stiff, Field& f) {
    float r = fem ? 0.058f : 0.069f, y = p.y + p.z * 0.42f;
    vec3 q = p - vec3(0, 0, -0.018f);
    float ring = std::fabs(glm::length(vec2(q.x, q.z)) - r - (1.495f - y) * 0.55f) - (stiff ? 0.0072f : 0.0060f);
    f.add(std::max(ring, std::fabs(y - (stiff ? 1.484f : 1.476f)) - (stiff ? 0.022f : 0.009f)), 0.004f, TORSO);
    if (stiff) { // the points of the collar
        vec3 t = p - vec3(0.036f, 1.441f, fem ? 0.056f : 0.067f);
        t = glm::angleAxis(-0.35f, vec3(0, 1, 0)) * (glm::angleAxis(0.45f, vec3(1, 0, 0)) * t);
        f.add(rbox(t, vec3(0.018f, 0.022f, 0.0065f), 0.004f), 0.010f, TORSO);
        f.cut(rbox(p - vec3(0, 1.44f, 0.09f), vec3(0.010f, 0.06f, 0.06f), 0.002f), 0.004f);
    }
}

vec3 legSpace(vec3 p, const Skeleton& sk) { return glm::conjugate(sk.bind[B_THIGH_L].q) * (p - sk.bind[B_THIGH_L].p); }
void legTags(Field& f, float d, float k, const Skeleton& sk, vec3 l) {
    f.add(d, k, B_THIGH_L);
    if (!f.collect) return;
    f.n--;
    float w = smoothstepf(sk.thigh - 0.05f, sk.thigh + 0.05f, -l.y);
    if (w < 0.99f) f.tag[f.n++] = {B_THIGH_L, d - std::log(1 - w) * 0.02f};
    if (w > 0.01f) f.tag[f.n++] = {B_SHIN_L, d - std::log(w) * 0.02f};
}
void bareLegs(vec3 p, bool fem, Field& f) {
    static const Rad M[] = {{0, 0.082f}, {0.15f, 0.077f}, {0.34f, 0.058f}, {0.43f, 0.050f}, {0.55f, 0.052f}, {0.70f, 0.037f}, {0.79f, 0.032f}, {0.86f, 0.034f}};
    static const Rad F[] = {{0, 0.086f}, {0.15f, 0.077f}, {0.34f, 0.055f}, {0.43f, 0.046f}, {0.55f, 0.047f}, {0.70f, 0.033f}, {0.79f, 0.028f}, {0.86f, 0.031f}};
    const Skeleton& sk = skeleton(fem);
    vec3 l = legSpace(p, sk);
    float calf = -0.014f * std::exp(-std::pow((-l.y - 0.56f) / 0.10f, 2.f)) + 0.006f * std::exp(-std::pow((-l.y - 0.43f) / 0.05f, 2.f));
    float d = limb(l, fem ? F : M, 8, 0.f, vec2(0, calf));
    legTags(f, std::max(d, std::max(l.y - 0.02f, -0.83f - l.y)), 0.01f, sk, l);
}
void trousers(vec3 p, bool fem, bool shorts, Field& f) {
    static const Rad M[] = {{0, 0.094f}, {0.18f, 0.087f}, {0.36f, 0.071f}, {0.45f, 0.067f}, {0.60f, 0.066f}, {0.72f, 0.061f}, {0.80f, 0.062f}, {0.90f, 0.062f}};
    static const Rad F[] = {{0, 0.092f}, {0.18f, 0.082f}, {0.36f, 0.061f}, {0.45f, 0.053f}, {0.58f, 0.053f}, {0.72f, 0.042f}, {0.80f, 0.040f}, {0.90f, 0.040f}};
    static const Rad SM[] = {{0, 0.097f}, {0.20f, 0.097f}, {0.40f, 0.094f}, {0.6f, 0.094f}}, SF[] = {{0, 0.096f}, {0.14f, 0.093f}, {0.30f, 0.090f}, {0.6f, 0.09f}};
    const Skeleton& sk = skeleton(fem);
    float d = torso(p, fem, 0.009f);
    f.add(std::max(d, std::max(p.y - 1.035f, 0.845f - p.y)), 0.01f, B_PELVIS);
    vec3 l = legSpace(p, sk);
    float s = -l.y;
    float fold = shorts ? 0.f : 0.0032f * std::sin(s * 88.f + l.x * 40.f) * (std::exp(-std::pow((s - 0.44f) / 0.07f, 2.f)) + 1.3f * std::exp(-std::pow((s - 0.79f) / 0.05f, 2.f)));
    float leg = (shorts ? limb(l, fem ? SF : SM, 4, 0.f) : limb(l, fem ? F : M, 8, 0.f, vec2(0, -0.007f * smoothstepf(0.4f, 0.6f, s)))) + fold;
    float end = shorts ? (fem ? 0.20f : 0.40f) : 0.800f;
    leg = std::max(leg, std::max(l.y - 0.05f, s - end));
    legTags(f, leg, 0.035f, sk, l);
}
void skirt(vec3 p, Field& f) {
    static const Ring K[] = {{0.50f, 0.225f, 0.185f, 0.190f}, {0.70f, 0.208f, 0.155f, 0.165f}, {0.88f, 0.192f, 0.118f, 0.140f}, {0.97f, 0.182f, 0.108f, 0.124f}, {1.04f, 0.160f, 0.100f, 0.098f}, {1.10f, 0.14f, 0.09f, 0.08f}};
    float a = std::atan2(p.x, p.z), pleat = 0.006f * std::cos(a * 18.f) * smoothstepf(0.95f, 0.60f, p.y);
    f.add(std::max(loft(p, K, 6, pleat, 2.1f), std::max(p.y - 1.04f, 0.595f - p.y)), 0.01f, B_PELVIS);
}

void shoe(vec3 p, bool fem, int kind, Field& f) {
    const Skeleton& sk = skeleton(fem);
    vec3 q = p - sk.bind[B_FOOT_L].p;
    float g = fem ? 0.92f : 1.f;
    q.x /= g; q.z /= g;
    q.x -= 0.004f + 0.05f * std::max(q.z, 0.f);
    auto add = [&](float d, float k) {
        f.add(d * g, k, B_FOOT_L);
        if (f.collect) { f.n--; float w = smoothstepf(0.10f, 0.15f, q.z); if (w < 0.99f) f.tag[f.n++] = {B_FOOT_L, d - std::log(1 - w) * 0.012f}; if (w > 0.01f) f.tag[f.n++] = {B_TOE_L, d - std::log(w) * 0.012f}; }
    };
    const float G = -sk.ankleH;
    vec3 fl(1.f, 1.f, 1.f);
    add(cone(q * fl, vec3(0, G + 0.044f, -0.030f), vec3(0, G + 0.038f, 0.085f), 0.037f, 0.036f), 0.01f);
    add(ell(q - vec3(0, G + 0.034f, 0.125f), vec3(0.043f, kind == SHOE_DRESS ? 0.026f : 0.031f, kind == SHOE_DRESS ? 0.074f : 0.062f)), 0.025f);
    add(cone(q, vec3(0, 0.0f, -0.012f), vec3(0, G + 0.050f, 0.055f), 0.038f, 0.033f), 0.03f); // instep
    float top = kind == SHOE_BOOT ? 0.120f : (kind == SHOE_SNEAKER ? 0.012f : -0.004f);
    f.add(std::max(glm::length(vec2(q.x, q.z + 0.010f)) - (kind == SHOE_BOOT ? 0.050f : 0.042f), std::max(q.y - top, -0.05f - q.y)), 0.022f, kind == SHOE_BOOT && q.y > 0.03f ? B_SHIN_L : B_FOOT_L);
    f.clip(q.y - top, 0.005f);
    float heel = kind == SHOE_SNEAKER ? 0.f : 0.f;
    vec3 sp = q - vec3(0.0f, G + 0.0125f + heel, 0.052f);
    float wid = 0.0415f + 0.006f * smoothstepf(-0.03f, 0.06f, sp.z) - (kind == SHOE_DRESS ? 0.003f : 0.f);
    float sole = std::max((glm::length(vec2(sp.x / wid, std::max(std::fabs(sp.z) - 0.082f, 0.f) / 0.046f)) - 1.f) * 0.042f, std::fabs(sp.y) - (kind == SHOE_SNEAKER ? 0.0135f : 0.0105f));
    add(sole, 0.004f);
    f.clip(G - q.y, 0.002f);
}
void vest(vec3 p, bool fem, Field& f) {
    f.add(torso(p, fem, 0.038f), 0.01f, TORSO);
    f.clip(1.075f - p.y, 0.012f);
    f.clip(p.y - 1.462f, 0.012f);
    f.cut(ell(p - vec3(0, 1.505f, 0.03f), vec3(0.088f, 0.085f, 0.15f)), 0.012f);
    f.cut(ell(p - vec3(0.232f, 1.395f, -0.01f), vec3(0.088f, 0.125f, 0.20f)), 0.012f);
    for (float x : {0.0f, 0.078f}) f.add(rbox(p - vec3(x, 1.145f, 0.158f - x * x * 3.5f), vec3(0.033f, 0.050f, 0.022f), 0.008f), 0.004f, TORSO);
    f.add(rbox(p - vec3(0.085f, 1.36f, 0.150f), vec3(0.022f, 0.036f, 0.016f), 0.006f), 0.004f, TORSO);
    f.add(rbox(p - vec3(0, 1.31f, -0.150f), vec3(0.105f, 0.100f, 0.020f), 0.010f), 0.006f, TORSO);
}
void belt(vec3 p, float side, bool fem, Field& f) { // side: +1 the wearer's left
    f.add(std::max(torso(p, fem, 0.034f), std::fabs(p.y - 0.985f) - 0.023f), 0.004f, B_PELVIS);
    float hw = 0.196f;
    if (side < 0) { // holster on the right hip
        f.add(rbox(p - vec3(hw + 0.012f, 0.935f, 0.012f), vec3(0.018f, 0.070f, 0.034f), 0.010f), 0.006f, B_PELVIS);
        f.add(rbox(p - vec3(hw + 0.012f, 1.015f, -0.010f), vec3(0.012f, 0.030f, 0.018f), 0.006f), 0.004f, B_PELVIS);
    } else {
        f.add(rbox(p - vec3(hw + 0.008f, 0.985f, 0.030f), vec3(0.016f, 0.045f, 0.024f), 0.008f), 0.004f, B_PELVIS);
        f.add(cone(p, vec3(hw + 0.012f, 0.99f, -0.045f), vec3(hw + 0.012f, 0.90f, -0.045f), 0.014f, 0.014f), 0.004f, B_PELVIS);
    }
    f.add(rbox(p - vec3(0.100f, 0.985f, 0.118f), vec3(0.022f, 0.030f, 0.016f), 0.006f), 0.004f, B_PELVIS);
    f.add(rbox(p - vec3(0, 0.985f, 0.137f), vec3(0.020f, 0.019f, 0.005f), 0.004f), 0.002f, B_PELVIS);
}

// ---- meshing
struct Part {
    vec3 lo, hi;
    float cell;
    float kw;       // skin weight blend distance
    uint8_t mat, slot, style, slot2;
    std::function<void(vec3, float, Field&)> fn; // mirrored point (x >= 0), side (+1 left, -1 right)
    bool skirtWeights = false;
    MeshBuilder out[LODS];
    GpuMesh* mesh[LODS]{};
};

int sideBone(int b, float side) {
    if (side > 0) return b;
    if (b >= B_CLAV_L && b <= B_THUMB_L) return b + 8;
    if (b >= B_THIGH_L && b <= B_TOE_L) return b + 4;
    return b;
}

void skinWeights(const Part& pt, vec3 p, uint8_t* j, uint8_t* w) {
    float acc[BONE_COUNT] = {};
    float side = p.x < 0 ? -1.f : 1.f;
    vec3 q(std::fabs(p.x), p.y, p.z);
    Field f; f.collect = true;
    pt.fn(q, side, f);
    float dm = 1e9f;
    for (int i = 0; i < f.n; i++) dm = std::min(dm, f.tag[i].d);
    float tp = 1 - smoothstepf(0.97f, 1.09f, p.y), tc = smoothstepf(1.12f, 1.28f, p.y);
    for (int i = 0; i < f.n; i++) {
        float x = (f.tag[i].d - dm) / pt.kw;
        if (x > 8.f) continue;
        float g = std::exp(-x);
        if (f.tag[i].bone == TORSO) { acc[B_PELVIS] += g * tp; acc[B_CHEST] += g * tc * (1 - tp); acc[B_SPINE] += g * (1 - tc) * (1 - tp); }
        else acc[sideBone(f.tag[i].bone, side)] += g;
    }
    if (pt.skirtWeights) {
        std::fill(acc, acc + BONE_COUNT, 0.f);
        float down = smoothstepf(1.00f, 0.80f, p.y) * 0.85f, l = smoothstepf(-0.11f, 0.11f, p.x);
        acc[B_PELVIS] = 1 - down; acc[B_THIGH_L] = down * l; acc[B_THIGH_R] = down * (1 - l);
    }
    float tot = 0; int idx[4]; float wt[4];
    for (int k = 0; k < 4; k++) {
        int b = 0;
        for (int i = 1; i < BONE_COUNT; i++) if (acc[i] > acc[b]) b = i;
        idx[k] = b; wt[k] = acc[b]; tot += acc[b]; acc[b] = -1.f;
        if (wt[k] < 0) wt[k] = 0;
    }
    tot = std::max(wt[0] + wt[1] + wt[2] + wt[3], 1e-6f);
    int left = 255;
    for (int k = 3; k > 0; k--) { int v = (int)std::lround(wt[k] / tot * 255.f); j[k] = (uint8_t)idx[k]; w[k] = (uint8_t)v; left -= v; }
    j[0] = (uint8_t)idx[0]; w[0] = (uint8_t)std::max(left, 0);
}

void buildMesh(Part& pt, int lod) {
    static const float SCALE[] = {1.f, 1.8f, 3.4f, 6.0f};
    const float h = pt.cell * SCALE[lod];
    const float grow = lod >= 2 ? h * 0.10f : 0.f;
    auto val = [&](vec3 p) { Field f; pt.fn(vec3(std::fabs(p.x), p.y, p.z), p.x < 0 ? -1.f : 1.f, f); return f.d - grow; };
    vec3 lo = pt.lo - vec3(h * 2.5f);
    // cells sit symmetrically about x = 0
    lo.x = -(std::ceil(-lo.x / h) + 0.5f) * h;
    ivec2 dummy(0); (void)dummy;
    glm::ivec3 n = glm::ivec3(glm::ceil((pt.hi + vec3(h * 2.5f) - lo) / h)) + 1;
    std::vector<float> v((size_t)n.x * n.y * n.z, 1.f);
    auto at = [&](int x, int y, int z) -> float& { return v[((size_t)z * n.y + y) * n.x + x]; };
    const int BL = 5;
    for (int bz = 0; bz < n.z; bz += BL) for (int by = 0; by < n.y; by += BL) for (int bx = 0; bx < n.x; bx += BL) {
        vec3 c = lo + (vec3(bx, by, bz) + vec3((BL - 1) * 0.5f)) * h;
        float d = val(c), diag = BL * h * 0.87f * 1.7f;
        bool skip = std::fabs(d) > diag + 0.01f;
        for (int z = bz; z < std::min(bz + BL, n.z); z++) for (int y = by; y < std::min(by + BL, n.y); y++) for (int x = bx; x < std::min(bx + BL, n.x); x++)
            at(x, y, z) = skip ? d : val(lo + vec3(x, y, z) * h);
    }
    std::vector<int> cell((size_t)n.x * n.y * n.z, -1);
    auto cid = [&](int x, int y, int z) -> int& { return cell[((size_t)z * n.y + y) * n.x + x]; };
    MeshBuilder& mb = pt.out[lod];
    std::vector<vec3> nrm;
    for (int z = 0; z + 1 < n.z; z++) for (int y = 0; y + 1 < n.y; y++) for (int x = 0; x + 1 < n.x; x++) {
        float c[8]; int in = 0;
        for (int i = 0; i < 8; i++) { c[i] = at(x + (i & 1), y + ((i >> 1) & 1), z + (i >> 2)); in += c[i] < 0; }
        if (in == 0 || in == 8) continue;
        vec3 s(0); int k = 0;
        for (int i = 0; i < 8; i++) for (int a = 1; a < 8; a <<= 1) {
            int o = i | a;
            if (o == i || (c[i] < 0) == (c[o] < 0)) continue;
            float t = c[i] / (c[i] - c[o]);
            vec3 pi(i & 1, (i >> 1) & 1, i >> 2), po(o & 1, (o >> 1) & 1, o >> 2);
            s += pi + (po - pi) * t; k++;
        }
        vec3 p = lo + (vec3(x, y, z) + s / (float)k) * h, home = p;
        float e = std::min(h * 0.35f, 0.0035f);
        vec3 g(0, 1, 0);
        for (int it = 0; it < 3; it++) {
            float d = val(p);
            g = vec3(val(p + vec3(e, 0, 0)) - val(p - vec3(e, 0, 0)), val(p + vec3(0, e, 0)) - val(p - vec3(0, e, 0)), val(p + vec3(0, 0, e)) - val(p - vec3(0, 0, e))) / (2 * e);
            float gl = glm::length(g);
            if (gl < 1e-4f) { g = vec3(0, 1, 0); break; }
            if (it == 2) { g /= gl; break; }
            vec3 step = g / gl * clampf(d / gl, -h * 0.5f, h * 0.5f);
            p = glm::clamp(p - step, home - vec3(h * 0.7f), home + vec3(h * 0.7f));
        }
        // crevices are darker
        float occ = 0;
        for (float r : {0.012f, 0.03f, 0.06f}) occ += saturate((r - (val(p + g * r) + grow)) / r);
        float ao = clampf(1.05f - occ * 0.30f, 0.35f, 1.f);
        Vertex vx{};
        memcpy(vx.pos, &p, 12);
        uint32_t packed = 0;
        for (int a = 0; a < 3; a++) packed |= (uint32_t)clampf((g[a] * 0.5f + 0.5f) * 1023.f + 0.5f, 0.f, 1023.f) << (10 * a);
        memcpy(vx.normal, &packed, 4);
        vx.color[0] = vx.color[1] = vx.color[2] = 255; vx.color[3] = (uint8_t)(ao * 255.f);
        uint8_t jw[8];
        skinWeights(pt, p, jw, jw + 4);
        memcpy(vx.uv, jw, 8);
        vx.params[0] = pt.mat; vx.params[1] = pt.slot; vx.params[2] = pt.style; vx.params[3] = pt.slot2;
        cid(x, y, z) = (int)mb.verts.size();
        mb.verts.push_back(vx); nrm.push_back(g);
        mb.bmin = glm::min(mb.bmin, p); mb.bmax = glm::max(mb.bmax, p);
    }
    auto pos = [&](int i) { return vec3(mb.verts[i].pos[0], mb.verts[i].pos[1], mb.verts[i].pos[2]); };
    auto tri = [&](int a, int b, int c) {
        vec3 fn = glm::cross(pos(b) - pos(a), pos(c) - pos(a));
        if (glm::length(fn) < 1e-12f) return;
        mb.tri(a, b, c);
    };
    for (int z = 1; z + 1 < n.z; z++) for (int y = 1; y + 1 < n.y; y++) for (int x = 1; x + 1 < n.x; x++) {
        float a0 = at(x, y, z);
        for (int a = 0; a < 3; a++) {
            float a1 = at(x + (a == 0), y + (a == 1), z + (a == 2));
            if ((a0 < 0) == (a1 < 0)) continue;
            glm::ivec3 u(0), w(0); u[(a + 1) % 3] = 1; w[(a + 2) % 3] = 1;
            glm::ivec3 b(x, y, z), p1 = b - u - w, p2 = b - w, p3 = b, p4 = b - u;
            int q[4] = {cid(p1.x, p1.y, p1.z), cid(p2.x, p2.y, p2.z), cid(p3.x, p3.y, p3.z), cid(p4.x, p4.y, p4.z)};
            if (q[0] < 0 || q[1] < 0 || q[2] < 0 || q[3] < 0) continue;
            if (a0 >= 0) std::swap(q[1], q[3]);
            // split along the shorter diagonal
            if (glm::length(pos(q[0]) - pos(q[2])) <= glm::length(pos(q[1]) - pos(q[3]))) { tri(q[0], q[1], q[2]); tri(q[0], q[2], q[3]); }
            else { tri(q[1], q[2], q[3]); tri(q[1], q[3], q[0]); }
        }
    }
}

struct Library {
    std::vector<std::unique_ptr<Part>> parts;
    Part *head[2][3]{}, *hairs[14]{}, *hats[8]{}, *shade = nullptr, *mask = nullptr, *frame = nullptr, *chains[2]{}, *packs[2]{}, *goggle = nullptr;
    Part *tops[2][TG_COUNT]{}, *collars[2][2]{}, *arms[2]{}, *armsShort[2]{}, *hands[2]{}, *legs[2]{}, *pants[2]{}, *shorts[2]{}, *skirts = nullptr;
    Part *shoes[2][3]{}, *vests[2]{}, *belts[2]{};
    GpuMesh* weapons[W_COUNT]{};
    GpuMesh* pool = nullptr;
    int bias = 0;
    bool ready = false;
} L;

Part* part(vec3 lo, vec3 hi, float cell, float kw, uint8_t mat, uint8_t slot, uint8_t style, uint8_t slot2, std::function<void(vec3, float, Field&)> fn) {
    auto p = std::make_unique<Part>();
    p->lo = lo; p->hi = hi; p->cell = cell; p->kw = kw; p->mat = mat; p->slot = slot; p->style = style; p->slot2 = slot2; p->fn = std::move(fn);
    L.parts.push_back(std::move(p));
    return L.parts.back().get();
}

// Guns: +z along the barrel, +y up, origin at the grip.
void buildWeapon(int w, MeshBuilder& m) {
    vec3 steel = rgb(0x4a4d52), dark = rgb(0x26282b), poly = rgb(0x303235), wood = rgb(0x7a4f2a);
    MatParams M(MAT_PAINT), P;
    mat3 I(1.f);
    auto box = [&](vec3 c, vec3 h, vec3 col, MatParams mp, float tilt = 0) { m.addOrientedBox(c, h, glm::mat3_cast(glm::angleAxis(tilt, vec3(1, 0, 0))), col, mp); };
    auto tube = [&](vec3 a, vec3 b, float r, vec3 col, MatParams mp, float r2 = -1) { m.addTube(a, b, r, r2 < 0 ? r : r2, 10, col, mp); };
    (void)I;
    switch (w) {
    case W_PISTOL:
        box({0, 0.045f, 0.075f}, {0.0135f, 0.0165f, 0.098f}, steel, M);
        box({0, 0.024f, 0.070f}, {0.0125f, 0.0085f, 0.085f}, poly, P);
        box({0, -0.030f, -0.008f}, {0.0135f, 0.052f, 0.021f}, poly, P, 0.22f);
        box({0, 0.0f, 0.050f}, {0.004f, 0.002f, 0.024f}, poly, P); box({0, 0.010f, 0.073f}, {0.004f, 0.012f, 0.002f}, poly, P);
        tube({0, 0.049f, 0.165f}, {0, 0.049f, 0.180f}, 0.007f, dark, M);
        box({0, 0.065f, 0.165f}, {0.002f, 0.004f, 0.004f}, dark, P); box({0, 0.065f, -0.015f}, {0.008f, 0.004f, 0.004f}, dark, P);
        break;
    case W_SMG:
        box({0, 0.045f, 0.07f}, {0.019f, 0.030f, 0.150f}, dark, M);
        box({0, -0.035f, -0.008f}, {0.014f, 0.052f, 0.020f}, poly, P, 0.25f);
        box({0, -0.055f, 0.105f}, {0.012f, 0.085f, 0.018f}, steel, M, -0.10f);
        tube({0, 0.050f, 0.21f}, {0, 0.050f, 0.34f}, 0.011f, dark, M);
        tube({0, 0.045f, 0.18f}, {0, 0.045f, 0.27f}, 0.021f, poly, P);
        tube({0.012f, 0.055f, -0.07f}, {0.012f, 0.045f, -0.26f}, 0.005f, steel, M); tube({-0.012f, 0.055f, -0.07f}, {-0.012f, 0.045f, -0.26f}, 0.005f, steel, M);
        box({0, 0.015f, -0.262f}, {0.016f, 0.050f, 0.006f}, poly, P);
        box({0, 0.085f, 0.19f}, {0.003f, 0.012f, 0.004f}, dark, P); box({0, 0.082f, -0.04f}, {0.010f, 0.009f, 0.006f}, dark, P);
        break;
    case W_SHOTGUN:
        box({0, 0.035f, 0.05f}, {0.018f, 0.030f, 0.120f}, steel, M);
        tube({0, 0.055f, 0.15f}, {0, 0.055f, 0.62f}, 0.0125f, dark, M);
        tube({0, 0.026f, 0.15f}, {0, 0.026f, 0.55f}, 0.0115f, dark, M);
        tube({0, 0.026f, 0.25f}, {0, 0.026f, 0.41f}, 0.022f, wood, P);
        box({0, -0.012f, -0.055f}, {0.016f, 0.026f, 0.060f}, wood, P, -0.45f);
        box({0, -0.035f, -0.185f}, {0.018f, 0.044f, 0.095f}, wood, P, -0.18f); box({0, -0.052f, -0.283f}, {0.019f, 0.052f, 0.007f}, dark, P, -0.1f);
        box({0, -0.004f, 0.020f}, {0.004f, 0.002f, 0.030f}, dark, P);
        break;
    case W_RIFLE:
        box({0, 0.040f, 0.055f}, {0.018f, 0.030f, 0.130f}, dark, M);
        box({0, -0.040f, -0.018f}, {0.014f, 0.052f, 0.019f}, poly, P, 0.32f);
        box({0, -0.055f, 0.090f}, {0.012f, 0.050f, 0.027f}, steel, M, -0.12f); box({0, -0.125f, 0.110f}, {0.012f, 0.035f, 0.026f}, steel, M, -0.38f);
        box({0, 0.045f, 0.285f}, {0.022f, 0.024f, 0.105f}, poly, P);
        tube({0, 0.050f, 0.38f}, {0, 0.050f, 0.56f}, 0.0095f, dark, M); tube({0, 0.050f, 0.555f}, {0, 0.050f, 0.60f}, 0.013f, dark, M);
        tube({0, 0.042f, -0.07f}, {0, 0.040f, -0.19f}, 0.014f, dark, M);
        box({0, 0.022f, -0.215f}, {0.016f, 0.045f, 0.062f}, poly, P); box({0, 0.015f, -0.280f}, {0.017f, 0.058f, 0.006f}, dark, P);
        box({0, 0.080f, 0.06f}, {0.009f, 0.010f, 0.10f}, dark, P); box({0, 0.105f, 0.055f}, {0.017f, 0.019f, 0.030f}, poly, P); box({0, 0.105f, 0.0855f}, {0.013f, 0.014f, 0.001f}, rgb(0x203a4a), MatParams(MAT_GLASS));
        box({0, 0.085f, 0.37f}, {0.003f, 0.020f, 0.004f}, dark, P);
        break;
    case W_GRENADE:
        m.addSphere({0, -0.005f, 0.0f}, 0.033f, 12, rgb(0x46582f), P);
        tube({0, 0.024f, 0}, {0, 0.044f, 0}, 0.011f, steel, M);
        box({0.014f, 0.024f, 0}, {0.003f, 0.028f, 0.007f}, steel, M);
        break;
    default: break;
    }
}
} // namespace

void initHumans(Renderer& r, bool lowEnd) {
    if (L.ready) return;
    double t0 = nowMs();
    for (int g = 0; g < 2; g++) {
        bool F = g;
        for (int v = 0; v < 3; v++) L.head[g][v] = part({-0.16f, 1.37f, -0.12f}, {0.16f, 1.80f, 0.135f}, 0.0042f, 0.020f, CM_SKIN, SL_SKIN, (uint8_t)(F ? 2 : 1), SL_HAIR, [F, v](vec3 p, float, Field& f) { head(p, F, v, f); });
        for (int k = 0; k < TG_COUNT; k++) L.tops[g][k] = part({-0.62f, 0.84f, -0.18f}, {0.62f, 1.54f, 0.18f}, 0.0095f, 0.036f, CM_CLOTH, SL_SHIRT, 0, SL_SHIRT2, [F, k](vec3 p, float, Field& f) { topShape(p, F, k, f); });
        for (int k = 0; k < 2; k++) L.collars[g][k] = part({-0.10f, 1.40f, -0.12f}, {0.10f, 1.56f, 0.12f}, 0.0036f, 0.022f, CM_CLOTH, SL_SHIRT, 100, SL_SHIRT2, [F, k](vec3 p, float, Field& f) { collar(p, F, k, f); });
        L.arms[g] = part({-0.72f, 0.88f, -0.16f}, {0.72f, 1.54f, 0.16f}, 0.0070f, 0.036f, CM_SKIN, SL_SKIN, 0, SL_HAIR, [F](vec3 p, float, Field& f) { bareArm(p, F, 0, f); });
        L.armsShort[g] = part({-0.72f, 0.88f, -0.09f}, {0.72f, 1.46f, 0.10f}, 0.0060f, 0.012f, CM_SKIN, SL_SKIN, 0, SL_HAIR, [F](vec3 p, float, Field& f) { bareArm(p, F, 2, f); });
        L.hands[g] = part({-0.72f, 0.88f, -0.06f}, {0.72f, 1.20f, 0.10f}, 0.0050f, 0.010f, CM_SKIN, SL_SKIN, 0, SL_HAIR, [F](vec3 p, float, Field& f) { bareArm(p, F, 1, f); });
        L.legs[g] = part({-0.30f, 0.08f, -0.12f}, {0.30f, 0.96f, 0.12f}, 0.0095f, 0.020f, CM_SKIN, SL_SKIN, 0, SL_HAIR, [F](vec3 p, float, Field& f) { bareLegs(p, F, f); });
        L.pants[g] = part({-0.30f, 0.09f, -0.18f}, {0.30f, 1.05f, 0.15f}, 0.0100f, 0.022f, CM_CLOTH, SL_PANTS, 50, SL_SHIRT2, [F](vec3 p, float, Field& f) { trousers(p, F, false, f); });
        L.shorts[g] = part({-0.32f, 0.45f, -0.18f}, {0.32f, 1.05f, 0.15f}, 0.0100f, 0.022f, CM_CLOTH, SL_PANTS, 60, SL_SHIRT2, [F](vec3 p, float, Field& f) { trousers(p, F, true, f); });
        for (int k = 0; k < 3; k++) L.shoes[g][k] = part({-0.26f, -0.01f, -0.09f}, {0.26f, 0.22f, 0.21f}, 0.0065f, 0.016f, k == SHOE_SNEAKER ? CM_CLOTH : CM_GEAR, SL_SHOES, (uint8_t)(80 + k), SL_SHIRT2, [F, k](vec3 p, float, Field& f) { shoe(p, F, k, f); });
        L.vests[g] = part({-0.24f, 1.05f, -0.20f}, {0.24f, 1.48f, 0.21f}, 0.0085f, 0.022f, CM_GEAR, SL_HAT, 90, SL_HAT, [F](vec3 p, float, Field& f) { vest(p, F, f); });
        L.belts[g] = part({-0.26f, 0.84f, -0.17f}, {0.26f, 1.07f, 0.17f}, 0.0070f, 0.022f, CM_GEAR, SL_HAT, 91, SL_HAT, [F](vec3 p, float s, Field& f) { belt(p, s, F, f); });
    }
    L.skirts = part({-0.25f, 0.58f, -0.22f}, {0.25f, 1.06f, 0.22f}, 0.0095f, 0.022f, CM_CLOTH, SL_PANTS, 61, SL_SHIRT2, [](vec3 p, float, Field& f) { skirt(p, f); });
    L.skirts->skirtWeights = true;
    for (int k = HAIR_BUZZ; k <= HAIR_RECEDE; k++) L.hairs[k] = part({-0.16f, k == HAIR_LONG ? 1.35f : k == HAIR_LOCS ? 1.41f : 1.46f, -0.19f}, {0.16f, 1.88f, 0.14f}, k == HAIR_BUZZ ? 0.0055f : 0.0042f, 0.02f, CM_HAIR, SL_HAIR, (uint8_t)k, SL_HAIR, [k](vec3 p, float, Field& f) { hair(p, k, f); });
    for (int k = HAT_CAP; k <= HAT_PHONES; k++) L.hats[k] = part({k == HAT_STRAW ? -0.19f : -0.16f, 1.50f, k == HAT_STRAW ? -0.20f : -0.17f}, {k == HAT_STRAW ? 0.19f : 0.16f, 1.87f, 0.21f}, 0.0055f, 0.02f, k == HAT_HELMET || k == HAT_PHONES ? CM_GEAR : CM_CLOTH, SL_HAT, (uint8_t)(110 + k), SL_SHIRT2, [k](vec3 p, float, Field& f) { hat(p, k, f); });
    L.shade = part({-0.09f, 1.64f, -0.02f}, {0.09f, 1.70f, 0.115f}, 0.0024f, 0.02f, CM_GEAR, SL_HAT, 120, SL_HAT, [](vec3 p, float, Field& f) { shades(p, f); });
    L.frame = part({-0.09f, 1.64f, -0.02f}, {0.09f, 1.70f, 0.115f}, 0.0019f, 0.02f, CM_GEAR, SL_HAT, 122, SL_HAT, [](vec3 p, float, Field& f) { frames(p, f); });
    for (int g = 0; g < 2; g++) {
        L.chains[g] = part({-0.10f, 1.32f, -0.12f}, {0.10f, 1.58f, 0.17f}, 0.0034f, 0.022f, CM_GEAR, SL_SHIRT2, 122, SL_SHIRT2, [g](vec3 p, float, Field& f) { chain(p, g, f); });
        L.packs[g] = part({-0.19f, 1.02f, -0.32f}, {0.19f, 1.57f, 0.20f}, 0.0080f, 0.022f, CM_GEAR, SL_SHIRT2, 92, SL_SHIRT2, [g](vec3 p, float, Field& f) { backpack(p, g, f); });
    }
    L.mask = part({-0.10f, 1.47f, -0.12f}, {0.10f, 1.68f, 0.135f}, 0.0036f, 0.02f, CM_CLOTH, SL_HAT, 123, SL_HAT, [](vec3 p, float, Field& f) { bandana(p, f); });
    L.goggle = part({-0.12f, 1.63f, -0.145f}, {0.12f, 1.71f, 0.125f}, 0.0050f, 0.02f, CM_GEAR, SL_HAT, 121, SL_HAT, [](vec3 p, float, Field& f) { goggles(p, f); });

    std::atomic<size_t> next{0};
    size_t jobs = L.parts.size() * LODS;
    int first = lowEnd ? 1 : 0; // phones skip the finest meshes
    auto work = [&] { for (size_t i; (i = next++) < jobs;) if ((int)(i % LODS) >= first) buildMesh(*L.parts[i / LODS], (int)(i % LODS)); };
    std::vector<std::thread> pool;
    int nt = std::max(1, std::min((int)std::thread::hardware_concurrency(), 12));
    for (int i = 1; i < nt; i++) pool.emplace_back(work);
    work();
    for (auto& t : pool) t.join();
    size_t tris[LODS] = {}, verts = 0;
    for (auto& p : L.parts) for (int l = first; l < LODS; l++) {
        tris[l] += p->out[l].idx.size() / 3; verts += p->out[l].verts.size();
        p->mesh[l] = r.createMesh(p->out[l]);
        p->out[l] = MeshBuilder();
    }
    for (int w = 1; w < W_COUNT; w++) { MeshBuilder mb; buildWeapon(w, mb); L.weapons[w] = r.createMesh(mb); if (L.weapons[w]) L.weapons[w]->leafy = true; } // rays leave people out, so their guns as well
    {
        MeshBuilder mb;
        const int N = 72;
        uint32_t c = mb.vertex(vec3(0, 0.012f, 0), vec3(0, 1, 0), vec3(1), vec2(0), MatParams(MAT_PAINT)), prev = 0, f = 0;
        for (int i = 0; i <= N; i++) {
            float a = i * 2 * PI / N, rr = 0.80f + 0.13f * std::sin(a * 3 + 1.f) + 0.08f * std::sin(a * 5 + 2.f) + 0.04f * std::sin(a * 9);
            uint32_t v = mb.vertex(vec3(std::sin(a) * rr, 0.004f, std::cos(a) * rr), glm::normalize(vec3(std::sin(a) * 0.25f, 1, std::cos(a) * 0.25f)), vec3(1), vec2(0), MatParams(MAT_PAINT));
            if (i) mb.tri(c, prev, v); else f = v;
            prev = v;
        }
        (void)f;
        L.pool = r.createMesh(mb);
    }
    L.bias = first;
    L.ready = true;
    LOGI("People: %zu parts in %.0f ms on %d threads, %zu / %zu / %zu / %zu triangles by detail level, %zu vertices", L.parts.size(), nowMs() - t0, nt, tris[0], tris[1], tris[2], tris[3], verts);
}

void shutdownHumans(Renderer& r) {
    for (auto& p : L.parts) for (auto*& m : p->mesh) { r.destroyMesh(m); m = nullptr; }
    for (auto*& m : L.weapons) { r.destroyMesh(m); m = nullptr; }
    r.destroyMesh(L.pool);
    L = Library();
}

GpuMesh* poolMesh() { return L.pool; }
void weaponShape(int w, MeshBuilder& m) { buildWeapon(w, m); } // the same thing on a shop wall

void drawHumanPosed(Renderer& r, const mat4& root, const BonePose& bp, const HumanPose& pose, const Outfit& o, dvec3 cam) {
    if (!L.ready) return;
    vec3 rootPos = vec3(root * vec4(bp.b[B_CHEST].p, 1.f));
    vec3 rel = vec3(dvec3(rootPos) - cam);
    float dist = glm::length(rel);
    int lod = dist < 5.5f ? 0 : (dist < 15.f ? 1 : (dist < 42.f ? 2 : 3));
    lod = std::max(lod, L.bias);
    int sl = std::min(lod + 1, LODS - 1);

    SkinInstance s;
    const Skeleton& sk = skeleton(o.female);
    mat4 rr = root; rr[3] = vec4(vec3(dvec3(vec3(root[3])) - cam), 1.f);
    vec3 torsoS(1 + 0.13f * o.build, 1, 1 + 0.20f * o.build), limbS(1 + 0.11f * o.build, 1, 1 + 0.11f * o.build), one(1);
    for (int i = 0; i < BONE_COUNT; i++) {
        vec3 sc = i <= B_CHEST ? torsoS : (i == B_NECK ? limbS : (i == B_HEAD ? one : limbS));
        if ((i >= B_HAND_L && i <= B_THUMB_L) || (i >= B_HAND_R && i <= B_THUMB_R) || i == B_FOOT_L || i == B_FOOT_R || i == B_TOE_L || i == B_TOE_R) sc = one;
        mat4 m = rr * glm::translate(mat4(1.f), bp.b[i].p) * glm::mat4_cast(bp.b[i].q) * glm::scale(mat4(1.f), sc) *
                 glm::mat4_cast(glm::conjugate(sk.bind[i].q)) * glm::translate(mat4(1.f), -sk.bind[i].p);
        for (int k = 0; k < 3; k++) s.bones[i * 3 + k] = vec4(m[0][k], m[1][k], m[2][k], m[3][k]);
    }
    auto lin = [](vec3 c) { return vec4(glm::pow(glm::max(c, vec3(0)), vec3(2.2f)), 1.f); };
    s.palette[SL_SKIN] = lin(o.skin); s.palette[SL_SHIRT] = lin(o.shirt); s.palette[SL_SHIRT2] = lin(o.shirt2); s.palette[SL_PANTS] = lin(o.pants);
    s.palette[SL_SHOES] = lin(o.shoes); s.palette[SL_HAIR] = lin(o.hair); s.palette[SL_HAT] = lin(o.hatColor); s.palette[SL_EYES] = lin(o.eyes);
    // blink every few seconds; closed for good when dead (seed < 0)
    float bt = std::fmod(pose.time + pose.seed * 3.7f, 3.1f + std::fmod(pose.seed * 1.3f, 2.f));
    float blink = pose.time < -0.5f ? 1.f : (bt < 0.16f ? std::sin(bt / 0.16f * PI) : 0.f);
    s.params[0] = vec4(blink, o.beard, o.female ? 1.f : 0.f, pose.seed);
    s.params[1] = vec4((float)o.top, (float)o.bottom, o.hairStyle == HAIR_NONE || o.hairStyle == HAIR_RECEDE ? 0.f : 1.f, pose.lookYaw);
    const Looks& k = o.looks;
    s.params[2] = vec4(k.headW, k.jaw, k.chin, k.noseL);
    s.params[3] = vec4(k.noseW, k.eyeGap, k.brow, k.lips);
    s.params[4] = vec4(k.hairTop, k.hairSide, k.hairLen, k.loose);
    s.params[5] = vec4(k.shirtLen, k.legW, k.age, k.freckles);
    s.params[6] = vec4((float)k.pattern, k.patSize, (float)k.beard, (float)k.trousers);
    const vec3 hang = pose.seat > 0 ? vec3(0) : pose.loose; // loose things hang back, and swing with the step
    s.params[7] = vec4(hang.x, hang.z, clampf(hang.y, -0.02f, 0.035f), 0);
    s.params[8] = lin(k.streak.x < 0 ? o.hair : k.streak); s.params[8].w = (k.lipstick ? 1.f : 0.f) + (k.ink ? 2.f : 0.f);
    { // how the trunk is held: the folds in a shirt come from it
        const quat pq = bp.b[B_PELVIS].q * glm::conjugate(sk.bind[B_PELVIS].q), cq = bp.b[B_CHEST].q * glm::conjugate(sk.bind[B_CHEST].q); quat t = glm::conjugate(pq) * cq; if (t.w < 0) t = -t;
        auto arm = [&](int u) { return std::acos(clampf(glm::dot(cq * vec3(0, -1, 0), bp.b[u].q * vec3(0, -1, 0)), -1.f, 1.f)); };
        s.params[9] = vec4(2.f * std::atan2(t.y, t.w), 2.f * std::atan2(t.z, t.w), arm(B_UARM_L), arm(B_UARM_R));
    }
    int id = r.addSkin(s, rel, 1.5f);
    if (id < 0) return;
    auto put = [&](Part* p) { if (p) r.drawSkin(p->mesh[lod], p->mesh[sl], id); };
    int g = o.female;
    if (!pose.noHead) {
    put(L.head[g][o.face % 3]);
    if (o.hat != HAT_HELMET) {
        int h = o.hairStyle;
        if (o.hat != HAT_NONE && o.hat != HAT_PHONES && h != HAIR_NONE && h != HAIR_LONG && h != HAIR_BOB && h != HAIR_LOCS && h != HAIR_RECEDE) h = h == HAIR_PONY ? HAIR_PONY : HAIR_BUZZ; // flattened under a hat
        if (h != HAIR_NONE) put(L.hairs[h]);
    }
    if (o.hat != HAT_NONE) put(L.hats[o.hat]);
    if (o.shades && lod < 3) put(L.shade);
    if (o.mask) put(L.mask);
    if (k.glasses && lod < 2) put(L.frame);
    if (o.goggles) put(L.goggle);
    }
    if (k.chain && lod < 2) put(L.chains[g]);
    if (k.backpack && pose.seat <= 0) put(L.packs[g]);
    int geo = TG_TEE; bool stiff = false, soft = false;
    switch (o.top) {
    case TOP_SHIRT: case TOP_TACTICAL: geo = TG_LONG; stiff = true; break;
    case TOP_HOODIE: geo = TG_HOODIE; break;
    case TOP_TANK: geo = TG_TANK; break;
    case TOP_JACKET: geo = TG_JACKET; soft = true; break;
    case TOP_SUIT: geo = TG_JACKET; stiff = true; break;
    case TOP_POLO: case TOP_FLORAL: case TOP_UNIFORM: stiff = true; break;
    default: soft = true; break;
    }
    put(L.tops[g][geo]);
    if (lod < 3 && (stiff || soft)) put(L.collars[g][stiff]);
    put(geo == TG_TANK ? L.arms[g] : geo == TG_TEE ? L.armsShort[g] : L.hands[g]);
    if (o.bottom == BOT_SHORTS || (o.bottom == BOT_SKIRT && !o.female)) { put(L.legs[g]); put(L.shorts[g]); }
    else if (o.bottom == BOT_SKIRT) { put(L.legs[g]); put(L.skirts); }
    else put(L.pants[g]);
    put(L.shoes[g][o.shoe % 3]);
    if (o.vest) put(L.vests[g]);
    if (o.top == TOP_UNIFORM || o.top == TOP_TACTICAL) put(L.belts[g]);

    if (pose.weapon > 0 && pose.weapon < W_COUNT && dist < 90.f) {
        mat4 gm = root * glm::translate(mat4(1.f), bp.gun.p) * glm::mat4_cast(bp.gun.q);
        r.mover(&o); r.draw(L.weapons[pose.weapon], makeInstance(gm, cam), dist < 30.f); r.mover(nullptr);
    }
}

void drawHuman(Renderer& r, const mat4& root, const HumanPose& pose, const Outfit& o, dvec3 cam) {
    BonePose bp;
    HumanPose q = pose; q.girth = girthOf(o);
    solveHuman(skeleton(o.female), q, bp);
    drawHumanPosed(r, root, bp, pose, o, cam);
}
