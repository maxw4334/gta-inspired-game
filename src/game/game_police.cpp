// Police and the wanted level.
//
// Crimes that someone sees raise "heat"; heat sets the star level (1-5). Police cars are sent in from out of view,
// route over the road graph toward where the player was last seen, chase directly when close, and drop their
// officers, who run in and shoot (from 3 stars, or whenever the player is armed and shooting) or try to cuff the
// player at 1-2 stars. Breaking line of sight with every officer for long enough loses the cops, as does a
// Pay 'n' Spray they didn't see you enter.
#include "game/game.h"
#include "render/ui.h"
#include <algorithm>
#include <queue>

namespace {
const float STAR_HEAT[6] = {0, 1, 120, 300, 600, 1000};
float loseTime(int stars) { return 8.f + 4.f * stars; }
}

// ------------------------------------------------------------------ helpers

bool Game::lineOfSight(vec3 a, vec3 b) {
    vec3 d = b - a;
    float len = glm::length(d);
    if (len < 0.5f) return true;
    RayHit h = physics.castRay(a, d / len, len, true);
    return !h.hit || h.fraction * len > len - 0.6f;
}

int Game::nearestNode(vec2 p) const {
    int best = -1; float bd = 1e18f;
    const auto& N = world.data.nodes;
    for (size_t i = 0; i < N.size(); i++) {
        if (world.data.nodeEdges[i].empty()) continue;
        vec2 d = N[i].pos - p;
        float dd = glm::dot(d, d);
        if (dd < bd) { bd = dd; best = (int)i; }
    }
    return best;
}

// Dijkstra over the road graph (a few hundred nodes). Returns node positions from the start node to the goal node.
// Ends on the closest point of the closest road to `to` (not just the closest junction), so a car
// never tries to cut through a block to reach a target that sits mid-block.
std::vector<vec2> Game::findRoute(vec2 from, vec2 to) const {
    std::vector<vec2> out;
    const auto& N = world.data.nodes;
    const auto& E = world.data.edges;
    int s = nearestNode(from);
    if (s < 0) return out;
    // closest edge to the target
    int ge = -1; float gd = 1e30f; vec2 gp = to;
    for (size_t i = 0; i < E.size(); i++) {
        vec2 a = N[E[i].a].pos, b = N[E[i].b].pos, ab = b - a;
        float t = clampf(glm::dot(to - a, ab) / std::max(glm::dot(ab, ab), 1e-3f), 0.f, 1.f);
        vec2 q = a + ab * t;
        float d = glm::length(q - to);
        if (d < gd) { gd = d; ge = (int)i; gp = q; }
    }
    int g = ge >= 0 ? E[ge].a : nearestNode(to);
    int g2 = ge >= 0 ? E[ge].b : g;
    if (g < 0) return out;
    std::vector<float> dist(N.size(), 1e30f);
    std::vector<int> prev(N.size(), -1);
    using QE = std::pair<float, int>;
    std::priority_queue<QE, std::vector<QE>, std::greater<QE>> q;
    dist[s] = 0; q.push({0, s});
    while (!q.empty()) {
        auto [d, n] = q.top(); q.pop();
        if (d > dist[n]) continue;
        if ((n == g || n == g2) && dist[g] < 1e29f && dist[g2] < 1e29f) break;
        for (int ei : world.data.nodeEdges[n]) {
            int m = E[ei].a == n ? E[ei].b : E[ei].a;
            float nd = d + glm::length(N[m].pos - N[n].pos) * (E[ei].type == RoadType::Dirt ? 1.6f : 1.f);
            if (nd < dist[m]) { dist[m] = nd; prev[m] = n; q.push({nd, m}); }
        }
    }
    // enter the goal edge from whichever end is cheaper overall
    float c1 = dist[g] + glm::length(N[g].pos - gp), c2 = dist[g2] + glm::length(N[g2].pos - gp);
    int end = c2 < c1 ? g2 : g;
    if (prev[end] < 0 && end != s) return out;
    for (int n = end; n >= 0; n = prev[n]) out.push_back(N[n].pos);
    std::reverse(out.begin(), out.end());
    // already driving along the goal edge: drop the junction we would otherwise turn back to
    if (out.size() == 1 && ge >= 0) {
        vec2 a = N[E[ge].a].pos, ab = N[E[ge].b].pos - a;
        float t = clampf(glm::dot(from - a, ab) / std::max(glm::dot(ab, ab), 1e-3f), 0.f, 1.f);
        if (glm::length(a + ab * t - from) < 10.f) out.clear();
    }
    if (glm::length(gp - (out.empty() ? from : out.back())) > 4.f) out.push_back(gp);
    return out;
}

