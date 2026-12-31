// Debug (--drivetest): a flat test pad high above the map. Every car runs the same manoeuvres and the numbers are
// logged, so handling changes can be compared instead of guessed at.
#include "game/drivetest.h"
#include "game/drive_metrics.h"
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
        if (const char* m = getenv("BK_MODS")) { int k[6] = {}; sscanf(m, "%d,%d,%d,%d,%d,%d", k, k + 1, k + 2, k + 3, k + 4, k + 5); CarMods c; c.profile = (uint8_t)k[5]; c.engine = (uint8_t)k[0]; c.turbo = (uint8_t)k[1]; c.brakes = (uint8_t)k[2]; c.tyres = (uint8_t)k[3]; c.springs = (uint8_t)k[4]; v->fit(c); } // garage parts
        if (const char* e = getenv("BK_ESC")) v->esc = atoi(e);
        if (const char* b = getenv("BK_RACE_BRAKES")) v->raceBrakes = (float)atof(b); // 0.56 in a race
        run(1.0f, {0, 0, 0, true});
    }
    void step(const VehicleInput& in) { v->setInput(in, DT); v->prePhysics(DT); phys.step(DT); v->postPhysics(); }
    void run(float t, const VehicleInput& in) { for (int i = 0; i < drive_metrics::steps(t, DT); ++i) step(in); }
    float rollDeg() const { return glm::degrees(std::asin(clampf((v->rotation() * vec3(1, 0, 0)).y, -1.f, 1.f))); }
    float pitchDeg() const { return glm::degrees(std::asin(clampf(v->forward().y, -1.f, 1.f))); }
    float slipDeg() const { // angle between where it points and where it goes
        vec3 vel = v->velocity(); vel.y = 0;
        if (glm::length(vel) < 1.f) return 0.f;
        return glm::degrees(std::atan2(glm::dot(vel, v->rotation() * vec3(1, 0, 0)), glm::dot(vel, v->forward())));
    }
    bool reach(float spd, float limit) { // full throttle up to a speed
        for (int i = 0; i < drive_metrics::steps(limit, DT) && v->speed() < spd; ++i)
            step({1, 0, 0, false});
        return v->speed() >= spd;
    }
    // Throttle that holds a speed.
    float hold(float spd) const { return clampf((spd - v->speed()) * 0.6f + 0.15f, 0.f, 1.f); }
};

