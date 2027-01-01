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
enum Hair : uint8_t { HAIR_NONE, HAIR_BUZZ, HAIR_SHORT, HAIR_QUIFF, HAIR_CURLY, HAIR_AFRO, HAIR_LONG, HAIR_BOB, HAIR_PONY, HAIR_BUN, HAIR_UNDER, HAIR_CURLS, HAIR_LOCS, HAIR_RECEDE };
enum Hat : uint8_t { HAT_NONE, HAT_CAP, HAT_POLICE, HAT_HELMET, HAT_BEANIE, HAT_BUCKET, HAT_STRAW, HAT_PHONES };
enum Pattern : uint8_t { PAT_NONE, PAT_HOOPS, PAT_CHECKS, PAT_PIN, PAT_DOTS, PAT_YOKE, PAT_SLEEVES, PAT_CAMO, PAT_DYE, PAT_BAND, PAT_FADE, PAT_HALVES };

// What makes a face, a haircut and the fit of the clothes their own. All zero is the plain mesh.
struct Looks {
    float headW = 0, jaw = 0, chin = 0, noseL = 0, noseW = 0, eyeGap = 0, brow = 0, lips = 0; // -1..1
    float hairTop = 0, hairSide = 0, hairLen = 0;  // -1..1
    float loose = 0, shirtLen = 0, legW = 0;       // 0..1, -1..1, -1..1
    float age = 0, freckles = 0;                   // 0..1
    float patSize = 0.04f;
    uint8_t pattern = PAT_NONE, beard = 0, trousers = 0; // beard: 0 full, 1 round the mouth, 2 moustache, 3 jaw, 4 chin. trousers: 1 side stripe, 2 worn knees, 3 cargo, 4 checks
    bool lipstick = false, ink = false, backpack = false, glasses = false, chain = false;
    vec3 streak{-1};                               // second hair colour, negative for none
};

struct Outfit {
    vec3 skin{0.7f}, shirt{1}, pants{0.2f}, shoes{1}, hair{0.1f};
    bool vest = false; // body armour
    bool female = false;
    uint8_t face = 0;  // 0..2
    uint8_t top = TOP_TEE, bottom = BOT_JEANS, shoe = SHOE_SNEAKER, hairStyle = HAIR_SHORT, hat = HAT_NONE;
    bool shades = false, goggles = false, mask = false; // mask: a bandana over the nose and mouth
    float beard = 0;      // 0..1 stubble to full
    float build = 0;      // -1 slim .. 1 heavy
    vec3 shirt2{0.95f}, hatColor{0.1f}, eyes{0.25f, 0.15f, 0.08f};
    Looks looks;
};

// Blows ride on top of whatever a body is doing: the part that was hit is knocked away from where it was and its muscles bring
// it back, a little too far, and settle.
struct Jolts {
    enum Which { Chest, Head, ArmL, ArmR, LegL, LegR, N };
    vec3 a[N]{}, v[N]{};                          // turned by (axis * angle, body frame), and how fast
    bool live = false;
    void knock(Which w, vec3 spin);
    void step(float dt);
};

// A shot going through whoever fires it. The gun jumps back into the hands and its muzzle rises, all in a twentieth of a second;
// the shoulders and the knees take it up a moment later and are longer about letting it go.
struct Kick {
    enum { Back, Up, Side, Body, Twist, N };      // metres, then radians
    float a[N]{}, v[N]{};
    void shoot(int weapon, float side);           // side: -1..1, where this one throws the muzzle
    void step(float dt);
};

// What the motion capture has the body doing (mocap.h fills it in): each joint against its parent, before anything is laid over it.
constexpr int MOCAP_JOINTS = 21;
struct Captured {
    float k = 0;                  // 0..1 how much of it shows
    quat q[MOCAP_JOINTS];         // in the order of mocap::Joint
    vec3 hip{0, 0.92f, 0};        // between the hip joints, in the body's frame
    float reach = 1, side = 0;    // steps longer than the clip's by this much, and turned this far, to match the ground covered
    uint8_t down = 3;             // bit 0 the left foot is on the ground, bit 1 the right
    uint16_t strikes = 0;         // counts up as a foot comes down
};

