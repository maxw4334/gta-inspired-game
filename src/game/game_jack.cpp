// Taking a car with somebody in it. What the driver does about it is decided in street_rules.h (street::Intent); this is how it
// looks: hauled out by the shoulders, shoved out of the far door, out with their hands up, or hanging on to the car as it goes.
#include "game/game.h"
#include "game/pace.h"
#include <algorithm>

namespace {
constexpr float GRAB = 0.36f, HOLD = 0.62f, PULL = 0.50f; // seconds after getting to the door: reaches in, has them, and how long the heave takes
bool trace() { static const bool t = getenv("BK_JACK") != nullptr; return t; }
}

// Somebody drives it, and the player stands at the passenger's door with room to open it.
bool Game::farDoor(const Vehicle& v) const {
    bool driver = false; for (auto& e : vehicles) if (e.v.get() == &v && e.ai && e.ai->enabled && e.seats < 2) driver = true;
    const vec3 l = glm::conjugate(v.rotation()) * (player.position() - v.position()); if (!driver || l.x > -v.def.size.x * 0.4f) return false;
    const vec3 r = v.rotation() * vec3(-1, 0, 0), from = v.position() + r * (v.def.size.x * 0.5f + 0.05f);
    return !const_cast<Physics&>(physics).castRay(from, r, 0.95f, false, v.bodyId()).hit;
}

// They have just been put in their seat, on their way out: how, and when.
void Game::jackOut(Vehicle& v, Ped& d) {
    using street::Intent; const float Q = pace::SEAT, at = transfer.walk;
    if (static const char* e = getenv("BK_JACK"); e && *e) jack.intent = *e == 'c' ? Intent::Clinging : *e == 'f' ? Intent::Fight : *e == 's' ? Intent::Surrender : Intent::Flee; // debug
    const bool shove = transfer.side == 1, yields = jack.intent == Intent::Surrender; jack.side = 0; if (!shove) jack.side = transfer.side;
    const float q = yields ? 0.95f : PULL * Q / 0.82f;   // the exit's own clock: STAND is the heave
    SeatTransfer& t = d.transfer; const vec3 feet(d.pos.x, transfer.path[0].y, d.pos.z);
    t = SeatTransfer::make(v, 0, feet, d.yaw, false, q); if (!shove) t = SeatTransfer::make(v, transfer.side, feet, d.yaw, false, q);
    if (!shove && transfer.side == 1) t.slideOver(vec3(0), 0);
    t.pulled = yields ? 2 : 1;
    t.hold = std::max(0.f, at + (shove ? 0.98f : yields ? 0.30f : HOLD) * Q - 0.32f * q);
    t.remaining = t.duration += t.hold;
    t.threshold -= v.forward() * (yields ? 0.95f : 0.45f);
    d.pos = vec3(t.threshold.x, d.pos.y, t.threshold.z); d.yields = yields;
    jackCar = &v; jackDoor = shove;
    if (trace()) LOGI("jack %.2f: %s, intent %d, side %d, out at %.2f of %.2f", gameTime, v.def.id.c_str(), (int)jack.intent, transfer.side, t.hold + 0.32f * q, transfer.duration);
}

void Game::letGoOfCar(Ped& d, vec3 v, const char* why) {
    if (trace()) LOGI("jack %.2f: lets go, %s, at %.1f m/s", gameTime, why, glm::length(v));
    { auto b = std::make_shared<BonePose>(); mat4 root; peds.bones(d, *b, root); d.limp = b; d.hang = root; d.hung = false; } // falls from the way they hung there
    d.vel = v; peds.topple(d, vec3(0)); d.kick = vec3(v.z, 0, -v.x) * 0.02f + vec3(0, 0.4f, 0); d.stayDown = 2.f + glm::length(v) * 0.15f;
    d.health = std::max(8.f, d.health - glm::length(v) * 2.2f); d.threat = current ? current->position() : d.pos; jack.intent = street::Intent::Flee;
    peds.alarm(d.pos, 22.f); if (audioOk) audio.play(Sfx::Fall, d.pos, 1.f);
}

