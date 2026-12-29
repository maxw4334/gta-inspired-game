// Taking cover: RB, Q or the COVER button runs to the nearest wall, corner, doorway, low wall or car and gets behind it.
// Along it with the stick; aiming or firing leans out round the edge or comes up over the top, letting go ducks back.
#include "game/game.h"
#include <algorithm>

namespace { constexpr float OFF = 0.44f; } // from the wall to the middle of the body

// What stands in this direction, as cover. from: at the feet.
bool Game::probeCover(vec3 from, vec3 dir, float range, CoverHit& out) {
    auto ray = [&](float y, float d) {
        RayHit h = physics.castRay(from + vec3(0, y, 0), dir, d, false, player.innerBody());
        if (h.hit && physics.bodies().GetMotionType(h.body) != JPH::EMotionType::Static && !vehicleForBody(h.body)) h.hit = false; // people are no cover
        return h;
    };
    RayHit h = ray(0.55f, range);
    if (!h.hit || std::fabs(h.normal.y) > 0.5f) return false;
    out.car = vehicleForBody(h.body);
    if (out.car && (out.car->speed() > 1.5f || out.car->burnTimer >= 0)) return false;
    out.dist = h.fraction * range; out.point = h.point;
    vec3 n(h.normal.x, 0, h.normal.z); out.n = glm::normalize(n);
    if (out.car) { // the bodywork curves away everywhere: go by the box it fits in
        vec3 l = glm::conjugate(out.car->rotation()) * out.n;
        l = std::fabs(l.x) > std::fabs(l.z) ? vec3(l.x > 0 ? 1.f : -1.f, 0, 0) : vec3(0, 0, l.z > 0 ? 1.f : -1.f);
        l = out.car->rotation() * l; out.n = glm::normalize(vec3(l.x, 0, l.z));
    }
    if (glm::dot(out.n, dir) > -0.2f) return false; // along the face, not into it
    const float d = out.dist + 0.45f;
    if (!out.car && !ray(0.80f, d).hit) return false; // too low to hide behind
    out.high = !out.car && ray(1.25f, d).hit && ray(1.55f, d).hit;
    return true;
}

void Game::leaveCover() { if (cover.on) player.pose.crouch = 0; const float b = cover.blend; cover = {}; cover.blend = b; }

void Game::listCover() { // debug: BK_COVERLIST names a few spots of each kind
    int low = 0, corner = 0;
    int n = 0;
    for (size_t i = 0; i < world.data.parking.size() && n < 40; i++) if (auto& k = world.data.parking[i]; glm::length(k.pos - player.position()) < 150.f) { n++; LOGI("parked %zu tier %d at %.1f %.1f yaw %.2f", i, (int)theft::level((unsigned)i, false), k.pos.x, k.pos.z, k.yaw); }
    for (auto& row : world.data.chunks) for (auto& ch : row) for (const CollisionBox& b : ch.boxes) {
        if (b.post) continue;
        const float top = b.center.y + b.half.y, w = std::max(b.half.x, b.half.z);
        const float g = world.data.heightAt(b.center.x, b.center.z);
        if (top - g > 0.85f && top - g < 1.2f && w > 0.7f && low < 8) { low++; LOGI("low %.1f %.1f half %.1f %.1f top %.2f", b.center.x, b.center.z, b.half.x, b.half.z, top - g); }
        if (top - g > 2.f && top - g < 3.f && w > 2.f && corner < 6) { corner++; LOGI("wall %.1f %.1f half %.1f %.1f yaw %.2f", b.center.x, b.center.z, b.half.x, b.half.z, 2 * std::atan2(b.rot.y, b.rot.w)); }
    }
}

