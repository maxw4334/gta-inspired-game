// The airfield's moving parts, and two planes that keep flying from it: out along the taxiway, off to the north, once round over
// the bay and back in from the south. They wait for each other, and for whoever is standing in the way.
#include "game/game.h"
#include "world/aircraft.h"
#include <algorithm>

namespace {
constexpr float Y0 = 1.32f, LOOP_STEP = 4.f;
struct Mark { float x, up, z, v; }; // v: m/s on the ground, or a share of the plane's own cruise (negative) in the air
const Mark ROUND[] = {
    {-1446, 0, -716, 3}, {-1446, 0, -640, 7}, {-1447, 0, -602, 5}, {-1462, 0, -590, 4}, {-1476, 0, -594, 3.5f}, {-1480, 0, -622, 9}, {-1480, 0, -700, 21}, {-1480, 0, -790, 29}, {-1480, 0, -880, 36},
    {-1480, 10, -1000, -.72f}, {-1482, 46, -1200, -.80f}, {-1530, 95, -1430, -.88f}, {-1700, 130, -1650, -1}, {-1950, 150, -1590, -1}, {-2080, 155, -1250, -1}, {-2090, 155, -600, -1}, {-2070, 145, 0, -1}, {-1920, 112, 400, -.9f}, {-1660, 82, 480, -.8f}, {-1505, 56, 240, -.72f},
    {-1480, 29, -140, -.66f}, {-1480, 9, -440, -.62f}, {-1480, 1.2f, -610, -.58f}, {-1480, 0, -680, 27}, {-1480, 0, -860, 15}, {-1480, 0, -1000, 8}, {-1479, 0, -1070, 5}, {-1466, 0, -1086, 4}, {-1450, 0, -1080, 4}, {-1446, 0, -1036, 7}, {-1446, 0, -860, 8}, {-1446, 0, -770, 5}};
constexpr int MARKS = (int)std::size(ROUND);
struct Track { std::vector<vec3> p; std::vector<float> v; float len = 0; float at[MARKS]; }; // every four metres
const Track& track() {
    static const Track T = [] { Track t; auto P = [](int i) { const Mark& m = ROUND[(i + MARKS) % MARKS]; return vec2(m.x, m.z); };
        vec2 last = P(0); float left = 0; 
        for (int i = 0; i < MARKS; i++) { t.at[i] = t.p.size() * LOOP_STEP; const vec2 a = P(i - 1), b = P(i), c = P(i + 1), d = P(i + 2); const Mark &A = ROUND[i], &B = ROUND[(i + 1) % MARKS];
            for (int k = 0; k < 400; k++) { const float u = k / 400.f; const float l0 = glm::length(c - b); const vec2 ta = glm::normalize(c - a) * l0, tb = glm::normalize(d - b) * l0; const float u2 = u * u, u3 = u2 * u; // in at one heading, out at the next, however unequal the legs
                const vec2 q = b * (2 * u3 - 3 * u2 + 1) + ta * (u3 - 2 * u2 + u) + c * (-2 * u3 + 3 * u2) + tb * (u3 - u2);
                left -= glm::length(q - last); last = q; if (left > 0) continue; left += LOOP_STEP; t.p.push_back(vec3(q.x, lerpf(A.up, B.up, u), q.y)); 
                auto sp = [](const Mark& m) { return m.v; }; const float va = sp(A), vb = sp(B); t.v.push_back(va < 0 && vb < 0 ? lerpf(va, vb, u) : va > 0 && vb > 0 ? lerpf(va, vb, u) : u < 0.5f ? va : vb); } }
        const int n = (int)t.p.size(); std::vector<float> y(n); for (int pass = 0; pass < 3; pass++) { for (int i = 0; i < n; i++) { float s = 0; for (int k = -7; k <= 7; k++) s += t.p[(i + k + n) % n].y; y[i] = t.p[i].y <= 0 ? 0.f : s / 15.f; } for (int i = 0; i < n; i++) t.p[i].y = y[i]; }
        t.len = n * LOOP_STEP; return t; }();
    return T;
}
vec3 along(float s, float* v = nullptr) { const Track& t = track(); const int n = (int)t.p.size(); float f = s / LOOP_STEP; f -= std::floor(f / n) * n; const int i = (int)f % n, j = (i + 1) % n; const float u = f - std::floor(f); if (v) *v = t.v[i]; return glm::mix(t.p[i], t.p[j], u); }
}

