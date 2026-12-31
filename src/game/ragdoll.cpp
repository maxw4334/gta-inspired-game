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

static bool sound(vec3 v) { return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z) && std::fabs(v.x) < 1e5f && std::fabs(v.y) < 1e5f && std::fabs(v.z) < 1e5f; }
static bool sound(quat q) { const float l = glm::dot(q, q); return std::isfinite(l) && l > 0.5f && l < 2.f; }

int Ragdolls::spawn(const BonePose& bp, vec3 pos, quat rq, float s, bool female, vec3 vel, vec3 kick, bool alive, bool out) {
    // One number that is none, and the joint solver never comes back: the game stands still for good.
    if (!sound(vel)) { LOGE("ragdoll: bad velocity"); vel = vec3(0); } if (!sound(kick)) { LOGE("ragdoll: bad kick"); kick = vec3(0); }
    if (!sound(pos) || !sound(rq)) { LOGE("ragdoll: bad place %f %f %f, %f %f %f %f", pos.x, pos.y, pos.z, rq.w, rq.x, rq.y, rq.z); return 0; }
    for (int i = 0; i < BONE_COUNT; i++) if (!sound(bp.b[i].p) || !sound(bp.b[i].q)) { LOGE("ragdoll: bad bone %d: %f %f %f, %f %f %f %f", i, bp.b[i].p.x, bp.b[i].p.y, bp.b[i].p.z, bp.b[i].q.w, bp.b[i].q.x, bp.b[i].q.y, bp.b[i].q.z); return 0; }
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
    // Someone hit by a car is thrown. Anyone else loses their legs first: the knees go, the hips drop, the arms fall.
    d->alive = alive; d->life = alive ? 3.2f : d->id % 3 == 0 ? 2.6f : 0.45f; // some of the dying take a moment over it
    if (out) d->life = 0;
    d->lift = std::max(0.f, vel.y + kick.y) + 0.9f;
    d->manner = d->id % 4; // 0 on the spot, 1 back onto the seat, 2 forward onto the knees, 3 twisting to one side
    d->slump = glm::length(vel) < 7.f && glm::length(kick) < 6.f ? 0.55f : 0.f;
    if (vec3 way(kick.x + vel.x * 0.6f, 0, kick.z + vel.z * 0.6f); d->slump > 0 && glm::length(way) > 0.9f) { d->push = way; d->slump = 0.30f; } // carried over by it, no kneeling first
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
        bs.mLinearDamping = 0.12f; bs.mAngularDamping = 0.45f;
        bs.mMaxLinearVelocity = 45.f; bs.mMaxAngularVelocity = 22.f;
        if (d->slump > 0) bs.mGravityFactor = 0.80f; // legs that give way still hold some of it: people sink, they are not dropped
        // the kick lands on the upper body, so people fold and turn instead of sliding off like a plank
        float share = i == P_CHEST ? 1.f : i == P_HEAD ? 0.68f : i == P_PELVIS ? 0.24f :
                      i >= P_THIGH_L ? 0.06f : 0.38f;
        vec3 initial = vel + kick * share;
        // For low energy hits the pelvis drops and one knee buckles first.
        if (d->slump > 0) {
            if (d->manner == 3 && (i == P_CHEST || i == P_HEAD || i == P_PELVIS)) bs.mAngularVelocity = Vec3(0, (d->id & 4 ? 3.2f : -3.2f), 0);
            if (i == P_UARM_L || i == P_FARM_L || i == P_UARM_R || i == P_FARM_R) initial.y -= 1.2f;
            bool left = (d->id & 1) != 0;
            if (i == P_PELVIS) initial.y -= 0.6f;
            if (i == P_CHEST) initial.y -= 0.2f;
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
        c.mSwingMotorSettings = c.mTwistMotorSettings = MotorSettings(2.4f, 0.8f, 0.f, 40.f); // muscle: a spring and a damper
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
        bool knee = parent >= P_THIGH_L;
        c.mMotorSettings = MotorSettings(knee ? 3.2f : 2.f, 0.9f, 0.f, knee ? 85.f : 9.f);
        auto* h = static_cast<HingeConstraint*>(c.Create(*bodies[parent], *bodies[child]));
        d->joints.push_back(h); d->bends.push_back(h);
        if (d->slump > 0) {
            static const float KNEE[4] = {1.9f, 1.5f, 1.7f, 1.2f};
            bool lead = (parent == P_THIGH_L || parent == P_UARM_L) == ((d->id & 1) != 0);
            h->SetMotorState(EMotorState::Position);
            h->SetTargetAngle(knee ? KNEE[d->manner] * (lead ? 1.f : 0.72f) : lead ? -0.5f : -0.9f);
        }
    };
    const vec3 dn(0, -1, 0), up(0, 1, 0);
    swing(P_PELVIS, P_CHEST, B_SPINE, up, up, 0.60f, 0.45f, 0.45f, 4.f);
    swing(P_CHEST, P_HEAD, B_NECK, up, up, 0.65f, 0.55f, 0.8f, 2.5f);
    swing(P_CHEST, P_UARM_L, B_UARM_L, vec3(0.75f, -0.55f, 0.40f), dn, 1.45f, 1.45f, 0.9f, 1.5f);
    swing(P_CHEST, P_UARM_R, B_UARM_R, vec3(-0.75f, -0.55f, 0.40f), dn, 1.45f, 1.45f, 0.9f, 1.5f);
    hinge(P_UARM_L, P_FARM_L, B_FARM_L, -2.45f, 0.02f, 1.f); hinge(P_UARM_R, P_FARM_R, B_FARM_R, -2.45f, 0.02f, 1.f);
    swing(P_PELVIS, P_THIGH_L, B_THIGH_L, vec3(0.20f, -0.80f, 0.55f), dn, 1.05f, 0.55f, 0.45f, 4.f);
    swing(P_PELVIS, P_THIGH_R, B_THIGH_R, vec3(-0.20f, -0.80f, 0.55f), dn, 1.05f, 0.55f, 0.45f, 4.f);
    d->core = {d->joints[0], d->joints[1], d->joints[6], d->joints[7]};
    hinge(P_THIGH_L, P_SHIN_L, B_SHIN_L, -0.02f, 2.4f, 1.1f); hinge(P_THIGH_R, P_SHIN_R, B_SHIN_R, -0.02f, 2.4f, 1.1f);
    for (int i = 0; i < N; i++) bi.AddBody(d->body[i], EActivation::Activate);
    for (auto& j : d->joints) phys->system()->AddConstraint(j);
    dolls.push_back(std::move(d));
    return dolls.back()->id;
}

