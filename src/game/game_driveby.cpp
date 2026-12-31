// A gun out of the car window. Hold LB (the right mouse button) to bring it up: the glass goes, he leans after it, the view comes
// in over the roof and is his to turn. RB (the left button) fires, while the triggers go on driving. He shoots one-handed, so it
// is a pistol or a machine pistol; to the far side he shoots across the passenger's seat.
#include "game/game.h"
#include "game/car_damage.h"
#include "game/pace.h"

static vec3 aimWay(float yaw, float pitch) { return vec3(std::sin(yaw) * std::cos(pitch), std::sin(pitch), std::cos(yaw) * std::cos(pitch)); }

void Game::updateDriveBy(float dt) {
    auto& L = lean; Actions& a = input->a;
    static const char* test = getenv("BK_LEAN"); if (test) { a.leanOut = gameTime > 1.5; a.leanFire = gameTime > 3 && std::fmod(gameTime, 0.5) < 0.1; a.leanFirePressed = a.leanFire; if (current) camYaw = std::atan2(current->forward().x, current->forward().z) + (float)atof(test); } // debug: aims this far to the left of the nose
    const bool can = current && !current->wrecked && transfer.remaining <= 0 && wastedTimer < 0 && bustedTimer < 0 && !garage.open && !showMap && shopOpen < 0 && !racing() && !traffic.security.attempt.active && !carCard.open;
    bool want = can && a.leanOut;
    if (want && !L.on && arsenal.current != W_PISTOL && arsenal.current != W_SMG) {
        if (arsenal.total(W_SMG) > 0) arsenal.select(W_SMG); else if (arsenal.total(W_PISTOL) > 0) arsenal.select(W_PISTOL);
        if (arsenal.current != W_PISTOL && arsenal.current != W_SMG) { want = false; if (L.calm <= 0) { showToast("You need a pistol or an SMG for that", 2.f); L.calm = 3.f; } }
    }
    L.calm -= dt; L.on = want;
    pace::ease(L.blend, L.rise, want ? 1.f : 0.f, want ? 9.f : 7.f, dt); L.blend = saturate(L.blend);
    if (!current) { L = {}; return; }
    if (!want) return;
    if (cine.showing) cine.away = 2.f;
    const vec3 f = current->forward(); const float rel = wrapAngle(camYaw - std::atan2(f.x, f.z)); // + = to the left
    const float side = L.side > 0 ? (rel < -0.45f && rel > -2.7f ? -1.f : 1.f) : (rel > -0.25f || rel < -2.9f ? 1.f : -1.f); // the driver's own window for most of the way round
    L.side = side; const int pane = side > 0 ? 0 : 1; if (L.broke != current) { L.broke = current; L.brokeSide = 0; }
    if (L.blend > 0.3f && !(L.brokeSide >> pane & 1)) { L.brokeSide |= 1 << pane; std::vector<DamageEvent> ev; current->damage().smashWindow(pane, ev); crashEvents(*current, ev); input->rumble(0.4f, 0.3f, 90); }
    if (L.blend < 0.72f) return;
    const WeaponDef& d = arsenal.def(); aimBlend = std::max(aimBlend, 0.7f);
    if (d.automatic ? a.leanFire : a.leanFirePressed) fireWeapon();
}

// Where the end of the barrel is, near enough for a flash and a tracer: just outside the window he shoots from.
vec3 Game::windowMuzzle() const {
    const mat4 m = current->bodyMatrix(alpha); const vec3 eye = current->def.eye; const float hw = current->def.size.x * 0.5f;
    const vec3 at = vec3(m * vec4(lean.side > 0 ? hw + 0.16f : -hw - 0.02f, eye.y - 0.10f, eye.z + 0.22f, 1));
    return at + glm::normalize(cam.forward) * muzzleLength(arsenal.current);
}

void Game::leanPose(HumanPose& pose, vec3& seat) const {
    const float k = smoothstepf(0.f, 1.f, lean.blend), s = lean.side; const vec3 f = current->forward(); const float rel = wrapAngle(camYaw - std::atan2(f.x, f.z));
    seat.x += (s > 0 ? 0.13f : -0.06f) * k; seat.z += 0.03f * k;
    pose.bank += (s > 0 ? -0.20f : 0.12f) * k; pose.lookYaw = lerpf(pose.lookYaw, clampf(rel, -1.25f, 1.25f), k); pose.lookPitch = lerpf(0.f, clampf(camPitch, -0.5f, 0.5f), k);
    const vec3 way = glm::normalize(glm::conjugate(current->interpRotation(alpha)) * aimWay(camYaw, camPitch)); const int hand = s > 0 ? 0 : 1; // the hand nearest the window; the other stays on the wheel
    const vec3 from = s > 0 ? vec3(0.42f, 0.50f, 0.16f) : vec3(-0.26f, 0.44f, 0.16f);
    pose.reach[hand] = from + way * (s > 0 ? 0.36f : 0.30f); pose.reachK[hand] = k;
}

void Game::leanGun(HumanPose& pose, BonePose& bp, const mat4& root) const { // the gun goes in that hand and points where he looks
    pose.weapon = arsenal.current; const vec3 way = glm::normalize(glm::conjugate(glm::normalize(glm::quat_cast(mat3(glm::normalize(vec3(root[0])), glm::normalize(vec3(root[1])), glm::normalize(vec3(root[2])))))) * aimWay(camYaw, camPitch));
    const Xf& h = bp.b[lean.side > 0 ? B_HAND_L : B_HAND_R]; const vec3 x = glm::normalize(glm::cross(vec3(0, 1, 0), way)), y = glm::cross(way, x);
    bp.gun.q = glm::quat_cast(mat3(x, y, way)); bp.gun.p = h.p + h.q * vec3(0, -0.075f, 0) + y * 0.03f;
}
