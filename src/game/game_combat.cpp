#include "game/gun_mesh.h"
// Combat: weapons, grenades, explosions, vehicle damage, player health and death.
#include "game/game.h"
#include "game/pace.h"
#include "game/player_gaze.h"
#include "core/settings.h"
#include "game/car_damage.h"
#include "render/ui.h"
#include <algorithm>

static constexpr float FIXED_DT_C = 1.f / 60.f;

bool Game::aimingNow() const { return !current && wastedTimer < 0 && (input->a.aim || fireHold > 0); }

Vehicle* Game::vehicleForBody(JPH::BodyID id) {
    if (id.IsInvalid()) return nullptr;
    for (auto& e : vehicles) if (e.v->bodyId() == id) return e.v.get();
    return nullptr;
}

vec3 Game::muzzlePos() const {
    if (current && lean.on) return windowMuzzle();
    HumanPose pose = player.pose;
    pose.aim = 1; pose.weapon = arsenal.def().proxy; pose.aimPitch = camPitch; pose.reload = -1;
    mat4 root = glm::rotate(glm::translate(mat4(1.f), player.position()), player.yaw, vec3(0, 1, 0));
    const float more = gunFit(arsenal.current).muzzle.z + (arsenal.suppressed() ? arsenal.def().slot == armory::Slot::Sidearm ? .117f : .177f : 0.f) - muzzleLength(pose.weapon); // this one's barrel, longer or shorter than the pose's
    const vec3 at = humanMuzzle(root, skeleton(player.outfit.female), pose), way(std::sin(player.yaw) * std::cos(camPitch), std::sin(camPitch), std::cos(player.yaw) * std::cos(camPitch)); return pose.weapon && pose.weapon != W_GRENADE ? at + way * more : at;
}

void Game::hurtPlayer(float dmg, vec3 kick, bool armoured) {
    if (wastedTimer >= 0 || dmg <= 0 || opts.god) return;
    if (getenv("BK_HURT")) LOGI("hurt %.1f at %.2f s", dmg, gameTime);
    float absorbed = armoured ? std::min(playerArmor, dmg * 0.7f) : 0.f;
    playerArmor -= absorbed;
    playerHealth -= dmg - absorbed;
    hurtFlash = std::min(1.f, hurtFlash + dmg / 40.f);
    player.pose.hit = 1.f;
    if (vec3 b = glm::angleAxis(-player.yaw, vec3(0, 1, 0)) * vec3(kick.x, 0, kick.z); glm::length(b) > 0.1f) player.pose.shove = vec2(b.x, b.z) / glm::length(b) * std::min(0.8f, dmg * 0.03f + 0.15f);
    input->rumble(0.5f, 0.6f, 180);
    if (playerHealth <= 0) {
        playerHealth = 0;
        playerKick = kick;
        if (current) exitVehicle();
        traffic.security.goods = {};
        traffic.security.shop = {};
        wastedTimer = 5.f;
        showToast("", 0);
    }
}

void Game::respawnAtHospital() {
    vec3 at = world.data.spawnPos;
    { float best = 1e9f; for (auto& l : world.data.landmarks) if (float d = glm::length(l.pos - player.position()); l.type == LandmarkType::Hospital && d < best) { best = d; at = l.pos + vec3(0, 0.2f, 2.f); } } // the nearest
    RayHit h = physics.castRay(at + vec3(0, 30, 0), vec3(0, -1, 0), 60, true);
    if (h.hit) at.y = h.point.y + 0.05f;
    endTumble();
    if (playerRag > 0) ragdolls.release(playerRag);
    playerRag = 0;
    player.setEnabled(true);
    player.teleport(at, 0);
    player.woundStamps.clear();
    playerHealth = 100; playerArmor = 0; arsenal.sidearm();
    int bill = std::min(money, 250);
    money -= bill;
    grenades.clear();
    wastedTimer = -1;
    clearWanted(nullptr);
    for (auto& u : units) u.mode = PoliceUnit::Leave;
    showToast("Mercy General: hospital bill $" + std::to_string(bill), 4.f);
}

void Game::damageVehicle(Vehicle* v, float dmg, vec3 at, vec3 dir) {
    if (!v || v->wrecked) return;
    v->health -= dmg;
    for (auto& e : vehicles)
        if (e.v.get() == v && e.ai && e.ai->enabled && !e.ai->panic) { e.ai->panic = true; e.ai->panicTimer = 10.f; }
    if (v->health < Vehicle::BURNS_AT && v->burnTimer < 0) v->burnTimer = aiRng.range(8.f, 14.f); // time to get clear
    if (glm::length(dir) > 0.5f) {
        std::vector<DamageEvent> ev;
        quat inv = glm::conjugate(v->rotation());
        vec3 p = inv * (at - v->position()), d = inv * dir;
        if (dmg < 200.f) {
            v->damage().bullet(p - d * 3.f, d, ev); // through a window?
            const vec3 half = v->def.size * 0.5f, cap = v->def.nearSource ? v->def.nearSource->capAt : vec3(0);
            if (p.z > half.z * 0.42f && p.y < half.y * 0.45f) { // into the engine bay: the body is none the worse, the engine is
                auto& c = v->damage(); const bool ran = c.engineWear < 0.985f; c.engineWear = std::min(1.f, c.engineWear + dmg / 620.f);
                if (ran && c.engineWear >= 0.985f && v == current) showToast("The engine is dead. A garage can fix it", 3.5f);
            }
            if (cap.z != 0 && !v->def.ev && std::fabs(p.z - cap.z) < 0.19f && std::fabs(p.y - cap.y) < 0.17f && std::fabs(p.x) > half.x * 0.6f && p.x * d.x < 0) { // the fuel cap: maybe
                const bool goes = aiRng.chance(0.34f); effects.fire(at, goes ? 1.f : 2.5f, goes ? 0.6f : 0.3f);
                if (goes) v->burnTimer = 0.25f;
                if (getenv("BK_BOOM")) LOGI("fuel cap of %s hit: %s", v->def.id.c_str(), goes ? "up it goes" : "not this time");
            }
        }
        else { vec3 q = -d * glm::length(v->def.size) * 0.3f; v->damage().hit(&q, 1, d, std::min(9.f, dmg / 55.f), ev); }
        if (!ev.empty()) crashEvents(*v, ev);
    }
    if (v->health <= 0) explodeVehicle(v);
}