// ---- blows. Each runs by itself once started: a wind-up, the moment it lands, and the way back to the guard.
enum Strike : uint8_t { ST_NONE, ST_JAB, ST_CROSS, ST_HOOK, ST_BODY, ST_KNEE, ST_SHOVE, ST_KICK, ST_STOMP, ST_LOW, ST_WHIP, ST_COUNT };
struct StrikeShape { float secs, hit, reach, step; }; // how long; when it lands (share of that); how far off the other may be then; how far the body goes in before
inline StrikeShape strikeShape(int s) {
    static const StrikeShape S[ST_COUNT] = {{0, 0, 0, 0}, {0.50f, 0.36f, 1.15f, 0.25f}, {0.66f, 0.42f, 1.20f, 0.40f}, {0.76f, 0.46f, 1.05f, 0.45f}, {0.70f, 0.44f, 1.00f, 0.40f},
        {1.05f, 0.56f, 0.85f, 0.45f}, {0.70f, 0.42f, 1.00f, 0.30f}, {0.95f, 0.46f, 1.35f, 0.20f}, {0.95f, 0.52f, 0.95f, 0.10f}, {0.72f, 0.46f, 1.05f, 0.30f}, {0.86f, 0.46f, 1.05f, 0.35f}}; // the last: with the pistol in his hand
    return S[s < ST_COUNT ? s : 0];
}

struct HumanPose {
    Jolts jolts;
    Captured mo;
    Kick kick;
    float slack[2]{};     // 0..1 the left / right arm hangs useless
    float fold = 0;       // 0..1 doubled over a wound in the belly
    bool noHead = false;  // seen through their own eyes
    float phase = 0;      // gait cycle, 2*pi = one stride (two steps)
    float speed = 0;      // m/s
    float airborne = 0;   // 0..1
    float swim = 0, stroke = 0; // 0..1 in the water, and where in the stroke
    float time = 0;
    float aim = 0;        // 0..1 weapon raised
    float aimPitch = 0;   // radians, + up
    int gunLook = 0; unsigned gunMods = 0; // which gun is seen in the hands, if it is another than the one the pose is made for, and what is fitted to it
    int weapon = 0;       // WeaponId held (0 = fists / nothing)
    float punch = 0;      // 0..1 punch / throw progress
    bool twoHanded = false;
    float crouch = 0;     // 0..1
    // smoothed by advance()
    vec2 move{0};         // velocity in the body frame (x = left, y = forward)
    vec2 accel{0};        // leaning into speed changes
    float halt = 0; // he has just pulled up, or is about to: 1, and gone in a second or so
    vec2 carry{0}, carryV{0}; // radians the trunk is left behind by a change of pace, or carried on past a stop
    float bank = 0;       // leaning into turns
    vec3 loose{0}, looseV{0}; // hem, collar and hair: how far they hang behind the body (metres, body frame), on a spring
    float lastYaw = 0; bool hasYaw = false;
    float land = 0, wasAir = 0; // knees absorb a landing
    float hit = 0;        // flinch, decays
    vec2 shove{0};        // knocked off balance that way (body frame, like move), about 0..1, decays
    float wound = 0; uint8_t woundAt = 0; // 0..1 a hand pressed to where it hurts: 0 belly, 1 ribs, 2 shoulder, 3 thigh, 4 arm
    float woundSide = 0;  // -1 right .. 1 left
    float girth = 0;      // how far clothes and build stand out from the plain body: the arms keep outside it (girthOf)
    float stoop = 0;      // 0..1 bent over a wound that every step hurts
    float limp = 0;       // 0..1 sparing the leg on the woundSide
    float hitTwist = 0;   // which way a hit turned the shoulders
    float stride = 1;     // length of a step against the usual one (short and quick when staggering)
    float ground = 0;     // 0..1 getting up: on hands and knees, or sat propped on one hand
    uint8_t groundKind = 0; float groundSide = 1; // 0 hands and knees, 1 sat up; the side the hand is on (1 left)
    vec3 plant[2]{};      // how far the left / right foot is held from where the gait has it: x, z along the ground, y lifted (FootPlanter)
    float plantYaw[2]{}, sink = 0; // and turned; how far the hips come down so that both reach
    float lead = 0;       // the head and shoulders turn before the hips do
    float tired = 0;      // 0..1 out of breath
    float reload = -1;    // 0..1 while reloading
    float tuck = 0;       // 0..1 no room for the barrel: gun drawn in to the chest, muzzle up
    float cover = 0;      // 0..1 tucked in behind something
    uint8_t coverKind = 0; float coverSide = 1; // 0 sat against a low wall, 1 back flat to a high one, 2 kneeling behind a car, 3 at a corner or doorway; the side to look out (1 left)
    float lookYaw = 0, lookPitch = 0; // head, relative to the body
    float heed = 0;          // 0..1: listening to somebody, so the eyes do not wander
    float handsUp = 0;    // 0..1 surrender
    float dive = 0;       // 0..1 flat tackle
    float seed = 0;       // makes people differ
    uint8_t trait = 0;    // 0 nothing, 1 on the phone, 2 brisk arms, 3 hands in pockets, 4 a hand on the hip when standing
    int punchArm = 0;
    float seat = 0;       // 1 = sat in a car: the root is at the hips, not the feet
    float seatDrop = 0.3f; // height of the hips above the floor
    float steer = 0;      // hands on the wheel, -1..1 (+ right); passengers rest theirs on their knees
    bool driving = false;
    vec3 reach[2]{};      // a point for the left / right palm, in the body's frame
    float reachK[2]{};    // how far the hand has got to it

