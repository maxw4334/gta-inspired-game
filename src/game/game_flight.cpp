// The player's planes: where they stand, getting in and out, the stick, the camera behind and inside, the instruments, crashes.
#include "game/game.h"
#include "world/aircraft.h"
#include "render/ui.h"
#include <algorithm>

namespace {
float curve(float x) { return x * lerpf(0.55f, 1.f, std::fabs(x)); } // fine near the middle
void cabin(int kind, MeshBuilder& m) { // what the pilot sees of the inside, round the eyes: +x is to the left
    const bool big = kind == aircraft::Airliner; const float half = big ? .98f : kind == aircraft::Jet ? .66f : kind == aircraft::Twin ? .58f : .52f, mid = -planeDef(kind).eye.x; const vec3 dark = rgb(0x1a1c1f), pad = rgb(0x26282b), steel = rgb(0x8c9296); const MatParams M;
    m.addOrientedBox(vec3(mid, -.47f, .80f), vec3(half, .17f, .05f), glm::mat3_cast(glm::angleAxis(-.16f, vec3(1, 0, 0))), dark, M);
    m.addOrientedBox(vec3(mid, -.285f, .84f), vec3(half + .03f, .022f, .15f), glm::mat3_cast(glm::angleAxis(.10f, vec3(1, 0, 0))), pad, M); // glare shield
    if (big) { for (float x : {.17f, -.14f, mid, 2 * mid + .14f, 2 * mid - .17f}) { m.addOrientedBox(vec3(x, -.45f, .742f), vec3(.135f, .10f, .006f), glm::mat3_cast(glm::angleAxis(-.16f, vec3(1, 0, 0))), x > 0 || x < 2 * mid ? rgb(0x123a5c) : rgb(0x0c2430), MatParams(MAT_EMISSIVE, 1)); m.addBox(vec3(x, -.45f, .732f), vec3(.11f, .003f, .004f), rgb(0xe8f0f4), MatParams(MAT_EMISSIVE, 1)); } m.addBox(vec3(mid, -.62f, .42f), vec3(.17f, .05f, .30f), dark, M); for (float s : {-1.f, 1.f}) { m.addOrientedBox(vec3(mid + s * .035f, -.50f, .46f), vec3(.014f, .08f, .012f), glm::mat3_cast(glm::angleAxis(.35f, vec3(1, 0, 0))), steel, M); m.addBox(vec3(mid + s * .035f, -.42f, .49f), vec3(.022f, .016f, .018f), rgb(0xe8e8e4), M); } }
    else if (kind == aircraft::Jet) for (float x : {0.f, mid, 2 * mid}) { m.addOrientedBox(vec3(x, -.45f, .742f), vec3(.13f, .09f, .006f), glm::mat3_cast(glm::angleAxis(-.16f, vec3(1, 0, 0))), rgb(0x0c2430), MatParams(MAT_EMISSIVE, 1)); m.addBox(vec3(x, -.47f, .732f), vec3(.10f, .004f, .004f), rgb(0x50d0a0), MatParams(MAT_EMISSIVE, 1)); }
    else for (int r = 0; r < 2; r++) for (int i = 0; i < (kind == aircraft::Twin ? 7 : 5); i++) { const vec3 c(.13f - i * .135f, -.40f - r * .125f, .748f - r * .02f); m.addTube(c, c - vec3(0, 0, .014f), .054f, .054f, 16, steel, M); m.addTube(c - vec3(0, 0, .013f), c - vec3(0, 0, .018f), .047f, .047f, 16, rgb(0x0b0c0d), M);
        const float a = 1.1f * i + 2.3f * r; m.addOrientedBox(c + vec3(std::cos(a) * .018f, std::sin(a) * .018f, -.020f), vec3(.021f, .0028f, .001f), glm::mat3_cast(glm::angleAxis(a, vec3(0, 0, 1))), rgb(0xf0ece0), M); }
    m.addTube(vec3(0, -.56f, .78f), vec3(0, -.50f, .50f), .016f, .016f, 8, steel, M); m.addBox(vec3(0, -.50f, .49f), vec3(.13f, .014f, .014f), dark, M); for (float s : {-1.f, 1.f}) m.addBox(vec3(s * .13f, -.46f, .49f), vec3(.015f, .055f, .016f), dark, M); // the yoke
    for (float s : {-1.f, 1.f}) { m.addTube(vec3(mid + s * half, -.30f, .92f), vec3(mid + s * half * .80f, .33f, .42f), .022f, .022f, 8, pad, M); m.addTube(vec3(mid + s * half * .80f, .33f, .42f), vec3(mid + s * half * .84f, .33f, -.7f), .024f, .024f, 8, pad, M); }
    m.addTube(vec3(mid - half * .8f, .33f, .42f), vec3(mid + half * .8f, .33f, .42f), .022f, .022f, 8, pad, M); m.addTube(vec3(mid, -.28f, .96f), vec3(mid, .33f, .42f), .012f, .012f, 6, pad, M);
}
}