void Game::takeCover() {
    if (cover.on) { leaveCover(); return; }
    const Actions& a = input->a;
    const vec3 at = player.position();
    // Strolling past with empty hands and nobody after them, a press is a slip of the thumb: it used to drop them to a knee for a beat.
    if (wantedStars == 0 && violence <= 0 && arsenal.current == W_FIST && glm::length(a.move) > 0.3f) return;
    float want = camYaw;
    if (glm::length(a.move) > 0.3f) want = camYaw - std::atan2(a.move.x, a.move.y); // toward where they are heading
    CoverHit best; float bs = 1e9f;
    for (int i = -12; i <= 12; i++) {
        const float off = i * PI / 12.f; CoverHit h; vec3 d(std::sin(want + off), 0, std::cos(want + off));
        if (!probeCover(at, d, 4.5f, h)) continue;
        const float s = h.dist + std::fabs(off) * 1.3f;
        if (s < bs) { bs = s; best = h; }
    }
    if (bs > 1e8f) return;
    cover = {}; cover.on = true; cover.entering = true;
    cover.n = best.n; cover.high = best.high; cover.car = best.car;
    cover.home = vec3(best.point.x, at.y, best.point.z) + best.n * OFF;
    if (best.car) { // well along the side, not off a corner of it
        const Vehicle& v = *best.car; const quat inv = glm::conjugate(v.rotation()); const vec3 h = v.def.size * 0.5f, n = inv * best.n;
        vec3 l = inv * (cover.home - v.position());
        if (std::fabs(n.x) > std::fabs(n.z)) { l.x = (n.x > 0 ? 1.f : -1.f) * (h.x + OFF); l.z = clampf(l.z, -h.z + 0.75f, h.z - 0.75f); }
        else { l.z = (n.z > 0 ? 1.f : -1.f) * (h.z + OFF); l.x = clampf(l.x, -h.x + 0.5f, h.x - 0.5f); }
        cover.home = v.position() + v.rotation() * l; cover.home.y = at.y;
    }
    cover.timer = 0.6f + glm::length(cover.home - at) / 4.f;
}

// Every physics step on foot: turns the stick into movement along the cover. Returns false when it is over.
bool Game::stepCover(float dt, vec2& mv, bool& sprint, bool& strafe, float& face) {
    const vec3 at = player.position();
    const vec2 stick = mv;
    if (cover.entering) {
        vec3 to = cover.home - at; to.y = 0; const float d = glm::length(to);
        cover.timer -= dt;
        if (d < 0.14f) { cover.entering = false; cover.timer = 0; }
        else if (cover.timer <= 0) {
            if (CoverHit h; d < 0.8f && probeCover(at, -cover.n, 1.2f, h)) cover.entering = false; else { leaveCover(); return false; }
        } else { mv = vec2(to.x, to.z) / d * std::min(1.f, 0.35f + d); sprint = d > 0.9f; strafe = false; return true; }
    }
    const bool aim = aimingNow() && arsenal.current != W_FIST;
    vec3 left(cover.n.z, 0, -cover.n.x); // with the back to the wall
    if (!cover.peeking) {
        CoverHit h;
        if (!probeCover(at, -cover.n, 1.3f, h) || h.car != cover.car) { leaveCover(); return false; }
        cover.n = glm::normalize(cover.n + (h.n - cover.n) * saturate(dt * 12.f)); cover.high = h.high; left = vec3(cover.n.z, 0, -cover.n.x);
        const float along = glm::dot(stick, vec2(left.x, left.z)), away = glm::dot(stick, vec2(cover.n.x, cover.n.z));
        cover.timer = !aim && away > 0.6f ? cover.timer + dt : 0.f; // walks off
        if (cover.timer > 0.25f || (sprint && away > 0.2f)) { leaveCover(); return false; }
        if (std::fabs(along) > 0.25f && !aim) cover.side = along > 0 ? 1 : -1;
        // the end of the wall on the side they are turned to
        CoverHit e; const vec3 next = at + left * (cover.side * 0.42f);
        cover.edge = !probeCover(next, -cover.n, h.dist + 0.40f, e) || glm::dot(e.n, cover.n) < 0.6f;
        cover.door = false;
        if (cover.edge && cover.high) { // a doorway if there is more wall close by on the far side
            RayHit o = physics.castRay(at + left * (cover.side * 0.75f) - cover.n * (h.dist + 0.12f) + vec3(0, 1.1f, 0), left * (float)cover.side, 2.4f, true);
            cover.door = o.hit;
        }
        float go = std::fabs(along) > 0.25f && !aim && !(cover.edge && along * cover.side > 0) ? along : 0.f;
        mv = vec2(left.x, left.z) * go * 0.75f - vec2(cover.n.x, cover.n.z) * clampf((h.dist - OFF) * 1.2f, -0.25f, 0.25f);
        cover.home = at;
    }
    sprint = false; strafe = true;
    if (aim && !cover.peeking) cover.peeking = true;
    if (cover.peeking) {
        const bool round = cover.high && cover.edge;
        vec3 to = cover.home + (aim && round ? left * (cover.side * 0.72f) : vec3(0)) - at; to.y = 0;
        const float d = glm::length(to);
        mv = d > 0.04f ? vec2(to.x, to.z) / d * std::min(1.f, 0.25f + d * 2.5f) : vec2(0);
        if (!aim && (d < 0.10f || (cover.timer += dt) > 0.8f)) { cover.peeking = false; cover.timer = 0; }
        if (aim) cover.timer = 0;
    }
    if (aim) { face = camYaw; return true; }
    const float out = std::atan2(cover.n.x, cover.n.z);
    face = cover.car ? out + PI : cover.edge && cover.high ? out + cover.side * 0.35f : out;
    return true;
}

