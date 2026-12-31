// Whoever stands behind an ordinary counter, as a person: they serve, can be hit, held up, or chased out of the shop. What a hold-up
// pays, how the staff take it and when the call goes out is GPT's (shop_incident.h); this is what is seen of it, and what it says on screen.
#include "game/game.h"
#include "render/ui.h"
#include <algorithm>

Outfit clerkOutfit(const Landmark& l);
using shop_loot::Staff;
namespace {
float flat(vec3 a, vec3 b) { return glm::length(vec2(a.x - b.x, a.z - b.z)); }
enum { SERVING, RUNNING, COMING, DONE };
}

bool Game::clerkServes(int lm) const { // nobody shops with somebody who is lying on the floor
    if (lm != counter.lm) return true;
    if (counter.mode != SERVING) return false;
    for (auto& p : peds.peds) if (p.id == counter.who) return p.alive() && p.state == Ped::Police && !p.hostile;
    return false;
}

void Game::closeCounter() {
    if (Ped* c = peds.find(counter.who); c && c->staff && c->alive()) peds.remove(counter.who);
    const int seen = counter.seen; counter = {}; counter.seen = seen;
}

// The single-use box from Circuit Cove: the call that is about to go out does not, for a while.
void Game::jamAlarm() {
    auto& job = traffic.security.shop;
    if (gadgets.jammers <= 0 || !job.active() || !job.loud || counter.jammed == job.store) return;
    counter.jammed = job.store; gadgets.jammers--; job.remaining += 20.f; showToast("Alarm jammer used: the call is held up for 20 seconds", 3.f);
}

