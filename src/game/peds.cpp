#include "game/peds.h"
#include "game/vehicle.h"
#include "game/footnav.h"
#include <algorithm>

static const uint32_t SKIN[] = {0xf1c27d, 0xe0ac69, 0xc68642, 0x8d5524, 0x5c3a1e, 0xffdbac, 0xd1a17a};
static const uint32_t SHIRT[] = {0xe8e2d0, 0x2c3a55, 0xd04040, 0x40a0d0, 0xf0c040, 0x50b070, 0xff80b0, 0x303030,
                                 0xf6f6f6, 0x9050c0, 0xff9040, 0x20c0c0, 0x8a6a4a};
static const uint32_t PANTS[] = {0x2c3a55, 0x303030, 0xc8b890, 0x5a5a60, 0x3a5a8a, 0xe8e0d0, 0x6a4a30};
static const uint32_t SHOES[] = {0xf0f0f0, 0x202020, 0x6a4a30, 0xd04040};
static const uint32_t HAIR[] = {0x2a1e16, 0x101010, 0x6a4a2a, 0xd8c070, 0xa04020, 0x909090};

static float densityFor(District d) {
    switch (d) {
    case District::Downtown: return 1.0f;
    case District::Beach: return 1.0f;
    case District::Midtown: return 0.8f;
    case District::Residential: case District::Islet: return 0.35f;
    case District::Industrial: return 0.25f;
    default: return 0.2f;
    }
}

void PedSystem::init(const WorldData* w, Physics* p, bool lowEnd) {
    world = w; phys = p;
    maxPeds = lowEnd ? 24 : 48;
}

Outfit PedSystem::randomOutfit() {
    auto pick = [&](const uint32_t* a, size_t n) { return rgb(a[rng.next() % n]); };
    Outfit o;
    o.skin = pick(SKIN, std::size(SKIN));
    o.shirt = pick(SHIRT, std::size(SHIRT));
    o.pants = pick(PANTS, std::size(PANTS));
    o.shoes = pick(SHOES, std::size(SHOES));
    o.hair = rng.chance(0.15f) ? o.skin : pick(HAIR, std::size(HAIR));
    return o;
}

vec2 PedSystem::cornerPos(const SidewalkLoop& l, int k, float off) const {
    vec2 mn = l.mn + vec2(off), mx = l.mx - vec2(off);
    switch (k & 3) {
    case 0: return mn;
    case 1: return {mx.x, mn.y};
    case 2: return mx;
    default: return {mn.x, mx.y};
    }
}

int PedSystem::loopAt(vec2 p, float pad) const {
    for (size_t i = 0; i < world->sidewalks.size(); i++) {
        auto& l = world->sidewalks[i];
        if (p.x > l.mn.x - pad && p.x < l.mx.x + pad && p.y > l.mn.y - pad && p.y < l.mx.y + pad) return (int)i;
    }
    return -1;
}

float PedSystem::groundAt(const Ped& p) const {
    RayHit h = phys->castRay(p.pos + vec3(0, 1.2f, 0), vec3(0, -1, 0), 4.f, true);
    float t = world->heightAt(p.pos.x, p.pos.z);
    return h.hit ? std::max(h.point.y, t) : t;
}

void PedSystem::nextTarget(Ped& p) {
    const SidewalkLoop& l = world->sidewalks[p.loop];
    if (p.state == Ped::Cross) {
        p.state = Ped::Walk;
        p.corner = (p.corner + p.dir) & 3;
        p.target = cornerPos(l, p.corner, p.laneOff);
        return;
    }
    // at a corner: sometimes cross the street to the next block straight ahead
    vec2 here = cornerPos(l, p.corner);
    vec2 v = here - cornerPos(l, p.corner - p.dir);
    if (glm::length(v) > 0.1f && rng.chance(0.35f)) {
        v = glm::normalize(v);
        for (float t = 6.f; t < 40.f; t += 2.f) {
            vec2 q = here + v * t;
            int nl = loopAt(q, 0.6f);
            if (nl >= 0 && nl != p.loop) {
                const SidewalkLoop& L = world->sidewalks[nl];
                int best = 0; float bd = 1e9f;
                for (int k = 0; k < 4; k++) { float d = glm::length(cornerPos(L, k) - q); if (d < bd) { bd = d; best = k; } }
                if (bd > 8.f) break;
                // keep walking the same way: pick the direction whose next corner continues along v
                int nd = glm::dot(cornerPos(L, best + 1) - cornerPos(L, best), v) > 0 ? 1 : -1;
                p.loop = nl; p.corner = best; p.dir = nd;
                p.target = cornerPos(L, best, p.laneOff);
                p.state = Ped::Cross;
                return;
            }
        }
    }
    p.corner = (p.corner + p.dir) & 3;
    p.target = cornerPos(l, p.corner, p.laneOff);
}

