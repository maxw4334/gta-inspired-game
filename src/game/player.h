#pragma once
#include "game/physics.h"
#include "render/renderer.h"
#include <Jolt/Physics/Character/CharacterVirtual.h>

struct Outfit { vec3 skin, shirt, pants, shoes, hair; };

// Procedurally animated humanoid built from boxes; shared by the player and (later) pedestrians.
struct HumanPose {
    float phase = 0;      // gait cycle
    float speed = 0;      // m/s
    float airborne = 0;   // 0..1
    float time = 0;
};
void drawHuman(Renderer& r, GpuMesh* cube, const mat4& root, const HumanPose& pose, const Outfit& o, dvec3 cam);

class Player {
public:
    void init(Physics& phys, vec3 pos, float yaw);
    void shutdown();
    // moveDir: world-space desired direction (xz), magnitude 0..1
    void fixedUpdate(float dt, vec2 moveDir, bool sprint, bool jump);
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

private:
    Physics* phys = nullptr;
    JPH::Ref<JPH::CharacterVirtual> character;
    vec3 prevPos{0}, curPos{0};
    float prevYaw = 0;
    float verticalVel = 0;
    float jumpCooldown = 0;
};
