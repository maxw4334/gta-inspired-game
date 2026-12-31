// What goes up and what goes down: petrol pumps, tyres, and the spike strips that take the tyres of anybody who drives over them.
#include "game/game.h"
#include "game/car_damage.h"
#include <algorithm>
#include <cstdlib>

Game::GasPump* Game::pumpNear(vec3 at, float within) {
    if (gasPumps.empty()) // the same places as in placeGasStation: a spot to stand on each island's outer side
        for (auto& l : world.data.landmarks) if (l.type == LandmarkType::GasStation)
            for (size_t i = 0; i < l.spots.size() && i < 4; i++) gasPumps.push_back({l.spots[i] + vec3(i < 2 ? 1.6f : -1.6f, 1.f, 0)});
    GasPump* best = nullptr;
    for (auto& g : gasPumps) if (float d = glm::length(vec2(g.at.x - at.x, g.at.z - at.z)); !g.blown && d < within && (within > 1e5f || std::fabs(g.at.y - at.y) < 2.5f)) { within = d; best = &g; }
    return best;
}

void Game::updateBlasts(float dt) {
    const vec3 pp = current ? current->position() : player.position();
    pumpNear(pp, 0.f);
    for (size_t i = 0; i < gasPumps.size(); i++) {
        GasPump& g = gasPumps[i];
        if (g.fuse >= 0 && !g.blown) {
            g.fuse -= dt;
            if (g.fuse < 0) { g.blown = true; g.since = 0; const vec3 at = g.at; explode(at, 1.7f, nullptr); effects.fire(at - vec3(0, 0.6f, 0), 45.f, 2.f); }
        } else if (g.blown && (g.since += dt) > 180.f && glm::length(g.at - pp) > 260.f) g = {g.at}; // put right while nobody was looking
    }
    static const char* boom = getenv("BK_BOOM"); // debug: g a grenade at a car, p shots at a pump, t the tyres of the car in front, s a strip across the road
    if (static bool there = false; boom && *boom == 'p' && !there) { there = true; if (GasPump* g = pumpNear(pp, 1e6f)) { player.teleport(vec3(g->at.x + 9.f, g->at.y - 0.8f, g->at.z + 12.f), std::atan2(-9.f, -12.f)); camYaw = std::atan2(-9.f, -12.f); } }
    if (static bool done = false; boom && !done && gameTime > 4.0) {
        done = true; const vec3 f(std::sin(player.yaw), 0, std::cos(player.yaw)), side(f.z, 0, -f.x);
        auto put = [&](const char* id, vec3 at, float yaw) { at.y = world.data.heightAt(at.x, at.z) + 0.8f; Vehicle* n = spawnVehicle(*vehicleLib.get(id), at, yaw, vec3(0.7f, 0.1f, 0.1f), -1); if (n) physics.bodies().ActivateBody(n->bodyId()); return n; };
        if (*boom == 'g') {
            put("sedan", pp + f * 16.f, player.yaw + 1.57f); put("van", pp + f * 16.f + side * 6.5f, player.yaw + 1.57f); int n = 0;
            for (auto& p : peds.peds) if (p.alive() && !p.cop && n < 4) { p.pos = pp + f * (10.f + n * 1.0f) + side * (n * 1.8f - 5.f); n++; LOGI("boom: person %u at %.1f m", p.id, glm::length(p.pos - (pp + f * 13.5f))); }
            grenades.push_back({pp + f * 13.5f + vec3(0, 0.6f, 0), vec3(0), 1.f, 0});
        } else if (*boom == 'p') { if (GasPump* g = pumpNear(pp, 40.f)) { LOGI("boom: pump at %.1f %.1f %.1f", g->at.x, g->at.y, g->at.z); g->fuse = 0.5f; } else LOGI("boom: no pump here"); }
        else if (*boom == 'c' || *boom == 'e' || *boom == 't') { // rounds at the fuel cap, the engine or a tyre of a car standing side on
            Vehicle* v = put("sedan", pp + f * 9.f, player.yaw + 1.57f); arsenal.give(W_RIFLE, 90); arsenal.current = W_RIFLE; shootAt = v; }
        else if (*boom == 's') { spikes.push_back({pp + f * 18.f - side * 6.f, pp + f * 18.f + side * 6.f, 60.f}); for (int k = 0; k < 2; k++) if (Vehicle* v = put(k ? "police" : "sedan", pp + f * (2.f + 8.f * k) + side * 3.f, player.yaw)) { physics.bodies().ActivateBody(v->bodyId()); physics.bodies().SetLinearVelocity(v->bodyId(), JPH::Vec3(f.x * 14.f, 0, f.z * 14.f)); } }
    }
    if (shootAt && gameTime > 6.0) {
        const vec3 half = shootAt->def.size * 0.5f, cap = shootAt->def.nearSource->capAt; const float s = glm::dot(glm::conjugate(shootAt->rotation()) * (pp - shootAt->position()), vec3(1, 0, 0)) > 0 ? 1.f : -1.f;
        const vec3 at = *boom == 't' ? shootAt->wheelAt(s > 0 ? 0 : 1) : shootAt->position() + shootAt->rotation() * (*boom == 'c' ? vec3(cap.x * s, cap.y, cap.z) : vec3(half.x * s, 0, half.z * 0.7f));
        const vec3 r = at - vec3(cam.pos); camYaw = std::atan2(r.x, r.z); camPitch = std::atan2(r.y, glm::length(vec2(r.x, r.z))); input->a.aim = true; input->a.fire = gameTime > 7.0 && !shootAt->wrecked && std::fmod(gameTime, 0.6) < 0.1;
        if (*boom == 'e' && shootAt->damaged() && input->a.fire) LOGI("boom: engine %.2f, body %.2f, health %.0f", shootAt->damaged()->engineWear, shootAt->damaged()->bodyWear, shootAt->health);
    }
    if (static float say = 0; boom && (say += dt) > 1.f) { say = 0; for (auto& e : vehicles) if (float d = glm::length(e.v->position() - pp); d < 45.f && (e.v->flats || e.v->health < Vehicle::HEALTH)) LOGI("boom %.1f: %s %.0f m, health %.0f, flat %d, wrecked %d, speed %.1f", gameTime, e.v->def.id.c_str(), d, e.v->health, e.v->flats, e.v->wrecked, e.v->speed()); }
}