void Game::explodeVehicle(Vehicle* v) {
    if (v->wrecked) return;
    v->wrecked = true;
    if (violence > 0 && arsenal.current != W_FIST) reportCrime(35.f, 2, playerTargetPos()); // the player has just been shooting or throwing: their doing
    v->health = 0;
    v->burnTimer = -1;
    if (v->def.plane < 0) { std::vector<DamageEvent> ev; v->damage().blast(ev); crashEvents(*v, ev); }
    v->paint = v->paint * 0.1f + vec3(0.03f);
    v->occupied = false;
    for (auto& e : vehicles) if (e.v.get() == v && e.ai) e.ai->enabled = false;
    vec3 p = v->position();
    bool wasDriving = v == current;
    if (wasDriving) exitVehicle();
    // pop the wreck up and spin it a little
    float m = v->def.mass;
    v->applyImpulse(vec3(aiRng.range(-1, 1) * m * 1.5f, m * 7.5f, aiRng.range(-1, 1) * m * 1.5f),
                    p + v->rotation() * vec3(aiRng.range(-0.6f, 0.6f), 0, aiRng.range(-1.5f, 1.5f)));
    physics.bodies().ActivateBody(v->bodyId());
    explode(p + vec3(0, 0.6f, 0), 1.3f, v);
    effects.fire(p + vec3(0, 0.5f, 0), 30.f, 1.3f);
    if (wasDriving) hurtPlayer(1000.f);
}

void Game::explode(vec3 pos, float power, Vehicle* source, float damage) {
    effects.explosion(pos, power);
    vec3 listener = current ? current->position() : player.position();
    float d = glm::length(pos - listener);
    if (audioOk) audio.play(Sfx::Explosion, pos, std::min(1.2f, 0.4f + 0.6f * power));
    shake = std::max(shake, saturate(1.f - d / 80.f) * power);
    if (d < 60.f) input->rumble(0.9f * saturate(1.f - d / 60.f), 0.7f * saturate(1.f - d / 60.f), 500);
    const float r = 10.f * power;
    const auto sheltered = [&](vec3 at) { const vec3 from = pos + vec3(0, 0.35f, 0), d = at - from; const float l = glm::length(d); return l > 1.f && physics.castRay(from, d / l, l - 0.4f, true).hit; };
    peds.explosion(pos, r, damage>=0?damage:260.f * power, sheltered);
    for (auto& e : vehicles) {
        Vehicle* v = e.v.get();
        if (v == source) continue;
        vec3 dv = v->position() - pos;
        const float dist = glm::length(dv);
        if (dist > r + 3.f) continue;
        const vec3 local = glm::conjugate(v->rotation()) * -dv, half = v->def.size * 0.5f, off = local - glm::clamp(local, -half, half);
        const float gap = glm::length(off), k = armory::blast(gap,power); // from the bodywork, not from the middle of the car
        if (k <= 0) continue;
        const vec3 dir = dist > 0.1f ? dv / dist : vec3(0, 1, 0); const float m = v->def.mass, kept = sheltered(v->position()) ? 0.15f : 1.f;
        physics.bodies().ActivateBody(v->bodyId());
        v->applyImpulse((dir * m * 7.f + vec3(0, m * 5.f, 0)) * armory::impulseScale(k,power,kept), v->position() + vec3(0, -0.3f, 0));
        if (gap < 2.2f * power && kept > 0.5f) for (int i = 0; i < 4; i++) if (glm::length(v->wheelAt(i) - pos) < 3.2f * power) v->popTyre(i);
        // a grenade under it or beside it is the end of a car; one car going up batters the next and sets it alight
        const float harm = Vehicle::HEALTH * armory::carDamage(gap,power,source!=nullptr,kept);
        if (harm <= 0 || v->wrecked) continue;
        v->damage().engineWear = std::min(1.f, v->damage().engineWear + harm / Vehicle::HEALTH * 0.6f);
        const bool prize = mission.active && mission.type == MissionType::Steal && v == mission.car;
        if (armory::ignite(harm,v->health,prize,v->wrecked)) { const float fuse = aiRng.range(0.12f, 0.5f); damageVehicle(v, std::max(0.f, v->health - 5.f), pos, dir); if (!v->wrecked) v->burnTimer = v->burnTimer<0?fuse:std::min(v->burnTimer,fuse); } // a beat later, so they go one after the other
        else damageVehicle(v, prize ? std::min(harm * 0.4f, v->health * 0.5f) : harm, pos, dir);
    }
    for (auto& g : gasPumps) if (!g.blown && g.fuse < 0 && glm::length(g.at - pos) < 4.5f * power + 1.f) g.fuse = aiRng.range(0.15f, 0.55f);
    if (heli.active) {
        float hd = glm::length(heli.pos - pos);
        if (hd < r + 3.f) damageHeli(500.f * (1.f - hd / (r + 3.f)) * power);
    }
    if (!current) {
        float pd = glm::length(player.position() + vec3(0, 1, 0) - pos);
        vec3 away = player.position() + vec3(0, 1, 0) - pos;
        if (pd < r) hurtPlayer((sheltered(player.position() + vec3(0, 1.1f, 0)) ? 25.f : 190.f) * (1.f - pd / r) * power, (away / std::max(pd, 0.3f) * 7.f + vec3(0, 4.f, 0)) * (1.f - pd / r) * power);
    }
    // anyone driving nearby panics
    for (auto& e : vehicles)
        if (e.ai && e.ai->enabled && glm::length(e.v->position() - pos) < 40.f) { e.ai->panic = true; e.ai->panicTimer = 6.f; }
}

