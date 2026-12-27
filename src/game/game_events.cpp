// Things that happen in the street whether the player takes part or not, one at a time: the police stop a driver, a car
// runs from them, somebody is robbed, two drivers fall out over a dent. Everything is made of what the city already has
// (patrol cars, drivers, people), so all of it can be walked up to, driven into or broken up.
#include "game/game.h"
#include "render/ui.h"
#include <algorithm>
#include <cstdlib>
#include <cstring>

namespace {
bool traceEvents() { static const bool t = getenv("BK_EVENT_TRACE") != nullptr; return t; }
float yawTo(vec3 from, vec3 to) { return std::atan2(to.x - from.x, to.z - from.z); }
const char* KIND[] = {"none", "stop", "chase", "mugging", "row"};
}

Game::VehicleEntry* Game::entryOf(const Vehicle* v) {
    if (v) for (auto& e : vehicles) if (e.v.get() == v) return &e;
    return nullptr;
}

// A line spoken by someone, for whoever is close enough to hear it.
void Game::say(const char* who, const char* line, vec3 at, float secs) {
    if (traceEvents()) LOGI("event %.1f: %s: %s", gameTime, who, line);
    static const bool watched = getenv("BK_EVENTCAM") != nullptr;
    if (glm::length(at - playerTargetPos()) > 20.f && !watched) return;
    speech = std::string(who) + ": " + line; speechTimer = secs;
}

// A car at the kerb by a lane, out of sight; a second one a little way behind it.
bool Game::kerbSpot(float nearest, float farthest, vec3& pos, float& yaw, DriverAI& ai) {
    for (int tries = 0; tries < 8; tries++) {
        if (!traffic.pickSpawn(playerTargetPos(), vec3(cam.pos), cam.forward, nearest, farthest, aiRng, pos, yaw, ai)) return false;
        const RoadEdge& e = world.data.edges[ai.edge];
        if (e.bridge || e.tunnel || e.width < 8.f) continue;
        vec2 a = world.data.nodes[ai.from].pos, d = glm::normalize(world.data.nodes[ai.to].pos - a), rt(-d.y, d.x), p(pos.x, pos.z);
        const float over = e.width * 0.5f - 1.35f - glm::dot(p - a, rt);         // to the kerb on their side
        p += rt * over; ai.lane = 1;
        if (glm::dot(p - a, d) < 28.f || glm::dot(world.data.nodes[ai.to].pos - p, d) < 22.f) continue; // clear of the junctions
        pos = vec3(p.x, pos.y, p.y);
        bool taken = false; const vec3 back(d.x, 0, d.y);
        for (auto& x : vehicles) for (float k : {0.f, 9.f}) taken |= glm::length(x.v->position() - (pos - back * k)) < 7.f;
        if (taken) continue;
        if (RayHit g = physics.castRay(pos + vec3(0, 3.5f, 0), vec3(0, -1, 0), 10, true); g.hit) pos.y = g.point.y;
        return true;
    }
    return false;
}

Vehicle* Game::eventCar(vec3 pos, float yaw, const DriverAI& ai) {
    const VehicleDef* d = vehicleLib.randomCivilian(aiRng);
    if (d->style == "van" || d->id == "boxtruck") d = vehicleLib.get("sedan");
    Vehicle* v = spawnVehicle(*d, pos + vec3(0, 0.15f, 0), yaw, VehicleLibrary::randomPaint(*d, aiRng), -1);
    v->dress(aiRng); v->occupied = true;
    vehicles.back().ai = std::make_unique<DriverAI>(ai);
    return v;
}

Game::PoliceUnit* Game::eventPatrol(vec3 pos, float yaw) {
    const VehicleDef* d = vehicleLib.get("police");
    Vehicle* v = spawnVehicle(*d, pos + vec3(0, 0.15f, 0), yaw, d->colors[0], -1);
    v->occupied = true; vehicles.back().police = true;
    PoliceUnit u; u.car = v; u.patrol = true; u.mode = PoliceUnit::Leave; u.cruise = 11.f; u.weapon = W_PISTOL;
    units.push_back(std::move(u));
    return &units.back();
}

