// Robbing a payday lender. A guard in the lobby, two people behind armoured glass, a staff door to pick, a steel one to blow, somebody
// in the stockroom who will ring for help, and a safe. What is in the safe is marked: it is carried apart from clean cash and only a
// fence will change it, for less. Places are Landmark::PaySpot; numbers are in data/payday.json.
#include "game/game.h"
#include "render/ui.h"
#include <algorithm>
#include <nlohmann/json.hpp>

Outfit clerkOutfit(const Landmark& l);

namespace {
struct Rules {
    int tray[2] = {2000, 6000}, drawer[2] = {800, 1200}, safe[2] = {5000, 22000}, goods[2] = {2000, 3000}; float rate = 0.6f, restock = 1500;
    float pick = 5, panel = 3.5f, plant = 2.4f, fuse = 4.5f, crack = 10, call = 6, draw = 1.7f, blast = 22, blastOff = 45;
};
const Rules& rules() {
    static const Rules R = [] {
        Rules r; std::string text; if (!loadGameFile("data/payday.json", text)) { LOGE("Missing data/payday.json, using defaults"); return r; }
        const auto j = nlohmann::json::parse(text, nullptr, false); if (!j.is_object()) { LOGE("Invalid payday.json, using defaults"); return r; }
        auto pair = [&](const char* k, int* o) { if (j.contains(k) && j[k].is_array() && j[k].size() == 2 && j[k][0].is_number() && j[k][1].is_number()) { o[0] = std::clamp(j[k][0].get<int>(), 0, 100000); o[1] = std::clamp(j[k][1].get<int>(), 0, 100000); } };
        auto num = [](const nlohmann::json& o, const char* k, float& v, float lo, float hi) { if (o.is_object() && o.contains(k) && o[k].is_number()) v = clampf(o[k].get<float>(), lo, hi); };
        pair("tray", r.tray); pair("drawers", r.drawer); pair("safe", r.safe); pair("goods", r.goods); if (r.tray[1] < r.tray[0]) std::swap(r.tray[0], r.tray[1]); if (r.safe[1] < r.safe[0]) std::swap(r.safe[0], r.safe[1]);
        num(j, "fenceRate", r.rate, 0.05f, 1.f); float m = r.restock / 60; num(j, "restockMinutes", m, 0, 600); r.restock = m * 60;
        if (j.contains("seconds")) { const auto& s = j["seconds"]; num(s, "pickLock", r.pick, 0.5f, 60); num(s, "panel", r.panel, 0.5f, 60); num(s, "plant", r.plant, 0.5f, 60); num(s, "fuse", r.fuse, 2, 30); num(s, "safe", r.crack, 1, 120); num(s, "keeperCall", r.call, 1, 60);
            num(s, "guardDraw", r.draw, 0.4f, 10); num(s, "policeAfterBlast", r.blast, 3, 300); num(s, "policeAfterBlastPanelOff", r.blastOff, 3, 300); }
        return r;
    }();
    return R;
}
using LM = Landmark;
float flat(vec3 a, vec3 b) { return glm::length(vec2(a.x - b.x, a.z - b.z)); }
bool trace() { static const bool t = getenv("BK_PAY") != nullptr || getenv("BK_STREET_TRACE") != nullptr; return t; }
enum Act { None, StaffPick, Alarm, Drawer0, Drawer1, PlantIt, Crack, SafeCash, Loot0, Loot1, PushBar, KnockOut, BandanaOn, BandanaOff };
}

float Game::markedRate() const { return rules().rate; }

void Game::openPayday(int lm) {
    closePayday(); auto& P = payday; P = {}; P.lm = lm; const LM& l = world.data.landmarks[lm]; const Rules& R = rules(); auto S = [&](int k) { return l.pay[k]; };
    P.fresh = shopRest[lm] <= 0;
    if (P.fresh) { P.tray = aiRng.irange(R.tray[0], R.tray[1]); P.drawer[0] = R.drawer[0]; P.drawer[1] = R.drawer[1]; P.safe = aiRng.irange(R.safe[0], R.safe[1]) / 20 * 20; P.goods[0] = R.goods[0]; P.goods[1] = R.goods[1]; }
    auto post = [&](int spot, vec3 half) { return physics.addPost(S(spot) + vec3(0, 1.06f, 0), half); };
    P.door[0] = post(LM::PStaffDoor, vec3(0.5f, 1.06f, 0.06f)); P.door[1] = post(LM::PSteel, vec3(0.5f, 1.06f, 0.07f)); P.door[2] = post(LM::PBackDoor, vec3(0.5f, 1.06f, 0.07f));
    Rng who((uint64_t)(l.pos.x * 7.f + l.pos.z * 3.f) + 11);
    auto hire = [&](int spot, float yaw) { const uint32_t id = peds.spawnActor(S(spot), yaw); if (Ped* p = peds.find(id)) { p->staff = true; p->hasCash = false; p->temper = Ped::Timid; } return id; };
    P.guard = hire(LM::PGuard, 0.f); P.teller[0] = hire(LM::PTeller0, 0.f); P.teller[1] = hire(LM::PTeller1, 0.f); P.keeper = hire(LM::PKeeper, PI * 0.5f);
    if (Ped* g = peds.find(P.guard)) { Outfit o = randomPerson(who, Sex::Man); wearPlain(o); o.top = TOP_UNIFORM; o.shirt = rgb(0xe8e6de); o.shirt2 = rgb(0x1b2a3a); o.pants = rgb(0x20262e); o.shoes = rgb(0x141414); o.shoe = SHOE_BOOT; o.bottom = BOT_SLACKS; o.hat = HAT_POLICE; o.hatColor = rgb(0x20262e); o.shades = false; if (o.hairStyle == HAIR_AFRO || o.hairStyle == HAIR_CURLS || o.hairStyle == HAIR_BUN) o.hairStyle = HAIR_BUZZ; g->outfit = o; g->temper = Ped::Brave; }
    const uint32_t SHIRT[3] = {0x1f6b45, 0xe9e4d4, 0x4a5560}; const uint32_t ID[3] = {P.teller[0], P.teller[1], P.keeper};
    for (int i = 0; i < 3; i++) if (Ped* p = peds.find(ID[i])) { Outfit o = randomPerson(who); wearPlain(o); o.top = i == 1 ? TOP_SHIRT : TOP_POLO; o.shirt = rgb(SHIRT[i]); o.shirt2 = rgb(0xffe27a); o.pants = rgb(0x2a2c30); o.bottom = BOT_SLACKS; o.hat = HAT_NONE; o.shades = false; p->outfit = o; }
    if (trace()) LOGI("pay %.1f: %s opens, tray %d safe %d", gameTime, l.name.c_str(), P.tray, P.safe);
}

void Game::closePayday() {
    auto& P = payday; if (P.lm < 0) return; if (P.touched) shopRest[P.lm] = rules().restock;
    for (uint32_t id : {P.guard, P.teller[0], P.teller[1], P.keeper}) if (Ped* p = peds.find(id); p && p->staff && p->alive()) peds.remove(id);
    for (auto& d : P.door) if (!d.IsInvalid()) physics.removeBody(d);
    P = {};
}

