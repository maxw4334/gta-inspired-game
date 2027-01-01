// Robbing a gas station, by the front or by the back. In front: a gun on whoever works there, and what they do about it. Behind:
// a lock to pick, an alarm panel, a cash box, a safe and the cameras' recorder, with the clerk a thin wall away. One shop, one state:
// a quiet job that is noticed turns into a loud one. What is taken is carried until the police have lost interest, and gone if they have not.
#include "game/game.h"
#include "render/ui.h"
#include <algorithm>
#include <nlohmann/json.hpp>

Outfit clerkOutfit(const Landmark& l);

namespace {
struct Range { int lo, hi; int roll(Rng& r) const { return r.irange(lo, hi); } };
struct Rules {
    Range till{700, 1800}, box{300, 700}, safe{400, 1000}, glass{100, 250};
    float restock = 720, emptyTill = 9, unwatched = 22, openSafe = 6, refuse = 5, grace = 5, panel = 22, silent = 0.4f;
};
const Rules& rules() {
    static const Rules R = [] {
        Rules r; std::string text; if (!loadGameFile("data/robbery.json", text)) { LOGE("Missing data/robbery.json, using defaults"); return r; }
        const auto j = nlohmann::json::parse(text, nullptr, false); if (!j.is_object()) { LOGE("Invalid robbery.json, using defaults"); return r; }
        auto range = [&](const char* k, Range& out) { if (j.contains(k) && j[k].is_array() && j[k].size() == 2 && j[k][0].is_number() && j[k][1].is_number()) { const int a = std::clamp(j[k][0].get<int>(), 0, 100000), b = std::clamp(j[k][1].get<int>(), 0, 100000); out = {std::min(a, b), std::max(a, b)}; } };
        auto num = [](const nlohmann::json& o, const char* k, float& out, float lo, float hi) { if (o.is_object() && o.contains(k) && o[k].is_number()) out = clampf(o[k].get<float>(), lo, hi); };
        range("till", r.till); range("cashBox", r.box); range("safe", r.safe); range("case", r.glass);
        float m = r.restock / 60.f; num(j, "restockMinutes", m, 0, 600); r.restock = m * 60.f; num(j, "silentAlarmChance", r.silent, 0, 1);
        if (j.contains("seconds")) { const auto& s = j["seconds"]; num(s, "emptyTill", r.emptyTill, 1, 120); num(s, "emptyTillUnwatched", r.unwatched, 1, 240); num(s, "openSafe", r.openSafe, 1, 120); num(s, "refuse", r.refuse, 0, 60); num(s, "grace", r.grace, 1, 30);
            num(s, "panel", r.panel, 3, 120); }
        return r;
    }();
    return R;
}
using shop_loot::Response;
float flat(vec3 a, vec3 b) { return glm::length(vec2(a.x - b.x, a.z - b.z)); }
bool trace() { static const bool t = getenv("BK_ROB") != nullptr || getenv("BK_STREET_TRACE") != nullptr; return t; }
enum Act { None, Pick, Break, Panel, Tape, Box, Crack, SafeCash, TillCash, Glass0, Glass1, Snack };
}

int Game::goodsHeld() const { return fenceBag.value(); }

// ---- people in the shop
void Game::openStation(int lm) {
    closeStation(); auto& h = heist; h = {}; h.lm = lm; const Landmark& l = world.data.landmarks[lm]; const Rules& R = rules();
    auto& left = shopRest[lm]; const bool bare = left > 0;
    if (!bare) { h.till = R.till.roll(aiRng); h.box = R.box.roll(aiRng); h.safe = R.safe.roll(aiRng); for (int& c : h.glass) c = R.glass.roll(aiRng); h.snack = true; }
    else { h.glass[0] = h.glass[1] = 0; h.smashed[0] = h.smashed[1] = true; }
    h.fresh = !bare;
    h.clerk = peds.spawnActor(l.clerk, 0.f);
    if (Ped* c = peds.find(h.clerk)) { c->outfit = clerkOutfit(l); c->staff = true; c->hasCash = false; c->temper = Ped::Timid; }
    const int n = aiRng.irange(0, 2);
    for (int i = 0; i < n; i++) { Heist::Guest g; const vec3 at = l.shop[Landmark::Browse1 + (i + lm) % 3]; g.id = peds.spawnActor(at, aiRng.range(-3.f, 3.f)); g.spot = (i + lm) % 3; g.wait = aiRng.range(4.f, 12.f); if (Ped* p = peds.find(g.id)) p->staff = true; h.guests.push_back(g); }
    h.rest = aiRng.range(22.f, 40.f);
    h.door = physics.addPost(l.shop[Landmark::BackDoor] + vec3(0, 1.06f, 0), vec3(0.5f, 1.06f, 0.06f));
    if (trace()) LOGI("rob %.1f: %s opens, %d customers, till %d box %d safe %d", gameTime, l.name.c_str(), n, h.till, h.box, h.safe);
}

void Game::closeStation() {
    auto& h = heist; if (h.lm < 0) return;
    if (h.touched) shopRest[h.lm] = rules().restock;
    for (auto& g : h.guests) if (Ped* p = peds.find(g.id); p && p->staff && p->alive()) peds.remove(g.id);
    if (Ped* c = peds.find(h.clerk); c && c->staff && c->alive()) peds.remove(h.clerk);
    if (!h.door.IsInvalid()) physics.removeBody(h.door);
    h = {};
}

// The shared record of the job (shop_incident.h): what was seen, and how long until the police hear of it. GPT's side sends them.
bool Game::onRecord() {
    auto& h = heist; auto& job = traffic.security.shop; if (h.lm < 0) return false;
    if (mission.active && mission.type == MissionType::Robbery && mission.place == h.lm) return false; // that job rings its own bells
    if (job.store == h.lm && h.booked) return true;
    if (h.booked) return false;
    static const char* fix = getenv("BK_ROBREACT"); auto c = shop_loot::defaults(shop_loot::Tier::Medium); c.takeRange = {rules().till.lo, rules().till.hi};
    if (!job.begin(h.lm, c, fix ? atoi(fix) : aiRng.irange(0, 99), aiRng.irange(0, 99))) return false; // still busy with the last one
    h.booked = true; job.securityDisarmed = h.disarmed; job.footageDestroyed = !h.tapeRuns;
    job.identify(player.outfit.shades ? "Suspect wearing shades" : player.outfit.hat != HAT_NONE ? "Suspect wearing a hat" : "Suspect on foot", false);
    return true;
}
// Somebody or something calls. within: seconds, if it is quicker than usual.
void Game::tipOff(const char* how, float within) {
    if (heist.reported && within <= 0) return;
    if (onRecord()) { auto& job = traffic.security.shop; job.escalate(); if (within > 0 && job.remaining > within) job.remaining = within; }
    else return;
    heist.reported = true; if (how) showToast(how, 3.f);
    jamAlarm();
    if (trace()) LOGI("rob %.1f: %s, police in %.1f s", gameTime, how ? how : "threat", traffic.security.shop.remaining);
}

void Game::earn(int cash, bool goods) {
    if (cash <= 0) return;
    if (goods) { if (!fenceBag.take(cash)) return; } else take += cash;
    if (onRecord()) { auto& job = traffic.security.shop; (goods ? job.baggedValuables : job.cashTake) += cash; }
    heist.robbed = heist.touched = true; heist.gains.insert(heist.gains.begin(), {cash, goods, 3.f}); if (heist.gains.size() > 5) heist.gains.pop_back();
    if (audioOk) audio.playUI(Sfx::Cash); input->rumble(0.1f, 0.25f, 70);
}

