// The camera while the car drives itself: one picture after another, as a film crew would take them.
//   Hero        low behind a rear corner                      Crane     high over the road, coming round and down
//   Windscreen  through the glass at the driver, 3-4 s only   Shoulder  from the back seat, over the driver's shoulder
//   Flank       along the side, past the front wheel          Wide      high three-quarter view from further off: for standing still
//   Kerb        beside the road ahead, the car goes by
// Which comes next depends on the speed. Nothing is bolted to the car: every picture drifts round it, trails its
// movements a little, trembles with the speed and breathes in and out. Tap for the next angle, V for the usual view.
#include "game/game.h"
#include "core/settings.h"
#include "render/ui.h"
#include <cstring>

namespace {
// slow, smooth and never quite repeating
float wander(float t, float seed) { return 0.5f * std::sin(t * 0.83f + seed) + 0.3f * std::sin(t * 1.71f + seed * 2.3f) + 0.2f * std::sin(t * 3.07f + seed * 4.1f); }
}

void Game::updateCine(float dt) {
    auto& c = cine; Actions& a = input->a; const bool driving = traffic.autoDrive.active && current && !garage.open && !showMap;
    if (driving && !c.driving) { c = {}; c.driving = c.on = true; c.lastVel = current->velocity(); c.pace = current->speed(); }
    if (!driving) c.driving = false;
    bool next = false;
    if (driving) {
        const bool touch = input->lastDevice == InputDevice::Touch;
        next = a.cineNext || (touch && a.cameraPressed);
        if (next) {
            a.cameraPressed = a.lookBehind = false; c.away = 0;
            if (!c.on) { c.on = true; next = false; }
            else if (touch && c.manual && c.shot == Cine::Wide) { c.on = c.manual = false; next = false; } // no key to spare there: the usual view is one of the angles
        } else if (a.cameraPressed) { c.on = !c.on; a.cameraPressed = false; c.away = 0; }
        if (glm::length(a.lookDelta) > 0.004f || glm::length(a.lookStick) > 0.15f || (a.lookBehind && input->lastDevice == InputDevice::Gamepad)) c.away = 4.f; else c.away -= dt; // looking around: the usual view for a while
        const vec3 v = current->velocity(), acc = (v - c.lastVel) / std::max(dt, 1e-3f); c.lastVel = v;
        const vec3 trail = glm::clamp(-acc * 0.045f, vec3(-0.32f), vec3(0.32f)); // held by hands, not by bolts
        c.lag += (trail - c.lag) * expDecay(2.6f, dt); c.pace += (current->speed() - c.pace) * expDecay(1.1f, dt);
    }
    const bool show = driving && c.on && c.away <= 0;
    if (show && !c.showing) { c.shot = -1; c.left = 0; c.manual = false; }
    c.showing = show; c.clock += dt; c.age += dt; c.left -= dt;
    c.bars += ((show && g_settings.cineBars ? 1.f : 0.f) - c.bars) * expDecay(5.f, dt); if (c.bars < 0.004f) c.bars = 0;
    if (!show) return;
    // standing at a light the view goes up and out, and comes back once under way
    const float now = current->speed(); const bool was = c.slow;
    if (c.slow ? c.pace > 6.5f && now > 6.f : c.pace < 4.2f && now < 4.5f) c.slow = !c.slow;
    if (c.slow != was && !(c.manual && c.left > 0)) c.left = c.slow || c.age > 2.5f ? 0.f : 2.5f - c.age;
    if (next) { // the next one that can be had from here
        int s = c.shot < 0 ? Cine::Hero : c.shot;
        for (int i = 0; i < Cine::SHOTS; i++) { s = (s + 1) % Cine::SHOTS; if (cineBegin(s)) { c.manual = true; c.left = std::max(c.left, 14.f); break; } }
    }
}