bool Game::roomForPlane(int kind, vec3 at, float yaw) {
    const auto& s = aircraft::spec(kind); const quat q = glm::angleAxis(yaw, vec3(0, 1, 0)); const bool sea = kind == aircraft::Sea;
    for (int i = -2; i <= 2; i++) for (int k = -2; k <= 2; k++) { const vec3 p = at + q * vec3(i * s.span * .27f, 0, k * s.length * .29f);
        if (sea) { if (world.data.heightAt(p.x, p.z) > -.5f || physics.castRay(vec3(p.x, 9.f, p.z), vec3(0, -1, 0), 9.4f, true).hit) return false; continue; }
        const RayHit h = physics.castRay(p + vec3(0, 7.f, 0), vec3(0, -1, 0), 9.f, true); if (!h.hit || std::fabs(h.point.y - at.y) > .4f || h.point.y < .3f) return false; }
    for (auto& e : vehicles) if (glm::length(e.v->position() - at) < s.span * .5f + 2.5f) return false;
    for (auto& p : air.fleet) if (p.v && glm::length(p.v->position() - at) < (s.span + aircraft::spec(p.kind).span) * .5f + 1.f) return false;
    return true;
}

Vehicle* Game::makePlane(int kind, vec3 at, float yaw, vec3 paint, vec3 trim, bool extra) {
    const vec3 o = planeOrigin(kind); const quat q = glm::angleAxis(yaw, vec3(0, 1, 0)); Air::Own p; p.kind = kind; p.home = at; p.yaw = yaw; p.paint = paint; p.trim = trim; p.extra = extra;
    p.v = std::make_unique<Vehicle>(physics, planeDef(kind), at + q * vec3(0, 0, o.z), yaw, paint); if (kind == aircraft::Sea) { p.v->place(at + q * vec3(0, 0, o.z) - vec3(0, .15f, 0), yaw); physics.bodies().DeactivateBody(p.v->bodyId()); }
    for (int g = 0; g < 2; g++) { MeshBuilder b; aircraft::build(kind, b, paint, trim, g == 0); p.body[g] = renderer->createMesh(b); }
    if (!air.cabin[kind]) { MeshBuilder c; cabin(kind, c); air.cabin[kind] = renderer->createMesh(c); if (aircraft::spec(kind).props) for (int g = 0; g < 2; g++) { MeshBuilder pr; aircraft::buildProp(kind, pr, g == 1); air.blades[kind][g] = renderer->createMesh(pr); } }
    air.fleet.push_back(std::move(p)); return air.fleet.back().v.get();
}

void Game::dropPlane(size_t i) { auto& p = air.fleet[i]; for (auto* m : p.body) if (m) renderer->destroyMesh(m); air.fleet.erase(air.fleet.begin() + i); }

// The seaplane rides at its mooring: the nearest water to the field that is deep enough, with a shore to step off.
vec3 Game::seaMooring(float& yaw) {
    const vec3 r = world.data.air.radar; for (float d = 60; d < 2600; d += 9) for (int k = 0; k < 72; k++) { const float a = k * PI / 36; const vec2 n(std::sin(a), std::cos(a)), p = vec2(r.x, r.z) + n * d; if (std::fabs(p.x) > WORLD_HALF - 80 || std::fabs(p.y) > WORLD_HALF - 80) continue; const float h = world.data.heightAt(p.x, p.y);
        if (h < -.3f || h > .35f) continue;
        for (int j = 0; j < 8; j++) { const float b = j * PI / 4; const vec2 o(std::sin(b), std::cos(b)), q = p + o * 17.f; bool deep = true; for (float t = 0; t < 320 && deep; t += 20) { const vec2 w = q + o * t; deep = std::fabs(w.x) < WORLD_HALF - 60 && std::fabs(w.y) < WORLD_HALF - 60 && world.data.heightAt(w.x, w.y) < (t > 0 ? -1.1f : -.7f); }
            if (deep && roomForPlane(aircraft::Sea, vec3(q.x, 0, q.y), b)) { yaw = b; return vec3(q.x, 0, q.y); } } }
    return vec3(0);
}