// The same record as any other shop job (shop_incident.h), so that the police hear of it the same way.
bool Game::payRecord() {
    auto& P = payday; auto& job = traffic.security.shop; if (P.lm < 0) return false; if (job.store == P.lm && P.booked) return true; if (P.booked) return false;
    if (!job.begin(P.lm, shop_loot::defaults(shop_loot::Tier::High), aiRng.irange(0, 99), aiRng.irange(0, 99))) return false;
    P.booked = true; job.securityDisarmed = P.panelOff; const bool hid = player.outfit.mask;
    job.identify(hid ? "Masked suspect" : player.outfit.shades ? "Suspect wearing shades" : player.outfit.hat != HAT_NONE ? "Suspect wearing a hat" : "Suspect on foot", hid);
    return true;
}
void Game::payReport(const char* how, float within) {
    auto& P = payday; if (P.reported && within <= 0) return; if (!payRecord()) return; auto& job = traffic.security.shop; const bool first = !P.reported;
    job.escalate(); if (within > 0) job.remaining = first ? within : std::min(job.remaining, within); P.reported = true; if (how) showToast(how, 3.f); jamAlarm();
    if (trace()) LOGI("pay %.1f: %s, police in %.1f s", gameTime, how ? how : "report", job.remaining);
}
void Game::payEarn(int amount, int kind) { // 0 clean cash, 1 merchandise, 2 marked bills
    if (amount <= 0) return; auto& P = payday;
    if (kind == 1) { if (!fenceBag.take(amount,shop_loot::Kind::Jewelry)) return; } else if (kind == 2) marked += amount; else take += amount;
    if (payRecord()) { auto& job = traffic.security.shop; (kind == 1 ? job.baggedValuables : job.cashTake) += amount; }
    P.touched = P.robbed = true; P.gains.insert(P.gains.begin(), {amount, kind, 3.f}); if (P.gains.size() > 5) P.gains.pop_back();
    if (audioOk) audio.playUI(Sfx::Cash); input->rumble(0.1f, 0.25f, 70);
}

int Game::paydayChoice(vec3& at) const {
    const auto& P = payday; if (P.lm < 0 || current || wastedTimer >= 0 || bustedTimer >= 0 || grapple.on || tumble.down) return None;
    const LM& l = world.data.landmarks[P.lm]; const vec3 p = player.position(); auto S = [&](int k) { return l.pay[k]; }; if (std::fabs(p.y - l.floorY) > 1.2f) return None;
    int best = None; float bd = 1e9f; auto offer_ = [&](int what, vec3 stand, vec3 thing, float reach) { const float d = flat(p, stand); if (d < reach && d < bd) { bd = d; best = what; at = thing; } };
    const bool in = interiorAt(p) == P.lm, staffSide = p.z < S(LM::PStaffDoor).z, stock = p.z < S(LM::PSteel).z;
    if (!in) { if (p.z > S(LM::PFrontIn).z && !P.robbed && !player.outfit.mask) offer_(BandanaOn, S(LM::PFrontOut), p, 3.2f); return best; }
    for (const auto& q : peds.peds) if (q.id == P.guard && q.staff && q.alive() && q.state != Ped::Down && !P.guardOut) { const float d = flat(p, q.pos), side = std::fabs(wrapAngle(std::atan2(p.x - q.pos.x, p.z - q.pos.z) - q.yaw)); if (d < 1.25f && (side > 1.9f || q.pose.handsUp > 0.6f)) offer_(KnockOut, q.pos, q.pos + vec3(0, 1.35f, 0), 1.3f); if (best == KnockOut) return best; }
    if (!P.open[0] && !staffSide) offer_(StaffPick, S(LM::PStaffOut), S(LM::PStaffDoor) + vec3(0.36f, 1.0f, 0.12f), 1.1f);
    if (staffSide && !stock) {
        if (!P.panelOff) offer_(Alarm, S(LM::PPanel) - vec3(0.75f, 0, 0), S(LM::PPanel), 1.0f);
        for (int i = 0; i < 2; i++) if (P.drawer[i] > 0) offer_(Drawer0 + i, vec3(S(LM::PDrawer0 + i).x, 0, S(LM::PDrawer0 + i).z - 0.75f), S(LM::PDrawer0 + i), 1.0f);
        if (!P.open[1] && P.fuse < 0) offer_(PlantIt, S(LM::PSteelOut), S(LM::PSteel) + vec3(0.30f, 1.05f, 0.14f), 1.3f);
    }
    if (stock) {
        if (P.safe > 0) offer_(P.cracked ? SafeCash : Crack, S(LM::PAtSafe), S(LM::PSafe) + vec3(P.cracked ? 0.f : 0.14f, P.cracked ? 0.60f : 0.74f, P.cracked ? 0.1f : 0.40f), 1.1f);
        for (int i = 0; i < 2; i++) if (P.goods[i] > 0) offer_(Loot0 + i, S(LM::PLoot0 + i) + vec3(0, 0, p.z > S(LM::PLoot0).z ? 0.85f : -0.85f), S(LM::PLoot0 + i) + vec3(0, 0.12f, 0), 0.85f);
        if (!P.open[2]) offer_(PushBar, S(LM::PBackIn), S(LM::PBackDoor) + vec3(0, 1.0f, 0.12f), 1.0f);
    }
    return best;
}

