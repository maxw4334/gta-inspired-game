#include "game/ragdoll.h"
#include <Jolt/Physics/Body/BodyCreationSettings.h>
#include <Jolt/Physics/Collision/Shape/CapsuleShape.h>
#include <Jolt/Physics/Collision/Shape/RotatedTranslatedShape.h>
#include <Jolt/Physics/Collision/Shape/SphereShape.h>
#include <Jolt/Physics/Constraints/HingeConstraint.h>
#include <Jolt/Physics/Constraints/SwingTwistConstraint.h>
#include <Jolt/Physics/Body/BodyLock.h>
#include <algorithm>
#include <cstdlib>

using namespace JPH;

namespace {
enum Part { P_PELVIS, P_CHEST, P_HEAD, P_UARM_L, P_FARM_L, P_UARM_R, P_FARM_R, P_THIGH_L, P_SHIN_L, P_THIGH_R, P_SHIN_R };
const Bone PART_BONE[] = {B_PELVIS, B_CHEST, B_HEAD, B_UARM_L, B_FARM_L, B_UARM_R, B_FARM_R, B_THIGH_L, B_SHIN_L, B_THIGH_R, B_SHIN_R};
const float MASS[] = {15, 22, 5, 2.4f, 2.0f, 2.4f, 2.0f, 8, 5, 8, 5};
constexpr int MAX_ACTIVE = 14;

int partOf(int b) {
    if (b == B_PELVIS || b == B_SPINE) return P_PELVIS;
    if (b == B_CHEST || b == B_NECK || b == B_CLAV_L || b == B_CLAV_R) return P_CHEST;
    if (b == B_HEAD) return P_HEAD;
    if (b == B_UARM_L) return P_UARM_L;
    if (b >= B_FARM_L && b <= B_THUMB_L) return P_FARM_L;
    if (b == B_UARM_R) return P_UARM_R;
    if (b >= B_FARM_R && b <= B_THUMB_R) return P_FARM_R;
    if (b == B_THIGH_L) return P_THIGH_L;
    if (b >= B_SHIN_L && b <= B_TOE_L) return P_SHIN_L;
    if (b == B_THIGH_R) return P_THIGH_R;
    return P_SHIN_R;
}
Xf mix(const Xf& a, const Xf& b, float t) { return {glm::mix(a.p, b.p, t), glm::slerp(a.q, b.q, t)}; }
}

Ragdolls::Doll* Ragdolls::find(int h) const {
    for (auto& d : dolls) if (d->id == h) return d.get();
    return nullptr;
}

int Ragdolls::active() const { int n = 0; for (auto& d : dolls) n += !d->frozen; return n; }

