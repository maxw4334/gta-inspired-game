// How the street answers back: people who have a gun pointed at them, get hit, or see it happen. Some run, some freeze,
// some square up, a few are armed. Also the everyday crimes that bring the police without a shot being fired.
#include "game/game.h"
#include "game/district_life.h"
#include "game/car_damage.h"
#include <algorithm>

#include <nlohmann/json.hpp>

namespace {
struct WitnessRules {
    float flee = 4.f, distance = 22.f, chance = 0.55f, call = 5.5f, attempt = 12.f, report = 25.f;
};

WitnessRules loadWitnessRules() {
    std::string text;
    if (!loadGameFile("data/police.json", text)) {
        LOGE("Missing data/police.json, using default witness rules");
        return {};
    }
    const auto root = nlohmann::json::parse(text, nullptr, false);
    if (!root.is_object() || !root.contains("witness") || !root["witness"].is_object()) {
        LOGE("Invalid police.json witness object, using defaults");
        return {};
    }
    WitnessRules rules;
    const auto& w = root["witness"];
    auto read = [&](const char* key, float& out, double low, double high) {
        auto it = w.find(key);
        if (it == w.end()) return true;
        if (!it->is_number()) return false;
        double v = it->get<double>();
        if (!(v >= low && v <= high)) return false;
        out = static_cast<float>(v);
        return true;
    };
    // Keep the attempt cooldown longer than the call so two callers don't overlap.
    if (!read("fleeSeconds", rules.flee, 0, 60) ||
        !read("safeDistanceMeters", rules.distance, 0, 500) ||
        !read("reportChance", rules.chance, 0, 1) ||
        !read("callSeconds", rules.call, 0.1, 60) ||
        !read("attemptCooldownSeconds", rules.attempt, 0, 600) ||
        !read("reportCooldownSeconds", rules.report, 0, 600) ||
        rules.attempt <= rules.call) {
        LOGE("Invalid police.json witness values, using defaults");
        return {};
    }
    return rules;
}
}

static bool traceStreet() { static const bool t = getenv("BK_STREET_TRACE") != nullptr; return t; }

// Someone who will not take it: fists, or a gun if they carry one.
void Game::provoke(Ped& p, bool draw) {
    if (!p.alive() || p.cop || p.gang || p.state == Ped::Down) return;
    p.hostile = true; p.state = Ped::Police;
    if (!draw && arsenal.current == W_FIST) if (melee.taught < 2) { melee.taught++; showToast(std::string("Hit: ") + buttonName("fire") + "   Kick: " + buttonName("reload") + "   Guard: hold aim", 4.f); }
    p.weapon = draw ? W_PISTOL : W_FIST;
    p.angry = aiRng.range(16.f, 28.f);
    p.goal = p.pos; p.path.clear(); p.repath = 0;
    p.fireTimer = draw ? aiRng.range(0.5f, 0.9f) : 0.3f;
    p.seenTimer = 0.2f; p.blind = 0; p.calling = -1; p.witness = false;
    p.pose.trait = 0; p.pose.handsUp = 0; p.crouch = 0;
    if (traceStreet()) LOGI("street %.1f: %u fights back (%s)", gameTime, p.id, draw ? "gun" : "fists");
}

// A gun in the face. What they do is who they are.
void Game::facedWithGun(Ped& p, float d) {
    vec3 pp = player.position();
    float r = aiRng.f();
    p.threat = pp;
    if (p.temper == Ped::Armed && d > 3.f && r < 0.85f) provoke(p, true);
    else if (p.temper == Ped::Brave && d < 5.f && r < 0.6f) provoke(p, false);  // close enough to grab for it
    else if ((p.temper == Ped::Timid && d < 14.f && r < 0.75f) || (d < 4.f && r < 0.6f)) peds.cower(p, pp, aiRng.range(5.f, 9.f));
    else peds.alarmOne(p, pp);
    p.witness = true;
    for (auto& o : peds.peds) // it spreads: whoever is near turns to look, then goes too
        if (&o != &p && !o.cop && !o.gang && !o.hostile && o.spook < 0 && (o.state == Ped::Walk || o.state == Ped::Cross) && glm::length(o.pos - p.pos) < 11.f) o.spook = aiRng.range(0.3f, 1.3f);
    if (traceStreet()) LOGI("street %.1f: %u sees the gun at %.1f m, temper %d -> state %d", gameTime, p.id, d, (int)p.temper, (int)p.state);
}