void Ragdolls::freeze(Doll& d) {
    if (d.frozen) return;
    for (auto& j : d.joints) phys->system()->RemoveConstraint(j);
    d.joints.clear(); d.bends.clear(); d.core = {}; d.tensed = false; d.slump = d.settle = 0;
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

void Ragdolls::strike(int h, Bone b, vec3 at, vec3 dv) {
    Doll* d = find(h);
    if (!d || d->frozen) return;
    BodyInterface& bi = phys->bodies();
    const int k = partOf(b), up = k == P_PELVIS || k == P_CHEST ? -1 : k == P_HEAD || k == P_UARM_L || k == P_UARM_R ? P_CHEST : k == P_THIGH_L || k == P_THIGH_R ? P_PELVIS : k - 1;
    const float m = std::min(MASS[k], 9.f); // the same bullet throws an arm further than a chest
    bi.AddImpulse(d->body[k], toJ(dv * m), toJR(at));
    if (up >= 0) bi.AddLinearVelocity(d->body[up], toJ(dv * std::min(0.5f, m / MASS[up])));
    bi.ActivateBodies(d->body.data(), N);
    d->quiet = 0;
}

void Ragdolls::hurtAt(int h, Bone b, float awake) {
    if (Doll* d = find(h); d && !d->frozen) { d->wound = partOf(b); d->woundedAt = d->age; if (d->alive) d->life = std::max(d->life, awake); }
}

// How much muscle is left in a leg (0 left, 1 right): next to none in the first second after a shot, then too little to stand on.
float Ragdolls::legLeft(const Doll& d, int side) {
    const int thigh = side ? P_THIGH_R : P_THIGH_L;
    return d.wound == thigh || d.wound == thigh + 1 ? lerpf(0.12f, 0.45f, saturate((d.age - d.woundedAt - 0.8f) / 1.2f)) : 1.f;
}

// What a body does by itself on the way down, with a few weak pulls on the hands and the motors in the knees. Nothing here
// keeps anyone up; it only makes the fall theirs.
void Ragdolls::reflexes(Doll& d, float dt) {
    BodyInterface& bi = phys->bodies();
    d.life -= dt;
    const float k = saturate(d.life / 0.6f) * (d.alive ? 1.f : 0.65f), s = d.scale;
    const Xf& ch = d.cur[P_CHEST];
    vec3 v = fromJ(bi.GetLinearVelocity(d.body[P_CHEST])); float sp = glm::length(v);
    if (sp < 1.1f) d.landed += dt; else if (sp > 2.5f) d.landed = 0;
    vec3 front = ch.q * vec3(0, 0, 1), right = ch.q * vec3(-1, 0, 0), topw = ch.q * vec3(0, 1, 0);
    const bool thrown = sp > 6.5f, down = d.landed > 0.15f;
    if (!down && (int)(d.age * 20.f) != (int)((d.age - dt) * 20.f)) {
        vec3 to = glm::normalize(v + vec3(0, -1.2f, 0));
        RayHit h = phys->castRay(ch.p, to, (0.75f + sp * 0.12f) * s, true);
        d.near_ = h.hit; if (h.hit) d.surface = h.point;
    }
    for (int i = 0; i < 2; i++) {
        const int F = i ? P_FARM_R : P_FARM_L; const float side = i ? 1.f : -1.f;
        const Xf& fa = d.cur[F];
        vec3 hand = fa.p + fa.q * vec3(0, -0.30f * s, 0), want; float pull = 75.f;
        if (thrown) want = d.cur[P_HEAD].p + front * (0.16f * s) + right * (side * 0.10f * s);            // arms over the face
        else if (!down) {                                                                                  // reaching for the ground they are about to meet
            vec3 to = glm::normalize(vec3(v.x, 0, v.z) + vec3(0, -0.8f - 0.5f * sp, 0));
            want = ch.p + topw * (0.14f * s) + to * (0.46f * s) + right * (side * 0.22f * s);
            if (d.near_) { // straight at it, as far as an arm goes
                vec3 r = d.surface + right * (side * 0.20f * s) - ch.p; float l = glm::length(r), most = 0.60f * s;
                want = ch.p + (l > most ? r * (most / l) : r); pull = 95.f;
            }
        } else if (d.wound >= 0 && d.wound != F && d.wound != F - 1 && (d.wound < P_THIGH_L ? i == (d.id & 1) || d.wound >= P_UARM_L : i == (d.wound >= P_THIGH_R ? 1 : 0))) { // to the wound, and it stays there
            const Xf& w = d.cur[d.wound];
            want = d.wound == P_CHEST ? w.p + w.q * vec3(0, 0.04f, 0.13f) * s : d.wound == P_PELVIS ? w.p + w.q * vec3(0, 0.12f, 0.13f) * s : w.p + w.q * vec3(0, d.wound >= P_THIGH_L ? -0.20f : -0.10f, 0.06f) * s; pull = 42.f;
        } else if (d.wound < 0 && i == (d.id & 1)) { want = ch.p - topw * (0.12f * s) + front * (0.15f * s); pull = 32.f; } // holding where it hurts
        else continue;
        vec3 f = (want - hand) * 320.f - (fromJ(bi.GetLinearVelocity(d.body[F])) - v) * 11.f;
        if (d.cur[P_PELVIS].p.y > ch.p.y + 0.12f * s) pull *= 0.3f; // upside down: no handstands
        float l = glm::length(f); if (l > pull) f *= pull / l;
        bi.AddForce(d.body[F], toJ(f * k), toJR(hand)); bi.AddForce(d.body[P_CHEST], toJ(-f * k));
    }
    if (d.slump <= 0 && d.settle <= 0) { // knees: drawn up while flying, then moving slowly with the pain
        for (size_t j = 2; j < d.bends.size(); j++) {
            auto* h = static_cast<HingeConstraint*>(d.bends[j]);
            h->SetMotorState(d.life > 0 ? EMotorState::Position : EMotorState::Off);
            h->GetMotorSettings().SetTorqueLimit((thrown ? 60.f : 24.f) * k * legLeft(d, (int)j - 2));
            h->SetTargetAngle(thrown ? 1.5f : down ? 0.75f + 0.55f * std::sin(d.age * 2.4f + j * 2.f + d.id) : 0.5f);
        }
    }
}

// Back, neck and hips pull toward what a body wants just then: curled up in the air, chin off the ground on landing, then
// drawn up around the wound. Weaker by the second, and nothing at all once life has gone.
void Ragdolls::tense(Doll& d, bool on) {
    if (!on && !d.tensed) return;
    const auto state = on ? EMotorState::Position : EMotorState::Off;
    const float k = saturate(d.life / 0.8f) * (d.alive ? 1.f : 0.6f);
    const bool thrown = glm::length(fromJ(phys->bodies().GetLinearVelocity(d.body[P_CHEST]))) > 6.5f, down = d.landed > 0.15f;
    const float pain = down ? 0.12f * std::sin(d.age * 2.1f + d.id) : 0.f;
    const float back = thrown ? 0.50f : down ? 0.38f + pain : 0.16f, neck = thrown ? 0.45f : 0.30f;
    const float knee = d.slump > 0 ? 0.55f : thrown ? 1.0f : down ? 0.75f : 0.35f;
    const float want[4] = {back, neck, -(knee + ((d.id & 1) && down ? 0.3f : 0.f)), -(knee * 0.8f)}, most[4] = {42.f, 11.f, 34.f, 34.f};
    for (int i = 0; i < 4; i++) {
        auto* c = static_cast<SwingTwistConstraint*>(d.core[i]);
        if (!c) continue;
        if (on != d.tensed) { c->SetSwingMotorState(state); c->SetTwistMotorState(state); }
        if (!on) continue;
        const float give = i >= 2 ? legLeft(d, i - 2) : 1.f;
        c->SetTargetOrientationBS(toJ(glm::angleAxis(want[i], vec3(1, 0, 0))));
        c->GetSwingMotorSettings().SetTorqueLimit(most[i] * k * give); c->GetTwistMotorSettings().SetTorqueLimit(most[i] * 0.5f * k * give);
    }
    d.tensed = on;
}

void Ragdolls::postStep(float dt) {
    BodyInterface& bi = phys->bodies();
    float close[3] = {1e9f, 1e9f, 1e9f};
    for (auto& d : dolls) if (!d->frozen && d->life > 0) {
        float x = glm::length(d->cur[0].p - watcher);
        for (float& c : close) if (x < c) std::swap(x, c);
    }
    for (auto& up : dolls) {
        Doll& d = *up;
        d.age += dt;
        if (d.frozen) continue;
        { bool ok = true; for (auto& b : d.body) { RVec3 p; Quat q; bi.GetPositionAndRotation(b, p, q); ok = ok && sound(fromJ(Vec3(p))) && sound(fromJ(q)) && sound(fromJ(bi.GetLinearVelocity(b))) && sound(fromJ(bi.GetAngularVelocity(b))); }
          if (!ok) { LOGE("ragdoll %d came apart after %.2f s", d.id, d.age); freeze(d); continue; } } // stays as it was last seen
        d.prev = d.cur;
        if (d.age < 0.45f) for (auto& b : d.body) if (const Vec3 v = bi.GetLinearVelocity(b); v.GetY() > d.lift) bi.SetLinearVelocity(b, Vec3(v.GetX(), d.lift, v.GetZ())); // squeezed out of a car door: sideways, not over the roof
        if (d.slump > 0) {
            d.slump -= dt;
            float k = saturate(d.slump / 0.25f), chest = d.cur[P_CHEST].p.y;
            for (int i : {P_FARM_L, P_FARM_R}) // hands come down off the head, or from wherever they were
                if (d.cur[i].p.y > chest - 0.15f) bi.AddForce(d.body[i], Vec3(0, -75.f * k, 0));
            // the hips drop out from under the shoulders one way or another
            vec3 fwd = d.cur[P_PELVIS].q * vec3(0, 0, 1); fwd.y = 0; fwd = glm::length(fwd) > 0.1f ? glm::normalize(fwd) : vec3(0, 0, 1);
            static const float HIP[4] = {-40, -170, 60, 10}, TOP[4] = {90, 60, 170, 60};
            const float own = glm::length(d.push) > 0 ? 0.15f : 1.f;
            bi.AddForce(d.body[P_PELVIS], toJ(fwd * (HIP[d.manner] * k * own) - vec3(0, 160.f * k, 0) - d.push * (45.f * k)));
            bi.AddForce(d.body[P_CHEST], toJ(fwd * (TOP[d.manner] * k * own) + d.push * (130.f * k)));
            if (d.slump <= 0) { // down: the legs slide out from under them instead of staying folded
                d.settle = 0.9f;
                for (size_t k = 0; k < d.bends.size(); k++) {
                    auto* h = static_cast<HingeConstraint*>(d.bends[k]);
                    h->GetMotorSettings().SetTorqueLimit(26.f);
                    h->SetTargetAngle((k & 1) ? 0.55f : 0.2f);
                }
            }
        }
        else if (d.settle > 0) {
            d.settle -= dt;
            float side = d.id & 2 ? 1.f : -1.f; // and tip off their knees to one side
            vec3 rt = d.cur[P_CHEST].q * vec3(1, 0, 0); rt.y = 0;
            if (d.cur[P_CHEST].p.y - d.cur[P_THIGH_L].p.y > 0.12f || d.cur[P_PELVIS].p.y - d.cur[P_HEAD].p.y > 0.1f) {
                bi.AddForce(d.body[P_CHEST], toJ(rt * (side * 110.f)));
                bi.AddForce(d.body[P_PELVIS], toJ(rt * (side * 90.f)));
            }
            if (d.settle <= 0) for (auto* c : d.bends) static_cast<HingeConstraint*>(c)->SetMotorState(EMotorState::Off);
        }
        tense(d, d.life > 0 && glm::length(d.cur[0].p - watcher) <= std::min(close[2], 60.f));
        if (d.life > 0) reflexes(d, dt);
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