void PedSystem::startFlee(Ped& p, vec3 from) {
    if (!p.alive() || p.state == Ped::Down || p.cop || p.gang) { p.threat = from; return; }
    p.state = Ped::Flee;
    p.threat = from;
    p.panic = rng.range(9.f, 15.f);
    vec3 away = p.pos - from; away.y = 0;
    if (glm::length(away) < 0.1f) away = vec3(rng.range(-1, 1), 0, rng.range(-1, 1));
    away = glm::normalize(away);
    p.vel = away * rng.range(4.8f, 6.2f);
}

void PedSystem::spawnAround(vec3 pp, vec3 camPos, vec3 camFwd) {
    std::vector<int> cand;
    for (size_t i = 0; i < world->sidewalks.size(); i++) {
        auto& l = world->sidewalks[i];
        vec2 c = (l.mn + l.mx) * 0.5f;
        float d = glm::length(c - vec2(pp.x, pp.z));
        if (d > spawnMin && d < 115.f) cand.push_back((int)i);
    }
    if (cand.empty()) return;
    for (int tries = 0; tries < 4 && (int)peds.size() < maxPeds; tries++) {
        int li = cand[rng.next() % cand.size()];
        auto& l = world->sidewalks[li];
        if (!rng.chance(densityFor(l.district))) continue;
        Ped p;
        p.loop = li;
        p.dir = rng.chance(0.5f) ? 1 : -1;
        int k = rng.irange(0, 3);
        p.laneOff = rng.range(-0.9f, 0.9f);
        vec2 a = cornerPos(l, k, p.laneOff), b = cornerPos(l, k + p.dir, p.laneOff);
        vec2 q = glm::mix(a, b, rng.f());
        p.pos = vec3(q.x, l.y, q.y);
        // don't pop in right in front of the camera
        vec3 rel = p.pos - camPos;
        float dist = glm::length(rel);
        if (spawnMin > 20.f && dist < 90.f && glm::dot(rel / dist, camFwd) > 0.55f) continue;
        p.corner = (k + p.dir) & 3;
        p.target = b;
        p.speed = rng.range(1.05f, 1.6f);
        p.scale = rng.range(0.92f, 1.08f);
        p.outfit = randomOutfit();
        p.pose.phase = rng.range(0, 6.28f);
        p.pose.time = rng.range(0, 10);
        p.hasCash = rng.chance(0.8f);
        vec2 d = b - a;
        p.yaw = std::atan2(d.x, d.y);
        p.id = nextId++;
        // now and then it's an officer walking the beat
        int beat = 0;
        for (auto& o : peds) if (o.cop && o.unit < 0 && o.alive()) beat++;
        if (beat < (l.district == District::Downtown ? 3 : 2) && rng.chance(0.09f)) { dressCop(p); p.speed = 1.25f; }
        peds.push_back(p);
    }
}

void PedSystem::dressCop(Ped& p) {
    static const uint32_t COP_SKIN[] = {0xe0ac69, 0xc68642, 0x8d5524, 0xf1c27d, 0x5c3a1e};
    p.cop = true;
    p.weapon = 1;
    p.health = 120;
    p.hasCash = rng.chance(0.5f);
    p.scale = rng.range(0.97f, 1.06f);
    p.outfit.skin = rgb(COP_SKIN[rng.next() % std::size(COP_SKIN)]);
    p.outfit.shirt = rgb(0x24365c);  // navy uniform
    p.outfit.pants = rgb(0x1a2238);
    p.outfit.shoes = rgb(0x101010);
    p.outfit.hair = rgb(0x141a2c);   // cap
    p.fireTimer = rng.range(0.6f, 1.4f);
}

