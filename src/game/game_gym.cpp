// Training as it looks: running on the belt, working the bag, and the bag's answer. What a set is worth is counted by city::Training.
#include "game/game.h"

void Game::gymPose(HumanPose& p, mat4& root) {
    GymLook& G = gymLook; const bool on = gym.remaining > 0 && !current;
    const float dt = clampf((float)(gameTime - G.at), 0.f, 0.05f); G.at = gameTime;
    static HumanPose work; // a body of its own: the player's stands still as far as the world is concerned
    if (!on) { G.station = 0; return; }
    if (G.station != gym.station) { G.station = gym.station; G.turn = 0; G.blow = 0; G.rate = 0; work = HumanPose{}; work.seed = p.seed; }
    G.turn = std::min(1.f, G.turn + dt * 2.5f); const auto& V = cityData.venue; const auto at = gym.station == 1 ? V.cardio : V.bag;
    const vec3 have(root[3]), want(at.x, have.y + (gym.station == 1 ? 0.065f : 0.f), at.z + (gym.station == 1 ? 0.10f : 0.f)); const float k = smoothstepf(0.f, 1.f, G.turn), yaw = player.yaw + wrapAngle(PI - player.yaw) * k; // both face the back of the room
    if (G.turn >= 1.f) player.yaw = PI;
    root = glm::translate(mat4(1.f), glm::mix(have, want, k)) * glm::rotate(mat4(1.f), yaw, vec3(0, 1, 0)); work.time = (float)gameTime; work.girth = p.girth;
    if (gym.station == 1) { G.rate += ((gym.remaining < 1.2f ? 1.4f : 4.3f) - G.rate) * expDecay(1.8f, dt); work.advance(dt, vec3(0, 0, -G.rate), PI); work.tired = saturate(1.f - gym.remaining / 6.f) * 0.6f; }
    else {
        static const int WORK[] = {ST_JAB, ST_JAB, ST_CROSS, ST_JAB, ST_HOOK, ST_BODY, ST_CROSS}; work.wantFists = 1; work.advance(dt, vec3(0), PI);
        if (!work.striking() && gym.remaining > 0.5f && G.turn >= 1.f) { const int b = WORK[G.blow % 7]; work.strikeOut(b, b == ST_JAB ? 1 : G.blow & 1); G.blow++; }
        if (work.struck()) { G.rate += 1.5f; if (audioOk) audio.play(Sfx::Punch, want + vec3(0, 1.3f, -0.7f), 0.8f, 0.82f); }
    }
    const bool noHead = p.noHead; p = work; p.noHead = noHead;
}

void Game::renderGym() {
    const auto& V = cityData.venue; if (!airport.ready || !V.enabled) return;
    const vec3 top(V.bag.x, 2.f + 2.72f, V.bag.z - 0.78f - 0.02f); if (glm::length(top - vec3(cam.pos)) > 40.f) return;
    if (!gymLook.bag) { MeshBuilder m; const MatParams im(MAT_DEFAULT, 0, 9), ip(MAT_PAINT, 0, 9); for (int i = 0; i < 4; i++) { const float a = i * PI / 2 + .4f; m.addTube({0, -.25f, 0}, {std::cos(a) * .14f, -.72f, std::sin(a) * .14f}, .007f, .007f, 5, rgb(0xb0b4b8), ip); } m.addTube({0, 0, 0}, {0, -.25f, 0}, .012f, .012f, 6, rgb(0xb0b4b8), ip); m.addCylinder({0, -1.92f, 0}, .175f, 1.20f, 20, rgb(0x8c2420), im); for (float y : {-.80f, -1.30f, -1.80f}) m.addCylinder({0, y, 0}, .179f, .045f, 20, rgb(0x1a1a1c), im); gymLook.bag = renderer->createMesh(m); }
    static double was = 0; const float dt = clampf((float)(gameTime - was), 0.f, 0.05f); was = gameTime; GymLook& G = gymLook;
    if (gym.station != 1 || gym.remaining <= 0) { G.rate += (-G.swing * 7.5f - G.rate * 1.1f) * dt; G.swing += G.rate * dt; G.swing = clampf(G.swing, -.5f, .5f); } // a weight on a chain
    renderer->draw(G.bag, makeInstance(glm::translate(mat4(1.f), top) * glm::rotate(mat4(1.f), G.swing, vec3(1, 0, 0)), cam.pos));
}