void Game::eraseVehicle(Vehicle* v) {
    if (v == current) return;
    for (auto& u : units) if (u.car == v) u.car = nullptr;
    for (size_t i = 0; i < vehicles.size(); i++)
        if (vehicles[i].v.get() == v) {
            if (vehicles[i].slot >= 0) slots[vehicles[i].slot].spawned = false;
            vehicles.erase(vehicles.begin() + i);
            return;
        }
}

// ------------------------------------------------------------------ wanted level

void Game::reportCrime(float heat, int minStars, vec3 at, bool copMustSee) {
    if (wastedTimer >= 0 || bustedTimer >= 0) return;
    bool witnessed = wantedStars > 0 && copsSeePlayer;
    // an officer who can see it
    if (!witnessed)
        for (auto& p : peds.peds)
            if (p.cop && p.alive() && glm::length(p.pos - at) < 70.f && lineOfSight(p.pos + vec3(0, 1.6f, 0), at + vec3(0, 1.2f, 0))) { witnessed = true; break; }
    if (!witnessed)
        for (auto& u : units)
            if (u.car && u.inCar > 0 && glm::length(u.car->position() - at) < 80.f && lineOfSight(u.car->position() + vec3(0, 1.2f, 0), at + vec3(0, 1.2f, 0))) { witnessed = true; break; }
    // or a bystander who calls it in
    if (!witnessed && !copMustSee)
        for (auto& p : peds.peds)
            if (!p.cop && p.alive() && p.state != Ped::Down && glm::length(p.pos - at) < 38.f) { witnessed = true; break; }
    if (!witnessed && wantedStars == 0) return;
    int before = wantedStars;
    wantedHeat += heat;
    int stars = std::max(wantedStars, minStars);
    for (int s = 5; s >= 1; s--) if (wantedHeat >= STAR_HEAT[s]) { stars = std::max(stars, s); break; }
    wantedStars = std::min(stars, 5);
    if (wantedStars > 0 && before == 0) { lastSeenPos = at; unseenTime = 0; unitSpawnTimer = 1.f; wantedSpotted = false; dispatchTimer = 6.f; }
    if (wantedStars > before) wantedHeat = std::max(wantedHeat, STAR_HEAT[wantedStars]);
    if (witnessed) { lastSeenPos = playerTargetPos(); unseenTime = std::min(unseenTime, 2.f); }
}

void Game::clearWanted(const char* msg) {
    if (wantedStars > 0 && msg) showToast(msg, 3.f);
    wantedStars = 0; wantedHeat = 0; unseenTime = 0; bustTimer = 0;
    for (auto& u : units) if (u.mode == PoliceUnit::Chase) u.mode = PoliceUnit::Leave;
}

void Game::policeCarTaken(Vehicle* v) {
    for (auto& u : units) {
        if (u.car != v) continue;
        // anyone still inside jumps out
        for (int k = 0; k < 2; k++)
            if (u.inCar > 0 && u.cops[k] == 0) {
                vec3 side = v->rotation() * vec3((k ? -1.f : 1.f) * (v->def.size.x * 0.5f + 0.8f), 0, 0.3f);
                u.cops[k] = peds.spawnCop(v->position() + side + vec3(0, -0.4f, 0), player.yaw, u.weapon, (int)(&u - units.data()));
                u.inCar--;
            }
        u.inCar = 0;
        u.car = nullptr;
        u.mode = PoliceUnit::OnFoot;
    }
    for (auto& e : vehicles) if (e.v.get() == v) e.police = false;
    reportCrime(60.f, 2, v->position(), true);
}

// ------------------------------------------------------------------ units