uint32_t PedSystem::spawnCop(vec3 pos, float yaw, int weapon, int unit, bool swat) {
    Ped p;
    dressCop(p);
    p.pos = pos; p.yaw = yaw;
    p.state = Ped::Police;
    p.id = nextId++;
    p.weapon = weapon; p.unit = unit;
    p.goal = pos;
    if (swat) {
        p.swat = true;
        p.health = 220;
        p.scale = rng.range(1.02f, 1.1f);
        p.outfit.shirt = rgb(0x20242a); p.outfit.pants = rgb(0x1a1d22); p.outfit.hair = rgb(0x111316);
        p.outfit.vest = true;
    }
    peds.push_back(p);
    return p.id;
}

void PedSystem::resumeWalk(Ped& p) {
    p.aiming = false; p.copMove = 0; p.tactic = 0; p.crouch = 0; p.pose.crouch = 0; p.pose.aim = 0; p.path.clear();
    int li = loopAt(vec2(p.pos.x, p.pos.z), 25.f);
    if (li < 0) { p.state = Ped::Police; return; } // nowhere to walk: stand by
    const SidewalkLoop& l = world->sidewalks[li];
    int best = 0; float bd = 1e9f;
    for (int k = 0; k < 4; k++) { float d = glm::length(cornerPos(l, k) - vec2(p.pos.x, p.pos.z)); if (d < bd) { bd = d; best = k; } }
    p.loop = li; p.corner = best; p.target = cornerPos(l, best, p.laneOff);
    p.dir = rng.chance(0.5f) ? 1 : -1;
    p.state = Ped::Walk;
}

uint32_t PedSystem::spawnGang(vec3 pos, float yaw, int weapon, uint32_t shirt, float health) {
    Ped p;
    p.pos = pos; p.yaw = yaw;
    p.gang = true; p.state = Ped::Police;
    p.id = nextId++;
    p.weapon = weapon;
    p.goal = pos;
    p.health = health;
    p.hasCash = true;
    p.scale = rng.range(0.95f, 1.07f);
    static const uint32_t SKIN[] = {0xe0ac69, 0xc68642, 0x8d5524, 0xf1c27d, 0x5c3a1e, 0xffdbac};
    static const uint32_t PANTS[] = {0x1a1a1a, 0x2a3a5a, 0x4a4a4a, 0x3a2a1a};
    p.outfit.skin = rgb(SKIN[rng.next() % std::size(SKIN)]);
    p.outfit.shirt = rgb(shirt);
    p.outfit.pants = rgb(PANTS[rng.next() % std::size(PANTS)]);
    p.outfit.shoes = rgb(rng.chance(0.5f) ? 0xf0f0f0 : 0x101010);
    p.outfit.hair = rng.chance(0.4f) ? rgb(shirt) * 0.8f : rgb(0x1a1410); // bandana in the crew colour, or hair
    p.fireTimer = rng.range(0.6f, 1.4f);
    peds.push_back(p);
    return p.id;
}

Ped* PedSystem::find(uint32_t id) {
    for (auto& p : peds) if (p.id == id) return &p;
    return nullptr;
}

void PedSystem::remove(uint32_t id) {
    peds.erase(std::remove_if(peds.begin(), peds.end(), [&](const Ped& p) { return p.id == id; }), peds.end());
}

void PedSystem::spawnFleeing(vec3 pos, vec3 from) {
    Ped p;
    p.pos = pos;
    p.outfit = randomOutfit();
    p.scale = rng.range(0.95f, 1.05f);
    p.loop = loopAt(vec2(pos.x, pos.z), 30.f);
    p.id = nextId++;
    startFlee(p, from);
    peds.push_back(p);
}

void PedSystem::alarm(vec3 at, float radius) {
    for (auto& p : peds)
        if (glm::length(p.pos - at) < radius) startFlee(p, at);
}