bool Game::startEvent(StreetEvent::Kind kind) {
    StreetEvent ev; ev.kind = kind; DriverAI ai; vec3 pos; float yaw;
    const vec3 pp = playerTargetPos(); const bool driving = current && current->speed() > 6.f;
    static const bool forced = getenv("BK_EVENT") != nullptr;
    const float r0 = forced ? 22.f : driving ? 90.f : 45.f, r1 = forced ? 80.f : driving ? 190.f : 110.f;
    if (kind == StreetEvent::Stop || kind == StreetEvent::Row) {
        if (!kerbSpot(r0, r1, pos, yaw, ai)) return false;
        const vec3 f(std::sin(yaw), 0, std::cos(yaw)), left(f.z, 0, -f.x);
        ev.car = eventCar(pos, yaw, ai);
        const vec3 door = pos + left * (ev.car->def.size.x * 0.5f + 0.85f);
        if (kind == StreetEvent::Stop) {
            PoliceUnit* u = eventPatrol(pos - f * (ev.car->def.size.z * 0.5f + 6.5f), yaw);
            ev.other = u->car; ev.bolts = aiRng.chance(0.35f);
            u->mode = PoliceUnit::OnFoot; u->inCar = 1; u->pulling = true;
            ev.a = u->cops[1] = peds.spawnCop(door + vec3(0, 0.05f, 0), yaw - PI * 0.5f, W_PISTOL, (int)units.size() - 1, false);
        } else {
            DriverAI behind = ai; Vehicle* o = eventCar(pos - f * (ev.car->def.size.z * 0.5f + 2.9f) + left * 0.5f, yaw + 0.10f, behind);
            ev.other = o;
            for (Vehicle* v : {ev.car, ev.other}) { v->occupied = false; v->hazard = true; if (auto* e = entryOf(v)) e->ai.reset(); }
            const vec3 mid = (ev.car->position() + o->position()) * 0.5f + left * 2.0f;
            ev.a = peds.spawnActor(vec3(mid.x, pos.y, mid.z) + f * 0.55f, yaw + PI); ev.b = peds.spawnActor(vec3(mid.x, pos.y, mid.z) - f * 0.55f, yaw);
        }
    } else if (kind == StreetEvent::Chase) {
        vec3 f(0); bool coming = false; // headed the player's way, so that they come past
        for (int i = 0; i < 10 && !coming; i++) {
            if (!traffic.pickSpawn(pp, vec3(cam.pos), cam.forward, 85.f, 170.f, aiRng, pos, yaw, ai)) return false;
            f = vec3(std::sin(yaw), 0, std::cos(yaw)); coming = glm::dot(glm::normalize(pp - pos), f) > 0.5f;
        }
        if (!coming) return false;
        for (auto& x : vehicles) for (float k : {0.f, 14.f}) if (glm::length(x.v->position() - (pos - f * k)) < 9.f) return false;
        ev.car = eventCar(pos, yaw, ai); PoliceUnit* u = eventPatrol(pos - f * 14.f, yaw); ev.other = u->car;
        if (auto* e = entryOf(ev.car)) { e->ai->panic = true; e->ai->panicTimer = 60.f; }
        physics.bodies().SetLinearVelocity(ev.car->bodyId(), toJ(f * 13.f)); physics.bodies().SetLinearVelocity(ev.other->bodyId(), toJ(f * 13.f));
        ev.stage = 1;
    } else { // somebody walking by themselves, not right under the player's nose
        Ped* who = nullptr; float bd = 95.f;
        for (auto& p : peds.peds) {
            if (p.state != Ped::Walk || p.cop || p.gang || p.companion) continue;
            vec3 rel = p.pos - vec3(cam.pos); float d = glm::length(rel);
            if (d < 26.f || d > bd || (d < 60.f && glm::dot(rel / d, cam.forward) > 0.5f) || std::fabs(p.pos.y - pp.y) > 6.f) continue;
            who = &p; bd = d;
        }
        if (!who) return false;
        const vec3 f(std::sin(who->yaw), 0, std::cos(who->yaw)), at = who->pos + f * 1.7f; ev.b = who->id;
        if (physics.castRay(who->pos + vec3(0, 1, 0), f, 2.2f, true).hit) return false;
        peds.cower(*who, at, 1e6f);
        ev.a = peds.spawnGang(at, yawTo(at, peds.find(ev.b)->pos), W_PISTOL, 0x2a2a30, 70.f); // spawning moves the list
        if (Ped* m = peds.find(ev.a)) { m->hasCash = false; m->outfit.hat = HAT_BEANIE; }
        ev.cash = aiRng.irange(6, 24) * 10;
    }
    event = ev; eventCount++;
    if (traceEvents()) { vec3 at = eventPlace(); LOGI("event %.1f: %s at %.0f,%.0f, %.0f m away", gameTime, KIND[kind], at.x, at.z, glm::length(at - pp)); }
    return true;
}