// A pump, whole or burnt out. The middle of the whole one is the origin: 1.6 m tall, its long sides to +x and -x.
static void pumpShape(MeshBuilder& m, bool burnt) {
    const MatParams P(MAT_PAINT), M; const float g = -0.8f;
    auto tilted = [&](vec3 c, vec3 h, vec3 col, MatParams mp, vec3 turn) { m.addOrientedBox(c, h, glm::mat3_cast(glm::quat(turn)), col, mp); };
    if (!burnt) {
        const vec3 red = rgb(0xc42c22), white = rgb(0xe9e6dc), dark = rgb(0x1c2024);
        m.addBox({0, g + 0.06f, 0}, {0.40f, 0.06f, 0.30f}, rgb(0x8a8c8c), M); m.addBox({0, g + 0.47f, 0}, {0.34f, 0.35f, 0.26f}, red, P); m.addBox({0, g + 1.05f, 0}, {0.36f, 0.24f, 0.28f}, white, P);
        m.addBox({0, g + 1.46f, 0}, {0.40f, 0.13f, 0.31f}, red, P); m.addBox({0, g + 1.31f, 0}, {0.30f, 0.03f, 0.20f}, rgb(0x707478), P);
        for (float s : {-1.f, 1.f}) {
            m.addBox({s * 0.365f, g + 1.10f, 0}, {0.008f, 0.13f, 0.20f}, dark, P); m.addBox({s * 0.374f, g + 1.14f, 0}, {0.004f, 0.045f, 0.15f}, rgb(0x9ad8c0), MatParams(MAT_EMISSIVE, 1)); // price and gallons
            for (float k : {-0.10f, 0.f, 0.10f}) m.addBox({s * 0.374f, g + 1.02f, k}, {0.006f, 0.022f, 0.035f}, k == 0 ? rgb(0xe0b030) : white, M);
            m.addBox({s * 0.402f, g + 1.46f, 0}, {0.004f, 0.06f, 0.24f}, white, MatParams(MAT_EMISSIVE, 2));
            m.addBox({s * 0.36f, g + 0.80f, 0.20f}, {0.05f, 0.07f, 0.035f}, dark, M); m.addTube({s * 0.40f, g + 0.84f, 0.20f}, {s * 0.41f, g + 0.66f, 0.12f}, 0.014f, 0.010f, 6, rgb(0xa8acb0), P); // nozzle in its holster
            vec3 a(s * 0.39f, g + 0.78f, 0.22f); for (int i = 1; i <= 7; i++) { const float t = i / 7.f; const vec3 b(s * (0.39f + 0.05f * std::sin(t * PI)), g + lerpf(0.78f, 1.30f, t) - 0.52f * std::sin(t * PI), lerpf(0.22f, -0.22f, t)); m.addTube(a, b, 0.016f, 0.016f, 5, dark, M); a = b; }
        }
        return;
    }
    // what is left: the foot, one side of the case torn open and folded over, pipes, and the top lying beside it
    const vec3 soot = rgb(0x17150f) * 0.8f, char_ = rgb(0x2a2520), rust = rgb(0x5a3620), bare = rgb(0x6a625a), paint = rgb(0x6a2018); const float y = g;
    m.addBox({0, y + 0.06f, 0}, {0.40f, 0.06f, 0.30f}, char_, M);
    tilted({-0.31f, y + 0.36f, 0.02f}, {0.018f, 0.27f, 0.24f}, soot, M, {0.05f, 0.10f, 0.16f}); tilted({-0.42f, y + 0.66f, 0.04f}, {0.016f, 0.13f, 0.20f}, rust, M, {0.18f, 0.2f, 0.95f});
    tilted({0.30f, y + 0.27f, -0.05f}, {0.018f, 0.18f, 0.20f}, char_, M, {-0.08f, -0.15f, -0.30f}); tilted({0.02f, y + 0.30f, -0.25f}, {0.28f, 0.20f, 0.016f}, soot, M, {-0.28f, 0.06f, 0.10f}); tilted({0.06f, y + 0.23f, 0.25f}, {0.22f, 0.12f, 0.016f}, rust, M, {0.42f, -0.12f, -0.16f});
    tilted({-0.02f, y + 0.24f, 0}, {0.15f, 0.13f, 0.11f}, soot, M, {0.12f, 0.5f, 0.10f}); // the motor
    m.addTube({0.08f, y + 0.12f, 0.06f}, {0.13f, y + 0.72f, 0.10f}, 0.026f, 0.024f, 7, bare, P); m.addTube({0.13f, y + 0.72f, 0.10f}, {0.27f, y + 0.83f, 0.16f}, 0.024f, 0.020f, 7, bare, P); m.addTube({-0.10f, y + 0.12f, -0.08f}, {-0.16f, y + 0.54f, -0.15f}, 0.020f, 0.016f, 6, rust, M);
    for (float s : {-1.f, 1.f}) tilted({s * 0.30f, y + 0.40f, -s * 0.22f}, {0.014f, 0.36f + 0.06f * s, 0.014f}, bare * 0.6f, M, {0.10f * s, 0, -0.12f * s}); // uprights
    tilted({0.78f, y - 0.10f, 0.30f}, {0.34f, 0.035f, 0.24f}, paint, M, {0.10f, 0.7f, 0.12f}); tilted({0.70f, y - 0.05f, -0.42f}, {0.16f, 0.02f, 0.20f}, soot, M, {-0.2f, 1.9f, 0.16f}); tilted({-0.76f, y - 0.12f, -0.26f}, {0.20f, 0.015f, 0.12f}, char_, M, {0.05f, 0.4f, -0.2f});
    vec3 a(0.36f, y + 0.10f, 0.10f); for (int i = 1; i <= 9; i++) { const float t = i / 9.f; const vec3 b(0.36f + 0.9f * t, y - 0.17f + 0.27f * (1 - t) * (1 - t), 0.10f + 0.30f * std::sin(t * 5.f)); m.addTube(a, b, 0.018f, 0.018f, 5, soot, M); a = b; } // the hose, melted to the ground
}