// Racing-mode diagnostics: same physical car, fixed tick and measured entry
// speeds. Optional because the regular suite is also used for city builds.
void raceTrace(const char* id, const char* name, bool wet, int tick, Rig& r, const VehicleInput& input) {
    if (!getenv("BK_RACE_TRACE") || tick % 6) return;
    LOGI("RACE_TRACE %s %s %s %.2f speed=%.3f steer=%.3f throttle=%.3f brake=%.3f yaw=%.3f slip=%.3f rpm=%.0f gear=%d",
         id, name, wet ? "wet" : "dry", (tick + 1) * DT, r.v->speed(), input.steer,
         input.throttle, input.brake, r.v->yawRate(), r.slipDeg(), r.v->rpm(), r.v->gear());
}
void raceTests(Physics& phys, const VehicleDef& d) {
    for (bool wet : {false, true}) {
        // Same factor as a fully wet road in Game::update.
        const float grip = wet ? 0.83f : 1.f;
        for (float pedal : {0.35f, 0.65f, 1.f}) {
            Rig r(phys, d); r.v->gripScale = grip;
            if (!r.reach(26.8f, 40.f)) {
                LOGI("RACE %s %s brake %.2f SKIP: could not reach 60 mph", d.id.c_str(), wet ? "wet" : "dry", pedal);
                continue;
            }
            const float entry = r.v->speed();
            drive_metrics::Stop result(entry);
            vec3 prev = r.v->position();
            for (int i = 0; i < drive_metrics::steps(15.f, DT) && !result.done; ++i) {
                VehicleInput in{0, pedal, 0, false};
                r.step(in);
                vec3 pos = r.v->position(), vel = r.v->velocity();
                result.sample(DT, glm::length(vec2(vel.x, vel.z)), glm::length(vec2(pos.x-prev.x, pos.z-prev.z)));
                prev = pos;
                raceTrace(d.id.c_str(), pedal < 0.5f ? "brake35" : pedal < 0.9f ? "brake65" : "brake100", wet, i, r, in);
            }
            LOGI("RACE %s %s brake %.2f entry %.1f mph: %s %.2fs %.1fm",
                 d.id.c_str(), wet ? "wet" : "dry", pedal, entry * 2.237f,
                 result.done ? "STOP" : "TIMEOUT after", result.seconds, result.metres);
        }
        for (float steer : {0.25f, 0.5f, 1.f}) {
            Rig r(phys, d); r.v->gripScale = grip;
            if (!r.reach(25.f, 40.f)) {
                LOGI("RACE %s %s steer %.2f SKIP: could not reach 25 m/s", d.id.c_str(), wet ? "wet" : "dry", steer);
                continue;
            }
            float yaw = 0, slip = 0, speed = 0; int n = 0;
            const int ticks = drive_metrics::steps(3.f, DT);
            for (int i = 0; i < ticks; ++i) {
                VehicleInput in{r.hold(25.f), 0, steer, false};
                r.step(in);
                raceTrace(d.id.c_str(), steer < 0.4f ? "steer25" : steer < 0.9f ? "steer50" : "steer100", wet, i, r, in);
                slip = std::max(slip, std::fabs(r.slipDeg()));
                if (i >= ticks - drive_metrics::steps(1.f, DT)) {
                    yaw += std::fabs(r.v->yawRate()); speed += r.v->speed(); ++n;
                }
            }
            LOGI("RACE %s %s steer %.2f: mean yaw %.3f rad/s speed %.1f mph, peak slip %.1f deg",
                 d.id.c_str(), wet ? "wet" : "dry", steer, yaw / n, speed / n * 2.237f, slip);
        }
        { // Brake while turning, then release and straighten. Any instability
          // during the transition matters as much as straight-line braking.
            Rig r(phys, d); r.v->gripScale = grip;
            if (!r.reach(25.f, 40.f)) continue;
            float slip = 0, yaw = 0, exit = 0, minUp = 1;
            for (int i = 0; i < drive_metrics::steps(4.f, DT); ++i) {
                VehicleInput in = i < 30 ? VehicleInput{0, 0.65f, 0, false}
                                : i < 72 ? VehicleInput{0, 0.35f, 0.65f, false}
                                : i < 120 ? VehicleInput{0.55f, 0, 0.65f, false}
                                          : VehicleInput{0.55f, 0, 0, false};
                r.step(in);
                raceTrace(d.id.c_str(), "trail", wet, i, r, in);
                if (i == 119) exit = r.v->speed();
                slip = std::max(slip, std::fabs(r.slipDeg()));
                yaw = std::max(yaw, std::fabs(r.v->yawRate()));
                minUp = std::min(minUp, (r.v->rotation() * vec3(0, 1, 0)).y);
            }
            LOGI("RACE %s %s trail: exit %.1f mph peak yaw %.2f slip %.1f deg remaining yaw %.2f%s",
                 d.id.c_str(), wet ? "wet" : "dry", exit * 2.237f, yaw, slip, std::fabs(r.v->yawRate()),
                 minUp < 0.5f ? " ROLLED" : "");
        }
    }
}
}

