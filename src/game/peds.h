#pragma once
#include "game/hit_feedback.h"
#include <functional>
#include "game/night_life.h"
// Pedestrians: walk the sidewalk loops around blocks, cross at corners, flee from danger,
// get knocked down by cars and can be killed (dropping cash). Kinematic (no physics bodies).
#include "game/body_hit.h"
#include "game/player.h"
#include "game/ped_social.h"
#include "game/ragdoll.h"
#include "game/balance.h"
#include <memory>
#include "world/worldgen.h"

// Something that can hit a pedestrian (vehicles), sampled once per frame by the game.
struct PedObstacle { vec3 pos; quat rot; vec3 half; vec3 vel; bool driven; bool horn=false,rev=false,light=false; };

struct Pickup { vec3 pos; int amount; float age = 0; };

struct Ped {
    hit_feedback::History woundStamps;
    enum State : uint8_t { Walk, Cross, Flee, Down, Dead, Police, Cower };
    enum Temper : uint8_t { Runner, Timid, Brave, Armed };
    vec3 pos{0}, vel{0};
    float yaw = 0, scale = 1, speed = 1.3f;
    HumanPose pose; mocap::Mover mover; FootPlanter feet; // the latter only for those near enough to see
    Outfit outfit;
    State state = Walk;
    int loop = -1, corner = 0, dir = 1;
    vec2 target{0};
    float laneOff = 0; // lateral offset from the loop line, so walkers spread across the sidewalk
    int originLoop=-1,originCorner=0,originDir=1;
    vec2 crossStart{0}; bool rushing=false;
    int waitNode = -1; vec2 waitDir{0}; bool crossing = false;          // at the kerb until the lights there let them cross
    float health = 100, timer = 0, fall = 0, fallYaw = 0, panic = 0, probe = 0;
    vec3 threat{0};
    bool hasCash = true;
    int lastStep = 0; // for footstep sounds
    int rag = 0;                  // ragdoll handle while down
    vec3 kick{0};                 // shove waiting to be passed to the ragdoll
    vec3 stumble{0};              // knocked along at this speed, feet keeping up if they can
    uint32_t companion = 0;       // stable across vector growth and despawns
    ped_social::Routine social;
    float recoilStep=0;
    vec2 recoilDir{0};
    float scan=0, coverTime=0, browse=0, revisit=0;
    vec2 shelter{0};

