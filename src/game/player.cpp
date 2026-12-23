#include "game/player.h"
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
    s->mInnerBodyLayer = Layers::MOVING;
    character = new CharacterVirtual(s, toJR(pos), Quat::sIdentity(), 0, p.system());
    curPos = prevPos = pos;
    yaw = prevYaw = yw;
    outfit = {rgb(0xc68e6a), rgb(0xe8e2d0), rgb(0x2c3a55), rgb(0xf0f0f0), rgb(0x2a1e16)};
}

void Player::shutdown() { character = nullptr; }

float Player::interpYaw(float a) const { return prevYaw + wrapAngle(yaw - prevYaw) * a; }

void Player::teleport(vec3 pos, float yw) {
    character->SetPosition(toJR(pos));
    character->SetLinearVelocity(Vec3::sZero());
    curPos = prevPos = pos; yaw = prevYaw = yw; verticalVel = 0;
}

void Player::setEnabled(bool on) {
    enabled = on;
    // Park the character far away while in a vehicle so its inner body does not collide.
    if (!on) character->SetPosition(RVec3(0, -500, 0));
}

void Player::fixedUpdate(float dt, vec2 move, bool sprint, bool jump, bool strafe, float faceYaw) {
    if (!enabled) return;
    prevPos = curPos; prevYaw = yaw;
    float mag = std::min(1.f, glm::length(move));
    float speed = mag < 0.5f ? mag * 2.f * 2.2f : lerpf(2.2f, 5.2f, (mag - 0.5f) * 2.f);
    if (sprint && mag > 0.3f && !strafe) speed = 7.6f;
    if (strafe) speed = std::min(speed, 2.6f);
    vec3 desired(0);
    if (mag > 0.01f) {
        vec2 d = move / glm::length(move);
        desired = vec3(d.x, 0, d.y) * speed;
        if (!strafe) {
            float targetYaw = std::atan2(d.x, d.y);
            yaw += wrapAngle(targetYaw - yaw) * expDecay(12.f, dt);
        }
    }
    if (strafe) yaw += wrapAngle(faceYaw - yaw) * expDecay(25.f, dt);
    yaw = wrapAngle(yaw);
    character->UpdateGroundVelocity();
    bool grounded = character->GetGroundState() == CharacterBase::EGroundState::OnGround;
    vec3 cur = fromJ(character->GetLinearVelocity());
    vec3 horiz = vec3(cur.x, 0, cur.z);
    float accel = grounded ? 14.f : 3.f;
    horiz += (desired - horiz) * saturate(accel * dt);
    if (grounded) {
        verticalVel = std::min(0.f, cur.y);
        if (jump && jumpCooldown <= 0) { verticalVel = 5.2f; jumpCooldown = 0.4f; }
    }
    verticalVel += phys->gravity.y * dt;
    if (grounded && verticalVel < 0) verticalVel = -0.5f; // stick to ground on slopes/steps
    jumpCooldown -= dt;
    character->SetLinearVelocity(toJ(horiz + vec3(0, verticalVel, 0)));

    CharacterVirtual::ExtendedUpdateSettings us;
    us.mStickToFloorStepDown = Vec3(0, -0.5f, 0);
    us.mWalkStairsStepUp = Vec3(0, 0.45f, 0);
    character->ExtendedUpdate(dt, toJ(phys->gravity), us,
        phys->system()->GetDefaultBroadPhaseLayerFilter(Layers::MOVING),
        phys->system()->GetDefaultLayerFilter(Layers::MOVING), {}, {}, *phys->temp());
    curPos = fromJ(Vec3(character->GetPosition()));
    velocity = fromJ(character->GetLinearVelocity());
    float hspeed = glm::length(vec2(velocity.x, velocity.z));
    pose.speed = hspeed;
    pose.phase += hspeed * dt * (hspeed > 6 ? 1.55f : 1.85f);
    pose.airborne += ((grounded ? 0.f : 1.f) - pose.airborne) * saturate(10 * dt);
    pose.time += dt;
    // fell out of the world (e.g. into deep water): put back on land is handled by the game
}

void Player::postPhysics() {}

// ---------------------------------------------------------------- procedural humanoid
static void part(Renderer& r, GpuMesh* cube, const mat4& m, vec3 size, vec3 col, dvec3 cam) {
    mat4 mm = m * glm::scale(mat4(1.f), size);
    InstanceData d = makeInstance(mm, cam);
    d.color = vec4(glm::pow(col, vec3(2.2f)), 1);
    r.draw(cube, d);
}