// How often each is chosen, going by the speed and where the car is.
float Game::cineShare(int shot) const {
    const bool under = world.gantryNear(current->position(), current->forward(), 22.f, 60.f + cine.pace * 2.5f); // no view from above with a sign coming that would go through the picture
    const float v = cine.pace; const bool whole = current->condition() > 0.8f; // a crumpled bonnet stands in the way
    if (cine.slow) return shot == Cine::Wide ? (under ? 0.05f : 1.f) : shot == Cine::Hero && under ? 1.f : shot == Cine::Crane && !inTunnel && !under ? 0.35f : inTunnel && shot == Cine::Hero ? 1.f : 0.f;
    switch (shot) {
    case Cine::Hero: return 2.4f;
    case Cine::Windscreen: return whole && v > 8.f ? 0.7f : 0.f;
    case Cine::Flank: return 0.7f;
    case Cine::Kerb: return v > 7.f ? 3.2f : 0.f;
    case Cine::Crane: return inTunnel || under ? 0.f : 2.4f;
    case Cine::Shoulder: return 0.8f;
    default: return inTunnel || under ? 0.f : v < 9.f ? 1.2f : 0.35f;
    }
}

bool Game::cineBegin(int shot) {
    auto& c = cine; const vec3 at = current->interpPosition(alpha), fwd = current->forward(); const vec3 flat = glm::normalize(vec3(fwd.x, 0, fwd.z)), right(-flat.z, 0, flat.x);
    const float spd = current->speed(), hw = current->def.size.x * 0.5f;
    vec3 spot(0);
    if (shot == Cine::Windscreen && current->condition() < 0.8f) return false;
    if ((shot == Cine::Crane || shot == Cine::Wide) && inTunnel) return false;
    if (shot == Cine::Kerb) { // beside the road ahead, on the pavement side
        if (spd < 5.f) return false;
        spot = at + flat * (14.f + spd * 1.9f) + right * (hw + aiRng.range(3.0f, 4.4f));
        const RayHit g = physics.castRay(spot + vec3(0, 4, 0), vec3(0, -1, 0), 12.f, true); spot.y = (g.hit ? g.point.y : at.y - 0.6f) + aiRng.range(0.55f, 1.5f);
        const vec3 d = at + vec3(0, 0.4f, 0) - spot; const float l = glm::length(d);
        if (physics.castRay(spot, d / l, l, true).hit) return false;
    }
    c.last = c.shot; c.shot = shot; c.spot = spot; c.side = -c.side; c.age = c.hidden = c.crowd = 0; c.seed = aiRng.range(0.f, 40.f); c.manual = false;
    c.left = shot == Cine::Windscreen ? aiRng.range(3.f, 4.f) : shot == Cine::Kerb ? 12.f : shot == Cine::Wide ? 11.f : shot == Cine::Shoulder ? aiRng.range(4.5f, 6.f) : aiRng.range(6.f, 8.5f);
    return true;
}