void Game::fireWeapon() {
    const WeaponDef& d = arsenal.def();
    int w = arsenal.current;
    if (arsenal.cooldown > 0 || arsenal.reloading()) return;
    if (w != W_FIST && arsenal.clip[w] <= 0) {
        if (arsenal.reserve[w] > 0) arsenal.startReload();
        else if (input->a.firePressed && audioOk) { shotSound(5, muzzlePos()); arsenal.cooldown = 0.25f; }
        return;
    }
    if(current && !d.driveBy)return;
    if(mission.active && w!=W_FIST && !arsenal.suppressed())mission.visit.noisy=true;
    arsenal.cooldown = d.interval;
    fireHold = 0.8f;
    violence = 5.f;
    if (heist.lm >= 0 && w != W_FIST) heist.shots++;
    if (payday.lm >= 0 && w != W_FIST) payday.shots++;
    vec3 ppos = current ? current->position() : player.position(); const JPH::BodyID own = current ? current->bodyId() : player.innerBody();
    static const bool watched = getenv("BK_BODYCAM") != nullptr; // debug: the camera is not where the aim is
    vec3 fwd = watched ? vec3(std::sin(camYaw) * std::cos(camPitch), std::sin(camPitch), std::cos(camYaw) * std::cos(camPitch)) : glm::normalize(cam.forward);

    if (w == W_FIST) {
        throwBlow();
        return;
    }
    if (d.slot==armory::Slot::Throwable || d.slot==armory::Slot::Heavy) {
        arsenal.clip[w]--;
        bool thrown=d.slot==armory::Slot::Throwable;
        vec3 start=ppos+vec3(0,1.5f,0);
        vec3 vel=fwd*d.projectile.speed;
        if(thrown){
            player.pose.punch=.001f;player.pose.punchArm=0;
            vel+=vec3(0,4,0)+player.velocity*.5f;
        }else{
            shotSound(d.sound,muzzlePos());
            player.pose.kick.shoot(d.proxy,0);
            input->rumble(.85f,.65f,180);
        }
        grenades.push_back({start,vel,d.projectile.fuse,0,w});
        peds.alarm(ppos,thrown?12.f:65.f);
        reportCrime(10.f, 1, ppos);
        if (arsenal.clip[w] <= 0 && arsenal.reserve[w] > 0) arsenal.startReload();
        if (arsenal.total(w) <= 0) arsenal.cycle(-1);
        return;
    }

    arsenal.clip[w]--;
    bloom = std::min(1.6f, bloom + (d.pellets>1 ? 1.2f : d.proxy == W_PISTOL ? 0.55f : 0.30f) * (gadgets.laser ? 0.6f : 1.f));
    bool moving = glm::length(vec2(player.velocity.x, player.velocity.z)) > 1.f;
    float spread = d.spread * focus() * (gadgets.laser ? 0.65f : 1.f) * (aimBlend > 0.6f ? 1.f : d.pellets>1 ? 1.6f : 2.5f) * (moving ? d.pellets>1 ? 1.15f : 1.6f : 1.f);
    std::vector<std::pair<uint32_t, int>> struckBy; // who took how many pellets
    vec3 camP(cam.pos);
    // start the ray level with the player so nothing between the camera and the player gets shot
    float t0 = std::max(0.f, glm::dot(ppos + vec3(0, 1.4f, 0) - camP, fwd));
    vec3 rayStart = camP + fwd * t0;
    vec3 muzzle = muzzlePos();
    vec3 firstPoint = rayStart + fwd * d.range;
    vec3 up = std::fabs(fwd.y) < 0.95f ? vec3(0, 1, 0) : vec3(1, 0, 0);
    vec3 sx = glm::normalize(glm::cross(fwd, up)), sy = glm::cross(sx, fwd);
    for (int k = 0; k < d.pellets; k++) {
        float a = aiRng.range(0, 2 * PI), rr = std::sqrt(aiRng.f()) * spread;
        vec3 dir = glm::normalize(fwd + (sx * std::cos(a) + sy * std::sin(a)) * rr);
        RayHit h = physics.castRay(rayStart, dir, d.range, false, own);
        float hd = h.hit ? h.fraction * d.range : d.range;
        body_hit::Hit hitAt; const int pi = peds.raycast(rayStart, dir, d.range, hitAt); const float pd = hitAt.dist;
        vec3 point;
        float cd;
        if (heliRaycast(rayStart, dir, std::min(hd, pi >= 0 ? pd : 1e9f), cd)) {
            point = rayStart + dir * cd;
            damageHeli(d.damage * 1.2f);
            bulletHit(point, -dir, true);
            hitMarker = 0.12f;
        } else if (pi >= 0 && pd < hd) {
            point = rayStart + dir * pd;
            bool cop = peds.peds[pi].cop;
            if (vec3 dp, dn; doorRay(rayStart, dir, pd, dp, dn) && !aiRng.chance(0.3f)) { bulletHit(dp, dn, true); if (k == 0) firstPoint = dp; effects.tracer(muzzle, dp); continue; } // into the car door they are behind
            hitAt.impact.attackerPos=muzzle;
            const auto& stamps=peds.peds[pi].woundStamps;
            const auto prior=stamps.size()?stamps.newest()->sequence:0;
            peds.damage(pi, d.damage * carry(w, pd), dir * street_motion::bullet(d.impulse), &hitAt);
            if (d.pellets>1) { const uint32_t id = peds.peds[pi].id; auto it = std::find_if(struckBy.begin(), struckBy.end(), [&](auto& q) { return q.first == id; }); if (it == struckBy.end()) struckBy.push_back({id, pd < 20.f ? 1 : 0}); else if (pd < 20.f) it->second++; }
            bool killed = peds.peds[pi].state == Ped::Dead;
            if (cop) reportCrime(killed ? 140.f : 60.f, killed ? 3 : 2, ppos);
            else if (!peds.peds[pi].gang) { reportCrime(killed ? 45.f : 15.f, 1, ppos); peds.peds[pi].witness = true; }
            if(auto h=stamps.newest();h&&h->sequence!=prior&&h->blood(g_settings.blood_gore_level))
                effects.blood(point, dir);
            hitMarker = 0.2f;
        } else if (int tyre = -1; [&] { // a tyre, before whatever is behind it
                       float best = hd + 0.4f; Vehicle* on = nullptr;
                       for (auto& e : vehicles) { if (e.v.get() == current) continue; const vec3 to = e.v->position() - rayStart; if (glm::dot(to, dir) < -4.f || glm::length(glm::cross(to, dir)) > 4.f) continue; float at; if (int i = e.v->tyreOnRay(rayStart, dir, best, at); i >= 0) { best = at; tyre = i; on = e.v.get(); } }
                       if (!on) return false;
                       point = rayStart + dir * best; const bool fresh = !(on->flats >> tyre & 1); popTyre(*on, tyre); bulletHit(point, -dir, !fresh); hitMarker = 0.12f;
                       for (auto& e : vehicles) if (e.v.get() == on) { if (e.police) reportCrime(12.f, 2, ppos); if (e.ai && e.ai->enabled) { e.ai->panic = true; e.ai->panicTimer = 8.f; } }
                       return true;
                   }()) {
        } else if (h.hit) {
            point = h.point;
            Vehicle* v = vehicleForBody(h.body);
            if (GasPump* g = v ? nullptr : pumpNear(point, 1.15f); g && g->fuse < 0) { g->hurt += d.damage; effects.fire(point, 6.f, 0.25f); if (g->hurt > 85.f) { g->fuse = 0.05f; reportCrime(40.f, 2, ppos); } } // two pistol rounds, or one good blast of shot
            if (v) {
                bool copCar = false;
                for (auto& e : vehicles) if (e.v.get() == v && e.police) copCar = true;
                if (copCar) reportCrime(12.f, 2, ppos);
                bool prize = mission.active && mission.type == MissionType::Steal && v == mission.car; // the guards hide behind it
                damageVehicle(v, d.damage * carry(w,hd) * (prize ? 0.3f : 0.8f), point, dir);
                physics.bodies().ActivateBody(v->bodyId());
                v->applyImpulse(dir * d.damage * 6.f, point);
                hitMarker = 0.12f;
            }
            bulletHit(point, h.normal, v != nullptr);
        } else point = rayStart + dir * d.range;
        if (k == 0) firstPoint = point;
        if (k == 0 || aiRng.chance(0.4f)) effects.tracer(muzzle, point);
    }
    for (auto& [id, n] : struckBy) if (Ped* p = n >= 3 ? peds.find(id) : nullptr; p && p->state != Ped::Down && !(p->swat && p->health > 0) && (p->state != Ped::Dead || p->upright)) peds.topple(*p, vec3(fwd.x, 0, fwd.z) * 2.2f); // nobody stays on their feet through that
    if (static const bool tell = getenv("BK_PED_TRACE") != nullptr; tell && d.pellets>1) for (auto& [id, n] : struckBy) if (Ped* p = peds.find(id)) LOGI("shotgun: %u took %d close pellets at %.1f m, health %.0f, state %d", id, n, glm::length(p->pos - ppos), p->health, (int)p->state);
    effects.muzzle(muzzle, glm::normalize(firstPoint - muzzle), d.pellets>1 ? 1.6f : (d.proxy == W_PISTOL ? 0.8f : 1.1f));
    effects.casing(muzzle - fwd * muzzleLength(d.proxy), sx, player.velocity, d.pellets>1);
    player.pose.kick.shoot(d.proxy, aiRng.range(-1.f, 1.f)); // through the hands, the shoulders and the knees
    const float alertRadius=armory::alert(arsenal.suppressed());
    if (crimeCooldown <= 0 || arsenal.suppressed()) {
        reportCrime(4.f,1,ppos,false,alertRadius);
        if(!arsenal.suppressed())crimeCooldown=1.5f;
    } // shots fired
    peds.alarm(ppos, alertRadius);
    for (auto& e : vehicles)
        if (e.ai && e.ai->enabled && glm::length(e.v->position() - ppos) < alertRadius*.49f) { e.ai->panic = true; e.ai->panicTimer = 5.f; }
    shotSound(d.sound, muzzle);
    if (w==W_SHOTGUN && arsenal.clip[w] > 0) later(0.32f, Sfx::Rack, muzzle, 0.8f); // pump the next one in
    // Peak elevation (radians), recovery rate and grip feedback per shot.
    struct Response { float peak, rate, low, high; int ms; };
    const Response response = d.pellets>1 ? Response{0.115f, 13.f, 0.72f, 0.46f, 130} :
                              d.proxy == W_RIFLE ? Response{0.038f, 19.f, 0.34f, 0.42f, 65} :
                              d.proxy == W_SMG ? Response{0.021f, 24.f, 0.18f, 0.31f, 42} :
                                               Response{0.060f, 17.f, 0.42f, 0.55f, 80};
    float peak = response.peak * lerpf(1.f, 0.74f, aimBlend) * (moving ? 1.12f : 1.f);
    arsenal.recoil.fire(peak, response.rate, aiRng.range(-0.18f, 0.18f));
    input->rumble(response.low, response.high, response.ms);
    if (arsenal.clip[w] <= 0 && arsenal.reserve[w] > 0) arsenal.startReload();
}