// ---- what can be done from here
int Game::heistChoice(vec3& at) const {
    const auto& h = heist; if (h.lm < 0 || current || wastedTimer >= 0 || bustedTimer >= 0 || grapple.on || tumble.down || h.vault >= 0) return None;
    const Landmark& l = world.data.landmarks[h.lm]; const vec3 p = player.position(); auto s = [&](int k) { return l.shop[k]; };
    if (std::fabs(p.y - l.floorY) > 1.2f) return None;
    const Ped* c = nullptr; for (auto& q : peds.peds) if (q.id == h.clerk) c = &q;
    const bool clerkAtTill = c && c->alive() && c->state != Ped::Down && (h.mode == Heist::Calm || h.mode == Heist::Till || h.mode == Heist::Refuse || h.mode == Heist::Stall) && flat(c->pos, l.clerk) < 1.4f;
    int best = None; float bd = 1e9f; auto offer = [&](int what, vec3 stand, vec3 thing, float reach) { const float d = flat(p, stand); if (d < reach && d < bd) { bd = d; best = what; at = thing; } };
    if (!h.open && p.z < s(Landmark::BackDoor).z) offer(Pick, s(Landmark::Alley), s(Landmark::BackDoor) + vec3(0.36f, 1.0f, -0.12f), 1.3f);
    if (interiorAt(p) != h.lm) return best;
    if (h.panel > 0) offer(Panel, s(Landmark::Keypad) + vec3(0, 0, 0.7f), s(Landmark::Keypad), 1.1f);
    if (h.tapeRuns) offer(Tape, s(Landmark::Recorder) - vec3(0, 0, 0.7f), s(Landmark::Recorder), 0.85f);
    if (h.box > 0) offer(Box, s(Landmark::CashBox) - vec3(0.75f, 0, 0), s(Landmark::CashBox) + vec3(0, 0.80f, 0), 0.8f);
    if (h.safe > 0) { if (h.unlocked) offer(SafeCash, s(Landmark::AtSafe), s(Landmark::Safe) + vec3(0, 0.45f, 0.1f), 1.0f); else if (h.mode != Heist::Safe && h.mode != Heist::ToSafe) offer(Crack, s(Landmark::AtSafe), s(Landmark::Safe) + vec3(0.12f, 0.55f, 0.36f), 1.0f); }
    if (h.till > 0 && !clerkAtTill) offer(TillCash, l.clerk, s(Landmark::Till) + vec3(0, 1.12f, 0), 1.15f);
    if (h.mode != Heist::Calm && h.mode != Heist::Caught) for (int i = 0; i < 2; i++) if (h.glass[i] > 0) { const vec3 g = s(Landmark::Case0 + i); offer(Glass0 + i, g + vec3(0, 0, p.z > g.z ? 0.75f : -0.75f), g + vec3(0, 1.15f, 0), 0.75f); }
    if (h.snack) offer(Snack, s(Landmark::Snacks) + vec3(0, 0, 0.75f), s(Landmark::Snacks) + vec3(0, 1.0f, 0), 0.7f);
    return best;
}

// Before anything else gets to see the buttons.
void Game::heistInput(float dt) {
    arrestTest();
    if (static const char* store = getenv("BK_STORE"); store && gameTime > 5) { // debug: BK_STORE=landmark's name: at its counter, gun on the clerk
        static bool there = false; for (auto& l : world.data.landmarks) if (l.enterable && l.shop.empty() && l.name == store) { if (!there) { there = true; LOGI("store: counter %.1f %.1f %.1f, inside %.1f %.1f to %.1f %.1f", l.counter.x, l.counter.y, l.counter.z, l.inMn.x, l.inMn.y, l.inMx.x, l.inMx.y); player.teleport(l.counter + vec3(0, 0.1f, 0.3f), PI); arsenal.current = W_PISTOL; } const vec3 d = l.clerk + vec3(0, 1.3f, 0) - vec3(cam.pos); camYaw = std::atan2(d.x, d.z); camPitch = std::atan2(d.y, glm::length(vec2(d.x, d.z))); static const bool look = getenv("BK_STORELOOK") != nullptr; if (!look) input->a.aim = true; if (look && getenv("BK_STOREHIT") && counter.mode == 0) { static bool by = false; if (!by) { by = true; player.teleport(l.clerk + vec3(1.0f, 0.1f, 0), -PI * 0.5f); } arsenal.current = W_FIST; if (gameTime > 6) input->a.firePressed = std::fmod(gameTime, 0.5) < dt; } break; }
    }
    auto& h = heist; if (h.lm < 0) return; Actions& a = input->a; const Rules& R = rules(); const Landmark& l = world.data.landmarks[h.lm];
    robberyBot(dt);
    if (paused || showMap || shopOpen >= 0) return;
    // ---- over the counter: a hand on it, one leg after the other
    if (h.vault >= 0) {
        h.vault += dt / 1.05f; const float k = smoothstepf(0.f, 1.f, h.vault); vec3 p = glm::mix(h.from, h.to, k); p.y += 0.98f * std::pow(std::max(0.f, std::sin(PI * saturate(h.vault))), 0.8f);
        player.teleport(p, h.to.z > h.from.z ? 0.f : PI); a.move = vec2(0); a.jumpPressed = a.enterExitPressed = a.coverPressed = false; a.aim = a.fire = a.firePressed = false;
        if (h.vault >= 1.f) { h.vault = -1; player.pose.land = 0.5f; if (audioOk) audio.play(Sfx::Step, p, 0.8f); }
        return;
    }
    const vec3 p = player.position(); const vec3 till = l.shop[Landmark::Till];
    if (a.jumpPressed && !current && h.act.what == None && p.x > till.x - 2.1f && p.x < l.inMx.x - 0.4f && std::fabs(p.z - till.z) < 1.35f && std::fabs(p.y - l.floorY) < 0.5f) {
        h.from = p; h.to = vec3(p.x, l.floorY + 0.03f, till.z + (p.z > till.z ? -0.72f : 0.95f)); h.vault = 0; a.jumpPressed = false; if (audioOk) audio.play(Sfx::Bump, p, 0.4f); return;
    }
    vec3 at; auto& act = h.act;
    if (act.what == None) {
        const int c = heistChoice(at); if (c == None) return;
        const bool two = c == Pick; if (two && a.firePressed && arsenal.current == W_FIST) { act = {Break, 0, 1.1f, at}; a.firePressed = a.fire = false; }
        else if (two && a.reloadPressed) { act = {Break, 0, 1.1f, at}; a.reloadPressed = false; }
        else if (a.enterExitPressed) {
            a.enterExitPressed = false; hands = {}; float need = 1.f;
            switch (c) { case Pick: need = 4.6f; break; case Panel: need = 3.0f; break; case Tape: need = 2.6f; break; case Box: need = 2.4f; break; case Crack: need = 7.5f; break; case SafeCash: need = 1.3f; break; case TillCash: need = 1.15f; break; case Snack: need = 1.2f; break; default: need = 0.75f; }
            act = {c, 0, need, at};
        }
        if (act.what != None && trace()) LOGI("rob %.1f: starts %d", gameTime, act.what);
        return;
    }
    // ---- at it: rooted, both hands busy, until it is done or he lets go
    const bool dials = act.what == Pick || act.what == Crack, keys = input->lastDevice == InputDevice::KeyboardMouse;
    if ((dials && LOCK_GAME ? keys && std::fabs(a.move.y) > 0.5f : glm::length(a.move) > 0.5f) || a.enterExitPressed || a.jumpPressed || a.aim || grapple.on || tumble.down || current || flat(act.at, p) > 2.2f) { act = {}; hands = {}; a.enterExitPressed = false; return; }
    float share = 1.f; if (dials) { a.steer = a.move.x; share = workHands(dt, true, act.what == Crack); if (!LOCK_GAME) share = 1.f; }
    act.t += dt * share; a.move = vec2(0); a.fire = a.firePressed = a.sprint = a.coverPressed = false; a.weaponNext = a.weaponPrev = false;
    vec3 to = act.at - p; player.yaw += wrapAngle(std::atan2(to.x, to.z) - player.yaw) * expDecay(7.f, dt);
    h.touched = true;
    if (act.t < act.need) return;
    const int done = act.what; act = {}; hands = {};
    auto openDoor = [&](bool loud) { h.open = true; if (!h.door.IsInvalid()) physics.removeBody(h.door); h.door = JPH::BodyID(); if (audioOk) audio.play(loud ? Sfx::Crash : Sfx::DoorOpen, act.at, loud ? 0.7f : 0.5f); };
    auto handful = [&](int& pot, int size, bool goods) { const int n = std::min(pot, std::max(5, size + aiRng.irange(-size / 4, size / 4))); pot -= n; earn(pot < 12 ? n + pot : n, goods); if (pot < 12) pot = 0; };
    switch (done) {
    case Pick: openDoor(false); if (h.trip == 0) h.rest = std::max(h.rest, 38.f); h.panel = R.panel; showToast("Alarm panel armed: find the keypad", 3.f); break;
    case Break: openDoor(true); input->rumble(0.8f, 0.5f, 180); peds.alarm(p, 10.f); h.loud = true; h.heard = 1.f; if (onRecord()) traffic.security.shop.alarm(); h.reported = true; showToast("Break-in alarm", 3.f); break;
    case Panel: h.panel = -1; h.disarmed = true; if (h.booked) traffic.security.shop.securityDisarmed = true; if (audioOk) audio.playUI(Sfx::Chime); showToast("Alarm off", 2.f); break;
    case Tape: h.tapeRuns = false; if (onRecord()) traffic.security.shop.footageDestroyed = true; if (audioOk) audio.play(Sfx::HitMetal, act.at, 0.6f); effects.impact(l.shop[Landmark::Recorder], vec3(0, 1, -0.4f), true); showToast("Footage destroyed", 2.f); break;
    case Box: earn(h.box, false); h.box = 0; break;
    case Crack: h.unlocked = true; if (audioOk) audio.play(Sfx::Rack, l.shop[Landmark::Safe], 0.8f); break;
    case SafeCash: handful(h.safe, 420, false); if (h.safe > 0) act = {done, 0, 1.3f, l.shop[Landmark::Safe] + vec3(0, 0.45f, 0.1f)}; break;
    case TillCash: handful(h.till, 450, false); h.loud |= h.mode != Heist::Calm; if (h.till > 0) act = {done, 0, 1.15f, l.shop[Landmark::Till] + vec3(0, 1.12f, 0)}; break;
    case Snack: h.snack = false; playerHealth = std::min(100.f, playerHealth + 25.f); showToast("Snack: +25 health", 1.5f); break;
    case Glass0: case Glass1: { const int i = done - Glass0; const vec3 g = l.shop[Landmark::Case0 + i] + vec3(0, 1.25f, 0);
        if (!h.smashed[i]) { h.smashed[i] = true; if (audioOk) audio.play(Sfx::Glass, g, 1.f); effects.shards(g, vec3(0), vec3(0, 1.2f, p.z > g.z ? 0.9f : -0.9f), 26, vec3(0.75f, 0.88f, 0.90f), 0.022f); input->rumble(0.6f, 0.6f, 120); h.shots++; act = {done, 0, 1.6f, g - vec3(0, 0.1f, 0)}; } // then into the bag
        else handful(h.glass[i], h.glass[i], true);
        break; }
    }
    if (trace()) LOGI("rob %.1f: did %d, take %d goods %d", gameTime, done, take, goodsHeld());
}

