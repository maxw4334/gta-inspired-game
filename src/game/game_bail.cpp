// Leaving a car the hard way, and being knocked off one's feet: door open, jump, a limp tumble that costs what it should,
// and up again. Also which side of a car there is room to use.
#include "game/game.h"
#include <algorithm>

int Game::doorSide(const Vehicle& v) {
    const float hw = v.def.size.x * 0.5f;
    for (int side : {0, 1}) {
        const vec3 out = v.rotation() * vec3(side ? -1.f : 1.f, 0, 0);
        bool room = true;
        for (float z : {-0.5f, 0.35f, 0.95f}) for (float y : {0.1f, 0.6f}) { // the door swings through here, and somebody stands in it
            RayHit h = physics.castRay(v.position() + v.rotation() * vec3(0, y, z), out, hw + (z > 0.9f ? 0.75f : 0.95f), false, v.bodyId());
            if (h.hit && (h.body.IsInvalid() || physics.bodies().GetMotionType(h.body) == JPH::EMotionType::Static || vehicleForBody(h.body))) room = false;
        }
        if (room) return side;
    }
    return -1;
}

void Game::bailOut(int side) {
    if(dev.belt) { showToast("Unfasten seatbelt before bailing out"); return; }
    vec3 at = current->doorPosition(side);
    transfer = SeatTransfer::make(*current, side, at, player.yaw, false, 0.55f);
    if (side == 1) transfer.slideOver(current->rotation() * vec3(current->def.seat.x * 2.f, 0, 0), 0.25f);
    transfer.dive = current->speed() > 5.5f;
    exitCar = current;
    tumble = {}; tumble.leaving = true;
    current->flingDoor(side);
    if (audioOk) audio.play(Sfx::DoorOpen, at);
}

void Game::startTumble(const BonePose& bp, vec3 at, quat q, vec3 vel, float toll) {
    if (playerRag > 0) ragdolls.release(playerRag);
    playerRag = ragdolls.spawn(bp, at, q, 1.f, player.outfit.female, vel, vec3(0), true);
    tumble = {};
    if (playerRag <= 0) { playerRag = 0; return; }
    tumble.down = true; tumble.toll = toll; tumble.speed = glm::length(vel);
    player.setEnabled(false);
    player.pose.aim = 0; player.pose.speed = 0; player.pose.move = vec2(0); player.pose.airborne = 0;
}

void Game::endTumble() {
    if (tumble.down) player.setEnabled(true);
    player.pose.ground = 0; player.pose.crouch = 0; player.pose.hasYaw = false;
    tumble = {};
}