void Game::bindFlight() {
    flight.nearby = [this](vec3 at, float r) { decltype(flight)::Candidate c; float best = r; for (auto& p : air.fleet) { if ((p.v.get()==airport.scheduled && !airport.dispatch.active.boardable()) || !p.v || p.v->wrecked || p.v->occupied || p.v->speed() > 2.f || (p.v->rotation() * vec3(0, 1, 0)).y < .5f) continue;
        for (int s = 0; s < 2; s++) { const vec3 d = p.v->planeDoor(s) - at; const float l = glm::length(vec2(d.x, d.z)); if (l < best && std::fabs(d.y) < 3.2f) { best = l; c.body = p.v.get(); c.kind = p.kind; } } } return c; };
    flight.control = [this](Vehicle& v, bool on) { physics.bodies().ActivateBody(v.bodyId()); v.stick = {}; v.stick.brake = 1; if (on) { v.gearDown = true; air.fresh = true; airHold = {}; v.pushed = -1; showToast(atGate(v) ? v.def.name + " - hold the brake to be pushed back" : v.def.name, atGate(v) ? 4.f : 2.f); } return true; };
    flight.safeExit = [this](Vehicle& v, vec3& at) { if (v.speed() > 1.9f || !(v.grounded || v.speed() < .4f)) return false;
        for (int s = 0; s < 2; s++) { const vec3 d = v.planeDoor(s); const RayHit h = physics.castRay(d + vec3(0, 1.6f, 0), vec3(0, -1, 0), 6.f, true); const float g = std::max(world.data.heightAt(d.x, d.z), h.hit ? h.point.y : -99.f);
            if (g < WATER_LEVEL - .9f) { at = vec3(d.x, WATER_LEVEL - 1.2f, d.z); return true; }
            if (!physics.castRay(vec3(d.x, g + 1.f, d.z) - v.rotation() * vec3(s ? -.7f : .7f, 0, 0), v.rotation() * vec3(s ? -1 : 1, 0, 0), 1.1f, true).hit) { at = vec3(d.x, g + .05f, d.z); return true; } }
        return false; };
    flight.step = [this](Vehicle& v, const Actions& a, float dt) { fly(v, a, dt); };
    flight.spawn = [this](int kind, vec3 at, float yaw) -> Vehicle* {
        static const vec3 P[5][2] = {{rgb(0xe8c040), rgb(0x24405c)}, {rgb(0xb8c0c4), rgb(0xa03828)}, {rgb(0xf0ece0), rgb(0xc84a28)}, {rgb(0xf4f4f2), rgb(0x7a1e3a)}, {rgb(0xfafafa),rgb(0x0476cf)}};
        for (size_t i = air.fleet.size(); i-- > 0;) if (air.fleet[i].extra && air.fleet[i].v.get() != current && air.fleet[i].kind == kind) dropPlane(i); // one spare of each at a time
        const float l = aircraft::spec(kind).length; for (float d : {l * .5f + 4.f, l + 6.f, l + 16.f, l + 30.f}) for (int k = 0; k < 8; k++) { const float turn = (k & 1 ? -1.f : 1.f) * ((k + 1) / 2) * PI / 4; vec3 p = at + vec3(std::sin(yaw + turn), 0, std::cos(yaw + turn)) * d;
            if (kind == aircraft::Sea) p.y = 0; else { const RayHit h = physics.castRay(p + vec3(0, 6, 0), vec3(0, -1, 0), 12.f, true); if (!h.hit) continue; p.y = h.point.y; }
            for (float y : {yaw, yaw + PI * .5f, yaw + PI * .25f, yaw - PI * .25f}) if (roomForPlane(kind, p, y)) return makePlane(kind, p, y, P[kind][0], P[kind][1], true); }
        if (!dev.drive || world.data.air.radar == vec3(0)) return nullptr; // no room here: he is put in it at the airfield, or at the mooring
        if (kind == aircraft::Sea) { for (auto& p : air.fleet) if (p.kind == kind && p.v && !p.v->wrecked && p.v->speed() < 1.f) return p.v.get(); return nullptr; }
        const vec3 r(-1480, 1.34f, -1060); if (!roomForPlane(kind, r, 0)) return nullptr; showToast("No room here: on the runway", 2.5f); return makePlane(kind, r, 0, P[kind][0], P[kind][1], true); };
}

// An airliner with its nose to the terminal, short of the taxi lane (psia::GateAssist).
bool Game::atGate(const Vehicle& v) const {
    if (v.def.plane != aircraft::Airliner || v.wrecked) return false; const vec3 p = v.position(), f = v.forward();
    return p.x > 1690.f && p.x < psia::GateAssist{}.clearX - 1.f && p.z > -1040.f && p.z < -740.f && f.x < -.94f && v.grounded;
}