bool Game::spawnPoliceUnit(vec3 pp) {
    vec3 pos; float yaw; DriverAI dummy;
    if (!traffic.pickSpawn(pp, vec3(cam.pos), cam.forward, 70.f, 160.f, aiRng, pos, yaw, dummy) &&
        !traffic.pickSpawn(pp, vec3(cam.pos), cam.forward, 60.f, 240.f, aiRng, pos, yaw, dummy)) return false;
    // face the way that leads to the player (the lane direction may point away; a cop car doesn't care)
    {
        std::vector<vec2> r = findRoute(vec2(pos.x, pos.z), vec2(pp.x, pp.z));
        vec2 p2(pos.x, pos.z), to(pp.x, pp.z);
        if (r.size() >= 2) {
            vec2 a = r[0], ab = r[1] - a;
            float t = glm::dot(p2 - a, ab) / std::max(glm::dot(ab, ab), 1e-3f);
            to = (t > 0.f && t < 1.f && glm::length(a + ab * t - p2) < 12.f) ? r[1] : r[0]; // on the first leg: head along it
        } else if (r.size() == 1) to = r[0];
        vec2 dir = to - p2;
        if (glm::dot(dir, vec2(std::sin(yaw), std::cos(yaw))) < 0) yaw += PI;
    }
    for (auto& e : vehicles) if (glm::length(e.v->position() - pos) < 10.f) return false;
    RayHit g = physics.castRay(pos + vec3(0, 6, 0), vec3(0, -1, 0), 12, true);
    if (g.hit) pos.y = g.point.y;
    const VehicleDef* d = vehicleLib.get("police");
    Vehicle* v = spawnVehicle(*d, pos + vec3(0, 0.15f, 0), yaw, d->colors[0], -1);
    v->occupied = true;
    vehicles.back().police = true;
    PoliceUnit u;
    u.car = v;
    u.weapon = wantedStars >= 4 ? W_SMG : W_PISTOL;
    units.push_back(std::move(u));
    return true;
}

