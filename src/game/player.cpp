#include "game/player.h"
#include "game/pace.h"
#include "game/vehicle.h"
#include <Jolt/Physics/Collision/Shape/CapsuleShape.h>
#include <Jolt/Physics/Collision/Shape/RotatedTranslatedShape.h>

using namespace JPH;

void Player::init(Physics& p, vec3 pos, float yw) {
    phys = &p;
    RefConst<Shape> capsule = RotatedTranslatedShapeSettings(Vec3(0, 0.9f, 0), Quat::sIdentity(), new CapsuleShape(0.55f, 0.35f)).Create().Get();
    Ref<CharacterVirtualSettings> s = new CharacterVirtualSettings;
    s->mShape = capsule;
    s->mMaxSlopeAngle = DegreesToRadians(50.f);
    s->mSupportingVolume = Plane(Vec3::sAxisY(), -0.3f);
    s->mMass = 80.f;
    s->mMaxStrength = 200.f;
    s->mCharacterPadding = 0.02f;
    s->mInnerBodyShape = capsule;
    s->mInnerBodyLayer = Layers::PERSON;
    character = new CharacterVirtual(s, toJR(pos), Quat::sIdentity(), 0, p.system());
    curPos = prevPos = pos;
    yaw = prevYaw = yw;
    outfit = {rgb(0xc89c80), rgb(0xe8e2d0), rgb(0x2c3a55), rgb(0xf0f0f0), rgb(0x2a1e16)};
    outfit.top = TOP_TEE; outfit.beard = 0.35f; outfit.hairStyle = HAIR_SHORT;
    ownLook = outfit;
    pose.seed = 0.5f;
}

void Player::shutdown() { character = nullptr; }

HumanPose Player::poseAt(float a) const {
    HumanPose p = pose;
    const HumanPose& q = prevPose;
    if (p.phase >= q.phase && p.phase - q.phase < 1.5f) p.phase = lerpf(q.phase, p.phase, a);
    p.move = glm::mix(q.move, p.move, a); p.accel = glm::mix(q.accel, p.accel, a); p.carry = glm::mix(q.carry, p.carry, a); p.halt = lerpf(q.halt, p.halt, a);
    for (int i = 0; i < Kick::N; i++) p.kick.a[i] = lerpf(q.kick.a[i], p.kick.a[i], a);
    p.bank = lerpf(q.bank, p.bank, a); p.airborne = lerpf(q.airborne, p.airborne, a); p.land = lerpf(q.land, p.land, a);
    p.time = lerpf(q.time, p.time, a); p.sink = lerpf(q.sink, p.sink, a);
    for (int i = 0; i < 2; i++) { p.plant[i] = glm::mix(q.plant[i], p.plant[i], a); p.plantYaw[i] = lerpf(q.plantYaw[i], p.plantYaw[i], a); }
    if (p.mo.k > 0 && q.mo.k > 0) {
        for (int i = 0; i < MOCAP_JOINTS; i++) p.mo.q[i] = glm::normalize(q.mo.q[i] * ((glm::dot(q.mo.q[i], p.mo.q[i]) < 0 ? -1.f : 1.f) * (1 - a)) + p.mo.q[i] * a);
        p.mo.hip = glm::mix(q.mo.hip, p.mo.hip, a); p.mo.reach = lerpf(q.mo.reach, p.mo.reach, a); p.mo.side = lerpf(q.mo.side, p.mo.side, a); p.mo.k = lerpf(q.mo.k, p.mo.k, a);
    }
    return p;
}

float Player::interpYaw(float a) const { return prevYaw + wrapAngle(yaw - prevYaw) * a; }

void Player::teleport(vec3 pos, float yw) {
    character->SetPosition(toJR(pos));
    character->SetLinearVelocity(Vec3::sZero());
    curPos = prevPos = pos; yaw = prevYaw = yw; verticalVel = 0; feet.reset(pose);
}

void Player::launch(vec3 v) { velocity = v; character->SetLinearVelocity(toJ(v)); }
void Player::follow(vec3 pos, float yw, vec3 v) { curPos = prevPos = pos; yaw = prevYaw = yw; velocity = v; }

