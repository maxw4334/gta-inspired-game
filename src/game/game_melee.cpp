// Bare hands. A blow is something the body does (human.h: strikeOut): it steps in, lands when it lands, and only then does anybody
// feel it. The player's are picked by how far off the other one is and how far into a run of blows he is; the others take turns, square
// up, circle for a moment, hit, cover themselves and give up. The timing of a block and the counter after it are GPT's (melee.h).
#include "game/game.h"
#include "game/pace.h"
#include "render/ui.h"
#include <algorithm>

namespace {
bool trace() { static const bool t = getenv("BK_MELEE") != nullptr || getenv("BK_STREET_TRACE") != nullptr; return t; }
float flat(vec3 v) { return glm::length(vec2(v.x, v.z)); }
vec3 unit(vec3 v, vec3 other) { v.y = 0; const float l = glm::length(v); return l > 0.02f ? v / l : other; }
//                                  -    jab  cross hook  body knee shove kick stomp low  whip
constexpr float HURT[ST_COUNT]   = {0, 11.f, 17.f, 20.f, 16.f, 27.f,  3.f, 21.f, 13.f, 15.f, 34.f}; // out of 100, given by the player
constexpr float TAKEN[ST_COUNT]  = {0,  5.f,  8.f, 10.f,  7.f, 11.f,  1.f, 10.f, 10.f,  8.f, 14.f}; // and what he takes
constexpr float STAND[ST_COUNT]  = {0, 0.80f, 0.84f, 0.72f, 0.72f, 0.64f, 0.76f, 1.02f, 0.58f, 0.70f, 0.78f}; // how far apart the two are when it lands
bool aimedHigh(int k) { return k == ST_JAB || k == ST_CROSS || k == ST_HOOK || k == ST_WHIP; }

// Where on somebody a blow is meant to go, seen from the one who throws it.
vec3 spotOn(int kind, vec3 from, float yaw, vec3 at, float crouch, float scale) {
    const float head = lerpf(1.60f, 1.02f, crouch) * scale, belly = lerpf(1.10f, 0.72f, crouch) * scale;
    vec3 w = at + vec3(0, aimedHigh(kind) || kind == ST_LOW ? head : belly, 0) - from; w = glm::angleAxis(-yaw, vec3(0, 1, 0)) * w;
    if (kind == ST_KICK) return vec3(clampf(w.x, -0.12f, 0.12f), clampf(w.y, 0.70f, 1.05f), clampf(w.z - 0.10f, 0.60f, 0.90f));
    return vec3(clampf(w.x, -0.22f, 0.22f), clampf(w.y, 0.70f, 1.80f), clampf(w.z - 0.06f, 0.42f, 0.86f));
}
}

bool Game::canBrawl() const {
    return !current && wastedTimer < 0 && bustedTimer < 0 && !tumble.down && !afloat() && !grapple.on && !cover.on && shopOpen < 0 && transfer.remaining <= 0 &&
           heist.vault < 0 && heist.act.what == 0 && payday.act.what == 0 && !garage.open && !showMap && !paused;
}

// Whoever he means to hit: near, ahead of him or where the stick points, and rather the one he is already at it with.
Ped* Game::brawlTarget(float reach) {
    const vec3 pos = player.position(); const Actions& a = input->a;
    float look = camYaw; if (glm::length(a.move) > 0.3f) look = camYaw - std::atan2(a.move.x, a.move.y);
    const vec3 want(std::sin(look), 0, std::cos(look)), front(std::sin(player.yaw), 0, std::cos(player.yaw));
    Ped* best = nullptr; float least = 1e9f;
    for (auto& p : peds.peds) {
        if (!p.alive() || (p.transfer.remaining > 0.25f && !p.transfer.entering)) continue;
        const bool down = p.state == Ped::Down; const vec3 v = (down && p.rag ? p.body[1] : p.pos) - pos; if (std::fabs(v.y) > 1.1f) continue;
        const float d = flat(v); if (d > (down ? std::min(reach, 1.7f) : reach)) continue;
        const vec3 dir = unit(v, front); const float ahead = std::max(glm::dot(dir, want), glm::dot(dir, front) - 0.25f);
        if (ahead < (p.hostile || p.id == melee.foe ? -0.1f : 0.45f)) continue;
        const float cost = d + (1.f - ahead) * 1.4f - (p.hostile ? 0.6f : 0.f) - (p.id == melee.foe ? 0.5f : 0.f) + (down ? 1.4f : 0.f) + (p.cop && !wantedStars ? 0.5f : 0.f);
        if (cost >= least || (d > 0.9f && !coverSight(pos + vec3(0, 1.1f, 0), pos + v + vec3(0, down ? 0.4f : 1.1f, 0)))) continue;
        least = cost; best = &p;
    }
    return best;
}