void Game::policeDrive(PoliceUnit& u, float dt, VehicleInput& vi) {
    Vehicle& v = *u.car;
    vec3 p = v.position();
    vec2 p2(p.x, p.z);
    bool chasing = u.mode == PoliceUnit::Chase && wantedStars > 0;
    vec3 tgt3 = chasing ? (copsSeePlayer ? playerTargetPos() + (current ? current->velocity() * 0.5f : vec3(0)) : lastSeenPos) : u.wander;
    vec2 tgt(tgt3.x, tgt3.z);
    float dist = glm::length(tgt - p2);
    bool direct = chasing && dist < 55.f && copsSeePlayer;

    // lost them: once at the last-seen spot (or as close as the roads go), sweep nearby streets
    if (chasing && !copsSeePlayer) {
        bool routeDone = !u.route.empty() && u.routeAt + 1 >= u.route.size();
        if (u.searchTimer < 0 && (dist < 22.f || (routeDone && dist < 90.f))) u.searchTimer = 0.f;
        if (u.searchTimer >= 0) {
            u.searchTimer -= dt;
            if (u.searchTimer <= 0 || glm::length(vec2(u.search.x, u.search.z) - p2) < 15.f) {
                vec2 ls(lastSeenPos.x, lastSeenPos.z), pick = ls;
                const auto& N = world.data.nodes;
                for (int tries = 0; tries < 24 && !N.empty(); tries++) {
                    const RoadNode& n = N[aiRng.range(0.f, (float)N.size() - 0.01f)];
                    float d = glm::length(n.pos - ls);
                    if (d > 40.f && d < 130.f && glm::length(n.pos - p2) > 30.f) { pick = n.pos; break; }
                }
                u.search = vec3(pick.x, 0, pick.y);
                u.searchTimer = 14.f;
                u.routeTimer = 0;
            }
            tgt3 = u.search; tgt = vec2(tgt3.x, tgt3.z); dist = glm::length(tgt - p2);
        }
    } else u.searchTimer = -1.f;

    // waypoint along the road graph
    vec2 aim = tgt;
    if (!direct) {
        u.routeTimer -= dt;
        if (u.routeTimer <= 0 || u.route.empty()) {
            u.route = findRoute(p2, tgt);
            u.route.push_back(tgt);
            u.routeAt = 0;
            u.routeTimer = 2.f;
            // skip nodes behind us
            // already past the start junction, on the first leg: skip it
            if (u.route.size() >= 2) {
                vec2 a = u.route[0], ab = u.route[1] - a;
                float t = glm::dot(p2 - a, ab) / std::max(glm::dot(ab, ab), 1e-3f);
                if (t > 0.f && t < 1.f && glm::length(a + ab * t - p2) < 12.f) u.routeAt = 1;
            }
        }
        while (u.routeAt + 1 < u.route.size() && glm::length(u.route[u.routeAt] - p2) < 9.f + v.speed() * 0.35f) u.routeAt++;
        aim = u.route[std::min(u.routeAt, u.route.size() - 1)];
    }
    vec3 f3 = v.forward();
    vec2 fwd = glm::normalize(vec2(f3.x, f3.z) + vec2(1e-5f, 0));
    vec2 right(-fwd.y, fwd.x);
    vec2 tr = aim - p2;
    float ang = std::atan2(glm::dot(tr, right), glm::dot(tr, fwd));
    float steer = clampf(ang / v.def.maxSteer * 1.6f, -1.f, 1.f);

    // speed
    float want;
    if (!chasing) want = 17.f;
    else if (direct) {
        if (current && current->speed() > 5.f) want = current->speed() + 8.f + (dist > 20.f ? 10.f : 0.f); // run them down
        else want = clampf(dist * 0.9f - (current ? 8.f : 5.f), 0.f, 24.f);   // pull up near a stopped car / someone on foot
    } else want = u.searchTimer >= 0 ? 15.f : 31.f; // cruise while searching
    want = std::min(want, std::max(6.f, 33.f - std::fabs(ang) * 32.f));         // slow for corners
    if (std::fabs(ang) > 1.6f && !direct) want = std::min(want, 6.f);
    // don't plough through traffic at full speed (push past slowly instead)
    for (auto& b : trafficBodies) {
        if (b.id == &v || (current && b.id == current)) continue;
        vec2 rel(b.pos.x - p.x, b.pos.z - p.z);
        float ahead = glm::dot(rel, fwd);
        if (ahead < 0 || ahead > 16.f) continue;
        if (std::fabs(glm::dot(rel, right)) > 2.1f + b.radius * 0.15f) continue; // radius is a half-length: lateral needs ~ the widths
        float theirs = std::max(0.f, glm::dot(vec2(b.vel.x, b.vel.z), fwd));
        if (direct && b.id == current) continue; // that's the one we're after
        // pass it: aim for a point beside it, on whichever side has more room (usually the oncoming lane)
        float latSide = glm::dot(rel, right) > 0 ? -1.f : 1.f;
        vec2 pass = p2 + fwd * std::max(ahead + 6.f, 10.f) + right * (latSide * 3.6f);
        vec2 tp = pass - p2;
        float pang = std::atan2(glm::dot(tp, right), glm::dot(tp, fwd));
        steer = clampf(pang / v.def.maxSteer * 1.6f, -1.f, 1.f);
        want = std::min(want, std::max(8.f, theirs + 6.f));
    }
    float fs = v.forwardSpeed();
    // stuck against something: back up and turn
    if (u.reverse > 0) {
        u.reverse -= dt;
        vi = {0, 0.8f, -steer, false};
        return;
    }
    if (want > 3.f && std::fabs(fs) < 1.f) u.stuck += dt; else u.stuck = std::max(0.f, u.stuck - dt * 2.f);
    if (u.stuck > 1.6f) { u.stuck = 0; u.reverse = 1.3f; }
    float err = want - fs;
    vi.steer = steer;
    vi.throttle = err > 0 ? clampf(err * 0.4f, 0.f, 1.f) : 0.f;
    vi.brake = err < -1.f ? clampf(-err * 0.3f, 0.f, 1.f) : 0.f;
    vi.handbrake = false;
    if (want < 0.5f && std::fabs(fs) < 1.f) { vi.throttle = 0; vi.brake = 0; vi.handbrake = true; }
}