// Every frame: the pose, and reasons to stop.
void Game::updateCover(float dt) {
    if (cover.on && (current || wastedTimer >= 0 || bustedTimer >= 0 || tumble.down || shopOpen >= 0)) leaveCover();
    if (cover.on && cover.car) { bool there = false; for (auto& e : vehicles) there |= e.v.get() == cover.car; if (!there || cover.car->speed() > 1.5f || cover.car->burnTimer >= 0) leaveCover(); }
    HumanPose& p = player.pose;
    const bool aim = aimingNow() && arsenal.current != W_FIST, tucked = cover.on && !cover.entering && !aim;
    cover.blend += ((tucked ? 1.f : 0.f) - cover.blend) * expDecay(tucked ? 8.f : 9.f, dt);
    if (cover.blend < 0.005f) cover.blend = 0;
    if (cover.on) { p.coverKind = cover.car ? 2 : !cover.high ? 0 : cover.edge ? 3 : 1; p.coverSide = (float)cover.side; cover.kind = p.coverKind; }
    p.cover = cover.blend;
    if (p.coverKind == 2) { if (cover.blend > 0 || cover.on) p.crouch = cover.blend; }
    if (cover.blend > 0.3f) {
        const float look = p.coverKind == 2 ? 0.f : p.coverSide * (cover.edge ? 1.15f : 0.75f);
        p.lookYaw += (look - p.lookYaw) * expDecay(14.f, dt);
        if (p.coverKind == 0 || p.coverKind == 2) p.lookPitch += (0.18f - p.lookPitch) * expDecay(10.f, dt);
    }
    const vec3 left(cover.n.z, 0, -cover.n.x), right(-std::cos(camYaw), 0, std::sin(camYaw));
    const float shoulder = cover.on && !cover.entering && cover.edge ? (glm::dot(left * (float)cover.side, right) >= 0 ? 1.f : -1.f) : 1.f;
    cover.shoulder += (shoulder - cover.shoulder) * expDecay(7.f, dt);
}

float Game::playerBodyHeight() const { return cover.blend > 0.5f && (cover.kind == 0 || cover.kind == 2) ? 0.55f : 1.1f; }

// Is there something solid between a gun and the player on foot?
bool Game::shotBlocked(vec3 muzzle, vec3 at) {
    const vec3 d = at - muzzle; const float l = glm::length(d);
    if (l < 0.5f) return false;
    RayHit h = physics.castRay(muzzle, d / l, l - 0.25f, false, player.innerBody());
    return h.hit && (physics.bodies().GetMotionType(h.body) == JPH::EMotionType::Static || vehicleForBody(h.body));
}