    Balance balance;              // the feet trying to stay under the body
    float unsteady = 0;           // strength gone from the legs, 0..1; comes back slowly
    float spin = 0;               // turned by a hit, rad/s
    float hurt = 0, hurtIn = 0;   // how much a wound still matters; the moment before the hand goes to it
    // gunshot wounds (PedSystem::damage): what stays with them
    float bleed = 0;              // health lost per second, slowly closing
    float pain = 0;               // how much of `hurt` never goes away
    float lame[2] = {};           // left / right leg: 0..1 of it gone
    float numb[2] = {};           // seconds the left / right arm is no use
    float torn = 0;               // a shoulder or arm: 0..1 of it gone
    float halt = 0, haltIn = 0, dragged = 0; // stopped to hold it; until the next such stop; how long they have dragged themselves along
    float breath = 0;             // seconds without any: hit in the chest
    float stayDown = 2.6f;        // least time on the ground before trying to get up
    bool lights = false;          // hit in the head: gone before they fall
    bool struck = false; Bone struckBone = B_CHEST; vec3 struckAt{0}, struckBy{0}; // passed on to the limp body
    bool upright = false;         // state Dead, but still on their feet for a few steps
    vec3 wall{0}; float wallK = 0; // hands out against what they are thrown at
    float heading = 0, settle = 0; // officers and crews: the way they are running, and how long they still take stock before doing anything
    float going = 0;              // walking pace right now: people take a step or two to get up to speed or stop
    float runOver = 0;            // cooldown between being driven over
    vec3 body[3] = {};            // pelvis, chest, head while down (for hits and the blood)
    std::shared_ptr<BonePose> rise; // the pose on the ground, while getting up
    // police officers (state Police): the game sets goal / copMove / aiming each frame; PedSystem moves them
    bool cop = false;
    bool swat = false;            // tactical officer: armour, helmet, rifle
    bool helmet = false; float dazed = 0; // still on his head: it takes one round, comes off, and that is that; seconds since it did, for the rest of that blast
    bool gang = false;            // mission enemy: state Police, driven by the mission code, never flees
    uint32_t id = 0;
    vec3 goal{0};
    SeatTransfer transfer;
    uint8_t copMove = 0;          // 0 stand, 1 run, 2 walk, 3 sprint
    // tactics (the game drives these; PedSystem animates them)
    uint8_t tactic = 0;           // Game::CopTactic
    vec3 cover{0}, peek{0};       // where to hide, and where to stand to shoot from it
    float crouch = 0;             // wanted crouch 0..1
    bool atDoor = false; float peekLow = 0; // how far down he can stay and still fire over it (0 has to stand)
    float tacticTimer = 0, coverSearch = 0, tackleCooldown = 0, blind = 0; // blind: seconds since this officer last saw the player
    int coverCycles = 0;
    int rounds = 12; float flank = 0; // left in the magazine (crews); going round to the left / right of the player: -1, 1
    std::vector<vec2> path; size_t pathAt = 0; float repath = 0; // way round obstacles to the goal
    float diveT = -1, dive = 0;   // tackle lunge: time since it started (-1 none), pose 0..1
    bool aiming = false;
    float aimYaw = 0, fireTimer = 0, seenTimer = 0;
    int weapon = 1;
    bool staff = false;           // somebody in a shop, moved by game_robbery.cpp: does not run off by themselves
    bool actor = false;           // playing a part in the street (game_events.cpp): state Police, unarmed
    int unit = -1;                // police unit (car) the officer belongs to
    // how they take trouble (game_street.cpp decides, PedSystem moves them)
    Temper temper = Runner;
    bool hostile = false;         // a civilian fighting back: state Police, weapon 0 for fists
    float react = 0.3f, gunSeen = 0, held = 0, angry = 0, swing = 0, fledFor = 0, spook = -1; // spook: about to notice that others are running
    // bare hands (game_melee.cpp): facing somebody (aimYaw) while walking any way, carried along by a blow, dazed, arms up, blows still to come in this go
    bool squared = false; vec3 drive{0}; float stun = 0, guardFor = 0, circle = 1; int combo = 0; bool out = false; // out: knocked cold
    bool faced = false;           // has already thought better of it, or not
    bool hung = false; mat4 hang{1.f}; float hangT = 0; std::shared_ptr<BonePose> limp; // limp: the pose to fall from, at hang // holding on to a moving car: game_jack.cpp puts them there
    bool yields = false, told = false; // hands up once out of the car
    bool witness = false;         // will ring the police once clear
    std::vector<CollisionBox> solids; vec2 solidsAt{1e9f, 0}; // what stands about where they are
    float calling = -1;           // seconds into that call
    bool alive() const { return state != Dead; }
};

// For whoever steers people (police, crews, missions): what a wound leaves them able to do. PedSystem already holds their pace to it.
struct InjuryState {
    bool injuredLeg = false, bothLegs = false; // a hobble / not going anywhere
    bool injuredGunArm = false;                // can't aim right now
    bool canSprint = true, downed = false;     // downed: on the ground, alive
    float maxSpeed = 99.f;                     // m/s
    float aimSway = 0;                         // 0..1, to add to their spread
};
InjuryState injuryState(const Ped& p);

