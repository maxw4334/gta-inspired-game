#pragma once
#include "game/hit_feedback.h"
// Which part of somebody a bullet meets, and what that does to them. The parts are capsules along the bones of the pose they
// are in at that moment, so a crouching, running or fallen body is hit where it is seen.
#include "game/human.h"

namespace body_hit {
enum Part : uint8_t { Head, Neck, Shoulder, Chest, Belly, Hips, Arm, Thigh, Shin };

struct Hit {
    int ped = -1;
    float dist = 0;
    Part part = Chest;
    float side = 0;          // -1 right .. 1 left, across the body
    Bone bone = B_CHEST;     // the one that carries the part
    vec3 at{0};              // world
    vec3 lever{0};           // from the joint the part turns about to where it was hit, body frame
    hit_feedback::Impact impact{};
};

struct Limb { Part part; Bone bone; vec3 a, b; float r; Bone joint; };

// How much of a weapon's damage a hit there does. The head and neck end it.
inline float harm(Part p) {
    switch (p) {
    case Head: case Neck: return 100.f;
    case Chest: return 1.5f;
    case Shoulder: return 0.95f;
    case Belly: return 1.2f;
    case Hips: return 1.f;
    case Thigh: return 0.8f;
    case Shin: return 0.55f;
    default: return 0.5f; // arms
    }
}
// Health lost per second afterwards, for a wound of full strength; it slowly closes (Ped::bleed).
inline float bleeds(Part p) {
    switch (p) {
    case Chest: return 2.2f;
    case Belly: return 1.9f;
    case Hips: case Thigh: return 1.4f;
    case Shoulder: return 0.9f;
    default: return 0.5f;
    }
}
inline bool leg(Part p) { return p == Thigh || p == Shin; }

// The capsules of a pose, in the space of its bones. Returns how many.
inline int limbs(const Skeleton& sk, Limb* o) {
    int n = 0;
    o[n++] = {Head, B_HEAD, {0, 0.075f, 0.012f}, {0, 0.135f, 0.015f}, 0.108f, B_NECK};
    o[n++] = {Neck, B_NECK, {0, 0.02f, 0}, {0, 0.07f, 0.005f}, 0.055f, B_NECK};
    o[n++] = {Chest, B_CHEST, {-0.07f, 0.06f, 0.005f}, {0.07f, 0.06f, 0.005f}, 0.130f, B_SPINE};
    o[n++] = {Belly, B_SPINE, {-0.05f, 0.05f, 0.01f}, {0.05f, 0.05f, 0.01f}, 0.125f, B_PELVIS};
    o[n++] = {Hips, B_PELVIS, {-0.06f, 0.f, -0.01f}, {0.06f, 0.f, -0.01f}, 0.125f, B_PELVIS};
    for (int i = 0; i < 2; i++) {
        const Bone u = i ? B_UARM_R : B_UARM_L, f = i ? B_FARM_R : B_FARM_L, t = i ? B_THIGH_R : B_THIGH_L, s = i ? B_SHIN_R : B_SHIN_L;
        o[n++] = {Shoulder, u, {0, 0.f, 0}, {0, -0.05f, 0}, 0.075f, B_SPINE};
        o[n++] = {Arm, u, {0, -0.10f, 0}, {0, -sk.upperArm, 0}, 0.050f, u};
        o[n++] = {Arm, f, {0, 0, 0}, {0, -sk.foreArm - 0.10f, 0}, 0.042f, u};
        o[n++] = {Thigh, t, {0, -0.04f, 0}, {0, -sk.thigh, 0}, 0.080f, t};
        o[n++] = {Shin, s, {0, -0.03f, 0}, {0, -sk.shin - 0.05f, 0}, 0.058f, t};
    }
    return n;
}

// Closest the ray from o along d (unit) comes to the segment a-b: the distance, and how far along the ray that is.
inline float nearest(vec3 o, vec3 d, vec3 a, vec3 b, float& t) {
    const vec3 u = b - a, w = o - a;
    const float uu = glm::dot(u, u), ud = glm::dot(u, d), uw = glm::dot(u, w), dw = glm::dot(d, w), den = uu - ud * ud;
    float s = den > 1e-8f ? (uw - ud * dw) / den : 0.f;
    s = s < 0.f ? 0.f : s > 1.f ? 1.f : s;
    t = s * ud - dw;
    if (t < 0.f) { t = 0.f; s = uu > 1e-8f ? uw / uu : 0.f; s = s < 0.f ? 0.f : s > 1.f ? 1.f : s; }
    return glm::length(o + d * t - (a + u * s));
}

// The first part of this pose in the way of the ray. slack: how near a miss still counts (clothes, and thumbs on a screen);
// it is given to the body and limbs, hardly to the head.
inline bool cast(const Skeleton& sk, const BonePose& bp, vec3 o, vec3 d, float slack, Hit& h) {
    Limb l[16]; const int n = limbs(sk, l);
    float best = 1e9f, close = slack; int in = -1, by = -1; float tin = 0, tby = 0;
    for (int i = 0; i < n; i++) {
        const Xf& x = bp.b[l[i].bone]; float t;
        const float gap = nearest(o, d, x.p + x.q * l[i].a, x.p + x.q * l[i].b, t) - l[i].r;
        if (gap <= 0) {
            const float q = gap + l[i].r, enter = std::max(0.f, t - std::sqrt(std::max(0.f, l[i].r * l[i].r - q * q)));
            if (enter < best) { best = enter; in = i; tin = enter; }
        } else if (const float g = l[i].part <= Neck ? gap * 5.f : gap; g < close) { close = g; by = i; tby = t; }
    }
    const int i = in >= 0 ? in : by;
    if (i < 0) return false;
    h.dist = in >= 0 ? tin : tby; h.part = l[i].part; h.bone = l[i].bone;
    const vec3 p = o + d * h.dist;
    h.lever = p - bp.b[l[i].joint].p;
    h.impact.bind(int(h.bone),bp.b[h.bone].p,bp.b[h.bone].q,p,d);
    const bool left = h.bone >= B_CLAV_L && h.bone < B_CLAV_R || h.bone >= B_THIGH_L && h.bone < B_THIGH_R;
    const bool mid = h.bone < B_CLAV_L;
    if (mid) { const Xf& c = bp.b[h.bone]; float s = (glm::conjugate(c.q) * (p - c.p)).x / 0.15f; h.side = s < -1.f ? -1.f : s > 1.f ? 1.f : s; }
    else h.side = left ? 1.f : -1.f;
    return true;
}
} // namespace body_hit