// The button is down: which blow, and off it goes.
bool Game::throwBlow(int asked) {
    auto& m = melee; HumanPose& o = player.pose; if (!canBrawl() || m.stun > 0) return false;
    if (o.striking() && !(o.strikeT > strikeShape(o.strike).hit + 0.20f)) return false; // the last one has to come back first
    Ped* p = brawlTarget(asked == ST_WHIP ? 1.5f : 2.7f); if (!p && asked == ST_WHIP) return false;
    const vec3 pos = player.position(); const float d = p ? flat((p->state == Ped::Down && p->rag ? p->body[1] : p->pos) - pos) : 9.f;
    const bool run = o.speed > 3.6f, riposte = fists.counter > 0 && p; int kind, arm = 0;
    if (m.stepT <= 0) m.step = 0;
    if (asked) kind = asked;
    else if (p && p->state == Ped::Down) { kind = ST_STOMP; arm = m.last & 1; }
    else if (p && p->pose.crouch > 0.4f) kind = ST_LOW;
    else if (riposte) kind = d < 1.2f ? ST_KNEE : ST_CROSS;
    else if (run && p) kind = d > 1.6f ? ST_KICK : ST_SHOVE;
    else if (m.step == 0) { kind = d > 1.7f || aiRng.chance(0.4f) ? ST_CROSS : ST_JAB; arm = kind == ST_JAB; }
    else if (m.step == 1) { kind = m.last == ST_CROSS ? ST_HOOK : aiRng.chance(0.5f) ? ST_CROSS : ST_BODY; arm = kind == ST_HOOK; }
    else kind = d < 1.15f && aiRng.chance(0.55f) ? ST_KNEE : aiRng.chance(0.6f) ? ST_KICK : ST_HOOK;
    if (p && p->state == Ped::Down && asked && asked != ST_WHIP) kind = ST_STOMP;
    m.foe = p ? p->id : 0; m.last = kind == ST_STOMP ? m.last + 1 : kind; m.riposte = riposte; m.hot = 5.f; m.held = kind == ST_KNEE ? m.foe : 0;
    fists.counter = fists.guard = fists.buffer = 0; violence = 5.f; gunAway = false; idleGun = 0;
    o.strikeOut(kind, arm); o.rate = 1.f;
    if (audioOk) audio.play(Sfx::Step, pos, 0.25f, 1.35f);
    if (p && p->hostile && p->stun <= 0 && !p->pose.striking() && p->weapon == W_FIST && kind != ST_STOMP) { // they may see it coming
        static const float SEES[4] = {0.16f, 0.05f, 0.36f, 0.30f}; const float facing = std::cos(wrapAngle(p->yaw - std::atan2(pos.x - p->pos.x, pos.z - p->pos.z)));
        if (facing > 0.4f && !riposte && aiRng.chance(SEES[p->temper] * (kind == ST_KICK || kind == ST_KNEE ? 0.5f : 1.f) * (m.step ? 1.f : 0.7f))) p->guardFor = 0.75f;
    }
    if (trace()) LOGI("melee %.2f: throws %d at %u, %.2f m, step %d", gameTime, kind, m.foe, d, m.step);
    return true;
}