void PedSystem::damage(int idx, float amount, vec3 impulse) {
    if (idx < 0 || idx >= (int)peds.size()) return;
    Ped& p = peds[idx];
    if (p.state == Ped::Dead) { p.vel += impulse * 0.3f; return; }
    p.health -= amount;
    if (p.health <= 0 || amount > (p.swat ? 75.f : 35.f)) {
        if (p.state != Ped::Down) { p.fallYaw = std::atan2(impulse.x, impulse.z); p.timer = 0; }
        p.vel = impulse;
        p.state = p.health <= 0 ? Ped::Dead : Ped::Down;
        p.timer = 0;
        p.diveT = -1; p.dive = 0; p.pose.crouch = 0; p.crouch = 0;
        if (p.state == Ped::Dead) {
            killedThisFrame++;
            if (p.hasCash) { pickups.push_back({p.pos + vec3(0, 0.3f, 0), rng.irange(5, 60)}); p.hasCash = false; }
        }
    } else {
        startFlee(p, p.pos - impulse);
    }
    alarm(p.pos, 30.f);
}

void PedSystem::explosion(vec3 at, float radius, float dmg) {
    for (size_t i = 0; i < peds.size(); i++) {
        vec3 d = peds[i].pos + vec3(0, 0.9f, 0) - at;
        float dist = glm::length(d);
        if (dist > radius) continue;
        float k = 1.f - dist / radius;
        vec3 dir = dist > 0.1f ? d / dist : vec3(0, 1, 0);
        damage((int)i, dmg * k, dir * (4.f + 10.f * k) + vec3(0, 3.f + 6.f * k, 0));
    }
    alarm(at, radius * 3.f);
}

int PedSystem::raycast(vec3 from, vec3 dir, float maxDist, float& dist) const {
    int best = -1; dist = maxDist;
    for (size_t i = 0; i < peds.size(); i++) {
        const Ped& p = peds[i];
        if (glm::length(p.pos - from) > maxDist + 3.f) continue;
        // body as three spheres along its (possibly tilted) axis
        float fa = p.fall > 0 ? -p.fall * PI * 0.5f : p.dive * PI * 0.46f;
        vec3 axis = glm::angleAxis(p.fall > 0 ? p.fallYaw : p.yaw, vec3(0, 1, 0)) * (glm::angleAxis(fa, vec3(1, 0, 0)) * vec3(0, 1, 0));
        float low = 1.f - 0.42f * p.pose.crouch; // crouched behind cover: a smaller, lower target
        for (float h : {0.35f, 0.95f, 1.5f}) {
            vec3 c = p.pos + axis * (h * p.scale * low) + vec3(0, 0.12f * std::max(p.fall, p.dive), 0);
            vec3 oc = from - c;
            float b = glm::dot(oc, dir), cc = glm::dot(oc, oc) - 0.33f * 0.33f;
            float disc = b * b - cc;
            if (disc < 0) continue;
            float t = -b - std::sqrt(disc);
            if (t > 0 && t < dist) { dist = t; best = (int)i; }
        }
    }
    return best;
}

int PedSystem::collectPickups(vec3 pp) {
    int got = 0;
    for (size_t i = 0; i < pickups.size();) {
        vec3 d = pickups[i].pos - pp;
        if (std::fabs(d.y) < 2.f && glm::length(vec2(d.x, d.z)) < 1.4f) { got += pickups[i].amount; pickups[i] = pickups.back(); pickups.pop_back(); }
        else i++;
    }
    return got;
}