// The sticks, once a physics step.
void Game::fly(Vehicle& v, const Actions& a, float dt) {
    const auto& M = flight::model(v.def.plane); flight::Stick s; auto& H = airHold; const float ease = std::min(1.f, dt * (std::fabs(a.flyRoll) + std::fabs(a.flyPitch) > .01f ? 7.f : 10.f));
    H.pitch += (curve(a.flyPitch) - H.pitch) * ease; H.roll += (curve(a.flyRoll) - H.roll) * ease; H.yaw += (a.rudder - H.yaw) * std::min(1.f, dt * 6.f);
    s.pitch = std::fabs(H.pitch) < .01f ? 0.f : H.pitch; s.roll = std::fabs(H.roll) < .01f ? 0.f : H.roll; s.yaw = H.yaw; s.brake = a.brake;
    const bool up = !v.grounded; s.power = up ? (a.throttle > .02f ? lerpf(.52f, 1.f, a.throttle) : .50f * (1.f - a.brake)) : a.throttle; // in the air it keeps cruising by itself; the brake trigger takes the power off
    if (flyTest(v, s, dt)) {}
    if (a.gearPressed && M.wheelsUp) { if (v.grounded) showToast("Not while it stands on it", 1.5f); else { v.gearDown = !v.gearDown; showToast(v.gearDown ? "Gear down" : "Gear up", 1.4f); if (audioOk) audio.play(Sfx::Handbrake, v.position(), .5f, .7f); } }
    // The edge of the map: it comes round by itself, and the stick is his again once it points home.
    const vec3 p = v.position(), w = v.velocity(); const float room = WORLD_HALF - 210.f - v.speed() * .8f; vec2 out(0); if (std::fabs(p.x) > room && p.x * w.x > 0) out.x = p.x > 0 ? 1.f : -1.f; if (std::fabs(p.z) > room && p.z * w.z > 0) out.y = p.z > 0 ? 1.f : -1.f;
    if (up && (out.x != 0 || out.y != 0)) { if (!H.home) { showToast("End of the map: turning back", 2.5f); const float off = wrapAngle(std::atan2(-p.x, -p.z) - std::atan2(w.x, w.z)); H.side = off > 0 ? -1.f : 1.f; } H.home = true; }
    else if (H.home) { const float off = wrapAngle(std::atan2(-p.x, -p.z) - std::atan2(w.x, w.z)); if (std::fabs(off) < .5f || !up) H.home = false; }
    if (H.home) { const float lean = flight::bank(v.rotation()); s.roll = clampf((H.side * 1.12f - lean) * 2.2f, -1.f, 1.f); s.pitch = std::fabs(lean) > .7f ? clampf(.55f - w.y * .04f, .1f, 1.f) : 0.f; s.power = std::max(s.power, .8f); s.brake = 0; }
    // At the gate the brake calls the tug: it pushes as long as he holds it, slows down where the lane begins, and stops for whoever is behind.
    static const bool test = getenv("BK_GATE") != nullptr; if (test) s.brake = 1; v.pushed = -1;
    if (s.brake > .3f && s.power < .05f && v.speed() < 4.f && atGate(v)) {
        bool clear = true; const vec3 f = v.forward(), o = v.position(); for (auto& e : vehicles) { const vec3 d = e.v->position() - o; const float back = -glm::dot(d, f), side = glm::length(d + f * back); if (back > 4.f && back < v.def.size.z * .5f + 9.f && side < 8.f) clear = false; } for (auto& q : air.fleet) if (q.v.get() != &v && glm::length(q.v->position() + f * 12.f - o) < 24.f && glm::dot(q.v->position() - o, f) < -6.f) clear = false;
        const float was = H.push; H.push += dt; v.pushed = clear ? psia::GateAssist{}.reverseSpeed(o.x, H.push) : 0.f; if (was <= 0 && clear) { showToast("Pushback", 1.6f); if (test) LOGI("gate: pushing"); } if (!clear && was <= 0) showToast("Something is behind it", 1.6f); if (!clear) H.push = .001f; s.brake = 0; s.roll = s.yaw = 0;
    } else if (H.push > 0 && s.brake > .3f && v.grounded) { v.pushed = 0; s.brake = 0; if (H.push < 1000) { H.push = 1000; showToast("Released - taxi when ready", 2.5f); } } // the same press does not turn into backing up by itself
    else H.push = 0;
    v.stick = s;
    const float rough = (.5f + 1.8f * weather.windStrength) * saturate((p.y - 12.f) / 60.f), t = (float)gameTime; v.gust = rough * vec3(std::sin(t * .53f) + .5f * std::sin(t * 1.31f + 1.f), .7f * std::sin(t * .81f + 2.f) + .5f * std::sin(t * 1.9f), std::sin(t * .47f + 4.f)); // the air is never quite still
}

void Game::stepPlanes(float dt, bool after) {
    for (auto& p : air.fleet) { Vehicle& v = *p.v; if (!after) { const vec3 at = v.position(); v.heightUnder = world.data.heightAt(at.x, at.z); const auto& f = world.data.air; v.offRoad = !(at.x>=1686 && at.x<=1970 && at.z>=-1640 && at.z<=-240) && !(at.x > f.mn.x && at.x < f.mx.x && at.z > f.mn.y && at.z < f.mx.y) && !world.paved(vec2(at.x, at.z)); v.prePhysics(dt); continue; }
        const float was = v.velocity().y; v.postPhysics(); (void)was; if (v.wrecked) { p.gone += dt; continue; }
        const float hit = v.lastImpact * 9.81f / 60.f; // m/s lost in one step
        if (hit > 2.4f && p.quiet <= 0) { const bool wheels = v.wheelsDownBy > .75f && v.grounded && (v.rotation() * vec3(0, 1, 0)).y > .9f && hit < 5.f; if (!wheels) { v.health -= (hit - 2.f) * 95.f; p.quiet = .12f; if (audioOk) audio.play(hit > 6.f ? Sfx::Smash : Sfx::Crash, v.position(), std::min(1.f, hit / 9.f)); if (&v == current) { shake = std::max(shake, std::min(1.f, hit / 14.f)); hurtPlayer(std::max(0.f, hit - 5.f) * 3.f); } effects.impact(v.position() - vec3(0, 1, 0), vec3(0, 1, 0), true); } }
        p.quiet -= dt; if (hit > 14.f || v.health <= 0) { explodeVehicle(&v); continue; }
        if (v.health < Vehicle::HEALTH * .4f && v.air.power > .1f && aiRng.chance(dt * 14.f)) effects.tyreSmoke(v.position() + v.rotation() * vec3(0, .2f, v.def.size.z * .3f), v.velocity() * .5f, .8f, false);
        if (v.afloat > 0 && v.speed() > 7.f && aiRng.chance(dt * 40.f)) effects.tyreSmoke(v.position() + v.rotation() * vec3(aiRng.chance(.5f) ? 1.3f : -1.3f, -1.f, -1.f), v.velocity() * .25f + vec3(0, 1.5f, 0), saturate(v.speed() / 24.f), false); // spray off the floats
    }
}

