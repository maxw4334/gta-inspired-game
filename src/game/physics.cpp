#include "game/physics.h"
#include <mutex>
#include "world/worldgen.h"
#include <Jolt/RegisterTypes.h>
#include <Jolt/Core/Factory.h>
#include <Jolt/Physics/Collision/Shape/BoxShape.h>
#include <Jolt/Physics/Collision/Shape/CapsuleShape.h>
#include <Jolt/Physics/Collision/Shape/HeightFieldShape.h>
#include <Jolt/Physics/Collision/Shape/StaticCompoundShape.h>
#include <Jolt/Physics/Body/BodyCreationSettings.h>
#include <Jolt/Physics/Collision/RayCast.h>
#include <Jolt/Physics/Collision/CastResult.h>
#include <Jolt/Physics/Collision/NarrowPhaseQuery.h>
#include <thread>

using namespace JPH;

namespace {
namespace BPL { constexpr BroadPhaseLayer NON_MOVING(0); constexpr BroadPhaseLayer MOVING(1); constexpr uint NUM = 2; }

class ObjectLayerPairFilterImpl final : public ObjectLayerPairFilter {
public:
    bool ShouldCollide(ObjectLayer a, ObjectLayer b) const override {
        if (a == Layers::DOOR || b == Layers::DOOR) { const ObjectLayer o = a == Layers::DOOR ? b : a; return o == Layers::RAGDOLL || o == Layers::PERSON; }
        if (a == Layers::NON_MOVING) return b != Layers::NON_MOVING;
        if (a == Layers::LITTER || b == Layers::LITTER) return b == Layers::NON_MOVING;
        if (a == Layers::RAGDOLL) return b == Layers::NON_MOVING || b == Layers::MOVING;
        if (b == Layers::RAGDOLL) return a == Layers::MOVING;
        return true;
    }
};
// A body under a car must not trip the car up: ragdolls feel cars, cars don't feel ragdolls.
class SoftBodies final : public ContactListener {
    static void scale(const Body& a, const Body& b, ContactSettings& s) {
        if (a.GetObjectLayer() == Layers::RAGDOLL && b.GetObjectLayer() == Layers::MOVING) s.mInvMassScale2 = s.mInvInertiaScale2 = 0.f;
        if (b.GetObjectLayer() == Layers::RAGDOLL && a.GetObjectLayer() == Layers::MOVING) s.mInvMassScale1 = s.mInvInertiaScale1 = 0.f;
    }
    void note(const Body& a, const Body& b, const ContactManifold& m, bool fresh) {
        auto solid = [](const Body& x) { return x.GetObjectLayer() == Layers::MOVING || x.GetObjectLayer() == Layers::NON_MOVING; };
        if (!solid(a) || !solid(b) || m.mRelativeContactPointsOn1.empty()) return;
        RVec3 at = m.GetWorldSpaceContactPointOn1(0);
        vec3 rel = fromJ(a.GetPointVelocity(at) - b.GetPointVelocity(at)), n = fromJ(m.mWorldSpaceNormal);
        Touch c;
        c.speed = glm::dot(rel, n); c.slide = glm::length(rel - n * c.speed); c.fresh = fresh;
        if (c.speed < 1.2f && c.slide < 2.f) return;
        c.a = a.GetID(); c.b = b.GetID(); c.normal = n;
        // the points furthest apart matter most: take them evenly from the outline
        int k = (int)m.mRelativeContactPointsOn1.size(); c.n = std::min(k, 8);
        for (int i = 0; i < c.n; i++) { RVec3 q = m.GetWorldSpaceContactPointOn1((uint)(i * k / c.n)); c.p[i] = vec3(q.GetX(), q.GetY(), q.GetZ()); }
        std::lock_guard<std::mutex> l(lock); // called from several threads at once
        if (contacts.size() < 256) contacts.push_back(c);
    }
    void OnContactAdded(const Body& a, const Body& b, const ContactManifold& m, ContactSettings& s) override { scale(a, b, s); note(a, b, m, true); }
    void OnContactPersisted(const Body& a, const Body& b, const ContactManifold& m, ContactSettings& s) override { scale(a, b, s); note(a, b, m, false); }
    std::mutex lock;
public:
    std::vector<Touch> contacts;
};
class BPLayerInterfaceImpl final : public BroadPhaseLayerInterface {
public:
    uint GetNumBroadPhaseLayers() const override { return BPL::NUM; }
    BroadPhaseLayer GetBroadPhaseLayer(ObjectLayer l) const override { return l == Layers::NON_MOVING ? BPL::NON_MOVING : BPL::MOVING; }
#if defined(JPH_EXTERNAL_PROFILE) || defined(JPH_PROFILE_ENABLED)
    const char* GetBroadPhaseLayerName(BroadPhaseLayer l) const override { return l == BPL::NON_MOVING ? "NON_MOVING" : "MOVING"; }
#endif
};
class ObjectVsBroadPhaseLayerFilterImpl final : public ObjectVsBroadPhaseLayerFilter {
public:
    bool ShouldCollide(ObjectLayer l, BroadPhaseLayer b) const override {
        if (l == Layers::NON_MOVING) return b == BPL::MOVING;
        return true;
    }
};
}