void PedSystem::update(float dt, vec3 pp, vec3 camPos, vec3 camFwd, bool onFoot, const std::vector<PedObstacle>& obs) {
    killedThisFrame = 0;
    runOverByPlayer = runOverKilled = copsRunOver = 0;
    spawnTimer -= dt;
    if (spawnTimer <= 0) {
        spawnTimer = 0.3f;
        if ((int)peds.size() < maxPeds && !world->sidewalks.empty()) spawnAround(pp, camPos, camFwd);
    }
    for (auto& pk : pickups) pk.age += dt;
    pickups.erase(std::remove_if(pickups.begin(), pickups.end(), [&](const Pickup& k) { return k.age > 150.f || glm::length(k.pos - pp) > 250.f; }), pickups.end());

    for (auto& p : peds) {
        p.pose.time += dt;
        // ---- vehicles hitting peds
        for (auto& o : obs) {
            float relSpeed = glm::length(o.vel - p.vel);
            if (relSpeed < 2.5f) continue;
            vec3 rel = p.pos + vec3(0, 0.9f, 0) - o.pos;
            if (glm::length(rel) > glm::length(o.half) + 1.5f) continue;
            vec3 local = glm::conjugate(o.rot) * rel;
            vec3 lim = o.half + vec3(0.25f, 0.9f, 0.25f);
            if (std::fabs(local.x) > lim.x || std::fabs(local.y) > lim.y || std::fabs(local.z) > lim.z) continue;
            float spd = glm::length(o.vel);
            if (spd < 4.f && p.state != Ped::Down && p.state != Ped::Dead) {
                // a nudge from a car at walking pace: stumble out of the way
                vec3 aside = o.rot * vec3(local.x >= 0 ? 1.f : -1.f, 0, 0);
                p.pos += vec3(aside.x, 0, aside.z) * std::min(lim.x - std::fabs(local.x) + 0.05f, 4.f * dt);
                continue;
            }
            bool wasUp = p.state != Ped::Down && p.state != Ped::Dead;
            static const bool trace = getenv("BK_PED_TRACE") != nullptr;
            if (trace && wasUp) LOGI("ped hit: state=%d ped speed %.1f car speed %.1f local=(%.1f,%.1f) at %.0f,%.0f onroad=%d", (int)p.state, glm::length(p.vel), spd, local.x, local.z, p.pos.x, p.pos.z, loopAt(vec2(p.pos.x, p.pos.z), 0.5f) < 0);
            vec3 push = o.vel * 1.05f + vec3(0, 1.5f + spd * 0.18f, 0);
            vec3 side = rel; side.y = 0;
            if (glm::length(side) > 0.01f) push += glm::normalize(side) * 2.f;
            if (wasUp) {
                p.fallYaw = p.yaw;
                p.state = Ped::Down;
                p.timer = 0;
                p.diveT = -1; p.dive = 0; p.pose.crouch = 0; p.crouch = 0;
            }
            p.vel = push;
            float dmg = (spd - 2.5f) * (wasUp ? 9.f : 2.f);
            p.health -= dmg;
            if (wasUp && o.driven && !p.gang) { runOverByPlayer++; if (p.cop) copsRunOver++; }
            if (p.health <= 0 && p.state != Ped::Dead) {
                p.state = Ped::Dead;
                killedThisFrame++;
                if (o.driven && !p.gang) runOverKilled++;
                if (p.hasCash) { pickups.push_back({p.pos + vec3(0, 0.3f, 0), rng.irange(5, 60)}); p.hasCash = false; }
            }
            if (wasUp) alarm(p.pos, 28.f);
        }

        if (p.state == Ped::Down || p.state == Ped::Dead) {
            p.vel.y -= 9.81f * dt;
            vec3 hv(p.vel.x, 0, p.vel.z);
            if (glm::length(hv) > 0.5f) {
                RayHit w = phys->castRay(p.pos + vec3(0, 0.5f, 0), glm::normalize(hv), glm::length(hv) * dt + 0.3f, true);
                if (w.hit) { p.vel.x *= -0.3f; p.vel.z *= -0.3f; }
            }
            p.pos += p.vel * dt;
            float g = groundAt(p);
            if (p.pos.y <= g) {
                p.pos.y = g;
                if (p.vel.y < 0) p.vel.y = 0;
                p.vel.x *= std::exp(-5.f * dt); p.vel.z *= std::exp(-5.f * dt);
            }
            p.pose.speed = 0;
            p.timer += dt;
            bool rising = p.state == Ped::Down && p.timer > 3.f && glm::length(p.vel) < 0.5f;
            if (!rising) p.fall = std::min(1.f, p.fall + dt * 3.5f);
            else {
                p.fall -= dt * 2.f; // get up
                if (p.fall <= 0) { p.fall = 0; if (p.cop || p.gang) p.state = Ped::Police; else startFlee(p, p.threat); }
            }
            continue;
        }

        vec3 prev = p.pos;
        if (p.state == Ped::Police) {
            // move toward the goal the police logic set, steering around walls
            vec3 to = p.goal - p.pos; to.y = 0;
            float d = glm::length(to);
            float spd = p.copMove == 1 ? 5.4f : (p.copMove == 2 ? 1.5f : (p.copMove == 3 ? 7.1f : 0.f));
            if (p.diveT >= 0) {
                // tackle: a flat lunge, a slide along the ground, then back up
                p.diveT += dt;
                p.dive = p.diveT < 1.5f ? std::min(1.f, p.diveT / 0.22f) : std::max(0.f, 1.f - (p.diveT - 1.5f) / 0.45f);
                if (p.diveT > 0.4f) { p.vel.x *= std::exp(-6.f * dt); p.vel.z *= std::exp(-6.f * dt); }
                vec3 hv(p.vel.x, 0, p.vel.z);
                if (glm::length(hv) > 0.5f) {
                    RayHit w = phys->castRay(p.pos + vec3(0, 0.5f, 0), glm::normalize(hv), glm::length(hv) * dt + 0.4f, true);
                    if (w.hit) { p.vel.x = p.vel.z = 0; }
                }
                p.pos += vec3(p.vel.x, 0, p.vel.z) * dt;
                if (p.diveT > 1.95f) { p.diveT = -1; p.dive = 0; }
                spd = 0;
            }
            if (spd > 0 && d > 0.6f) {
                // straight there if nothing is in the way, otherwise along a path round it
                p.repath -= dt;
                if (p.repath <= 0) {
                    p.repath = rng.range(0.6f, 1.0f);
                    vec3 eye = p.pos + vec3(0, 0.9f, 0);
                    bool direct = !phys->castRay(eye, to / d, std::min(d, 90.f), true).hit &&
                                  footnav::clearOf(cars, vec2(p.pos.x, p.pos.z), vec2(p.goal.x, p.goal.z), p.pos.y);
                    p.path.clear(); p.pathAt = 0;
                    if (!direct) footnav::path(*world, cars, p.pos, p.goal, p.path);
                }
                vec3 dir = to / d;
                bool arrived = false;
                if (!p.path.empty()) {
                    while (p.pathAt < p.path.size() && glm::length(p.path[p.pathAt] - vec2(p.pos.x, p.pos.z)) < 0.45f) p.pathAt++;
                    if (p.pathAt < p.path.size()) {
                        vec2 q = p.path[p.pathAt] - vec2(p.pos.x, p.pos.z);
                        d = glm::length(q); dir = vec3(q.x, 0, q.y) / std::max(d, 1e-3f);
                    } else arrived = true; // as close as he can get
                }
                p.probe -= dt;
                if (p.probe <= 0 && p.path.empty()) {
                    p.probe = 0.2f;
                    RayHit w = phys->castRay(p.pos + vec3(0, 1.0f, 0), dir, 1.8f, true);
                    if (w.hit) {
                        // no path yet: slide along the wall, on the side that points more toward the goal
                        vec3 n(w.normal.x, 0, w.normal.z);
                        if (glm::length(n) > 0.1f) {
                            n = glm::normalize(n);
                            vec3 t1(-n.z, 0, n.x);
                            p.vel = (glm::dot(t1, dir) >= 0 ? t1 : -t1) * spd;
                            p.timer = 0.6f; // keep sliding for a moment
                        }
                    }
                }
                if (!p.path.empty()) p.timer = 0;
                p.timer -= dt;
                vec3 mv = p.timer > 0 ? vec3(p.vel.x, 0, p.vel.z) : dir * spd;
                if (glm::length(mv) > 0.01f) mv = glm::normalize(mv) * std::min(spd, d / std::max(dt, 1e-4f));
                if (!arrived) p.pos += mv * dt;
            }
            float g = groundAt(p);
            p.pos.y += (g - p.pos.y) * saturate(dt * 15.f);
            if (p.diveT < 0) p.vel = (p.pos - prev) / std::max(dt, 1e-4f);
            p.pose.crouch += (p.crouch - p.pose.crouch) * saturate(dt * 9.f);
            p.pose.aim += ((p.aiming ? 1.f : 0.f) - p.pose.aim) * saturate(dt * 8.f);
            p.pose.weapon = p.weapon;
            p.pose.twoHanded = p.weapon == 2 || p.weapon == 4;
            p.pose.aimPitch = 0;
            if (p.aiming) p.yaw += wrapAngle(p.aimYaw - p.yaw) * expDecay(12.f, dt);
        } else if (p.state == Ped::Flee) {
            p.panic -= dt;
            p.probe -= dt;
            if (p.probe <= 0) {
                p.probe = 0.15f;
                vec3 hv(p.vel.x, 0, p.vel.z);
                if (glm::length(hv) > 0.1f) {
                    RayHit w = phys->castRay(p.pos + vec3(0, 1.0f, 0), glm::normalize(hv), 2.2f, true);
                    if (w.hit) {
                        float turn = (rng.chance(0.5f) ? 1.f : -1.f) * rng.range(1.0f, 2.0f);
                        p.vel = glm::angleAxis(turn, vec3(0, 1, 0)) * p.vel;
                    }
                }
            }
            p.pos += vec3(p.vel.x, 0, p.vel.z) * dt;
            float g = groundAt(p);
            p.pos.y += (g - p.pos.y) * saturate(dt * 15.f);
            if (p.panic <= 0) {
                int li = loopAt(vec2(p.pos.x, p.pos.z), 25.f);
                if (li >= 0) {
                    p.loop = li;
                    const SidewalkLoop& l = world->sidewalks[li];
                    int best = 0; float bd = 1e9f;
                    for (int k = 0; k < 4; k++) { float d = glm::length(cornerPos(l, k) - vec2(p.pos.x, p.pos.z)); if (d < bd) { bd = d; best = k; } }
                    // walk back to the nearest corner of a block, then carry on around it
                    p.corner = best; p.target = cornerPos(l, best, p.laneOff);
                    p.dir = rng.chance(0.5f) ? 1 : -1;
                    p.state = Ped::Walk;
                } else p.panic = 3.f;
            }
        } else {
            vec2 here(p.pos.x, p.pos.z);
            vec2 to = p.target - here;
            float d = glm::length(to);
            if (d < 0.35f) nextTarget(p);
            else {
                float pace = p.speed;
                if (p.state == Ped::Cross)
                    for (auto& o : obs) { // look before stepping out in front of a car; already in its way: run
                        vec2 ov(o.vel.x, o.vel.z), rel(p.pos.x - o.pos.x, p.pos.z - o.pos.z);
                        float os = glm::length(ov);
                        if (os < 2.5f || std::fabs(o.pos.y - p.pos.y) > 3.f) continue;
                        ov /= os;
                        float ahead = glm::dot(rel, ov) - o.half.z, lat = rel.x * ov.y - rel.y * ov.x;
                        if (ahead < -1.f || ahead > os * 2.4f + 2.f) continue;
                        vec2 dir = to / d;
                        float closing = -(dir.x * ov.y - dir.y * ov.x) * (lat > 0 ? 1.f : -1.f);
                        float edge = o.half.x + 0.5f;
                        if (std::fabs(lat) < edge) { pace = 4.6f; break; }
                        if (closing > 0.2f && std::fabs(lat) < edge + 3.f) { pace = 0; break; }
                    }
                vec2 step = to / d * std::min(d, pace * dt);
                p.pos.x += step.x; p.pos.z += step.y;
            }
            float g = p.state == Ped::Cross ? world->heightAt(p.pos.x, p.pos.z) + 0.04f : world->sidewalks[p.loop].y;
            if (p.state == Ped::Cross) g = std::max(g, groundAt(p));
            p.pos.y += (g - p.pos.y) * saturate(dt * 12.f);
            p.vel = (p.pos - prev) / std::max(dt, 1e-4f);
        }
        // out of any car he has ended up inside
        for (auto& c : cars) {
            vec3 l = glm::conjugate(c.rot) * (p.pos - c.center);
            float px = c.half.x + 0.3f - std::fabs(l.x), pz = c.half.z + 0.3f - std::fabs(l.z);
            if (px <= 0 || pz <= 0 || std::fabs(p.pos.y - c.center.y) > c.half.y + 1.f) continue;
            vec3 out = px < pz ? vec3(l.x >= 0 ? px : -px, 0, 0) : vec3(0, 0, l.z >= 0 ? pz : -pz);
            out = c.rot * out; out.y = 0;
            p.pos += out;
        }
        // separation from other peds and the player
        if (onFoot) {
            vec2 d(p.pos.x - pp.x, p.pos.z - pp.z);
            float l = glm::length(d);
            if (l < 0.6f && l > 0.01f) { p.pos.x += d.x / l * (0.6f - l); p.pos.z += d.y / l * (0.6f - l); }
        }
        vec3 mv = p.pos - prev; mv.y = 0;
        float hs = glm::length(mv) / std::max(dt, 1e-4f);
        if (hs > 0.2f && !(p.state == Ped::Police && (p.aiming || p.diveT >= 0))) {
            float ty = std::atan2(mv.x, mv.z);
            p.yaw += wrapAngle(ty - p.yaw) * expDecay(10.f, dt);
        }
        p.pose.speed = p.diveT >= 0 ? 0.f : hs;
        p.pose.phase += hs * dt * (hs > 6 ? 1.55f : 1.85f);
    }
    // ped–ped separation (cheap n^2; n is small)
    for (size_t i = 0; i < peds.size(); i++)
        for (size_t j = i + 1; j < peds.size(); j++) {
            Ped &a = peds[i], &b = peds[j];
            if (!a.alive() || !b.alive() || a.state == Ped::Down || b.state == Ped::Down) continue;
            vec2 d(a.pos.x - b.pos.x, a.pos.z - b.pos.z);
            float l = glm::length(d);
            if (l < 0.55f && l > 0.001f) {
                vec2 push = d / l * (0.55f - l) * 0.5f;
                // step sideways rather than straight back so walkers slip past each other
                vec2 sidev(-push.y, push.x);
                a.pos.x += push.x + sidev.x * 0.5f; a.pos.z += push.y + sidev.y * 0.5f;
                b.pos.x -= push.x + sidev.x * 0.5f; b.pos.z -= push.y + sidev.y * 0.5f;
            }
        }
    // despawn far / old bodies
    peds.erase(std::remove_if(peds.begin(), peds.end(), [&](const Ped& p) {
        float d = glm::length(p.pos - pp);
        return d > (p.cop || p.gang ? 260.f : 145.f) || (p.state == Ped::Dead && p.timer > 90.f) || p.pos.y < -5.f;
    }), peds.end());
}