void Game::updateAir(float dt) {
    updateFleet(dt); auto& A = air; const Track& T = track(); A.clock += dt;
    if (A.planes.empty()) { A.planes.resize(2); A.planes[0] = {}; A.planes[0].kind = aircraft::Prop; A.planes[0].wait = 8.f; A.planes[1] = {}; A.planes[1].kind = aircraft::Twin; A.planes[1].s = T.at[15]; A.planes[1].speed = 60.f; 
        if (const char* e = getenv("BK_AIR")) { A.planes[0].s = T.at[std::clamp(atoi(e), 0, MARKS - 1)]; A.planes[0].wait = 0; } } // debug: begin at this mark
    for (size_t i = 0; i < A.planes.size(); i++) {
        auto& p = A.planes[i]; const auto& spec = aircraft::spec(p.kind); float plan; const vec3 here = along(p.s, &plan); const bool flying = here.y > 0.05f; const float was = p.s;
        float want = plan < 0 ? -plan * spec.cruise : plan > 12.f ? plan * spec.rotate / 28.f : plan;
        for (size_t k = 0; k < A.planes.size(); k++) if (k != i) { float gap = A.planes[k].s - p.s; gap -= std::floor(gap / T.len) * T.len; const float room = flying ? 420.f : 34.f; if (gap < room) want = std::min(want, flying ? A.planes[k].speed * 0.92f : std::max(0.f, (gap - 22.f) * 0.5f)); }
        p.wait -= dt; if (p.wait > 0) want = 0;
        else if (p.s < 6.f && p.speed < 4.f) for (size_t k = 0; k < A.planes.size(); k++) if (k != i && A.planes[k].s > T.at[18] && A.planes[k].s < T.at[28]) want = 0; // somebody is coming in
        if (p.s > T.at[2] - 12.f && p.s < T.at[2] + 5.f) for (size_t k = 0; k < A.planes.size(); k++) if (k != i && A.planes[k].s > T.at[14] && A.planes[k].s < T.at[27]) want = 0; // short of the runway until whoever is on the way in has landed and turned off
        if (!flying && p.speed < 14.f) { // look out in front
            const vec3 f(std::sin(p.yaw), 0, std::cos(p.yaw)); auto inWay = [&](vec3 q, float r) { const vec3 d = q - p.pos; const float a = glm::dot(d, f), c = std::fabs(d.x * f.z - d.z * f.x); return std::fabs(d.y) < 5.f && a > 0 && a < spec.length * 0.5f + 7.f + p.speed * 1.2f && c < 3.2f + r; };
            if (!current && inWay(player.position(), 0.4f)) want = 0; for (auto& e : vehicles) if (inWay(e.v->position(), 1.2f)) want = 0; for (auto& o : A.fleet) if (inWay(o.v->position(), 5.f)) want = 0;
        }
        const float grip = want < p.speed ? (flying ? 3.f : 5.5f) : (flying ? 2.4f : plan > 12.f ? 3.4f : 1.2f); p.speed += clampf(want - p.speed, -grip * dt, grip * dt); p.s += p.speed * dt; if (p.s >= T.len) { p.s -= T.len; p.wait = aiRng.range(25.f, 60.f); }
        if (was < T.at[4] && p.s >= T.at[4]) p.wait = 3.5f; // runs its engines up before it goes
        const vec3 a = along(p.s - 6.f), b = along(p.s + 6.f), c = along(p.s + (flying ? 26.f : 7.f)), q = along(p.s); const vec3 dir = b - a; const float yaw = std::atan2(c.x - q.x, c.z - q.z); const float turn = wrapAngle(yaw - p.yaw);
        p.prev = p.pos; p.prevRot = p.rot; const float rate = turn * expDecay(flying ? 1.3f : 3.2f, dt); p.yaw += rate; const float high = saturate(q.y / 6.f);
        const float bank = clampf(std::atan(p.speed * (rate / std::max(dt, 1e-4f)) / 9.81f), -0.62f, 0.62f) * high; p.bank += (bank - p.bank) * expDecay(1.6f, dt);
        const float lift = saturate((p.speed / spec.rotate - 0.88f) * 5.f) * (plan < 0 || p.s < T.at[10] ? 1.f : 0.f) * 0.075f; float pitch = std::atan2(dir.y, glm::length(vec2(dir.x, dir.z))) * 0.8f + (q.y < 14.f ? lift : 0.02f); p.pitch += (pitch - p.pitch) * expDecay(2.2f, dt);
        const vec3 gust = high * vec3(0.35f * std::sin(A.clock * 0.7f + i), 0.45f * std::sin(A.clock * 0.9f + i * 2.f), 0); p.pos = vec3(q.x, Y0 + q.y, q.z) + gust; if (p.fresh) { p.yaw = yaw; p.fresh = false; }
        p.rot = glm::angleAxis(p.yaw, vec3(0, 1, 0)) * glm::angleAxis(-p.pitch, vec3(1, 0, 0)) * glm::angleAxis(-p.bank + high * 0.012f * std::sin(A.clock * 1.3f + i), vec3(0, 0, 1)); if (glm::length(p.prev - p.pos) > 60.f) { p.prev = p.pos; p.prevRot = p.rot; }
        p.power += ((p.wait > 12.f ? 0.f : plan > 12.f && p.s < T.at[10] ? 1.f : plan < 0 ? (p.s < T.at[13] ? 0.9f : p.s > T.at[17] ? 0.45f : 0.7f) : 0.28f) - p.power) * expDecay(1.2f, dt); p.turn = std::fmod(p.turn + dt * (6.f + 60.f * p.power), 2 * PI); 
        p.gear += ((q.y > 28.f && p.kind != aircraft::Prop ? 0.f : 1.f) - p.gear) * expDecay(1.5f, dt);
        const vec3 from = playerTargetPos(); const bool near_ = glm::length(p.pos - from) < 160.f; CollisionBox hull{p.pos + p.rot * vec3(0, 1.45f, -0.2f), vec3(0.6f, 0.65f, spec.length * 0.42f), p.rot}; physics.setDoor(p.body, near_ ? &hull : nullptr, true);
        if (current && near_ && p.speed > 11.f) { const vec3 d = glm::conjugate(p.rot) * (current->position() - p.pos); if (std::fabs(d.x) < 1.9f && std::fabs(d.z) < spec.length * 0.5f + 1.4f && d.y > -1.f && d.y < 3.f && A.struck <= 0) { A.struck = 3.f; const vec3 v = p.rot * vec3(0, 0, p.speed); current->applyImpulse((v + vec3(0, 3.f, 0)) * current->def.mass * 0.45f, current->position() + vec3(0, 0.4f, 0)); current->health -= 300.f; } }
        if (static const bool tell = getenv("BK_AIRTRACE") != nullptr; tell && i == 0) { const auto& o = A.planes[1]; auto on = [&](const Plane& q) { return q.s > T.at[3] && q.s < T.at[27] && q.pos.y < 12.f; }; if (on(p) && on(o)) LOGI("air: BOTH ON THE RUNWAY at %.0f and %.0f", p.s, o.s); }
        if (was < T.at[23] && p.s >= T.at[23] && glm::length(p.pos - vec3(cam.pos)) < 350.f) { for (float s : {-1.f, 1.f}) effects.impact(p.pos + p.rot * vec3(s * 1.4f, 0.05f, 0), vec3(0, 1, 0), false); if (audioOk) audio.play(Sfx::Handbrake, p.pos, 0.30f, 1.35f); }
    }
    A.struck -= dt;
    if (static const bool tell = getenv("BK_AIRTRACE") != nullptr; tell) if (static float say = 0; (say += dt) > 5.f) { say = 0; auto& a = A.planes[0]; auto& b = A.planes[1]; LOGI("air %.0f: at %.0f of %.0f, %.0f m/s, %.0f m up, bank %.2f | at %.0f, %.0f m/s, %.0f m up, bank %.2f | apart %.0f", A.clock, a.s, T.len, a.speed, a.pos.y, a.bank, b.s, b.speed, b.pos.y, b.bank, glm::length(a.pos - b.pos)); }
}