void Game::paydayInput(float dt) {
    auto& a = input->a; auto& P = payday;
    if(training() && mission.stage<2 && !current && !paused && !showMap && shopOpen<0 &&
       glm::length(player.position()-world.data.landmarks[mission.place].pos)<18.f) {
        if(!player.outfit.mask && a.enterExitPressed) { player.outfit.mask=true; a.enterExitPressed=false; showToast("Bandana on",1.5f); }
        return;
    }
    if (P.lm < 0) { // off with it, once out of sight: nobody is looking for a bare face
        if (player.outfit.mask && !current && !paused && !showMap && shopOpen < 0 && wantedStars == 0 && a.enterExitPressed && !nearestEnterable(3.4f) && counterNear(player.position()) < 0) { player.outfit.mask = false; traffic.security.shop.removeDisguise(); a.enterExitPressed = false; showToast("Bandana off", 1.5f); }
        return; }
    paydayBot(dt); if (paused || showMap || shopOpen >= 0) return;
    const LM& l = world.data.landmarks[P.lm]; const Rules& R = rules(); auto S = [&](int k) { return l.pay[k]; }; const vec3 p = player.position(); vec3 at; auto& act = P.act;
    if (act.what == None) {
        const int c = paydayChoice(at); if (c == None || !a.enterExitPressed) return; a.enterExitPressed = false; hands = {};
        if (c == BandanaOn) { player.outfit.mask = true; if (audioOk) audio.play(Sfx::StepSoft, p, 0.6f); showToast("Bandana on: cameras get nothing. The guard will not like it", 3.f); return; }
        float need = 0.9f; switch (c) { case StaffPick: need = R.pick; break; case Alarm: need = R.panel; break; case PlantIt: need = R.plant; break; case Crack: need = R.crack; break; case SafeCash: need = 1.25f; break; case KnockOut: need = 0.62f; break; case PushBar: need = 0.45f; break; default: need = 1.1f; }
        act = {c, 0, need, at}; if (trace()) LOGI("pay %.1f: starts %d", gameTime, c); return;
    }
    const bool dials = act.what == StaffPick || act.what == Crack;
    if (act.what != KnockOut && (glm::length(a.move) > 0.5f || a.enterExitPressed || a.jumpPressed || a.aim) || grapple.on || tumble.down || current || flat(act.at, p) > 2.2f) { act = {}; hands = {}; a.enterExitPressed = false; return; }
    if (dials) workHands(dt, true, act.what == Crack);
    act.t += dt; a.move = vec2(0); a.fire = a.firePressed = a.sprint = a.coverPressed = false; a.weaponNext = a.weaponPrev = false; const vec3 to = act.at - p; player.yaw += wrapAngle(std::atan2(to.x, to.z) - player.yaw) * expDecay(8.f, dt);
    if (act.t < act.need) return;
    const int done = act.what; act = {}; hands = {}; P.touched |= done != StaffPick;
    auto swing = [&](int i, Sfx s, float v) { P.open[i] = true; if (!P.door[i].IsInvalid()) physics.removeBody(P.door[i]); P.door[i] = JPH::BodyID(); if (audioOk) audio.play(s, S(i == 0 ? LM::PStaffDoor : i == 1 ? LM::PSteel : LM::PBackDoor), v); };
    switch (done) {
    case StaffPick: swing(0, Sfx::DoorOpen, 0.6f); break;
    case PushBar: swing(2, Sfx::DoorOpen, 0.8f); break;
    case Alarm: P.panelOff = true; if (P.booked) { auto& job = traffic.security.shop; job.securityDisarmed = true; if (P.reported && job.active() && job.remaining > 0 && !P.calledIn) job.remaining += 20.f; } if (audioOk) audio.playUI(Sfx::Chime); showToast("Security system off", 2.f); break;
    case Drawer0: case Drawer1: { int& c = P.drawer[done - Drawer0]; payEarn(c, 0); c = 0; if (P.drawer[0] <= 0 && P.drawer[1] <= 0 && !P.asked) { P.asked = true; say("You", "Anything else?", p, 2.f); P.answer = 1.8f; } break; }
    case PlantIt: P.fuse = R.fuse; showToast("Get back", 2.f); if (audioOk) audio.play(Sfx::Click, S(LM::PSteel), 1.f, 1.6f); break;
    case Crack: P.cracked = true; if (audioOk) audio.play(Sfx::Rack, S(LM::PSafe), 0.8f); showToast("Marked bills. A neighborhood fence will change them", 3.f); break;
    case SafeCash: { const int n = P.safe < 1500 ? P.safe : std::min(P.safe, P.safe / 2 + 200); P.safe -= n; payEarn(n, 2); if (P.safe > 0) act = {SafeCash, 0, 1.25f, S(LM::PSafe) + vec3(0, 0.60f, 0.1f)}; break; }
    case Loot0: case Loot1: payEarn(P.goods[done - Loot0], 1); P.goods[done - Loot0] = 0; break;
    case KnockOut: if (Ped* g = peds.find(P.guard)) { const vec3 d = glm::normalize(vec3(g->pos.x - p.x, 0, g->pos.z - p.z) + vec3(1e-3f, 0, 0)); g->health = std::min(g->health, 45.f); g->pose.handsUp = 0; peds.topple(*g, d * 2.2f); g->stayDown = 12.f; g->out = true; P.guardOut = true; P.shots++; if (audioOk) audio.play(Sfx::Punch, g->pos + vec3(0, 1.4f, 0), 1.f); input->rumble(0.6f, 0.4f, 120); shake = std::max(shake, 0.15f); } break;
    default: break;
    }
    if (trace()) LOGI("pay %.1f: did %d, take %d marked %d goods %d", gameTime, done, take, marked, goodsHeld());
}