void Game::updateFleet(float dt) {
    if (!world.data.air.stands.empty() && !air.stocked && renderer) { air.stocked = true; for (auto& s : world.data.air.stands) makePlane(s.kind, s.at, s.yaw, s.paint, s.trim, false); float y = 0; if (const vec3 m = seaMooring(y); m != vec3(0)) { makePlane(aircraft::Sea, m, y, rgb(0xf0d048), rgb(0x1c4a70), false); LOGI("Seaplane moored at %.0f %.0f", m.x, m.z); } }
    for (size_t i = air.fleet.size(); i-- > 0;) { auto& p = air.fleet[i]; if (p.v.get() == current || p.v.get()==airport.scheduled) continue; const float d = glm::length(p.v->position() - playerTargetPos());
        if ((p.v->wrecked && p.gone > 25.f && d > 160.f) || (p.extra && d > 700.f)) { const auto k = p.kind; const vec3 h = p.home, a = p.paint, b = p.trim; const float y = p.yaw; const bool ex = p.extra; dropPlane(i); if (!ex) makePlane(k, h, y, a, b, false); } }
    if (static const char* e = getenv("BK_FLY"); e && !air.tested && air.stocked && gameTime > .5) { air.tested = true; const int k = std::clamp(atoi(e), 0, 3); Vehicle* v = nullptr; // debug
        if (k == aircraft::Sea) { for (auto& p : air.fleet) if (p.kind == k) { v = p.v.get(); air.testHead = p.yaw; } } else v = makePlane(k, vec3(-1480, 1.34f, -1070), 0, rgb(0xe8c040), rgb(0x24405c), false);
        if (!v || !boardPlane(v, k)) LOGI("fly: could not board");
        else if (strstr(e, "land")) { const vec3 at(-1480, 62.f, -160); v->place(at, PI); physics.bodies().SetLinearVelocity(v->bodyId(), JPH::Vec3(0, -3.f, -flight::model(k).vr * 1.35f)); v->air.power = .4f; v->postPhysics(); v->postPhysics(); } }
    if (static const char* e = getenv("BK_FLYSPAWN"); e && !air.tested && air.stocked && gameTime > 1) { air.tested = true; LOGI("fly: %s", devCommand(std::string("plane ") + e).c_str()); if (current) { const vec3 p = current->position(); LOGI("fly: in the %s at %.0f %.1f %.0f", current->def.name.c_str(), p.x, p.y, p.z); } }
    if (static const char* e = getenv("BK_GATE"); e && air.stocked && gameTime > 1) { // debug: takes the airliner at the first gate and holds the brake
        if (!air.tested) { air.tested = true; for (auto& p : air.fleet) if (p.kind == aircraft::Airliner && std::fabs(p.home.z + 980.f) < 5.f) { const vec3 q = p.v->position(); const bool in = boardPlane(p.v.get(), p.kind); LOGI("gate: aboard %d, in a car %d, wrecked %d, taken %d, health %.0f, at %.1f %.1f %.1f", (int)in, (int)(current && !in), (int)p.v->wrecked, (int)p.v->occupied, p.v->health, q.x, q.y, q.z); } }
        if (current) { if (static float say = 0; (say += dt) > 1.f) { say = 0; const vec3 p = current->position(), v = current->velocity(); LOGI("gate: %.1f s at %.2f %.2f %.2f, %.2f m/s, nose %.3f, health %.0f", gameTime, p.x, p.y, p.z, glm::length(v), current->forward().x, current->health); } } }
    (void)dt;
}