int Ragdolls::spawn(const BonePose& bp, vec3 pos, quat rq, float s, bool female, vec3 vel, vec3 kick) {
    if (active() >= MAX_ACTIVE) { // settle the longest-lying one for good
        Doll* oldest = nullptr;
        for (auto& d : dolls) if (!d->frozen && (!oldest || d->age > oldest->age)) oldest = d.get();
        if (oldest) freeze(*oldest);
    }
    if (glm::length(vec2(kick.x, kick.z)) < 0.45f) { // knees give way: always topple somewhere
        float a = nextId * 2.4f;
        kick += vec3(std::sin(a), 0.f, std::cos(a)) * 0.55f;
    }
    const Skeleton& sk = skeleton(female);
    auto d = std::make_unique<Doll>();
    d->id = nextId++; d->scale = s;
    Xf w[BONE_COUNT];
    for (int i = 0; i < BONE_COUNT; i++) w[i] = {pos + rq * (bp.b[i].p * s), glm::normalize(rq * bp.b[i].q)};
    BodyInterface& bi = phys->bodies();
    Body* bodies[N];
    for (int i = 0; i < N; i++) {
        Ref<Shape> shape;
        auto cap = [&](vec3 c, float half, float r, bool sideways) -> Ref<Shape> {
            Quat q = sideways ? Quat::sRotation(Vec3::sAxisZ(), JPH_PI * 0.5f) : Quat::sIdentity();
            return new RotatedTranslatedShape(toJ(c * s), q, new CapsuleShape(half * s, r * s));
        };
        float ua = sk.upperArm, fa = sk.foreArm + 0.12f, th = sk.thigh, sh = sk.shin + 0.05f;
        switch (i) {
        case P_PELVIS: shape = cap({0, 0.02f, -0.005f}, 0.060f, 0.105f, true); break;
        case P_CHEST: shape = cap({0, 0.10f, 0.005f}, 0.065f, 0.115f, true); break;
        case P_HEAD: shape = new RotatedTranslatedShape(toJ(vec3(0, 0.105f, 0.012f) * s), Quat::sIdentity(), new SphereShape(0.098f * s)); break;
        case P_UARM_L: case P_UARM_R: shape = cap({0, -ua * 0.5f, 0}, ua * 0.5f - 0.045f, 0.042f, false); break;
        case P_FARM_L: case P_FARM_R: shape = cap({0, -fa * 0.5f, 0}, fa * 0.5f - 0.036f, 0.036f, false); break;
        case P_THIGH_L: case P_THIGH_R: shape = cap({0, -th * 0.5f, 0}, th * 0.5f - 0.068f, 0.068f, false); break;
        default: shape = cap({0, -sh * 0.5f, 0}, sh * 0.5f - 0.048f, 0.048f, false); break;
        }
        const Xf& x = w[PART_BONE[i]];
        BodyCreationSettings bs(shape, toJR(x.p), toJ(x.q), EMotionType::Dynamic, Layers::RAGDOLL);
        bs.mOverrideMassProperties = EOverrideMassProperties::CalculateInertia;
        bs.mMassPropertiesOverride.mMass = MASS[i];
        bs.mFriction = 0.85f; bs.mRestitution = 0.02f;
        bs.mLinearDamping = 0.12f; bs.mAngularDamping = 0.9f;
        bs.mMaxLinearVelocity = 45.f; bs.mMaxAngularVelocity = 22.f;
        // the kick lands on the upper body, so people fold and turn instead of sliding off like a plank
        float share = i == P_CHEST ? 1.f : i == P_HEAD ? 0.68f : i == P_PELVIS ? 0.24f :
                      i >= P_THIGH_L ? 0.06f : 0.38f;
        vec3 initial = vel + kick * share;
        // For low energy hits the pelvis drops and one knee buckles first.
        if (glm::length(kick) < 2.f && glm::length(vel) < 7.f) {
            bool left = (d->id & 1) != 0;
            if (i == P_PELVIS) initial.y -= 1.55f;
            if (i == P_CHEST) initial.y -= 0.75f;
            if (i == P_THIGH_L || i == P_THIGH_R) {
                float bend = ((i == P_THIGH_L) == left) ? 1.25f : 0.45f;
                initial += rq * vec3(0, -0.65f, bend);
            }
        }
        bs.mLinearVelocity = toJ(initial);
        bodies[i] = bi.CreateBody(bs);
        if (!bodies[i]) { for (int k = 0; k < i; k++) bi.DestroyBody(bodies[k]->GetID()); return 0; }
        d->body[i] = bodies[i]->GetID();
        d->cur[i] = d->prev[i] = x;
    }
    for (int b = 0; b < BONE_COUNT; b++) d->rel[b] = inverse(w[PART_BONE[partOf(b)]]) * w[b];

    auto swing = [&](int parent, int child, Bone at, vec3 rest, vec3 along, float half, float half2, float twist, float friction) {
        SwingTwistConstraintSettings c;
        c.mSpace = EConstraintSpace::WorldSpace;
        c.mPosition1 = c.mPosition2 = toJR(w[at].p);
        quat pq = w[PART_BONE[parent]].q, cq = w[PART_BONE[child]].q;
        rest = glm::normalize(rest); along = glm::normalize(along);
        // the axis each body swings about: x, made square to its own twist axis
        vec3 px = glm::normalize(vec3(1, 0, 0) - rest * rest.x), cx = glm::normalize(vec3(1, 0, 0) - along * along.x);
        c.mTwistAxis1 = toJ(glm::normalize(pq * rest)); c.mPlaneAxis1 = toJ(glm::normalize(pq * px));
        c.mTwistAxis2 = toJ(glm::normalize(cq * along)); c.mPlaneAxis2 = toJ(glm::normalize(cq * cx));
        c.mPlaneHalfConeAngle = half; c.mNormalHalfConeAngle = half2;
        c.mTwistMinAngle = -twist; c.mTwistMaxAngle = twist;
        c.mMaxFrictionTorque = friction;
        d->joints.push_back(c.Create(*bodies[parent], *bodies[child]));
    };
    auto hinge = [&](int parent, int child, Bone at, float lo, float hi, float friction) {
        HingeConstraintSettings c;
        c.mSpace = EConstraintSpace::WorldSpace;
        c.mPoint1 = c.mPoint2 = toJR(w[at].p);
        quat pq = w[PART_BONE[parent]].q, cq = w[PART_BONE[child]].q;
        c.mHingeAxis1 = toJ(glm::normalize(pq * vec3(1, 0, 0))); c.mNormalAxis1 = toJ(glm::normalize(pq * vec3(0, 0, 1)));
        c.mHingeAxis2 = toJ(glm::normalize(cq * vec3(1, 0, 0))); c.mNormalAxis2 = toJ(glm::normalize(cq * vec3(0, 0, 1)));
        c.mLimitsMin = lo; c.mLimitsMax = hi;
        c.mMaxFrictionTorque = friction;
        d->joints.push_back(c.Create(*bodies[parent], *bodies[child]));
    };
    const vec3 dn(0, -1, 0), up(0, 1, 0);
    swing(P_PELVIS, P_CHEST, B_SPINE, up, up, 0.60f, 0.45f, 0.45f, 4.f);
    swing(P_CHEST, P_HEAD, B_NECK, up, up, 0.65f, 0.55f, 0.8f, 2.5f);
    swing(P_CHEST, P_UARM_L, B_UARM_L, vec3(0.75f, -0.55f, 0.40f), dn, 1.45f, 1.45f, 0.9f, 1.5f);
    swing(P_CHEST, P_UARM_R, B_UARM_R, vec3(-0.75f, -0.55f, 0.40f), dn, 1.45f, 1.45f, 0.9f, 1.5f);
    hinge(P_UARM_L, P_FARM_L, B_FARM_L, -2.45f, 0.02f, 1.f); hinge(P_UARM_R, P_FARM_R, B_FARM_R, -2.45f, 0.02f, 1.f);
    swing(P_PELVIS, P_THIGH_L, B_THIGH_L, vec3(0.20f, -0.80f, 0.55f), dn, 1.05f, 0.55f, 0.45f, 4.f);
    swing(P_PELVIS, P_THIGH_R, B_THIGH_R, vec3(-0.20f, -0.80f, 0.55f), dn, 1.05f, 0.55f, 0.45f, 4.f);
    hinge(P_THIGH_L, P_SHIN_L, B_SHIN_L, -0.02f, 2.4f, 1.1f); hinge(P_THIGH_R, P_SHIN_R, B_SHIN_R, -0.02f, 2.4f, 1.1f);
    for (int i = 0; i < N; i++) bi.AddBody(d->body[i], EActivation::Activate);
    for (auto& j : d->joints) phys->system()->AddConstraint(j);
    dolls.push_back(std::move(d));
    return dolls.back()->id;
}