void Game::updatePayday(float dt) {
    auto& P = payday; const Rules& R = rules(); const vec3 pp = playerTargetPos();
    if (marked > 0 && (wastedTimer >= 0 || bustedTimer >= 0)) { showToast("Lost the marked bills: $" + std::to_string(marked), 3.f); marked = 0; }
    int near_ = -1; float nd = P.lm >= 0 ? 80.f : 55.f;
    for (size_t i = 0; i < world.data.landmarks.size(); i++) { const LM& l = world.data.landmarks[i]; if (l.pay.empty()) continue; if (const float d = flat(pp, l.clerk) - ((int)i == P.lm ? 20.f : 0.f); d < nd) { nd = d; near_ = (int)i; } }
    if (near_ != P.lm) { if (near_ >= 0) openPayday(near_); else closePayday(); }
    if (P.lm < 0) return;
    const LM& l = world.data.landmarks[P.lm]; auto S = [&](int k) { return l.pay[k]; }; const bool inside = !current && interiorAt(pp) == P.lm, staffSide = inside && pp.z < S(LM::PStaffDoor).z, stock = inside && pp.z < S(LM::PSteel).z;
    for (auto& g : P.gains) g.left -= dt; while (!P.gains.empty() && P.gains.back().left <= 0) P.gains.pop_back();
    for (int i = 0; i < 3; i++) P.swing[i] += ((P.open[i] ? 1.f : 0.f) - P.swing[i]) * expDecay(i == 1 ? 12.f : 4.f, dt); P.lid += ((P.cracked ? 1.f : 0.f) - P.lid) * expDecay(2.5f, dt);
    const bool out = wastedTimer < 0 && bustedTimer < 0, armed = !current && out && arsenal.current != W_FIST && arsenal.current != W_GRENADE, raised = armed && aimingNow() && aimBlend > 0.35f;
    const bool shot = P.shots > P.heard; P.heard = P.shots; const vec3 eye(cam.pos), look = glm::normalize(cam.forward); static const bool rig = getenv("BK_PAY") != nullptr;
    auto pointed = [&](const Ped& p, bool throughGlass) { // the gun is on them. Glass stops the bullet, not the message
        const vec3 c = p.pos + vec3(0, 1.2f, 0), r = c - eye; const float d = glm::length(p.pos - pp), along = glm::dot(r, look); if (!raised || d > 11.f || !(throughGlass ? inside : lineOfSight(pp + vec3(0, 1.5f, 0), c))) return false;
        return rig || aimLock.id == p.id || (along > 0 && glm::length(r - look * along) < 0.6f + 0.05f * d); };
    auto face = [&](Ped& p, vec3 at, float rate = 5.f) { if (p.going < 0.25f) { const vec3 d = at - p.pos; p.yaw += clampf(wrapAngle(std::atan2(d.x, d.z) - p.yaw) * expDecay(rate, dt), -3.4f * dt, 3.4f * dt); } };
    auto up = [&](Ped& p, float k) { p.pose.handsUp += (k - p.pose.handsUp) * expDecay(4.f, dt); };
    auto reach = [&](Ped& p, vec3 at, float k) { const vec3 w = glm::angleAxis(-p.yaw, vec3(0, 1, 0)) * (at - p.pos) / p.scale; const float b = std::sin(p.pose.time * 6.f) * 0.03f; for (int i = 0; i < 2; i++) { p.pose.reach[i] = w + vec3(i ? -0.09f : 0.09f, i ? b : -b, 0); p.pose.reachK[i] += (k - p.pose.reachK[i]) * expDecay(6.f, dt); } };
    auto to = [&](Ped& p, vec3 at, int pace) { if (flat(p.pos, at) < 0.5f) { p.copMove = 0; p.goal = p.pos; return true; } p.goal = at; p.copMove = (uint8_t)pace; return false; };
    auto fit = [&](Ped* p) { return p && p->alive() && p->staff && p->state != Ped::Down; };
    auto hold_ = [&](Ped& p) { if (p.state != Ped::Police && p.state != Ped::Cower) { p.state = Ped::Police; p.path.clear(); p.goal = p.pos; } };

    // ---- the explosive: beeps quicker and quicker, then the steel door is gone
    if (P.fuse > 0) {
        const float was = P.fuse, rate = P.fuse < 1.6f ? 7.f : 2.5f; P.fuse -= dt; if ((int)(was * rate) != (int)(P.fuse * rate) && audioOk) audio.play(Sfx::Click, S(LM::PSteel), 0.9f, 2.4f);
        if (P.fuse <= 0) {
            const vec3 c = S(LM::PSteel) + vec3(0, 1.0f, 0.25f); P.open[1] = true; if (!P.door[1].IsInvalid()) physics.removeBody(P.door[1]); P.door[1] = JPH::BodyID(); P.loud = P.touched = true;
            explode(c, 0.42f, nullptr); for (int i = 0; i < 3; i++) effects.impact(c + vec3(aiRng.range(-0.4f, 0.4f), aiRng.range(-0.6f, 0.8f), 0), vec3(0, 0.4f, 1), true);
            payReport("Crime reported", P.panelOff ? R.blastOff : R.blast); P.shaken = 3.5f; peds.alarm(S(LM::PFrontOut), 30.f);
        }
    }

    // What the police hear about it: a door blown off its hinges, and the dead. Two stars for either, three for both or for a second body.
    if (P.booked && wantedStars > 0) {
        if (P.open[1]) P.bang += dt;
        for (uint32_t id : {P.guard, P.teller[0], P.teller[1], P.keeper}) if (const Ped* q = peds.find(id); q && !q->alive() && std::find(P.dead.begin(), P.dead.end(), id) == P.dead.end()) { P.dead.push_back(id); P.word = 4.f; }
        P.word = std::max(0.f, P.word - dt);
        const int due = std::min(3, 1 + (P.bang > 12.f ? 1 : 0) + (P.word <= 0 ? (int)P.dead.size() : 0));
        if (wantedStars < due) { if (trace()) LOGI("pay %.1f: %d stars, %d dead", gameTime, due, (int)P.dead.size()); forceWanted(due, l.pos); }
    }
    // ---- the guard: watches the door, does not like masks or people at the staff door, and is quick with his hands
    Ped* g = peds.find(P.guard);
    if (g && g->hostile) P.guardMad = true;
    if (fit(g) && !P.guardOut) {
        hold_(*g); const float d = glm::length(g->pos - pp); const bool sees = inside && !staffSide && d < 11.f, aimed = pointed(*g, false);
        P.guardHeld = aimed ? P.guardHeld + dt : std::max(0.f, P.guardHeld - dt * 0.5f);
        auto fight = [&](bool gun) { g->staff = false; g->actor = false; g->pose.handsUp = 0; g->pose.reachK[0] = g->pose.reachK[1] = 0; provoke(*g, gun); g->angry = 60.f; P.guardMad = true; P.loud = true; };
        if (g->health < 99.f) { say("Guard", "Big mistake!", g->pos, 2.f); fight(armed); }
        else if (P.yield) { up(*g, 1.f); face(*g, pp); g->copMove = 0; g->goal = g->pos; P.guardLoose = aimed ? 0.f : P.guardLoose + dt; if (P.guardLoose > 7.f && d > 3.f) { say("Guard", "Enough of this.", g->pos, 2.f); fight(true); } }
        else if (sees && (aimed || (shot && d < 12.f) || (raised && d < 9.f))) { // who is quicker
            P.guardDraw += dt; face(*g, pp, 9.f); P.loud = true; if (P.guardDraw < dt * 1.5f) { say("Guard", "Gun! Drop it!", g->pos, 2.f); P.nerve = aiRng.f(); payRecord(); if (P.booked) traffic.security.shop.threaten(d); }
            reach(*g, g->pos + glm::angleAxis(g->yaw, vec3(0, 1, 0)) * vec3(-0.22f, 0.92f, 0.05f), 0.8f);
            if (P.guardHeld > 0.7f && P.nerve < 0.62f) { P.yield = true; say("Guard", "Okay. Okay. Hands are up.", g->pos, 2.5f); }
            else if (P.guardDraw > R.draw) fight(true);
        } else {
            P.guardDraw = std::max(0.f, P.guardDraw - dt * 0.3f); for (float& k : g->pose.reachK) k = std::max(0.f, k - dt * 3.f); up(*g, 0);
            const bool atDoor = P.act.what == StaffPick || (staffSide && P.open[0]), masked = player.outfit.mask, gun = armed && inside; const float off = std::fabs(wrapAngle(std::atan2(pp.x - g->pos.x, pp.z - g->pos.z) - g->yaw));
            const float gain = atDoor && (off < 1.6f || d < 2.5f) ? 0.42f : sees && gun ? 0.55f : sees && masked ? 0.16f : -0.08f; P.wary = clampf(P.wary + gain * dt, 0.f, 1.f);
            if (P.wary > 0.5f && !P.warned) { P.warned = true; say("Guard", masked && !atDoor ? "Take that thing off your face in here." : gun ? "You can't bring that in here." : "That's staff only. Step away.", g->pos, 3.f); }
            if (P.wary < 0.2f) P.warned = false;
            if (P.confront <= 0 && P.wary >= 1.f && inside) { P.confront = 6.f; say("Guard", "Right. Out. Now.", g->pos, 2.5f); }
            if (P.confront > 0) { // squares up: talk him down, or not
                P.confront -= dt; if (d > 1.5f && !staffSide) to(*g, pp, 2); else { g->copMove = 0; g->goal = g->pos; } face(*g, pp, 7.f);
                if (d < 3.2f) { offer(P.calmed ? nullptr : "Defuse", "Provoke"); if (input->a.choiceA && !P.calmed) { P.calmed = true; P.confront = 0; P.wary = 0.25f; say("You", "Easy. Wrong door, that's all.", pp, 2.5f); } else if (input->a.choiceB) { say("You", "Make me.", pp, 2.f); fight(false); } }
                if (P.confront <= 0 && P.wary > 0.6f && !P.guardMad) { if (inside) fight(false); else P.wary = 0.4f; }
            } else if (!to(*g, S(LM::PGuard), 2)) {} else if (sees && d < 7.f) face(*g, pp, 3.f); else face(*g, g->pos + vec3(std::sin(gameTime * 0.23) * 0.9f, 0, 1), 2.f);
        }
    } else if (P.guardOut && g && g->alive() && g->state != Ped::Down && g->state != Ped::Cower && g->state != Ped::Dead) { g->staff = true; g->hostile = false; peds.cower(*g, pp, 20.f); }

    // ---- behind the glass. Whoever has the gun on them does as they are told; whoever has not finds the button
    for (int i = 0; i < 2; i++) {
        Ped* t = peds.find(P.teller[i]); if (!t || !t->alive()) { if (!P.loud) P.loud = true; continue; } if (!fit(t)) continue; auto& m = P.mood[i]; hold_(*t); const bool aimed = pointed(*t, !staffSide); const float d = glm::length(t->pos - pp);
        if (m == 0) { // an ordinary day
            up(*t, 0); if (inside && !staffSide && flat(pp, S(LM::PWindow0 + i)) < 2.2f) face(*t, pp, 3.f); else { face(*t, t->pos + vec3(0.6f, 0, 1.f), 2.f); reach(*t, vec3(t->pos.x + 0.15f, l.floorY + 1.08f, S(LM::PStaffDoor).z - 0.28f), std::fmod(gameTime + i * 3.7, 9.0) < 5.0 ? 0.8f : 0.f); }
            P.fear[i] = aimed ? P.fear[i] + dt : std::max(0.f, P.fear[i] - dt); if (P.fear[i] > 0.3f || shot || (P.loud && (staffSide || P.guardMad)) || (staffSide && d < 4.f)) { m = 1; P.t[i] = 0; P.loud = true; for (float& k : t->pose.reachK) k = 0; payRecord(); if (P.booked && armed) traffic.security.shop.threaten(d);
                if (!P.told) { P.told = true; say("You", staffSide ? "Hands where I can see them." : "Cash in the tray. Slowly.", pp, 2.5f); } P.button = aiRng.chance(0.35f) ? aiRng.range(5.f, 9.f) : -1; }
        } else if (m == 1) { // hands up, and thinking
            up(*t, 1.f); face(*t, pp, 6.f); P.t[i] += dt; P.idle[i] = aimed ? 0.f : P.idle[i] + dt;
            if (i == 0 && P.tray > 0 && P.t[0] > 1.8f && (aimed || P.guardHeld > 0)) { m = 2; P.t[0] = 0; say("Teller", "Okay! I'm doing it!", t->pos, 2.5f); }
            if (!P.reported && P.idle[i] > 5.f && !staffSide && P.t[i] > 6.f) { payReport("Silent alarm", 14.f); m = 3; }
            if (staffSide && d < 2.5f && P.t[i] > 1.f) m = 3;
        } else if (m == 2) { // bills into the tray under the glass
            up(*t, 0); face(*t, S(LM::PWindow0), 7.f); reach(*t, vec3(S(LM::PWindow0).x, l.floorY + 1.06f, S(LM::PStaffDoor).z - 0.10f), 1.f); P.t[0] += dt * (aimed ? 1.f : 0.4f);
            if (P.button > 0 && !aimed && (P.button -= dt) <= 0 && !P.reported) payReport("Silent alarm", 14.f);
            if (P.t[0] > 4.f) { P.onTray = P.tray; P.tray = 0; m = 1; P.t[0] = -99.f; for (float& k : t->pose.reachK) k = 0; say("Teller", "That's what's out here. The rest is in the back!", t->pos, 3.f); }
        } else { for (float& k : t->pose.reachK) k = 0; if (t->state != Ped::Cower) peds.cower(*t, pp, 5.f); t->threat = pp; t->panic = 5.f; }
    }
    if (P.answer > 0 && (P.answer -= dt) <= 0) { Ped* t = peds.find(P.teller[1]); if (!fit(t)) t = peds.find(P.teller[0]); if (fit(t)) say("Teller", P.open[1] ? "The safe! It's all in the safe!" : "It's behind the steel door! I don't have the key, I swear!", t->pos, 3.5f); }
    if (P.onTray > 0 && inside && !staffSide && flat(pp, S(LM::PWindow0)) < 1.15f) { payEarn(P.onTray, 0); P.onTray = 0; P.scoop = 0.5f; } P.scoop = std::max(0.f, P.scoop - dt);

    // ---- in the stockroom: down for a moment after the bang, then on the phone, unless somebody has something to say about it
    if (Ped* k = peds.find(P.keeper); fit(k)) {
        hold_(*k); const bool aimed = pointed(*k, false); P.shaken = std::max(0.f, P.shaken - dt);
        if (k->health < 99.f) P.keeperDone = true;
        if (P.keeperDone) { for (float& q : k->pose.reachK) q = 0; k->pose.trait = 0; if (k->state != Ped::Cower) peds.cower(*k, pp, 5.f); k->threat = pp; k->panic = 5.f; }
        else if (!P.open[1]) { up(*k, 0); face(*k, vec3(S(LM::PKeeper).x + 1.5f, 0, S(LM::PLoot0).z), 2.f); reach(*k, k->pos + vec3(0.55f, 1.0f, 0.3f), std::fmod(gameTime, 7.0) < 4.0 ? 0.7f : 0.f); }
        else if (P.shaken > 0) { for (float& q : k->pose.reachK) q = 0; k->crouch = 0.9f; up(*k, 0.8f); }
        else { k->crouch = 0; face(*k, pp, 6.f);
            if (aimed) { up(*k, 1.f); k->pose.trait = 0; if ((P.keeperHeld += dt) > 2.5f) { P.keeperDone = true; say("Clerk", "I didn't call anyone! I didn't!", k->pos, 2.5f); } }
            else { up(*k, 0); k->pose.trait = 1; if (P.call <= 0) say("Clerk", "Security? We're being robbed!", k->pos, 3.f); P.call += dt; if (P.call > R.call) { P.keeperDone = P.calledIn = true; payReport("They got through to security", 9.f); } } }
    }

    // ---- out: from here on it is the street's business
    if (P.booked && !inside && !P.gone && flat(pp, l.clerk) > 16.f) { P.gone = true; auto& job = traffic.security.shop; if (job.store == P.lm) { if (!P.loud && !P.reported && P.panelOff) { job = {}; if (P.robbed) showToast("Clean job: nothing to report", 3.f); } else if (!P.reported) payReport("They are calling it in", 10.f); else job.exit(); } if (trace()) LOGI("pay %.1f: left with %d + %d marked", gameTime, take, marked); }
}