void Game::renderFleet() {
    const vec3 eye(cam.pos); for (auto& p : air.fleet) { const Vehicle& v = *p.v; const vec3 at = v.interpPosition(alpha); const float d = glm::length(at - eye); if (d > 2600.f) continue; const auto& spec = aircraft::spec(p.kind);
        const mat4 m = glm::translate(mat4(1.f), at) * glm::mat4_cast(v.interpRotation(alpha)) * glm::translate(mat4(1.f), -planeOrigin(p.kind)); const bool inside = &v == current && firstPerson && !input->a.lookBehind;
        auto put = [&](GpuMesh* mesh, const mat4& at_, bool shade) { InstanceData in = makeInstance(at_, cam.pos); if (inside) in.params.w = 8.f; if (v.wrecked) in.color = vec4(.05f, .045f, .04f, 1); renderer->draw(mesh, in, shade, 1, d); };
        renderer->mover(&v); put(p.body[v.wheelsDownBy < .5f], m, d < 420.f);
        for (int k = 0; k < spec.props && !v.wrecked; k++) put(air.blades[p.kind][v.air.power > .12f || (v.occupied && v.def.plane != aircraft::Jet && v.speed() > 9.f)], m * glm::translate(mat4(1.f), spec.prop[k]) * glm::rotate(mat4(1.f), v.turnProp + k, vec3(0, 0, 1)), d < 120.f);
        if (inside) put(air.cabin[p.kind], glm::translate(mat4(1.f), at) * glm::mat4_cast(v.interpRotation(alpha)) * glm::translate(mat4(1.f), v.def.eye), false);
        renderer->mover(nullptr); }
}

// Behind it the camera swings into the turn a little late and leans a third of the way with the wings; inside it sits still in the seat.
bool Game::planeCamera(float dt) {
    if (!flight.active || current != flight.active || opts.camFixed || opts.fly || dev.flying) { air.seen = false; return false; }
    if (!paused) air.tip += dt;
    Vehicle& v = *current; const quat q = v.interpRotation(alpha); const vec3 p = v.interpPosition(alpha), nose = q * vec3(0, 0, 1), top = q * vec3(0, 1, 0), vel = v.velocity(); const float spd = glm::length(vel); auto& A = air; const auto& M = flight::model(v.def.plane);
    if (!A.seen || A.fresh) { A.seen = true; A.fresh = false; A.look = vec2(0); A.viewDir = nose; A.viewUp = vec3(0, 1, 0); A.lastYaw = camYaw; A.lastPitch = camPitch; }
    A.look += vec2(wrapAngle(camYaw - A.lastYaw), camPitch - A.lastPitch); A.look.x = wrapAngle(A.look.x); A.look.y = clampf(A.look.y, -1.3f, 1.3f); if (lookIdle > 1.1f) A.look *= 1.f - expDecay(2.2f, dt);
    vec3 d = nose; if (spd > 6.f) d = glm::normalize(glm::mix(nose, vel / spd, .45f)); const float steep = smoothstepf(.72f, .97f, std::fabs(d.y));
    A.viewDir = glm::normalize(glm::mix(A.viewDir, d, expDecay(3.6f, dt)) + vec3(1e-5f, 0, 0)); vec3 u = glm::mix(vec3(0, 1, 0), top, lerpf(.34f, 1.f, steep)); A.viewUp = glm::normalize(glm::mix(A.viewUp, u, expDecay(2.8f, dt)) + vec3(0, 1e-4f, 0));
    const bool back = input->a.lookBehind; const vec2 look = back ? vec2(PI, 0) : A.look; const float stall = v.air.stall, t = (float)gameTime;
    if (firstPerson && !back) { const quat l = q * glm::angleAxis(look.x, vec3(0, 1, 0)) * glm::angleAxis(-look.y + .05f, vec3(1, 0, 0)); cam.pos = dvec3(p + q * v.def.eye); cam.forward = l * vec3(0, 0, 1); cam.up = l * vec3(0, 1, 0); cam.fovY = 1.12f; cam.nearZ = .05f; }
    else { const vec3 f0 = A.viewDir, r0 = glm::normalize(glm::cross(f0, A.viewUp)), u0 = glm::cross(r0, f0); const quat turn = glm::angleAxis(look.x, u0); vec3 f = turn * f0; const vec3 r = turn * r0; f = glm::angleAxis(clampf(look.y - .13f, -1.35f, 1.35f), r) * f; const vec3 up = glm::cross(r, f);
        const float l = v.def.size.z, away = 1.25f * l + 4.5f + 3.f * saturate(spd / M.top); const vec3 pivot = p + vec3(0, l * .10f, 0) + up * (l * .05f); const RayHit h = physics.castRay(pivot, -f, away + .4f, true, v.bodyId()); const float dist = h.hit ? std::max(l * .6f, h.fraction * (away + .4f) - .5f) : away;
        A.boom = A.boom <= 0 || dist < A.boom ? dist : A.boom + (dist - A.boom) * expDecay(2.f, dt); vec3 at = pivot - f * A.boom; at.y = std::max(at.y, std::max(world.data.heightAt(at.x, at.z), WATER_LEVEL) + .6f);
        cam.pos = dvec3(at); cam.forward = f; cam.up = up; cam.fovY = .98f + .20f * saturate(spd / M.top); cam.nearZ = .2f; }
    const float rattle = stall * .010f + shake * .02f + (v.grounded && !v.afloat ? saturate(spd / 40.f) * .0016f : 0.f); if (rattle > 1e-4f && !paused) cam.forward = glm::normalize(cam.forward + vec3(std::sin(t * 61.f), std::sin(t * 47.f + 1.f), std::sin(t * 53.f + 2.f)) * rattle);
    camYaw = std::atan2(cam.forward.x, cam.forward.z); camPitch = clampf(std::asin(clampf(cam.forward.y, -1.f, 1.f)), -1.2f, 1.2f); A.lastYaw = camYaw; A.lastPitch = camPitch; return true;
}