vec3 Game::eventPlace() {
    if (event.kind == StreetEvent::Mugging) { if (Ped* p = peds.find(event.a)) return p->pos; }
    else if (Ped* p = event.kind == StreetEvent::Chase && event.stage >= 2 ? peds.find(event.b) : nullptr) return p->pos;
    else if (entryOf(event.car)) return event.car->position();
    else if (entryOf(event.other)) return event.other->position();
    return event.at;
}

// Everybody goes back to their own business.
void Game::endEvent(const char* why) {
    if (traceEvents()) LOGI("event %.1f: %s over (%s)", gameTime, KIND[event.kind], why);
    for (auto& u : units) if (u.car && u.car == event.other) { u.pulling = false; u.lane = DriverAI{}; u.route.clear(); }
    for (Vehicle* v : {event.car, event.other}) if (auto* e = entryOf(v)) {
        v->hazard = false; v->openDoor(0, false);
        if (e->ai) { e->ai->hold = 0; e->ai->panic = false; }
        else if (!e->police && v != current && !v->occupied) { e->ai = std::make_unique<DriverAI>(); e->ai->enabled = false; } // left behind: cleared away once nobody is looking
    }
    if (event.kind == StreetEvent::Row) for (uint32_t id : {event.a, event.b}) if (Ped* p = peds.find(id); p && p->actor) { p->actor = false; p->pose.reachK[1] = 0; p->transfer = {}; if (p->state == Ped::Police) peds.resumeWalk(*p); }
    if (event.kind == StreetEvent::Mugging) if (Ped* p = peds.find(event.b); p && p->state == Ped::Cower) p->panic = 0;
    event = {}; eventRest = aiRng.range(45.f, 95.f);
}

// Shots, a raised gun close by or a car among them: the scene breaks up.
bool Game::eventDisturbed(vec3 at) {
    const float d = glm::length(at - playerTargetPos());
    return wantedStars > 0 || (d < 45.f && fireHold > 0 && arsenal.current != W_FIST) || (d < 16.f && !current && aimingNow() && arsenal.current != W_FIST);
}