void Player::setEnabled(bool on) {
    enabled = on;
    // Park the character far away while in a vehicle so its inner body does not collide.
    if (!on) character->SetPosition(RVec3(0, -500, 0));
}

namespace {
// Rotate through a reversal instead of mixing opposite velocity vectors.
// Brake before a hard cut and let the ground acceleration limit carry momentum.
struct GroundStep { float heading, speed; };
GroundStep groundStep(float yaw, float remaining, float fast, float speed) {
    const float angle = std::fabs(remaining);
    const float cut = std::clamp((angle - 0.55f) / 2.05f, 0.f, 1.f);
    const float brake = cut * cut * (3.f - 2.f * cut);
    const float lead = std::clamp(remaining * (0.65f - 0.55f * fast), -0.44f, 0.44f);
    return {yaw + lead * (1.f - brake), speed * (1.f - 0.96f * brake)};
}
}

void Player::fixedUpdate(float dt, vec2 move, bool sprint, bool jump, bool strafe, float faceYaw) {
    if (!enabled) return;
    prevPos = curPos; prevYaw = yaw; prevPose = pose;
    float mag = std::min(1.f, glm::length(move));
    float speed = pace::speedFor(mag);
    if (sprint && mag > 0.3f && !strafe) {
        // Preserve base sprint. Fitness adds a rechargeable burst.
        speed = pace::SPRINT*(1.f+.08f*conditioning*endurance);
        endurance=std::max(0.f,endurance-dt/(8.f+8.f*conditioning));
    } else endurance=std::min(1.f,endurance+dt*.13f);
    if (pose.limp > 0) speed = std::min(speed, lerpf(pace::SPRINT, pace::HURT, pose.limp)); // badly hurt, there is no running it off
    if (strafe) speed = std::min(speed, pace::STRAFE);
    character->UpdateGroundVelocity();
    bool grounded = character->GetGroundState() == CharacterBase::EGroundState::OnGround;
    vec3 desired(0);
    if (mag > 0.01f) {
        vec2 d = move / glm::length(move);
        desired = vec3(d.x, 0, d.y) * speed;
        if (!strafe) {
            // The faster he goes the wider he turns: at a run he goes where he faces, slowing down to come about.
            float off = wrapAngle(std::atan2(d.x, d.y) - yaw), fast = saturate((glm::length(vec2(velocity.x, velocity.z)) - 1.5f) / 4.f);
            float most = lerpf(pace::TURN_SLOW, pace::TURN_FAST, fast) * dt;
            yaw += clampf(off * expDecay(12.f, dt), -most, most);
            if (grounded) {
                const auto step = groundStep(yaw, wrapAngle(std::atan2(d.x, d.y) - yaw), fast, speed);
                desired = vec3(std::sin(step.heading), 0, std::cos(step.heading)) * step.speed;
            }
        }
    }
    if (driven > 0) desired = glm::mix(desired, vec3(drive.x, 0, drive.y), saturate(driven));
    if (strafe) yaw += clampf(wrapAngle(faceYaw - yaw) * expDecay(14.f, dt), -pace::FACE * dt, pace::FACE * dt);
    yaw = wrapAngle(yaw);
    vec3 cur = fromJ(character->GetLinearVelocity());
    const vec3 ground = grounded && phys->carries(character->GetGroundBodyID()) ? fromJ(character->GetGroundVelocity()) : vec3(0); carried = vec3(ground.x, 0, ground.z); // on the deck of a ship
    vec3 horiz = vec3(cur.x, 0, cur.z) - carriedBefore; carriedBefore = carried;
    // a body has weight: it takes a couple of steps to get going and to pull up
    // Off the stick he runs it out: the harder part of the braking first, then the last step or two at walking pace.
    const bool stopping = glm::dot(desired, desired) < 0.04f; const float going = glm::length(horiz);
    vec3 push = (desired - horiz) * saturate((!grounded ? 3.f : stopping ? 7.f : 11.f) * dt);
    const float most = (glm::dot(desired, desired) > glm::dot(horiz, horiz) ? pace::OFF : stopping ? lerpf(pace::STOP_SLOW, pace::STOP_FAST, saturate((going - 0.8f) / 3.5f)) : pace::ROUND) * dt;
    if (driven > 0) push = glm::mix(push, desired - horiz, saturate(driven * 14.f * dt)); // a lunge has the legs behind it
    else if (float l = glm::length(push); l > most) push *= most / l;
    horiz += push;
    if (grounded) {
        verticalVel = std::min(0.f, cur.y);
        if (jump && jumpCooldown <= 0) { verticalVel = 5.2f; jumpCooldown = 0.4f; }
    }
    verticalVel += phys->gravity.y * dt;
    if (grounded && verticalVel < 0) verticalVel = -0.5f; // stick to ground on slopes/steps
    jumpCooldown -= dt;
    character->SetLinearVelocity(toJ(horiz + carried + vec3(0, verticalVel, 0)));

    CharacterVirtual::ExtendedUpdateSettings us;
    us.mStickToFloorStepDown = Vec3(0, -0.5f, 0);
    us.mWalkStairsStepUp = Vec3(0, 0.45f, 0);
    character->ExtendedUpdate(dt, toJ(phys->gravity), us,
        phys->system()->GetDefaultBroadPhaseLayerFilter(Layers::PERSON),
        phys->system()->GetDefaultLayerFilter(Layers::PERSON), {}, {}, *phys->temp());
    curPos = fromJ(Vec3(character->GetPosition()));
    velocity = fromJ(character->GetLinearVelocity());
    float hspeed = glm::length(vec2(velocity.x, velocity.z));
    (void)hspeed;
    airTime = grounded ? 0.f : airTime + dt;
    pose.airborne += ((airTime > 0.08f ? 1.f : 0.f) - pose.airborne) * saturate(10 * dt); // ignore a step off a kerb
    pose.stroke += dt * (2.0f + 2.3f * std::min(pose.speed, 2.6f)) * (pose.swim > 0 ? 1.f : 0.f);
    pose.time += dt; pose.girth = girthOf(outfit);
    // from the ground covered, not the speed asked for: legs stop when a wall does the stopping
    vec3 went = (curPos - prevPos) / dt - carried;
    pose.stride += ((stopping && going > 0.05f ? lerpf(0.42f, 1.f, saturate((going - 0.6f) / 3.f)) : 1.f) - pose.stride) * expDecay(12.f, dt); // pulling up, the steps get short and quick
    pose.advance(dt, glm::length(vec2(went.x, went.z)) < 12.f ? went : velocity, yaw);
    {
        const vec2 lf(std::cos(yaw), -std::sin(yaw)), fw(std::sin(yaw), std::cos(yaw)), w(desired.x, desired.z);
        const float turn = wrapAngle(yaw - prevYaw) / dt; // only this on-foot tick, including after a vehicle exit
        const mocap::Style how = pose.limp > 0.3f ? (pose.woundSide > 0 ? mocap::LimpL : mocap::LimpR) : mocap::Street;
        mover.step(pose, vec2(glm::dot(w, lf), glm::dot(w, fw)), clampf(turn, -2.6f, 2.6f) * (1.f - 0.5f * saturate(std::fabs(turn) / 8.f)), how, pose.airborne > 0.5f || pose.seat > 0 || pose.swim > 0.3f ? 0.f : 1.f, dt, 12.f);
        if (static const bool tell = getenv("BK_MOCAP_TRACE") != nullptr; tell) LOGI("mocap take %d frame %.1f cost %.2f jumps %d speed %.2f want %.2f reach %.2f k %.2f down %d", mover.take(), mover.frame(), mover.cost, mover.jumps, pose.speed, glm::length(w), pose.mo.reach, pose.mo.k, pose.mo.down);
    }
    feet.step(skeleton(outfit.female), pose, curPos, yaw, dt);
    // fell out of the world (e.g. into deep water): put back on land is handled by the game
}

void Player::postPhysics() {}