void Game::updateCounter(float dt) {
    auto& C = counter; auto& sec = traffic.security; auto& job = sec.shop; const auto& shops = world.data.landmarks; const vec3 pp = playerTargetPos();
    if (!job.active()) C.jammed = -1;
    int best = -1; float bd = C.lm >= 0 ? 46.f : 34.f;
    for (size_t i = 0; i < shops.size(); i++) { const Landmark& l = shops[i]; if (!l.enterable || !l.shop.empty() || !l.pay.empty() || l.type == LandmarkType::Garage) continue; if (const float d = flat(pp, l.clerk) - ((int)i == C.lm ? 4.f : 0.f) - (flat(pp,l.counter)<2.2f ? 14.f : 0.f); d < bd) { bd = d; best = (int)i; } }
    if (best != C.lm) {
        closeCounter(); C.lm = best;
        if (best >= 0) { C.who = peds.spawnActor(shops[best].clerk, 0.f); if (Ped* c = peds.find(C.who)) { c->outfit = clerkOutfit(shops[best]); c->staff = true; c->hasCash = false; c->temper = Ped::Timid; } }
    }
    if (C.lm < 0) return;
    const Landmark& l = shops[C.lm]; Ped* c = peds.find(C.who); C.t += dt;
    const bool held = job.counterJob && job.store == C.lm && job.active(), inside = !current && interiorAt(pp) == C.lm, robbable = counterTarget(l);
    if (inside && !C.told) {
        C.told = true; const char* label = robberyLabel(C.lm);
        if (label && std::string(label) == "Robbable" && C.seen < 3 && !job.active() && (!mission.active || mission.lesson==2 || (training() && mission.place==C.lm && player.outfit.mask))) { C.seen++; showToast(l.name.substr(0, l.name.find(',')) + ": can be robbed. Shops like it have a $ on the map", 4.f); }
    }

    // ---- the person
    auto walk = [&](int pace) {
        while (C.at < C.way.size() && flat(C.way[C.at], c->pos) < 0.6f) C.at++;
        if (C.at < C.way.size()) { c->goal = C.way[C.at]; c->copMove = (uint8_t)pace; return false; }
        c->copMove = 0; c->goal = c->pos; return true; };
    auto wayOut = [&](bool street) { // round the end of the counter he is not at
        const float cx = l.clerk.x, half = std::min((l.inMx.x - l.inMn.x) * 0.35f, 5.f), s = pp.x > cx ? -1.f : 1.f, x = clampf(cx + s * (half + 0.75f), l.inMn.x + 0.5f, l.inMx.x - 0.5f);
        C.way = {vec3(x, l.floorY, l.clerk.z), vec3(x, l.floorY, l.clerk.z + 2.2f)}; C.at = 0;
        if (street) { C.way.push_back(vec3(cx + s * 0.8f, l.floorY, l.clerk.z + 3.2f)); C.way.push_back(vec3(cx, l.floorY, l.inMx.y - 1.f)); C.way.push_back(vec3(cx + s, l.floorY, l.inMx.y + 3.f)); } };
    const bool well = c && c->alive() && c->staff && c->state != Ped::Down;
    if (well) {
        if (C.mode == SERVING && c->health < 99.f) { C.mode = DONE; if (!held) say("Clerk", "Stop! Take what you want!", c->pos, 2.5f); }
        if (C.mode != DONE && c->state != Ped::Police) { c->state = Ped::Police; c->path.clear(); c->goal = c->pos; }
        vec3 want(0); // hands up, into the register, down behind the counter
        if (held && C.mode == SERVING) switch (job.staff) { case Staff::Threaten: want.x = 1.f; break; case Staff::Hesitate: want.x = 0.5f; break; case Staff::HandOver: (job.till ? want.x : want.y) = 1.f; break; case Staff::Defuse: want.x = 0.3f; break; default: break; }
        C.ease += (want - C.ease) * expDecay(4.f, dt); HumanPose& o = c->pose;
        if (C.mode == SERVING) {
            c->goal = c->pos; c->copMove = 0; if (c->going < 0.3f) c->pos += (l.clerk - c->pos) * vec3(1, 0, 1) * std::min(1.f, dt * 1.6f);
            const float to = inside || flat(pp, l.clerk) < 8.f ? std::atan2(pp.x - l.clerk.x, pp.z - l.clerk.z) * (held ? 1.f : 0.7f) : 0.f; c->yaw += clampf(wrapAngle(to - c->yaw) * expDecay(3.5f, dt), -3.f * dt, 3.f * dt);
            o.handsUp = C.ease.x; o.stoop = 0.25f * C.ease.y;
            for (int i = 0; i < 2; i++) { o.reach[i] = vec3(i ? -0.10f : 0.10f, 1.10f + 0.02f * std::sin(o.time * 7.f + i * 3.f), 0.48f); o.reachK[i] = C.ease.y; }
        } else { for (float& k : o.reachK) k = std::max(0.f, k - dt * 4.f); o.stoop = 0; if (C.mode != DONE) o.handsUp = std::max(0.f, o.handsUp - dt * 3.f); }
        if (C.mode == RUNNING && walk(1)) { c->staff = c->actor = false; c->state = Ped::Walk; peds.alarmOne(*c, pp); c->witness = true; C.mode = DONE; }
        else if (C.mode == COMING && walk(1)) { c->staff = c->actor = false; provoke(*c, false); C.mode = DONE; }
        else if (C.mode == DONE && c->staff) { if (c->state != Ped::Cower) peds.cower(*c, pp, 4.f); c->threat = pp; c->panic = 4.f; if (!inside && flat(pp, l.clerk) > 25.f) { C.mode = SERVING; c->health = 100.f; c->state = Ped::Police; } }
    } else if (C.mode == SERVING) C.mode = DONE;

    // ---- a gun on them (the rules of the hold-up are GPT's)
    const bool onFoot = !current && !tumble.down && !grapple.on && !afloat() && wastedTimer < 0 && bustedTimer < 0 && (!mission.active || mission.lesson==2 || (training() && mission.place==C.lm && player.outfit.mask)) && shopOpen < 0;
    const bool aimed = onFoot && arsenal.current >= W_PISTOL && arsenal.current <= W_RIFLE && input->a.aim && player.pose.aim > .55f;
    const bool atCounter = onFoot && counterNear(player.position()) == C.lm;
    if (sec.storeRestock.size() < shops.size()) sec.storeRestock.resize(shops.size());
    auto start = [&] {
        auto config = shop_loot::defaults(l.type == LandmarkType::Store ? shop_loot::Tier::Low : shop_loot::Tier::Medium); config.hasValuables = true; config.hasKeypad = false;
        if(commercial(l)) { config.securityTier=shop_loot::Tier::High; config.takeRange={3000,9000}; config.hasKeypad=true; }
        else config.takeRange={800,2400};
        static const char* fix = getenv("BK_ROBREACT"); if (!job.begin(C.lm, config, training() ? 0 : fix ? atoi(fix) : (int)(aiRng.f() * 100), (int)(aiRng.f() * 100))) return false;
        job.counterJob = true; job.identify(player.outfit.mask ? "Suspect wearing a bandana" : player.outfit.shades ? "Suspect wearing shades" : player.outfit.hat != HAT_NONE ? "Suspect wearing a hat" : "Suspect on foot", player.outfit.mask);
        sec.storeRestock[C.lm] = gameTime + 300; return true; };
    const bool open = robbable && !job.active() && !wantedStars && (!mission.active || mission.lesson==2 || (training() && mission.place==C.lm && player.outfit.mask)) && gameTime >= sec.storeRestock[C.lm];
    bool onClerk = false;
    if (robbable && atCounter && aimed && well && (!job.active() || job.counterJob)) {
        const vec3 chest = c->pos + vec3(0, 1.25f, 0), delta = chest - vec3(cam.pos);
        onClerk = glm::length(delta) > 0.1f && (aimLock.id == c->id || glm::dot(glm::normalize(delta), cam.forward) > .978f) && lineOfSight(player.position() + vec3(0, 1.5f, 0), chest);
        if (onClerk && open && C.mode == SERVING && start()) { job.threaten(glm::length(player.position() - l.clerk)); jamAlarm(); say("You", "Open the register. Now.", pp, 2.5f); }
    } else if (atCounter && open && C.mode == DONE && !(c && c->hostile)) { // nobody left to ask
        offer("Empty the till", nullptr);
        if (input->a.choiceA) { input->a.choiceA = false; if (start()) { job.staff = Staff::Flee; job.workerMoved = true; job.escalate(); jamAlarm(); } }
    }
    if (!job.counterJob || job.outside || job.store != C.lm || !job.active()) return;
    if (!onFoot || flat(player.position(), l.counter) > 5.f) {
        const int cash = job.cashTake, goods = job.baggedValuables; job.exit();
        if (wastedTimer < 0 && bustedTimer < 0) showToast(cash || goods ? "Out with $" + std::to_string(cash) + (goods ? " and goods worth $" + std::to_string(goods) + " (Map > Fences)" : "") : std::string("Out with nothing"), 4.f);
        return;
    }
    if (job.staff == Staff::Threaten || job.staff == Staff::Hesitate) {
        if (!aimed || (!onClerk && !wantedStars)) { job.defuse(); say("Clerk", "Okay... just go.", c ? c->pos : l.clerk, 2.f); }
        return;
    }
    if (job.staff == Staff::Defuse) return;
    if (!job.workerMoved) {
        job.workerMoved = true;
        if (!well) {}
        else if (job.staff == Staff::Draw) { say("Clerk", "Wrong store!", c->pos, 2.f); c->staff = c->actor = false; C.mode = DONE; provoke(*c, true); c->fireTimer = 1.1f; }
        else if (job.staff == Staff::Rush) { say("Clerk", "Not today!", c->pos, 2.f); C.mode = COMING; wayOut(false); }
        else if (job.staff == Staff::Flee) { say("Clerk", "Keep it! I'm gone!", c->pos, 2.5f); C.mode = RUNNING; wayOut(true); }
        else say("Clerk", "Okay, okay! Take it easy!", c->pos, 2.5f);
    }
    C.fight = C.mode == COMING || (c && c->hostile && c->alive() && c->state != Ped::Down && flat(c->pos, l.clerk) < 12.f);
    if (!C.fight && atCounter && glm::length(player.velocity) < 1.f && (onClerk || wantedStars || job.staff != Staff::HandOver)) {
        job.timeAtCounter += dt;
        if (!job.till && job.timeAtCounter >= (job.staff == Staff::HandOver ? 1.6f : 3.f)) {
            const int cash = job.takeCash(); money += std::min(cash, std::numeric_limits<int>::max() - std::max(0, money));
            if (audioOk) audio.playUI(Sfx::Cash); showToast("+$" + std::to_string(cash) + " from the till", 2.f);
        }
        if (job.till && !job.baggedValuables && job.timeAtCounter >= 5.f) {
            const bool tech=commercial(l);
            const int loot=tech ? aiRng.irange(5000,12000) : aiRng.irange(400,1600);
            if(job.bag(loot,fenceBag,watchCounter(l)?shop_loot::Kind::Jewelry:tech?shop_loot::Kind::Tech:shop_loot::Kind::Mixed) && training()) {
                mission.stage=2;
                showToast("Bag secured. Leave the store and lose the search.",3.f);
            }
        }
        if (job.baggedValuables && commercial(l) && !job.desk && job.timeAtCounter>=11.f) {
            const int safe=job.takeBackRoom(aiRng.irange(4000,14000));
            money+=std::min(safe,std::numeric_limits<int>::max()-money);
            showToast("Office safe opened +$"+std::to_string(safe),3.f);
        }
    }
}