// It has arrived. Whoever is there gets it.
void Game::blowLands() {
    auto& m = melee; HumanPose& o = player.pose; const int kind = o.strike; const vec3 pos = player.position(), front(std::sin(player.yaw), 0, std::cos(player.yaw));
    Ped* p = m.foe ? peds.find(m.foe) : nullptr; if (!p) { m.step = 0; return; }
    const bool down = p->state == Ped::Down; const vec3 v = (down && p->rag ? p->body[1] : p->pos) - pos; const float d = flat(v); const vec3 dir = unit(v, front);
    if (!p->alive() || d > STAND[kind] + (down ? 0.75f : 0.42f) || std::fabs(v.y) > 1.1f || glm::dot(dir, front) < 0.45f) { m.step = 0; if (trace()) LOGI("melee %.2f: misses, %.2f m", gameTime, d); return; }
    const bool cop = p->cop, report = !p->gang && !p->hostile && !p->out;
    const bool blocked = !down && p->guardFor > 0 && kind != ST_KNEE && kind != ST_LOW, breaks = kind == ST_KICK || kind == ST_SHOVE;
    const float side = kind == ST_HOOK || kind == ST_WHIP || kind == ST_CROSS || kind == ST_LOW ? (o.strikeArm ? -1.f : 1.f) : aiRng.chance(0.5f) ? 1.f : -1.f; // his right hand comes in from their left
    float dmg = HURT[kind] * (1.f+.015f*gym.boxing) * aiRng.range(0.88f, 1.12f) * (m.riposte ? 1.35f : 1.f) * (blocked ? breaks ? 0.55f : 0.12f : 1.f);
    m.step = blocked && !breaks ? 0 : m.step + 1; m.stepT = 1.5f; m.hot = 5.f;
    const float before = p->health; bool fell = false;
    if (blocked && !breaks) { p->pose.hit = 0.25f; p->fireTimer = std::min(p->fireTimer, 0.22f); p->guardFor = std::min(p->guardFor, 0.2f); peds.stagger(*p, dir * 0.25f); }
    else {
        p->guardFor = 0;
        const bool fells = (kind == ST_KICK && p->unsteady > 0.42f && aiRng.chance(0.65f)) || (kind == ST_KNEE && p->unsteady > 0.40f && aiRng.chance(0.55f)) || (kind == ST_HOOK && p->unsteady > 0.55f && aiRng.chance(0.4f)) || (kind == ST_WHIP && p->unsteady > 0.30f) || (m.riposte && aiRng.chance(0.35f));
        fell = peds.blow(*p, kind, side, dir, dmg, fells && !down);
        if (aimedHigh(kind) && before - dmg < 45.f && aiRng.chance(kind == ST_WHIP ? 0.9f : 0.35f)) effects.blood(p->pos + vec3(0, 1.55f * p->scale, 0) - dir * 0.08f, dir);
        if (kind == ST_WHIP || kind == ST_STOMP) p->threat = pos;
    }
    if (m.step >= 3) m.step = 0;
    if (report) { reportCrime(cop ? 40.f : 8.f, cop ? 2 : 1, pos, !cop); p->witness = !cop; }
    const float weight = kind == ST_JAB ? 0.4f : kind == ST_CROSS || kind == ST_BODY || kind == ST_LOW ? 0.7f : 1.f;
    o.hitch = blocked ? 0.03f : 0.035f + 0.045f * weight; hitMarker = 0.2f; shake = std::max(shake, (blocked ? 0.05f : 0.12f) * weight);
    input->rumble(blocked ? 0.2f : 0.25f + 0.45f * weight, 0.25f, blocked ? 60 : 80 + int(70 * weight));
    if (audioOk) { const vec3 at = p->pos + vec3(0, down ? 0.4f : 1.4f, 0); audio.play(blocked ? Sfx::Bump : Sfx::Punch, at, blocked ? 0.45f : 0.55f + 0.4f * weight, blocked ? 1.3f : aimedHigh(kind) ? 1.05f : 0.85f); if (kind == ST_WHIP && !blocked) audio.play(Sfx::HitMetal, at, 0.25f, 1.3f); }
    for (auto& q : peds.peds) // people stop, look, and make themselves scarce
        if (&q != p && !q.cop && !q.gang && !q.hostile && !q.actor && !q.staff && q.spook < 0 && (q.state == Ped::Walk || q.state == Ped::Cross) && glm::length(q.pos - pos) < 9.f && aiRng.chance(0.35f)) q.spook = aiRng.range(0.5f, 1.8f);
    if (trace()) LOGI("melee %.2f: %d lands on %u%s, %.0f -> %.0f%s%s", gameTime, kind, p->id, blocked ? " (blocked)" : "", before, p->health, fell ? ", down" : "", p->out ? ", out cold" : "");
}

