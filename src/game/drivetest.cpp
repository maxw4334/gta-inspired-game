// Debug (--drivetest): a flat test pad high above the map. Every car runs the same manoeuvres and the numbers are
// logged, so handling changes can be compared instead of guessed at.
#include "game/drivetest.h"
#include "game/vehicle.h"
#include <Jolt/Physics/Collision/Shape/BoxShape.h>
#include <Jolt/Physics/Body/BodyCreationSettings.h>
#include <memory>

namespace {
constexpr float DT = 1.f / 60.f, PAD_Y = 900.f;
struct Rig {
    Physics& phys; std::unique_ptr<Vehicle> v; vec3 start;
    Rig(Physics& p, const VehicleDef& d) : phys(p), start(0, PAD_Y, -1800.f) {
        v = std::make_unique<Vehicle>(p, d, start, 0.f, vec3(1));
        v->occupied = true; v->playerDriving = true;
        run(1.0f, {0, 0, 0, true});
    }
    void step(const VehicleInput& in) { v->setInput(in, DT); v->prePhysics(DT); phys.step(DT); v->postPhysics(); }
    void run(float t, const VehicleInput& in) { for (float s = 0; s < t; s += DT) step(in); }
    float rollDeg() const { return glm::degrees(std::asin(clampf((v->rotation() * vec3(1, 0, 0)).y, -1.f, 1.f))); }
    float pitchDeg() const { return glm::degrees(std::asin(clampf(v->forward().y, -1.f, 1.f))); }
    float slipDeg() const { // angle between where it points and where it goes
        vec3 vel = v->velocity(); vel.y = 0;
        if (glm::length(vel) < 1.f) return 0.f;
        return glm::degrees(std::atan2(glm::dot(vel, v->rotation() * vec3(1, 0, 0)), glm::dot(vel, v->forward())));
    }
    bool reach(float spd, float limit) { // full throttle up to a speed
        float t = 0;
        while (v->speed() < spd && t < limit) { step({1, 0, 0, false}); t += DT; }
        return v->speed() >= spd * 0.98f;
    }
    // Throttle that holds a speed.
    float hold(float spd) const { return clampf((spd - v->speed()) * 0.6f + 0.15f, 0.f, 1.f); }
};
}