void Game::renderAir() {
    renderFleet();
    auto& A = air; const auto& W = world.data.air; if (W.radar == vec3(0)) return;
    if (!A.sockMesh) { MeshBuilder m; for (int i = 0; i < 6; i++) { const float a = i / 6.f, b = (i + 1) / 6.f; m.addTube(vec3(0, -a * a * 0.25f, a * 2.6f), vec3(0, -b * b * 0.25f, b * 2.6f), lerpf(0.36f, 0.17f, a), lerpf(0.36f, 0.17f, b), 12, i & 1 ? rgb(0xf0ece4) : rgb(0xe8601c), MatParams()); } A.sockMesh = renderer->createMesh(m); 
        MeshBuilder d; d.addBox(vec3(0, 0.25f, 0), vec3(0.12f, 0.25f, 0.12f), rgb(0x50565c), MatParams(MAT_PAINT)); for (int i = 0; i < 6; i++) { const float x = -1.05f + i * 0.42f, z = 0.22f * (1.f - std::pow(x / 1.05f, 2.f)); d.addOrientedBox(vec3(x, 0.85f, -z), vec3(0.22f, 0.34f, 0.02f), glm::mat3_cast(glm::angleAxis(-x * 0.42f, vec3(0, 1, 0))), rgb(0xd84a2a), MatParams(MAT_PAINT)); } d.addTube(vec3(0, 0.55f, 0), vec3(0, 0.85f, 0.5f), 0.03f, 0.03f, 6, rgb(0x50565c), MatParams(MAT_PAINT)); A.radarMesh = renderer->createMesh(d);
        const vec3 paint[2] = {rgb(0xf4f0e6), rgb(0xdad8d0)}, trim[2] = {rgb(0x1f7a78), rgb(0x8a2a22)};
        for (int i = 0; i < 2; i++) { const int k = i ? aircraft::Twin : aircraft::Prop; for (int g = 0; g < 2; g++) { MeshBuilder b; aircraft::build(k, b, paint[i], trim[i], g == 0); A.body[i][g] = renderer->createMesh(b); MeshBuilder pr; aircraft::buildProp(k, pr, g == 1); A.prop[i][g] = renderer->createMesh(pr); } } }
    const vec3 eye(cam.pos); auto put = [&](GpuMesh* mesh, const mat4& m, float d, bool shade) { InstanceData in = makeInstance(m, cam.pos); renderer->draw(mesh, in, shade, 1, d); };
    const float far_ = glm::length(W.radar - eye);
    if (far_ < 700.f) { put(A.radarMesh, glm::translate(mat4(1.f), W.radar) * glm::rotate(mat4(1.f), A.clock * 1.9f, vec3(0, 1, 0)), far_, far_ < 160.f); const float wind = 0.7f + 0.18f * std::sin(A.clock * 0.31f) + 0.05f * std::sin(A.clock * 2.3f);
        put(A.sockMesh, glm::translate(mat4(1.f), W.sock) * glm::rotate(mat4(1.f), wind, vec3(0, 1, 0)) * glm::rotate(mat4(1.f), 0.18f + 0.07f * std::sin(A.clock * 3.1f), vec3(1, 0, 0)), glm::length(W.sock - eye), true); }
    if (const float t = std::fmod(A.clock, 3.f); far_ < 2400.f && (t < 0.16f || (t > 1.5f && t < 1.66f))) { InstanceData i = makeInstance(glm::translate(mat4(1.f), W.beacon) * glm::scale(mat4(1.f), vec3(std::max(0.5f, far_ * 0.004f))), cam.pos); i.color = t < 1.f ? vec4(0.5f, 3.f, 1.1f, 1) : vec4(3.f, 2.9f, 2.6f, 1); renderer->draw(cube, i); } // green, white: a field for land planes
    for (size_t i = 0; i < A.planes.size(); i++) {
        auto& p = A.planes[i]; const vec3 at = p.pos; const float d = glm::length(at - eye); if (d > 2600.f) continue;
        const mat4 m = glm::translate(mat4(1.f), at) * glm::mat4_cast(p.rot); const auto& spec = aircraft::spec(p.kind);
        renderer->mover(&p); put(A.body[i][p.gear < 0.5f], m, d, d < 420.f);
        for (int k = 0; k < spec.props; k++) put(A.prop[i][p.power > 0.12f], m * glm::translate(mat4(1.f), spec.prop[k]) * glm::rotate(mat4(1.f), p.turn + k, vec3(0, 0, 1)), d, d < 120.f);
        renderer->mover(nullptr);
    }
}

void Game::shutdownAir() { while (!air.fleet.empty()) dropPlane(air.fleet.size() - 1); for (auto& k : air.blades) for (auto* m : k) if (m) renderer->destroyMesh(m); for (auto* m : air.cabin) if (m) renderer->destroyMesh(m); for (auto* mesh : {air.sockMesh, air.radarMesh, air.body[0][0], air.body[0][1], air.body[1][0], air.body[1][1], air.prop[0][0], air.prop[0][1], air.prop[1][0], air.prop[1][1]}) if (mesh) renderer->destroyMesh(mesh); for (auto& p : air.planes) physics.setDoor(p.body, nullptr); air = {}; }
