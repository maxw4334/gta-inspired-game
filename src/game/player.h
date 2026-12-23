#pragma once
#include "game/physics.h"
#include "render/renderer.h"
#include <Jolt/Physics/Character/CharacterVirtual.h>

struct Outfit { vec3 skin, shirt, pants, shoes, hair; bool vest = false; }; // vest: body armour and a helmet

// Procedurally animated humanoid built from boxes; shared by the player and (later) pedestrians.
struct HumanPose {
    float phase = 0;      // gait cycle
    float speed = 0;      // m/s
    float airborne = 0;   // 0..1
    float time = 0;
    float aim = 0;        // 0..1 arms raised to aim
    float aimPitch = 0;   // radians, + up
    int weapon = 0;       // WeaponId held (0 = fists / nothing)
    float punch = 0;      // 0..1 punch swing progress
    bool twoHanded = false;
    float crouch = 0;     // 0..1 knees bent, body low (cover)
};
void drawHuman(Renderer& r, GpuMesh* cube, const mat4& root, const HumanPose& pose, const Outfit& o, dvec3 cam);

class Player {
public:
    void init(Physics& phys, vec3 pos, float yaw);
    void shutdown();
    // moveDir: world-space desired direction (xz), magnitude 0..1
    // strafe: keep facing faceYaw (aiming) and move slower
    void fixedUpdate(float dt, vec2 moveDir, bool sprint, bool jump, bool strafe = false, float faceYaw = 0);
    void postPhysics();
    void teleport(vec3 pos, float yaw);
    void setEnabled(bool on);          // disabled while driving (body removed from the world)
    vec3 position() const { return curPos; }
    vec3 interpPosition(float a) const { return glm::mix(prevPos, curPos, a); }
    float interpYaw(float a) const;
    float yaw = 0;
    HumanPose pose;
    Outfit outfit;
    bool enabled = true;
    vec3 velocity{0};
    JPH::BodyID innerBody() const { return character ? character->GetInnerBodyID() : JPH::BodyID(); }

private:
    Physics* phys = nullptr;
    JPH::Ref<JPH::CharacterVirtual> character;
    vec3 prevPos{0}, curPos{0};
    float prevYaw = 0;
    float verticalVel = 0;
    float jumpCooldown = 0;
};
