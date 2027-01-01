#pragma once
// How the planes fly: easygoing, but by the rules. Lift grows with the square of the airspeed and with the angle the wing meets
// the air at, up to a stall that lets go gently. The stick asks for a pull and a rate of roll; the nose is swung there, and the
// path follows from the forces. Nothing here knows about the game or the physics library (tests/flight.cpp).
#include "core/common.h"
#include <algorithm>

namespace flight {
constexpr float G = 9.81f;
struct Model { float vr, top, thrust, fade, roll, pull, yaw, stall, quick, spool; bool wheelsUp, floats; };
// vr: lifts off (m/s). thrust: m/s2 standing still. fade: share of it gone at top speed. roll, yaw: rad/s. pull: most g. stall: rad.
// quick: how fast the controls bite. spool: how fast the engine answers.
inline const Model& model(int kind) {
    static const Model M[5] = {
        {25.f,  62.f, 4.8f, .45f, 1.75f, 3.8f, .55f, .30f, 6.0f, 1.8f, false, false},  // light and nimble
        {36.f,  86.f, 5.0f, .40f, 1.05f, 3.0f, .36f, .27f, 3.4f, 1.1f, true,  false},  // heavy: leans in late, and holds what it has
        {26.f,  58.f, 4.9f, .45f, 1.25f, 3.0f, .48f, .32f, 4.2f, 1.4f, false, true},
        {46.f, 128.f, 8.5f, .15f, 2.30f, 6.0f, .34f, .25f, 5.5f, 0.7f, true,  false},
        {71.f, 176.f, 3.65f,.18f,.56f,2.3f,.17f,.24f,1.8f,.38f,true,false}};
    return M[std::clamp(kind, 0, 4)];
}
struct Stick { float pitch = 0, roll = 0, yaw = 0, power = 0, brake = 0; }; // + = nose up, right wing down, nose right
struct State { float power = 0, aoa = 0, slip = 0, stall = 0, load = 1, air = 0; };
struct Out { vec3 acc{0}, spin{0}, bite{0}; }; // m/s2 without gravity; the turning wanted, in the plane's own axes; how hard it is brought there (1/s)

inline float bank(quat q) { const vec3 r = q * vec3(-1, 0, 0), u = q * vec3(0, 1, 0); return std::atan2(-r.y, u.y); } // + = right wing down

// ground: wheels or floats are carrying it. low: height over the ground in wingspans.
inline Out fly(const Model& m, State& s, const Stick& in, quat rot, vec3 vel, bool ground, float high, float low, vec3 wind, float dt) {
    Out o; const vec3 right = rot * vec3(-1, 0, 0), up = rot * vec3(0, 1, 0), nose = rot * vec3(0, 0, 1);
    const vec3 va = vel - (ground ? vec3(0) : wind); const float V = glm::length(va), k = (V / m.vr) * (V / m.vr);
    s.power += (saturate(in.power) - s.power) * expDecay(m.spool, dt); s.air = V;
    const float thin = 1.f - 0.9f * saturate((high - 650.f) / 450.f); // the ceiling: the engine runs out of breath
    o.acc = nose * (m.thrust * s.power * std::max(0.f, 1.f - m.fade * V / m.top) * thin);
    if (V < 0.5f) { s.aoa = s.slip = s.stall = 0; s.load = 0; return o; }
    const vec3 dir = va / V; const float vf = glm::dot(va, nose), vu = glm::dot(va, up), vs = glm::dot(va, right);
    s.aoa = std::atan2(-vu, std::max(vf, 0.5f)); s.slip = std::atan2(vs, std::max(vf, 0.5f));
    constexpr float SET = 0.052f, RISE = 0.21f; // the wing sits 3 degrees up on the body; 12 more carry the weight at vr
    auto lift = [&](float a) { const float b = clampf(a, -0.20f, m.stall); float c = (b + SET) / RISE; if (a > m.stall) c *= lerpf(1.f, 0.55f, smoothstepf(0.f, 0.30f, a - m.stall)); if (a < -0.20f) c *= lerpf(1.f, 0.4f, smoothstepf(0.f, 0.3f, -0.20f - a)); return c; };
    const float with = saturate(vf / V), cl = lift(s.aoa) * with; s.stall = saturate((s.aoa - m.stall * 0.92f) / 0.10f) * saturate(k * 3.f) * (ground ? 0.f : 1.f);
    const vec3 across = up - dir * glm::dot(up, dir); const float al = glm::length(across);
    s.load = clampf(k * cl * (1.f + 0.14f * (1.f - saturate(low))), -m.pull * 0.6f, m.pull * 1.05f);
    if (al > 1e-3f) o.acc += across / al * (G * s.load);
    // what the air holds back: shape, lift, a wing past its best, the brakes; and the flat of the body when it slides
    const float shape = m.thrust * (1.f - m.fade) * (V / m.top) * (V / m.top);
    o.acc -= dir * (shape + 0.055f * G * std::min(k * cl * cl, 12.f) + 0.7f * G * std::min(k, 3.f) * s.stall * 0.35f + in.brake * std::min(4.5f, 1.1f * k + 0.4f) * (ground ? 0.4f : 1.f));
    o.acc -= right * (G * clampf(1.4f * k * std::sin(s.slip), -2.5f, 2.5f));

    // ---- the controls
    const float hold = saturate(k * 1.25f), lean = bank(rot), climb = std::asin(clampf(dir.y, -1.f, 1.f));
    if (ground && k < 1.25f) { // rolling: the nose comes up when he pulls and there is air enough over the tail
        const float want = in.pitch > 0.05f ? in.pitch * 0.19f : in.pitch < -0.05f ? -0.02f : 0.f, pitch = std::asin(clampf(nose.y, -1.f, 1.f)), up_ = saturate((k - 0.45f) * 2.2f);
        o.spin = vec3(-clampf((want - pitch) * 2.6f, -0.5f, 0.5f), 0, clampf(-lean * 2.f, -0.5f, 0.5f)); o.bite = vec3((in.pitch > 0.05f ? 5.f : 1.5f) * up_, 0, 2.f * up_); return o;
    }
    // Hands off, it carries its own weight, straightens the climb out and lets the wings come back to level, all without hurry.
    const float level = up.y > 0 ? std::min(1.f / std::max(up.y, 0.3f), 2.4f) * smoothstepf(0.f, 0.35f, up.y) : 0.f, idle = 1.f - saturate(std::fabs(in.pitch) * 4.f);
    float want = std::cos(climb) * level * (std::fabs(lean) > 1.35f ? 0.8f : 1.f) - climb * 0.9f * idle * smoothstepf(0.9f, 1.4f, k);
    want += in.pitch > 0 ? in.pitch * (m.pull - 1.f) : in.pitch * (0.45f * m.pull + 0.4f);
    want = clampf(want, -0.6f * m.pull, m.pull);
    const float aim = clampf(want / std::max(k, 0.05f) * RISE - SET, -0.17f, m.stall * (0.93f + 0.22f * smoothstepf(0.90f, 1.f, in.pitch))); // only a stick held right back goes over the edge
    const vec3 a = o.acc + vec3(0, -G, 0); vec3 path = glm::cross(va, a) / std::max(V * V, m.vr * m.vr * 0.2f); // the way the path itself bends: the nose goes with it
    if (const float l = glm::length(path); l > 2.2f) path *= 2.2f / l;
    const vec3 own = glm::conjugate(rot) * path;
    float roll = in.roll * m.roll * (1.f - 0.5f * s.stall); if (std::fabs(in.roll) < 0.06f && std::fabs(lean) < 1.45f) roll = clampf(-lean * 0.45f, -0.30f, 0.30f);
    if (s.stall > 0) roll += s.stall * 0.22f * std::sin(V * 1.7f + high * 0.6f); // and a wing dips
    o.spin = vec3(own.x - clampf((aim - s.aoa) * 3.4f, -1.5f, 1.5f), own.y - in.yaw * m.yaw - clampf(s.slip * 2.4f, -1.2f, 1.2f) * (1.f - 0.7f * std::fabs(in.yaw)), own.z + roll);
    o.bite = vec3(m.quick * hold, m.quick * 0.8f * hold, m.quick * hold);
    return o;
}
}
