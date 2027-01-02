#pragma once
#include "game/hit_feedback.h"
#include "game/physics.h"
#include "game/mocap.h"
#include <Jolt/Physics/Character/CharacterVirtual.h>

class Player {
public:
    float conditioning=0, endurance=1;
    void init(Physics& phys, vec3 pos, float yaw);
    void shutdown();
    // moveDir: world-space desired direction (xz), magnitude 0..1
    // strafe: keep facing faceYaw (aiming) and move slower
    void fixedUpdate(float dt, vec2 moveDir, bool sprint, bool jump, bool strafe = false, float faceYaw = 0);
    void postPhysics();
    void teleport(vec3 pos, float yaw);
    void launch(vec3 vel);             // already moving: out of a rolling car
    void follow(vec3 pos, float yaw, vec3 vel); // while disabled: where the body has got to
    void setEnabled(bool on);          // disabled while driving (body removed from the world)
    vec3 position() const { return curPos; }
    vec3 interpPosition(float a) const { return glm::mix(prevPos, curPos, a); }
    float interpYaw(float a) const;
    float yaw = 0;
    HumanPose pose;
    hit_feedback::History woundStamps;
    HumanPose poseAt(float a) const; // legs and lean matched to interpPosition(a): stepping them at 60 Hz under a body drawn faster drags the feet
    Outfit outfit, ownLook; // the second: what they start the story in
    bool enabled = true;
    vec3 velocity{0};
    vec2 drive{0}; float driven = 0;   // 0..1 carried along at that speed (world xz, m/s) instead of where the stick says: into a blow, or back from one
    bool grounded() const { return airTime < 0.1f; }
    JPH::BodyID innerBody() const { return character ? character->GetInnerBodyID() : JPH::BodyID(); }

private:
    HumanPose prevPose; FootPlanter feet; mocap::Mover mover; float yawWas = 0;
    Physics* phys = nullptr;
    vec3 carried{0}, carriedBefore{0}; // by the ground he stands on
    JPH::Ref<JPH::CharacterVirtual> character;
    vec3 prevPos{0}, curPos{0};
    float prevYaw = 0;
    float verticalVel = 0;
    float jumpCooldown = 0, airTime = 0;
};