// ---- once a frame, after the street has had its say
void Game::updateHeist(float dt) {
    if(wastedTimer>=0 || bustedTimer>=0) fenceBag={};
    auto& h = heist; const Rules& R = rules(); const vec3 pp = playerTargetPos();
    for (auto& [i, left] : shopRest) if (i != h.lm && i != payday.lm) left = std::max(0.f, left - dt);
    // what is carried becomes his once nobody is looking for him; caught or dead, it is gone
    if (take > 0) {
        if (wastedTimer >= 0 || bustedTimer >= 0) { showToast("Lost the take: $" + std::to_string(take), 3.f); take = 0; }
        const bool safeNow = wantedStars == 0 && starsDue == 0 && !traffic.reports.pending.stars && !traffic.reports.caller && !(traffic.security.shop.active() && traffic.security.shop.loud) && (h.lm < 0 || flat(pp, world.data.landmarks[h.lm].clerk) > 45.f) && (payday.lm < 0 || flat(pp, world.data.landmarks[payday.lm].clerk) > 45.f);
        away = safeNow ? away + dt : 0.f;
        if (take > 0 && away > 8.f) { money += take; showToast("Got away with $" + std::to_string(take), 3.5f); take = 0; if (audioOk) audio.playUI(Sfx::Cash); saveProgress(); }
    } else away = 0;

    int near_ = -1; float nd = h.lm >= 0 ? 75.f : 52.f;
    for (size_t i = 0; i < world.data.landmarks.size(); i++) { const Landmark& l = world.data.landmarks[i]; if (l.shop.empty()) continue; if (const float d = flat(pp, l.clerk) - ((int)i == h.lm ? 20.f : 0.f); d < nd) { nd = d; near_ = (int)i; } }
    if (near_ != h.lm) { if (near_ >= 0) openStation(near_); else closeStation(); }
    if (h.lm < 0) return;
    const Landmark& l = world.data.landmarks[h.lm]; Ped* c = peds.find(h.clerk); auto S = [&](int k) { return l.shop[k]; };
    for (auto& g : h.gains) g.left -= dt; while (!h.gains.empty() && h.gains.back().left <= 0) h.gains.pop_back();
    h.swing += ((h.open ? 1.f : 0.f) - h.swing) * expDecay(4.f, dt); h.lid += ((h.unlocked ? 1.f : 0.f) - h.lid) * expDecay(2.5f, dt);
    const bool out = wastedTimer < 0 && bustedTimer < 0, inside = !current && interiorAt(pp) == h.lm, back_ = inside && (pp.z < S(Landmark::StaffIn).z + 0.75f || (pp.z < S(Landmark::Till).z && pp.x > S(Landmark::StaffOut).x + 0.6f));
    const bool armed = !current && out && arsenal.current != W_FIST && arsenal.current != W_GRENADE, raised = armed && aimingNow() && aimBlend > 0.35f;
    if (h.panel > 0 && h.mode != Heist::Gone) { const int was = (int)(h.panel * (h.panel < 7.f ? 3.f : 1.f)); h.panel -= dt; if (h.panel > 0 && (int)(h.panel * (h.panel < 7.f ? 3.f : 1.f)) != was && audioOk) audio.play(Sfx::Click, S(Landmark::Keypad), 0.5f, 2.2f); if (h.panel <= 0) { h.panel = -1; h.loud = true; h.heard = 1.f; if (onRecord()) traffic.security.shop.alarm(); h.reported = true; showToast("Store alarm triggered", 3.f); } }

    auto walk = [&](Ped& p, std::vector<vec3>& way, size_t& at, int pace) { // along these points; true once there
        while (at < way.size() && flat(way[at], p.pos) < (at + 1 < way.size() ? 0.7f : 0.66f)) { at++; p.path.clear(); p.repath = 0; }
        if (at < way.size()) { p.goal = way[at]; p.copMove = (uint8_t)pace; return false; }
        p.copMove = 0; p.goal = p.pos; if (!way.empty() && p.going < 0.3f) { vec3 d = way.back() - p.pos; d.y = 0; if (glm::length(d) > 0.05f) p.pos += d * std::min(1.f, dt * 1.6f); }
        return true;
    };
    auto face = [&](Ped& p, vec3 at, float rate = 4.f) { if (p.going < 0.25f) { const vec3 d = at - p.pos; p.yaw += clampf(wrapAngle(std::atan2(d.x, d.z) - p.yaw) * expDecay(rate, dt), -3.f * dt, 3.f * dt); } };
    auto reach = [&](Ped& p, vec3 at, float k) { // both hands to a thing
        const quat inv = glm::angleAxis(-p.yaw, vec3(0, 1, 0)); const vec3 w = inv * (at - p.pos) / p.scale; const float b = std::sin(p.pose.time * 6.f) * 0.03f;
        for (int i = 0; i < 2; i++) { p.pose.reach[i] = w + vec3(i ? -0.09f : 0.09f, i ? b : -b, 0); p.pose.reachK[i] += (k - p.pose.reachK[i]) * expDecay(6.f, dt); } };
    auto up = [&](Ped& p, float k) { p.pose.handsUp += (k - p.pose.handsUp) * expDecay(4.f, dt); };
    auto go = [&](std::vector<vec3> w) { h.way = std::move(w); h.at = 0; };
    auto route = [&](vec3 from, bool office) { // from wherever in the shop to the till, or to the safe
        std::vector<vec3> w; const bool behind = from.z < S(Landmark::StaffIn).z + 0.7f, inOffice = behind && from.x > S(Landmark::OfficeOut).x + 0.6f;
        if (office) { if (inOffice) return std::vector<vec3>{S(Landmark::AtSafe)}; if (!behind) w = {S(Landmark::StaffOut), S(Landmark::StaffIn)}; w.push_back(S(Landmark::OfficeOut)); w.push_back(S(Landmark::Office)); w.push_back(S(Landmark::AtSafe)); return w; }
        if (inOffice) w = {S(Landmark::Office), S(Landmark::OfficeOut)}; if (behind) { w.push_back(S(Landmark::StaffIn)); w.push_back(S(Landmark::StaffOut)); } w.push_back(l.clerk); return w; };
    auto mode = [&](Heist::Mode m) { h.mode = m; h.t = 0; if (trace()) LOGI("rob %.1f: mode %d", gameTime, (int)m); };
    h.t += dt; const bool shot = h.shots > h.heardShots; h.heardShots = h.shots;

    // ---- the clerk
    if (c && !c->alive()) { if (h.mode != Heist::Gone) { mode(Heist::Gone); h.loud = true; } }
    else if (!c) { if (h.mode != Heist::Gone) mode(Heist::Gone); }
    else if (c->state == Ped::Down) {}
    else if (h.mode == Heist::Fight) { if (!c->hostile) { c->staff = true; c->state = Ped::Police; c->weapon = 0; mode(Heist::Beaten); } }
    else if (c->staff) {
        if (c->state != Ped::Police && h.mode != Heist::Beaten) { c->state = Ped::Police; c->path.clear(); c->goal = c->pos; }
        const vec3 eye = c->pos + vec3(0, 1.55f, 0), chest = c->pos + vec3(0, 1.2f, 0), camP(cam.pos), look = glm::normalize(cam.forward); const float d = glm::length(c->pos - pp);
        const bool clear = d < 16.f && lineOfSight(pp + vec3(0, 1.5f, 0), chest); const vec3 rel = pp - c->pos; const float off = std::fabs(wrapAngle(std::atan2(rel.x, rel.z) - c->yaw));
        bool aimed = false; if (raised && clear && d < 10.f) { static const bool rig = getenv("BK_ROB") != nullptr; const vec3 r = chest - camP; const float along = glm::dot(r, look); aimed = rig || aimLock.id == c->id || (along > 0 && glm::length(r - look * along) < 0.6f + 0.03f * d); }
        h.held = aimed ? h.held + dt : std::max(0.f, h.held - dt); h.gunOff = aimed ? 0.f : h.gunOff + dt;
        const bool calm = h.mode == Heist::Calm || h.mode == Heist::Caught;
        const bool outdoorTurf = mission.active && mission.type == MissionType::Turf &&
            mission.stage > 0 && !inside && !h.booked && !h.open;
        // Outdoor gang combat is not a hold-up of the nearby register. The
        // normal gunfire/explosion witness system owns dispatch in this case.
        if (outdoorTurf) h.held=0;
        if (calm && outdoorTurf && shot && d<18.f) {
            // The clerk takes cover, but never begins a fictitious robbery.
            mode(Heist::Beaten);
        }
        else if (c->health < 99.f && calm) {
            if (!outdoorTurf) { h.loud = true; tipOff("Silent alarm", 6.f); }
            mode(Heist::Beaten);
        }
        else if (calm && !outdoorTurf && (h.held > 0.3f || (shot && d < 14.f))) { // ---- the gun comes up
            h.loud = h.touched = true; h.guns = true; if (onRecord()) { auto& job = traffic.security.shop; job.threaten(d); h.answer = h.fresh ? job.response : Response::Comply; } else h.answer = Response::Comply; h.nerve = 0; h.presses = aiRng.chance(R.silent); mode(Heist::Stall); c->copMove = 0; c->goal = c->pos;
            say("You", h.held > 0.3f ? "Empty the register. Slowly." : "Nobody move!", pp, 2.5f);
            for (auto& g : h.guests) if (g.does == 0) { g.wait = aiRng.range(0.35f, 1.3f); const float r = aiRng.f(); g.does = r < 0.55f ? 1 : r < 0.9f ? 2 : 3; }
        }
        for (int i = 0; i < 2; i++) if (h.mode != Heist::Till && h.mode != Heist::Safe) c->pose.reachK[i] = std::max(0.f, c->pose.reachK[i] - dt * 4.f);
        switch (h.mode) {
        case Heist::Calm: {
            up(*c, 0);
            // on shift: at the till, and now and then through to the storeroom for something
            if (h.trip == 0) { c->goal = c->pos; c->copMove = 0; if (d < 6.f && inside && clear) face(*c, pp, 3.f); else face(*c, c->pos + vec3(std::sin(h.t * 0.21f) * 0.7f, 0, 1), 2.f); if (h.act.what != Pick && (h.rest -= dt) <= 0 && !(inside && !back_ && d < 5.f)) { h.trip = 1; go({S(Landmark::StaffOut), S(Landmark::StaffIn), S(Landmark::Store)}); if (back_) say("Clerk", "Back in a second, just getting something.", c->pos, 2.5f); } }
            else if (h.trip == 1) { if (walk(*c, h.way, h.at, 2)) { h.trip = 2; h.rest = aiRng.range(9.f, 15.f); } }
            else if (h.trip == 2) { face(*c, S(Landmark::Store) + vec3(-1.f, 0, 0.75f), 3.f); reach(*c, S(Landmark::Store) + vec3(-0.75f, 0.95f, 0.55f), std::fmod(h.rest, 5.f) > 2.5f ? 0.9f : 0.f); if ((h.rest -= dt) <= 0) { h.trip = 3; go(route(c->pos, false)); } }
            else if (walk(*c, h.way, h.at, 2)) { h.trip = 0; h.rest = aiRng.range(24.f, 45.f); }
            // ---- noticing: seen where he should not be, heard running about back there
            const float speed = glm::length(vec2(player.velocity.x, player.velocity.z)); const bool busy = h.act.what != None && h.act.what != Pick;
            const bool seen = clear && off < 1.25f && d < 7.5f && (back_ || (inside && busy)), noisy = back_ && speed > 2.4f && d < 10.f;
            if (h.heard > 0 && inside) h.wary = 1.f; h.heard = std::max(0.f, h.heard - dt * 0.3f);
            h.wary = clampf(h.wary + dt * (seen ? busy ? 0.9f : 0.55f : noisy ? 0.45f : -0.14f), 0.f, 1.f);
            if (noisy && h.wary > 0.45f && h.trip == 0 && !h.asked) { h.asked = true; say("Clerk", "Hello? Somebody back there?", c->pos, 2.5f); h.trip = 1; go({S(Landmark::StaffOut), S(Landmark::StaffIn), S(Landmark::Store)}); }
            if (h.wary >= 1.f && back_) { h.social={};h.social.enter(neighborhood::State::Defuse);mode(Heist::Caught); say("Clerk", "Hey! You can't be back here!", c->pos, 3.f); c->copMove = 0; c->goal = c->pos; }
            break; }
        case Heist::Caught: {
            using Social=neighborhood::State;
            using Reply=neighborhood::Reply;
            face(*c,pp,6.f);up(*c,0);
            if(h.robbed){tipOff("The clerk is calling it in");mode(Heist::Beaten);break;}
            Reply reply=Reply::None;
            auto before=h.social.state;
            bool left=before==Social::Escort?!inside&&!back_:!back_;
            if(!left&&before==Social::Defuse&&h.t>.4f&&h.act.what==None){
                this->offer("DEFUSE","WARN");
                if(input->a.choiceA)reply=Reply::Defuse;
                else if(input->a.choiceB)reply=Reply::Warn;
            }
            auto state=h.social.tick(dt,true,left,false,reply);
            if(state==Social::Browse){
                mode(Heist::Calm);h.wary=0;h.trip=3;go(route(c->pos,false));
                say("Clerk","Keep to the customer side, please.",c->pos,2.f);
            }else if(state==Social::Warn&&state!=before)
                say("Clerk","Last warning. Out of the staff area.",c->pos,2.5f);
            else if(state==Social::Escort){
                if(before!=state){
                    auto path=route(c->pos,false);
                    path.push_back(S(Landmark::Aisle));path.push_back(S(Landmark::FrontIn));go(std::move(path));
                    say("Clerk","This way. Time to leave.",c->pos,2.f);
                }
                walk(*c,h.way,h.at,1);
            }else if(state==Social::Report){tipOff("The clerk is calling it in");mode(Heist::Beaten);}
            if(h.social.customerLine()&&h.social.elapsed>=2.1f&&h.social.elapsed-dt<2.1f)
                for(auto& g:h.guests)if(auto* guest=peds.find(g.id);guest&&guest->alive()&&flat(guest->pos,pp)<10){
                    say("Customer",h.social.customerLine(),guest->pos,1.6f);break;
                }
            break;
        }
        case Heist::Stall: // a moment for it to sink in
            up(*c, h.answer == Response::Hesitate ? 0.55f : 1.f); face(*c, pp, 6.f);
            if (h.t > 1.5f) {
                if (h.answer == Response::Comply) { say("Clerk", "Okay, okay! Take it easy!", c->pos, 2.5f); mode(Heist::Till); go(route(c->pos, false)); }
                else if (h.answer == Response::Hesitate) { say("Clerk", "I'm not giving you anything.", c->pos, 2.5f); mode(Heist::Refuse); }
                else if (h.answer == Response::Flee) { say("Clerk", "Keep it! I'm gone!", c->pos, 2.5f); mode(Heist::Run); auto w = route(c->pos, false); w.pop_back(); if (w.empty()) w = {S(Landmark::StaffOut)}; w.push_back(S(Landmark::Browse2)); w.push_back(S(Landmark::FrontIn)); w.push_back(S(Landmark::FrontOut)); go(w); }
                else { say("Clerk", "Not today!", c->pos, 2.f); tipOff("Silent alarm", 6.f); mode(Heist::Fight); c->staff = false; c->actor = false; c->pose.handsUp = 0; provoke(*c, true); c->fireTimer = 1.1f; }
            }
            break;
        case Heist::Refuse:
            face(*c, pp, 5.f); up(*c, 0.55f); if (aimed) h.nerve += dt * (d < 3.f ? 1.6f : 1.f);
            if (shot || h.nerve > R.refuse) { say("Clerk", "All right! All right!", c->pos, 2.5f); mode(Heist::Till); go(route(c->pos, false)); if (shot) h.nerve = 99; }
            else if (h.gunOff > 3.f) { tipOff("Silent alarm", 6.f); mode(Heist::Beaten); }
            break;
        case Heist::Till:
            if (h.gunOff > 1.6f && h.presses && !h.reported) tipOff("Silent alarm", 6.f); // a hand under the counter while the gun is elsewhere
            if (!walk(*c, h.way, h.at, 2)) { up(*c, 1.f); break; }
            up(*c, 0); face(*c, S(Landmark::Till), 7.f); reach(*c, S(Landmark::Till) + vec3(0, 1.16f, -0.12f), 1.f);
            if (h.till <= 0) h.done = 1; else h.done += dt / (aimed ? h.nerve > 50 ? R.emptyTill * 0.6f : R.emptyTill : R.unwatched);
            if (h.till > 0 && (h.done > (h.handed + 1) / 4.f || h.done >= 1)) { const int n = h.handed >= 3 ? h.till : std::min(h.till, h.till / (4 - h.handed)); h.handed++; h.till -= n; h.onCounter += n; }
            if (h.done >= 1) { mode(Heist::TillDone); say("Clerk", h.fresh ? "That's all of it. Take it!" : "There's nothing left! We got robbed already!", c->pos, 3.f); }
            break;
        case Heist::TillDone:
            up(*c, 1.f); face(*c, pp, 5.f);
            if (h.safe > 0 && !h.unlocked && d < 4.5f && aimed && input->a.reloadPressed) {}
            if (h.t > 2.5f && h.safe > 0 && !h.unlocked && aimed && d < 5.f) { say("You", "Now the safe. Move.", pp, 2.5f); mode(Heist::ToSafe); go(route(c->pos, true)); }
            else if (h.gunOff > 6.f && !inside) mode(Heist::Beaten);
            break;
        case Heist::ToSafe:
            up(*c, 1.f); if (d > 8.f && h.gunOff > 4.f) { tipOff("Silent alarm", 6.f); mode(Heist::Beaten); break; }
            if (h.gunOff > 2.f) { c->copMove = 0; c->goal = c->pos; face(*c, pp); } else if (walk(*c, h.way, h.at, 2)) mode(Heist::Safe);
            break;
        case Heist::Safe:
            up(*c, 0); face(*c, S(Landmark::Safe), 7.f); c->crouch = 0.75f; reach(*c, S(Landmark::Safe) + vec3(0.1f, 0.55f, 0.36f), 1.f); if (!aimed) h.t -= dt * 0.7f;
            if (h.t > R.openSafe) { h.unlocked = true; if (audioOk) audio.play(Sfx::Rack, S(Landmark::Safe), 0.8f); say("Clerk", "It's open. Please.", c->pos, 3.f); go({S(Landmark::Office) + vec3(0.6f, 0, 0.7f)}); c->crouch = 0; mode(Heist::Beaten); }
            break;
        case Heist::Run: up(*c, 0); if (walk(*c, h.way, h.at, 1)) { c->staff = c->actor = false; c->state = Ped::Walk; peds.alarmOne(*c, pp); h.later = 6.f; mode(Heist::Gone); } break;
        case Heist::Beaten: // down behind their hands until he has gone
            if (h.at < h.way.size() && c->state == Ped::Police) { up(*c, 1.f); if (!walk(*c, h.way, h.at, 2)) break; }
            c->crouch = 0; if (c->state != Ped::Cower) peds.cower(*c, pp, 4.f); c->threat = pp; c->panic = 4.f;
            break;
        default: break;
        }
    }
    if (h.mode == Heist::Gone && h.later > 0 && (h.later -= dt) <= 0) tipOff("The clerk called the police", 5.f);
    if (h.onCounter > 0 && !current && flat(pp, S(Landmark::Till)) < 1.75f && std::fabs(pp.y - l.floorY) < 1.f) { if ((h.pick += dt) > 0.35f) { h.pick = 0; earn(h.onCounter, false); h.onCounter = 0; h.scoop = 0.5f; } }
    h.scoop = std::max(0.f, h.scoop - dt);
    // out of the shop: the job is over. Nobody saw, the alarm is off and the recorder is in pieces: nothing for anybody to report
    if (h.booked && !inside && !h.gone && flat(pp, l.clerk) > 12.f && !(pp.z < l.clerk.z && flat(pp, S(Landmark::Alley)) < 4.f)) {
        h.gone = true; auto& job = traffic.security.shop;
        if (job.store == h.lm) { if (!h.loud && !h.reported && h.disarmed && !h.tapeRuns) { job = {}; if (take > 0) showToast("Clean job: nothing to report", 3.f); } else job.exit(); if (trace()) LOGI("rob %.1f: left, police in %.1f s", gameTime, job.remaining); }
    }

    // ---- customers
    for (auto& g : h.guests) {
        Ped* p = peds.find(g.id); if (!p || !p->alive() || !p->staff || p->state == Ped::Down) continue;
        if (g.does == 0 && shot && glm::length(p->pos - pp) < 16.f) { g.does = aiRng.chance(0.5f) ? 1 : 2; g.wait = aiRng.range(0.2f, 0.8f); }
        if (g.does == 0) { // looking along the shelves
            if (p->state != Ped::Police) { p->state = Ped::Police; p->goal = p->pos; }
            if (g.way.empty() || walk(*p, g.way, g.at, 2)) { face(*p, p->pos + vec3(g.spot == 1 ? 1.f : 0.f, 0, g.spot == 1 ? 0.f : g.spot == 2 ? 1.f : -1.f), 2.f); if ((g.wait -= dt) <= 0) { g.wait = aiRng.range(7.f, 16.f); const int from = g.spot; g.spot = (g.spot + aiRng.irange(1, 2)) % 3; g.at = 0; g.way.clear(); if (from == 2) g.way.push_back(S(Landmark::Aisle)); if (from != 1 && g.spot != 1) g.way.push_back(S(Landmark::Browse2)); if (g.spot == 2) { if (from == 1) g.way.push_back(S(Landmark::Browse2)); g.way.push_back(S(Landmark::Aisle)); } g.way.push_back(S(Landmark::Browse1 + g.spot)); } }
            continue;
        }
        if ((g.wait -= dt) > 0) { face(*p, pp, 6.f); p->copMove = 0; p->goal = p->pos; continue; }
        if (g.does == 3 && glm::length(p->pos - pp) > 3.5f) g.does = 1;
        if (g.does == 1) { if (p->state != Ped::Cower) peds.cower(*p, pp, 4.f); p->threat = pp; p->panic = inside ? 4.f : std::min(p->panic, 2.f); if (!inside && p->panic < 0.3f && flat(pp, l.clerk) > 14.f) { g.does = 2; g.way.clear(); p->state = Ped::Police; } }
        else if (g.does == 2) { if (p->state != Ped::Police) p->state = Ped::Police; if (g.way.empty() || g.does != g.was) { g.way = {S(Landmark::Aisle), S(Landmark::Browse2), S(Landmark::FrontIn), S(Landmark::FrontOut)}; g.at = p->pos.x > S(Landmark::Aisle).x ? 0 : 1; } if (walk(*p, g.way, g.at, 1)) { p->staff = p->actor = false; p->state = Ped::Walk; peds.alarmOne(*p, l.clerk); p->witness = true; } }
        else { p->staff = p->actor = false; say("Customer", "Get off him!", p->pos, 2.f); provoke(*p, false); }
        g.was = g.does;
    }
}