void Ragdolls::freeze(Doll& d) {
    if (d.frozen) return;
    for (auto& j : d.joints) phys->system()->RemoveConstraint(j);
    d.joints.clear();
    BodyInterface& bi = phys->bodies();
    for (auto& b : d.body) { bi.RemoveBody(b); bi.DestroyBody(b); }
    d.prev = d.cur;
    d.frozen = true;
}

void Ragdolls::release(int h) {
    for (size_t i = 0; i < dolls.size(); i++)
        if (dolls[i]->id == h) { freeze(*dolls[i]); dolls.erase(dolls.begin() + i); return; }
}
void Ragdolls::clear() { while (!dolls.empty()) release(dolls.back()->id); }

void Ragdolls::push(int h, vec3 dv) {
    Doll* d = find(h);
    if (!d || d->frozen) return;
    BodyInterface& bi = phys->bodies();
    for (int i = 0; i < N; i++) bi.AddLinearVelocity(d->body[i], toJ(dv * (i == P_CHEST ? 1.2f : 0.9f)));
    bi.ActivateBodies(d->body.data(), N);
    d->quiet = 0;
}

void Ragdolls::postStep(float dt) {
    BodyInterface& bi = phys->bodies();
    for (auto& up : dolls) {
        Doll& d = *up;
        d.age += dt;
        if (d.frozen) continue;
        d.prev = d.cur;
        float fastest = 0;
        for (int i = 0; i < N; i++) {
            RVec3 p; Quat q;
            bi.GetPositionAndRotation(d.body[i], p, q);
            d.cur[i] = {fromJ(Vec3(p)), fromJ(q)};
            if (glm::dot(d.cur[i].q, d.prev[i].q) < 0) d.cur[i].q = -d.cur[i].q;
            fastest = std::max(fastest, bi.GetLinearVelocity(d.body[i]).Length());
        }
        if (static const bool trace = getenv("BK_RAG_TRACE") != nullptr; trace) {
            // how far the knees and elbows have come apart, and how it's settling
            float gap = 0;
            const int J[][2] = {{B_UARM_L, B_FARM_L}, {B_UARM_R, B_FARM_R}, {B_THIGH_L, B_SHIN_L}, {B_THIGH_R, B_SHIN_R}};
            float len[4] = {0, 0, 0, 0};
            for (int k = 0; k < 4; k++) {
                len[k] = glm::length(d.cur[partOf(J[k][0])].p - d.cur[partOf(J[k][1])].p);
                if (d.age <= dt * 1.5f) d.len[k] = len[k];
                gap = std::max(gap, std::fabs(len[k] - d.len[k]));
            }
            d.worst = std::max(d.worst, gap);
            if ((int)(d.age * 2) != (int)((d.age - dt) * 2)) LOGI("rag %d age %.1f fastest %.2f gap %.3f worst %.3f y %.2f", d.id, d.age, fastest, gap, d.worst, d.cur[0].p.y);
        }
        d.quiet = fastest < 0.25f ? d.quiet + dt : 0.f;
        if (d.quiet > 1.0f || d.age > 20.f || d.cur[0].p.y < -30.f) freeze(d);
    }
}

