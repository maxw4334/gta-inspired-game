// Talking to strangers. Walk up to somebody and there are two things to say, one friendly and one not. They stop, turn and
// answer; how long they put up with it, and what they do then, is their temper. Bump into people and some start on you.
// The lines are in data/street_talk.json. Everything a stranger does here goes through the same people system as the rest:
// while it lasts they are an actor (state Police, unarmed), afterwards they walk on, run, or put their fists up.
#include "game/game.h"
#include "core/settings.h"
#include "render/ui.h"
#include <algorithm>
#include <map>
#include <nlohmann/json.hpp>

namespace {
using Lines = std::map<std::string, std::vector<std::string>>;
const Lines& lines() {
    static const Lines all = [] {
        Lines l; std::string text; loadGameFile("data/street_talk.json", text);
        const auto j = nlohmann::json::parse(text, nullptr, false);
        if (!j.is_object()) { LOGE("street_talk.json is missing or broken: strangers have nothing to say"); return l; }
        for (auto& [k, v] : j.items()) if (v.is_array()) for (auto& s : v) if (s.is_string()) l[k].push_back(s.get<std::string>());
        return l;
    }();
    return all;
}
enum Gesture : uint8_t { NoGesture, Wave, Palms, Jab, Shrug, Chest };
float envelope(float t, float len) { return smoothstepf(0.f, 0.28f, t) * (1.f - smoothstepf(len - 0.40f, len, t)); }

// The hands that go with the words; t: seconds since they began.
void gesture(HumanPose& p, uint8_t kind, float t, bool rightBusy) {
    const float len = kind == Wave ? 1.5f : 1.9f; if (kind == NoGesture || t >= len) return;
    const float k = envelope(t, len), beat = std::sin(t * 7.5f);
    auto hand = [&](int i, vec3 at, float w = 1.f) { if (i == 1 && rightBusy) return; p.reach[i] = at; p.reachK[i] = std::max(p.reachK[i], k * w); };
    switch (kind) {
    case Wave: hand(rightBusy ? 0 : 1, {(rightBusy ? 1.f : -1.f) * (0.34f + 0.05f * std::sin(t * 11.f)), 1.50f, 0.26f}); break;
    case Palms: hand(0, {0.25f, 1.12f + 0.02f * beat, 0.36f}); hand(1, {-0.25f, 1.12f + 0.02f * beat, 0.36f}); break;
    case Jab: hand(1, {-0.12f, 1.27f + 0.05f * beat, 0.42f + 0.08f * beat}); p.lead = 0.10f * k; break;
    case Shrug: { const float up = 0.06f * std::sin(std::min(t * 3.f, PI)); hand(0, {0.36f, 1.05f + up, 0.24f}); hand(1, {-0.36f, 1.05f + up, 0.24f}); break; }
    case Chest: hand(1, {0.02f, 1.24f + 0.01f * beat, 0.20f}); break;
    default: break;
    }
}
}

static bool traceTalk() { static const bool on = getenv("BK_TALK") != nullptr; return on; }

const std::string& Game::line(const char* kind) {
    static const std::string none; const auto it = lines().find(kind); if (it == lines().end() || it->second.empty()) return none;
    const auto& v = it->second; static std::map<std::string, size_t> last; size_t i = aiRng.next() % v.size();
    if (const auto was = last.find(it->first); was != last.end() && v.size() > 1 && was->second == i) i = (i + 1) % v.size(); // not the same thing twice running
    last[it->first] = i; return v[i];
}

// The conversation is over; how they leave it.
void Game::endTalk(int how) {
    Ped* p = peds.find(talk.who); const float quiet = talk.quiet, close = talk.near_; talk = {}; talk.near_ = close; talk.quiet = quiet; talk.rest = 2.5f;
    if (!p || !p->alive() || !p->actor) return;
    if (traceTalk()) LOGI("talk %.1f: over, how %d", gameTime, how);
    p->actor = false; p->pose.reachK[0] = p->pose.reachK[1] = p->pose.lead = 0; talk.past = p->id;
    if (p->state != Ped::Police) return;
    if (how == 0) peds.resumeWalk(*p);
    else if (how == 1) peds.alarmOne(*p, player.position());
    else provoke(*p, how == 3);
}

void Game::startTalk(Ped& p, float heat) {
    talk.who = p.id; talk.t = 0; talk.heat = heat; talk.said = 0; talk.due = -1;
    p.actor = true; p.state = Ped::Police; p.weapon = 0; p.goal = p.pos; p.copMove = 0; p.aiming = false; p.path.clear(); p.pose.trait = 0; p.social.phone = false;
}

