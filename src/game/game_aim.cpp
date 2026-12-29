// Aim assist for controller and touch: raising the gun brings the view onto whoever is the threat, or whoever is nearly in the
// sights already, and keeps it there while they move. The stick moves the aim about on the body, up to the head; a flick
// sideways goes to the next one. The mouse is left alone.
#include "game/game.h"
#include "game/pace.h"
#include "core/settings.h"
#include <cstdlib>

static vec3 bodyOf(const Ped& p) { return p.pos + vec3(0, (1.22f - 0.50f * p.pose.crouch) * p.scale, 0); }

bool Game::isThreat(const Ped& p) const { return p.hostile || p.gang || (p.cop && wantedStars > 0); }

// side: 0 whoever is nearest the middle of the view, otherwise the next one round that way (+1 left, -1 right).
uint32_t Game::pickTarget(float side, bool threatsAhead) {
    const vec3 eye = player.position() + vec3(0, 1.5f, 0);
    const float range = std::min(arsenal.def().range * 0.75f, 60.f);
    uint32_t best = 0; float least = 1e9f;
    for (auto& p : peds.peds) {
        if (!p.alive() || p.state == Ped::Down || p.id == aimLock.id || (p.transfer.remaining > 0.25f && !p.transfer.entering)) continue; // still climbing out: let them get up first
        const vec3 at = bodyOf(p), to = at - vec3(cam.pos); const float far_ = glm::length(at - eye);
        if (far_ > range || far_ < 0.5f) continue;
        const float off = wrapAngle(std::atan2(to.x, to.z) - camYaw), high = std::atan2(to.y, glm::length(vec2(to.x, to.z))) - camPitch;
        const bool threat = isThreat(p);
        if (threatsAhead && (!threat || std::fabs(off) > 0.22f || std::fabs(high) > 0.25f)) continue;
        float cost;
        if (side != 0) { if (off * side < 0.04f || std::fabs(off) > (threat ? 0.80f : 0.35f) || std::fabs(high) > 0.45f) continue; cost = std::fabs(off) + far_ * 0.006f - (threat ? 0.35f : 0.f); }
        else {
            const float near_ = 0.9f / std::max(far_, 1.f); // somebody close by fills more of the view
            if (std::fabs(off) > (threat ? 0.45f : 0.08f) + std::min(near_ * 0.4f, 0.14f) || std::fabs(high) > (threat ? 0.45f : 0.16f)) continue;
            cost = std::fabs(off) + 0.5f * std::fabs(high) + far_ * 0.010f - (threat ? 0.7f : 0.f);
        }
        if (cost >= least || !lineOfSight(eye, at)) continue;
        least = cost; best = p.id;
    }
    return best;
}

