// Officers with one or two stars to deal with, who mean to take somebody in rather than shoot them. They stop short, stay by their
// car doors and give orders. Stand still and one comes over with the cuffs while the others keep watch; walk off and they say it
// again; run and they come after you, and there is a stun gun, which is announced. From three stars, or with a gun out, see copCombat.
#include "game/game.h"
#include <algorithm>

namespace {
bool trace() { static const bool t = getenv("BK_COPS") != nullptr || getenv("BK_POLICE_TRACE") != nullptr; return t; }
vec3 flatUnit(vec3 v) { v.y = 0; const float l = glm::length(v); return l > 0.02f ? v / l : vec3(0, 0, 1); }
template <size_t N> const char* any(Rng& r, const char* const (&a)[N]) { static const char* last = nullptr; const char* s = a[r.irange(0, (int)N - 1)]; if (s == last) s = a[(r.irange(1, (int)N - 1) + int(std::find(a, a + N, s) - a)) % N]; return last = s; }
}

bool Game::lethalForce() const { return wantedStars >= 3 || armedSeen > 0; }

void Game::arrestTest() {
    if (static const char* how = getenv("BK_GUNFIGHT"); how && gameTime > 2.5) { // debug: stars, then f fires at the nearest officer / h holds the gun on them / nothing: only stands there; m: misses by a metre
        static bool set = false; if (!set) { set = true; vec3 at = world.nearestRoadPoint(player.position()); if (RayHit g = physics.castRay(at + vec3(0, 6, 0), vec3(0, -1, 0), 20, true); g.hit) at.y = g.point.y; player.teleport(at + vec3(0, 0.1f, 0), player.yaw); forceWanted(how[0] - '0', playerTargetPos()); arsenal.give(W_PISTOL, 400); arsenal.current = W_PISTOL; }
        if (static const char* gun = getenv("BK_GUN"); gun) { const int w = atoi(gun); if (arsenal.total(w) < 60) arsenal.give(w, 60); arsenal.current = w; } // debug: which weapon; k above: at the head
        if (static const bool tac = getenv("BK_SWAT") != nullptr; tac && gameTime > 3.0) { static double next = 0; bool any = false; for (auto& c : peds.peds) any |= c.swat && c.alive(); if (!any && gameTime > next) { next = gameTime + 2.0; const vec3 f(std::sin(player.yaw), 0, std::cos(player.yaw)); peds.spawnCop(player.position() + f * 9.f, player.yaw + PI, W_RIFLE, 0, true); } }
        float bd = 70.f; const Ped* by = nullptr; for (auto& c : peds.peds) if (c.cop && c.unit >= 0 && c.alive()) if (const float d = glm::length(c.pos - player.position()); d < bd) { bd = d; by = &c; }
        if (by) { vec3 v = by->pos + vec3(0, 1.0f - 0.3f * by->pose.crouch, 0) - vec3(cam.pos); if (how[1] && how[2] == 'k') { BonePose bp; mat4 root; peds.bones(*by, bp, root); v = vec3(root * vec4(bp.b[B_HEAD].p + bp.b[B_HEAD].q * vec3(0, 0.1f, 0.01f), 1)) + by->vel * 0.03f - vec3(cam.pos); } camYaw = std::atan2(v.x, v.z) + (how[1] && how[2] == 'm' ? 0.95f / std::max(bd, 3.f) : 0.f); camPitch = std::atan2(v.y, glm::length(vec2(v.x, v.z)));
            if (how[1]) input->a.aim = true; if (how[1] == 'f') { static double next = 0; if (gameTime > next) { next = gameTime + 0.65; input->a.firePressed = input->a.fire = true; } } }
    }
    if (static const char* how = getenv("BK_ARREST"); how && gameTime > 2.5) { // debug: stars, then s stands still / w walks off / r runs
        static bool set = false; if (!set) { set = true; { vec3 at = world.nearestRoadPoint(player.position()); if (RayHit g = physics.castRay(at + vec3(0, 6, 0), vec3(0, -1, 0), 20, true); g.hit) at.y = g.point.y; if (current) current->place(at + vec3(0, 0.8f, 0), 0.f); else player.teleport(at + vec3(0, 0.1f, 0), player.yaw); } forceWanted(how[0] - '0', playerTargetPos()); arsenal.current = W_FIST; } if (wantedStars && wantedStars < how[0] - '0') forceWanted(how[0] - '0', playerTargetPos());
        if (how[1] && how[2] == 'c') { float bd = 1e9f; for (auto& c : peds.peds) if (c.cop && c.unit >= 0) if (const float d = glm::length(c.pos - player.position()); d < bd) { bd = d; const vec3 v = c.pos - player.position(); camYaw = std::atan2(v.x, v.z) - 0.12f; } } // c: looking at them
        if (how[1] != 's' && orders.since > 2.f) { input->a.move = vec2(0, 1); input->a.sprint = how[1] == 'r'; }
    }
}