    // ---- fighting with bare hands
    float wantFists = 0, wantBlock = 0; // 0..1, set by whoever is in charge: a loose guard while a fight is on, arms up in front of the head
    float fists = 0, block = 0;         // eased from those
    float hitch = 0, rate = 1;          // seconds for which a blow hangs where it landed; and how quick this one's blows are
    float grabbed = 0;                  // 0..1 held by the head and pulled down
    uint8_t strike = ST_NONE; uint8_t strikeArm = 0; // which blow is on its way, with which side (0 right, 1 left)
    float strikeT = 0; bool strikeLands = false; vec3 strikeAt{0}; // how far along 0..1; it has landed and nobody has asked yet; where it goes, in the body's frame (0: whatever suits)
    uint8_t reelKind = ST_NONE; float reelT = 1, reelSide = 1; // taking one: what hit, how far along, from which side (1 from the left)
    void strikeOut(int kind, int arm = 0, vec3 at = vec3(0)) { strike = (uint8_t)kind; strikeArm = (uint8_t)(arm & 1); strikeT = 0; strikeLands = false; strikeAt = at; }
    bool striking() const { return strike != ST_NONE; }
    bool struck() { const bool l = strikeLands; strikeLands = false; return l; } // it lands now: true once, whatever the frame rate; ask every frame
    void reelFrom(int kind, float side) { reelKind = (uint8_t)kind; reelT = 0; reelSide = side < 0 ? -1.f : 1.f; strike = ST_NONE; strikeLands = false; }

    // Moves the gait and the smoothed state on. vel is world space.
    void advance(float dt, vec3 vel, float yaw);
};

// Feet that stay where they were put. The gait places them relative to the body, which holds in a straight line at a steady
// pace; setting off, pulling up and turning they would be carried round with it. This keeps each foot at its spot on the ground
// until it is lifted, and has somebody standing take a step when the feet are no longer under them.
struct FootPlanter {
    // After advance(), with the body at pos facing yaw: works out the pose's plant, plantYaw and sink.
    void step(const Skeleton& sk, HumanPose& p, vec3 pos, float yaw, float dt, float scale = 1.f);
    void reset(HumanPose& p);
private:
    bool on[2] = {false, false}, moving = false, live = false;
    vec2 spot[2]{}, off[2]{}; float spotYaw[2]{}, offYaw[2]{}; // on the ground, in the world; and how far that is from the gait's
    float lift[2] = {-1, -1}; vec2 off0[2]{}; float yaw0[2]{}, rest = 0; // a step on the spot: progress, where from
    vec3 last{0};
};