void Game::copShoot(Ped& c, float dist, float dt) {
    c.fireTimer -= dt;
    if (c.fireTimer > 0 || c.pose.aim < 0.7f) return;
    bool smg = c.weapon == W_SMG;
    c.fireTimer = smg ? aiRng.range(0.18f, 0.4f) : aiRng.range(0.7f, 1.3f);
    vec3 f(std::sin(c.yaw), 0, std::cos(c.yaw)), right(-f.z, 0, f.x);
    vec3 muzzle = c.pos + vec3(0, 1.45f * c.scale, 0) + right * 0.27f + f * 0.7f;
    vec3 target = playerTargetPos() + vec3(0, current ? 0.6f : 1.1f, 0);
    float pspd = current ? current->speed() : glm::length(vec2(player.velocity.x, player.velocity.z));
    // accuracy settles in over the first few seconds an officer has eyes on the player
    float settle = clampf(c.seenTimer / 4.f, 0.25f, 1.f);
    float chance = clampf(0.5f - dist * 0.012f, 0.08f, 0.5f) * (pspd > 4.f ? 0.55f : 1.f) * (wantedStars >= 4 ? 1.2f : 1.f) * settle;
    bool hit = aiRng.chance(chance);
    vec3 point = target;
    if (!hit) point += vec3(aiRng.range(-1.5f, 1.5f), aiRng.range(-0.8f, 1.2f), aiRng.range(-1.5f, 1.5f));
    vec3 dir = glm::normalize(point - muzzle);
    if (hit) {
        if (current) {
            damageVehicle(current, smg ? 18.f : 28.f, point, dir);
            if (aiRng.chance(0.2f)) hurtPlayer(smg ? 4.f : 6.f);
        } else {
            hurtPlayer(smg ? aiRng.range(4.f, 7.f) : aiRng.range(6.f, 10.f));
        }
    } else {
        RayHit h = physics.castRay(muzzle, dir, glm::length(point - muzzle) + 25.f, false, player.innerBody());
        if (h.hit) { point = h.point; effects.impact(point, h.normal, vehicleForBody(h.body) != nullptr); }
        else point = muzzle + dir * 60.f;
    }
    effects.muzzle(muzzle, dir, 0.8f);
    effects.tracer(muzzle, point);
    peds.alarm(c.pos, 30.f);
    if (audioOk) {
        float d = glm::length(c.pos - vec3(cam.pos));
        audio.params.shotKind = smg ? 2 : 1;
        audio.params.shotVol = saturate(1.1f - d / 140.f) * 0.9f;
        audio.params.shotSeq++;
    }
}

void Game::finishBust() {
    vec3 at = world.data.spawnPos;
    for (auto& l : world.data.landmarks) if (l.type == LandmarkType::Police) at = l.pos + vec3(0, 0.2f, 2.f);
    RayHit h = physics.castRay(at + vec3(0, 30, 0), vec3(0, -1, 0), 60, true);
    if (h.hit) at.y = h.point.y + 0.05f;
    player.teleport(at, 0);
    int fine = std::min(money, 100 + 150 * wantedStars);
    money -= fine;
    // everything but the pistol is confiscated
    for (int w = W_SMG; w < W_COUNT; w++) { arsenal.owned[w] = false; arsenal.clip[w] = arsenal.reserve[w] = 0; }
    if (arsenal.owned[W_PISTOL]) arsenal.reserve[W_PISTOL] = std::min(arsenal.reserve[W_PISTOL], 24);
    arsenal.select(arsenal.owned[W_PISTOL] ? W_PISTOL : W_FIST);
    if (!arsenal.owned[arsenal.current]) arsenal.current = W_FIST;
    playerArmor = 0;
    grenades.clear();
    bustedTimer = -1;
    clearWanted(nullptr);
    // the units on scene go home
    for (auto& u : units) u.mode = PoliceUnit::Leave;
    showToast("Released from Police HQ. Fine: $" + std::to_string(fine) + ", weapons confiscated", 5.f);
}