// Once a frame: how it stands between them and the player, and who speaks.
void Game::updateOrders(float dt) {
    auto& o = orders; const vec3 pp = playerTargetPos(); const float speed = current ? current->speed() : glm::length(vec2(player.velocity.x, player.velocity.z));
    o.speak -= dt; o.rest = std::max(0.f, o.rest - dt);
    Ped* near_ = nullptr; float nd = 32.f;
    if (wantedStars > 0 && wantedStars <= 2 && wastedTimer < 0 && bustedTimer < 0)
        for (auto& c : peds.peds) if (c.cop && c.state == Ped::Police && c.seenTimer > 0 && c.transfer.remaining <= 0) if (const float d = glm::length(c.pos - pp); d < nd) { nd = d; near_ = &c; }
    if (!near_ || lethalForce()) { o.quiet += dt; o.shock = -1; if (o.quiet > 6.f || !wantedStars) { const float rest = o.rest; o = {}; o.rest = rest; } return; }
    o.quiet = 0; o.since += dt;
    const bool still = speed < (current ? 1.f : 0.7f) && !player.pose.striking(), off = speed > (current ? 4.f : 3.0f);
    const bool near_enough = nd < 19.f; if (!near_enough) o.since = std::min(o.since, 0.5f); // too far off to be giving orders yet
    o.still = still && o.told ? o.still + dt : std::max(0.f, o.still - dt * 2.f); o.away = off ? o.away + dt : std::max(0.f, o.away - dt * 0.5f);
    const Orders::Stage was = o.stage;
    if (o.stage != Orders::Chase && o.since > 0.8f && (o.away > 0.7f || violence > 3.f || (o.since > 11.f && o.still < 0.5f))) o.stage = Orders::Chase;
    else if (o.stage == Orders::Chase && still && o.still > 2.0f) o.stage = Orders::Cuff;
    else if (o.stage == Orders::Tell && o.told && o.since > 2.4f && o.still > (current ? 4.5f : 2.2f)) o.stage = Orders::Cuff;
    else if (o.stage == Orders::Cuff && !still && o.still <= 0) { o.stage = Orders::Tell; o.since = 1.f; }
    if (o.stage != was) { if (o.stage == Orders::Chase) o.still = 0; else o.away = 0; o.speak = std::min(o.speak, 0.2f); if (trace()) LOGI("orders %.1f: nearest %u, stage %d -> %d, %.1f m, %.1f m/s", gameTime, near_->id, was, o.stage, nd, speed); }
    if (o.stage == Orders::Cuff) { const Ped* who = peds.find(o.contact); if (!who || who->state != Ped::Police || who->seenTimer <= 0 || glm::length(who->pos - pp) > nd + 3.f) o.contact = near_->id; } else o.contact = 0;
    if (o.speak <= 0 && nd < 19.f && !grapple.on && !tumble.down) {
        static const char* const FIRST[] = {"Police! Stay right where you are!", "Police! Don't move!", "Hold it! Hands where I can see them!"}, * const CAR[] = {"Get out of the vehicle, now!", "Engine off! Step out of the car!", "Out of the vehicle! Slowly!"},
            * const AGAIN[] = {"I said don't move!", "Stand still! Last warning!", "Listen to me! Stop walking!"}, * const RUN[] = {"Stop! Police!", "Running! Suspect is running!", "You're only making this worse!"}, * const CUFF[] = {"Stay just like that. Don't move.", "Good. Keep those hands out.", "Watch the hands. I'm moving in."};
        const char* say_ = o.stage == Orders::Chase ? (current ? "Suspect is leaving in a vehicle!" : any(aiRng, RUN)) : o.stage == Orders::Cuff ? any(aiRng, CUFF) : current ? any(aiRng, CAR) : o.told ? any(aiRng, AGAIN) : any(aiRng, FIRST);
        const bool leaving = current && o.stage != Orders::Cuff; if (leaving && !policeRadio.allowExitOrder(speed, 0.f, nd)) o.speak = 0.5f; // not shouted after a car that is long gone, nor over the radio
        else { say("Officer", say_, near_->pos, 2.4f); o.told++; o.speak = aiRng.range(3.4f, 5.2f); }
    }
    // ---- the stun gun
    if (o.shock >= 0) {
        Ped* c = peds.find(o.by); o.shock += dt;
        if (!c || c->state != Ped::Police || current || tumble.down || grapple.on) { o.shock = -1; return; }
        const float d = glm::length(c->pos - pp); const vec3 chest = pp + vec3(0, 1.15f, 0), hand = c->pos + vec3(std::sin(c->yaw) * 0.6f, 1.42f, std::cos(c->yaw) * 0.6f);
        if (!o.fired && o.shock > 1.05f) {
            o.fired = true; o.hit = d < 8.5f && c->seenTimer > 0 && coverSight(hand, chest) && aiRng.chance(clampf(0.95f - d * 0.065f - (speed > 5.5f ? 0.10f : 0.f), 0.2f, 0.85f));
            if (audioOk) { audio.play(Sfx::Pistol, hand, 0.18f, 2.4f); for (int i = 0; i < 14; i++) later(0.05f + i * 0.045f, Sfx::Click, o.hit ? chest : hand, 0.5f, 2.2f + 0.3f * (i & 1)); }
            if (trace()) LOGI("orders %.1f: stun gun at %.1f m, %s", gameTime, d, o.hit ? "hits" : "misses");
            if (o.hit && !opts.god) {
                BonePose bp; solveHuman(skeleton(player.outfit.female), player.pose, bp);
                startTumble(bp, pp + vec3(0, 0.02f, 0), glm::angleAxis(player.yaw, vec3(0, 1, 0)), vec3(player.velocity.x, 0, player.velocity.z) * 0.55f, 0);
                hurtPlayer(3.f); input->rumble(0.8f, 0.8f, 700); shake = std::max(shake, 0.4f);
            }
            o.miss = chest + vec3(aiRng.range(-0.8f, 0.8f), aiRng.range(-0.9f, 0.3f), aiRng.range(-0.8f, 0.8f));
        }
        if (o.fired && o.shock < 1.45f) { const vec3 end = o.hit ? playerTargetPos() + vec3(0, tumble.down ? 0.4f : 1.15f, 0) : o.miss; effects.tracer(hand, end); }
        if (o.shock > 1.7f) { o.shock = -1; o.rest = o.hit ? 14.f : 7.f; }
    }
}