void Game::renderBlasts() {
    if (!pumpMesh[0]) for (int k = 0; k < 2; k++) { MeshBuilder m; pumpShape(m, k); pumpMesh[k] = renderer->createMesh(m); }
    for (auto& g : gasPumps) if (const float d = glm::length(g.at - vec3(cam.pos)); d < 240.f) {
        const float turn = !g.blown ? 0.f : ((int)std::floor(g.at.x + g.at.z * 3.f) & 1) ? PI + 0.1f : -0.08f; // either way round, so that a row of them isn't one thing four times
        InstanceData i = makeInstance(glm::translate(mat4(1.f), g.at) * glm::rotate(mat4(1.f), turn, vec3(0, 1, 0)), cam.pos);
        renderer->draw(pumpMesh[g.blown], i);
    }
}

void Game::popTyre(Vehicle& v, int i) {
    if (!v.popTyre(i)) return;
    const vec3 at = v.wheelAt(i); physics.bodies().ActivateBody(v.bodyId());
    if (audioOk) audio.play(Sfx::TyrePop, at, 1.f, aiRng.range(0.92f, 1.08f));
    effects.shards(at, v.velocity(), vec3(0, 1, 0), 7, vec3(0.03f), 0.03f);
    if (&v == current) { input->rumble(0.5f, 0.7f, 260); shake = std::max(shake, 0.25f); }
}