void PedSystem::render(Renderer& r, GpuMesh* cube, dvec3 cam) const {
    vec3 c(cam);
    for (auto& p : peds) {
        float d = glm::length(p.pos - c);
        if (d > 160.f) continue;
        mat4 root = glm::translate(mat4(1.f), p.pos + vec3(0, 0.14f * p.fall, 0));
        float yaw = p.fall > 0 ? p.fallYaw : p.yaw;
        root = glm::rotate(root, yaw, vec3(0, 1, 0));
        if (p.fall > 0) root = glm::rotate(root, -p.fall * PI * 0.5f, vec3(1, 0, 0));
        else if (p.dive > 0) root = glm::rotate(glm::translate(root, vec3(0, 0.16f * p.dive, 0)), p.dive * PI * 0.46f, vec3(1, 0, 0));
        root = glm::scale(root, vec3(p.scale));
        drawHuman(r, cube, root, p.pose, p.outfit, cam);
        if (p.state == Ped::Dead && p.timer > 0.6f) {
            // blood pool spreading under the body
            float k = std::min(1.f, (p.timer - 0.6f) / 6.f);
            vec3 bp = p.pos + glm::angleAxis(p.fallYaw, vec3(0, 1, 0)) * vec3(0, 0, -0.8f);
            mat4 m = glm::translate(mat4(1.f), vec3(bp.x, p.pos.y + 0.02f, bp.z)) * glm::rotate(mat4(1.f), p.fallYaw, vec3(0, 1, 0)) *
                     glm::scale(mat4(1.f), vec3(0.5f + 0.9f * k, 0.01f, 0.8f + 1.0f * k));
            InstanceData inst = makeInstance(m, cam);
            inst.color = vec4(0.25f, 0.01f, 0.01f, 1);
            inst.params.y = MAT_PAINT + 1; // glossy
            r.draw(cube, inst, false);
        }
    }
    for (auto& pk : pickups) {
        float t = pk.age;
        mat4 m = glm::translate(mat4(1.f), pk.pos + vec3(0, 0.25f + 0.1f * std::sin(t * 3.f), 0)) * glm::rotate(mat4(1.f), t * 2.f, vec3(0, 1, 0)) *
                 glm::scale(mat4(1.f), vec3(0.35f, 0.18f, 0.2f));
        InstanceData inst = makeInstance(m, cam);
        inst.color = vec4(0.1f, 0.8f, 0.2f, 1);
        inst.params.x = 1.5f;
        r.draw(cube, inst, false);
    }
}