// The driver gets out: to run for it, or to have it out with the player.
void Game::driverOut(VehicleEntry& e, bool angry) {
    Vehicle* v = e.v.get();
    const int side = doorSide(*v) == 1 ? 1 : 0;
    vec3 door = v->doorPosition(side) + v->rotation() * vec3(side ? .5f : -.5f, 0, 0);
    e.ai.reset();
    v->occupied = false;
    v->setInput({0, 0, 0, true}, 1.f / 60.f);
    if (audioOk) audio.play(Sfx::DoorOpen, door);
    peds.spawnFleeing(door, playerTargetPos(), e.seats > 0 ? &e.crew[0] : nullptr);
    e.seats = 0;
    Ped& p = peds.peds.back();
    if (v->speed() < 1.5f) { p.transfer = SeatTransfer::make(*v, side, p.pos, p.yaw, false, 1.f); p.pos = vec3(p.transfer.threshold.x, p.pos.y, p.transfer.threshold.z); p.transfer.pulled = angry ? 0 : 2; leaving.push_back({v, p.id, side}); } // out by the door, not beside it all at once
    p.witness = true;
    if (angry) {
        speakerDriver=p.id;
        roadsideTalk={};roadsideTalk.driver=true;
        roadsideTalk.enter(neighborhood::State::Confront);
        p.state=Ped::Police;p.goal=p.pos;p.copMove=0;p.hostile=false;
        p.path.clear();p.panic=0;
        say("Driver","You see what you did to my car?",p.pos,2.5f);
    }
}

// The player's car has run into another one (called with how hard, once per blow).
void Game::rammed(VehicleEntry& e, float speed, bool atFault) {
    Vehicle* v = e.v.get();
    if (!atFault) return;
    if (e.police) {
        // any knock on a police car counts; being rammed by one doesn't
        if (speed < 0.8f || ramCooldown > 0) return;
        ramCooldown = 2.f;
        bool crewed = false;
        for (auto& u : units) if (u.car == v && (u.inCar > 0 || std::any_of(u.cops, u.cops + 4, [](uint32_t c) { return c != 0; }))) crewed = true;
        if (crewed && wantedStars == 0) forceWanted(speed > 11.f ? 2 : 1, playerTargetPos()); // they felt that one
        else reportCrime(wantedStars > 0 ? 8.f + speed : 25.f, 1, playerTargetPos(), true);
        if (traceStreet()) LOGI("street %.1f: hit a police car at %.1f m/s, crewed %d -> %d stars", gameTime, speed, crewed, wantedStars);
        return;
    }
    if (!e.ai || !e.ai->enabled || e.mission || speed < 2.5f || e.ramQuiet > 0) return;
    e.ramQuiet = 6.f;
    if (speed > 5.f) reportCrime(10.f, 1, playerTargetPos(), true); // an officer watching
    float r = aiRng.f();
    static const float GETS_OUT[4] = {0.18f, 0.06f, 0.62f, 0.34f}, DRIVES_OFF[4] = {0.40f, 0.80f, 0.70f, 0.62f}; // by temper
    unsettle(e, std::min(0.4f + speed * 0.05f, 1.2f));
    bool stoppedHothead=e.ai->temper==DriverAI::Hothead && speed>=4 && speed<=13 && v->speed()<2;
    if (r < GETS_OUT[e.ai->temper]+(stoppedHothead?.12f:0.f)) e.confront = 1.2f; // pulls up and gets out
    else if (r < DRIVES_OFF[e.ai->temper]) { e.ai->panic = true; e.ai->panicTimer = 8.f; }
    if (traceStreet()) LOGI("street %.1f: hit a driver at %.1f m/s -> %s", gameTime, speed, e.confront > 0 ? "gets out" : e.ai->panic ? "drives off" : "carries on");
}