// One officer on foot, one or two stars. False: go after them as ever (or to where they were last seen).
bool Game::copOrders(Ped& c, float d, vec3 pp, vec3 post, bool hasCar, bool sees, float dt) {
    auto& o = orders; if (lethalForce() || !sees || o.since <= 0 || grapple.on || tumble.down) return false;
    c.tactic = TacNone; c.crouch = 0; c.aimYaw = std::atan2(pp.x - c.pos.x, pp.z - c.pos.z);
    auto turn = [&] { if (!c.aiming && c.going < 0.3f) c.yaw += clampf(wrapAngle(c.aimYaw - c.yaw) * expDecay(5.f, dt), -4.f * dt, 4.f * dt); };
    if (o.shock >= 0 && o.by == c.id) { c.copMove = 0; c.goal = c.pos; c.aiming = true; return true; }
    if (o.stage == Orders::Chase) {
        if (current) { c.goal = hasCar ? post : c.pos; c.copMove = hasCar && glm::length(vec2(c.pos.x - post.x, c.pos.z - post.z)) > 1.2f ? 1 : 0; c.aiming = false; turn(); return true; } // nobody runs after a car
        const float speed = glm::length(vec2(player.velocity.x, player.velocity.z));
        if (o.shock < 0 && o.rest <= 0 && d > 3.2f && d < 7.f && speed > 2.2f && o.since > 3.f && grapple.grace <= 0 && c.weapon == W_PISTOL) {
            o.by = c.id; o.shock = 0; o.fired = o.hit = false; say("Officer", "Stop, or you're getting shocked!", c.pos, 1.8f); o.speak = 3.5f; c.copMove = 0; c.goal = c.pos; c.aiming = true; return true;
        }
        return false;
    }
    if (o.stage == Orders::Cuff && o.contact == c.id) { // over to him at a walk, hands free
        c.aiming = false; c.goal = pp; c.copMove = d > 9.f ? 1 : d > (current ? 2.4f : 1.05f) ? 2 : 0; turn(); return true;
    }
    // everybody else holds where they are: by the car if it is there, not on top of him otherwise
    c.aiming = o.stage == Orders::Cuff ? (c.id & 1) != 0 : o.told > 1 && (c.id & 1);
    const float off = hasCar ? glm::length(vec2(c.pos.x - post.x, c.pos.z - post.z)) : 0.f;
    if (o.stage == Orders::Cuff && d > 9.f) { c.goal = pp; c.copMove = 2; }
    else if (o.stage == Orders::Cuff) { c.goal = c.pos; c.copMove = 0; }
    else if (hasCar && off < 12.f && off > 0.55f && d > 5.f) { c.goal = post; c.copMove = off > 4.f ? 1 : 2; }
    else if (d < 4.5f && o.stage != Orders::Cuff) { c.goal = c.pos - flatUnit(pp - c.pos) * 2.f; c.copMove = 2; }
    else if (d > 24.f) { c.goal = pp; c.copMove = 1; }
    else { c.goal = c.pos; c.copMove = 0; }
    turn(); return true;
}