void Game::updateJack(float dt) {
    if (static const char* e = getenv("BK_JACKAT"); e) { // debug: "seconds,side,throttle": stops the nearest car with a driver, stands at that door and takes it
        static float at = 2, side = 0, gas = 0; static int step = 0; static Vehicle* car = nullptr; static bool got = false; if (!got) { got = true; sscanf(e, "%f,%f,%f", &at, &side, &gas); }
        if (step == 0 && gameTime > at && !current) {
            float bd = 90.f; for (auto& q : vehicles) if (q.ai && q.ai->enabled && q.ai->edge >= 0 && !q.police && !q.mission && q.v->def.size.z < 5.4f) if (const float l = glm::length(q.v->position() - player.position()); l < bd) { bd = l; car = q.v.get(); }
            if (car) { for (auto& q : vehicles) if (q.v.get() == car) q.ai->hold = 99; step = 1; }
        }
        bool there = false; for (auto& q : vehicles) there |= q.v.get() == car; if (!there) car = nullptr;
        if (step == 1 && car && car->speed() < 0.2f) { const vec3 p = car->doorPosition((int)side) + car->rotation() * vec3(side > 0.5f ? -0.5f : 0.5f, 0, -0.2f); const RayHit g = physics.castRay(p + vec3(0, 1.5f, 0), vec3(0, -1, 0), 6.f, true);
            player.teleport(g.hit ? g.point + vec3(0, 0.05f, 0) : p, std::atan2(-(p - car->position()).x, -(p - car->position()).z)); step = 2; LOGI("jackbot: at the door, t %.2f, side free %d", gameTime, doorSide(*car)); }
        else if (step == 2 && getenv("BK_JACK") && *getenv("BK_JACK") == 'g') { // told to get out at gunpoint, from three metres
            player.teleport(player.position() + car->rotation() * vec3(2.6f, 0, 0), player.yaw); step = 9;
            for (auto& q : vehicles) if (q.v.get() == car) { driverOut(q, false); Ped& d = peds.peds.back(); d.threat = player.position(); d.yields = d.transfer.remaining > 0; exitCar = car; break; }
        }
        else if (step == 2) { input->a.enterExitPressed = true; step = 3; }
        else if (step == 3 && transfer.remaining <= 0) { input->a.throttle = gas; if (gas < 0) { input->a.throttle = 0; } }
    }
    // whoever was told to get out at gunpoint opens the door for themselves
    for (auto& o : leaving) {
        Ped* p = peds.find(o.ped); Vehicle* v = nullptr; for (auto& e : vehicles) if (e.v.get() == o.car) v = o.car;
        o.done = !v || v == current || !p || p->transfer.remaining <= 0; if (v && v != current) v->openDoor(o.side, !o.done && p->transfer.doorWanted());
    }
    leaving.erase(std::remove_if(leaving.begin(), leaving.end(), [](const Leaving& l) { return l.done; }), leaving.end());

    using street::Intent; transfer.grabK = 0; transfer.tug = 0;
    Ped* d = jack.driver ? peds.find(jack.driver) : nullptr;
    if (!d || !current || current != jackCar) {
        for (auto& p : peds.peds) if (p.hung) { p.hung = false; if (p.state == Ped::Flee && p.alive()) peds.topple(p, p.vel * 0.6f); } // the car is gone, or he got out of it
        if (jackDoor && current && current == jackCar) current->openDoor(0, false);
        jackCar = nullptr; jackDoor = false; return;
    }
    Vehicle& v = *current; const float sx = jack.side ? -1.f : 1.f; const vec3 out = v.rotation() * vec3(sx, 0, 0), fwd = v.forward();
    const auto& door = v.def.nearSource->door[jack.side & 1];
    SeatTransfer& t = d->transfer;
    if (jackDoor) v.openDoor(0, t.remaining > 0 ? t.doorWanted() : jack.intent == Intent::Clinging && transfer.remaining > 0);
    if (t.remaining > 0 && d->state == Ped::Flee) { // ---- still on the way out
        const float Q = pace::SEAT, now = transfer.duration - transfer.remaining - transfer.walk, from = jackDoor ? 0.85f * Q : GRAB * Q, has = t.hold + 0.32f * t.quick - transfer.walk, end = has + PULL * Q;
        if (t.pulled == 1 && transfer.remaining > 0) {
            transfer.grabK = smoothstepf(from, std::max(from + 0.1f, has), now) * (1 - smoothstepf(end - 0.06f, end + 0.14f, now));
            transfer.tug = jackDoor ? 0.f : 0.42f * smoothstepf(has, end, now) * (1 - smoothstepf(end, end + 0.25f, now)); // his weight goes into it
            BonePose b; mat4 root; HumanPose up; t.solve(b, root, up, d->outfit.female);
            for (int i = 0; i < 2; i++) transfer.grab[i] = vec3(root * vec4(b.b[i ? B_UARM_L : B_UARM_R].p + vec3(0, 0.02f, 0.05f), 1)); // face to face: his left on their right
            if (now >= has && now - dt < has) { input->rumble(0.35f, 0.5f, 160); if (audioOk) audio.play(Sfx::Punch, t.seat, 0.45f, 0.7f); if (!d->told) { d->told = true; static const char* CRY[] = {"Hey! What are you doing!", "My car!", "Get off me!"}; say("Driver", CRY[d->id % 3], d->pos, 1.8f); } }
        }
        if (t.pulled == 1 && t.remaining <= (jack.intent == Intent::Flee ? 0.44f + 0.82f * 0.22f : 0.44f) * t.quick + 0.02f) { // out of the door, and off their feet
            auto lay = std::make_shared<BonePose>(); mat4 root; HumanPose up; t.solve(*lay, root, up, d->outfit.female);
            const vec3 at = t.threshold + (jack.intent == Intent::Flee ? vec3(0) : out * 0.12f); t = {}; d->pos = vec3(at.x, d->pos.y, at.z); d->yaw = std::atan2(out.x, out.z) + sx * 0.5f;
            if (jack.intent == Intent::Clinging) { d->hung = true; d->hangT = 0; hangRise = 0; }
            else if (jack.intent == Intent::Fight) { peds.stagger(*d, out * 1.3f - fwd * 0.6f); provoke(*d, false); d->angry = 12.f; if (trace()) LOGI("jack %.2f: turns on him", gameTime); jack = {}; return; }
            else { d->limp = lay; d->hang = root; d->vel = out * 1.5f - fwd * 0.5f; peds.topple(*d, vec3(0)); d->kick = out * 1.3f + vec3(0, 0.2f, 0); d->stayDown = 0.9f; d->threat = v.position(); if (audioOk) audio.play(Sfx::Fall, d->pos, 0.9f); if (trace()) LOGI("jack %.2f: thrown down", gameTime); }
        }
        return;
    }
    if (!d->hung) return;
    // ---- hanging on: both hands on the sill by the door post, feet running, then not
    if (!d->alive() || d->state != Ped::Flee) { d->hung = false; return; }
    d->hangT += dt; const float speed = std::max(0.f, v.forwardSpeed()), k = smoothstepf(1.5f, 7.f, speed), boarding = transfer.remaining > 0 ? 1.f : 0.f;
    hangRise += ((1.f - boarding) - hangRise) * expDecay(5.f, dt);
    const vec3 vel = v.velocity(); const float hw = v.def.size.x * 0.5f, sill = door.handleY + 0.13f, z = door.z1 - lerpf(0.62f, 0.10f, hangRise);
    const mat4 car = v.bodyMatrix(1.f); vec3 hand[2];
    for (int i = 0; i < 2; i++) hand[i] = vec3(car * vec4(sx * (hw - 0.03f), sill, z + (i ? 0.17f : -0.17f) * sx, 1)); // left hand, right hand, for somebody turned to the car
    // turned to the car at first, then the way it is going; the hips trail behind the hands, and the feet behind the hips
    const float bob = 0.03f * std::sin(d->hangT * 13.f) * k, toCar = std::atan2(-out.x, -out.z), along = std::atan2(fwd.x, fwd.z), yaw = toCar + wrapAngle(along - toCar) * (0.25f + 0.50f * k);
    vec3 feet = vec3(car * vec4(sx * (hw + lerpf(0.42f, 0.36f, k)), 0, z - 0.12f - 0.55f * k, 1));
    const RayHit g = physics.castRay(feet + vec3(0, 1.f, 0), vec3(0, -1, 0), 3.f, true); feet.y = g.hit ? g.point.y : v.position().y - v.def.size.y * 0.5f;
    d->pos = feet; d->yaw = yaw; d->vel = vel;
    d->hang = glm::rotate(glm::translate(mat4(1.f), feet + vec3(0, bob - 0.10f * k, 0)), yaw, vec3(0, 1, 0)); d->hang = glm::rotate(d->hang, 0.62f * k, vec3(1, 0, 0)); d->hang = glm::scale(d->hang, vec3(d->scale));
    const mat4 inv = glm::inverse(d->hang); HumanPose& p = d->pose;
    p.time += dt; p.advance(dt, vel * std::min(1.f, 4.6f / std::max(0.1f, glm::length(vel))), yaw); p.crouch += (0.30f * k + 0.10f - p.crouch) * expDecay(6.f, dt);
    for (int i = 0; i < 2; i++) { p.reach[i] = vec3(inv * vec4(hand[i], 1)); p.reachK[i] += (1.f - p.reachK[i]) * expDecay(14.f, dt); }
    if (boarding > 0) return;
    // ---- and what makes them let go
    const float grip = 5.4f + 2.6f * jack.roll * 2.f, swerve = std::fabs(v.yawRate()) * speed; const char* why = nullptr;
    const RayHit ahead = physics.castRay(feet + vec3(0, 0.8f, 0), fwd, 0.7f + speed * 0.10f, false, v.bodyId()), beside = physics.castRay(feet + vec3(0, 0.8f, 0), out, 0.32f, false, v.bodyId());
    if (speed > 1.5f && (ahead.hit || beside.hit)) why = "something in the way"; else if (speed > grip) why = "too fast"; else if (swerve > 5.5f && speed > 3.f) why = "a swerve"; else if (jack.drag > 2.3f && speed > 1.f) why = "arms give out";
    if (why) letGoOfCar(*d, vel * 0.92f + out * (0.9f + swerve * 0.12f), why);
}
