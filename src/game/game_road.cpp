#include "game/neighborhood.h"
// What the road makes of the player's driving. Running a light or cutting people up frightens some drivers, angers others
// and does a bit of both to the rest; it builds up the longer it goes on. Lights never bring stars. A patrol that sees one
// run at speed asks the player to pull over: a fine for those who do, a star for those who drive off.
#include "game/game.h"
#include "game/stop_rules.h"
#include <unordered_map>
#include <string_view>
#include <nlohmann/json.hpp>

static const stop_rules::Enforcement& enforcement() {
    static const auto policy = [] {
        std::string data;
        return loadGameFile("data/police.json",data) ? stop_rules::parseEnforcement(nlohmann::json::parse(data,nullptr,false)) : stop_rules::Enforcement{};
    }();
    return policy;
}

static bool traceRoad() { static const bool t = getenv("BK_ROAD_TRACE") != nullptr; return t; }

void Game::honk(VehicleEntry& e, bool lean) {
    if (!audioOk || !e.v || glm::length(e.v->position() - vec3(cam.pos)) > 160.f) return;
    audio.play(lean ? Sfx::HonkLong : Sfx::Honk, e.v->position() + e.v->forward() * 1.8f, 1.f, ENGINE_VOICES[e.v->def.engine].horn);
    if (!lean && e.ai && e.ai->temper == DriverAI::Hothead) later(0.42f, Sfx::Honk, e.v->position(), 1.f, ENGINE_VOICES[e.v->def.engine].horn);
}

// Something the player did in front of this driver. how: 1 = running a light across their nose.
void Game::unsettle(VehicleEntry& e, float how) {
    if (!e.ai || !e.ai->enabled || e.mission || e.police) return;
    DriverAI& ai = *e.ai;
    static const vec2 TAKES[4] = {{0.30f, 0.22f}, {0.62f, 0.04f}, {0.04f, 0.60f}, {0.12f, 0.42f}}; // fear, anger by temper
    vec2 t = TAKES[ai.temper] * (how * (1.f + road.heat) * aiRng.range(0.7f, 1.3f));
    if (ai.temper == DriverAI::Calm && aiRng.chance(0.35f)) t += vec2(0.25f, 0.25f) * how; // both at once
    ai.fear += t.x; ai.anger += t.y;
    if (ai.honkIn < 0 && (t.y > 0.12f || aiRng.chance(0.3f))) { ai.honkIn = ai.react * 0.5f; ai.honk = t.y > 0.35f ? 1.f : 0.f; }
    if (t.x > 0.15f) ai.caution = std::max(ai.caution, 6.f + 8.f * t.x);
    if (ai.fear >= 1.f) {
        ai.fear = 0.35f;
        if (aiRng.chance(0.4f)) { ai.panic = true; ai.panicTimer = 6.f; }          // away from here
        else { ai.hold = aiRng.range(4.f, 7.f); ai.shaken = ai.hold; }               // stops dead, hazards on
    }
    if (traceRoad()) LOGI("road %.1f: driver temper %d takes %.1f -> fear %.2f anger %.2f%s", gameTime, ai.temper, how, ai.fear, ai.anger, ai.shaken > 0 ? " (frozen)" : ai.panic ? " (flees)" : "");
}

void Game::ranLight(int node, float speed) {
    const RoadNode& n = world.data.nodes[node];
    int saw = 0;
    for (auto& e : vehicles) {
        if (!e.ai || !e.ai->enabled) continue;
        vec2 r = n.pos - vec2(e.v->position().x, e.v->position().z); float d = glm::length(r);
        if (d > 48.f || glm::dot(r / std::max(d, 0.1f), vec2(e.v->forward().x, e.v->forward().z)) < 0.3f) continue; // looking the other way
        unsettle(e, (d < 24.f ? 0.9f : 0.5f) * (0.7f + saturate(speed / 30.f) * 0.6f)); saw++;
    }
    for (auto& p : peds.peds) // those about to step out, or already on the crossing
        if ((p.state == Ped::Cross) && speed > 10.f && p.waitNode < 0 && glm::length(vec2(p.pos.x, p.pos.z) - n.pos) < n.size + 6.f && aiRng.chance(0.6f)) peds.alarmOne(p, playerTargetPos());
    road.heat = std::min(1.f, road.heat + 0.16f);
    if (traceRoad()) LOGI("road %.1f: ran the light at node %d, %.1f m/s, %d drivers saw", gameTime, node, speed, saw);
    if (saw > 0 && speed * 2.23694f >= enforcement().redMph) trafficOffence("running a red light", 150);
}