// Hands on whatever he is busy with, and his eyes on his hands.
void Game::heistPose(HumanPose& p, const mat4& root) const {
    const auto& h = heist; if (h.lm < 0 || current) return; const Landmark& l = world.data.landmarks[h.lm]; const mat4 inv = glm::inverse(root);
    if (h.vault >= 0) { // weight on one hand, knees up and over
        const float k = std::sin(PI * saturate(h.vault)); const vec3 hand = vec3(inv * vec4(glm::mix(h.from, h.to, 0.5f).x + 0.25f, l.floorY + 1.08f, l.shop[Landmark::Till].z, 1));
        p.airborne = std::max(p.airborne, 0.9f * k); p.stoop = std::max(p.stoop, 0.35f * k); p.reach[0] = hand; p.reachK[0] = smoothstepf(0.1f, 0.4f, k); p.lookPitch = -0.45f * k; p.weapon = 0; return;
    }
    vec3 at; float k = 1; if (h.act.what != None) at = h.act.at; else if (h.scoop > 0) { at = l.shop[Landmark::Till] + vec3(0, 1.10f, 0.28f); k = std::sin(PI * h.scoop * 2.f); } else return;
    const vec3 t = vec3(inv * vec4(at, 1)); const float time = p.time, low = saturate((1.05f - t.y) / 0.6f), beat = std::sin(time * (h.act.what == Panel ? 11.f : 6.f)); p.weapon = 0; p.aim = 0;
    p.lookYaw = clampf(std::atan2(t.x, std::max(t.z, 0.15f)), -0.9f, 0.9f); p.lookPitch = clampf(std::atan2(t.y - 1.60f, std::max(0.3f, glm::length(vec2(t.x, t.z)))), -0.95f, 0.2f) * k;
    p.crouch = std::max(p.crouch, 0.62f * low * k); p.stoop = std::max(p.stoop, (0.10f + 0.30f * low) * k);
    vec3 a = t + vec3(0.08f, 0.012f * beat, 0), b = t + vec3(-0.08f, -0.012f * beat, 0); float ka = k, kb = k; const float f = h.act.need > 0 ? h.act.t / h.act.need : 0;
    switch (h.act.what) {
    case Break: { const float s = f < 0.6f ? -0.25f * smoothstepf(0.f, 0.6f, f) : 0.12f; a.z += s; b.z += s; p.lead = f > 0.6f ? 0.3f : 0.f; p.shove = vec2(0, f > 0.6f ? 0.5f : -0.2f); break; }
    case Panel: ka = 0; b = t + vec3(0.03f * std::sin(time * 5.f), 0.03f * std::cos(time * 3.7f), beat > 0.3f ? 0.f : -0.05f); break; // one finger
    case Tape: a = t + vec3(0.13f, 0.04f * beat, 0); b = t + vec3(-0.13f, -0.04f * beat, 0); break;
    case SafeCash: case TillCash: case Snack: { const float s = std::sin(PI * f); b = glm::mix(vec3(-0.16f, 0.95f, 0.16f), t, s); a = t + vec3(0.12f, 0, 0); break; } // out, and into the bag
    case Glass0: case Glass1: if (!h.smashed[h.act.what - Glass0]) { b = t + vec3(0, f < 0.65f ? 0.42f * smoothstepf(0.f, 0.65f, f) : 0.42f - 0.5f * (f - 0.65f) / 0.35f, f < 0.65f ? -0.22f : 0.f); ka = 0; } else { const float s = std::fabs(std::sin(PI * f * 2.f)); a = glm::mix(vec3(0.20f, 0.95f, 0.05f), t, s); b = t + vec3(-0.20f, -0.05f, -0.10f); } break;
    default: break;
    }
    p.reach[0] = a; p.reach[1] = b; p.reachK[0] = std::max(p.reachK[0], ka); p.reachK[1] = std::max(p.reachK[1], kb);
}