void runDriveTest(Physics& phys, const VehicleLibrary& lib, const std::string& which) {
    using namespace JPH;
    BodyCreationSettings pad(new BoxShape(Vec3(3000.f, 5.f, 3000.f)), RVec3(0, PAD_Y - 5.f, 0), Quat::sIdentity(), EMotionType::Static, Layers::NON_MOVING);
    pad.mFriction = 1.f;
    BodyID padId = phys.bodies().CreateAndAddBody(pad, EActivation::DontActivate);
    for (auto& d : lib.defs) {
        if (which != "all" && which != d.id) continue;
        float t60 = -1, t100 = -1, squat = 0;
        float top;
        {
            Rig r(phys, d);
            float t = 0;
            for (; t < 45.f; t += DT) {
                r.step({1, 0, 0, false});
                if (t60 < 0 && r.v->speed() > 26.8f) t60 = t;
                if (t100 < 0 && r.v->speed() > 44.7f) t100 = t;
                if (getenv("BK_DRIVE_TRACE") && std::fmod(t, 0.5f) < DT * 0.99f) LOGI("DRIVE t=%.0f v %.1f gear %d rpm %.0f slide %.2f", t, r.v->speed(), r.v->gear(), r.v->rpm(), r.v->tireSlip());
                if (t < 3.f) squat = std::max(squat, r.pitchDeg());
            }
            top = r.v->speed();
        }
        float stop = 0, dive = 0;
        { Rig r(phys, d); r.reach(26.8f, 30); vec3 a = r.v->position(); float t = 0;
          while (r.v->speed() > 0.5f && t < 12.f) { r.step({0, 1, 0, false}); t += DT; if (getenv("BK_BRAKE_TRACE") && std::fmod(t, 0.2f) < DT * 0.99f) LOGI("DRIVE brake t=%.2f v %.1f gear %d rpm %.0f %s", t, r.v->speed(), r.v->gear(), r.v->rpm(), r.v->debugWheels().c_str()); dive = std::min(dive, r.pitchDeg()); }
          stop = glm::length(r.v->position() - a); }
        LOGI("DRIVE %-7s 0-60 %.1fs 0-100 %.1fs top %.0f mph | 60-0 %.0f m | squat %.1f dive %.1f deg", d.id.c_str(), t60, t100, top * 2.237f, stop, squat, dive);
        // full lock at several speeds: how hard it turns, how quickly it answers, how much it leans and slides
        for (float spd : {8.f, 15.f, 25.f, 38.f}) {
            Rig r(phys, d);
            if (!r.reach(spd, 40)) continue;
            float peak = 0, rise = -1, roll = 0, slip = 0, minUp = 1, yawSum = 0; int n = 0;
            std::vector<float> yaw;
            for (float t = 0; t < 3.5f; t += DT) {
                r.step({r.hold(spd), 0, 1, false});
                float y = std::fabs(r.v->yawRate()); yaw.push_back(y);
                peak = std::max(peak, y);
                roll = std::max(roll, std::fabs(r.rollDeg())); slip = std::max(slip, std::fabs(r.slipDeg()));
                minUp = std::min(minUp, (r.v->rotation() * vec3(0, 1, 0)).y);
                if (t > 2.f) { yawSum += y; n++; }
            }
            float steady = yawSum / std::max(n, 1);
            for (size_t i = 0; i < yaw.size() && rise < 0; i++) if (yaw[i] > steady * 0.7f) rise = i * DT;
            LOGI("DRIVE    turn %2.0f m/s: %.2f g, radius %3.0f m, answers in %.2fs, overshoot %.2f, roll %.1f slip %.0f deg, now %.0f m/s%s", spd, steady * r.v->speed() / 9.81f,
                 r.v->speed() / std::max(steady, 0.01f), rise, peak / std::max(steady, 0.01f), roll, slip, r.v->speed(), minUp < 0.5f ? "  ROLLED" : "");
        }
        { // swerve: left, right, straight. Does it settle?
            Rig r(phys, d); r.reach(28.f, 30);
            r.run(0.45f, {0.3f, 0, 1, false}); r.run(0.45f, {0.3f, 0, -1, false});
            float worst = 0, settle = 0;
            for (float t = 0; t < 3.f; t += DT) { r.step({0.3f, 0, 0, false}); worst = std::max(worst, std::fabs(r.slipDeg())); if (std::fabs(r.v->yawRate()) > 0.08f) settle = t; }
            vec3 p = r.v->position() - r.start;
            LOGI("DRIVE    swerve 28 m/s: sideways %.1f m, slide %.0f deg, settles in %.1fs, still %.0f m/s", std::fabs(p.x), worst, settle, r.v->speed());
        }
        { // handbrake turn, then power out
            Rig r(phys, d); r.reach(17.f, 30);
            float slip = 0, y0 = std::atan2(r.v->forward().x, r.v->forward().z), at = 0;
            for (float t = 0; t < 0.9f; t += DT) { r.step({0, 0, 1, true}); slip = std::max(slip, std::fabs(r.slipDeg())); }
            at = std::fabs(wrapAngle(std::atan2(r.v->forward().x, r.v->forward().z) - y0));
            float spd1 = r.v->speed(), rec = 0;
            for (float t = 0; t < 2.5f; t += DT) { r.step({0.7f, 0, 0, false}); if (std::fabs(r.slipDeg()) > 8.f) rec = t; slip = std::max(slip, std::fabs(r.slipDeg())); }
            LOGI("DRIVE    handbrake 17 m/s: turned %.0f deg in 0.9s, slide %.0f deg, %.0f m/s left, straight again after %.1fs", glm::degrees(at), slip, spd1, rec);
        }
        { // flat out in a turn from low speed: does the tail step out, and does it hold?
            Rig r(phys, d); r.reach(9.f, 20);
            float slip = 0, last = 0;
            for (float t = 0; t < 3.f; t += DT) { r.step({1, 0, 0.8f, false}); slip = std::max(slip, std::fabs(r.slipDeg())); last = r.slipDeg(); }
            LOGI("DRIVE    power turn: slide %.0f deg (%.0f at the end), %.0f m/s", slip, std::fabs(last), r.v->speed());
        }
        { // landing from 2 m
            Rig r(phys, d); r.reach(20.f, 30); r.v->place(r.v->position() + vec3(0, 2.f, 0), 0);
            phys.bodies().SetLinearVelocity(r.v->bodyId(), JPH::Vec3(0, 0, 20.f));
            float lo = 0, t = 0, calm = 0;
            for (; t < 3.f; t += DT) { r.step({0.3f, 0, 0, false}); lo = std::max(lo, std::fabs(r.pitchDeg())); if (std::fabs(r.v->velocity().y) > 0.15f) calm = t; }
            LOGI("DRIVE    2 m drop: pitch %.1f deg, calm after %.1fs", lo, calm);
        }
    }
    phys.bodies().RemoveBody(padId); phys.bodies().DestroyBody(padId);
}