// An officer in a patrol car who saw it wants a word.
void Game::trafficOffence(const char* why, int fine) {
    if (stop.phase || racing() || wantedStars > 0 || mission.active || !current || stop.rest > 0 || bustedTimer >= 0 || wastedTimer >= 0) return;
    for (auto& e : vehicles) if (e.v.get() == current && e.police) return;
    vec3 pp = current->position();
    for (auto& u : units) {
        if (!u.car || !u.patrol || u.mode != PoliceUnit::Leave || u.inCar != u.seats || u.car->wrecked) continue;
        float d = glm::length(u.car->position() - pp);
        if (d > 75.f || !lineOfSight(u.car->position() + vec3(0, 1.2f, 0), pp + vec3(0, 1.f, 0))) continue;
        // Roll once per incident, regardless of how many patrols are present.
        if (!getenv("BK_ROAD_TEST")) {
            const auto& rules = enforcement();
            float chance = std::string_view(why) == "speeding" ? rules.speedChance : rules.redChance;
            if (chance <= 0 || !aiRng.chance(chance)) { stop.rest = rules.retrySeconds; return; }
        }
        stop = {}; stop.car = u.car; stop.phase = 1; stop.why = why; stop.fine = fine;
        u.pulling = true; u.route.clear(); u.routeTimer = 0;
        if (traceRoad()) LOGI("road %.1f: traffic stop for %s, patrol %.0f m away", gameTime, why, d);
        return;
    }
}

void Game::endStop(bool fled) {
    PoliceUnit* u = nullptr;
    for (auto& x : units) if (x.pulling) { x.pulling = false; x.lane = DriverAI{}; if (x.car == stop.car) u = &x; }
    if (fled && u) { forceWanted(1, playerTargetPos()); showToast("Fleeing a traffic stop", 3.f); }
    if (traceRoad()) LOGI("road %.1f: stop over, fled %d, %d stars", gameTime, fled, wantedStars);
    stop = {}; stop.rest = 45.f;
}