struct Physics::Impl {
    BPLayerInterfaceImpl bpl;
    ObjectVsBroadPhaseLayerFilterImpl ovb;
    ObjectLayerPairFilterImpl olp;
    SoftBodies soft;
};

Physics::Physics() = default;
Physics::~Physics() = default;

bool Physics::init() {
    RegisterDefaultAllocator();
    Factory::sInstance = new Factory();
    RegisterTypes();
    impl = std::make_unique<Impl>();
    tempAlloc = std::make_unique<TempAllocatorImpl>(32 * 1024 * 1024);
    int threads = std::max(1, (int)std::thread::hardware_concurrency() - 2);
    jobs = std::make_unique<JobSystemThreadPool>(cMaxPhysicsJobs, cMaxPhysicsBarriers, std::min(threads, 6));
    sys = std::make_unique<PhysicsSystem>();
    sys->Init(65536, 0, 65536, 16384, impl->bpl, impl->ovb, impl->olp);
    sys->SetContactListener(&impl->soft);
    sys->SetGravity(toJ(gravity));
    return true;
}

void Physics::shutdown() {
    sys.reset(); jobs.reset(); tempAlloc.reset(); impl.reset();
    UnregisterTypes();
    delete Factory::sInstance; Factory::sInstance = nullptr;
}

void Physics::takeContacts(std::vector<Touch>& out) { out.clear(); out.swap(impl->soft.contacts); }

void Physics::step(float dt) { sys->Update(dt, 1, tempAlloc.get(), jobs.get()); }

BodyID Physics::addHeightfield(const std::vector<float>& h, int n, float origin, float step) {
    HeightFieldShapeSettings s(h.data(), Vec3(origin, 0, origin), Vec3(step, 1, step), (uint32)n);
    s.mBlockSize = 4;
    auto res = s.Create();
    if (res.HasError()) { LOGE("Heightfield: %s", res.GetError().c_str()); return {}; }
    BodyCreationSettings b(res.Get(), RVec3::sZero(), Quat::sIdentity(), EMotionType::Static, Layers::NON_MOVING);
    b.mFriction = 0.9f;
    return bodies().CreateAndAddBody(b, EActivation::DontActivate);
}

BodyID Physics::addStaticBoxes(const std::vector<CollisionBox>& boxes) {
    if (boxes.empty()) return {};
    StaticCompoundShapeSettings cs;
    int n = 0;
    for (auto& b : boxes) {
        if (b.post || b.fence) continue; // those have bodies of their own
        n++;
        vec3 hh = glm::max(b.half, vec3(0.06f));
        cs.AddShape(toJ(b.center), toJ(b.rot), new BoxShape(toJ(hh), 0.05f));
    }
    if (!n) return {};
    auto res = cs.Create();
    if (res.HasError()) { LOGE("Compound: %s", res.GetError().c_str()); return {}; }
    BodyCreationSettings bs(res.Get(), RVec3::sZero(), Quat::sIdentity(), EMotionType::Static, Layers::NON_MOVING);
    bs.mFriction = 0.7f;
    return bodies().CreateAndAddBody(bs, EActivation::DontActivate);
}

BodyID Physics::addMovingBoxes(const std::vector<CollisionBox>& boxes, vec3 at, quat rot) { // a ship: goes where it is told, and carries who stands on it
    StaticCompoundShapeSettings cs; for (auto& b : boxes) cs.AddShape(toJ(b.center), toJ(b.rot), new BoxShape(toJ(glm::max(b.half, vec3(0.06f))), 0.05f)); auto res = cs.Create(); if (res.HasError()) { LOGE("Moving boxes: %s", res.GetError().c_str()); return {}; }
    BodyCreationSettings bs(res.Get(), toJR(at), toJ(rot), EMotionType::Kinematic, Layers::MOVING); bs.mFriction = 0.8f; return bodies().CreateAndAddBody(bs, EActivation::Activate);
}
void Physics::moveBody(BodyID id, vec3 to, quat rot, float dt) { if (id.IsInvalid()) return; const vec3 at = fromJ(Vec3(bodies().GetPosition(id))); if (glm::length(at - to) > 5.f) bodies().SetPositionRotationAndVelocity(id, toJR(to), toJ(rot), Vec3::sZero(), Vec3::sZero()); else bodies().MoveKinematic(id, toJR(to), toJ(rot), dt); }
bool Physics::carries(BodyID id) { return !id.IsInvalid() && bodies().GetMotionType(id) == EMotionType::Kinematic; }