void runDriveTest(Physics& phys, const VehicleLibrary& lib, const std::string& which) {
    using namespace JPH;
    BodyCreationSettings pad(new BoxShape(Vec3(3000.f, 5.f, 3000.f)), RVec3(0, PAD_Y - 5.f, 0), Quat::sIdentity(), EMotionType::Static, Layers::NON_MOVING);
    pad.mFriction = 1.f;
    BodyID padId = phys.bodies().CreateAndAddBody(pad, EActivation::DontActivate);
    for (auto& d : lib.defs) {
        if (which != "all" && which != d.id) continue;
        if (!getenv("BK_KERBSONLY")) {
        float t60 = -1, t100 = -1, squat = 0;
        float top;
        {
            Rig r(phys, d);
            for (int i = 0; i < drive_metrics::steps(45.f, DT); ++i) {
                r.step({1, 0, 0, false});
                const float t = (i + 1) * DT;
                if (t60 < 0 && r.v->speed() > 26.8f) t60 = t;
                if (t100 < 0 && r.v->speed() > 44.7f) t100 = t;
                if (getenv("BK_DRIVE_TRACE") && std::fmod(t, 0.5f) < DT * 0.99f) LOGI("DRIVE t=%.0f v %.1f gear %d rpm %.0f slide %.2f%s", t, r.v->speed(), r.v->gear(), r.v->rpm(), r.v->tireSlip(), r.v->debugWheels().c_str());
                if (t < 3.f) squat = std::max(squat, r.pitchDeg());
            }
            top = r.v->speed();
        }
        float stop = -1, dive = 0;
        {
            Rig r(phys, d);
            if (r.reach(26.8f, 30)) {
                drive_metrics::Stop result(r.v->speed());
                vec3 prev = r.v->position();
                for (int i = 0; i < drive_metrics::steps(12.f, DT) && !result.done; ++i) {
                    r.step({0, 1, 0, false});
                    vec3 pos = r.v->position(), vel = r.v->velocity();
                    result.sample(DT, glm::length(vec2(vel.x, vel.z)), glm::length(vec2(pos.x-prev.x, pos.z-prev.z)));
                    prev = pos;
                    if (getenv("BK_BRAKE_TRACE") && i % 12 == 0)
                        LOGI("DRIVE brake t=%.2f v %.1f gear %d rpm %.0f %s", (i + 1) * DT,
                             r.v->speed(), r.v->gear(), r.v->rpm(), r.v->debugWheels().c_str());
                    dive = std::min(dive, r.pitchDeg());
                }
                if (result.done) stop = result.metres;
            }
        } // -1 denotes unavailable/unfinished; never report a slower stop as 60-0.
        // Out of the brakes and back on it: slowed for a corner from speed, then floored. How soon it pulls, and how hard.
        for (float to : {8.f, 14.f, 20.f}) {
            Rig r(phys, d);
            if (!r.reach(std::min(40.f, d.topSpeed * 0.72f), 45)) continue;
            while (r.v->speed() > to) r.step({0, 1, 0, false});
            const float low = r.v->speed(); float bite = -1, t5 = -1, t10 = -1, least = low; int shifts = 0, was = r.v->gear();
            float before = low;
            for (int i = 0; i < drive_metrics::steps(9.f, DT) && t10 < 0; i++) {
                r.step({1, 0, 0, false});
                const float t = (i + 1) * DT, v = r.v->speed();
                least = std::min(least, v);
                if (bite < 0 && (v - before) / DT > 2.f) bite = t; // pulling at a fifth of a g
                before = v;
                if (t5 < 0 && v > low + 5.f) t5 = t;
                if (t10 < 0 && v > low + 10.f) t10 = t;
                shifts += r.v->gear() != was; was = r.v->gear();
                if (getenv("BK_EXIT_TRACE") && i % 6 == 0) LOGI("DRIVE exit t=%.2f v %.2f gear %d rpm %.0f slide %.2f", t, v, r.v->gear(), r.v->rpm(), r.v->tireSlip());
            }
            LOGI("DRIVE    exit %-7s braked to %2.0f mph: pulls after %.2fs, +11 mph in %.2fs, +22 mph in %.2fs, %d shifts", d.id.c_str(), low * 2.237f, bite, t5, t10, shifts);
        }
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
        { // fast stop; and drifts: begun with the handbrake or the throttle, held on the power, let go of
            Rig b(phys, d); float far_ = -1, took = 0; if (b.reach(44.7f, 60)) { far_ = 0; while (b.v->speed() > 8.94f && took < 9) { const vec3 p = b.v->position(); b.step({0, 1, 0, false}); far_ += glm::length(b.v->position() - p); took += DT; } }
            LOGI("DRIVE    brakes 100 to 20 mph: %.0f m in %.1fs", far_, took);
            for (int how = 0; how < 3; how++) {
                Rig r(phys, d); r.reach(how == 2 ? 13.f : 18.f, 30); const float in = r.v->speed();
                if (how < 2) for (float t = 0; t < 0.40f; t += DT) r.step({0.5f, 0, 0.8f, true});
                float lo = 99, hi = 0, sum = 0; int n = 0; const float hands = how == 1 ? -0.35f : how == 2 ? 0.85f : 0.45f;
                for (float t = 0; t < 4.f; t += DT) { r.step({1, 0, how == 2 && t > 1.2f ? 0.4f : hands, false}); if (t > 1.2f && t < 3.6f) { const float s = std::fabs(r.slipDeg()); lo = std::min(lo, s); hi = std::max(hi, s); sum += s; n++; } }
                const float v1 = r.v->speed(); float out = 0; for (float t = 0; t < 2.f; t += DT) { r.step({0, 0, 0, false}); if (std::fabs(r.slipDeg()) > 5.f) out = t; }
                LOGI("DRIVE    drift %-22s %.0f mph in: holds %.0f deg (%.0f to %.0f), %.0f mph, straight %.1fs after", how == 0 ? "handbrake, steered in" : how == 1 ? "handbrake, countersteer" : "power", in * 2.237f, sum / std::max(1, n), lo, hi, v1 * 2.237f, out);
            }
        }
        for (float wet : {1.f, 0.7f}) { // does it do as it is told: floored round a corner, then floored with the wheel hard over the other way, then straight on
            Rig r(phys, d); r.v->gripScale = wet; r.reach(7.f, 20); auto yaw = [&] { return std::atan2(r.v->forward().x, r.v->forward().z); };
            for (float t = 0; t < 1.4f; t += DT) { r.v->gripScale = wet; r.step({1, 0, 0.9f, false}); }
            const float v0 = r.v->speed(); float answer = -1, y = yaw(), turned = 0, slid = 0; for (float t = 0; t < 2.5f; t += DT) { r.v->gripScale = wet; r.step({1, 0, -1.f, false}); const float w = r.v->yawRate(); if (answer < 0 && w > 0.15f) answer = t; const float n = yaw(); turned += wrapAngle(n - y); y = n; if (t < 1.f) slid = std::max(slid, std::fabs(r.slipDeg())); }
            const float v1 = r.v->speed(); for (float t = 0; t < 3.f; t += DT) { r.v->gripScale = wet; r.step({1, 0, 0, false}); }
            LOGI("DRIVE    obeys %s: other way after %.2fs, %.0f deg in 2.5s, slide %.0f, %.0f -> %.0f -> %.0f mph%s", wet < 1 ? "wet" : "dry", answer, glm::degrees(turned), slid, v0 * 2.237f, v1 * 2.237f, r.v->speed() * 2.237f, answer < 0 || answer > 0.8f || turned < 0.5f ? "  DOES NOT OBEY" : "");
        }
        { // flat out in a turn from low speed: does the tail step out, and does it hold?
            Rig r(phys, d); r.reach(9.f, 20);
            float slip = 0, last = 0;
            for (float t = 0; t < 3.f; t += DT) { r.step({1, 0, 0.8f, false}); slip = std::max(slip, std::fabs(r.slipDeg())); last = r.slipDeg(); }
            LOGI("DRIVE    power turn: slide %.0f deg (%.0f at the end), %.0f m/s", slip, std::fabs(last), r.v->speed());
        }
        for (float wet : {1.f, 0.6f}) { // pulled hard into a bend at speed, then flat out half way round: who catches it, and what does that cost?
            Rig r(phys, d); if (!r.reach(24.f, 40)) continue;
            r.v->gripScale = wet; float slip = 0, work = 0, lock = 0, spin = 0; const vec3 f0 = r.v->forward(); int n = 0;
            for (float t = 0; t < 3.f; t += DT, n++) { r.step({t < 0.5f ? 0.f : 1.f, 0, 1.f, false}); slip = std::max(slip, std::fabs(r.slipDeg())); work += r.v->escWork; lock += r.v->centreLock; spin = std::max(spin, r.v->tireSlip()); }
            LOGI("DRIVE    bend %s: slide %.0f deg, turned %.0f deg, %.0f m/s left, stability control %.0f%%, axles coupled %.0f%%, tyres %.2f", wet < 1 ? "wet" : "dry", slip, glm::degrees(std::acos(clampf(glm::dot(f0, r.v->forward()), -1.f, 1.f))), r.v->speed(), work / n * 100, lock / n * 100, spin);
        }
        { // which wheels are driven shows here: a steady bend, then flat out, then off the pedal; and pulling away in the wet
            float bend[3] = {}, slide = 0, go = 0;
            for (int k = 0; k < 2; k++) {
                Rig r(phys, d); r.reach(14.f, 30); const float hold = 0.35f;
                auto curve = [&] { return std::fabs(fromJ(phys.bodies().GetAngularVelocity(r.v->bodyId())).y) * r.v->speed(); }; // sideways pull, so that gaining speed does not count as running wide
                for (float t = 0; t < 1.2f; t += DT) r.step({hold, 0, 0.8f, false});
                bend[0] = curve(); int n = 0; float sum = 0;
                for (float t = 0; t < 0.9f; t += DT) { r.step({k ? 0.f : 1.f, 0, 0.8f, false}); if (t > 0.3f) { sum += curve(); n++; } if (!k) slide = std::max(slide, std::fabs(r.slipDeg())); }
                bend[1 + k] = sum / n / bend[0] * 100;
            }
            { Rig r(phys, d); r.v->gripScale = 0.55f; while (r.v->speed() < 13.4f && go < 20.f) { r.step({1, 0, 0, false}); go += DT; } }
            LOGI("DRIVE    layout %-9s %s%s: bend keeps %.0f%% under power (slide %.0f deg), %.0f%% off it; 0-30 in the wet %.1fs", d.id.c_str(), d.drive.c_str(), d.locked ? " 4x4" : "", bend[1], slide, bend[2], go);
        }
        { // landing from 2 m
            Rig r(phys, d); r.reach(20.f, 30); r.v->place(r.v->position() + vec3(0, 2.f, 0), 0);
            phys.bodies().SetLinearVelocity(r.v->bodyId(), JPH::Vec3(0, 0, 20.f));
            float lo = 0, t = 0, calm = 0;
            for (; t < 3.f; t += DT) { r.step({0.3f, 0, 0, false}); lo = std::max(lo, std::fabs(r.pitchDeg())); if (std::fabs(r.v->velocity().y) > 0.15f) calm = t; }
            LOGI("DRIVE    2 m drop: pitch %.1f deg, calm after %.1fs", lo, calm);
        }
        // A street corner: hard on the brakes from 100 km/h and more down to the entry speed, some brake kept on while turning in,
        // then round a quarter turn. How much road does it use on the way out (metres past the point of turning in)?
        for (float in : {14.f, 18.f, 22.f}) {
            Rig r(phys, d); r.v->raceBrakes = 0.56f;
            if (!r.reach(32.f, 40)) continue;
            while (r.v->speed() > in) r.step({0, 1, 0, false});
            vec3 p0 = r.v->position(), f0 = r.v->forward(); float t = 0, t15 = -1, turned = 0, slip = 0;
            for (; t < 5.f && turned < 85.f; t += DT) {
                r.step({t > 0.45f ? 0.35f : 0.f, t < 0.45f ? 0.4f : 0.f, 1, false});
                turned = glm::degrees(std::acos(clampf(glm::dot(f0, r.v->forward()), -1.f, 1.f))); slip = std::max(slip, std::fabs(r.slipDeg()));
                if (t15 < 0 && turned > 15.f) t15 = t;
            }
            LOGI("DRIVE    corner %2.0f mph: 15 deg after %.2fs, round in %.2fs, uses %.0f m, slide %.0f deg, out at %.0f mph", in * 2.237f, t15, t, glm::dot(r.v->position() - p0, f0), slip, r.v->speed() * 2.237f);
        }
        for (float in : {15.f, 22.f, 30.f}) { // clipping a kerb while turning: does it stay on its wheels?
            Rig r(phys, d); if (!r.reach(in, 40)) continue;
            vec3 at = r.v->position() + r.v->forward() * (in * 0.55f);
            JPH::BodyCreationSettings k(new JPH::BoxShape(JPH::Vec3(9.f, 0.09f, 1.2f)), JPH::RVec3(at.x, PAD_Y + 0.09f, at.z), toJ(glm::angleAxis(0.75f, vec3(0, 1, 0))), JPH::EMotionType::Static, Layers::NON_MOVING);
            JPH::BodyID kerb = phys.bodies().CreateAndAddBody(k, JPH::EActivation::DontActivate);
            float lean = 0, knock = 0; for (float t = 0; t < 2.5f; t += DT) { r.step({0.2f, 0, t < 1.f ? 1.f : 0.f, false}); knock = std::max(knock, r.v->lastImpact); lean = std::max(lean, glm::degrees(std::acos(clampf((r.v->rotation() * vec3(0, 1, 0)).y, -1.f, 1.f)))); }
            phys.bodies().RemoveBody(kerb); phys.bodies().DestroyBody(kerb);
            LOGI("DRIVE    kerb %2.0f mph: leans %.0f deg, knock %.0f g%s", in * 2.237f, lean, knock, lean > 60.f ? "  ROLLED" : "");
        }
        for (float in : {6.f, 10.f, 15.f, 24.f}) { // straight up onto a pavement: how far does the nose jump?
            float nose = 0, air = 0, hop = 0;
            for (float throttle : {0.f, 1.f}) {
                Rig r(phys, d); if (!r.reach(in, 40)) continue;
                vec3 at = r.v->position() + r.v->forward() * (in * 0.5f + 12.f + d.size.z * 0.5f);
                JPH::BodyCreationSettings k(new JPH::BoxShape(JPH::Vec3(9.f, 0.09f, 12.f)), JPH::RVec3(at.x, PAD_Y + 0.09f, at.z), Quat::sIdentity(), JPH::EMotionType::Static, Layers::NON_MOVING);
                JPH::BodyID kerb = phys.bodies().CreateAndAddBody(k, JPH::EActivation::DontActivate);
                const float y0 = r.v->position().y; float off = 0;
                for (float t = 0; t < 2.f; t += DT) { r.step({throttle, 0, 0, false}); nose = std::max(nose, r.pitchDeg()); hop = std::max(hop, r.v->position().y - y0 - 0.18f); off += r.v->wheel(0).contact || r.v->wheel(1).contact ? 0.f : DT; }
                air = std::max(air, off);
                phys.bodies().RemoveBody(kerb); phys.bodies().DestroyBody(kerb);
            }
            LOGI("DRIVE    kerb head on %2.0f mph: nose up %.1f deg, front wheels in the air %.2fs, body hops %.2f m", in * 2.237f, nose, air, hop);
        }
        } // kerbsOnly
        // One side up onto a sidewalk and off again, at shallow and steep angles, straight, steering into it and steering away.
        for (float in : {10.f, 17.f, 25.f}) {
            float worst = 0, long2 = 0, wSlant = 0, wSteer = 0, sum = 0, sum2 = 0; int runs = 0;
            for (float slant : {0.1f, 0.3f, 0.6f}) for (float steer : {-1.f, 0.f, 1.f}) for (float wide : {0.9f, 10.f}) {
                Rig r(phys, d); if (!r.reach(in, 40)) continue;
                const quat q = glm::angleAxis(slant, vec3(0, 1, 0)); vec3 at = r.v->position() + r.v->forward() * (in * 0.5f) + q * vec3(wide, 0, 12.f); // its near edge crosses the path half a second ahead
                JPH::BodyCreationSettings k(new JPH::BoxShape(JPH::Vec3(wide, 0.075f, 30.f)), JPH::RVec3(at.x, PAD_Y + 0.075f, at.z), toJ(q), JPH::EMotionType::Static, Layers::NON_MOVING);
                JPH::BodyID walk = phys.bodies().CreateAndAddBody(k, JPH::EActivation::DontActivate);
                float lean = 0, air = 0;
                for (float t = 0; t < 2.5f; t += DT) {
                    r.step({0.3f, 0, t > 0.35f && t < 1.35f ? steer : 0.f, false}); air += r.v->wheelsDown() <= 2 ? DT : 0;
                    lean = std::max(lean, glm::degrees(std::acos(clampf((r.v->rotation() * vec3(0, 1, 0)).y, -1.f, 1.f))));
                }
                phys.bodies().RemoveBody(walk); phys.bodies().DestroyBody(walk);
                if (lean > worst) { worst = lean; wSlant = slant; wSteer = steer; }
                long2 = std::max(long2, air); sum += lean; sum2 += air; runs++;
            }
            LOGI("DRIVE    sidewalk %2.0f mph: leans %.0f deg at worst (%.0f deg to it, steering %.0f), %.1f on average; on two wheels for %.2fs at most, %.2fs on average", in * 2.237f, worst, glm::degrees(wSlant), wSteer, sum / std::max(runs, 1), long2, sum2 / std::max(runs, 1));
        }
        if (getenv("BK_RACE_TEST")) raceTests(phys, d);
    }
    phys.bodies().RemoveBody(padId); phys.bodies().DestroyBody(padId);
}