bool Ragdolls::pose(int h, float alpha, BonePose& out) const {
    Doll* d = find(h);
    if (!d) return false;
    Xf part[N];
    for (int i = 0; i < N; i++) part[i] = d->frozen ? d->cur[i] : mix(d->prev[i], d->cur[i], alpha);
    for (int b = 0; b < BONE_COUNT; b++) out.b[b] = part[partOf(b)] * d->rel[b];
    // the back and neck bend between their two bodies
    out.b[B_SPINE].q = glm::slerp(out.b[B_SPINE].q, part[P_CHEST].q * glm::conjugate(d->rel[B_CHEST].q), 0.35f);
    out.b[B_NECK].q = glm::slerp(out.b[B_NECK].q, part[P_HEAD].q, 0.45f);
    for (auto& b : out.b) b.p /= d->scale;
    out.gun = out.b[B_HAND_R];
    return true;
}

float Ragdolls::scale(int h) const { Doll* d = find(h); return d ? d->scale : 1.f; }
vec3 Ragdolls::point(int h, Bone b) const {
    Doll* d = find(h);
    return d ? d->cur[partOf(b)].p : vec3(0);
}
vec3 Ragdolls::velocity(int h) const {
    Doll* d = find(h);
    return !d || d->frozen ? vec3(0) : (d->cur[P_PELVIS].p - d->prev[P_PELVIS].p) * 60.f;
}
bool Ragdolls::resting(int h) const { Doll* d = find(h); return !d || d->frozen || d->quiet > 0.35f; }