void drawHuman(Renderer& r, GpuMesh* cube, const mat4& root, const HumanPose& p, const Outfit& o, dvec3 cam) {
    float run = saturate((p.speed - 2.f) / 4.f);
    float moving = saturate(p.speed / 1.5f);
    float s = std::sin(p.phase), c = std::cos(p.phase);
    float stride = lerpf(0.45f, 0.95f, run) * moving;
    float bob = std::fabs(std::sin(p.phase)) * 0.06f * moving * (1 + run) - 0.03f * run;
    float breathe = std::sin(p.time * 2.f) * 0.008f * (1 - moving);
    float lean = run * 0.18f;
    float air = p.airborne;
    float cr = p.crouch;
    lean += cr * 0.32f;

    mat4 pelvis = root * glm::translate(mat4(1.f), vec3(0, 0.95f + bob - cr * 0.5f, -cr * 0.12f)) * glm::rotate(mat4(1.f), s * 0.08f * moving, vec3(0, 1, 0));
    // torso
    mat4 torso = pelvis * glm::rotate(mat4(1.f), lean, vec3(1, 0, 0)) * glm::rotate(mat4(1.f), -s * 0.12f * moving, vec3(0, 1, 0));
    part(r, cube, torso * glm::translate(mat4(1.f), vec3(0, 0.28f + breathe, 0)), vec3(0.42f, 0.56f, 0.23f), o.shirt, cam);
    part(r, cube, pelvis * glm::translate(mat4(1.f), vec3(0, -0.02f, 0)), vec3(0.38f, 0.18f, 0.22f), o.pants, cam);
    // neck + head
    mat4 head = torso * glm::translate(mat4(1.f), vec3(0, 0.64f + breathe, 0.01f)) * glm::rotate(mat4(1.f), -lean * 0.6f, vec3(1, 0, 0));
    part(r, cube, torso * glm::translate(mat4(1.f), vec3(0, 0.6f, 0)), vec3(0.11f, 0.1f, 0.11f), o.skin, cam);
    part(r, cube, head * glm::translate(mat4(1.f), vec3(0, 0.07f, 0)), vec3(0.21f, 0.25f, 0.23f), o.skin, cam);
    part(r, cube, head * glm::translate(mat4(1.f), vec3(0, 0.19f, -0.02f)), vec3(0.23f, 0.07f, 0.25f), o.hair, cam);
    if (o.vest) {
        vec3 plate = o.shirt * 0.6f + vec3(0.012f);
        part(r, cube, torso * glm::translate(mat4(1.f), vec3(0, 0.3f + breathe, 0)), vec3(0.46f, 0.42f, 0.32f), plate, cam);
        part(r, cube, torso * glm::translate(mat4(1.f), vec3(0, 0.12f + breathe, 0.17f)), vec3(0.3f, 0.12f, 0.08f), plate * 1.5f, cam); // pouches
        part(r, cube, head * glm::translate(mat4(1.f), vec3(0, 0.15f, -0.02f)), vec3(0.27f, 0.17f, 0.29f), o.hair, cam);
        part(r, cube, head * glm::translate(mat4(1.f), vec3(0, 0.08f, 0.115f)), vec3(0.2f, 0.06f, 0.03f), vec3(0.02f, 0.025f, 0.03f), cam); // goggles
    }
    // arms (side -1 is the right arm: the body faces +z, so its right is -x)
    float aimAng = -PI * 0.5f - p.aimPitch;
    for (int side = -1; side <= 1; side += 2) {
        float swing = (side < 0 ? s : -s) * lerpf(0.5f, 1.1f, run) * moving;
        float elbow = lerpf(0.15f, 1.3f, run) * moving + 0.1f;
        float raise = air * 0.9f;
        float ang = swing - raise, roll = side * (0.08f + air * 0.4f), yawIn = 0;
        bool right = side < 0;
        float a = right ? p.aim : (p.twoHanded ? p.aim : 0.f);
        if (a > 0) {
            ang = lerpf(ang, aimAng + (right ? 0.f : 0.12f), a);
            elbow = lerpf(elbow, right ? 0.05f : 0.35f, a);
            roll = lerpf(roll, 0.f, a);
            yawIn = right ? 0.f : -0.55f * a; // support hand reaches across to the gun
        }
        if (right && p.punch > 0) {
            float k = std::sin(p.punch * PI);
            ang = lerpf(ang, -PI * 0.5f, k);
            elbow = lerpf(elbow, 0.1f, k);
        }
        mat4 sh = torso * glm::translate(mat4(1.f), vec3(side * 0.27f, 0.5f, 0)) * glm::rotate(mat4(1.f), yawIn, vec3(0, 1, 0)) *
                  glm::rotate(mat4(1.f), ang, vec3(1, 0, 0)) * glm::rotate(mat4(1.f), roll, vec3(0, 0, 1));
        part(r, cube, sh * glm::translate(mat4(1.f), vec3(0, -0.15f, 0)), vec3(0.13f, 0.32f, 0.13f), o.shirt, cam);
        mat4 el = sh * glm::translate(mat4(1.f), vec3(0, -0.3f, 0)) * glm::rotate(mat4(1.f), -elbow, vec3(1, 0, 0));
        part(r, cube, el * glm::translate(mat4(1.f), vec3(0, -0.14f, 0)), vec3(0.11f, 0.28f, 0.11f), o.skin, cam);
        part(r, cube, el * glm::translate(mat4(1.f), vec3(0, -0.31f, 0)), vec3(0.09f, 0.09f, 0.1f), o.skin, cam);
        if (right && p.weapon > 0) {
            // weapon in the right hand: the barrel runs along the forearm (-y), grip toward +z of the hand
            mat4 h = el * glm::translate(mat4(1.f), vec3(0, -0.33f, 0));
            vec3 metal = rgb(0x2a2c30), wood = rgb(0x6a4a2a);
            switch (p.weapon) {
            case 1: // pistol
                part(r, cube, h * glm::translate(mat4(1.f), vec3(0, -0.08f, 0.05f)), vec3(0.045f, 0.2f, 0.07f), metal, cam);
                break;
            case 2: // SMG
                part(r, cube, h * glm::translate(mat4(1.f), vec3(0, -0.1f, 0.06f)), vec3(0.06f, 0.36f, 0.1f), metal, cam);
                part(r, cube, h * glm::translate(mat4(1.f), vec3(0, -0.06f, -0.06f)), vec3(0.04f, 0.05f, 0.16f), metal, cam);
                break;
            case 3: // shotgun
                part(r, cube, h * glm::translate(mat4(1.f), vec3(0, -0.2f, 0.06f)), vec3(0.06f, 0.75f, 0.07f), metal, cam);
                part(r, cube, h * glm::translate(mat4(1.f), vec3(0, 0.22f, 0.04f)), vec3(0.06f, 0.3f, 0.1f), wood, cam);
                break;
            case 4: // rifle
                part(r, cube, h * glm::translate(mat4(1.f), vec3(0, -0.22f, 0.06f)), vec3(0.06f, 0.8f, 0.09f), metal, cam);
                part(r, cube, h * glm::translate(mat4(1.f), vec3(0, -0.08f, -0.05f)), vec3(0.04f, 0.06f, 0.2f), metal, cam);
                part(r, cube, h * glm::translate(mat4(1.f), vec3(0, 0.25f, 0.04f)), vec3(0.06f, 0.26f, 0.1f), metal, cam);
                break;
            case 5: // grenade
                part(r, cube, h * glm::translate(mat4(1.f), vec3(0, -0.04f, 0.02f)), vec3(0.08f, 0.1f, 0.08f), rgb(0x3a5a2a), cam);
                break;
            default: break;
            }
        }
    }
    // legs
    for (int side = -1; side <= 1; side += 2) {
        float ph = side < 0 ? 0.f : PI;
        float ls = std::sin(p.phase + ph), lc = std::cos(p.phase + ph);
        float thigh = ls * stride * 0.6f;
        float knee = std::max(0.f, -lc) * lerpf(0.5f, 1.5f, run) * moving + 0.05f;
        thigh -= air * 0.6f * (side < 0 ? 1.f : 0.4f);
        knee += air * 1.0f;
        // crouch: thighs come forward and the knees fold so the feet stay under the body
        // (the right leg plants its foot in front, the left kneels)
        thigh += cr * (side < 0 ? 1.25f : 0.15f);
        knee += cr * (side < 0 ? 2.1f : 1.6f);
        mat4 hip = pelvis * glm::translate(mat4(1.f), vec3(side * 0.11f, -0.05f, 0)) * glm::rotate(mat4(1.f), -thigh, vec3(1, 0, 0));
        part(r, cube, hip * glm::translate(mat4(1.f), vec3(0, -0.22f, 0)), vec3(0.17f, 0.46f, 0.18f), o.pants, cam);
        mat4 kn = hip * glm::translate(mat4(1.f), vec3(0, -0.44f, 0)) * glm::rotate(mat4(1.f), knee, vec3(1, 0, 0));
        part(r, cube, kn * glm::translate(mat4(1.f), vec3(0, -0.21f, 0)), vec3(0.14f, 0.44f, 0.15f), o.pants, cam);
        mat4 ft = kn * glm::translate(mat4(1.f), vec3(0, -0.45f, 0.05f)) * glm::rotate(mat4(1.f), -knee * 0.3f + thigh * 0.2f, vec3(1, 0, 0));
        part(r, cube, ft, vec3(0.12f, 0.09f, 0.27f), o.shoes, cam);
    }
}