void Game::paydayPose(HumanPose& p, const mat4& root) const {
    const auto& P = payday; if (P.lm < 0 || current) return; const LM& l = world.data.landmarks[P.lm]; vec3 at; float k = 1;
    if (P.act.what != None) at = P.act.at; else if (P.scoop > 0) { at = vec3(l.pay[LM::PWindow0].x, l.floorY + 1.08f, l.pay[LM::PStaffDoor].z + 0.2f); k = std::sin(PI * P.scoop * 2.f); } else return;
    const vec3 t = vec3(glm::inverse(root) * vec4(at, 1)); const float time = p.time, low = saturate((1.05f - t.y) / 0.6f), beat = std::sin(time * 6.f), f = P.act.need > 0 ? P.act.t / P.act.need : 0; 
    if (P.act.what == KnockOut) { // the butt of the gun, or a fist, down on the back of the neck
        const float s = f < 0.55f ? smoothstepf(0.f, 0.55f, f) : 1.f - smoothstepf(0.55f, 0.75f, f); p.reach[1] = glm::mix(t + vec3(0, 0.05f, -0.04f), vec3(-0.34f, 1.78f, -0.02f), s); p.reachK[1] = 1; p.reach[0] = t + vec3(0.10f, -0.05f, -0.02f); p.reachK[0] = smoothstepf(0.1f, 0.3f, f); p.lead = -0.35f * s; p.aim = 0; return; }
    p.weapon = 0; p.aim = 0; p.lookYaw = clampf(std::atan2(t.x, std::max(t.z, 0.15f)), -0.9f, 0.9f); p.lookPitch = clampf(std::atan2(t.y - 1.60f, std::max(0.3f, glm::length(vec2(t.x, t.z)))), -0.95f, 0.2f) * k;
    p.crouch = std::max(p.crouch, 0.62f * low * k); p.stoop = std::max(p.stoop, (0.10f + 0.30f * low) * k); vec3 a = t + vec3(0.08f, 0.012f * beat, 0), b = t + vec3(-0.08f, -0.012f * beat, 0); float ka = k, kb = k;
    switch (P.act.what) {
    case Alarm: ka = 0; b = t + vec3(0.03f * std::sin(time * 5.f), 0.03f * std::cos(time * 3.7f), beat > 0.3f ? 0.f : -0.05f); break;
    case Crack: a = t + vec3(0.20f, 0.10f, 0.f); b = t + vec3(-0.02f, 0.015f * std::sin(time * 2.2f), 0.02f); p.lookYaw = 0.55f; p.lookPitch = -0.25f; break; // one ear to it: the stethoscope is in the other hand
    case Drawer0: case Drawer1: case SafeCash: case Loot0: case Loot1: { const float s = std::sin(PI * f); b = glm::mix(vec3(-0.16f, 0.95f, 0.16f), t, s); a = t + vec3(0.12f, 0, 0); break; }
    case PushBar: a = t + vec3(0.18f, 0, 0); b = t + vec3(-0.18f, 0, 0); p.lead = 0.2f * f; break;
    default: break; }
    p.reach[0] = a; p.reach[1] = b; p.reachK[0] = std::max(p.reachK[0], ka); p.reachK[1] = std::max(p.reachK[1], kb);
}