// Once a frame, from updateCombat: the player's side of it.
void Game::updateMelee(float dt) {
    auto& m = melee; HumanPose& o = player.pose; Actions& a = input->a; const vec3 pos = player.position();
    if (static const char* test = getenv("BK_MELEE"); test && gameTime > 1.5 && !current) { // debug: "a fights, b guards, c stands there, d has a pistol, k kicks; how many come for him; their temper; whether they are after him"
        static char how = 'a'; static int n = 1, temper = 2, angry = 1; static bool there = false; static float beat = 0; const vec3 f(std::sin(player.yaw), 0, std::cos(player.yaw));
        if (!there) { there = true; sscanf(test, "%c,%d,%d,%d", &how, &n, &temper, &angry); arsenal.current = how == 'd' ? W_PISTOL : W_FIST; aiRng = Rng((uint64_t)n * 77 + temper + (opts.seed ? opts.seed : 0));
            for (int i = 0; i < n; i++) if (Ped* p = peds.find(peds.spawnActor(pos + f * ((how == 'd' ? 1.15f : 2.6f) + 0.8f * i) + vec3(f.z, 0, -f.x) * (i % 2 ? 1.2f : -0.4f * i), player.yaw + PI))) { p->actor = false; p->temper = (Ped::Temper)temper; if (angry) provoke(*p, false); else { p->state = Ped::Police; p->actor = true; } } }
        beat += dt; const bool tick = beat > 0.33f; if (tick) beat = 0; const Ped* foe = m.foe ? peds.find(m.foe) : nullptr; const float d = foe ? flat(foe->pos - pos) : 9.f;
        a.firePressed = tick && (how == 'a' || how == 'd') && (d < 2.4f || !angry); a.reloadPressed = tick && how == 'k' && d < 2.4f; if (how == 'b') { a.aim = !(m.stun > 0) && (foe && foe->pose.striking() && foe->pose.strikeT > 0.15f); if (fists.counter > 0) a.firePressed = true; }
    }
    m.hot = std::max(0.f, m.hot - dt); m.stun = std::max(0.f, m.stun - dt); m.stepT = std::max(0.f, m.stepT - dt); m.knock = std::max(0.f, m.knock - dt);
    const bool bare = arsenal.current == W_FIST || gunAway, can = canBrawl();
    fists.tick(dt, can && bare && a.aim && !o.striking());
    Ped* foe = m.foe ? peds.find(m.foe) : nullptr; if (foe && (!foe->alive() || flat(foe->pos - pos) > 6.f)) foe = nullptr;
    if (!foe || (!foe->hostile && !o.striking() && m.hot <= 0)) { // whoever has come for him, if anybody
        foe = nullptr; float near_ = 4.5f; for (auto& p : peds.peds) if (p.hostile && p.weapon == W_FIST && p.alive() && p.state != Ped::Down) if (const float d = flat(p.pos - pos); d < near_ && std::fabs(p.pos.y - pos.y) < 1.2f) { near_ = d; foe = &p; }
        m.foe = foe ? foe->id : 0; if (foe) m.hot = std::max(m.hot, 1.f);
    }
    const bool up = foe && foe->state != Ped::Down, on = can && bare && foe && (up || o.striking()) && (foe->hostile || m.hot > 0);
    m.square = 0; player.driven = 0;
    o.wantFists = can && bare && up && foe->hostile && flat(foe->pos - pos) < 5.f && o.speed < 3.4f ? 1.f : can && bare && m.hot > 3.6f && up ? 0.8f : 0.f; o.wantBlock = can && bare && a.aim && !o.striking() && (up || m.hot > 0) ? 1.f : 0.f;
    if (o.wantBlock > 0) o.wantFists = 1.f;
    if (m.knock > 0 && can) { player.drive = vec2(m.back.x, m.back.z) * saturate(m.knock * 5.f); player.driven = 1.f; } // rocked back on his heels
    if (!can) { if (o.striking()) o.strike = ST_NONE; m.held = 0; m.near_ += (0.f - m.near_) * expDecay(3.f, dt); return; }
    if (o.striking() && foe) {
        const bool down = foe->state == Ped::Down; const vec3 at = down && foe->rag ? foe->body[1] : foe->pos, v = at - pos; const float d = flat(v), hit = strikeShape(o.strike).hit; const vec3 dir = unit(v, vec3(std::sin(player.yaw), 0, std::cos(player.yaw)));
        m.square = 1; m.face = std::atan2(dir.x, dir.z); player.yaw += clampf(wrapAngle(m.face - player.yaw) * expDecay(12.f, dt), -9.f * dt, 9.f * dt);
        if (o.strikeT < hit) {
            const float left = std::max(0.05f, (hit - o.strikeT) * strikeShape(o.strike).secs), go = clampf((d - STAND[o.strike]) / left, -1.6f, o.strikeT < 0.10f ? 1.6f : 4.6f);
            player.drive = vec2(dir.x, dir.z) * go; player.driven = 1.f;
            if (o.strike != ST_KNEE && o.strike != ST_STOMP) o.strikeAt = spotOn(o.strike, pos, player.yaw, foe->pos, foe->pose.crouch, foe->scale);
            if (o.strike == ST_KNEE && m.held == foe->id && !down && d < 1.05f && o.strikeT > 0.10f) { // got hold of them
                foe->pose.grabbed = std::min(0.9f, foe->pose.grabbed + dt * 9.f); foe->stun = std::max(foe->stun, 0.3f); foe->fireTimer = std::max(foe->fireTimer, 0.5f); foe->guardFor = 0; foe->drive = vec3(0); foe->pose.strike = ST_NONE;
                if (foe->state == Ped::Walk || foe->state == Ped::Cross) { foe->going = 0; }
                foe->yaw += clampf(wrapAngle(m.face + PI - foe->yaw), -7.f * dt, 7.f * dt); foe->pos += (pos + dir * STAND[ST_KNEE] - foe->pos) * vec3(1, 0, 1) * expDecay(8.f, dt);
            }
        } else if (o.strikeT < hit + 0.25f) { player.drive = vec2(0); player.driven = 0.8f; }
    }
    if (o.struck()) blowLands();
    if (on && !a.sprint) { // squared up: he faces them while he moves about; a stick held away from them, or a sprint, is leaving
        const vec3 v = foe->pos - pos; const float d = flat(v); const float look = camYaw - std::atan2(a.move.x, a.move.y), away = glm::length(a.move) > 0.6f ? std::cos(wrapAngle(look - std::atan2(v.x, v.z))) : 1.f;
        m.leave = away < -0.55f && !a.aim ? m.leave + dt : 0.f; if (d < 3.4f && m.leave < 0.45f) { m.square = 1; m.face = std::atan2(v.x, v.z); }
    }
    // the view comes in low and beside him, and swings round of its own accord until both are in it
    const bool show = can && bare && foe && (up ? foe->hostile || m.hot > 0 : m.hot > 1.5f) && flat(foe->pos - pos) < 4.f; m.near_ += ((show ? 1.f : 0.f) - m.near_) * expDecay(show ? 2.6f : 1.6f, dt);
    if (show && lookIdle > 0.6f && !firstPerson) {
        const float to = std::atan2(foe->pos.x - pos.x, foe->pos.z - pos.z), off = wrapAngle(camYaw - to), rest = off > 0 ? 0.62f : -0.62f;
        if (std::fabs(off) > 0.95f || std::fabs(off) < 0.35f) m.swing = true; else if (std::fabs(std::fabs(off) - 0.62f) < 0.08f) m.swing = false;
        if (m.swing) camYaw = wrapAngle(camYaw + clampf(wrapAngle(to + rest - camYaw) * expDecay(2.0f, dt), -1.6f * dt, 1.6f * dt));
        camPitch += ((up ? -0.10f : -0.24f) - camPitch) * expDecay(1.2f, dt);
    }
}