void Game::updateCombat(float dt) {
    if (static const char* e = getenv("BK_ARMS"); e && !current) { int w = 0, mods = 0; float shot = -1; sscanf(e, "%d,%d,%f", &w, &mods, &shot); if (w > 0 && w < W_COUNT) { if (arsenal.current != w) { arsenal.give(w, 60); arsenal.current = w; arsenal.mods[w] = (unsigned)mods; gunAway = false; } input->a.aim = true; static int fired = 0; if (shot >= 0 && gameTime > shot && fired < 2) { fired++; input->a.firePressed = input->a.fire = true; } } } // debug: this gun in his hands, these fittings on it, a shot at so many seconds
    static const char* aimFor = getenv("BK_AIM"); static const bool holdUp = aimFor != nullptr; // debug: point the gun at whoever is nearest until this many seconds in, don't fire
    if (holdUp && opts.testWeapon >= 0 && gameTime > atof(aimFor)) arsenal.current = W_FIST;
    if (holdUp && opts.testWeapon >= 0 && gameTime > 1.0 && gameTime < atof(aimFor) && !current) {
        vec3 pp = player.position(); float best = 25.f;
        if (static bool once = getenv("BK_NEAR") == nullptr; !once) { // debug: stand the first few walkers in front of the player
            once = true; int n = 0;
            for (auto& p : peds.peds) if (p.alive() && !p.cop && p.state == Ped::Walk && n < 4) { p.pos = pp + vec3(std::sin(player.yaw), 0, std::cos(player.yaw)) * (2.6f + 0.6f * n) + vec3(0.7f * (n % 2), 0, 0); p.yaw = player.yaw + PI; n++; }
        }
        for (auto& p : peds.peds)
            if (float d = glm::length(p.pos - pp); p.alive() && p.state != Ped::Down && d < best) { best = d; vec3 r = p.pos - vec3(cam.pos); camYaw = std::atan2(r.x, r.z); camPitch = std::atan2(r.y + 1.2f, glm::length(vec2(r.x, r.z))); }
        input->a.aim = true;
    } else if (!holdUp && opts.testWeapon >= 0 && gameTime > 2.0) {
        input->a.aim = true;
        if (gameTime - dt <= 2.0) { // a few targets in front
            vec3 pp = player.position(), f(std::sin(player.yaw), 0, std::cos(player.yaw));
            for (int i = 0; i < 4; i++) peds.spawnFleeing(pp + f * (9.f + i * 1.5f) + vec3(f.z, 0, -f.x) * (i - 1.5f) * 1.2f, pp - f * 20.f);
        }
        // turn toward the nearest standing pedestrian (tests hits, blood and knock-downs)
        vec3 pp = player.position(); float best = 30.f; vec3 tgt(0); bool have = false;
        for (auto& p : peds.peds)
            if (p.state != Ped::Dead && p.state != Ped::Down && glm::length(p.pos - pp) < best) { best = glm::length(p.pos - pp); tgt = p.pos; have = true; }
        if (opts.testWeapon == W_RIFLE) { // rifle test: shoot the nearest car until it burns and blows up
            best = 40.f; have = false;
            for (auto& e : vehicles)
                if (!e.v->wrecked && glm::length(e.v->position() - pp) > 12.f && glm::length(e.v->position() - pp) < best) { best = glm::length(e.v->position() - pp); tgt = e.v->position(); have = true; }
        }
        if (have && !getenv("BK_LOCK")) { camYaw = std::atan2(tgt.x - pp.x, tgt.z - pp.z); camPitch = -0.05f; }
        input->a.fire = (int)(gameTime * 4) % 2 == 0;
        input->a.firePressed = input->a.fire && (int)((gameTime - dt) * 4) % 2 != 0;
    }
    if (static const char* lock = getenv("BK_LOCK"); lock) { // debug: three people stand ahead and to the sides; the gun is up from this many seconds, and fires from a second later
        const float from = (float)atof(lock); const vec3 pp = player.position();
        if (static bool once = true; once && gameTime > from - 0.3f) { once = false; int n = 0; for (auto& p : peds.peds) if (p.alive() && !p.cop && p.state == Ped::Walk && n < 3) { const float a2 = player.yaw + (n - 1) * 0.30f + 0.12f; p.pos = pp + vec3(std::sin(a2), 0, std::cos(a2)) * (8.f + 2.f * n); p.yaw = a2 + PI * 0.5f; n++; } }
        input->a.aim = gameTime > from; const bool on = gameTime > from + 1.f && std::fmod(gameTime, 0.5) < 0.1; static bool was = false; input->a.firePressed = on && !was; input->a.fire = on; was = on;
    }
    const Actions& a = input->a;
    effects.update(dt); world.updateFences(*renderer, physics, playerTargetPos(), dt);
    hitMarker = std::max(0.f, hitMarker - dt);
    hurtFlash = std::max(0.f, hurtFlash - dt * 1.5f);
    shake *= std::exp(-6.f * dt); bloom *= std::exp(-7.f * dt);
    fireHold = std::max(0.f, fireHold - dt);
    playerHitCooldown -= dt;
    if (player.pose.punch > 0) { player.pose.punch += dt * 2.2f; if (player.pose.punch >= 1.f) player.pose.punch = 0; }

    if (wastedTimer >= 0) {
        wastedTimer -= dt;
        if (wastedTimer < 0) respawnAtHospital();
    }

    updateDriveBy(dt);
    if ((current && !lean.on) || wastedTimer >= 0 || bustedTimer >= 0 || tumble.down)
        arsenal.recoil = {};
    else arsenal.recoil.update(dt, camPitch, camYaw);
    arsenal.update(dt);
    updateMelee(dt);
    if (!canBrawl() || arsenal.current != W_FIST) fists = {};
    if (!current && wastedTimer < 0 && !tumble.down) {
        if (a.weaponNext || a.weaponPrev)
            if (!arsenal.cycle(a.weaponNext ? 1 : -1)) showToast("No ammo for your guns: the gun shop sells it", 3.f);
        if (a.weaponSlot >= 0) arsenal.select(a.weaponSlot);
        if (a.reloadPressed) arsenal.startReload();
        const WeaponDef& d = arsenal.def();
        bool trigger = d.automatic ? a.fire : a.firePressed;
        if (arsenal.current == W_FIST) {
            heldShot = trigger = false;
            if (a.firePressed) fists.buffer = .30f;
            if (a.reloadPressed) throwBlow(ST_KICK);
            else if (fists.buffer > 0 && throwBlow()) fists.buffer = 0;
        } else if (arsenal.current == W_PISTOL && !a.aim && fireHold <= 0 && !heldShot) { // nobody that close is shot from the hip: they get the butt of it
            if (a.firePressed && throwBlow(ST_WHIP)) trigger = false; else if (player.pose.strike == ST_WHIP) trigger = false;
        } else if (player.pose.strike == ST_WHIP) trigger = false;
        // From the hip the gun comes up first, and the shot goes off as it arrives.
        const bool gun = arsenal.current != W_FIST && arsenal.def().slot != armory::Slot::Throwable;
        if (gun && aimBlend < 0.62f && (trigger || heldShot) && arsenal.reloadTimer <= 0) { heldShot = true; fireHold = std::max(fireHold, 0.8f); }
        else if (trigger || heldShot) { heldShot = false; fireWeapon(); }
    }
    static const bool reloads = getenv("BK_RELOAD") != nullptr; if (reloads && gameTime > 2.5 && gameTime - dt <= 2.5) { arsenal.clip[arsenal.current] = 1; arsenal.startReload(); } // debug
    bool aiming = aimingNow() && arsenal.current != W_FIST; // bare hands go up in front of the face instead
    pace::ease(aimBlend, aimRise, aiming ? 1.f : 0.f, heldShot ? 15.f : aiming ? 9.5f : 7.f, dt); aimBlend = saturate(aimBlend); // the gun and the view come up together, from rest and into rest
    player.pose.aim = (arsenal.current == W_FIST || arsenal.def().slot == armory::Slot::Throwable) ? 0.f : aimBlend;
    player.pose.aimPitch = camPitch - arsenal.recoil.pitch.offset; // the muzzle's own jump is in the pose
    player.pose.weapon = afloat() || gunAway ? (int)W_FIST : arsenal.def().proxy; player.pose.gunLook = player.pose.weapon ? arsenal.current : 0; player.pose.gunMods = arsenal.mods[arsenal.current] | (arsenal.clip[arsenal.current] > 0 ? 8u : 0u);
    { // too close to something for the length of the barrel
        float want = 0;
        if (player.pose.aim > 0.05f && !cover.on) {
            const vec3 way(std::sin(player.yaw), 0, std::cos(player.yaw)); const float need = 0.50f + muzzleLength(arsenal.def().proxy);
            const RayHit h = physics.castRay(player.position() + vec3(0, 1.4f, 0), way, need, false, player.innerBody());
            if (h.hit && (physics.bodies().GetMotionType(h.body) == JPH::EMotionType::Static || vehicleForBody(h.body))) want = saturate((1.f - h.fraction) * 2.2f);
        }
        player.pose.tuck += (want * (1.f - 0.8f * saturate(fireHold)) - player.pose.tuck) * expDecay(11.f, dt);
    }
    player.pose.twoHanded = arsenal.def().twoHanded;
    const float reloadWas = player.pose.reload;
    player.pose.reload = arsenal.reloadTimer > 0 && arsenal.def().reload > 0 ? 1.f - arsenal.reloadTimer / arsenal.def().reload : -1.f;
    if (reloadWas < 0.17f && player.pose.reload >= 0.17f && arsenal.current != W_SHOTGUN && !current) { // the empty one drops out
        BonePose bp; solveHuman(skeleton(player.outfit.female), player.pose, bp);
        effects.magazine(player.position() + glm::angleAxis(player.yaw, vec3(0, 1, 0)) * (bp.gun.p + bp.gun.q * vec3(0, -0.14f, arsenal.current == W_PISTOL ? -0.05f : 0.06f)), player.velocity);
    }
    if (static const char* wear = getenv("BK_WEAR"); wear) { auto& o = player.outfit; o.top = TOP_HOODIE; o.shirt = rgb(0x222226); o.shirt2 = rgb(0xf0f0f0); o.pants = rgb(0x3a4a6a); o.shoes = rgb(0xc02020); o.looks.loose = 0; } // debug: the hoodie
    if (static const char* hp = getenv("BK_HEALTH"); hp && gameTime > 0.5) playerHealth = (float)atof(hp); // debug
    { // nearly done for: a limp, and no running, until patched up
        const float bad = playerHealth < 28.f && wastedTimer < 0 ? 1.f : 0.f; HumanPose& o = player.pose;
        if (bad > 0 && o.limp <= 0) o.woundSide = aiRng.range(0.f, 1.f) < 0.5f ? 1.f : -1.f;
        o.limp += clampf(bad - o.limp, -dt * 0.5f, dt * 1.2f);
    }
    {
        auto& pose = player.pose;
        const bool freeLook = !current && !cover.on && !afloat() && !tumble.down &&
            !grapple.on && transfer.remaining <= 0 && !traffic.security.attempt.active &&
            wastedTimer < 0 && bustedTimer < 0;
        const float mag = freeLook ? glm::length(a.move) : 0.f;
        const float rel = wrapAngle(camYaw - player.yaw);
        const float intent = mag > .12f ? wrapAngle(rel - std::atan2(a.move.x, a.move.y)) : 0.f;
        float angle = 0.f, distance = 5.f;
        if (mag > .12f && aimBlend < .1f && std::fabs(rel) < 1.1f && !inFight()) {
            if (Vehicle* car = nearestEnterable(4.5f)) {
                const vec3 offset = car->position() - player.position();
                angle = wrapAngle(std::atan2(offset.x, offset.z) - player.yaw);
                distance = glm::length(offset);
            }
        }
        const auto gaze = player_gaze::update({pose.lookYaw, pose.lookPitch}, dt, rel,
            camPitch + .15f, intent, mag, pose.speed, pose.lead, aimBlend, angle, distance);
        pose.lookYaw = gaze.yaw;
        pose.lookPitch = gaze.pitch;
        player.pose.handsUp += ((bustedTimer >= 0 && !bustTackled ? 1.f : 0.f) - player.pose.handsUp) * expDecay(7.f, dt);
    }

    updateCounter(dt); // ordinary walk-in shops; gas stations have their own (game_robbery.cpp)

    // hurt but standing: some of them hit back
    violence -= dt;
    for (uint32_t id : peds.hurtNow)
        if (Ped* p = peds.find(id); p && !p->hostile && !p->cop && !p->gang && !p->staff && glm::length(p->pos - player.position()) < 25.f && !current && violence > 0) {
            if (p->temper == Ped::Armed && aiRng.chance(0.8f)) provoke(*p, true);
            else if (arsenal.current == W_FIST && (p->temper == Ped::Brave ? aiRng.chance(0.9f) : p->temper == Ped::Runner && aiRng.chance(0.25f))) provoke(*p, false);
        }
    peds.hurtNow.clear();

    // grenades
    for (auto& g : grenades) {
        auto& profile=WEAPONS[g.weapon].projectile;
        float travel=profile.tick(g.fuse,dt);
        g.spin += dt * 10.f;
        vec3 step=profile.step(g.vel,travel);
        float len = glm::length(step);
        if (len > 1e-4f) {
            RayHit h = physics.castRay(g.pos, step / len, len + 0.08f, false, player.innerBody());
            body_hit::Hit body;
            if(profile.impact() && peds.raycast(g.pos,step/len,len,body)>=0 &&
               (!h.hit || body.dist<h.fraction*(len+.08f))){
                g.pos+=step*(body.dist/len);g.fuse=0;continue;
            }
            if (h.hit) {
                if(profile.impact())g.fuse=0;
                g.pos = h.point + h.normal * 0.08f;
                g.vel = glm::reflect(g.vel, h.normal) * 0.35f;
                if (glm::length(g.vel) < 0.6f) g.vel = vec3(0);
            } else g.pos += step;
        }
        if (travel > 0 && profile.path != armory::Path::Bounce) { // what it leaves behind it
            const vec3 back = len > 1e-4f ? -step / len : vec3(0, 0, -1); const int n = profile.path == armory::Path::Rocket ? std::clamp((int)(len / .45f), 1, 6) : 1;
            for (int k = 0; k < n; k++) { const vec3 at = g.pos + back * (len * k / n + .25f); if (profile.path == armory::Path::Rocket) effects.trail(at, back, 1.f, k == 0); else if (profile.path == armory::Path::Fire) effects.trail(at, back, .35f, true); else effects.trail(at, back, .16f, false); } }
        float ground = world.data.heightAt(g.pos.x, g.pos.z);
        if (g.pos.y < ground + 0.06f) { if(profile.impact())g.fuse=0;g.pos.y = ground + 0.06f; g.vel = glm::reflect(g.vel, vec3(0, 1, 0)) * 0.35f; }
    }
    for (size_t i = 0; i < grenades.size();) {
        if (grenades[i].fuse <= 0) {
            vec3 p = grenades[i].pos;
            const auto& d=WEAPONS[grenades[i].weapon];
            grenades[i] = grenades.back(); grenades.pop_back();
            int before = peds.killedThisFrame;
            if(d.projectile.path==armory::Path::Fire){
                if(p.y>WATER_LEVEL){
                    incendiaries.push_back({p});effects.fire(p,6.f,1.2f);peds.alarm(p,24.f);
                }
            }else{
                explode(p,d.projectile.power,nullptr,d.damage);
                reportCrime(20.f,1,p);
            }
            int kills = peds.killedThisFrame - before;
            if (kills > 0) reportCrime(45.f * kills, 1, p);
        } else i++;
    }

    for(size_t i=0;i<incendiaries.size();){
        auto& f=incendiaries[i]; f.life-=dt; f.tick-=dt;
        if(f.life<=0){f=incendiaries.back();incendiaries.pop_back();continue;}
        if(f.tick<=0){
            f.tick+=.5f;
            const auto& fire=WEAPONS[W_MOLOTOV];
            auto burn=[&](vec3 at){
                float dist=glm::length(at-f.pos);
                if(dist>fire.projectile.power*10 || (dist>1 && !lineOfSight(f.pos+vec3(0,.5f,0),at)))return 0.f;
                return fire.damage*armory::blast(dist,fire.projectile.power);
            };
            for(int j=0;j<int(peds.peds.size());j++){
                auto& p=peds.peds[j];
                if(p.alive())if(float harm=burn(p.pos+vec3(0,.7f,0)))peds.damage(j,harm,vec3(0));
            }
            if(!current)if(float harm=burn(player.position()+vec3(0,.7f,0)))hurtPlayer(harm,vec3(0));
            for(auto& e:vehicles)if(float harm=burn(e.v->position()))damageVehicle(e.v.get(),harm*4,f.pos,vec3(0));
        }
        ++i;
    }
    // vehicle damage from crashes, burning engines
    for (auto& e : vehicles) {
        Vehicle* v = e.v.get();
        if (getenv("BK_CRASH_TRACE") && v == current && v->blow > 4.f) LOGI("  crash t=%.1f %.1f g at %.0f,%.1f,%.0f speed %.1f vy %.1f health %.0f %s", gameTime, v->blow, v->position().x, v->position().y, v->position().z, v->speed(), v->velocity().y, v->health, v->debugWheels().c_str());
        float dv = v->blow * 9.81f / 60.f; // m/s of sudden velocity change (once per blow, however many frames are drawn)
        if (dv > 5.f) if (GasPump* g = pumpNear(v->position(), v->def.size.z * 0.5f + 1.3f); g && g->fuse < 0) { g->fuse = 0.12f; if (v == current) reportCrime(40.f, 2, v->position()); } // driven into
        if (dv > 6.f && !v->wrecked) {
            // crashes dent, smoke and slow a car down; only bullets and blasts can set it alight
            float dmg = (dv - 6.f) * 14.f;
            bool mark = mission.active && mission.type == MissionType::Takedown && v == mission.car;
            if (mark) dmg *= 1.8f; // ramming the target of a takedown wears it down for real
            else dmg = std::min(dmg, std::max(0.f, v->health - Vehicle::CRASH_FLOOR));
            if (v == current && dv > 11.f) hurtPlayer(std::min((dv - 11.f) * 1.7f, std::max(0.f, playerHealth + playerArmor - 8.f))); // a bad crash hurts, but doesn't kill on its own
            if (dmg > 0) damageVehicle(v, dmg, v->position(), vec3(0));
        }
        if (v->burnTimer >= 0 && !v->wrecked) {
            v->burnTimer -= dt;
            vec3 engine = engineSpot(*v) + v->rotation() * vec3(0, v->def.size.y * 0.3f - 0.15f, 0);
            if (aiRng.chance(dt * 12.f)) effects.smoke(engine, 0.8f);
            if (v->burnTimer < 3.f && aiRng.chance(dt * 20.f)) effects.fire(engine, 0.15f, 0.6f);
            if (v->burnTimer <= 0) explodeVehicle(v);
        }
    }
    // the player being run over
    if (!current && wastedTimer < 0 && playerHitCooldown <= 0) {
        vec3 pp = player.position() + vec3(0, 0.9f, 0);
        for (auto& e : vehicles) {
            Vehicle* v = e.v.get();
            vec3 vel = v->velocity();
            float spd = glm::length(vel);
            if (spd < 6.f) continue;
            vec3 local = glm::conjugate(v->rotation()) * (pp - v->position());
            vec3 lim = v->def.size * 0.5f + vec3(0.45f, 0.9f, 0.45f);
            if (std::fabs(local.x) < lim.x && std::fabs(local.y) < lim.y && std::fabs(local.z) < lim.z) {
                hurtPlayer((spd - 6.f) * 5.f, vel * 0.75f + vec3(0, 2.f, 0));
                playerHitCooldown = 1.f;
                if (spd > 7.f && wastedTimer < 0 && !tumble.down) { // off their feet
                    BonePose bp; solveHuman(skeleton(player.outfit.female), player.pose, bp);
                    startTumble(bp, player.position() + vec3(0, 0.02f, 0), glm::angleAxis(player.yaw, vec3(0, 1, 0)), vel * 0.7f + vec3(0, 1.5f, 0), 0);
                }
                break;
            }
        }
    }
}

