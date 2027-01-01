// A plane as a body in the physics world: the hull and wings it hits things with, wheels on springs (the cars' own suspension),
// floats that carry it on water. The flying itself is in flight.h.
#include "game/vehicle.h"
#include "world/aircraft.h"
#include "world/worldgen.h"
#include <Jolt/Physics/Collision/Shape/BoxShape.h>
#include <Jolt/Physics/Collision/Shape/StaticCompoundShape.h>
#include <Jolt/Physics/Collision/Shape/OffsetCenterOfMassShape.h>
#include <Jolt/Physics/Vehicle/WheeledVehicleController.h>
using namespace JPH;

namespace {
struct Part { vec3 c, h; };
struct Frame { float mass, mainZ, noseZ, track, wheel, cgY, cgZ; vec3 eye, door; std::vector<Part> parts; }; // as the models are built: y = 0 the ground, nose along +z
const Frame& frame(int k) {
    static const Frame F[4] = {
        {1050, -.16f, 2.90f, 2.60f, .24f, 1.15f, .25f, {.25f, 1.80f, .92f}, {1.75f, 0, .55f}, {{{0, 1.42f, 1.1f}, {.54f, .60f, 2.55f}}, {{0, 1.72f, -2.9f}, {.20f, .24f, 1.5f}}, {{0, 2.16f, .45f}, {5.45f, .09f, .70f}}, {{0, 1.74f, -3.85f}, {1.7f, .06f, .42f}}, {{0, 2.3f, -4.1f}, {.05f, .55f, .45f}}}},
        {4100, .98f, 3.46f, 4.30f, .38f, 1.50f, 1.25f, {.30f, 2.02f, 1.62f}, {-1.75f, 0, -2.1f}, {{{0, 1.68f, 1.1f}, {.66f, .66f, 3.2f}}, {{0, 1.92f, -3.8f}, {.32f, .32f, 1.8f}}, {{0, 1.42f, .25f}, {7.1f, .13f, .95f}}, {{2.15f, 1.72f, 1.0f}, {.46f, .46f, 1.6f}}, {{-2.15f, 1.72f, 1.0f}, {.46f, .46f, 1.6f}}, {{0, 2.05f, -4.9f}, {2.2f, .07f, .55f}}}},
        {1900, -1.f, 2.f, 2.56f, .25f, 1.45f, .45f, {.30f, 2.76f, 1.32f}, {2.35f, 0, .75f}, {{{0, 2.38f, 1.1f}, {.62f, .66f, 2.9f}}, {{0, 2.72f, -3.3f}, {.24f, .26f, 1.6f}}, {{0, 3.28f, .8f}, {6.6f, .10f, .78f}}, {{1.28f, .12f, .3f}, {.30f, .28f, 3.4f}}, {{-1.28f, .12f, .3f}, {.30f, .28f, 3.4f}}, {{0, 2.78f, -4.1f}, {2.f, .06f, .5f}}}},
        {6800, -.80f, 4.42f, 3.10f, .30f, 1.70f, -.35f, {.34f, 2.17f, 3.02f}, {1.95f, 0, 3.0f}, {{{0, 1.84f, .9f}, {.76f, .78f, 4.3f}}, {{0, 2.2f, -5.0f}, {.34f, .36f, 1.7f}}, {{0, 1.42f, -.6f}, {6.6f, .11f, 1.15f}}, {{0, 2.36f, -3.7f}, {1.65f, .38f, 1.0f}}, {{0, 3.3f, -5.6f}, {.08f, .85f, .9f}}, {{0, 4.12f, -6.6f}, {2.3f, .06f, .5f}}}}};
    static const Frame liner=[] {
        Frame a=F[aircraft::Jet]; a.mass=42500;
        a.mainZ*=2.2f;a.noseZ*=2.2f;a.track*=2.2f;a.wheel*=2.2f;
        a.cgY*=2.2f;a.cgZ*=2.2f;a.eye={.55f,4.62f,11.05f};a.door={3.4f,0,7.5f};
        for(auto& part:a.parts){part.c*=2.2f;part.h*=2.2f;}
        return a;
    }();
    return k==aircraft::Airliner?liner:F[k];
}
}