void Game::updateStop(float dt) {
    stop.rest -= dt;
    if (!stop.phase) return;
    PoliceUnit* u = nullptr;
    for (auto& x : units) if (x.pulling && x.car == stop.car && x.car) u = &x;
    if (!u || wantedStars > 0 || bustedTimer >= 0 || wastedTimer >= 0) { endStop(false); return; }
    vec3 pp = playerTargetPos(); float d = glm::length(u->car->position() - pp), v = current ? current->speed() : glm::length(player.velocity);
    stop.timer += dt;
    if (stop.phase == 1) {
        if (stop.timer <= dt) showToast(std::string("Police: pull over for ") + stop.why, 5.f);
        bool ready = u->car->speed() < 0.7f && u->inCar == u->seats;
        auto result = stop_rules::pullOver(dt, v, d, current != nullptr, stop.timer, ready, stop.still, stop.running);
        int stage=neighborhood::warning(stop.timer,dt,v,current!=nullptr);
        if(stage)showToast(stage==1?"Police: slow down and pull over.":"Police: final warning. Stop now.",3.f);
        if(result==stop_rules::Result::Fled && current && v<=9.f && stop.timer<11.f)result=stop_rules::Result::Wait;
        if (result == stop_rules::Result::Fled) { endStop(true); return; }
        if (result == stop_rules::Result::Release) {
            endStop(false); showToast("Stop cancelled - free to go", 3.f); return;
        }
        if (result == stop_rules::Result::Approach) {
            vec3 side = u->car->rotation() * vec3(u->car->def.size.x * 0.5f + 0.7f, -0.45f, 0.3f);
            u->cops[0] = peds.spawnCop(u->car->position() + side, std::atan2(u->car->forward().x, u->car->forward().z), u->weapon, (int)(u - units.data()), false);
            if (Ped* o = peds.find(u->cops[0])) {
                o->transfer = SeatTransfer::make(*u->car, 0, o->pos, o->yaw, false, 0.8f);
                o->pos = vec3(o->transfer.threshold.x, o->pos.y, o->transfer.threshold.z);
            }
            u->inCar--; u->mode = PoliceUnit::OnFoot; stop.phase = 2; stop.timer = 0; stop.still = 0;
            showToast("Wait for the officer", 3.f);
        }
        return;
    }
    Ped* o = u->cops[0] ? peds.find(u->cops[0]) : nullptr;
    if (!o || o->state != Ped::Police) { endStop(false); return; }
    vec3 at = current ? current->doorPosition() : pp;
    float away = glm::length(vec2(at.x - o->pos.x, at.z - o->pos.z));
    o->goal = at; o->aiming = false; o->tactic = 0; o->crouch = 0; o->copMove = away > 1.0f ? 2 : 0;
    bool atDoor = o->transfer.remaining <= 0 && away < 1.3f && std::fabs(at.y - o->pos.y) < 1.6f;
    auto result = stop_rules::approach(dt, v, d, current != nullptr, stop.timer, atDoor, stop.still);
    if (result == stop_rules::Result::Fled) { endStop(true); return; }
    if (result == stop_rules::Result::Release) {
        endStop(false); showToast("Stop cancelled - free to go", 3.f); return;
    }
    if (atDoor) {
        vec3 to = pp - o->pos; o->yaw += wrapAngle(std::atan2(to.x, to.z) - o->yaw) * expDecay(8.f, dt);
    }
    if (result == stop_rules::Result::Ticket) {
        int pay = std::min(stop.fine, money); money -= pay;
        showToast(pay ? "Fined $" + std::to_string(pay) + " for " + stop.why : std::string("Let off with a warning"), 4.f);
        if (audioOk && pay) audio.playUI(Sfx::Cash);
        if (traceRoad()) LOGI("road %.1f: fined %d", gameTime, pay);
        endStop(false);
    }
}