// Somebody with nothing in their hands and a grudge. d: how far off he is.
void Game::foeBrawls(Ped& p, float d, float dt) {
    auto& m = melee; HumanPose& o = p.pose; const vec3 pp = playerTargetPos(), to = unit(pp - p.pos, vec3(std::sin(p.yaw), 0, std::cos(p.yaw))); const bool alone = m.turn == 0 || m.turn == p.id;
    p.aiming = false; p.crouch = 0; p.fireTimer -= dt; p.aimYaw = std::atan2(to.x, to.z); p.drive = vec3(0);
    o.wantFists = d < 7.f && !current ? 1.f : 0.f; o.wantBlock = p.guardFor > 0 ? 1.f : 0.f; o.rate = 0.88f;
    if (current) { p.squared = false; p.goal = pp; p.copMove = d > 6.f ? 1 : d > 2.3f ? 2 : 0; m.turn = m.turn == p.id ? 0 : m.turn; if (d < 2.6f && p.fireTimer <= 0) { p.fireTimer = aiRng.range(1.4f, 2.4f); o.strikeOut(ST_KICK); } if (o.struck() && d < 2.8f) { current->applyImpulse(to * 300.f, p.pos + vec3(0, 0.9f, 0)); if (audioOk) audio.play(Sfx::Bump, p.pos + vec3(0, 0.9f, 0), 0.7f); } return; }
    p.squared = d < 3.6f && p.stun <= 0; const bool held = m.held == p.id && player.pose.striking();
    if (o.striking()) { // stepping into it
        const int k = o.strike; const float hit = strikeShape(k).hit; p.copMove = 0; p.goal = p.pos; p.squared = true;
        if (o.strikeT < hit) { const float left = std::max(0.06f, (hit - o.strikeT) * strikeShape(k).secs / o.rate); p.drive = to * clampf((d - STAND[k]) / left, -1.2f, 3.4f); o.strikeAt = k == ST_KNEE ? vec3(0) : spotOn(k, p.pos, p.yaw, pp, player.pose.crouch, 1.f); }
        if (o.struck()) foeLands(p, d);
        return;
    }
    if (p.stun > 0 || held) { p.copMove = 0; p.goal = p.pos; if (m.turn == p.id) m.turn = 0; return; }
    // ---- whose go it is: one at a time, the others hang about behind
    if (m.turn && m.turn != p.id) if (const Ped* q = peds.find(m.turn); !q || !q->hostile || !q->alive() || q->state == Ped::Down || flat(q->pos - pp) > 5.f) m.turn = 0;
    if (alone && p.fireTimer <= 0 && d < 3.2f) m.turn = p.id;
    const bool mine = m.turn == p.id; int nearer = 0; vec3 room(0);
    for (auto& q : peds.peds) if (&q != &p && q.hostile && q.alive() && q.weapon == W_FIST && q.state != Ped::Down) { const vec3 v = p.pos - q.pos; const float l = flat(v); if (flat(q.pos - pp) < d) nearer++; if (l < 1.7f) room += unit(v, vec3(1, 0, 0)) * (1.7f - l); }
    if (d > 5.f) { p.goal = pp; p.copMove = 1; return; }
    if (mine && p.fireTimer <= 0) {
        p.goal = pp; p.copMove = d > 1.45f ? 2 : 0;
        if (d < 1.62f && std::fabs(wrapAngle(p.aimYaw - p.yaw)) < 0.6f && wastedTimer < 0) {
            if (p.combo <= 0) p.combo = p.temper == Ped::Brave || p.temper == Ped::Armed ? aiRng.irange(1, 3) : aiRng.irange(1, 2);
            const float r = aiRng.f(); const bool last = p.combo == 1; int k = d > 1.40f ? (r < 0.35f ? ST_KICK : ST_CROSS) : last && r < 0.22f ? ST_KICK : last && r < 0.34f ? ST_SHOVE : r < 0.42f ? ST_JAB : r < 0.66f ? ST_CROSS : r < 0.86f ? ST_HOOK : ST_BODY;
            o.strikeOut(k, k == ST_JAB || (k == ST_HOOK && aiRng.chance(0.5f))); p.combo--;
            if (trace()) LOGI("melee %.2f: %u throws %d, %.2f m, %d to come", gameTime, p.id, k, d, p.combo);
            if (p.combo <= 0) { p.fireTimer = strikeShape(k).secs / o.rate + aiRng.range(0.9f, 2.0f) * (p.health < 45.f ? 1.4f : 1.f); m.turn = 0; } else p.fireTimer = strikeShape(k).secs / o.rate * 0.82f;
        }
        return;
    }
    // ---- between blows: round him at arm's length and a bit, now one way, now the other
    if (aiRng.chance(dt * 0.45f)) p.circle = -p.circle;
    const float ring = nearer ? 2.9f : p.fireTimer < 0.5f && alone ? 1.65f : 2.0f, ang = std::atan2(-to.x, -to.z) + p.circle * 0.75f / std::max(ring, 1.f) * (d > ring + 0.6f ? 0.2f : 1.f);
    p.goal = pp + vec3(std::sin(ang), 0, std::cos(ang)) * ring + room * 1.3f; p.goal.y = p.pos.y; p.copMove = d > 3.4f ? 1 : 2;
    if (d < 1.25f) p.drive = -to * 0.9f; // and out of reach
    p.drive += room * 0.5f;
}