void Game::updatePolice(float dt) {
    vec3 pp = playerTargetPos();
    crimeCooldown -= dt; ramCooldown -= dt;

    // ---- crimes noticed this frame
    if (peds.copsRunOver > 0) reportCrime(90.f * peds.copsRunOver, 2, pp);
    else if (peds.runOverKilled > 0) reportCrime(45.f * peds.runOverKilled, 1, pp);
    else if (peds.runOverByPlayer > 0) reportCrime(20.f * peds.runOverByPlayer, 1, pp);
    if (current && current->lastImpact > 2.5f && ramCooldown <= 0)
        for (auto& u : units)
            if (u.car && glm::length(u.car->position() - current->position()) < 7.f) { reportCrime(25.f, 1, pp, true); ramCooldown = 2.f; break; }

    // ---- can any officer see the player?
    losTimer -= dt;
    if (losTimer <= 0) {
        losTimer = 0.2f;
        copsSeePlayer = false;
        vec3 chest = pp + vec3(0, current ? 0.8f : 1.2f, 0);
        for (auto& c : peds.peds) {
            if (!c.cop || !c.alive()) continue;
            float d = glm::length(c.pos - pp);
            bool sees = d < 65.f && c.state != Ped::Down && lineOfSight(c.pos + vec3(0, 1.6f, 0), chest);
            c.seenTimer = sees ? c.seenTimer + 0.2f : 0.f;
            if (sees) copsSeePlayer = true;
        }
        for (auto& u : units)
            if (u.car && u.inCar > 0 && glm::length(u.car->position() - pp) < 85.f && lineOfSight(u.car->position() + vec3(0, 1.3f, 0), chest))
                copsSeePlayer = true;
    }
    if (wantedStars > 0) {
        if (copsSeePlayer) { lastSeenPos = pp; unseenTime = 0; wantedSpotted = true; }
        else {
            unseenTime += dt;
            if (!wantedSpotted) {
                // units are still on their way: dispatch keeps passing on where the player was reported,
                // and the stars only time out if nobody finds them for a long while
                dispatchTimer -= dt;
                if (dispatchTimer <= 0) { dispatchTimer = 6.f; lastSeenPos = pp; for (auto& u : units) u.routeTimer = 0; }
                if (unseenTime > 50.f + 10.f * wantedStars) clearWanted("The cops gave up looking");
            } else if (unseenTime > loseTime(wantedStars)) clearWanted("You lost the cops");
        }
    }

    // ---- send units
    int active = 0;
    for (auto& u : units) if (u.mode != PoliceUnit::Leave) active++;
    int want = std::min(wantedStars, traffic.maxCars >= 20 ? 5 : 3);
    unitSpawnTimer -= dt;
    if (wantedStars > 0 && active < want && unitSpawnTimer <= 0) unitSpawnTimer = spawnPoliceUnit(pp) ? 3.5f : 0.3f;

    // ---- units
    for (size_t ui_ = 0; ui_ < units.size(); ui_++) {
        PoliceUnit& u = units[ui_];
        if (u.car && (u.car->wrecked || u.car == current)) {
            if (u.car == current) policeCarTaken(u.car);
            else { u.car = nullptr; u.inCar = 0; } // burned with the car
        }
        if (u.mode == PoliceUnit::Leave && wantedStars > 0 && u.car && u.inCar == 2) u.mode = PoliceUnit::Chase; // back on duty
        // officers leave the car near the player
        if (u.mode == PoliceUnit::Chase && u.car && wantedStars > 0) {
            float d = glm::length(u.car->position() - pp);
            bool slowTarget = !current || current->speed() < 4.f;
            if (d < 24.f && u.car->speed() < 2.5f && slowTarget && copsSeePlayer) u.exitDelay += dt; else u.exitDelay = 0;
            if (u.exitDelay > 0.4f) {
                for (int k = 0; k < 2; k++) {
                    vec3 side = u.car->rotation() * vec3((k ? -1.f : 1.f) * (u.car->def.size.x * 0.5f + 0.7f), 0, 0.3f * (k ? -1.f : 1.f));
                    float yaw = std::atan2(pp.x - u.car->position().x, pp.z - u.car->position().z);
                    u.cops[k] = peds.spawnCop(u.car->position() + side + vec3(0, -0.45f, 0), yaw, u.weapon, (int)ui_);
                }
                u.inCar = 0;
                u.mode = PoliceUnit::OnFoot;
            }
        }
        // officers on foot
        int alive = 0, boarding = 0;
        for (int k = 0; k < 2; k++) {
            if (!u.cops[k]) continue;
            Ped* c = peds.find(u.cops[k]);
            if (!c || c->state == Ped::Dead) { u.cops[k] = 0; continue; }
            alive++;
            if (c->state != Ped::Police) continue; // knocked down
            float d = glm::length(c->pos - pp);
            vec3 door = u.car ? u.car->position() + u.car->rotation() * vec3((k ? -1.f : 1.f) * (u.car->def.size.x * 0.5f + 0.7f), -0.4f, 0) : vec3(0);
            bool getBackIn = u.car && (wantedStars == 0 || (current && current->speed() > 6.f && d > 30.f));
            if (getBackIn) {
                c->aiming = false;
                c->goal = door;
                c->copMove = wantedStars > 0 ? 1 : 2;
                if (glm::length(c->pos - door) < 1.6f) { peds.remove(u.cops[k]); u.cops[k] = 0; u.inCar++; alive--; }
                else boarding++;
                continue;
            }
            if (wantedStars == 0) { c->aiming = false; c->copMove = 0; continue; } // no car: just stand there
            bool sees = c->seenTimer > 0;
            // 1 star: they only shoot back; 2: also at a getaway car; 3+: on sight
            bool playerArmed = !current && arsenal.current != W_FIST && arsenal.current != W_GRENADE && (aimingNow() || fireHold > 0);
            bool shoot = sees && d < 32.f && (wantedStars >= 3 || playerArmed || (wantedStars == 2 && current && current->speed() > 4.f));
            if (shoot) {
                c->copMove = d > 18.f ? 2 : 0;
                c->goal = pp;
                c->aiming = true;
                c->aimYaw = std::atan2(pp.x - c->pos.x, pp.z - c->pos.z);
                copShoot(*c, d, dt);
            } else {
                // close in (to cuff at 1-2 stars), or head for where the player was last seen
                c->aiming = false;
                c->goal = sees ? pp : lastSeenPos;
                c->copMove = d > 1.1f ? 1 : 0;
                if (d < 6.f && !sees) c->copMove = 2;
            }
        }
        if (u.mode == PoliceUnit::OnFoot && u.car && alive == 0 && u.inCar > 0) u.mode = wantedStars > 0 ? PoliceUnit::Chase : PoliceUnit::Leave;
        if (u.mode == PoliceUnit::OnFoot && u.car && u.inCar == 2) u.mode = wantedStars > 0 ? PoliceUnit::Chase : PoliceUnit::Leave;
        if (u.mode == PoliceUnit::Leave && u.car && u.inCar == 2) {
            u.wanderTimer -= dt;
            if (u.wanderTimer <= 0 || glm::length(vec2(u.wander.x - u.car->position().x, u.wander.z - u.car->position().z)) < 15.f) {
                // drive off somewhere away from the player
                vec3 away = u.car->position() - pp; away.y = 0;
                if (glm::length(away) < 1.f) away = vec3(1, 0, 0);
                u.wander = u.car->position() + glm::normalize(away) * 300.f + vec3(aiRng.range(-150, 150), 0, aiRng.range(-150, 150));
                u.wanderTimer = 20.f;
                u.route.clear();
            }
        }
        (void)boarding;
    }
    // despawn units far away (and their officers); forget empty ones
    for (size_t i = 0; i < units.size();) {
        PoliceUnit& u = units[i];
        float d = u.car ? glm::length(u.car->position() - pp) : 0.f;
        bool tooFar = u.car && d > (u.mode == PoliceUnit::Leave ? 170.f : 280.f);
        if (tooFar) {
            for (auto id : u.cops) if (id) peds.remove(id);
            eraseVehicle(u.car);
            u.car = nullptr;
            u.cops[0] = u.cops[1] = 0;
        }
        bool anyCop = false;
        for (auto id : u.cops) if (id && peds.find(id)) anyCop = true;
        if (!u.car && !anyCop) {
            // leave the officer ids valid for the others: units are only referenced by index on the cops, unused here
            units.erase(units.begin() + i);
        } else i++;
    }

    // ---- busted (1-2 stars: an officer gets hold of you)
    if (wantedStars > 0 && wantedStars <= 2 && wastedTimer < 0 && bustedTimer < 0) {
        bool grabbed = false;
        for (auto& c : peds.peds) {
            if (!c.cop || c.state != Ped::Police) continue;
            float d = glm::length(vec2(c.pos.x - pp.x, c.pos.z - pp.z));
            if (!current && d < 1.5f && glm::length(vec2(player.velocity.x, player.velocity.z)) < 2.5f) grabbed = true;
            if (current && d < 3.2f && current->speed() < 1.f) grabbed = true;
        }
        bustTimer = grabbed ? bustTimer + dt : std::max(0.f, bustTimer - dt * 2.f);
        if (bustTimer > (current ? 1.5f : 0.9f)) {
            if (current) exitVehicle();
            bustedTimer = 4.f;
            bustTimer = 0;
            if (audioOk) audio.params.impact = 0.5f;
        }
    }
    if (bustedTimer >= 0) {
        bustedTimer -= dt;
        if (bustedTimer < 0) finishBust();
    }

    // ---- siren sound from the nearest pursuing car
    if (audioOk) {
        float best = 1e9f;
        for (auto& u : units) if (u.car && u.mode == PoliceUnit::Chase && wantedStars > 0) best = std::min(best, glm::length(u.car->position() - vec3(cam.pos)));
        float vol = best < 1e8f ? std::pow(saturate(1.f - best / 260.f), 1.6f) : 0.f;
        audio.params.siren = vol;
        audio.params.sirenYelp = best < 45.f ? 1.f : 0.f;
    }
}