void Game::renderPayday() {
    const auto& P = payday; if (P.lm < 0) return; const LM& l = world.data.landmarks[P.lm]; if (glm::length(l.clerk - vec3(cam.pos)) > 90.f) return; auto S = [&](int k) { return l.pay[k]; };
    auto box = [&](const mat4& at, vec3 c, vec3 size, vec3 col, int mat = 0, float glow = 0) { InstanceData i = makeInstance(at * glm::translate(mat4(1.f), c) * glm::scale(mat4(1.f), size), cam.pos); i.color = vec4(col, 1); if (mat) i.params.y = (float)(mat + 1); i.params.x = glow; renderer->draw(cube, i, false); };
    auto T = [](vec3 p) { return glm::translate(mat4(1.f), p); }; const vec3 brass = rgb(0xb8bcc0), wood = rgb(0x7a5636), steel = rgb(0x59626a);
    { const mat4 m = glm::rotate(T(S(LM::PStaffDoor) + vec3(-0.49f, 0, 0)), P.swing[0] * 1.6f, vec3(0, 1, 0)); box(m, vec3(0.49f, 1.05f, 0), vec3(0.98f, 2.10f, 0.05f), wood); for (float s : {-1.f, 1.f}) box(m, vec3(0.88f, 1.0f, s * 0.05f), vec3(0.12f, 0.03f, 0.04f), brass, MAT_PAINT); }
    if (!P.open[1]) { const mat4 m = T(S(LM::PSteel)); box(m, vec3(0, 1.05f, 0), vec3(0.98f, 2.10f, 0.09f), steel, MAT_PAINT); for (float y : {0.35f, 1.05f, 1.75f}) box(m, vec3(0, y, 0.05f), vec3(0.90f, 0.05f, 0.02f), steel * 0.7f, MAT_PAINT); box(m, vec3(0.36f, 1.05f, 0.08f), vec3(0.05f, 0.22f, 0.05f), brass, MAT_PAINT);
        if (P.fuse > 0) { box(m, vec3(0.20f, 1.12f, 0.09f), vec3(0.20f, 0.13f, 0.06f), rgb(0xb9a06a)); box(m, vec3(0.20f, 1.12f, 0.125f), vec3(0.08f, 0.05f, 0.012f), std::fmod(P.fuse, P.fuse < 1.6f ? 0.14f : 0.4f) < (P.fuse < 1.6f ? 0.07f : 0.2f) ? vec3(1, 0.1f, 0.05f) : vec3(0.1f, 0, 0), 0, 1.5f); } }
    else { mat4 m = T(S(LM::PSteel) + vec3(-0.2f, 0.06f, -1.35f)); m = glm::rotate(m, 0.35f, vec3(0, 1, 0)); box(m, vec3(0), vec3(0.98f, 0.09f, 2.0f), steel * 0.55f, MAT_PAINT); box(T(S(LM::PSteel) + vec3(-0.47f, 0, 0)), vec3(0, 1.05f, 0), vec3(0.04f, 0.5f, 0.16f), steel * 0.4f, MAT_PAINT); } // flat on the floor behind it
    { const mat4 m = glm::rotate(T(S(LM::PBackDoor) + vec3(0.49f, 0, 0)), P.swing[2] * 1.75f, vec3(0, 1, 0)); box(m, vec3(-0.49f, 1.06f, 0), vec3(0.98f, 2.12f, 0.06f), rgb(0x5a6a60), MAT_PAINT); box(m, vec3(-0.49f, 1.0f, 0.07f), vec3(0.80f, 0.06f, 0.05f), brass, MAT_PAINT); }
    { // the safe, waist high
        const mat4 m = T(S(LM::PSafe)); const vec3 c = rgb(0x2f3a40); box(m, vec3(0, 0.62f, -0.32f), vec3(0.88f, 1.20f, 0.06f), rgb(0x16191c)); for (float s : {-1.f, 1.f}) { box(m, vec3(s * 0.42f, 0.62f, 0), vec3(0.07f, 1.22f, 0.70f), c, MAT_PAINT); box(m, vec3(0, 0.62f + s * 0.585f, 0), vec3(0.90f, 0.06f, 0.70f), c, MAT_PAINT); } box(m, vec3(0, 0.62f, 0), vec3(0.78f, 0.02f, 0.62f), rgb(0x3a4248));
        const mat4 d = glm::rotate(m * T(vec3(-0.43f, 0.62f, 0.36f)), -P.lid * 1.9f, vec3(0, 1, 0)); box(d, vec3(0.43f, 0, 0), vec3(0.86f, 1.18f, 0.06f), c * 1.2f, MAT_PAINT); box(d, vec3(0.57f, 0.12f, 0.045f), vec3(0.15f, 0.15f, 0.04f), brass, MAT_PAINT); box(d, vec3(0.57f, -0.14f, 0.05f), vec3(0.24f, 0.035f, 0.04f), brass, MAT_PAINT); box(d, vec3(0.57f, -0.14f, 0.05f), vec3(0.035f, 0.24f, 0.04f), brass, MAT_PAINT);
        for (int i = 0; i * 420 < P.safe && i < 20; i++) { const vec3 at(-0.27f + (i % 4) * 0.18f, 0.655f + (i / 4) * 0.055f, 0.06f); box(m, at, vec3(0.155f, 0.05f, 0.08f), rgb(0x7d9a78)); box(m, at, vec3(0.03f, 0.053f, 0.083f), rgb(0xd07a4a)); } }
    for (int i = 0; i < 2; i++) { const mat4 m = T(S(LM::PDrawer0 + i)); const bool open = P.drawer[i] <= 0 || P.act.what == Drawer0 + i; const float pull = open ? -0.26f : 0.f; box(m, vec3(0, 0, -0.10f + pull), vec3(0.46f, 0.14f, 0.05f), rgb(0x5f676c), MAT_PAINT); box(m, vec3(0, 0, -0.135f + pull), vec3(0.14f, 0.03f, 0.02f), brass, MAT_PAINT); if (open) box(m, vec3(0, -0.05f, 0.02f), vec3(0.42f, 0.02f, 0.24f), rgb(0x24272b)); }
    for (int i = 0; i * 45 < P.onTray && i < 8; i++) box(T(vec3(S(LM::PWindow0).x, l.floorY + 1.05f + 0.012f * i, S(LM::PStaffDoor).z + 0.10f)) * glm::rotate(mat4(1.f), i * 0.7f, vec3(0, 1, 0)), vec3(0.02f, 0, 0), vec3(0.155f, 0.012f, 0.066f), rgb(i % 2 ? 0x7d9a78 : 0x8aa684));
    { const mat4 m = T(S(LM::PPanel)); box(m, vec3(-0.015f, 0, 0), vec3(0.03f, 0.30f, 0.24f), rgb(0xd8d6cc)); box(m, vec3(-0.032f, 0.08f, 0), vec3(0.004f, 0.06f, 0.16f), P.panelOff ? vec3(0.3f, 0.02f, 0.02f) : vec3(0.1f, 0.8f, 0.3f), 0, 1.2f); for (int i = 0; i < 12; i++) box(m, vec3(-0.032f, 0.02f - (i / 3) * 0.035f, -0.05f + (i % 3) * 0.05f), vec3(0.006f, 0.024f, 0.036f), rgb(0x3a3d42)); }
    for (int i = 0; i < 2; i++) if (P.goods[i] > 0) { const mat4 m = T(S(LM::PLoot0 + i)); if (i) { box(m, vec3(0, 0.07f, 0), vec3(0.46f, 0.12f, 0.30f), rgb(0x1c1e22), MAT_PAINT); box(m, vec3(-0.1f, 0.17f, 0.02f), vec3(0.20f, 0.09f, 0.14f), rgb(0x6a4a30)); } else { box(m, vec3(0, 0.05f, 0), vec3(0.34f, 0.08f, 0.24f), rgb(0x3a1e24)); for (int k = 0; k < 6; k++) box(m, vec3(-0.12f + (k % 3) * 0.12f, 0.10f, k / 3 ? 0.05f : -0.05f), vec3(0.06f, 0.02f, 0.06f), k % 2 ? rgb(0xd0a840) : rgb(0xd8dce0), MAT_PAINT); } }
    if (P.act.what == Crack) { const mat4 m = T(S(LM::PSafe) + vec3(0.16f, 0.76f, 0.42f)); box(m, vec3(0), vec3(0.05f, 0.05f, 0.02f), brass, MAT_PAINT); } // the cup of the stethoscope
    static GpuMesh* pane = nullptr; if (!pane) { MeshBuilder mb; mb.addBox(vec3(0), vec3(0.5f), vec3(1), MatParams(MAT_WINDOW), 0, false); pane = renderer->createMesh(mb); ownMeshes.push_back(pane); }
    for (int i = 0; i < 3; i++) { InstanceData w = makeInstance(T(S(LM::PGlass) + vec3((i - 1) * 2.72f, 0.02f, 0)) * glm::scale(mat4(1.f), vec3(2.64f, 1.14f, 0.03f)), cam.pos); w.color = vec4(0.08f, 0.12f, 0.11f, 0.20f); renderer->drawTrans(pane, w); }
}