// debug, BK_ROAD_STATS=1: is traffic getting anywhere, and does it behave?
void Game::roadStats(float dt) {
    static float t = 0, stood = 0, waited = 0, driven = 0, secs = 0, smoky = 0; static int red = 0, bumps = 0, crossed = 0, lost = 0; static std::unordered_map<const Vehicle*, std::pair<int, float>> last;
    t += dt;
    for (auto& e : vehicles) {
        if (!e.ai || e.v.get() == current || e.ai->edge < 0) continue;
        DriverAI& ai = *e.ai; Vehicle& v = *e.v; auto& l = last[&v];
        if (!ai.enabled) { if (l.first != -9) { l.first = -9; LOGI("stats: gave up at %.1f,%.1f t %.0f edge %d-%d temper %d blocked %.1f tries %d wrecked %d up %.2f impact %.1f", v.position().x, v.position().z, t, ai.from, ai.to, ai.temper, ai.blocked, ai.tries, v.wrecked, (v.rotation() * vec3(0, 1, 0)).y, v.lastImpact); } continue; }
        if (v.speed() > 1.f && v.tireSlip() > 0.5f && !ai.panic) smoky += dt;
        secs += dt; driven += v.speed() * dt; if (v.speed() < 0.5f) (ai.waiting ? waited : stood) += dt;
        if (v.lastImpact > 3.5f && l.second <= 0) { bumps++; l.second = 3.f; 
            const TrafficBody* o = nullptr; float bd = 1e9f; for (auto& b : trafficBodies) if (float d = glm::length(b.pos - v.position()); b.id != &v && d < bd) { bd = d; o = &b; }
            LOGI("stats: bump %.1f at %.0f,%.0f edge %d-%d next %d lane %d temper %d yaw %.0f speed %.1f; nearest %.1f m, vel %.1f,%.1f dir %.1f,%.1f parked %d, pass %.1f swerve %.1f", v.lastImpact, v.position().x, v.position().z, ai.from, ai.to, ai.nextTo, ai.lane, ai.temper, std::atan2(v.forward().x, v.forward().z) * 57.3f, v.speed(), bd, o ? o->vel.x : 0.f, o ? o->vel.z : 0.f, o ? o->dir.x : 0.f, o ? o->dir.y : 0.f, o && o->parked, ai.pass, ai.swerve); }
        l.second -= dt;
        { // off its road altogether: the wrong side of a parapet, out on the grass
            const RoadEdge& R = world.data.edges[ai.edge]; const vec2 A = world.data.nodes[ai.from].pos, D = world.data.nodes[ai.to].pos - A, q(v.position().x - A.x, v.position().z - A.y); const float L = glm::length(D), along = glm::dot(q, D / L), off = std::fabs(q.x * D.y - q.y * D.x) / L; static std::unordered_map<const Vehicle*, float> out; float& o = out[&v];
            if (along > 6.f && off > R.width * 0.5f + 0.4f) { const float was = o; o += dt; if (was < 1.5f && o >= 1.5f) LOGI("stats: OFF THE ROAD at %.0f,%.0f: %.1f m from the middle of %.0f, %.0f m along, bridge %d, speed %.1f", v.position().x, v.position().z, off, R.width, along, R.bridge, v.speed()); } else o = 0;
        }
        const RoadNode& n = world.data.nodes[ai.to]; const RoadEdge& E = world.data.edges[ai.edge];
        vec2 dir = glm::normalize(n.pos - world.data.nodes[ai.from].pos); float rem = glm::dot(n.pos - vec2(v.position().x, v.position().z), dir) - E.end(ai.to).stop - v.def.size.z * 0.5f;
        if (rem > 0 && ai.blocked < 20.f) l.first = ai.to; else if (l.first == ai.to) { // over the line
            l.first = -1; crossed++;
            if (n.control == RoadNode::Lights) { Signal s = world.data.signalAt(ai.to, dir, world.clock); if (s.light == Signal::Red && s.since > 0.5f && !(ai.go && traffic.turnSide(ai) < 0)) { red++; LOGI("stats: ran red by %.1f s at node %d, %.1f m/s, turn %d go %d temper %d panic %d", s.since, ai.to, v.speed(), traffic.turnSide(ai), ai.go, ai.temper, ai.panic); } }
        }
        if (ai.blocked > 20.f && l.first != -7) { lost++; l.first = -7; LOGI("stats: stuck at %.1f,%.1f node %d temper %d lineTime %.1f waiting %d pass %.1f yaw %.0f limit %.1f held by %.1f,%.1f stuck %.1f", v.position().x, v.position().z, ai.to, ai.temper, ai.lineTime, ai.waiting, ai.pass, std::atan2(v.forward().x, v.forward().z) * 57.3f, ai.limit, ai.heldAt.x, ai.heldAt.y, ai.stuck); }
    }
    if (std::fmod(t, 30.f) < dt && secs > 0) LOGI("stats %.0f s: %.1f m/s on average, %.0f%% waiting their turn, %.0f%% held up, %.1f%% tyres sliding, %d junctions, %d ran red, %d bumps, %d stuck", t, driven / secs, 100 * waited / secs, 100 * stood / secs, 100 * smoky / secs, crossed, red, bumps, lost);
}