// Where the picture is taken from. False if the usual camera is to be used.
bool Game::cineCamera(vec3& want, vec3& f, float& fov) {
    auto& c = cine; if (!c.showing || !current) return false;
    const mat4 m = current->bodyMatrix(alpha); const quat q0 = current->interpRotation(alpha); const vec3 at = current->interpPosition(alpha), fwd = q0 * vec3(0, 0, 1);
    const float hw = current->def.size.x * 0.5f, hl = current->def.size.z * 0.5f, spd = current->speed();
    if (c.shot == Cine::Kerb && ((glm::length(at - c.spot) > 46.f && glm::dot(at - c.spot, fwd) > 0) || c.hidden > 0.6f)) c.left = 0;
    if ((c.shot == Cine::Crane || c.shot == Cine::Wide) && !c.manual && c.age > 1.2f && world.gantryNear(at, fwd, 20.f, 14.f + spd * 1.2f)) c.left = 0; // down from there before the sign
    if (c.left <= 0 || c.shot < 0) {
        bool ok = false; static const char* only = getenv("BK_CINE"); // debug: these pictures and no others, in this order: digits
        if (only) { const int s = only[(size_t)(++c.tries) % std::strlen(only)] - '0'; ok = cineBegin(std::clamp(s, 0, Cine::SHOTS - 1)); if (ok) LOGI("cine: %d at %.1f m/s", s, spd); }
        for (int tries = 0; tries < 6 && !ok; tries++) {
            float all = 0, share[Cine::SHOTS]; for (int i = 0; i < Cine::SHOTS; i++) all += share[i] = i == c.shot && !c.slow ? 0.f : cineShare(i) * (i == c.last ? 0.4f : 1.f);
            float r = aiRng.f() * all; int s = Cine::Hero; for (int i = 0; i < Cine::SHOTS; i++) if (share[i] > 0) { s = i; if ((r -= share[i]) <= 0) break; }
            ok = cineBegin(s);
        }
        if (!ok) cineBegin(Cine::Hero);
    }
    auto body = [&](vec3 p) { return vec3(m * vec4(p, 1)); };
    // out of the car's own pitch and roll: round it on the level, at so many degrees from its nose, so far off and so high
    const vec3 flat = glm::normalize(vec3(fwd.x, 0, fwd.z) + vec3(1e-5f, 0, 0)), right(-flat.z, 0, flat.x); const float road_ = at.y - current->def.size.y * 0.5f;
    auto round_ = [&](float deg, float far_, float up) { const float a = glm::radians(deg); return vec3(at.x, road_ + up, at.z) + (flat * std::cos(a) + right * std::sin(a)) * far_; };
    const float t = c.age, sx = c.side, quick = saturate(spd / 30.f), grow = 1.f - std::exp(-t * 0.35f); const vec3 eye = current->def.eye; vec3 look; bool inside = false, fixed_ = false;
    switch (c.shot) {
    case Cine::Hero: want = round_(sx * (152.f - 2.6f * t), hl + 3.1f + 0.5f * grow, 0.72f + 0.10f * t * 0.5f); look = at + flat * (hl * 0.7f) + vec3(0, 0.05f, 0); fov = 0.90f; break;
    case Cine::Windscreen: want = body(eye + vec3(-eye.x * (0.45f - 0.10f * t), 0.16f, 1.75f)); look = body(eye + vec3(-eye.x * 0.25f, -0.12f, 0)); fov = 0.86f; inside = true; break;
    case Cine::Flank: want = body(vec3(-sx * (hw + 1.15f + 0.05f * t), -current->def.size.y * 0.5f + 0.80f + 0.03f * t, -hl * 0.45f)); look = body(vec3(-sx * hw * 0.92f, -current->def.size.y * 0.5f + 0.70f, hl + 2.6f)); fov = 0.96f; break;
    case Cine::Kerb: want = c.spot + vec3(0, 0.05f * t, 0); look = at + vec3(0, 0.2f, 0) + flat * 0.4f; fov = clampf(2.f * std::atan(3.8f / std::max(glm::length(at - want), 1.f)), 0.30f, 0.98f); fixed_ = true; break;
    case Cine::Crane: want = round_(sx * (168.f - 5.5f * t), 15.f - 0.35f * t, 11.5f - 0.55f * t); look = at + flat * (7.f + 8.f * quick); fov = 0.88f; break;
    case Cine::Shoulder: want = body(eye + vec3(-eye.x * 1.25f, 0.07f, -0.62f)); look = body(eye + vec3(-eye.x * 0.55f, -0.16f, 2.2f)); fov = 1.04f; inside = true; break;
    default: want = round_(sx * (38.f + 2.4f * t), 11.5f + 0.25f * t, 6.4f + 0.12f * t); look = at + vec3(0, 0.1f, 0); fov = 0.76f; break;
    }
    // hands, wind and road
    const float shake_ = (inside ? 0.006f : 0.030f) * (0.35f + 1.3f * quick), k = c.clock; const vec3 up(0, 1, 0);
    const vec3 sway = right * (wander(k, c.seed) * shake_ * 2.f) + up * (wander(k * 1.13f, c.seed + 9.f) * shake_) + right * (std::sin(k * 17.f) * shake_ * 0.10f * quick) + up * (std::sin(k * 23.f + 1.f) * shake_ * 0.14f * quick);
    if (!fixed_) want += c.lag * (inside ? 0.10f : c.shot == Cine::Crane || c.shot == Cine::Wide ? 1.8f : 1.f);
    want += sway; look += (right * wander(k * 0.7f, c.seed + 21.f) + up * (0.6f * wander(k * 0.6f, c.seed + 33.f))) * (inside ? 0.02f : 0.10f);
    fov *= 1.f + 0.022f * std::sin(k * 0.62f + c.seed) + (inside || fixed_ ? 0.f : 0.07f * quick) - 0.035f * grow;
    // nothing solid between the lens and the car
    if (!inside) {
        const vec3 mid = at + vec3(0, 0.6f, 0), from = fixed_ ? want : mid, d = (fixed_ ? mid : want) - from; const float l = glm::length(d);
        const RayHit h = physics.castRay(from, d / l, l, true);
        if (fixed_) c.hidden = h.hit ? c.hidden + frameDt : 0;
        else if (h.hit && h.fraction * l < l - 0.05f) {
            want = from + d * std::max(0.25f, h.fraction - 0.12f / l);
            c.hidden = h.fraction < 0.62f ? c.hidden + frameDt : std::max(0.f, c.hidden - frameDt); if (c.hidden > 0.5f && !(c.slow && c.age < 2.f)) c.left = std::min(c.left, 0.f);
        }
        // A pole is thinner than a ray is likely to find, and is seen from inside all the same: in front of it, and soon another view
        if (const float k = fixed_ ? 2.f : world.poleAcross(mid, want + glm::normalize(want - mid) * 0.5f, 0.55f); k < 1.5f) { const float whole = glm::length(want - mid) + 0.5f; want = mid + glm::normalize(want - mid) * std::max(k * whole - 0.75f, hl + 0.9f); if ((c.pole += frameDt) > 0.25f && c.age > 0.6f) c.left = std::min(c.left, 0.f); } else c.pole = 0;
        const RayHit g = physics.castRay(want + vec3(0, 1.f, 0), vec3(0, -1, 0), 1.35f, true); if (g.hit && want.y < g.point.y + 0.35f) want.y = g.point.y + 0.35f; // nor under the road
    }
    bool crowded = false;
    for (auto& e : vehicles) if (e.v.get() != current) { // traffic in the lens: on to the next view
        const vec3 q = glm::conjugate(e.v->rotation()) * (want - e.v->position()), s = e.v->def.size * 0.5f + vec3(0.6f);
        if (std::fabs(q.x) < s.x && std::fabs(q.y) < s.y && std::fabs(q.z) < s.z) { c.left = 0; break; }
        if (inside) continue;
        // and one that fills the picture: across the line to our car, or so near and so far into view that it is all there is
        const vec3 o = e.v->position() - want, along = glm::normalize(at - want); const float r = glm::length(vec2(e.v->def.size.x, e.v->def.size.z)) * 0.5f, ahead = glm::dot(o, along), dist = glm::length(at - want);
        const bool between = ahead > 0 && ahead < dist - hl * 0.5f && glm::length(o - along * ahead) < e.v->def.size.x * 0.5f + 0.5f;
        const bool looms = !fixed_ && glm::dot(o, glm::normalize(look - want)) > 0 && glm::length(o) < r + 1.4f;
        crowded |= between || looms;
    }
    c.crowd = crowded ? c.crowd + frameDt : 0; if (c.crowd > 0.35f && c.age > 1.4f && !(c.slow && c.shot == Cine::Wide)) { c.left = 0; c.crowd = 0; }
    f = glm::normalize(look - want); return true;
}

// Black above and below, down to the 2.35 : 1 of a cinema screen. A phone is nearly that wide already.
void Game::drawCineBars(float W, float H) {
    if (cine.bars <= 0) return;
    const float h = std::max(0.f, (H - W / 2.35f) * 0.5f) * cine.bars; if (h < 1.f) return;
    ui::rect(0, 0, W, h, vec4(0, 0, 0, 1)); ui::rect(0, H - h, W, h, vec4(0, 0, 0, 1));
}