// The duffel: slung across his back from when there is something in it.
void Game::drawDuffel(const BonePose& bp, const mat4& root) {
    static GpuMesh* bag = nullptr; if (!bag) { MeshBuilder m; const vec3 canvas = rgb(0xa8743a), web = rgb(0x4a3522); const MatParams c(MAT_DEFAULT), w(MAT_DEFAULT);
        const float x[] = {-0.31f, -0.28f, -0.16f, 0.f, 0.16f, 0.28f, 0.31f}, r[] = {0.045f, 0.115f, 0.142f, 0.150f, 0.142f, 0.115f, 0.045f}; for (int i = 0; i < 6; i++) m.addTube(vec3(x[i], 0, 0), vec3(x[i + 1], 0, 0), r[i], r[i + 1], 14, canvas * (i % 2 ? 1.f : 0.94f), c);
        for (float e : {-0.13f, 0.13f}) m.addTube(vec3(e - 0.018f, 0, 0), vec3(e + 0.018f, 0, 0), 0.153f, 0.153f, 14, web, w); m.addBox(vec3(0, 0.150f, 0), vec3(0.22f, 0.006f, 0.010f), rgb(0x2a2a2c), MatParams(MAT_PAINT));
        // strap: from one end up over the left shoulder, down across the chest to the other
        const vec3 s[] = {{0.27f, 0.05f, 0.02f}, {0.21f, 0.22f, 0.04f}, {0.135f, 0.375f, 0.12f}, {0.105f, 0.385f, 0.235f}, {0.06f, 0.27f, 0.335f}, {-0.05f, 0.09f, 0.350f}, {-0.165f, -0.03f, 0.27f}, {-0.215f, -0.03f, 0.13f}, {-0.27f, 0.02f, 0.02f}}; for (int i = 0; i < 8; i++) m.addTube(s[i], s[i + 1], 0.017f, 0.017f, 5, web, w);
        bag = renderer->createMesh(m); ownMeshes.push_back(bag); }
    const Xf& ch = bp.b[B_CHEST]; const float bounce = 0.012f * std::sin(player.pose.phase * 2.f) * saturate(glm::length(player.pose.move) / 3.f);
    const mat4 m = root * glm::translate(mat4(1.f), ch.p) * glm::mat4_cast(ch.q) * glm::translate(mat4(1.f), vec3(0.f, -0.115f + bounce, -0.245f)) * glm::rotate(mat4(1.f), 0.10f, vec3(0, 0, 1));
    renderer->draw(bag, makeInstance(m, cam.pos), true);
}