void Game::updateTalk(float dt) {
    talk.rest -= dt; talk.quiet -= dt; talk.mine += dt; talk.theirs += dt; talk.near_ += ((talk.who ? 1.f : 0.f) - talk.near_) * expDecay(3.f, dt); // the view steps aside, so both can be seen
    Actions& a = input->a; const vec3 pp = player.position();
    const bool free_ = !current && wastedTimer < 0 && bustedTimer < 0 && wantedStars == 0 && !garage.open && shopOpen < 0 && !afloat() && !tumble.down && !grapple.on && !cover.on && transfer.remaining <= 0 &&
                       heist.act.what == 0 && payday.act.what == 0 && !traffic.security.attempt.active && !showMap;
    static const char* test = getenv("BK_TALK"); // debug: "a" or "b" pressed every three seconds, whoever is near is spoken to
    auto pressed = [&](int i) { bool hit = i ? a.choiceB : a.choiceA; if (test && *test) { static float next = 4.f; if (gameTime > next && test[((int)(gameTime / 3.f)) % strlen(test)] == (i ? 'b' : 'a')) { next = gameTime + 3.f; hit = true; } } return hit; };
    if (static bool brought = false; test && !brought && gameTime > 1.5 && !current) { // and whoever is nearest is brought over
        Ped* q = nullptr; float qd = 90.f; for (auto& o : peds.peds) if (float d = glm::length(o.pos - pp); d < qd && ped_social::calm(o)) { qd = d; q = &o; }
        if (q) { brought = true; q->companion = 0; q->pos = pp + vec3(std::sin(player.yaw), 0, std::cos(player.yaw)) * 1.7f; q->yaw = player.yaw + 2.2f; talk.past = 0; talk.rest = 0; if (*test != 'w') startTalk(*q, 0); } // w: only stood there, to be walked into
    }
    Ped* p = talk.who ? peds.find(talk.who) : nullptr;
    if (talk.who) {
        if (!p || !p->alive() || p->state != Ped::Police || !p->actor) { endTalk(0); return; } // hit, run over or frightened off
        const vec3 to = pp - p->pos; const float d = glm::length(to);
        if (!free_ || violence > 0) { endTalk(violence > 0 ? 1 : 0); return; }
        if (aimingNow() && !gunAway && arsenal.current != W_FIST && aimBlend > 0.35f && d < 9.f) { Ped* q = p; endTalk(0); facedWithGun(*q, d); return; }
        talk.t += dt;
        p->goal = p->pos; p->copMove = 0; // turned to face whoever is talking
        p->yaw += clampf(wrapAngle(std::atan2(to.x, to.z) - p->yaw) * expDecay(5.f, dt), -3.f * dt, 3.f * dt);
        if (glm::length(a.move) < 0.12f && talk.mine < 2.2f) player.yaw += clampf(wrapAngle(std::atan2(-to.x, -to.z) - player.yaw) * expDecay(4.f, dt), -2.4f * dt, 2.4f * dt);
        p->pose.reachK[0] = p->pose.reachK[1] = p->pose.lead = 0; gesture(p->pose, talk.theirHands, talk.theirs, false);
        auto answer = [&](const char* kind, uint8_t hands) { say("Stranger", line(kind).c_str(), p->pos, 2.8f); talk.theirHands = hands; talk.theirs = 0; talk.t = 0; };
        if (talk.due > 0 && (talk.due -= dt) <= 0) { // their turn
            if (traceTalk()) LOGI("talk %.1f: temper %d heat %.0f said %d asked %d", gameTime, p->temper, talk.heat, talk.said, talk.asked);
            const bool hard = p->temper == Ped::Brave || p->temper == Ped::Armed, timid = p->temper == Ped::Timid;
            if (talk.asked == 0) { // something friendly
                if (talk.heat > 0) {
                    const bool ok = aiRng.chance(hard ? 0.65f : 0.9f); talk.heat = ok ? 0 : talk.heat;
                    answer(ok ? "calmed" : "notCalmed", ok ? Palms : Jab); if (ok) { p->social.memory.remember(gameTime, 0); talk.leaving = 2.6f; }
                } else if (++talk.said >= 3) { answer("bye", Wave); talk.leaving = 1.8f; }
                else {
                    const bool again = p->social.memory.friendly(gameTime);
                    answer(talk.said == 1 ? (again ? "againBack" : "helloBack") : "chatBack", talk.said == 1 ? Wave : aiRng.chance(0.5f) ? Shrug : Chest);
                    p->social.memory.remember(gameTime, 0);
                }
            } else { // something that was not
                talk.heat += 1.f;
                p->social.memory.remember(gameTime, int(talk.heat));
                const float limit = timid ? 1.f : hard ? 3.f : 2.f;
                if (talk.heat < limit) answer(talk.heat < 2.f ? "annoyed" : "angry", hard ? Jab : Shrug);
                else if (hard) { answer("snap", Jab); talk.leaving = 0.9f; talk.how = p->temper == Ped::Armed && aiRng.chance(0.5f) ? 3 : 2; }
                else { answer(timid ? "scared" : "leave", Palms); talk.leaving = 1.4f; talk.how = timid ? 1 : 0; }
            }
        }
        if (talk.leaving > 0 && (talk.leaving -= dt) <= 0) { endTalk(talk.how); return; }
        if (d > 5.5f || (talk.t > 9.f && talk.due <= 0)) { if (talk.said > 0 && talk.heat <= 0 && d < 8.f) say("Stranger", line("bye").c_str(), p->pos, 2.f); endTalk(0); return; }
        if (talk.due <= 0 && talk.leaving <= 0 && talk.t > 0.5f) {
            offer(talk.heat > 0 ? "Calm down" : talk.said ? "Chat" : "Greet", "Provoke");
            for (int i = 0; i < 2; i++) if (pressed(i)) {
                a.choiceA = a.choiceB = false; talk.asked = i; talk.mine = 0; talk.t = 0; talk.due = aiRng.range(1.5f, 2.1f);
                talk.myHands = i ? Jab : talk.heat > 0 ? Palms : talk.said ? Chest : Wave;
                say("You", line(i ? "provoke" : talk.heat > 0 ? "calm" : talk.said ? "chat" : "hello").c_str(), pp, 2.f); break;
            }
        }
        return;
    }
    if (!free_ || violence > 0 || aimingNow() || talk.rest > 0 || counterNear(pp) >= 0 || (mission.active && mission.stage > 1)) return;
    Ped* best = nullptr; float bd = 3.1f; const vec3 look(std::sin(player.yaw), 0, std::cos(player.yaw)); const float pace_ = glm::length(vec2(player.velocity.x, player.velocity.z));
    for (auto& q : peds.peds) {
        if (!ped_social::calm(q) || q.staff || q.actor) continue;
        const vec3 to = q.pos - pp; const float d = glm::length(to); if (d > 3.1f || std::fabs(to.y) > 1.2f) continue;
        if (d < 0.72f && pace_ > 1.5f && talk.quiet <= 0 && q.social.memory.canBump(gameTime)) { // walked into them
            // Minor contact is handled in PedSystem. Never feed shoulder
            // brushes into StreetMemory's repeat-offender fight branch.
            if(glm::dot(vec2(to.x,to.z),vec2(player.velocity.x,player.velocity.z))<=2.8f*std::max(d,.01f))continue;
            const int level = q.social.memory.bump(gameTime);
            talk.quiet = 1.25f; peds.stagger(q, glm::normalize(vec3(player.velocity.x, 0, player.velocity.z)) * std::min(pace_ * 0.35f, 1.1f));
            const bool cross = (q.temper == Ped::Brave || q.temper == Ped::Armed) && (level > 1 || aiRng.chance(0.75f));
            say("Stranger", line(level > 1 ? "repeatBump" : cross ? "bumped" : "bumpedSoft").c_str(), q.pos, 2.4f);
            if (traceTalk()) LOGI("talk %.1f: walked into somebody, temper %d, cross %d", gameTime, q.temper, cross);
            if (level >= 2 && !cross) { peds.alarmOne(q, pp); return; }
            if (cross) { startTalk(q, float(level)); talk.theirHands = Jab; talk.theirs = 0;
                if (level >= 3) { talk.leaving = 1.1f; talk.how = 2; }
            }
            return;
        }
        if (d < bd && glm::dot(to / std::max(d, 0.01f), look) > 0.45f) { bd = d; best = &q; }
    }
    if (!best || pace_ > 3.4f) return;
    const int prior = best->social.memory.heat(gameTime);
    const bool again = best->social.memory.friendly(gameTime);
    offer(prior ? "Calm down" : again ? "Greet again" : "Greet", "Provoke");
    for (int i = 0; i < 2; i++) if (pressed(i)) {
        a.choiceA = a.choiceB = false; startTalk(*best, float(prior)); talk.asked = i; talk.due = aiRng.range(1.3f, 1.9f); talk.mine = 0; talk.myHands = i ? Jab : prior ? Palms : Wave;
        say("You", line(i ? "provoke" : prior ? "calm" : again ? "again" : "hello").c_str(), pp, 2.f); return;
    }
}