void Game::updateStreet(float dt) {
    peds.localHour = traffic.localHour = hour;
    vec3 pp = playerTargetPos();
    bool out = wastedTimer < 0 && bustedTimer < 0;
    bool gun = !current && out && !gunAway && arsenal.current != W_FIST && arsenal.current != W_GRENADE;
    bool raised = gun && aimingNow() && aimBlend > 0.35f;
    aimCrime -= dt; callCooldown -= dt;

    // Commit only if the requested car was actually boarded.
    auto& sec = traffic.security;
    if (sec.pending && current && current->bodyId().GetIndexAndSequenceNumber() == sec.attempt.id) {
        bool job = mission.active && mission.type == MissionType::Steal && mission.car == current && mission.stage == 1;
        if (job) sec.cleanJob = sec.quiet;
        theft::Device device{sec.attempt.id};
        if (sec.attempt.tier == theft::Level::Tracker) device.arm(sec.attempt.premium);
        if (!sec.quiet && sec.attempt.tier != theft::Level::Locked) {
            device.alarm = 8.f;
            forceWanted(job ? 2 : 1, current->position());
            peds.alarm(current->position(), 22.f);
            showToast("Car alarm reported", 2.f);
        } else if (!sec.quiet) reportCrime(8.f, 1, current->position());
        else showToast(device.pulses ? "Quiet entry - tracker active" : "Quiet entry", 2.f);
        if (device.alarm > 0 || device.pulses) sec.devices.push_back(device);
    }
    sec.pending = false;
    for (auto it = sec.devices.begin(); it != sec.devices.end();) {
        auto& d = *it;
        Vehicle* car = nullptr;
        for (auto& e : vehicles) if (e.v->bodyId().GetIndexAndSequenceNumber() == d.id) { car = e.v.get(); break; }
        if (!car || car->wrecked) {
            if (car && d.alarm > 0) car->hazard = false;
            it = sec.devices.erase(it);
            continue;
        }
        bool driving = out && current == car && !garage.open;
        bool sounding = d.alarm > 0;
        int remaining = d.pulses;
        d.tick(dt, driving, sec.attempt.active || transfer.remaining > 0 ? 10.f : car->speed());
        if (sounding) car->hazard = d.alarm > 0;
        if (d.beep && audioOk) audio.play(Sfx::Honk, car->position(), 1.f, 1.15f);
        if (d.ping) {
            forceWanted(1, car->position());
            lastSeenPos = car->position();
            unseenTime = 0;
            showToast(d.pulses ? "Tracker reported the car" : "Last tracker report", 2.f);
        } else if (remaining && !d.pulses) showToast("Tracker disabled", 2.f);
        if (!d.pulses && d.alarm <= 0) it = sec.devices.erase(it);
        else ++it;
    }

    // ---- a raised gun
    streetTimer -= dt;
    if (streetTimer <= 0) {
        const float STEP = 0.1f;
        streetTimer = STEP;
        vec3 eye = pp + vec3(0, 1.5f, 0), fwd = glm::normalize(cam.forward);
        vec3 camP(cam.pos);
        bool atSomeone = false, copSaw = false;
        for (auto& p : peds.peds) {
            if (!p.alive() || p.state == Ped::Down) { p.gunSeen = 0; continue; }
            vec3 chest = p.pos + vec3(0, 1.2f, 0), rel = chest - eye;
            float d = glm::length(rel);
            bool sees = false, aimed = false;
            if (raised && d < 32.f) {
                vec3 c = chest - camP;
                float along = glm::dot(c, fwd);
                aimed = along > 0 && glm::length(c - fwd * along) < 0.55f + 0.025f * d; // under the crosshair, near enough
                vec3 face(std::sin(p.yaw + p.pose.lookYaw), 0, std::cos(p.yaw + p.pose.lookYaw));
                bool looking = glm::dot(-rel / std::max(d, 0.1f), face) > 0.25f;
                bool ahead = glm::dot(rel / std::max(d, 0.1f), fwd) > 0.2f;
                sees = ((aimed && (looking || d < 9.f)) || (ahead && looking && d < 11.f)) && lineOfSight(eye, chest);
                aimed = aimed && sees;
            }
            if (p.cop) { if (sees && (aimed || d < 14.f)) copSaw = true; if (aimed) atSomeone = true; continue; }
            if (p.gang) continue;
            if (aimed) atSomeone = true;
            p.gunSeen = sees ? p.gunSeen + STEP * (aimed ? 2.f : 1.f) : std::max(0.f, p.gunSeen - STEP * 0.5f);
            if (p.state == Ped::Cower && aimed) {
                p.panic = std::max(p.panic, 1.5f); p.threat = pp; // no moving while it's pointed at them
                if (p.calling >= 0 && d < 16.f) { p.calling = -1; if (p.pose.trait == 1) p.pose.trait = 0; if (traffic.reports.caller == p.id) traffic.reports.cancelCall(); } // the phone goes down, the hands go up
                p.held += STEP;
                if (d < 4.5f && p.held > 1.8f && p.hasCash) { // hands over what they have
                    vec3 to = pp - p.pos; to.y = 0;
                    peds.pickups.push_back({p.pos + to / std::max(glm::length(to), 0.1f) * 0.9f + vec3(0, 0.3f, 0), aiRng.irange(15, 90)});
                    p.hasCash = false;
                    if (traceStreet()) LOGI("street %.1f: %u hands over cash", gameTime, p.id);
                    reportCrime(12.f, 1, pp, true);
                }
            } else if (p.hostile && p.weapon == W_FIST && aimed && p.gunSeen > 0.5f && !p.faced) { // never mind, then
                p.faced = true;
                if (aiRng.chance(0.75f)) { p.hostile = false; if (aiRng.chance(0.4f)) peds.cower(p, pp, 6.f); else peds.alarmOne(p, pp); p.witness = true; }
            } else if (!p.hostile && (p.state == Ped::Walk || p.state == Ped::Cross) && p.gunSeen > p.react) {
                p.gunSeen = 0;
                facedWithGun(p, d);
            }
        }
        // drivers stopped at the end of the barrel: out and away, or foot down
        if (raised)
            for (auto& e : vehicles) {
                if (!e.ai || !e.ai->enabled || e.mission || e.gunpoint) continue;
                vec3 c = e.v->position() + vec3(0, 0.3f, 0) - camP;
                float along = glm::dot(c, fwd), d = glm::length(e.v->position() - pp);
                if (d > 16.f || along < 0 || glm::length(c - fwd * along) > 1.5f) continue;
                if (!lineOfSight(camP,camP + c * std::max(0.f,1.f - 1.2f / std::max(along,.1f)))) continue;
                e.gunpoint = true;
                atSomeone = true;
                if (e.v->speed() < 5.f && doorSide(*e.v) >= 0) {
                    driverOut(e,false);
                    Ped& driver = peds.peds.back();
                    driver.threat = pp; if (driver.transfer.remaining > 0) driver.yields = true; else { peds.cower(driver,pp,3.f); driver.pose.handsUp = 1.f; }
                    driver.witness = true;
                    oustedId = driver.id;
                    break;
                }
                e.ai->panic = true; e.ai->panicTimer = 9.f;
            }
        if (raised && (atSomeone || copSaw) && aimCrime <= 0) {
            int before = wantedStars;
            if (copSaw) reportCrime(12.f, 1, pp, true);        // pointing it about in front of an officer
            else if (atSomeone) reportCrime(8.f, 1, pp, true); // or at someone while an officer can see
            aimCrime = 1.5f;
            if (traceStreet() && wantedStars != before) LOGI("street %.1f: aiming seen by police, %d stars", gameTime, wantedStars);
        }
    }

    for (auto& p : peds.peds)
        if (p.spook >= 0 && (p.spook -= dt) < 0 && (p.state == Ped::Walk || p.state == Ped::Cross)) { peds.alarmOne(p, pp); p.witness = aiRng.chance(0.5f); }

    // ---- people squaring up to the player
    fightLos -= dt;
    bool los = fightLos <= 0;
    if (los) fightLos = 0.25f;
    for (auto& p : peds.peds) {
        if (p.pose.punch > 0) { p.pose.punch += dt * 2.6f; if (p.pose.punch >= 1.f) p.pose.punch = 0; }
        if (!p.hostile || !p.alive() || p.state != Ped::Police) continue;
        float d = glm::length(p.pos - pp);
        p.angry -= dt;
        if (los) {
            bool sees = d < 55.f && lineOfSight(p.pos + vec3(0, 1.6f - 0.6f * p.pose.crouch, 0), pp + vec3(0, current ? 0.8f : 1.2f, 0));
            p.seenTimer = sees ? p.seenTimer + 0.25f : 0.f;
            p.blind = sees ? 0.f : p.blind + 0.25f;
        }
        static const float ENOUGH[4] = {40.f, 60.f, 0.f, 22.f}; // by temper: the brave ones have to be knocked out
        bool hurt = p.health < ENOUGH[p.temper] && p.weapon == W_FIST && p.stun <= 0 && !p.pose.striking();
        if (!out || p.angry <= 0 || p.blind > 6.f || d > 45.f || hurt || (current && current->speed() > 6.f && p.weapon == W_FIST)) {
            p.hostile = false; p.aiming = false; p.crouch = 0; p.tactic = TacNone;
            if (hurt) { peds.alarmOne(p, pp); p.witness = true; } else peds.resumeWalk(p);
            continue;
        }
        if (p.weapon != W_FIST) {
            if (d < 36.f && p.blind < 4.f) copCombat(p, d, pp, dt);
            else { p.goal = pp; p.copMove = 1; p.aiming = false; p.crouch = 0; p.tactic = TacNone; }
            continue;
        }
        foeBrawls(p, d, dt); // game_melee.cpp
    }

    if(speakerDriver){
        using S=neighborhood::State;
        using R=neighborhood::Reply;
        auto* speaker=peds.find(speakerDriver);
        if(!speaker||!speaker->alive()||speaker->state!=Ped::Police||speaker->hostile)
            speakerDriver=0;
        else{
            float range=glm::length(speaker->pos-pp);
            bool leave=!out||range>26||raised||wantedStars>0||(current&&current->speed()>4);
            R reply=R::None;
            if(!leave&&range<12&&roadsideTalk.elapsed>.7f&&!stop.phase&&shopOpen<0&&!garage.open){
                offer("DEFUSE","WARN");
                if(input->a.choiceA)reply=R::Defuse;
                else if(input->a.choiceB)reply=R::Warn;
            }
            auto before=roadsideTalk.state;
            auto result=roadsideTalk.tick(dt,!current&&range<3,leave,speaker->health<99,reply);
            if(result==S::Warn&&before!=result)say("Driver","Back off, then.",speaker->pos,2.f);
            if(result==S::Fight||result==S::BackOff){
                if(result==S::Fight)provoke(*speaker,false);
                else{
                    speaker->state=Ped::Walk;
                    if(raised)peds.alarmOne(*speaker,pp);
                    else if(!leave)say("Driver","Fine. Just watch it.",speaker->pos,2.f);
                }
                speakerDriver=0;
            }
        }
    }

    // ---- drivers who have had enough
    for (size_t i = 0; i < vehicles.size(); i++) {
        auto& e = vehicles[i];
        if (e.confront <= 0) continue;
        if (!e.ai || !e.ai->enabled) { e.confront = 0; continue; }
        e.ai->blocked = 0; e.ai->hold = 0.3f; // brakes on
        if (e.v->speed() > 1.f) continue;
        e.confront -= dt;
        if (e.confront > 0) continue;
        e.confront = 0;
        if (!speakerDriver && glm::length(e.v->position() - pp) < 26.f) { driverOut(e, true); break; }
    }

    // ---- witnesses: once they are clear of it, one of them rings the police
    static const WitnessRules witnessRules = loadWitnessRules();
    auto& reports = traffic.reports;
    if (reports.caller) {
        Ped* p = peds.find(reports.caller);
        if (!out || wantedStars || reports.pending.stars || !p || !p->alive() || p->state == Ped::Down ||
            p->hostile || p->gang || p->cop || (reports.progress > 0 && (p->calling < 0 || p->state != Ped::Cower))) {
            reports.cancelCall();
        } else if (p->calling < 0) {
            peds.cower(*p, reports.incident, witnessRules.call + 1.5f);
            p->calling = 0; p->pose.trait = 1; p->witness = false;
            callCooldown = witnessRules.attempt;
        }
    }
    if (static bool done = getenv("BK_CALLER") == nullptr; !done && gameTime > 2.5) // debug: somebody 15 to 40 m off rings the police
        for (auto& p : peds.peds) if (float d = glm::length(p.pos - pp); !p.cop && p.alive() && d > 15.f && d < 40.f) {
            done = true; peds.cower(p, pp, witnessRules.call + 1.5f); reports.caller = p.id; reports.incident = pp; reports.stars = 1; p.calling = 0; p.pose.trait = 1; break;
        }
    for (auto& p : peds.peds) {
        if (p.calling >= 0) {
            if (traceStreet() && (int)(p.calling * 2.f) != (int)((p.calling + dt) * 2.f)) LOGI("street %.1f: %u on the phone, %.1f m away, walking %.1f m/s", gameTime, p.id, glm::length(p.pos - pp), p.going);
            if (p.id != reports.caller || p.state != Ped::Cower || !p.alive() || wantedStars > 0) {
                p.calling = -1;
                if (p.pose.trait == 1) p.pose.trait = 0;
                continue;
            }
            if (glm::length(p.pos - pp) < 12.f) { // the gun is coming their way: never mind the phone
                peds.alarmOne(p, pp); p.witness = true; reports.cancelCall();
                continue;
            }
            p.calling += dt; p.panic = std::max(p.panic, 0.5f);
            reports.progress = p.calling / witnessRules.call;
            if (p.calling >= witnessRules.call) {
                p.calling = -1; p.panic = 0; p.pose.trait = 0;
                reports.record(reports.incident, reports.stars, reports.heat);
                reports.cancelCall();
                callCooldown = witnessRules.report;
                if (traceStreet()) LOGI("street %.1f: %u got through to the police", gameTime, p.id);
            }
            continue;
        }
        if (p.id == jack.driver || !p.witness || !p.alive() || p.cop || p.gang || p.hostile || p.state == Ped::Down) continue;
        if (wantedStars > 0 || reports.pending.stars || !out) { p.witness = false; continue; }
        if (reports.caller || callCooldown > 0 || p.state != Ped::Flee || p.fledFor < witnessRules.flee || glm::length(p.pos - pp) < witnessRules.distance) continue;
        p.witness = false;
        vec3 threat = p.threat;
        const auto region = district_life::area(world.data.districtAt(threat.x,threat.z),threat.x,threat.z);
        if (p.id != oustedId && !aiRng.chance(witnessRules.chance * district_life::at(region,hour).calls)) continue;
        peds.cower(p, threat, witnessRules.call + 1.5f);
        reports.caller = p.id; reports.incident = threat; reports.stars = 1;
        p.calling = 0; p.pose.trait = 1;
        callCooldown = witnessRules.attempt;
        showToast("Someone is calling the police", 2.5f);
        if (traceStreet()) LOGI("street %.1f: %u stops to call the police", gameTime, p.id);
    }
}