void Game::drawPlaneHud(float W, float H, float s) {
    const Vehicle& v = *current; const bool touch = input->lastDevice == InputDevice::Touch; const vec4 white(1, 1, 1, .95f), soft(.8f, .88f, 1, .9f), pink(1, .4f, .75f, .9f); char b[64]; const quat q = v.interpRotation(alpha); const vec3 nose = q * vec3(0, 0, 1);
    const float r = 62 * s, cx = touch ? W * .5f : W - 110 * s, cy = H - (touch ? 92 : 108) * s, bank = flight::bank(q), pitch = std::asin(clampf(nose.y, -1.f, 1.f)); // the horizon
    ui::circle(cx, cy, r, vec4(.03f, .05f, .09f, .62f)); const vec2 along(std::cos(-bank), std::sin(-bank)), down(-along.y, along.x);
    auto bar = [&](vec2 c, float half, float thick, vec4 col) { const vec2 a = c - along * half, e = c + along * half, n = down * (thick * .5f); ui::triangle(a - n, e - n, e + n, col); ui::triangle(a - n, e + n, a + n, col); };
    for (int k = -6; k <= 6; k++) { const float off = (k * 15.f * PI / 180.f - pitch) * -r * 1.15f; if (std::fabs(off) > r * .86f) continue; const float half = std::sqrt(r * r - off * off) * (k ? .30f : .94f); bar(vec2(cx, cy) + down * off, half, (k ? 2.f : 3.f) * s, k ? vec4(1, 1, 1, .45f) : vec4(.45f, .85f, 1, .95f)); }
    ui::rect(cx - r * .52f, cy - 2 * s, r * .30f, 4 * s, pink); ui::rect(cx + r * .22f, cy - 2 * s, r * .30f, 4 * s, pink); ui::rect(cx - 3 * s, cy - 3 * s, 6 * s, 6 * s, pink); ui::ring(cx, cy, r, vec4(1, 1, 1, .35f));
    const float lx = cx - r - 26 * s; snprintf(b, sizeof b, "%d", (int)std::lround(v.speed() * 2.23694f)); ui::text(lx, cy - 50 * s, b, 52 * s, white, 2); ui::text(lx, cy + 10 * s, "MPH", 18 * s, soft, 2);
    const float over = std::max(0.f, v.position().y - planeOrigin(v.def.plane).y - std::max(v.heightUnder, WATER_LEVEL)); const float ax = touch ? cx + r + 26 * s : lx - 150 * s; const int al = touch ? 0 : 2; snprintf(b, sizeof b, "%d", (int)std::lround(over * 3.28084f / 10.f) * 10); ui::text(ax, cy - 42 * s, b, 40 * s, white, al); ui::text(ax, cy + 10 * s, "FEET UP", 18 * s, soft, al);
    const float bx = lx - 130 * s, by = cy + 40 * s; ui::rect(bx, by, 130 * s, 8 * s, vec4(0, 0, 0, .45f)); ui::rect(bx, by, 130 * s * v.air.power, 8 * s, pink); // power
    if (flight::model(v.def.plane).wheelsUp) { const bool moving = v.wheelsDownBy > .02f && v.wheelsDownBy < .98f; if (!moving || std::fmod(gameTime, .3) < .2) ui::text(ax, by - 5 * s, v.gearDown ? "GEAR DOWN" : "GEAR UP", 16 * s, moving ? vec4(1, .72f, .2f, 1) : v.gearDown ? vec4(.5f, 1, .6f, .95f) : soft, al); if (!v.gearDown && over < 45.f && v.velocity().y < -1.f && std::fmod(gameTime, .6) < .35) ui::text(W * .5f, H * .32f, "GEAR", 34 * s, vec4(1, .45f, .25f, 1), 1); }
    if (v.air.stall > .15f && std::fmod(gameTime, .3) < .2) ui::text(W * .5f, H * .27f, "STALL", 38 * s, vec4(1, .35f, .25f, 1), 1);
    if (air.tip < 14.f && !showMap) { const float a = saturate(air.tip) * saturate((14.f - air.tip)); const char* t = touch ? "Stick: pull back to climb, sideways to lean. POWER to go, SLOW to brake" : input->lastDevice == InputDevice::Gamepad ? "RT power, LT slow down. Left stick: pull back to climb. LB, RB rudder. L3 landing gear" : "W power, S slow down. Down arrow climbs, A and D lean. Q, E rudder. G landing gear"; const float w = ui::textWidth(t, 20 * s) + 36 * s; ui::rect(W * .5f - w * .5f, H * .66f - 9 * s, w, 40 * s, vec4(0, 0, 0, .5f * a)); ui::text(W * .5f, H * .66f, t, 20 * s, vec4(1, 1, 1, a), 1); }
}

