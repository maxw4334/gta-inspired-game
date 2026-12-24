#pragma once
// People: skeleton, procedural animation, generated body / clothing meshes and the draw call.
// Body frame: faces +z, up +y, so the body's LEFT is +x and its RIGHT is -x.
#include "core/common.h"
#include "render/renderer.h"

enum Bone : uint8_t {
    B_PELVIS, B_SPINE, B_CHEST, B_NECK, B_HEAD,
    B_CLAV_L, B_UARM_L, B_FARM_L, B_TWIST_L, B_HAND_L, B_FING1_L, B_FING2_L, B_THUMB_L,
    B_CLAV_R, B_UARM_R, B_FARM_R, B_TWIST_R, B_HAND_R, B_FING1_R, B_FING2_R, B_THUMB_R,
    B_THIGH_L, B_SHIN_L, B_FOOT_L, B_TOE_L,
    B_THIGH_R, B_SHIN_R, B_FOOT_R, B_TOE_R,
    BONE_COUNT
};
static_assert(BONE_COUNT <= MAX_SKIN_BONES, "skin instance size");

struct Xf { vec3 p{0}; quat q{1, 0, 0, 0}; };
inline Xf operator*(const Xf& a, const Xf& b) { return {a.p + a.q * b.p, a.q * b.q}; }
inline Xf inverse(const Xf& a) { quat i = glm::conjugate(a.q); return {i * -a.p, i}; }

// Joint transforms. Limb bones run along their local -y; identity rotation = standing with the arms hanging.
struct BonePose { Xf b[BONE_COUNT]; Xf gun; };

// Proportions and the bind pose the meshes are built in (arms and legs spread so parts don't touch).
struct Skeleton {
    float shoulderX, shoulderY, hipX, hipY;
    float upperArm, foreArm, thigh, shin, ankleH;
    float pelvisY, spineY, chestY, neckY, headY;
    float armSpread, legSpread;
    Xf bind[BONE_COUNT];
    void build();
};
const Skeleton& skeleton(bool female);

enum Top : uint8_t { TOP_TEE, TOP_SHIRT, TOP_HOODIE, TOP_TANK, TOP_JACKET, TOP_POLO, TOP_FLORAL, TOP_STRIPED, TOP_UNIFORM, TOP_TACTICAL, TOP_SUIT, TOP_SCRUBS };
enum Bottom : uint8_t { BOT_JEANS, BOT_SLACKS, BOT_SHORTS, BOT_SKIRT };
enum Shoe : uint8_t { SHOE_SNEAKER, SHOE_BOOT, SHOE_DRESS };
enum Hair : uint8_t { HAIR_NONE, HAIR_BUZZ, HAIR_SHORT, HAIR_QUIFF, HAIR_CURLY, HAIR_AFRO, HAIR_LONG, HAIR_BOB, HAIR_PONY, HAIR_BUN };
enum Hat : uint8_t { HAT_NONE, HAT_CAP, HAT_POLICE, HAT_HELMET, HAT_BEANIE };

struct Outfit {
    vec3 skin{0.7f}, shirt{1}, pants{0.2f}, shoes{1}, hair{0.1f};
    bool vest = false; // body armour
    bool female = false;
    uint8_t face = 0;  // 0..2
    uint8_t top = TOP_TEE, bottom = BOT_JEANS, shoe = SHOE_SNEAKER, hairStyle = HAIR_SHORT, hat = HAT_NONE;
    bool shades = false, goggles = false;
    float beard = 0;      // 0..1 stubble to full
    float build = 0;      // -1 slim .. 1 heavy
    vec3 shirt2{0.95f}, hatColor{0.1f}, eyes{0.25f, 0.15f, 0.08f};
};