void solveHuman(const Skeleton& sk, const HumanPose& p, BonePose& out);
// Getting up from where a limp body came to rest. riseFrom() turns the bones it lay in (world) into the space of pos and
// yaw, both of which it works out, and picks the way up; riseBlend() goes from there to the pose. fall: 1 lying .. 0 up.
void riseFrom(BonePose& lying, vec3 pelvis, vec3 head, float groundY, float scale, float defaultSide, HumanPose& pose, vec3& pos, float& yaw);
void riseBlend(const BonePose& lying, float fall, BonePose& bp);
void risePose(HumanPose& pose, float fall);
// Where the gun's muzzle is in world space for this pose.
vec3 humanMuzzle(const mat4& root, const Skeleton& sk, const HumanPose& p);
GpuMesh* shellMesh(int weapon); // something thrown or fired, in the air
float muzzleLength(int weapon);
float muzzleLength(int weapon);
float strideLength(float speed);
float dutyFactor(float speed);

float girthOf(const Outfit& o);
// Someone off the street.
enum class Sex : uint8_t { Any, Man, Woman };
Outfit randomPerson(Rng& r, Sex sex = Sex::Any);
float alike(const Outfit& a, const Outfit& b); // how much two people look alike, 0 .. about 1
void wearPlain(Outfit& o);                      // no patterns or personal fit: for uniforms
Outfit policeOutfit(Rng& r, bool swat);
// Meshes are generated once at start-up (needs the renderer).
void initHumans(Renderer& r, bool lowEnd);
void shutdownHumans(Renderer& r);
GpuMesh* poolMesh(); // an uneven flat puddle, about 1 m across
void drawHuman(Renderer& r, const mat4& root, const HumanPose& pose, const Outfit& o, dvec3 cam);
// Same, with the bones already worked out in the root's space (ragdolls).
void drawHumanPosed(Renderer& r, const mat4& root, const BonePose& bones, const HumanPose& pose, const Outfit& o, dvec3 cam);

#include "game/clip_motion.h"
class Vehicle;
// Someone getting in or out. It holds positions, not the car, so it goes on if the car is taken away; whoever owns it
// passes doorWanted() on to the car and keeps handle up to date.
struct SeatTransfer {
    vec3 seat{0}, threshold{0}, handle{0}, path[5]{}; // path: round the car to the door
    int points = 0, side = 0, place = 0;     // side: 0 left, 1 right. place: seat, 0 driver
    float yaw = 0, startYaw = 0, drop = 0.3f, fit = 1.f, remaining = 0, duration = 0.5f, walk = 0, quick = 1, wait = 0, hold = 0; // hold: stays in the seat this long first
    vec3 slideBy{0}; float slide = 0;        // in by the other door: from that seat over to the driver's, and how long it takes
    vec3 grab[2]{}; float grabK = 0, tug = 0; // taking hold of whoever sits there: his left hand, his right; and how far he has stepped back with them
    uint8_t pulled = 0;                      // on the way out: 1 dragged out by the shoulders, 2 with their hands up
    bool entering = false, hasHandle = false, dive = false; // dive: out head first, from a car on the move
    static SeatTransfer make(const Vehicle& car, int place, vec3 from, float facing, bool entering, float quick = 1.f, float wait = 0.f);
    void tick(float dt) { remaining = remaining > dt ? remaining - dt : 0.f; }
    bool doorWanted() const;
    void solve(BonePose& out, mat4& root, HumanPose& up, bool female) const;
    vec3 eyes(bool female) const;
    void draw(Renderer& r, const Outfit& outfit, dvec3 cam, float scale = 1.f, bool noHead = false, BonePose* kept = nullptr) const; // kept: the bones as drawn
    void slideOver(vec3 toDriver, float seconds) { slideBy = toDriver; slide = seconds; duration += seconds; remaining += seconds; if (!entering) hold += seconds; }
};