const VehicleDef& planeDef(int kind) {
    static const std::array<VehicleDef, aircraft::KINDS> D = [] { std::array<VehicleDef, aircraft::KINDS> a; for (int k = 0; k < aircraft::KINDS; k++) { auto& d = a[k]; const Frame& f = frame(k); const auto& s = aircraft::spec(k);
        d.id = "plane" + std::to_string(k); d.name = s.name; d.style = "plane"; d.plane = k; d.mass = f.mass; d.clearance = k==4?.99f:.45f; d.size = k==4?vec3(3.08f,4.4f,s.length):vec3(1.4f, 2.f, s.length); d.wheelRadius = f.wheel; d.wheelWidth = .16f; d.track = f.track; d.wheelbase = f.noseZ - f.mainZ;
        d.torque = 1; d.maxRpm = 3000; d.maxSteer = 0.95f; d.suspFreq = 1.75f; d.suspDamp = 0.62f; d.grip = 1.05f; d.antiRoll = 3.f; d.topSpeed = flight::model(k).top; d.locked = true; d.drive = "rwd"; d.gears = {1.f}; d.colors = {vec3(.9f)}; d.esc = false;
        d.comHeight = f.cgY; const vec3 o(0, d.size.y * .5f + d.clearance * .5f, (f.noseZ + f.mainZ) * .5f); d.eye = f.eye - o; d.seat = f.eye - o - vec3(0, .75f, .15f); d.lightBar = o; } return a; }();
    return D[std::clamp(kind, 0, 4)];
}
vec3 planeOrigin(int kind) { return planeDef(kind).lightBar; } // where the body's own middle lies in the model

RefConst<Shape> planeShape(int kind) {
    const Frame& f = frame(kind); const vec3 o = planeOrigin(kind); StaticCompoundShapeSettings all;
    for (auto& p : f.parts) all.AddShape(toJ(p.c - o), Quat::sIdentity(), new BoxShape(toJ(p.h), std::min({p.h.x, p.h.y, p.h.z, .05f}) * .9f));
    const RefConst<Shape> base = all.Create().Get(); const Vec3 want = toJ(vec3(0, f.cgY, f.cgZ) - o);
    return OffsetCenterOfMassShapeSettings(want - base->GetCenterOfMass(), base).Create().Get();
}

vec3 Vehicle::planeDoor(int side) const { const Frame& f = frame(def.plane); vec3 d = f.door; if (side) d.x = -d.x; return curPos + curRot * (d - planeOrigin(def.plane)); }