struct HumanPose {
    bool noHead = false;  // seen through their own eyes
    float phase = 0;      // gait cycle, 2*pi = one stride (two steps)
    float speed = 0;      // m/s
    float airborne = 0;   // 0..1
    float time = 0;
    float aim = 0;        // 0..1 weapon raised
    float aimPitch = 0;   // radians, + up
    int weapon = 0;       // WeaponId held (0 = fists / nothing)
    float punch = 0;      // 0..1 punch / throw progress
    bool twoHanded = false;
    float crouch = 0;     // 0..1
    // smoothed by advance()
    vec2 move{0};         // velocity in the body frame (x = left, y = forward)
    vec2 accel{0};        // leaning into speed changes
    float bank = 0;       // leaning into turns
    float lastYaw = 0; bool hasYaw = false;
    float land = 0, wasAir = 0; // knees absorb a landing
    float recoil = 0;     // 1 at the shot, decays
    float hit = 0;        // flinch, decays
    float reload = -1;    // 0..1 while reloading
    float lookYaw = 0, lookPitch = 0; // head, relative to the body
    float handsUp = 0;    // 0..1 surrender
    float dive = 0;       // 0..1 flat tackle
    float seed = 0;       // makes people differ
    uint8_t trait = 0;    // 0 nothing, 1 on the phone, 2 brisk arms, 3 hands in pockets
    int punchArm = 0;
    float seat = 0;       // 1 = sat in a car: the root is at the hips, not the feet
    float seatDrop = 0.3f; // height of the hips above the floor
    float steer = 0;      // hands on the wheel, -1..1 (+ right); passengers rest theirs on their knees
    bool driving = false;

    // Moves the gait and the smoothed state on. vel is world space.
    void advance(float dt, vec3 vel, float yaw);
};

void solveHuman(const Skeleton& sk, const HumanPose& p, BonePose& out);
// Where the gun's muzzle is in world space for this pose.
vec3 humanMuzzle(const mat4& root, const Skeleton& sk, const HumanPose& p);
float muzzleLength(int weapon);
float strideLength(float speed);
float dutyFactor(float speed);

// Someone off the street.
Outfit randomPerson(Rng& r);
Outfit policeOutfit(Rng& r, bool swat);
// Meshes are generated once at start-up (needs the renderer).
void initHumans(Renderer& r, bool lowEnd);
void shutdownHumans(Renderer& r);
GpuMesh* poolMesh(); // an uneven flat puddle, about 1 m across
void drawHuman(Renderer& r, const mat4& root, const HumanPose& pose, const Outfit& o, dvec3 cam);
// Same, with the bones already worked out in the root's space (ragdolls).
void drawHumanPosed(Renderer& r, const mat4& root, const BonePose& bones, const HumanPose& pose, const Outfit& o, dvec3 cam);

#include "game/clip_motion.h"
// A copied seat transform also works after the car has been released.
struct SeatTransfer {
    vec3 seat{0}, threshold{0}, start{0};
    float yaw = 0, startYaw = 0, drop = 0.3f, remaining = 0, duration = 0.5f;
    bool entering = false;
    void tick(float dt) { remaining = remaining > dt ? remaining - dt : 0.f; }
    void draw(Renderer& r, const Outfit& outfit, dvec3 cam, float scale = 1.f) const {
        float t = remaining / duration;
        if (!entering) t = 1.f - t;
        float walk = street_motion::fold((1.f - t) / 0.36f);
        float stand = street_motion::fold(t / (entering ? 0.64f : 1.f));
        float bend = 4.f * stand * (1.f - stand);
        HumanPose sitting{}, up{};
        sitting.seat = 1; sitting.seatDrop = drop;
        up.crouch = bend * 0.85f;
        up.bank = bend * 0.25f;
        up.speed = 3.f * (1.f - walk) * saturate(glm::length(start - threshold));
        up.phase = 13.f * t;
        up.move.y = up.speed;
        BonePose a, b;
        const auto& sk = skeleton(outfit.female);
        solveHuman(sk, sitting, a);
        solveHuman(sk, up, b);
        vec3 feet = glm::mix(start, threshold, walk);
        float facing = startYaw + wrapAngle(yaw - startYaw) * (entering ? walk : 1.f - stand);
        float side = glm::dot(threshold - seat, vec3(std::cos(yaw), 0, -std::sin(yaw))) > 0 ? 1.f : -1.f;
        float turn = yaw + wrapAngle(facing - yaw) * stand + side * bend * 0.95f;
        for (int i = 0; i < BONE_COUNT; ++i) {
            a.b[i].p = glm::mix(a.b[i].p, b.b[i].p, stand);
            a.b[i].q = glm::slerp(a.b[i].q, b.b[i].q, stand);
        }
        vec3 origin = glm::mix(seat, feet, stand);
        mat4 root = glm::rotate(glm::translate(mat4(1.f), origin), turn, vec3(0,1,0));
        drawHumanPosed(r, glm::scale(root, vec3(scale)), a, up, outfit, cam);
    }
};