// Debug (BK_FLY="kind[,what]"): a pilot who takes off, climbs, turns, and what=land comes back down on the runway; loop, roll, edge.
bool Game::flyTest(Vehicle& v, flight::Stick& s, float dt) {
    static const char* e = getenv("BK_FLY"); if (!e) return false; static float t = 0, mark = 0, far_ = 0; static int stage = strstr(e, "land") ? 5 : 0; t += dt; const std::string what = strchr(e, ',') ? strchr(e, ',') + 1 : ""; const auto& M = flight::model(v.def.plane); const vec3 p = v.position(), w = v.velocity(); const float lean = flight::bank(v.rotation()), nose = std::asin(clampf(v.forward().y, -1.f, 1.f)), head = std::atan2(v.forward().x, v.forward().z), high = p.y; s = {}; s.power = .7f;
    auto climb = [&](float vy) { s.pitch = clampf((vy - w.y) * .12f, -.6f, .7f); }; auto leanTo = [&](float a) { s.roll = clampf((a - lean) * 1.8f, -1.f, 1.f); }; auto goTo = [&](vec2 at) { leanTo(clampf(wrapAngle(head - std::atan2(at.x - p.x, at.y - p.z)) * 1.3f, -.75f, .75f)); }; (void)nose;
    const int was = stage; if (stage == 0) { s.power = 1; if (v.speed() > M.vr * .98f) s.pitch = .5f; if (high > 12) { stage = 1; v.gearDown = false; } if (v.grounded) s.yaw = clampf(wrapAngle(head - air.testHead) * 2.f, -1.f, 1.f); else leanTo(0); }
    else if (stage == 1) { s.power = 1; climb(M.vr * .16f); leanTo(0); if (high > (what == "land" ? 95 : 140)) { stage = 2; mark = t; } }
    else if (what == "roll") { if (t - mark < 5) { s.roll = t - mark > 1 ? 1.f : 0.f; s.power = 1; } else { leanTo(0); climb(0); } }
    else if (what == "loop") { s.power = 1; if (t - mark > 1 && t - mark < 9) s.pitch = .85f; else { leanTo(0); climb(0); } }
    else if (what == "stall") { if (t - mark < 16) { s.power = 0; s.pitch = 1; } else { s.power = 1; leanTo(0); } }
    else if (what == "edge") { s = {}; s.power = .8f; }
    else if (what == "land") { const float x = -1480; vec2 q; if (stage == 2) { q = {x + 520, -300}; climb(clampf((130 - high) * .1f, -5.f, 5.f)); s.power = .55f; goTo(q); if (glm::length(q - vec2(p.x, p.z)) < 270) stage = 3; }
        else if (stage == 3) { q = {x + 520, 700}; climb(clampf((130 - high) * .1f, -5.f, 5.f)); s.power = .5f; goTo(q); if (glm::length(q - vec2(p.x, p.z)) < 270) stage = 4; }
        else if (stage == 4) { q = {x, 520}; climb(clampf((120 - high) * .1f, -5.f, 5.f)); s.power = .4f; goTo(q); if (std::fabs(p.x - x) < 330 || p.z < 350) { stage = 5; v.gearDown = true; } }
        else { const float to = p.z + 640, slope = std::max(0.f, to) * .115f + 3.f; if ((!v.grounded || high > 8) && !far_) { goTo({x, p.z - 150}); const float flare = M.vr * .30f; climb(high - 2.f > flare ? clampf((slope - high) * .25f - w.z * -.115f, -9.f, 2.f) : -1.1f); const float fast = M.vr * (high - 2.f > flare ? 1.15f : 1.0f); s.power = clampf((fast - v.speed()) * .2f + (high > 8 ? .3f : .05f), 0.f, 1.f); s.brake = v.speed() > fast + 2 ? .8f : 0.f; if (high - 2.f < flare) s.power = 0; } else { if (!far_ && high < 8) { far_ = 1; LOGI("fly: down at z %.0f, %.1f m/s, sank %.1f", p.z, v.speed(), -w.y); } s.power = 0; s.brake = v.grounded ? 1.f : 0.f; s.yaw = clampf(wrapAngle(head - PI) * 2.f, -1.f, 1.f); } } }
    else { leanTo(std::fmod(t - mark, 24.f) < 12.f ? .8f : -.8f); climb(0); }
    if (static float say = 0; (say += dt) > 1.5f || was != stage) { say = 0; LOGI("fly %.1f s stage %d: %.0f,%.1f,%.0f %.1f m/s up %.1f lean %.0f nose %.0f aoa %.0f g %.1f stall %.1f gear %.1f ground %d wet %.2f power %.2f hp %.0f", t, stage, p.x, p.y, p.z, v.speed(), w.y, lean * 57.3f, nose * 57.3f, v.air.aoa * 57.3f, v.air.load, v.air.stall, v.wheelsDownBy, v.grounded, v.afloat, v.air.power, v.health); }
    return true;
}