void Vehicle::flyStep(float dt) {
    auto& bi = phys.bodies(); const auto& M = flight::model(def.plane);
    if (wrecked) stick = {}; if (!occupied) { stick = {}; stick.brake = 1; }
    if (!bi.IsActive(body)) { air.power = 0; return; }
    const vec3 v = velocity(), up = curRot * vec3(0, 1, 0), nose = forward(); const float spd = glm::length(v);
    // ---- the wheels: swing for a second and a half, carries nothing until it is nearly down
    wheelsDownBy += clampf((gearDown || !M.wheelsUp ? 1.f : 0.f) - wheelsDownBy, -dt / 1.5f, dt / 1.5f); const bool wheelsOut = !M.floats && wheelsDownBy > 0.75f; if (constraint->GetEnabled() != wheelsOut) constraint->SetEnabled(wheelsOut);
    int down = 0; if (wheelsOut) for (int i = 0; i < 4; i++) down += constraint->GetWheel(i)->HasContact();
    // ---- floats
    float wet = 0; const float ground = heightUnder;
    if (ground < WATER_LEVEL + 0.2f) {
        const vec3 o = planeOrigin(def.plane); static const vec3 AT[4] = {{1.28f, -.2f, 2.6f}, {-1.28f, -.2f, 2.6f}, {1.28f, -.2f, -2.1f}, {-1.28f, -.2f, -2.1f}}; const bool f = M.floats;
        for (int i = 0; i < 4; i++) { const vec3 r = curRot * ((f ? AT[i] : vec3(AT[i].x * .5f, .75f, AT[i].z)) - o), p = curPos + r; const float deep = WATER_LEVEL + 0.05f * std::sin(p.x * .35f + p.z * .22f + (float)i + wave) - p.y; if (deep <= 0) continue;
            const vec3 pv = fromJ(bi.GetPointVelocity(body, toJR(p))); const float in = std::min(deep, f ? 0.75f : 1.4f); wet += 0.25f * saturate(deep / 0.3f);
            float lift = def.mass * (f ? 6.8f * in / 0.32f * 0.36f : (sinking > 0 ? 1.1f : 2.2f) * in) - pv.y * def.mass * (f ? 0.95f : 1.2f); // sits a third of a meter deep; anything else goes under, in its own time
            bi.AddForce(body, toJ(vec3(0, std::max(0.f, lift), 0)), toJR(p)); }
        wave += dt * 1.3f; if (wet > 0 && !f) sinking += dt;
        if (wet > 0) { const vec3 right = curRot * vec3(-1, 0, 0); const float along = glm::dot(v, nose), side = glm::dot(v, right), plan = saturate(std::fabs(along) / (M.vr * .45f)); // up on the step it runs light
            const float hold = f_drag(along, plan, M.floats); bi.AddForce(body, toJ((-nose * hold - right * clampf(side * 1.6f, -9.f, 9.f)) * (def.mass * wet)));
            vec3 w = glm::conjugate(curRot) * fromJ(bi.GetAngularVelocity(body)); const float turn = -(stick.yaw + stick.roll * (spd < M.vr * .5f ? 1.f : 0.f)) * (0.42f * saturate(std::fabs(along) * .4f + stick.power * .5f)); w.y += (clampf(turn, -.5f, .5f) - w.y) * saturate(1.8f * dt * wet); w.x -= w.x * saturate(1.2f * dt * wet); w.z -= w.z * saturate(1.6f * dt * wet); bi.SetAngularVelocity(body, toJ(curRot * w)); }
    }
    afloat = wet; grounded = down > 0 || wet > 0.05f;
    // ---- through the air
    const float high = curPos.y, over = std::max(0.f, high - std::max(ground, WATER_LEVEL)); flight::Stick in = stick; if (grounded && spd < 2.f) in.brake = 0;
    const auto o = flight::fly(M, air, in, curRot, v, grounded, high, over / aircraft::spec(def.plane).span, wrecked ? vec3(0) : gust, dt);
    vec3 push = o.acc; if (wrecked) push *= 0.3f;
    if (down) { push -= spd > 0.05f ? v / spd * std::min(0.22f + (offRoad ? 0.55f : 0.f), spd * 2.f) : vec3(0); if (stick.brake > .3f && spd < 3.f && stick.power < .05f && occupied && glm::dot(v, nose) > -2.6f && backing > .35f && pushed < 0) push -= nose * 1.6f; } // backs away from a wall
    backing = stick.brake > .3f && glm::dot(v, nose) < .6f && occupied ? backing + dt : 0.f;
    const bool tug = pushed >= 0 && down; if (tug) push = (nose * -pushed - vec3(v.x, 0, v.z)) * 3.f; // the tug has it: straight back, at its pace
    if (def.plane >= 0 && wheelsDownBy > .5f && !grounded && M.wheelsUp && spd > 1.f) push -= v * (0.10f * M.thrust / M.top * wheelsDownBy); // hanging in the wind
    bi.AddForce(body, toJ(push * def.mass));
    if (!wrecked && up.y == up.y) { vec3 w = glm::conjugate(curRot) * fromJ(bi.GetAngularVelocity(body)); w += (o.spin - w) * glm::clamp(o.bite * dt, vec3(0), vec3(1)); bi.SetAngularVelocity(body, toJ(curRot * w)); }
    // ---- wheels: the nose wheel goes with the rudder and, slowly, with the stick
    const float turn = clampf(stick.yaw + (spd < 16.f ? stick.roll : 0.f), -1.f, 1.f) * lerpf(1.f, 0.05f, saturate((spd - 3.f) / 24.f)); steerSmoothed += (turn - steerSmoothed) * expDecay(5.f, dt);
    pedal = tug ? 0.f : occupied ? (backing > .35f ? 0.f : stick.brake * .42f) : 1.f; braking = pedal > .02f; appliedThrottle = air.power; revsShown = 700.f + 2000.f * air.power; bite = 1.f; brakeTurn = .95f; tailLoose = 1.f; brakeFeel = 1.f; handbrakeOn = false; absWork = escWork = 0;
    auto* c = static_cast<WheeledVehicleController*>(constraint->GetController()); c->SetDriverInput(0, steerSmoothed, pedal, 0);
    turnProp = std::fmod(turnProp + dt * (air.power > .02f || occupied ? 9.f + 62.f * air.power : 0.f), 2 * PI);
}