// What is going on at the counter, in one line and a bar.
void Game::drawCounter(float W, float H, float s) {
    const auto& job = traffic.security.shop; if (!job.counterJob || job.outside || job.store != counter.lm || !job.active() || showMap || wastedTimer >= 0 || bustedTimer >= 0) return;
    const vec4 white(1, 1, 1, 0.95f), amber(1.f, 0.74f, 0.30f, 1.f), green(0.36f, 1.f, 0.56f, 1.f);
    auto note = [&](const std::string& t, float y, vec4 c, float px) { const float w = ui::textWidth(t.c_str(), px * s); ui::rect(W * 0.5f - w * 0.5f - 12 * s, y - 5 * s, w + 24 * s, px * s + 12 * s, vec4(0, 0, 0, 0.5f)); ui::text(W * 0.5f, y, t.c_str(), px * s, c, 1); };
    const bool given = job.staff == Staff::HandOver; const float y = H * 0.10f, need = given ? 1.6f : 3.f; float k = -1;
    if (job.staff == Staff::Threaten || job.staff == Staff::Hesitate) note(job.staff == Staff::Hesitate ? "They are stalling: keep the gun on them" : "Keep the gun on them, or lower it to back off", y, amber, 20.f);
    else if (job.staff == Staff::Defuse) note("You backed off. Leave before the police get here", y, white, 20.f);
    else if (counter.fight) note("The clerk is fighting back", y, amber, 20.f);
    else if (!job.till) { note(given ? "Clerk is emptying the register" : "Nobody at the till: stay at the counter to empty it", y, white, 20.f); k = job.timeAtCounter / need; }
    else if (!job.baggedValuables) { note(given ? "Keep aiming for the goods bag" : "Bagging the goods", y, white, 20.f); k = (job.timeAtCounter - need) / (5.f - need); }
    else if (!job.desk && commercial(world.data.landmarks[counter.lm])) note("Keep aiming for the office safe", y, amber, 20.f);
    else note("That is everything. Get out", y, green, 20.f);
    if (k >= 0) { const float w = 240 * s; ui::rect(W * 0.5f - w * 0.5f, y + 36 * s, w, 7 * s, vec4(0.02f, 0.03f, 0.06f, 0.66f)); ui::rect(W * 0.5f - w * 0.5f, y + 36 * s, w * saturate(k), 7 * s, green); }
    if (job.loud && job.remaining > 0) { char b[64]; if (gadgets.scanner) snprintf(b, sizeof b, "Police scanner: units sent in %d s", (int)std::ceil(job.remaining)); else snprintf(b, sizeof b, "The alarm has been raised"); note(b, H * 0.045f, job.remaining < 6.f && gadgets.scanner ? vec4(1, 0.35f, 0.25f, 1) : amber, 18.f); }
}