void Game::drawPayday(float W, float H, float s) {
    const auto& P = payday; const bool touch = input->lastDevice == InputDevice::Touch; const vec4 green(0.36f, 1.f, 0.56f, 1.f), amber(1.f, 0.74f, 0.30f, 1.f), gold(1.f, 0.82f, 0.36f, 1.f), orange(1.f, 0.62f, 0.42f, 1.f), white(1, 1, 1, 0.95f), dark(0.02f, 0.03f, 0.06f, 0.66f); char buf[96];
    float tx = W - 40 * s, y0 = 128 * s; if (touch) { tx = W - 0.31f * H; y0 = 0.035f * H + 94 * s; }
    if (marked > 0) { snprintf(buf, sizeof buf, "MARKED BILLS  $%d", marked); ui::text(tx, y0 + ((take > 0) + (goodsHeld() > 0)) * 34 * s, buf, 24 * s, orange, 2); }
    if (P.lm < 0 && player.outfit.mask && !current && wantedStars == 0 && !showMap && !garage.open && shopOpen < 0 && !nearestEnterable(3.4f) && counterNear(player.position()) < 0) ui::text(tx, H - (touch ? 0.42f * H : 150 * s), ((touch ? "ENTER" : std::string(buttonName("enter"))) + ": bandana off").c_str(), 18 * s, vec4(1, 1, 1, 0.75f), 2);
    if (P.lm < 0 || showMap || garage.open || wastedTimer >= 0 || bustedTimer >= 0) return;
    for (size_t i = 0; i < P.gains.size(); i++) { snprintf(buf, sizeof buf, "+ $%d", P.gains[i].cash); vec4 c = P.gains[i].kind == 2 ? orange : P.gains[i].kind == 1 ? gold : green; c.a = saturate(P.gains[i].left); ui::text(tx - 460 * s, y0 + i * 28 * s, buf, 21 * s, c, 2); }
    auto line = [&](const std::string& t, float yy, vec4 c) { const float w = ui::textWidth(t.c_str(), 22 * s); ui::rect(W * 0.5f - w * 0.5f - 18 * s, yy - 12 * s, w + 36 * s, 46 * s, vec4(0, 0, 0, 0.5f)); ui::text(W * 0.5f, yy, t.c_str(), 22 * s, c, 1); };
    auto note = [&](const char* t, float yy, vec4 c, float px = 18.f) { const float w = ui::textWidth(t, px * s); ui::rect(W * 0.5f - w * 0.5f - 12 * s, yy - 5 * s, w + 24 * s, px * s + 12 * s, vec4(0, 0, 0, 0.5f)); ui::text(W * 0.5f, yy, t, px * s, c, 1); };
    auto bar_ = [&](float k, float yy, vec4 c) { const float bw = 210 * s; ui::rect(W * 0.5f - bw * 0.5f, yy, bw, 7 * s, dark); ui::rect(W * 0.5f - bw * 0.5f, yy, bw * saturate(k), 7 * s, c); };
    const auto& job = traffic.security.shop; if (P.reported && job.store == P.lm && job.active() && job.remaining > 0) { snprintf(buf, sizeof buf, "Police in %d s", (int)std::ceil(job.remaining)); note(buf, H * 0.045f, job.remaining < 8.f ? vec4(1, 0.35f, 0.25f, 1) : amber, 24.f); }
    const bool inside = interiorAt(player.position()) == P.lm;
    if (P.fuse > 0) note("Stand clear", H * 0.10f, amber, 22.f);
    else if (P.call > 0 && !P.keeperDone) { note("They are on the phone: aim at them or put them down", H * 0.10f, amber); bar_(P.call / rules().call, H * 0.10f + 30 * s, vec4(1, 0.4f, 0.3f, 1)); }
    else if (inside && !P.guardMad && !P.yield && !P.guardOut && P.wary > 0.1f) { note("The guard is watching", H * 0.10f, P.wary > 0.6f ? vec4(1, 0.5f, 0.35f, 1) : white); bar_(P.wary, H * 0.10f + 30 * s, P.wary > 0.6f ? vec4(1, 0.4f, 0.3f, 1) : amber); }
    if (P.act.what == StaffPick || P.act.what == Crack) { drawHands(W, H, s, P.act.what == StaffPick ? "Pick the lock" : "Listen to the dial", P.act.t / P.act.need, true); return; }
    if (P.act.what != None) { bar_(P.act.t / P.act.need, H * 0.70f, green); return; }
    vec3 at; const int c = paydayChoice(at); if (shopOpen >= 0 || c == None || (aimBlend > 0.4f && c != KnockOut)) return;
    static const char* NAMES[] = {"", "pick the lock", "switch off the security system", "empty the drawer", "empty the drawer", "plant the explosive", "crack the safe", "take the marked bills", "take the jewelry", "take the electronics", "open the back door", "knock him out", "put on a bandana", ""};
    line((touch ? "Tap ENTER to " : std::string("Press ") + buttonName("enter") + " to ") + NAMES[c], H * 0.7f, white);
}