// Light bars: flashing red / blue on pursuing cars; the nearest one lights the street at night.
void Game::renderSirens(Lighting& L) {
    float t = (float)gameTime;
    float bestD = 1e9f; vec3 bestP(0); bool red = false;
    for (auto& e : vehicles) {
        if (!e.police) continue;
        Vehicle* v = e.v.get();
        bool on = false;
        for (auto& u : units) if (u.car == v && wantedStars > 0 && u.mode != PoliceUnit::Leave) on = true;
        if (!on || v->wrecked) continue;
        float bh = (v->def.size.y - v->def.clearance) * 0.5f;
        float roofY = bh - 0.04f + 0.1f, cabZ = -v->def.size.z * 0.04f;
        int phase = (int)(t * 6.f) % 4; // R R B B pattern with a gap
        bool rOn = phase == 0 || phase == 1, bOn = phase == 2 || phase == 3;
        if ((int)(t * 24.f) % 2 == 0) { rOn = rOn && true; bOn = bOn && true; }
        vec3 p = v->interpPosition(alpha);
        quat q = v->interpRotation(alpha);
        for (int k = 0; k < 2; k++) {
            bool lit = k == 0 ? rOn : bOn;
            mat4 m = glm::translate(mat4(1.f), p) * glm::mat4_cast(q) * glm::translate(mat4(1.f), vec3(k == 0 ? -0.32f : 0.32f, roofY + 0.005f, cabZ)) *
                     glm::scale(mat4(1.f), vec3(0.62f, 0.15f, 0.27f) * 1.02f);
            InstanceData inst = makeInstance(m, cam.pos);
            inst.color = k == 0 ? vec4(1.f, 0.05f, 0.08f, 1) : vec4(0.1f, 0.25f, 1.f, 1);
            inst.params.x = lit ? 12.f : 0.4f;
            renderer->draw(cube, inst, false);
        }
        float d = glm::length(p - vec3(cam.pos));
        if (d < bestD) { bestD = d; bestP = q * vec3(0, roofY + 0.4f, cabZ) + p; red = rOn; }
    }
    // the street-lighting flash, only when no explosion or gunfire is using the light this frame
    if (bestD < 60.f && L.pointRadius <= 0.f) {
        float night = saturate(L.cityLights);
        if (night > 0.05f) {
            L.pointPos = bestP;
            L.pointColor = (red ? vec3(2.4f, 0.15f, 0.2f) : vec3(0.2f, 0.45f, 2.6f)) * night;
            L.pointRadius = 16.f;
        }
    }
}

