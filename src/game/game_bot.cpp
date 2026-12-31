// Test bot (--bot): plays the active job with ordinary player input, so whole missions can be checked without a
// person at the controls (with --fast, many times quicker than real time). Quits a few seconds after the job ends.
#include "game/game.h"
#include "game/footnav.h"
#include <algorithm>

void Game::updateBot(float dt) {
    if (!opts.bot || wastedTimer >= 0 || bustedTimer >= 0) return;
    Actions& a = input->a;
    a = Actions{};
    if (opts.god) { playerHealth = 100; playerArmor = 100; }
    if (!mission.active) {
        if (missionsPassed + missionsFailed > 0 && bannerTimer < 1.f && !racing() && raceQuiet < 0) wantsQuit = true;
        return;
    }
    if (current && current->health < 900.f && opts.god) current->health = 1400.f;
    vec3 pp = playerTargetPos();
    // it drives in straight lines and can't really shake a pursuit: after a minute, call it lost
    botWanted = wantedStars > 0 ? botWanted + dt : 0.f;
    if (opts.god && botWanted > 60.f && mission.type != MissionType::Takedown) { LOGI("  bot: cops called off (cheat)"); clearWanted(nullptr); botWanted = 0; }
    vec3 goal = mission.markerOn ? mission.marker : placeCenter(mission.place);
    bool drive = false, ram = false;
    float stopAt = 1.5f;
    Vehicle* wantCar = nullptr;
    vec3 shootAt(0); bool shoot = false;

    // the nearest enemy still standing
    Ped* foe = nullptr; float fd = 1e9f;
    for (uint32_t id : mission.enemies)
        if (Ped* e = peds.find(id); e && e->alive() && e->state != Ped::Down) {
            float d = glm::length(e->pos - pp) * (id == mission.target ? 0.4f : 1.f);
            if (d < fd) { fd = d; foe = e; }
        }
    auto seen = [&](vec3 q) { return lineOfSight(pp + vec3(0, 1.5f, 0), q); };
    if (foe && !current) {
        vec3 chest = foe->pos + vec3(0, 1.1f - 0.4f * foe->pose.crouch, 0);
        float d = glm::length(foe->pos - pp);
        if (d < 55.f && (seen(chest) || seen(chest + vec3(0, 0.5f, 0)))) { shoot = true; shootAt = chest; }
        else if (mission.type == MissionType::Hit || mission.type == MissionType::Turf || mission.type == MissionType::Takedown) { goal = foe->pos; stopAt = 3.f; }
    }

    switch (mission.type) {
    case MissionType::Steal:
        if (mission.stage == 1 && mission.car) { wantCar = mission.car; goal = mission.car->position(); }
        if (mission.stage == 2) { drive = true; wantCar = mission.car; stopAt = 5.f; }
        break;
    case MissionType::Robbery:
        stopAt = 2.f;
        if (mission.stage == 2) { drive = true; goal = botFlee(pp); }
        break;
    case MissionType::Courier: drive = true; stopAt = 3.f; break;
    case MissionType::Getaway: drive = true; stopAt = 5.f; if (wantedStars > 0) goal = botFlee(pp); break;
    case MissionType::Takedown:
        if (mission.car) {
            drive = true; ram = true;
            goal = mission.car->position() + mission.car->velocity() * 0.5f;
            vec3 tc = mission.car->position() + vec3(0, 0.3f, 0);
            if (!current && glm::length(tc - pp) < 60.f && seen(tc + vec3(0, 0.6f, 0))) { shoot = true; shootAt = tc; }
        } else if (foe) { goal = foe->pos; drive = glm::length(foe->pos - pp) > 45.f; stopAt = 3.f; }
        break;
    default: break;
    }
    if (mission.stage == 0 && glm::length(vec2(goal.x - pp.x, goal.z - pp.z)) > 60.f) drive = true;

    if (drive && !current) {
        // the job's car, or whichever is closest
        Vehicle* v = wantCar;
        if (!v) {
            float bd = 1e9f;
            for (auto& e : vehicles) {
                if (e.v->wrecked || e.v->burnTimer >= 0 || e.v->speed() > 4.f || e.mission) continue;
                float d = glm::length(e.v->position() - pp);
                if (d < bd) { bd = d; v = e.v.get(); }
            }
        }
        if (v && !(shoot && mission.type == MissionType::Takedown && glm::length(goal - pp) < 40.f)) wantCar = v, goal = v->position(), stopAt = 0.5f;
    }
    float dist = glm::length(vec2(goal.x - pp.x, goal.z - pp.z));

    if (current) {
        if (wantCar && current != wantCar && mission.type == MissionType::Steal) { a.enterExitPressed = true; return; }
        // get out where the job is on foot
        if (!drive && dist < (botStuck > 3.f ? 60.f : 25.f) && current->speed() < 4.f) { a.enterExitPressed = true; return; }
        botUnit.car = current;
        botUnit.mode = PoliceUnit::Leave;
        botUnit.wander = goal;
        botUnit.cruise = ram ? 34.f : 24.f;
        botBrake = !ram && dist < std::max(stopAt, 8.f + current->speed() * 1.1f);
        if (dist < 40.f && !ram) botUnit.cruise = std::max(5.f, dist * 0.45f);
        if (botBrake && dist > stopAt) { botUnit.cruise = 4.f; botBrake = false; }
        botDriving = true;
        // wedged (it can't do three-point turns): put it on the road, pointing along it
        if (glm::length(pp - botLast) > 6.f) { botLast = pp; botStuck = 0; } else botStuck += dt;
        if (botStuck > 7.f && !botBrake && dist > 25.f) {
            vec3 rp = world.nearestRoadPoint(pp);
            std::vector<vec2> r = findRoute(vec2(rp.x, rp.z), vec2(goal.x, goal.z));
            vec2 to = r.size() > 1 ? r[1] : vec2(goal.x, goal.z), d = to - vec2(rp.x, rp.z);
            if (glm::length(d) < 0.5f) d = r.size() > 2 ? r[2] - vec2(rp.x, rp.z) : vec2(0, 1); // it stands on that crossing already
            vec2 q = vec2(rp.x, rp.z) + glm::normalize(d) * 12.f;
            LOGI("  bot: car stuck at %.0f,%.0f, moved to the road at %.0f,%.0f", pp.x, pp.z, q.x, q.y);
            current->place(vec3(q.x, rp.y + 0.2f, q.y), std::atan2(d.x, d.y));
            botUnit.route.clear(); botStuck = 0;
        }
        return;
    }
    botDriving = false;
    // on foot: walk at the goal, sliding along walls
    if (wantCar && glm::length(wantCar->position() - pp) < 4.4f && nearestEnterable(4.5f) == wantCar) { a.enterExitPressed = true; return; }
    if (!arsenal.owned[W_RIFLE]) arsenal.give(W_RIFLE, 300);
    if (arsenal.current != W_RIFLE) arsenal.select(W_RIFLE);
    if (opts.god && arsenal.reserve[W_RIFLE] < 60) arsenal.reserve[W_RIFLE] = 300;
    vec3 look = goal;
    if (shoot) look = shootAt;
    camYaw = std::atan2(look.x - pp.x, look.z - pp.z);
    if (shoot) {
        // aim through the camera: the ray starts beside the player and points along cam.forward
        vec3 from = pp + vec3(0, 1.5f, 0);
        vec3 to = shootAt - vec3(cam.pos);
        camYaw = std::atan2(to.x, to.z);
        camPitch = std::atan2(to.y, glm::length(vec2(to.x, to.z)));
        a.aim = true;
        a.fire = glm::dot(glm::normalize(to), glm::normalize(cam.forward)) > 0.9995f;
        (void)from;
        // the gun line starts at the shoulder: step sideways when a corner blocks it but not the view
        vec3 d = glm::normalize(to);
        if (!lineOfSight(vec3(cam.pos) + d * std::max(0.f, glm::dot(pp + vec3(0, 1.4f, 0) - vec3(cam.pos), d)), shootAt)) {
            botBlocked += dt;
            if (botBlocked > 0.8f) { a.move = vec2(std::fmod(botBlocked, 6.f) < 3.4f ? -1.f : 1.f, 0.3f); a.aim = a.fire = false; return; }
        } else botBlocked = 0;
        if (foe && fd < 1.3f && !mission.car) { a.move = vec2(0, -1); return; } // nose to nose: back off a step
        if (glm::length(shootAt - pp) < 30.f) { if (mission.type != MissionType::Robbery) return; }
    }
    if (dist > stopAt) {
        if (!shoot) camPitch = -0.1f;
        vec3 dir = glm::normalize(vec3(goal.x - pp.x, 0, goal.z - pp.z));
        botWall -= dt;
        if (botWall <= 0) {
            botWall = 0.5f;
            botPath.clear(); botPathAt = 0;
            if (physics.castRay(pp + vec3(0, 0.9f, 0), dir, std::min(dist, 90.f), true).hit || !footnav::clearOf(peds.cars, vec2(pp.x, pp.z), vec2(goal.x, goal.z), pp.y))
                footnav::path(world.data, peds.cars, pp, goal, botPath);
        }
        while (botPathAt < botPath.size() && glm::length(botPath[botPathAt] - vec2(pp.x, pp.z)) < 0.7f) botPathAt++;
        if (botPathAt < botPath.size()) dir = glm::normalize(vec3(botPath[botPathAt].x - pp.x, 0, botPath[botPathAt].y - pp.z));
        // world direction to stick, relative to the camera
        float s = std::sin(camYaw), c = std::cos(camYaw);
        a.move = vec2(-c * dir.x + s * dir.z, s * dir.x + c * dir.z);
        a.sprint = dist > 8.f && !shoot;
    }
}

// Somewhere far from the police: the junction ~400-700 m out with the most room around it.
vec3 Game::botFlee(vec3 pp) {
    if (glm::length(botFleeTo - pp) > 40.f && botFleeTo != vec3(0)) return botFleeTo;
    float best = -1; vec3 pick = pp;
    for (int i = 0; i < 40; i++) {
        const RoadNode& n = world.data.nodes[aiRng.next() % world.data.nodes.size()];
        vec3 q(n.pos.x, pp.y, n.pos.y);
        float d = glm::length(q - pp);
        if (d < 400.f || d > 1000.f) continue;
        float near_ = 1e9f;
        for (auto& u : units) if (u.car) near_ = std::min(near_, glm::length(u.car->position() - q));
        if (near_ > best) { best = near_; pick = q; }
    }
    return botFleeTo = pick;
}