// Debug: BK_PAY=job plays the whole of it, walking and pressing the way a player would. BK_PAY=quiet: knocks the guard out from behind first.
void Game::paydayBot(float dt) {
    static const char* how = getenv("BK_PAY"); if (!how || payday.lm < 0) return; auto& P = payday; Actions& a = input->a; const LM& l = world.data.landmarks[P.lm]; auto S = [&](int k) { return l.pay[k]; };
    static int step = 0, last = -1; static float t = 0; t += dt; if (step != last) { LOGI("paybot %.1f: step %d at %.1f %.1f, take %d marked %d goods %d stars %d", gameTime, step, player.position().x, player.position().z, take, marked, goodsHeld(), wantedStars); last = step; t = 0; }
    a.enterExitPressed = false; if (gameTime < 5) return; { static bool placed = false; if (!placed) { placed = true; player.teleport(S(LM::PFrontOut) + vec3(0, 0.1f, 0), PI); camYaw = PI; } } playerHealth = 100;
    if (t > 40.f) { LOGI("paybot: stuck at step %d", step); t = -1e9f; }
    auto to = [&](vec3 at, float close) { vec3 d = at - player.position(); d.y = 0; const float n = glm::length(d); if (n < close) return true; d /= n; const float s = std::sin(camYaw), c = std::cos(camYaw); a.move = vec2(s * d.z - c * d.x, s * d.x + c * d.z) * 0.5f; return false; };
    auto aimAt = [&](vec3 at) { const vec3 d = at + vec3(0, 1.25f, 0) - vec3(cam.pos); camYaw = std::atan2(d.x, d.z); camPitch = std::atan2(d.y, glm::length(vec2(d.x, d.z))); a.aim = true; }; auto press = [&] { if (P.act.what == None && t > 0.3f) a.enterExitPressed = true; };
    Ped* g = peds.find(P.guard); Ped* k = peds.find(P.keeper); arsenal.current = step < 2 ? W_FIST : W_PISTOL; if (arsenal.clip[W_PISTOL] < 5) arsenal.clip[W_PISTOL] = 12;
    switch (step) {
    case 0: if (!player.outfit.mask) press(); else step++; break;
    case 1: if (to(S(LM::PFrontIn), 0.4f)) step++; break;
    case 2: if (std::string(how) == "grab") P.nerve = 0.1f; if (g) aimAt(g->pos); if (P.yield) step++; else if (P.guardMad) { static float b = 0; b += dt; a.fire = a.firePressed = std::fmod(b, 0.6f) < dt; if (!g || !g->alive() || g->state == Ped::Down) step = 4; } break;
    case 3: if (!g || P.guardOut) { step++; break; } if (to(g->pos, 1.0f) || P.act.what) press(); else { const vec3 d = g->pos - player.position(); camYaw = std::atan2(d.x, d.z); } break;
    case 4: if (to(S(LM::PWindow0) + vec3(0, 0, 0.5f), 0.4f)) { if (Ped* q = peds.find(P.teller[0])) aimAt(q->pos); if (P.tray <= 0) step++; } break;
    case 5: if (to(S(LM::PWindow0), 0.4f) && P.onTray <= 0) step++; break;
    case 6: if (to(S(LM::PStaffOut), 0.4f)) { press(); if (P.open[0] && P.swing[0] > 0.8f) step++; } break;
    case 7: if (to(S(LM::PStaffIn), 0.35f)) step++; break;
    case 8: if (to(S(LM::PPanel) - vec3(0.8f, 0, 0), 0.35f)) { press(); if (P.panelOff) step++; } break;
    case 9: if (to(S(LM::POffice), 0.4f)) step++; break; case 10: if (to(S(LM::PBay), 0.4f)) step++; break;
    case 11: if (to(S(LM::PDrawer1) - vec3(0, 0, 0.8f), 0.35f)) { press(); if (P.drawer[1] <= 0) step++; } break;
    case 12: if (to(S(LM::PDrawer0) - vec3(0, 0, 0.8f), 0.35f)) { press(); if (P.drawer[0] <= 0) step++; } break;
    case 13: if (to(S(LM::PBay), 0.4f)) step++; break; case 14: if (to(S(LM::POffice), 0.4f)) step++; break;
    case 15: if (to(S(LM::PSteelOut), 0.35f)) { press(); if (P.fuse > 0) step++; } break;
    case 16: if (to(S(LM::PStaffOut), 0.5f)) step++; break; case 17: if (P.open[1]) step++; break;
    case 18: if (to(S(LM::PStaffIn), 0.4f)) step++; break; case 19: if (to(S(LM::PSteelOut), 0.4f)) step++; break; case 20: if (to(S(LM::PStockIn), 0.4f)) step++; break;
    case 21: if (k) aimAt(k->pos); if (P.keeperDone) step++; break;
    case 22: if (to(S(LM::PLoot0) + vec3(0.5f, 0, -1.0f), 0.4f)) step++; break;
    case 23: if (to(S(LM::PAtSafe), 0.35f)) { press(); if (P.safe <= 0) step++; } break;
    case 24: if (to(S(LM::PLoot0) + vec3(0, 0, -0.95f), 0.3f)) { press(); if (P.goods[0] <= 0) step++; } break; case 25: if (to(S(LM::PLoot1) + vec3(0, 0, -0.95f), 0.3f)) { press(); if (P.goods[1] <= 0) step++; } break;
    case 26: if (to(S(LM::PBackIn), 0.35f)) { press(); if (P.open[2] && P.swing[2] > 0.7f) step++; } break; case 27: if (to(S(LM::PAlley), 0.5f)) step++; break; case 28: if (to(S(LM::PAlley) + vec3(-4, 0, -14), 1.f)) step++; break;
    case 29: { static bool gone = false; if (!gone) { gone = true; player.teleport(l.clerk + vec3(80, 1, -80), 0); saveProgress(3); LOGI("paybot: done, take %d marked %d goods %d", take, marked, goodsHeld());
            for (size_t i = 0; i < world.data.landmarks.size(); i++) if (shop_loot::buyer(world.data.landmarks[i].name)!=shop_loot::Buyer::None) { shopOpen = (int)i; buildShopItems(); for (int k = 0; k < (int)shopItems.size(); k++) if (shopItems[k].label.rfind("Change $", 0) == 0) { const int had = money; LOGI("paybot: fence offers: %s", shopItems[k].label.c_str()); shopBuy(k); LOGI("paybot: money %d -> %d, marked %d", had, money, marked); break; } shopOpen = -1; break; } } break; }
    } if (P.act.what) a.move = vec2(0);
}