// The player's own hands while he talks, and when the gun goes away.
void Game::talkPose(HumanPose& p) const {
    if (current) return;
    if (const Ped* q = talk.who && talk.near_ > 0.02f ? const_cast<PedSystem&>(peds).find(talk.who) : nullptr) { const vec3 to = q->pos - player.position(); p.heed = talk.near_; p.lookYaw = glm::mix(p.lookYaw, clampf(wrapAngle(std::atan2(to.x, to.z) - player.yaw), -1.1f, 1.1f), talk.near_); }
    if (talk.mine < 2.f && talk.myHands) gesture(p, talk.myHands, talk.mine, p.weapon != 0);
    if (holster > 0) { const float k = std::sin(PI * saturate(1.f - holster / 0.7f)); p.reach[1] = vec3(-0.20f, 0.96f, -0.10f); p.reachK[1] = std::max(p.reachK[1], k); }
}

// Out of a pool: hands on the rim, up on straight arms, a knee over, and stood up.
void Game::climbPose(HumanPose& p) const {
    if (current || swim.climb <= 0 || !swim.active) return;
    const float c = swim.climb, on = smoothstepf(0.f, 0.16f, c) * (1.f - smoothstepf(0.62f, 0.78f, c)), fold = smoothstepf(0.28f, 0.56f, c) * (1.f - smoothstepf(0.60f, 0.80f, c));
    for (int i = 0; i < 2; i++) { p.reach[i] = vec3(i ? -0.25f : 0.25f, swim.sink + 0.06f, swimRim + 0.10f); p.reachK[i] = std::max(p.reachK[i], on); }
    p.crouch = std::max(p.crouch, 0.85f * fold); p.stoop = std::max(p.stoop, 0.55f * fold); p.lookPitch -= 0.25f * on;
}