void Game::updateTumble(float dt) {
    if (tumble.leaving) {
        if (!current || transfer.remaining <= 0 || wastedTimer >= 0 || bustedTimer >= 0) { tumble.leaving = false; return; }
        const float t = transfer.duration - transfer.remaining - transfer.hold;
        if (t < 0.36f) return;
        // out of the door
        Vehicle* v = current; const int side = transfer.side; const vec3 vel = v->velocity(); const float speed = v->speed();
        transfer.seat = vec3(v->bodyMatrix(1.f) * vec4(v->def.seat * vec3(side ? -1.f : 1.f, 1, 1), 1));
        transfer.threshold = SeatTransfer::make(*v, side, v->doorPosition(side), 0, false).threshold;
        BonePose bp; mat4 root; HumanPose up; transfer.solve(bp, root, up, player.outfit.female);
        const vec3 out = v->rotation() * vec3(side ? -1.f : 1.f, 0, 0);
        transfer.remaining = 0; tumble.leaving = false;
        exitVehicle(side);
        v->setInput({0, 0, 0, false}, 1.f / 60.f); // rolls on by itself
        playerHitCooldown = 1.5f; exitCar = nullptr;
        if (speed < 5.5f) { player.launch(vel + out * 1.f); return; } // slow enough to stay on their feet
        const float over = speed - 5.f;
        LOGI("Bailed out at %.0f mph", speed * 2.237f);
        startTumble(bp, vec3(root[3]) + out * 0.25f, glm::quat_cast(root), vel * 0.95f + out * 2.8f + vec3(0, 1.3f, 0), 1.3f * over + 0.045f * over * over);
        return;
    }
    if (!tumble.down) return;
    if (playerRag > 0) {
        tumble.t += dt;
        const vec3 pelvis = ragdolls.point(playerRag, B_PELVIS), vel = ragdolls.velocity(playerRag);
        const float speed = glm::length(vel), lost = tumble.speed - glm::length(vec2(vel.x, vel.z)); // along the ground: landing has its own price
        RayHit g = physics.castRay(pelvis + vec3(0, 0.3f, 0), vec3(0, -1, 0), 4.f, true);
        const float ground = g.hit ? g.point.y : pelvis.y - 0.15f;
        player.follow(vec3(pelvis.x, g.hit ? ground : pelvis.y - 0.15f, pelvis.z), player.yaw, vel);
        if (!tumble.landed && (pelvis.y - ground < 0.45f || tumble.t > 1.2f)) { // comes down: most of it here, the rest as they slide and roll
            tumble.landed = true; tumble.owed = tumble.toll * 0.4f;
            if (audioOk) audio.play(Sfx::Fall, pelvis);
            if (tumble.toll > 0) hurtPlayer(tumble.toll * 0.6f, vec3(0), false);
            shake = std::min(1.f, shake + 0.02f * tumble.speed);
        }
        if (tumble.landed && tumble.owed > 0 && speed > 1.5f) { float d = std::min(tumble.owed, tumble.toll * dt * 0.5f); tumble.owed -= d; if (wastedTimer < 0 && !opts.god) { playerHealth -= d; if (playerHealth <= 0) hurtPlayer(1.f, vec3(0), false); } }
        if (tumble.t > 0.5f && lost > 7.f) { // into something solid
            hurtPlayer((lost - 7.f) * 4.f, vec3(0), false);
            if (audioOk) audio.play(Sfx::Bump, pelvis);
        }
        tumble.speed = glm::length(vec2(vel.x, vel.z));
        if (wastedTimer >= 0) return; // stays down
        if (pelvis.y < -2.f) { ragdolls.release(playerRag); playerRag = 0; endTumble(); player.teleport(pelvis, player.yaw); return; } // the sea sees to the rest
        if (tumble.t > 1.2f && (ragdolls.resting(playerRag) || (tumble.t > 2.5f && speed < 0.5f) || tumble.t > 9.f)) {
            auto from = std::make_shared<BonePose>();
            ragdolls.pose(playerRag, 1.f, *from);
            vec3 pos(pelvis.x, ground, pelvis.z); float yaw = 0;
            riseFrom(*from, pelvis, ragdolls.point(playerRag, B_HEAD), ground, 1.f, 1.f, player.pose, pos, yaw);
            ragdolls.release(playerRag); playerRag = 0;
            LOGI("Up again after %.1f s, health %.0f", tumble.t, playerHealth);
            tumble.lying = from; tumble.fall = 1.f; tumble.low = pelvis.y - 0.75f - ground;
            player.follow(pos, yaw, vec3(0)); player.pose.hasYaw = false;
        }
        return;
    }
    if (!tumble.lying || wastedTimer >= 0 || bustedTimer >= 0) { const vec3 at = player.position(); const float yaw = player.yaw; endTumble(); player.teleport(at + vec3(0, 0.05f, 0), yaw); return; }
    tumble.fall -= dt / (playerHealth < 35.f ? 2.1f : 1.5f);
    player.pose.time += dt;
    risePose(player.pose, tumble.fall);
    if (tumble.fall <= 0) { const vec3 at = player.position(); const float yaw = player.yaw; endTumble(); player.teleport(at + vec3(0, 0.05f, 0), yaw); }
}