// Things in the shop that open, break or run out.
void Game::renderHeist() {
    const auto& h = heist; if (h.lm < 0) return; const Landmark& l = world.data.landmarks[h.lm]; if (glm::length(l.clerk - vec3(cam.pos)) > 90.f) return;
    auto box = [&](const mat4& at, vec3 c, vec3 size, vec3 col, int mat = 0, float glow = 0) { InstanceData i = makeInstance(at * glm::translate(mat4(1.f), c) * glm::scale(mat4(1.f), size), cam.pos); i.color = vec4(glm::pow(col, vec3(1.f)), 1); if (mat) i.params.y = (float)(mat + 1); i.params.x = glow; renderer->draw(cube, i, false); };
    const mat4 id(1.f); auto T_ = [](vec3 p) { return glm::translate(mat4(1.f), p); };
    { // back door, hung on its left
        const vec3 c = l.shop[Landmark::BackDoor]; const mat4 m = glm::rotate(T_(c + vec3(-0.49f, 0, 0)), h.swing * 1.75f, vec3(0, 1, 0)); box(m, vec3(0.49f, 1.06f, 0), vec3(0.98f, 2.12f, 0.06f), rgb(0x5a6a60), MAT_PAINT); for (float s : {-1.f, 1.f}) { box(m, vec3(0.87f, 1.0f, s * 0.045f), vec3(0.05f, 0.18f, 0.03f), rgb(0xb8bcc0), MAT_PAINT); box(m, vec3(0.83f, 1.02f, s * 0.075f), vec3(0.12f, 0.025f, 0.025f), rgb(0xb8bcc0), MAT_PAINT); } }
    { // the safe
        const mat4 m = T_(l.shop[Landmark::Safe]); const vec3 g = rgb(0x39424a), in = rgb(0x16191c); box(m, vec3(0, 0.45f, -0.29f), vec3(0.70f, 0.88f, 0.06f), in); for (float s : {-1.f, 1.f}) { box(m, vec3(s * 0.33f, 0.45f, 0), vec3(0.06f, 0.88f, 0.62f), g, MAT_PAINT); box(m, vec3(0, 0.45f + s * 0.42f, 0), vec3(0.70f, 0.05f, 0.62f), g, MAT_PAINT); } box(m, vec3(0, 0.46f, 0), vec3(0.60f, 0.02f, 0.55f), rgb(0x5a6068), MAT_PAINT);
        const mat4 dr = glm::rotate(m * T_(vec3(-0.34f, 0.45f, 0.33f)), -h.lid * 1.9f, vec3(0, 1, 0)); box(dr, vec3(0.34f, 0, 0), vec3(0.68f, 0.86f, 0.05f), g * 1.15f, MAT_PAINT); box(dr, vec3(0.44f, 0.10f, 0.035f), vec3(0.13f, 0.13f, 0.03f), rgb(0xb8bcc0), MAT_PAINT); box(dr, vec3(0.44f, -0.10f, 0.045f), vec3(0.20f, 0.03f, 0.03f), rgb(0xb8bcc0), MAT_PAINT);
        const int n = h.safe > 0 ? std::clamp(h.safe / 110, 1, 9) : 0; for (int i = 0; i < n; i++) { box(m, vec3(-0.18f + (i % 3) * 0.18f, 0.50f + (i / 3) * 0.05f, 0.05f), vec3(0.155f, 0.045f, 0.075f), rgb(0x7d9a78)); box(m, vec3(-0.18f + (i % 3) * 0.18f, 0.50f + (i / 3) * 0.05f, 0.05f), vec3(0.03f, 0.047f, 0.077f), rgb(0xe6dfc8)); } }
    { // the till's drawer, and what is on the counter
        const bool out = h.done > 0 || h.act.what == TillCash || (h.touched && h.till == 0 && h.fresh); if (out) box(T_(l.shop[Landmark::Till]), vec3(0, 1.12f, -0.34f), vec3(0.36f, 0.06f, 0.24f), rgb(0x2a2d32));
        for (int i = 0; i * 45 < h.onCounter && i < 8; i++) box(T_(l.shop[Landmark::Till]) * glm::rotate(mat4(1.f), i * 0.7f, vec3(0, 1, 0)), vec3(0.02f * i, 1.075f + 0.012f * i, 0), vec3(0.155f, 0.012f, 0.066f), rgb(i % 2 ? 0x7d9a78 : 0x8aa684)); }
    if (h.box > 0) box(T_(l.shop[Landmark::CashBox]), vec3(0, 0.83f, 0), vec3(0.20f, 0.10f, 0.28f), rgb(0xa02a22), MAT_PAINT); else box(T_(l.shop[Landmark::CashBox]), vec3(0, 0.80f, 0), vec3(0.20f, 0.04f, 0.28f), rgb(0x3a1412), MAT_PAINT);
    { const mat4 m = T_(l.shop[Landmark::Keypad]); box(m, vec3(0, 0, 0.015f), vec3(0.13f, 0.20f, 0.03f), rgb(0xd8d6cc)); box(m, vec3(0, 0.06f, 0.032f), vec3(0.10f, 0.035f, 0.004f), h.panel > 0 ? (std::fmod(gameTime, 0.5) < 0.25 ? vec3(1, 0.15f, 0.1f) : vec3(0.3f, 0.02f, 0.02f)) : vec3(0.1f, 0.8f, 0.3f), 0, 1.2f); for (int i = 0; i < 9; i++) box(m, vec3(-0.032f + (i % 3) * 0.032f, 0.015f - (i / 3) * 0.032f, 0.032f), vec3(0.022f, 0.022f, 0.008f), rgb(0x4a4d50)); }
    { const mat4 m = T_(l.shop[Landmark::Recorder]); box(m, vec3(0), vec3(0.36f, 0.10f, 0.28f), h.tapeRuns ? rgb(0x202226) : rgb(0x0e0f10), MAT_PAINT); if (h.tapeRuns) box(m, vec3(-0.12f, 0.01f, -0.142f), vec3(0.02f, 0.02f, 0.004f), std::fmod(gameTime, 1.2) < 0.8 ? vec3(1, 0.1f, 0.1f) : vec3(0.2f, 0, 0), 0, 1.5f); }
    static GpuMesh* pane = nullptr; if (!pane) { MeshBuilder mb; mb.addBox(vec3(0), vec3(0.5f), vec3(1), MatParams(MAT_WINDOW), 0, false); pane = renderer->createMesh(mb); ownMeshes.push_back(pane); }
    for (int i = 0; i < 2; i++) { // lighters, watches, phones under glass
        const mat4 m = T_(l.shop[Landmark::Case0 + i] + vec3(0, 1.07f, 0)); box(m, vec3(0, 0.02f, 0), vec3(0.78f, 0.04f, 0.46f), rgb(0x2a2c30), MAT_PAINT); for (float x : {-0.38f, 0.38f}) for (float z : {-0.22f, 0.22f}) box(m, vec3(x, 0.16f, z), vec3(0.018f, 0.28f, 0.018f), rgb(0xb8bcc0), MAT_PAINT);
        if (h.glass[i] > 0) for (int k = 0; k < 8; k++) box(m, vec3(-0.28f + (k % 4) * 0.187f, 0.06f, k / 4 ? 0.10f : -0.10f), vec3(0.075f, 0.03f + 0.02f * (k % 3), 0.13f), k % 3 == 0 ? rgb(0xc8a040) : k % 3 == 1 ? rgb(0x1c1e22) : rgb(0xb8bcc0), MAT_PAINT);
        if (!h.smashed[i]) { InstanceData g = makeInstance(m * T_(vec3(0, 0.17f, 0)) * glm::scale(mat4(1.f), vec3(0.76f, 0.27f, 0.44f)), cam.pos); g.color = vec4(0.10f, 0.13f, 0.13f, 0.22f); renderer->drawTrans(pane, g); } else for (int k = 0; k < 7; k++) box(m * glm::rotate(mat4(1.f), k * 1.3f, vec3(0, 1, 0)), vec3(0.10f + 0.03f * k, 0.045f, 0.02f * k - 0.05f), vec3(0.05f, 0.004f, 0.035f), rgb(0xa8c4c8), MAT_PAINT); }
}