void Game::drawCombatHud(float W, float H, float s) {
    // health / armour bars beside the minimap
    float bx = 34 * s, by = H - 28 * s, bw = 232 * s, bh = 8 * s;
    if (input->lastDevice == InputDevice::Touch) { bw = 188 * s; bx = 0.16f * H; by = 226 * s; } // under the map, wherever that is
    ui::rect(bx, by, bw, bh, vec4(0, 0, 0, 0.5f));
    ui::rect(bx, by, bw * saturate(playerHealth / 100.f), bh, playerHealth < 30 ? vec4(0.9f, 0.15f, 0.1f, 0.95f) : vec4(0.25f, 0.85f, 0.35f, 0.95f));
    if (playerArmor > 0) {
        ui::rect(bx, by - 12 * s, bw, bh * 0.75f, vec4(0, 0, 0, 0.5f));
        ui::rect(bx, by - 12 * s, bw * saturate(playerArmor / 100.f), bh * 0.75f, vec4(0.3f, 0.6f, 1.f, 0.95f));
    }
    // weapon + ammo (under money / weather, top right)
    if (!current || lean.on) {
        const WeaponDef& d = arsenal.def();
        float x = W - 40 * s, y = (wantedStars > 0 || traffic.reports.pending.stars || traffic.reports.caller ? 254 : 170) * s + hudDrop() * s;
        if (input->lastDevice == InputDevice::Touch) y = std::max(y, 0.175f * H); // clear of the CAM button
        const bool put = !lean.on && gunAway && arsenal.current != W_FIST; // put away: nothing to read about it
        if (!put) ui::text(x, y, d.name, 24 * s, vec4(1, 1, 1, 0.95f), 2);
        if (!put && arsenal.current != W_FIST) {
            char buf[64];
            if (arsenal.current == W_GRENADE) snprintf(buf, sizeof buf, "x%d", arsenal.total(W_GRENADE));
            else if (arsenal.reloading()) snprintf(buf, sizeof buf, "RELOADING");
            else snprintf(buf, sizeof buf, "%d / %d", arsenal.clip[arsenal.current], arsenal.reserve[arsenal.current]);
            ui::text(x, y + 32 * s, buf, 22 * s, vec4(1, 0.85f, 0.4f, 0.95f), 2);
        }
        // crosshair
        bool show = lean.on || aimBlend > 0.3f || (arsenal.current != W_FIST && fireHold > 0);
        if (show && arsenal.current != W_FIST) {
            float cx = W * 0.5f, cy = H * 0.5f;
            float gap = (7.f + arsenal.def().spread * (gadgets.laser ? 0.65f : 1.f) * (aimBlend > 0.6f ? 1.f : 2.5f) * 900.f + 26.f * bloom) * s;
            vec4 c = hitMarker > 0 ? vec4(1, 0.25f, 0.25f, 1.f) : vec4(1, 1, 1, 0.95f);
            if (Ped* held = aimLock.id && g_settings.aimAssist == 2 ? peds.find(aimLock.id) : nullptr; held && held->alive()) { // held on somebody: a ring round the sights, as much of it as they have life left
                const float left = saturate(held->health / 100.f), R = 27.f * s; const vec4 on = isThreat(*held) ? vec4(1, 0.32f, 0.25f, 0.95f) : vec4(1, 1, 1, 0.9f);
                for (int i = 0; i < 24; i++) { const float an = (i + 0.5f) / 24.f * 2.f * PI, px = cx + std::sin(an) * R, py = cy - std::cos(an) * R; ui::circle(px, py, 5.0f * s, vec4(0, 0, 0, 0.40f)); if (i < std::ceil(left * 24.f)) ui::circle(px, py, 3.4f * s, on); }
            }
            float t = std::max(2.f, 3.f * s), l = 12.f * s;
            vec4 sh(0, 0, 0, 0.5f);
            for (int pass = 0; pass < 2; pass++) {
                vec4 col = pass == 0 ? sh : c;
                float o = pass == 0 ? 1.f : 0.f, e = pass == 0 ? 2.f : 0.f;
                ui::rect(cx - t * 0.5f - o, cy - t * 0.5f - o, t + e, t + e, col);
                ui::rect(cx - gap - l - o, cy - t * 0.5f - o, l + e, t + e, col);
                ui::rect(cx + gap - o, cy - t * 0.5f - o, l + e, t + e, col);
                ui::rect(cx - t * 0.5f - o, cy - gap - l - o, t + e, l + e, col);
                ui::rect(cx - t * 0.5f - o, cy + gap - o, t + e, l + e, col);
            }
        }
    }
    if (hurtFlash > 0) {
        vec4 c(0.7f, 0, 0, 0.35f * hurtFlash);
        float e = 60 * s;
        ui::rect(0, 0, W, e, c); ui::rect(0, H - e, W, e, c); ui::rect(0, 0, e, H, c); ui::rect(W - e, 0, e, H, c);
    }
    if (bustedTimer >= 0) {
        float k = saturate((4.f - bustedTimer) / 1.f);
        ui::rect(0, 0, W, H, vec4(0.02f, 0.05f, 0.2f, 0.45f * k));
        ui::text(W * 0.5f, H * 0.42f, "ARRESTED", 110 * s, vec4(0.35f, 0.6f, 1.f, k), 1);
    }
    if (wastedTimer >= 0) {
        float k = saturate((5.f - wastedTimer) / 1.5f);
        ui::rect(0, 0, W, H, vec4(0.25f, 0.02f, 0.02f, 0.45f * k));
        ui::text(W * 0.5f, H * 0.42f, "FLATLINED", 110 * s, vec4(0.85f, 0.1f, 0.1f, k), 1);
    }
}