// Five stars under the money; they flash while the cops have lost sight of you.
void Game::drawWantedHud(float x, float y, float s) {
    if (wantedStars <= 0 && bustedTimer < 0) return;
    float r = 15 * s, gap = 34 * s;
    bool blink = !copsSeePlayer && wantedSpotted && wantedStars > 0;
    float a = blink ? 0.45f + 0.55f * (0.5f + 0.5f * std::sin((float)gameTime * 9.f)) : 1.f;
    for (int i = 0; i < 5; i++) {
        float cx = x - r - (4 - i) * gap, cy = y + r;
        bool filled = i < wantedStars;
        vec4 col = filled ? vec4(1.f, 0.92f, 0.55f, a) : vec4(0.f, 0.f, 0.f, 0.35f);
        vec2 pts[10];
        for (int k = 0; k < 10; k++) {
            float ang = -PI * 0.5f + k * PI / 5.f;
            float rr = k % 2 == 0 ? r : r * 0.45f;
            pts[k] = vec2(cx + std::cos(ang) * rr, cy + std::sin(ang) * rr);
        }
        if (filled) // dark outline
            for (int k = 0; k < 10; k++) ui::triangle(vec2(cx, cy), (pts[k] - vec2(cx, cy)) * 1.18f + vec2(cx, cy), (pts[(k + 1) % 10] - vec2(cx, cy)) * 1.18f + vec2(cx, cy), vec4(0, 0, 0, 0.6f * a));
        for (int k = 0; k < 10; k++) ui::triangle(vec2(cx, cy), pts[k], pts[(k + 1) % 10], col);
    }
}