float Game::hudDrop() const { return ((take > 0) + (goodsHeld() > 0) + (marked > 0)) * 34.f; }

void Game::drawHeist(float W, float H, float s) {
    const auto& h = heist; const bool touch = input->lastDevice == InputDevice::Touch; const vec4 green(0.36f, 1.f, 0.56f, 1.f), amber(1.f, 0.74f, 0.30f, 1.f), gold(1.f, 0.82f, 0.36f, 1.f), white(1, 1, 1, 0.95f), dark(0.02f, 0.03f, 0.06f, 0.66f);
    float tx = W - 40 * s, y = 34 * s + 94 * s; if (touch) { tx = W - 0.31f * H; y = 0.035f * H + 94 * s; } const float y0 = y; char buf[64];
    if (take > 0) { snprintf(buf, sizeof buf, "TAKE  $%d", take); ui::text(tx, y, buf, 24 * s, vec4(0.62f, 0.95f, 0.72f, 1), 2); y += 34 * s; }
    if (const int g = goodsHeld(); g > 0) { snprintf(buf, sizeof buf, "VALUABLES  $%d", g); ui::text(tx, y, buf, 24 * s, gold, 2); }
    if (h.lm < 0 || showMap || garage.open || wastedTimer >= 0 || bustedTimer >= 0) return;
    for (size_t i = 0; i < h.gains.size(); i++) { snprintf(buf, sizeof buf, "+ $%d", h.gains[i].cash); vec4 c = h.gains[i].goods ? gold : green; c.a = saturate(h.gains[i].left); ui::text(tx - 300 * s, y0 + i * 28 * s, buf, 21 * s, c, 2); }
    auto line = [&](const std::string& t, float yy, vec4 c) { const float w = ui::textWidth(t.c_str(), 22 * s); ui::rect(W * 0.5f - w * 0.5f - 18 * s, yy - 12 * s, w + 36 * s, 46 * s, vec4(0, 0, 0, 0.5f)); ui::text(W * 0.5f, yy, t.c_str(), 22 * s, c, 1); };
    auto note = [&](const char* t, float yy, vec4 c, float px = 18.f) { const float w = ui::textWidth(t, px * s); ui::rect(W * 0.5f - w * 0.5f - 12 * s, yy - 5 * s, w + 24 * s, px * s + 12 * s, vec4(0, 0, 0, 0.5f)); ui::text(W * 0.5f, yy, t, px * s, c, 1); };
    if (h.panel > 0) { snprintf(buf, sizeof buf, "Alarm in %d s", (int)std::ceil(h.panel)); note(buf, H * 0.045f, h.panel < 7.f ? vec4(1, 0.35f, 0.25f, 1) : amber, 24.f); }
    if ((h.mode == Heist::Calm && h.wary > 0.08f) || h.mode == Heist::Caught) { const float bw = 200 * s, k = h.mode == Heist::Caught ? 1.f : h.wary; note(h.mode == Heist::Caught ? "Get out, or get the gun out" : "Suspicious", H * 0.10f, h.mode == Heist::Caught ? vec4(1, 0.4f, 0.3f, 1) : white); ui::rect(W * 0.5f - bw * 0.5f, H * 0.10f + 30 * s, bw, 7 * s, dark); ui::rect(W * 0.5f - bw * 0.5f, H * 0.10f + 30 * s, bw * k, 7 * s, k > 0.7f ? vec4(1, 0.4f, 0.3f, 1) : amber); }
    if (h.mode == Heist::Till && h.done > 0 && h.done < 1) { const float bw = 200 * s; note(h.gunOff > 0.6f ? "Keep the gun on them" : "Emptying the register", H * 0.10f, h.gunOff > 0.6f ? amber : white); ui::rect(W * 0.5f - bw * 0.5f, H * 0.10f + 30 * s, bw, 7 * s, dark); ui::rect(W * 0.5f - bw * 0.5f, H * 0.10f + 30 * s, bw * h.done, 7 * s, green); }
    if (h.mode == Heist::TillDone && h.safe > 0 && !h.unlocked && interiorAt(player.position()) == h.lm) note("Keep aiming to be taken to the safe", H * 0.10f, white);
    if (h.mode == Heist::ToSafe && h.gunOff > 1.f) note("Keep the gun on them", H * 0.10f, amber);
    if (h.act.what == Pick || h.act.what == Crack) { drawHands(W, H, s, h.act.what == Pick ? "Pick the lock" : "Crack the safe", h.act.t / h.act.need, true); return; }
    if (h.act.what != None) { const float bw = 210 * s; ui::rect(W * 0.5f - bw * 0.5f, H * 0.70f, bw, 7 * s, dark); ui::rect(W * 0.5f - bw * 0.5f, H * 0.70f, bw * saturate(h.act.t / h.act.need), 7 * s, green); return; }
    vec3 at; const int c = heistChoice(at); if (shopOpen >= 0 || aimBlend > 0.4f) return;
    if (c == Pick) { // two ways in
        const char* what[2] = {"Pick the Lock", "Break Open"}; const char* how[2] = {"quiet, starts the alarm panel", "fast, sets off the alarm"}; const std::string key[2] = {buttonName("enter"), touch ? "RELOAD" : input->lastDevice == InputDevice::Gamepad ? buttonName("reload") : "R"}; const float w = 330 * s, hh = 74 * s, yy = H * 0.66f;
        for (int i = 0; i < 2; i++) { const float x = W * 0.5f + (i ? 12 * s : -12 * s - w); ui::rect(x, yy, w, hh, dark); ui::rect(x, yy, 5 * s, hh, i ? amber : green); ui::text(x + 20 * s, yy + 13 * s, what[i], 22 * s, white); ui::text(x + 20 * s, yy + 46 * s, how[i], 14 * s, vec4(0.82f, 0.85f, 0.92f, 0.9f)); ui::text(x + w - 14 * s, yy + 16 * s, key[i].c_str(), 17 * s, i ? amber : green, 2); }
        return;
    }
    static const char* NAMES[] = {"", "", "", "disarm the alarm", "destroy the footage", "open the cash box", "crack the safe", "take the cash", "take the cash", "smash the display case", "smash the display case", "take a snack"};
    if (c != None) line((touch ? "Tap ENTER to " : std::string("Press ") + buttonName("enter") + " to ") + NAMES[c], H * 0.7f, white);
}