// Nobody strolls about with a pistol in his hand: after a while with nothing going on it goes away, and comes back by itself.
void Game::updateHolster(float dt) {
    const Actions& a = input->a; const bool want = aimingNow() || a.fire || a.firePressed || heldShot || arsenal.reloadTimer > 0 || wantedStars > 0 || violence > 0 || cover.on || arsenal.current != holsterFor;
    holsterFor = arsenal.current;
    if (want) { idleGun = 0; gunAway = false; holster = 0; return; }
    holster = std::max(0.f, holster - dt);
    if (current || arsenal.current == W_FIST) { idleGun = 99.f; gunAway = true; return; }
    idleGun += dt;
    if (!gunAway && idleGun > 6.f) { if (holster <= 0 && idleGun < 90.f) { holster = 0.7f; idleGun = 90.f; } else if (holster <= 0.35f) gunAway = true; }
}

// Two things that can be done here and now. Shown at the lower right; on touch they are buttons.
void Game::offer(const char* a, const char* b) { choice[0] = a ? a : ""; choice[1] = b ? b : ""; choiceAge = 0; }

void Game::drawChoices(float W, float H, float s) {
    if (choiceAge > 0.05f || input->lastDevice == InputDevice::Touch) return;
    const bool pad = input->lastDevice == InputDevice::Gamepad; float y = H - (current ? 330 : 190) * s;
    for (int i = 0; i < 2; i++) {
        if (choice[i].empty()) continue;
        const char* key = pad ? (i ? "D-Pad Left" : "D-Pad Right") : (i ? "B" : "G"); const float kw = ui::textWidth(key, 18 * s) + 20 * s, tw = ui::textWidth(choice[i].c_str(), 22 * s), x = W - 40 * s;
        ui::rect(x - kw - tw - 26 * s, y - 7 * s, kw + tw + 26 * s, 36 * s, vec4(0, 0, 0, 0.45f));
        ui::rect(x - kw - 4 * s, y - 3 * s, kw, 28 * s, vec4(1, 1, 1, 0.16f)); ui::text(x - 4 * s - kw * 0.5f, y + 2 * s, key, 18 * s, vec4(1, 1, 1, 0.95f), 1);
        ui::text(x - kw - 14 * s, y, choice[i].c_str(), 22 * s, vec4(1, 1, 1, 1), 2); y += 42 * s;
    }
}
