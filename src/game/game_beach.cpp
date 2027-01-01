// People on the sand: on loungers and towels, and along the water's edge. They are only drawn, and cost nothing when far off;
// at the first shot, or a car coming at them, each gets up as one of the town's pedestrians and runs.
#include "game/game.h"

void Game::renderBeach() {
    const auto& B = world.data.bathers; const vec3 eye(cam.pos); if (B.empty()) { peds.noises.clear(); return; }
    if (bathers.size() != B.size()) { bathers.assign(B.size(), 2); bathersBack.assign(B.size(), 0.0); }
    const float now = hour; const int when = (int)now; const bool wet = weather.rainAt(vec2(eye.x, eye.z)) > 0.15f;
    const float crowd = wet ? 0.f : now < 7 || now > 20.5f ? 0.02f : now < 10 ? 0.25f : now < 17 ? 0.72f : 0.45f;
    const vec3 me = player.position(); const Vehicle* car = current;
    for (size_t i = 0; i < B.size(); i++) {
        const auto& b = B[i]; const float d = glm::length(b.pos - eye); if (d > 170.f) { bathers[i] = 2; continue; } // settled anew the next time one comes by
        Rng q(hash2i((int)(b.pos.x * 10), (int)(b.pos.z * 10), 4711));
        if (bathers[i] == 2) { Rng c(hash2i((int)i, when / 3, 977)); bathers[i] = gameTime > bathersBack[i] && c.chance(crowd * (b.kind == WorldData::Bather::Shore ? 0.9f : 1.f)); }
        if (!bathers[i]) continue;
        Outfit o = peds.someone(q); o.hat = q.chance(0.25f) ? HAT_STRAW : q.chance(0.15f) ? HAT_CAP : HAT_NONE; o.shades = q.chance(0.5f); o.mask = false; o.vest = false;
        o.bottom = BOT_SHORTS; o.shoe = SHOE_SNEAKER; o.shoes = o.skin; o.top = q.chance(0.55f) ? TOP_TANK : q.chance(0.4f) ? TOP_FLORAL : TOP_TEE; // beach clothes, and barefoot
        static const uint32_t C[] = {0xd8553f, 0x2f8fa8, 0xe8b04a, 0x3f7f62, 0xd97b8e, 0x355c8a, 0xf1ebdc}; o.pants = rgb(C[q.irange(0, 6)]); o.shirt = rgb(C[q.irange(0, 6)]); if (!o.female && q.chance(0.6f)) { o.top = TOP_TANK; o.shirt = o.skin; }
        bool run = car && glm::length(car->position() - b.pos) < 5.f && glm::length(car->velocity()) > 2.f; vec3 from = car ? car->position() : me;
        for (auto& n : peds.noises) if (glm::length(n.at - b.pos) < n.radius) { run = true; from = n.at; }
        if (run) { bathers[i] = 0; bathersBack[i] = gameTime + 240; if (peds.peds.size() < 70) peds.spawnFleeing(vec3(b.pos.x, world.data.heightAt(b.pos.x, b.pos.z), b.pos.z), from, &o); continue; }
        if (glm::dot(b.pos - eye, cam.forward) < -4.f) continue;
        HumanPose p; p.seed = q.range(0, 10); p.time = (float)gameTime + p.seed * 7; p.girth = girthOf(o); mat4 root = glm::translate(mat4(1.f), b.pos) * glm::rotate(mat4(1.f), b.yaw, vec3(0, 1, 0));
        switch (b.kind) {
        case WorldData::Bather::Lounger: p.cover = 1; p.coverKind = 0; p.coverSide = q.chance(0.5f) ? 1.f : -1.f; p.lookPitch = 0.1f; root = root * glm::translate(mat4(1.f), vec3(0, 0.37f, -0.15f)) * glm::rotate(mat4(1.f), -0.45f, vec3(1, 0, 0)); break;
        case WorldData::Bather::Flat: root = root * glm::translate(mat4(1.f), vec3(0, 0.50f, 0.85f)) * glm::rotate(mat4(1.f), -PI * 0.5f, vec3(1, 0, 0)); p.time = p.seed; break;
        case WorldData::Bather::Towel: root = root * glm::translate(mat4(1.f), vec3(0, 0.14f, 0.85f)) * glm::rotate(mat4(1.f), -PI * 0.5f, vec3(1, 0, 0)); p.time = p.seed; break;
        case WorldData::Bather::Sat: p.ground = 1; p.groundKind = 1; p.groundSide = q.chance(0.5f) ? 1.f : -1.f; break;
        case WorldData::Bather::Shore: p.trait = q.chance(0.4f) ? 4 : 0; p.lookYaw = std::sin((float)gameTime * 0.3f + p.seed) * 0.5f; break;
        }
        drawHuman(*renderer, root, p, o, cam.pos);
    }
    peds.noises.clear();
}