BodyID Physics::addPost(vec3 center, vec3 half) {
    BodyCreationSettings bs(new BoxShape(toJ(half), 0.05f), toJR(center), Quat::sIdentity(), EMotionType::Static, Layers::NON_MOVING);
    bs.mFriction = 0.5f;
    return bodies().CreateAndAddBody(bs, EActivation::DontActivate);
}

BodyID Physics::addFallingPost(vec3 foot, float height, vec3 vel, vec3 spin, bool light) {
    BodyCreationSettings bs(new CapsuleShape(height * 0.5f - 0.12f, light ? 0.05f : 0.11f), toJR(foot + vec3(0, height * 0.5f, 0)), Quat::sIdentity(), EMotionType::Dynamic, Layers::LITTER); // the ground stops it and nothing else: a traffic light rode along on a roof
    bs.mOverrideMassProperties = EOverrideMassProperties::CalculateInertia; bs.mMassPropertiesOverride.mMass = light ? 18.f : 110.f;
    bs.mFriction = 0.7f; bs.mRestitution = 0.15f; bs.mAngularDamping = 0.35f;
    BodyID id = bodies().CreateAndAddBody(bs, EActivation::Activate);
    bodies().SetLinearAndAngularVelocity(id, toJ(vel), toJ(spin));
    return id;
}

void Physics::setDoor(BodyID& id, const CollisionBox* b, bool heavy) { // heavy: stands in the way of cars as well
    if (!b) { removeBody(id); id = BodyID(); return; }
    if (id.IsInvalid()) {
        BodyCreationSettings bs(new BoxShape(toJ(b->half), 0.02f), toJR(b->center), toJ(b->rot), EMotionType::Kinematic, heavy ? Layers::MOVING : Layers::DOOR);
        bs.mFriction = 0.4f; id = bodies().CreateAndAddBody(bs, EActivation::DontActivate);
    } else bodies().SetPositionAndRotationWhenChanged(id, toJR(b->center), toJ(b->rot), EActivation::DontActivate);
}

void Physics::removeBody(BodyID id) { if (id.IsInvalid()) return; bodies().RemoveBody(id); bodies().DestroyBody(id); }
void Physics::bodyPose(BodyID id, vec3& p, quat& q) {
    RVec3 jp; Quat jq; bodies().GetPositionAndRotation(id, jp, jq);
    p = vec3(jp.GetX(), jp.GetY(), jp.GetZ()); q = fromJ(jq);
}

namespace {
class IgnoreBodyFilter final : public BodyFilter {
public:
    BodyID ignore;
    bool ShouldCollide(const BodyID& id) const override { return id != ignore; }
};
}

namespace {
class NoRagdolls final : public ObjectLayerFilter {
public:
    bool ShouldCollide(ObjectLayer l) const override { return l != Layers::RAGDOLL && l != Layers::LITTER && l != Layers::DOOR; } // bullets ask Game::doorRay about doors
};
}

RayHit Physics::castRay(vec3 from, vec3 dir, float maxDist, bool staticOnly, BodyID ignore) {
    RayHit out;
    RRayCast ray(toJR(from), toJ(dir * maxDist));
    RayCastResult res;
    SpecifiedBroadPhaseLayerFilter bpStatic(BPL::NON_MOVING);
    SpecifiedObjectLayerFilter olStatic(Layers::NON_MOVING);
    BroadPhaseLayerFilter bpAll;
    NoRagdolls olAll;
    IgnoreBodyFilter bf; bf.ignore = ignore;
    bool hit = sys->GetNarrowPhaseQuery().CastRay(ray, res,
        staticOnly ? (const BroadPhaseLayerFilter&)bpStatic : bpAll,
        staticOnly ? (const ObjectLayerFilter&)olStatic : olAll, bf);
    if (hit) {
        out.hit = true;
        out.fraction = res.mFraction;
        out.point = from + dir * (maxDist * res.mFraction);
        out.body = res.mBodyID;
        BodyLockRead lock(sys->GetBodyLockInterface(), res.mBodyID);
        if (lock.Succeeded()) out.normal = fromJ(lock.GetBody().GetWorldSpaceSurfaceNormal(res.mSubShapeID2, ray.GetPointOnRay(res.mFraction)));
    }
    return out;
}