// One of theirs has arrived.
void Game::foeLands(Ped& p, float d) {
    auto& m = melee; const int k = p.pose.strike; const vec3 pp = playerTargetPos(), dir = unit(pp - p.pos, vec3(0, 0, 1)), front(std::sin(player.yaw), 0, std::cos(player.yaw));
    if (d > STAND[k] + 0.45f || wastedTimer >= 0 || bustedTimer >= 0 || std::fabs(pp.y - p.pos.y) > 1.f || !coverSight(p.pos + vec3(0, 1.2f, 0), pp + vec3(0, 1.2f, 0))) return;
    const float side = k == ST_JAB || k == ST_BODY ? (aiRng.chance(0.5f) ? 1.f : -1.f) : p.pose.strikeArm ? -1.f : 1.f;
    const bool bare = arsenal.current == W_FIST || gunAway;
    if (bare && canBrawl() && input->a.aim && !player.pose.striking() && fists.block(-glm::dot(dir, front))) {
        const bool clean = fists.counter > 0; player.pose.hit = 0.2f; p.pose.hitch = 0.05f; m.hot = 5.f;
        if (clean) { p.stun = 0.75f; p.fireTimer = std::max(p.fireTimer, 1.4f); p.combo = 0; m.turn = 0; p.pose.strike = ST_NONE; peds.stagger(p, -dir * 0.7f); if (m.taught < 3) { m.taught++; showToast(std::string("Opening: ") + buttonName("fire"), 0.8f); } }
        else { hurtPlayer(k == ST_KICK ? 3.f : 1.5f, dir * 0.35f); m.knock = 0.12f; m.back = dir * 0.7f; }
        input->rumble(0.2f, 0.1f, 80); if (audioOk) audio.play(Sfx::Bump, pp + vec3(0, 1.3f, 0), 0.5f, 1.3f);
        return;
    }
    if (audioOk) audio.play(Sfx::Punch, pp + vec3(0, 1.4f, 0), k == ST_JAB ? 0.6f : 0.85f, aimedHigh(k) ? 1.05f : 0.85f);
    p.pose.hitch = 0.05f; hurtPlayer(TAKEN[k] * aiRng.range(0.85f, 1.15f), dir * 2.f); if (wastedTimer >= 0) return;
    if (canBrawl()) {
        const bool through = player.pose.striking() && player.pose.strikeT > strikeShape(player.pose.strike).hit * 0.75f; // too late to stop his
        if (!through) { player.pose.reelFrom(k, side); m.step = 0; m.held = 0; m.stun = k == ST_JAB ? 0.18f : k == ST_KICK || k == ST_BODY ? 0.55f : 0.40f; }
        m.knock = k == ST_JAB ? 0.10f : 0.22f; m.back = dir * (k == ST_KICK || k == ST_SHOVE ? 2.4f : 1.2f); m.hot = 5.f; shake = std::max(shake, k == ST_JAB ? 0.12f : 0.25f);
    }
    if (trace()) LOGI("melee %.2f: %u's %d lands, player at %.0f", gameTime, p.id, k, playerHealth);
}

