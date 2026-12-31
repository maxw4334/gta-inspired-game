#pragma once
// Thin wrapper around Jolt Physics: world setup, static geometry, queries.
#include "core/common.h"
#include <Jolt/Jolt.h>
#include <Jolt/Core/TempAllocator.h>
#include <Jolt/Core/JobSystemThreadPool.h>
#include <Jolt/Physics/PhysicsSystem.h>
#include <Jolt/Physics/Body/BodyInterface.h>
#include <memory>

namespace Layers {
constexpr JPH::ObjectLayer NON_MOVING = 0;
constexpr JPH::ObjectLayer MOVING = 1;
constexpr JPH::ObjectLayer RAGDOLL = 2; // limp bodies: hit the world and cars, not each other or people on foot
constexpr JPH::ObjectLayer PERSON = 3;  // the player's body
constexpr JPH::ObjectLayer LITTER = 4;  // a sign knocked flat: lies on the ground, and nothing trips over it
constexpr JPH::ObjectLayer DOOR = 5;    // a car door standing open: in the way of people, on their feet or falling, and of nothing else
constexpr JPH::ObjectLayer NUM = 6;
}

inline JPH::Vec3 toJ(vec3 v) { return JPH::Vec3(v.x, v.y, v.z); }
inline JPH::RVec3 toJR(vec3 v) { return JPH::RVec3(v.x, v.y, v.z); }
inline vec3 fromJ(JPH::Vec3 v) { return vec3(v.GetX(), v.GetY(), v.GetZ()); }
inline JPH::Quat toJ(quat q) { return JPH::Quat(q.x, q.y, q.z, q.w); }
inline quat fromJ(JPH::Quat q) { return quat(q.GetW(), q.GetX(), q.GetY(), q.GetZ()); }

struct CollisionBox;

struct RayHit { bool hit = false; float fraction = 1; vec3 point{0}; vec3 normal{0, 1, 0}; JPH::BodyID body; };

// Two solid things touching this step (cars against cars or the world). Normal: from a toward b.
struct Touch { JPH::BodyID a, b; vec3 p[8]; int n = 0; vec3 normal{0}; float speed = 0, slide = 0; bool fresh = false; };

class Physics {
public:
    Physics();
    ~Physics();
    bool init();
    void shutdown();
    void step(float dt);
    void takeContacts(std::vector<Touch>& out); // since the last call

    JPH::BodyID addHeightfield(const std::vector<float>& h, int n, float origin, float step);
    JPH::BodyID addStaticBoxes(const std::vector<CollisionBox>& boxes); // all of them one body
    JPH::BodyID addMovingBoxes(const std::vector<CollisionBox>& boxes, vec3 at, quat rot);
    void moveBody(JPH::BodyID id, vec3 to, quat rot, float dt); // in one step
    bool carries(JPH::BodyID id);                               // ground that takes along who stands on it
    JPH::BodyID addPost(vec3 center, vec3 half);             // a street lamp standing
    JPH::BodyID addFallingPost(vec3 foot, float height, vec3 vel, vec3 spin, bool light = false); // and one knocked down
    void setDoor(JPH::BodyID& id, const CollisionBox* box, bool heavy = false);   // puts it there, moves it, or takes it away (null)
    void removeBody(JPH::BodyID id);
    void bodyPose(JPH::BodyID id, vec3& p, quat& q);

    RayHit castRay(vec3 from, vec3 dir, float maxDist, bool staticOnly, JPH::BodyID ignore = JPH::BodyID());

    JPH::PhysicsSystem* system() { return sys.get(); }
    JPH::BodyInterface& bodies() { return sys->GetBodyInterface(); }
    JPH::TempAllocator* temp() { return tempAlloc.get(); }
    vec3 gravity{0, -9.81f, 0};

private:
    std::unique_ptr<JPH::TempAllocatorImpl> tempAlloc;
    std::unique_ptr<JPH::JobSystemThreadPool> jobs;
    std::unique_ptr<JPH::PhysicsSystem> sys;
    struct Impl;
    std::unique_ptr<Impl> impl;
};