void Game::updateEvents(float dt) {
    speechTimer -= dt;
    const bool busy = racing() || mission.active || wantedStars > 0 || stop.phase || wastedTimer >= 0 || bustedTimer >= 0 || inTunnel || shopOpen >= 0 || interiorAt(playerTargetPos()) >= 0;
    if (event.kind == StreetEvent::None) {
        static const char* force = getenv("BK_EVENT"); // debug: "stop", "chase", "mugging" or "row" straight away, again and again; "off"
        static const bool off = getenv("BK_NOBEAT") || (force && !strcmp(force, "off"));
        eventRest -= dt;
        if (off || busy || opts.lineup || (eventRest > 0 && !(force && gameTime > 1.5))) return;
        eventRest = force ? 0.f : 3.f; // nowhere for it just now: look again shortly
        int kind = aiRng.irange(1, 4);
        if (force) for (int k = 1; k < 5; k++) if (!strcmp(force, KIND[k])) kind = k;
        if (!force && kind == lastEvent) return;
        if (!force && (kind == StreetEvent::Chase || kind == StreetEvent::Stop)) for (auto& u : units) if (u.car) return; // one patrol about is enough
        if (startEvent((StreetEvent::Kind)kind)) lastEvent = kind;
        return;
    }
    StreetEvent& ev = event; const vec3 pp = playerTargetPos(), at = eventPlace(); ev.at = at;
    const float d = glm::length(at - pp); ev.age += dt;
    static const char* close = getenv("BK_EVENTNEAR"); static int moved = -1; // debug: put the player this many metres from it after three seconds
    if (close && !current && ev.age > 3.f && moved != eventCount) { moved = eventCount; player.teleport(at + vec3(-(float)atof(close), 0.3f, 0), PI * 0.5f); return; }
    if (traceEvents()) { static int was = -1; if (was != eventCount * 10 + ev.stage) { was = eventCount * 10 + ev.stage; LOGI("event %.1f: stage %d, player %.0f m away", gameTime, ev.stage, d); } }
    VehicleEntry *mine = entryOf(ev.car), *theirs = entryOf(ev.other);
    if (d > 260.f || ev.age > 200.f || (ev.stage == 0 && ev.age > 75.f && ev.timer < 1.f)) { // or nobody came near
        if (Ped* m = ev.kind == StreetEvent::Mugging ? peds.find(ev.a) : nullptr; m && m->alive()) peds.remove(ev.a);
        endEvent("out of reach"); return;
    }
    if (d < 55.f || ev.stage > 0) ev.timer += dt; // it waits for an audience
    if (mine && mine->ai && ev.kind != StreetEvent::Row) mine->ai->blocked = 0;

    if (ev.kind == StreetEvent::Stop) {
        PoliceUnit* u = nullptr; for (auto& x : units) if (x.car && x.car == ev.other) u = &x;
        Ped* o = peds.find(ev.a);
        if (!u || !mine || !mine->ai || !mine->ai->enabled || ev.car == current || (ev.stage == 0 && (!o || o->state != Ped::Police)) || eventDisturbed(at) || ev.car->lastImpact > 5.f) { endEvent("disturbed"); return; }
        if (ev.stage == 0) {
            mine->ai->hold = 1.f; ev.car->hazard = true;
            vec3 door = ev.car->doorPosition(); o->goal = vec3(door.x, o->pos.y, door.z); o->aiming = false; o->crouch = 0;
            const float away = glm::length(vec2(door.x - o->pos.x, door.z - o->pos.z)); o->copMove = away > 1.f ? 2 : 0;
            const float me = glm::length(player.position() - o->pos); const bool crowding = !current && me < 5.f;
            ev.crowd = crowding ? ev.crowd + dt : 0.f;
            const vec3 look = crowding && ev.crowd > 1.f ? player.position() : ev.car->position() + ev.car->forward() * 0.3f;
            if (o->copMove == 0) o->yaw += wrapAngle(yawTo(o->pos, look) - o->yaw) * expDecay(6.f, dt);
            if (ev.crowd > 1.2f && ev.warned == 0) { ev.warned = 1; say("Officer", "We're busy here. Move along.", o->pos, 3.5f); }
            else if (ev.crowd > 9.f && ev.warned == 1) { ev.warned = 2; say("Officer", "Last time. Walk away.", o->pos, 3.5f); }
            static const char* TALK[] = {"License and registration.", "You know how fast you were going?", "Sit tight. I'm running your plate."};
            static const char* BACK[] = {"I was just keeping up with everybody else.", "Come on, man, that light was orange.", "Is this going to take long?"};
            if (int beat = (int)(ev.timer / 4.5f); ev.timer > 0.5f && beat != ev.line && speechTimer <= 0) { ev.line = beat; if (beat < 6) say(beat % 2 ? "Driver" : "Officer", (beat % 2 ? BACK : TALK)[beat / 2], o->pos, 3.4f); }
            if (ev.timer > (ev.bolts ? 13.f : 27.f)) {
                ev.car->hazard = false; ev.stage = ev.bolts ? 1 : 2; ev.timer = 0; u->pulling = false;
                if (ev.bolts) {
                    mine->ai->hold = 0; mine->ai->panic = true; mine->ai->panicTimer = 60.f;
                    say("Officer", "Hey! Stop the car!", o->pos, 3.f);
                } else { mine->ai->hold = 5.f; say("Officer", "All right, you're good to go. Slow it down.", o->pos, 3.5f); }
            }
        } else if (ev.stage == 2) { if (ev.timer > 8.f) { endEvent("let go"); return; } }
        else { // he runs for his car, then after them
            if (o) o->copMove = 3;
            if (u->inCar == u->seats || ev.timer > 14.f) { ev.kind = StreetEvent::Chase; ev.stage = 1; ev.timer = 0; }
        }
        return;
    }
    if (ev.kind == StreetEvent::Chase && ev.stage >= 2) { // on foot now: run down, told to give up, walked back to the patrol car
        PoliceUnit* u = nullptr; for (auto& x : units) if (x.car && x.car == ev.other) u = &x;
        Ped *o = peds.find(ev.a), *r = peds.find(ev.b);
        if (!u || !o || !r || o->state != Ped::Police || !r->alive() || r->state == Ped::Down || ev.other == current || ev.other->wrecked || eventDisturbed(at)) {
            if (r && r->alive() && r->actor) { r->actor = false; r->transfer = {}; if (r->state == Ped::Police) peds.alarmOne(*r, o ? o->pos : pp); }
            else if (r && r->state == Ped::Cower) r->panic = 0;
            endEvent("lost them"); return;
        }
        if (o->transfer.remaining > 0) { ev.timer = 0; return; }
        const float gap = glm::length(vec2(r->pos.x - o->pos.x, r->pos.z - o->pos.z));
        if (ev.stage == 2) {
            r->panic = std::max(r->panic, 5.f); o->goal = r->pos + r->vel * 0.3f; o->copMove = 3;
            if (const float pace = glm::length(vec2(r->vel.x, r->vel.z)); ev.timer > 5.f && pace > 4.6f) { r->vel.x *= 4.6f / pace; r->vel.z *= 4.6f / pace; } // out of breath
            if (gap < 1.6f) { ev.stage = 3; ev.timer = 0; peds.cower(*r, o->pos, 1e6f); say("Officer", "That's enough! Hands where I can see them!", o->pos, 3.5f); }
            else if (ev.timer > 30.f || gap > 70.f) { endEvent("outran the law"); return; }
        } else if (ev.stage == 3) {
            r->threat = o->pos; o->goal = o->pos; o->copMove = 0; o->yaw += wrapAngle(yawTo(o->pos, r->pos) - o->yaw) * expDecay(8.f, dt);
            if (ev.timer > 5.f) { ev.stage = 4; ev.timer = 0; r->state = Ped::Police; r->actor = true; r->weapon = 0; r->path.clear(); say("Officer", "Walk. Back to the car.", o->pos, 3.f); }
        } else {
            Vehicle* car = ev.other; vec3 door = car->position() + car->rotation() * vec3(-car->def.size.x * 0.5f - 0.7f, -0.4f, -1.2f);
            o->goal = r->pos - vec3(std::sin(r->yaw), 0, std::cos(r->yaw)) * 0.9f; o->copMove = gap > 1.3f ? 2 : 0;
            if (r->transfer.entering && r->transfer.remaining <= 0) { car->openDoor(1, false); if (audioOk) audio.play(Sfx::DoorClose, car->position()); peds.remove(ev.b); ev.b = 0; endEvent("arrested"); return; }
            if (r->transfer.remaining > 0) { car->openDoor(1, r->transfer.doorWanted()); r->transfer.handle = car->doorHandle(1, alpha); r->transfer.hasHandle = true; return; }
            r->goal = vec3(door.x, r->pos.y, door.z); r->copMove = 2;
            if (glm::length(vec2(door.x - r->pos.x, door.z - r->pos.z)) < 1.25f) { r->copMove = 0; r->transfer = SeatTransfer::make(*car, 3, r->pos, r->yaw, true, 0.8f); }
            else if (ev.timer > 60.f) { r->actor = false; peds.resumeWalk(*r); endEvent("let off"); return; }
        }
        return;
    }
    if (ev.kind == StreetEvent::Chase) {
        if (!mine || !theirs || !mine->ai || ev.car == current || ev.other == current || ev.car->wrecked || ev.other->wrecked || wantedStars > 0) { endEvent("broken off"); return; }
        mine->ai->panic = true; mine->ai->panicTimer = std::max(mine->ai->panicTimer, 5.f); mine->ai->hold = 0;
        const float gap = glm::length(ev.car->position() - ev.other->position());
        ev.still = !mine->ai->enabled || ev.car->speed() < 1.5f ? ev.still + dt : 0.f;
        if (ev.still > 4.f && gap < 22.f) { // caught: the driver tries it on foot
            PoliceUnit* u = nullptr; for (auto& x : units) if (x.car && x.car == ev.other) u = &x;
            if (!u || !mine->ai->enabled || u->inCar != u->seats) { endEvent("caught"); return; }
            driverOut(*mine, false); peds.peds.back().witness = false; ev.b = peds.peds.back().id;
            Vehicle* car = ev.other; const vec3 side = car->rotation() * vec3(-car->def.size.x * 0.5f - 0.7f, 0, 0.3f);
            ev.a = u->cops[1] = peds.spawnCop(car->position() + side + vec3(0, -0.45f, 0), yawTo(car->position(), ev.car->position()), W_PISTOL, (int)(u - &units[0]), false);
            if (Ped* o = peds.find(ev.a)) { o->transfer = SeatTransfer::make(*car, 1, o->pos, o->yaw, false, 0.72f); o->pos = vec3(o->transfer.threshold.x, o->pos.y, o->transfer.threshold.z); }
            u->inCar = 1; u->mode = PoliceUnit::OnFoot; u->pulling = true; ev.stage = 2; ev.timer = 0; ev.car->hazard = false; mine->ai = std::make_unique<DriverAI>(); mine->ai->enabled = false; ev.car = nullptr;
            if (d < 90.f) showToast("The driver is out and running", 3.f);
            return;
        }
        if (ev.timer > 70.f || gap > 230.f) { endEvent("got away"); return; }
        return;
    }
    if (ev.kind == StreetEvent::Mugging) {
        Ped *m = peds.find(ev.a), *v = peds.find(ev.b);
        if (!m) { endEvent("gone"); return; }
        static const bool fell = getenv("BK_EVENTFELL") != nullptr; // debug: somebody shoots the robber a second into the getaway
        if (fell && ev.stage == 1 && ev.timer > 1.f && m->alive()) { peds.damage((int)(m - &peds.peds[0]), 500.f, vec3(1, 0, 0)); m = peds.find(ev.a); if (!m) return; }
        if (!m->alive() || m->state == Ped::Down) {
            if (ev.stage == 1 && !ev.dropped) peds.pickups.push_back({m->pos + vec3(0, 0.3f, 0), ev.cash});
            if (d < 60.f) showToast(ev.stage == 1 ? "The thief dropped the money" : "Robbery stopped", 3.f);
            if (ev.stage == 0 && v && d < 25.f) { say("Victim", "Thank you! Oh my God, thank you!", v->pos, 3.5f); }
            endEvent("stopped"); return;
        }
        if (ev.stage == 0) {
            if (!v || v->state != Ped::Cower) { ev.stage = 1; ev.timer = 0; return; }
            v->threat = m->pos; m->goal = m->pos; m->copMove = 0; m->aiming = true; m->aimYaw = yawTo(m->pos, v->pos);
            if (ev.line < 0 && ev.timer > 0.5f) { ev.line = 0; say("Robber", "Wallet. Phone. Now!", m->pos, 3.f); }
            else if (ev.line == 0 && ev.timer > 4.5f) { ev.line = 1; say("Victim", "Take it, take it, just don't shoot!", v->pos, 3.f); }
            const bool seen = d < (current ? 9.f : 7.f) || eventDisturbed(at) || copsSeePlayer;
            if (ev.timer > 11.f || seen) {
                ev.stage = 1; ev.timer = 0; m->aiming = false; v->panic = 0; ev.took = !seen;
                if (seen) say("Robber", "Back off! I'm gone!", m->pos, 2.5f); else if (d < 60.f) showToast("Thief! They have somebody's money", 3.f);
            }
        } else { // away from the player if they are after him, along the pavements otherwise
            ev.turn -= dt; m->aiming = false; m->copMove = d < 45.f ? 3 : 1;
            if (ev.turn <= 0 || glm::length(vec2(m->goal.x - m->pos.x, m->goal.z - m->pos.z)) < 3.f) {
                ev.turn = 4.f; float best = -1e9f; const vec2 here(m->pos.x, m->pos.z), from(pp.x, pp.z);
                for (auto& l : world.data.sidewalks) for (vec2 c : {l.mn, l.mx, vec2(l.mn.x, l.mx.y), vec2(l.mx.x, l.mn.y)}) {
                    const float go = glm::length(c - here); if (go < 18.f || go > 95.f) continue;
                    const float score = glm::dot(glm::normalize(c - here), glm::normalize(here - from + vec2(0.01f))) * 30.f - go * 0.12f;
                    if (score > best) { best = score; m->goal = vec3(c.x, m->pos.y, c.y); }
                }
                m->path.clear(); m->repath = 0;
            }
            if (d > 110.f || ev.timer > 60.f) { peds.remove(ev.a); if (d < 150.f && ev.took) showToast("The thief got away", 2.5f); endEvent("thief got away"); return; }
        }
        return;
    }
    // ---- two drivers and a dent
    Ped *a = peds.find(ev.a), *b = peds.find(ev.b);
    if (!a || !b || !mine || !theirs || a->state != Ped::Police || b->state != Ped::Police || eventDisturbed(at) || ev.car == current || ev.other == current) {
        for (uint32_t id : {ev.a, ev.b}) if (Ped* p = peds.find(id); p && p->state == Ped::Police && p->actor) { p->actor = false; p->transfer = {}; p->pose.reachK[1] = 0; peds.alarmOne(*p, pp); }
        endEvent("disturbed"); return;
    }
    if (ev.stage == 0) {
        static const char* LINES[] = {"What is wrong with you? Look at my bumper!", "You stopped in the middle of the road!", "I stopped at a light! That's what they're for!", "Say that again. Go on."};
        const int beat = (int)(ev.timer / 3.6f); const bool first = beat % 2 == 0;
        if (ev.timer > 0.5f && beat != ev.line && beat < 4) { ev.line = beat; say(first ? "Driver" : "Other driver", LINES[beat], first ? a->pos : b->pos, 3.2f); }
        for (int i = 0; i < 2; i++) { // whoever has the floor jabs a finger at the other
            Ped &p = i ? *b : *a, &q = i ? *a : *b; const bool talks = (i == 0) == first;
            p.goal = p.pos; p.copMove = 0; p.yaw += wrapAngle(yawTo(p.pos, q.pos) - p.yaw) * expDecay(6.f, dt);
            const float jab = 0.5f + 0.5f * std::sin(ev.timer * 9.f + i * 2.f);
            p.pose.reach[1] = vec3(-0.12f, 1.28f + 0.05f * jab, 0.42f + 0.10f * jab);
            p.pose.reachK[1] += ((talks ? 0.95f : 0.f) - p.pose.reachK[1]) * expDecay(6.f, dt);
            p.pose.lookPitch = talks ? 0.06f * std::sin(ev.timer * 6.f) : 0.f;
        }
        if (ev.timer > 14.4f) {
            ev.stage = 1; ev.timer = 0; a->pose.reachK[1] = b->pose.reachK[1] = 0;
            a->pose.punch = 0.001f; if (audioOk) audio.play(Sfx::Punch, b->pos, 0.8f);
            const vec3 way = glm::normalize(vec3(b->pos.x - a->pos.x, 0, b->pos.z - a->pos.z) + vec3(1e-4f, 0, 0)); peds.stagger(*b, way * aiRng.range(1.3f, 2.2f));
        }
    } else if (ev.stage == 1) { // that was not worth it: back to the cars
        if (a->pose.punch > 0) { a->pose.punch += dt * 2.6f; if (a->pose.punch >= 1.f) a->pose.punch = 0; }
        if (ev.timer > 2.2f) {
            int in = 0;
            for (int i = 0; i < 2; i++) {
                Ped& p = i ? *b : *a; Vehicle* v = i ? ev.other : ev.car; vec3 door = v->doorPosition();
                if (p.transfer.entering && p.transfer.remaining <= 0) { in++; continue; }
                if (p.transfer.remaining > 0) { v->openDoor(0, p.transfer.doorWanted()); p.transfer.handle = v->doorHandle(0, alpha); p.transfer.hasHandle = true; continue; }
                p.goal = vec3(door.x, p.pos.y, door.z); p.copMove = 2;
                if (glm::length(vec2(door.x - p.pos.x, door.z - p.pos.z)) < 1.25f) { p.copMove = 0; p.transfer = SeatTransfer::make(*v, 0, p.pos, p.yaw, true, 0.8f); }
            }
            if (in == 2) {
                for (int i = 0; i < 2; i++) {
                    Vehicle* v = i ? ev.other : ev.car; VehicleEntry* e = entryOf(v); Ped* p = peds.find(i ? ev.b : ev.a);
                    e->crew[0] = p->outfit; e->seats = 1; v->occupied = true; v->openDoor(0, false); if (audioOk) audio.play(Sfx::DoorClose, v->position());
                    DriverAI ai; traffic.join(*v, ai); ai.hold = i ? 3.5f : 1.2f; ai.temper = DriverAI::Hothead; e->ai = std::make_unique<DriverAI>(ai);
                }
                peds.remove(ev.a); peds.remove(ev.b);
                for (Vehicle* v : {ev.car, ev.other}) v->hazard = false;
                ev.car = ev.other = nullptr; endEvent("drove off"); return;
            }
            if (ev.timer > 25.f) { endEvent("walked off"); return; }
        }
    }
}

void Game::drawSpeech(float W, float H, float s) {
    if (speechTimer <= 0 || speech.empty()) return;
    const float size = 24 * s, a = saturate(speechTimer * 3.f), w = ui::textWidth(speech.c_str(), size) + 28 * s, y = H * 0.80f;
    ui::rect((W - w) * 0.5f, y - 8 * s, w, size + 18 * s, vec4(0, 0, 0, 0.45f * a));
    ui::text(W * 0.5f, y, speech.c_str(), size, vec4(1.f, 0.96f, 0.84f, a), 1);
}