bool Game::steerAim(float dt) {
    static const char* test = getenv("BK_LOCK"); // debug: people ahead to either side, the gun comes up after this many seconds
    AimLock& A = aimLock; Actions a = input->a;
    if (test) { const float t = (float)gameTime - (float)atof(test); if (t > 1.6f && t < 1.75f) a.lookStick = vec2(1, 0); else if (t > 2.6f && t < 2.75f) a.lookStick = vec2(-1, 0); else if (t > 3.2f && t < 3.6f) a.lookStick = vec2(0, -0.5f); } // a flick right, one left, then up to the head
    const bool gun = arsenal.current >= W_PISTOL && arsenal.current <= W_RIFLE;
    if (current || rearView || swim.active || tumble.down || !gun || !aimingNow() || g_settings.aimAssist == 0 || (input->lastDevice == InputDevice::KeyboardMouse && !test)) { A = {}; return false; }
    A.held += dt; A.letGo = std::max(0.f, A.letGo - dt);
    Ped* p = A.id ? peds.find(A.id) : nullptr;
    if (A.id && (!p || !p->alive() || p->state == Ped::Down)) { // done with that one: the view stays where the shot landed (GPT)
        A = {}; A.held = 1.f; A.letGo = 0.9f; return false;
    } else if (!A.id && A.letGo <= 0) { A.id = pickTarget(0, A.held > 0.30f); A.age = 0; p = A.id ? peds.find(A.id) : nullptr; } // later on, only a threat who comes into the sights
    if (!p) return false;
    A.age += dt;
    if (g_settings.aimAssist == 1 && A.age > 0.55f) return false; // light: only brought onto them
    const vec3 body = bodyOf(*p), eye = player.position() + vec3(0, 1.5f, 0); const float far_ = glm::length(body - eye);
    A.hidden = lineOfSight(eye, body) || lineOfSight(eye, body + vec3(0, 0.40f, 0)) ? 0.f : A.hidden + dt;
    if (A.hidden > 0.45f || far_ > arsenal.def().range) { A = {}; A.held = 1.f; return false; }
    if (A.hidden > 0) { A.turning = A.going = vec2(0); A.last = 0; return false; } // never dragged along behind a wall (GPT)
    // the look stick or a dragging thumb: about the body, or away to the next
    const float push = std::max(1.f, far_ * 0.35f);
    const vec2 look = a.lookStick * (2.6f * dt) + a.lookDelta * push;
    if (std::fabs(a.lookStick.x) < 0.35f) A.flicked = false;
    float side = 0;
    if (!A.flicked && std::fabs(a.lookStick.x) > 0.80f) { side = a.lookStick.x > 0 ? -1.f : 1.f; A.flicked = true; }
    A.nudge -= look; A.nudge.y = clampf(A.nudge.y, -0.55f, 0.37f);
    if (std::fabs(A.nudge.x) > 0.75f) side = A.nudge.x > 0 ? 1.f : -1.f;
    if (glm::length(a.lookStick) < 0.1f && glm::length(a.lookDelta) < 1e-4f) A.nudge.x *= std::exp(-4.f * dt);
    if (side != 0) {
        if (const uint32_t next = pickTarget(side)) { A.id = next; A.age = A.hidden = 0; A.nudge = vec2(0); p = peds.find(next); }
        else if (std::fabs(A.nudge.x) > 0.75f) { A.id = 0; A.letGo = 1.2f; return false; } // nobody there: let go
    }
    if (!p) return false;
    const vec3 to = bodyOf(*p) + vec3(0, A.nudge.y, 0) - vec3(cam.pos);
    const float flat = glm::length(vec2(to.x, to.z)), was = camYaw;
    const float yaw = std::atan2(to.x, to.z) + std::atan2(A.nudge.x, std::max(flat, 1.f)), pitch = std::atan2(to.y, flat); // the kick of the gun is not fought
    // The view is swung round like something with weight: it gathers way, eases onto them, and from then on goes along at their speed.
    const vec2 at(yaw, pitch); const bool fresh = A.last != A.id;
    if (fresh) { A.last = A.id; A.was = at; A.going = vec2(0); A.age = 0; if (glm::length(A.turning) < 1e-4f) A.turning = vec2(0); }
    const vec2 moved = vec2(wrapAngle(at.x - A.was.x), at.y - A.was.y) / std::max(dt, 1e-4f); A.was = at;
    A.going += (glm::clamp(moved, vec2(-1.6f), vec2(1.6f)) - A.going) * expDecay(9.f, dt);
    const float w = lerpf(7.5f, 12.f, smoothstepf(0.25f, 0.9f, A.age)); const vec2 rec(arsenal.recoil.yaw.offset, arsenal.recoil.pitch.offset);
    vec2 err(wrapAngle(camYaw - rec.x - yaw), camPitch - rec.y - pitch), rel = A.turning - A.going, keep = err;
    pace::ease(err.x, rel.x, 0.f, w, dt); pace::ease(err.y, rel.y, 0.f, w, dt);
    vec2 step = err - keep + A.going * dt; const float most = 2.6f * dt; if (float l = glm::length(step); l > most) { step *= most / l; rel = step / std::max(dt, 1e-4f) - A.going; }
    A.turning = rel + A.going;
    camYaw = wrapAngle(camYaw + step.x); camPitch += step.y;
    (void)was; if (test) if (static float say = 0; (say += dt) > 0.25f) { say = 0; LOGI("lock %u at %.2f,%.2f going %.2f,%.2f far %.1f turning %.4f in %.4f off %.3f %.3f recoil %.3f nudge %.2f %.2f health %.0f", A.id, p->pos.x, p->pos.z, p->vel.x, p->vel.z, far_, wrapAngle(yaw - was), dt, wrapAngle(yaw - camYaw), pitch - camPitch, arsenal.recoil.yaw.offset, A.nudge.x, A.nudge.y, p->health); }
    return true;
}