class PedSystem {
public:
    float rain=0;bool afterDark=false;
    nightlife::Voice streetVoice;
    vec3 streetSpeaker{0};
    float clock = 0;                             // as World::clock
    void seed(uint64_t s) { rng = Rng(s); }
    void init(const WorldData* w, Physics* p, Ragdolls* r, bool lowEnd);
    void update(float dt, vec3 playerPos, vec3 playerVel, vec3 camPos, vec3 camFwd, bool playerOnFoot, const std::vector<PedObstacle>& obstacles);
    void render(Renderer& r, GpuMesh* cube, dvec3 cam, float alpha) const;
    // Something scary happened (gunshot, explosion, crash): nearby peds flee.
    void alarm(vec3 at, float radius); struct Noise { vec3 at; float radius; }; std::vector<Noise> noises; // what has been heard since somebody last asked
    void alarmOne(Ped& p, vec3 at) { startFlee(p, at); }
    void cower(Ped& p, vec3 from, float time);   // hands up, down on their heels
    std::vector<uint32_t> hurtNow;               // people hurt since the last look who are still on their feet
    // Hitscan: nearest ped hit by the ray within maxDist; returns index or -1 and the distance.
    int raycast(vec3 from, vec3 dir, float maxDist, body_hit::Hit& hit) const; // and which part of them
    void stagger(Ped& p, vec3 v);
    bool blow(Ped& p, int kind, float side, vec3 dir, float dmg, bool fells); // a fist or a foot; true if it puts them on the ground
    void topple(Ped& p, vec3 v);
    void keepOut(Ped& p, vec3 from, bool world_);  // out of cars, open doors and whatever stands in the street
    void damage(int idx, float amount, vec3 impulse, const body_hit::Hit* shot = nullptr); // shot: a bullet, and where it went in; amount is the weapon's, before the part it met
    void shootAt(int idx, int part, int side, vec3 from, float amount, float push); // debug: straight at one part of somebody
    // Blast damage falling off with distance.
    void explosion(vec3 at, float radius, float dmg, const std::function<bool(vec3)>& sheltered);
    // Spawn a specific ped (e.g. a driver thrown out of a car) who runs away from `from`.
    void spawnFleeing(vec3 pos, vec3 from, const Outfit* who = nullptr);
    int collectPickups(vec3 playerPos); // returns money collected this frame
    // police
    uint32_t spawnCop(vec3 pos, float yaw, int weapon, int unit, bool swat = false);
    void resumeWalk(Ped& p);            // back onto the nearest sidewalk loop (an officer going back to the beat)
    uint32_t spawnGang(vec3 pos, float yaw, int weapon, uint32_t shirt, float health = 100.f, Sex sex = Sex::Any);
    uint32_t spawnActor(vec3 pos, float yaw);
    bool beatHeld = false;              // no new officers on the beat just now
    Ped* find(uint32_t id);
    void remove(uint32_t id);
    std::vector<CollisionBox> cars;     // parked / stopped vehicles near the player: people walk round them (set by the game)
    int killedThisFrame = 0;
    struct Lost { vec3 at, vel; }; std::vector<Lost> helmets; // knocked off since the last look
    std::vector<vec3> falls; // people who went down since the last look (for sounds)
    // people the player's car hit / killed this frame (for the wanted level)
    int runOverByPlayer = 0, runOverKilled = 0, copsRunOver = 0;
    float localHour = 18.2f;
    float spawnMin = 45.f;              // closest spawn distance (debug: --crowd brings it in)
    std::vector<Ped> peds;
    std::vector<Pickup> pickups;

private:
    const WorldData* world = nullptr;
    Physics* phys = nullptr;
    Ragdolls* rags = nullptr;
    void dropRag(Ped& p);
public:
    void bones(const Ped& p, BonePose& bp, mat4& root) const; // as they are right now, wherever they are lying
private:
    void wounded(Ped& p, float dt);             // bleeding, numb arms; every tick
    void died(Ped& p);
    bool reel(Ped& p, float dt);                // one tick of staying up; false: they are going down
    Rng rng{4711};
    int maxPeds = 40;
    float spawnTimer = 0;
    uint32_t nextId = 1;
    vec2 cornerPos(const SidewalkLoop& l, int k, float off = 0) const;
    int loopAt(vec2 p, float pad) const;
    float groundAt(const Ped& p) const;
    void spawnAround(vec3 playerPos, vec3 camPos, vec3 camFwd);
    Outfit cast(Rng& r, const Outfit* also = nullptr) const;
public:
    Outfit someone(Rng& r) const { return cast(r); } // anybody from the town
private:
    void dressCop(Ped& p);
    void startFlee(Ped& p, vec3 from);
    void nextTarget(Ped& p);
};