void Game::updateRoad(float dt) {
    updateStop(dt);
    if (static const bool stats = getenv("BK_ROAD_STATS") != nullptr; stats) roadStats(dt);
    if (static const char* test = getenv("BK_ROAD_TEST"); test) { // debug: l = the lights nearby are run every 5 s; s = stopped by the police at 3 s
        static float next = 3.f;
        if (gameTime > next) {
            next = *test == 'l' ? next + 5.f : 1e9f;
            if (*test == 's') { stop.rest = 0; trafficOffence("running a red light", 150); }
            else { int b = -1; float bd = 1e9f; vec3 q = playerTargetPos(); for (size_t i = 0; i < world.data.nodes.size(); i++) { auto& n = world.data.nodes[i]; float d = glm::length(n.pos - vec2(q.x, q.z)); if (n.control == RoadNode::Lights && d < bd) { bd = d; b = (int)i; } } if (b >= 0) ranLight(b, 20.f); }
        }
    }
    road.heat = std::max(0.f, road.heat - dt / 75.f);
    // ---- which way is the player going, and what does the next junction say?
    road.timer -= dt;
    if (!current || flight.active) { road.node = -1; road.still = road.fast = 0; road.signal = 0; }
    else {
        vec3 p3 = current->position(), f3 = current->forward(); vec2 p(p3.x, p3.z), f(f3.x, f3.z); float v = current->forwardSpeed();
        if (enforcement().burst(v * 2.23694f, dt, road.fast)) {
            road.heat = std::min(1.f, road.heat + 0.05f);
            trafficOffence("speeding", 150);
        }
        if (road.timer <= 0) {
            road.timer = 0.12f;
            traffic.join(*current, road.lane);
            const DriverAI& l = road.lane;
            const RoadNode& n = world.data.nodes[l.to]; const RoadEdge& e = world.data.edges[l.edge];
            vec2 dir = glm::normalize(n.pos - world.data.nodes[l.from].pos);
            float rem = glm::dot(n.pos - p, dir) - e.end(l.to).stop - current->def.size.z * 0.5f, off = std::fabs((n.pos - p).x * dir.y - (n.pos - p).y * dir.x);
            if (n.control == RoadNode::Lights && rem > 0.f && rem < 45.f && glm::dot(f, dir) > 0.7f && off < e.width * 0.5f + 1.f) { road.node = l.to; road.dir = dir; road.stopAt = e.end(l.to).stop; }
        }
        road.redAhead = false;
        if (road.node >= 0) {
            const RoadNode& n = world.data.nodes[road.node];
            float rem = glm::dot(n.pos - p, road.dir) - road.stopAt - current->def.size.z * 0.5f;
            Signal s = world.data.signalAt(road.node, road.dir, world.clock);
            road.redAhead = s.light != Signal::Green && rem > -2.f;
            if (rem < -1.5f) { // over the line; creeping round on red after slowing down is nobody's business
                int node = road.node; road.node = -1;
                if (s.light == Signal::Red && s.since > 0.35f && v > 5.5f && rem > -9.f) ranLight(node, v);
            } else if (glm::length(n.pos - p) > 70.f || glm::dot(f, road.dir) < 0.2f) road.node = -1;
        }
        road.still = current->speed() < 0.5f && !road.redAhead ? road.still + dt : 0.f;
        // the player's indicators: switched by hand, or by the route when a turn comes up
        const Actions& a = input->a;
        if (!paused && !showMap) {
            if (a.signalLeft) { road.signal = road.signal == 1 ? 0 : 1; road.turned = 0; road.byHand = true; }
            if (a.signalRight) { road.signal = road.signal == -1 ? 0 : -1; road.turned = 0; road.byHand = true; }
        }
        if (!road.byHand || !road.signal) {
            int want = 0; float d = 0; vec2 from = nav.here;
            if (!wrongWay()) for (size_t i = nav.at + 1; i < nav.path.size() && d < 50.f; i++) { d += glm::length(nav.path[i] - from); from = nav.path[i]; if (nav.turns[i]) { if (d < 50.f) want = nav.turns[i] > 0 ? -1 : 1; break; } }
            if (want) { if (want != road.signal) { road.signal = want; road.turned = 0; } road.byHand = false; road.linger = 2.5f; }
            else if (road.signal && !road.byHand && (road.linger -= dt) <= 0) road.signal = 0;
        }
        if (road.signal) { // cancels itself once the turn is done
            road.turned += current->yawRate() * dt * road.signal;
            if (road.turned > 1.05f && std::fabs(current->steerAmount()) < 0.25f) { road.signal = 0; road.byHand = false; }
        }
        current->signal = road.signal;
    }

    // ---- everyone else at the wheel
    vec3 pp = playerTargetPos(); vec3 pv = current ? current->velocity() : vec3(0);
    float ps = glm::length(vec2(pv.x, pv.z));
    for (size_t i = 0; i < vehicles.size(); i++) {
        auto& e = vehicles[i];
        if (e.v.get() == current) continue;
        if (!e.ai || !e.ai->enabled) { if (e.v->hazard && e.shaken) e.v->hazard = e.shaken = false; continue; }
        DriverAI& ai = *e.ai; Vehicle& v = *e.v;
        ai.fear = std::max(0.f, ai.fear - dt * 0.03f); ai.anger = std::max(0.f, ai.anger - dt * 0.022f);
        ai.quiet -= dt; ai.shaken -= dt;
        bool flash = ai.shaken > 0; if (flash != e.shaken) v.hazard = e.shaken = flash;
        if (ai.honkIn >= 0 && (ai.honkIn -= dt) < 0) honk(e, ai.honk > 0.5f);
        vec3 r3 = v.position() - pp; vec2 r(r3.x, r3.z); float d = glm::length(r);
        if (d > 70.f || std::fabs(r3.y) > 4.f || e.mission) continue;
        // about to be hit, or missed by a hair
        vec3 v3 = v.velocity(); vec2 w = vec2(pv.x, pv.z) - vec2(v3.x, v3.z); float ws = glm::length(w);
        if (current && ps > 6.f && ws > 7.f && ai.quiet <= 0) {
            float t = glm::dot(r, w) / (ws * ws);
            vec2 miss = r - w * t; float m = glm::length(miss);
            vec2 f(v.forward().x, v.forward().z), right(-f.y, f.x);
            bool mine = glm::dot(r, vec2(pv.x, pv.z) / ps) > 0; // the player is the one bearing down
            if (mine && t > 0 && t < 0.7f + (1.6f - ai.react) * 0.6f && m < 2.7f) {
                ai.quiet = 4.f;
                float side = glm::dot(miss, right); // which side of the player I will be on
                bool oncoming = glm::dot(f, vec2(pv.x, pv.z) / ps) < -0.5f;
                if (ai.temper == DriverAI::Timid || v.speed() < 2.f) ai.hold = std::max(ai.hold, 1.1f);        // stamps on the brake
                else { ai.swerve = 0.9f; ai.side = oncoming ? 1.f : side >= 0 ? 1.f : -1.f; ai.hold = ai.temper == DriverAI::Calm ? 0.35f : 0.f; } // steers clear
                unsettle(e, 0.55f + 0.4f * saturate(ws / 40.f));
                road.heat = std::min(1.f, road.heat + 0.04f);
            }
        }
        // held up by the player with the way clear ahead
        if (ai.blockedByPlayer && !ai.waiting && !road.redAhead) {
            static const float PATIENCE[4] = {4.f, 8.f, 0.7f, 1.4f};
            ai.greenFor += dt;
            if (ai.greenFor > PATIENCE[ai.temper]) { ai.greenFor = -2.5f; ai.anger += ai.temper == DriverAI::Hothead ? 0.26f : ai.temper == DriverAI::Timid ? 0.f : 0.1f; honk(e, ai.anger > 0.6f); }
        } else if (ai.greenFor > 0) ai.greenFor = 0;
        // the light has only just changed, and the one in front is asleep
        if (ai.temper == DriverAI::Hothead && v.speed() < 0.4f && ai.lineTime <= 0 && ai.quiet <= 0 && ai.to >= 0 && world.data.nodes[ai.to].control == RoadNode::Lights) {
            const RoadNode& n = world.data.nodes[ai.to]; vec2 to = n.pos - vec2(v.position().x, v.position().z);
            Signal s = world.data.signalAt(ai.to, glm::normalize(n.pos - world.data.nodes[ai.from].pos), world.clock);
            if (s.light == Signal::Green && s.since > 0.5f && s.since < 1.2f && glm::length(to) < 42.f) { ai.quiet = 6.f; honk(e, false); }
        }
        // had enough: gets out as soon as the player is standing still
        if (ai.anger >= 1.f && e.confront <= 0 && d < 24.f && ps < 2.5f && !stop.phase && !v.wrecked) { ai.anger = 0.3f; e.confront = 0.5f; if (traceRoad()) LOGI("road %.1f: a driver gets out", gameTime); }
    }
}