// Somebody on the ground who is not going to mind.
void Game::updateLoot(float dt) {
    auto& m = melee; Actions& a = input->a; const vec3 pos = player.position();
    if (m.loot >= 0) {
        Ped* p = peds.find(m.body); const bool quit = !p || !canBrawl() || glm::length(a.move) > 0.6f || a.aim || a.firePressed; const vec3 at = p ? (p->rag ? p->body[1] : p->pos) : pos;
        m.loot += dt; const float k = smoothstepf(0.f, 0.35f, m.loot) * (1 - smoothstepf(1.25f, 1.6f, m.loot));
        player.pose.crouch += (0.95f * k - player.pose.crouch) * expDecay(10.f, dt);
        const vec3 w = glm::angleAxis(-player.yaw, vec3(0, 1, 0)) * (at - pos); for (int i = 0; i < 2; i++) { player.pose.reach[i] = vec3((i ? -0.08f : 0.08f) + clampf(w.x, -0.3f, 0.3f), 0.26f + 0.05f * std::sin(m.loot * 13.f + i * 2.f), clampf(w.z, 0.35f, 0.75f)); player.pose.reachK[i] = k; }
        player.yaw += clampf(wrapAngle(std::atan2(at.x - pos.x, at.z - pos.z) - player.yaw) * expDecay(8.f, dt), -6.f * dt, 6.f * dt); player.drive = vec2(0); player.driven = 1;
        if (p && p->hasCash && m.loot > 1.05f && !quit) { p->hasCash = false; const int n = aiRng.irange(8, 85); money += n; showToast("+$" + std::to_string(n), 1.8f); if (audioOk) audio.playUI(Sfx::Cash); reportCrime(6.f, 1, pos, true); }
        if (quit || m.loot > 1.6f) { m.loot = -1; player.pose.reachK[0] = player.pose.reachK[1] = 0; player.pose.crouch = 0; }
        return;
    }
    if (!canBrawl() || a.aim || player.pose.striking() || inFight() || talk.who) return;
    Ped* best = nullptr; float bd = 1.35f; for (auto& p : peds.peds) if (p.state == Ped::Down && p.out && p.hasCash && p.rag) if (const float d = flat(p.body[1] - pos); d < bd && std::fabs(p.body[1].y - pos.y) < 1.f) { bd = d; best = &p; }
    if (!best) return;
    offer("Go through their pockets", nullptr);
    if (a.choiceA) { a.choiceA = false; m.loot = 0; m.body = best->id; }
}
