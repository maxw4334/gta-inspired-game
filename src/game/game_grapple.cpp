// An officer gets hold of the player. A tackle that lands puts them on the ground under him: mash a button and they throw
// him off, give up and the cuffs go on. Being caught standing still takes a moment too, with a bar to show it.
#include "game/game.h"
#include "render/ui.h"
#include <algorithm>
#include <cmath>

// Whether the lunge really gets there: close, level, and nothing solid in between.
bool Game::tackleLands(const Ped& c) {
    const vec3 pp = player.position(), to = pp - c.pos;
    if (glm::length(vec2(to.x, to.z)) > 0.95f || std::fabs(to.y) > 0.9f) return false;
    const vec3 a = c.pos + vec3(0, 0.6f, 0), d = pp + vec3(0, 0.6f, 0) - a;
    const float l = glm::length(d);
    return l < 0.1f || !physics.castRay(a, d / l, l, true).hit;
}

void Game::startGrapple(Ped& c) {
    if (cover.on) leaveCover();
    const int before = grapple.count;
    grapple = Grapple{}; grapple.on = true; grapple.cop = c.id; grapple.count = before + 1;
    const vec3 way(c.vel.x, 0, c.vel.z);
    player.yaw = glm::length(way) > 0.5f ? std::atan2(way.x, way.z) : c.yaw;
    player.velocity = vec3(0);
    bustTimer = 0;
    input->rumble(0.8f, 0.6f, 250);
    if (audioOk) audio.play(Sfx::Fall, player.position(), 1.4f);
}

// The officer who has them: down on a knee beside them, hands on their back.
void Game::holdDown(Ped& c, float dt) {
    const vec3 s(std::cos(player.yaw), 0, -std::sin(player.yaw)), f(std::sin(player.yaw), 0, std::cos(player.yaw));
    const vec3 at = player.position() + s * 0.62f + f * 0.75f;
    const bool lunging = c.diveT >= 0 && grapple.t < 0.3f && grapple.on;
    if (!lunging) { c.diveT = -1; c.dive += (0.f - c.dive) * expDecay(7.f, dt); }
    c.vel = vec3(0); c.goal = c.pos; c.copMove = 0; c.aiming = false; c.tactic = TacNone; c.path.clear();
    c.crouch = 1;
    c.pos += (vec3(at.x, c.pos.y, at.z) - c.pos) * expDecay(6.f, dt);
    c.yaw += wrapAngle(std::atan2(-s.x, -s.z) - c.yaw) * expDecay(8.f, dt);
    c.weapon = W_FIST; // put away: he needs both hands
    const float work = grapple.on ? 0.05f * std::sin((float)gameTime * 11.f) : 0.02f * std::sin((float)gameTime * 5.f);
    c.pose.reach[0] = vec3(0.13f, 0.34f + work, 0.58f); c.pose.reach[1] = vec3(-0.13f, 0.34f - work, 0.58f);
    for (float& k : c.pose.reachK) k += (1.f - k) * expDecay(6.f, dt);
}

void Game::letGo() {
    if (Ped* c = grapple.cop ? peds.find(grapple.cop) : nullptr) { c->pose.reachK[0] = c->pose.reachK[1] = 0; c->crouch = 0; c->weapon = W_PISTOL; }
    grapple.cop = 0; grapple.on = false;
}