// On a flat: next to no grip on that corner, and it drags the car round to its side.
void Game::limp(Vehicle& v, float dt) {
    const vec3 vel = v.velocity(); const float s = glm::length(vec2(vel.x, vel.z));
    for (int i = 0; i < 4; i++) if (v.flats >> i & 1) {
        v.wheelGrip[i] *= 0.46f;
        if (s < 1.5f || !v.wheel(i).contact) continue;
        v.applyImpulse(-vec3(vel.x, 0, vel.z) / s * v.def.mass * 9.81f * 0.045f * dt, v.wheelAt(i));
        if (s > 9.f && aiRng.chance(dt * 9.f) && glm::length(v.position() - vec3(cam.pos)) < 80.f) effects.impact(v.wheel(i).point, vec3(0, 1, 0), true); // the rim on the road
    }
}

void Game::crossSpikes(float dt) {
    for (auto& sk : spikes) for (auto& e : vehicles) {
        Vehicle& v = *e.v; if (v.flats == 15 || v.speed() < 1.5f || glm::length(v.position() - (sk.a + sk.b) * 0.5f) > 24.f) continue;
        const vec2 a(sk.a.x, sk.a.z), ab = vec2(sk.b.x, sk.b.z) - a; const vec3 vel = v.velocity(); const vec2 step = vec2(vel.x, vel.z) * dt; int n = 0;
        for (int i = 0; i < 4; i++) {
            if (v.flats >> i & 1) continue;
            const vec3 w = v.wheelAt(i); if (std::fabs(w.y - sk.a.y) > 1.2f) continue;
            const float len = glm::length(step); const int parts = 1 + (int)(len / 0.3f);
            for (int k = 0; k <= parts; k++) { // back along this frame's travel, so that nobody is too fast for it
                const vec2 q = vec2(w.x, w.z) - step * ((float)k / parts); const float t = clampf(glm::dot(q - a, ab) / std::max(glm::dot(ab, ab), 1e-3f), 0.f, 1.f);
                if (glm::length(a + ab * t - q) < 0.38f) { popTyre(v, i); n++; break; }
            }
        }
        if (!n) continue;
        if (&v == current) showToast("Spike strip! Your tires are shredded. A garage can fix them", 4.f);
        if (getenv("BK_POLICE_TRACE") || getenv("BK_BOOM")) LOGI("spike strip: %s%s loses %d, flat %d", v.def.id.c_str(), e.police ? " (police)" : "", n, v.flats);
    }
}