// Debug: BK_ROB=front / back / glass plays the job by itself, walking and pressing the way a player would.
void Game::robberyBot(float dt) {
    static const char* how = getenv("BK_ROB"); if (!how || heist.lm < 0) return; auto& h = heist; Actions& a = input->a; const Landmark& l = world.data.landmarks[h.lm]; auto S = [&](int k) { return l.shop[k]; };
    static int step = 0; static float t = 0, stuck = 0; static int last = -1; t += dt; stuck += dt; if (step != last) { LOGI("robbot %.1f: step %d at %.1f %.1f, mode %d take %d goods %d stars %d", gameTime, step, player.position().x, player.position().z, (int)h.mode, take, goodsHeld(), wantedStars); last = step; stuck = 0; } static float say_ = 0; if ((say_ += dt) > 3.f) { say_ = 0; const Ped* c_ = peds.find(h.clerk); const vec3 cp = c_ ? c_->pos : vec3(0); LOGI("robbot . %.1f: at %.2f %.2f %.2f step %d act %d %.1f mode %d wary %.2f gunOff %.1f, clerk %.2f %.2f leg %d/%d hp %.0f", gameTime, player.position().x, player.position().y, player.position().z, step, h.act.what, h.act.t, (int)h.mode, h.wary, h.gunOff, cp.x, cp.z, (int)h.at, (int)h.way.size(), playerHealth); } if (stuck > 60.f) { LOGI("robbot STUCK at step %d", step); stuck = -1e6f; }
    a.enterExitPressed = false;
    { static bool placed = false; if (gameTime < 5) return; if (!placed) { placed = true; const bool rear = std::string(how)[0] == 'b'; player.teleport((rear ? S(Landmark::Alley) + vec3(1.5f, 0.1f, -1.0f) : S(Landmark::FrontOut) + vec3(0, 0.1f, 1.f)), rear ? 0.f : PI); camYaw = player.yaw; } }
    auto to = [&](vec3 at, float close) { vec3 d = at - player.position(); d.y = 0; const float n = glm::length(d); if (n < close) return true; d /= n; const float s = std::sin(camYaw), c = std::cos(camYaw); a.move = vec2(s * d.z - c * d.x, s * d.x + c * d.z) * 0.5f; return false; };
    auto aimAt = [&](vec3 at) { const vec3 d = at + vec3(0, 1.38f, 0) - vec3(cam.pos); camYaw = std::atan2(d.x, d.z); camPitch = std::atan2(d.y, glm::length(vec2(d.x, d.z))); a.aim = true; };
    Ped* c = peds.find(h.clerk); const std::string w = how;
    if (w == "break" && step == 1 && h.act.what == None && !h.open) { a.reloadPressed = true; }
    if (w == "back" || w == "break") {
        static const int WAY[] = {Landmark::Alley}; (void)WAY; arsenal.current = W_FIST; if (h.panel <= 0 && step == 3) step = 4;
        switch (step) {
        case 0: if (to(S(Landmark::Alley), 0.4f)) step++; break;
        case 1: if (h.act.what == None && !h.open && w == "back") a.enterExitPressed = true; if (h.open && h.swing > 0.8f) step++; break;
        case 2: if (to(S(Landmark::BackDoor) + vec3(0, 0, 0.9f), 0.35f)) step++; break;
        case 3: if (to(S(Landmark::Keypad) + vec3(0, 0, 0.75f), 0.35f)) { if (h.act.what == None) a.enterExitPressed = true; if (h.panel <= 0) step++; } break;
        case 4: if (to(S(Landmark::Store) + vec3(0.6f, 0, 0.2f), 0.4f)) step++; break; case 5: if (to(S(Landmark::OfficeOut), 0.35f)) step++; break; case 6: if (to(S(Landmark::Office), 0.35f)) step++; break;
        case 7: if (to(S(Landmark::Recorder) - vec3(0, 0, 0.75f), 0.35f)) { if (h.act.what == None && h.tapeRuns) a.enterExitPressed = true; if (!h.tapeRuns) step++; } break;
        case 8: if (to(S(Landmark::AtSafe), 0.35f)) { if (h.act.what == None && h.safe > 0) a.enterExitPressed = true; if (h.safe <= 0) step++; } break;
        case 9: if (to(S(Landmark::CashBox) - vec3(0.8f, 0, 0), 0.4f)) { if (h.act.what == None && h.box > 0) a.enterExitPressed = true; if (h.box <= 0) step++; } break;
        case 10: { static bool go_ = false; go_ |= h.trip == 0 && h.rest > 9.f; if (go_ && to(S(Landmark::Office), 0.35f)) step++; break; } case 11: if (to(S(Landmark::OfficeOut), 0.35f)) step++; break; case 12: if (to(S(Landmark::Store), 0.4f)) step++; break; case 13: if (to(S(Landmark::BackDoor), 0.35f)) step++; break; case 14: if (to(S(Landmark::Alley) - vec3(0, 0, 1.2f), 0.4f)) step++; break;
        case 15: { static bool gone = false; if (!gone) { gone = true; player.teleport(l.clerk + vec3(60, 1, -60), 0); saveProgress(3); LOGI("robbot: saved with take %d", take); } break; }
        } if (h.act.what != None) a.move = vec2(0);
    } else {
        arsenal.current = W_PISTOL; if (arsenal.clip[W_PISTOL] < 5) arsenal.clip[W_PISTOL] = 12;
        switch (step) {
        case 0: if (to(S(Landmark::FrontIn), 0.4f)) step++; break; case 1: { static int leg = 0; const vec3 P[] = {S(Landmark::Browse2), S(Landmark::Aisle), l.counter + vec3(-0.3f, 0, 0.5f)}; if (to(P[leg], 0.4f) && ++leg == 3) { leg = 2; step++; } break; }
        case 2: if (c) aimAt(c->pos); if (h.mode == Heist::Fight) { static float beat = 0; beat += dt; a.fire = a.firePressed = std::fmod(beat, 0.8f) < dt; } if (h.mode == Heist::ToSafe) step = 3; if (h.mode == Heist::Beaten || h.mode == Heist::Gone || (h.mode == Heist::TillDone && h.t > 6.f)) step = 6; break;
        case 3: if (c) aimAt(c->pos); if (h.unlocked) step = 4; else if (c && h.gunOff > 0.2f) { const bool office = player.position().z > S(Landmark::StaffIn).z + 0.4f; static int leg = 0; const vec3 P[] = {S(Landmark::StaffOut) + vec3(0, 0, 1.4f), S(Landmark::StaffOut), S(Landmark::StaffIn), S(Landmark::OfficeOut), S(Landmark::Office)}; (void)office; if (leg < 5 && to(P[leg], 0.4f)) leg++; } break;
        case 4: if (to(S(Landmark::AtSafe), 0.4f)) { if (h.act.what == None && h.safe > 0) a.enterExitPressed = true; if (h.safe <= 0) step = 5; } break;
        case 5: { static int leg = 0; const vec3 P[] = {S(Landmark::Office), S(Landmark::OfficeOut), S(Landmark::StaffIn), S(Landmark::StaffOut), l.clerk + vec3(0.2f, 0, 0)}; if (leg < 5) { if (to(P[leg], 0.4f)) leg++; } else step = 7; break; }
        case 6: { static int leg = 0; const vec3 P[] = {l.counter + vec3(0.6f, 0, 0), l.counter + vec3(0.6f, 0, -0.35f)}; if (leg < 2) { if (to(P[leg], 0.35f)) leg++; } else { a.jumpPressed = true; if (h.vault >= 0) step = 8; } break; }
        case 7: case 8: if (h.vault >= 0) break; if (h.till > 0) { if (to(l.clerk, 0.4f) && h.act.what == None) a.enterExitPressed = true; } else step = 9; break;
        case 9: { const int i = h.glass[0] > 0 ? 0 : 1; if (h.glass[i] <= 0) { step = 10; break; } const vec3 g = S(Landmark::Case0 + i); if (to(vec3(g.x, 0, g.z - 0.72f), 0.3f) && h.act.what == None) a.enterExitPressed = true; break; }
        case 10: { static bool gone = false; if (!gone) { gone = true; player.teleport(S(Landmark::FrontOut) + vec3(0, 0.1f, 6.f), 0); LOGI("robbot: out"); } break; }
        } if (h.act.what != None) { a.move = vec2(0); a.aim = false; }
    }
}