void Game::updateGrapple(float dt) {
    Actions& a = input->a;
    if (current && mission.active) { retry.car = current->def.id; retry.color = current->paint; } // what a second try starts in
    grapple.grace -= dt;
    grapple.onFoot = current ? 0.f : grapple.onFoot + dt;
    if (wantedStars == 0 && !grapple.on) grapple.count = 0;
    const bool held = grapple.on || (bustedTimer >= 0 && bustTackled);
    grapple.down += ((held ? 1.f : 0.f) - grapple.down) * expDecay(held ? 14.f : 4.5f, dt);
    if (!held && grapple.down < 0.01f) grapple.down = 0;
    if (bustedTimer < 0 && !grapple.on && grapple.cop) letGo();
    Ped* c = grapple.cop ? peds.find(grapple.cop) : nullptr;
    if (c && held) holdDown(*c, dt);
    if (!grapple.on) return;
    if (current || wastedTimer >= 0 || bustedTimer >= 0) { letGo(); return; }
    if (!c || !c->alive() || c->state != Ped::Police || wantedStars == 0) { letGo(); grapple.grace = 2.f; return; }
    grapple.t += dt;
    static const char* mash = getenv("BK_MASH"); // debug: presses a second
    bool press = a.jumpPressed || a.enterExitPressed || a.firePressed || a.coverPressed || a.confirm;
    if (mash) press = std::fmod(grapple.t, 1.f / std::max(0.1f, (float)atof(mash))) < dt;
    if (press) { grapple.meter += 0.09f; grapple.kick = 1.f; input->rumble(0.25f, 0.3f, 60); }
    grapple.kick *= std::exp(-7.f * dt);
    int more = 0; // the others lend a hand
    for (auto& p : peds.peds) if (p.cop && p.id != grapple.cop && p.state == Ped::Police && glm::length(p.pos - player.position()) < 2.5f) more++;
    if (grapple.t > 0.35f) grapple.meter -= dt * (0.2f + 0.08f * std::min(more, 2) + 0.05f * std::min(grapple.count - 1, 3));
    a.move = vec2(0); a.sprint = a.fire = a.aim = false;
    a.jumpPressed = a.enterExitPressed = a.firePressed = a.coverPressed = a.reloadPressed = a.weaponNext = a.weaponPrev = false; a.weaponSlot = -1;
    if (grapple.meter >= 1.f) {
        const vec3 s(std::cos(player.yaw), 0, -std::sin(player.yaw));
        const uint32_t id = grapple.cop;
        letGo();
        if (Ped* o = peds.find(id)) { o->tackleCooldown = 6.f; peds.topple(*o, s * 3.2f + vec3(0, 1.2f, 0)); }
        for (auto& p : peds.peds) if (p.cop) p.tackleCooldown = std::max(p.tackleCooldown, 3.f);
        grapple.grace = 3.f;
        LOGI("Broke free after %.1f s", grapple.t);
        if (audioOk) audio.play(Sfx::Fall, player.position(), 0.9f, 1.15f);
    } else if (grapple.meter <= 0 || grapple.t > 7.f) {
        LOGI("Held down after %.1f s", grapple.t);
        grapple.on = false; // the officer stays: cuffs
        bustedTimer = 4.f; bustTackled = true; bustTimer = 0;
        if (audioOk) audio.playUI(Sfx::Handbrake, 1.f, 1.35f);
    }
}

// Face down and fighting it: how the player's body lies while held, and on the way up again.
mat4 Game::grappleRoot(vec3 p) const {
    const float k = smoothstepf(0.f, 1.f, grapple.down), w = grapple.on ? 0.05f + 0.16f * grapple.kick : 0.f;
    const float t = (float)gameTime;
    return glm::translate(mat4(1.f), p + vec3(0, 0.14f * k, 0)) * glm::rotate(mat4(1.f), player.yaw + w * std::sin(t * 9.f), vec3(0, 1, 0))
         * glm::rotate(mat4(1.f), PI * 0.5f * k, vec3(1, 0, 0)) * glm::rotate(mat4(1.f), w * 1.6f * std::sin(t * 13.f), vec3(0, 1, 0));
}

void Game::drawGrapple(float W, float H, float s) {
    const bool cuffing = !grapple.on && bustTimer > 0.12f && bustedTimer < 0;
    if (!grapple.on && !cuffing) return;
    const float bw = 380 * s, x = W * 0.5f - bw * 0.5f, y = H * 0.74f;
    const bool touch = input->lastDevice == InputDevice::Touch;
    std::string t = grapple.on ? (touch ? std::string("Tap JUMP over and over to break free") : std::string("Hammer ") + buttonName("jump") + " to break free")
                               : current ? "They are pulling you out - drive!" : "Being arrested - move!";
    const float k = grapple.on ? saturate(grapple.meter) : saturate(bustTimer / bustLimit());
    const vec4 col = grapple.on ? vec4(0.35f, 0.9f, 0.45f, 1) : vec4(0.35f, 0.6f, 1.f, 1);
    const float tw = ui::textWidth(t.c_str(), 24 * s);
    ui::rect(W * 0.5f - std::max(tw, bw) * 0.5f - 18 * s, y - 14 * s, std::max(tw, bw) + 36 * s, 78 * s, vec4(0, 0, 0, 0.6f));
    ui::text(W * 0.5f, y, t.c_str(), 24 * s, vec4(1), 1);
    ui::rect(x, y + 40 * s, bw, 14 * s, vec4(1, 1, 1, 0.18f));
    ui::rect(x, y + 40 * s, bw * k, 14 * s, col);
}
