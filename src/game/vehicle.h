#pragma once
#include "game/flight.h"
#include "game/axle.h"
#include "game/physics.h"
#include "render/renderer.h"
#include "game/car_mesh.h"
#include <memory>
#include <Jolt/Physics/Vehicle/VehicleConstraint.h>
#include <map>

struct CollisionBox;
struct VehicleDef {
    std::string id, name, style;
    float mass = 1400;
    vec3 size{1.85f, 1.45f, 4.7f}; // width, height, length
    float clearance = 0.3f, wheelRadius = 0.34f, wheelWidth = 0.24f, wheelbase = 2.75f, track = 1.58f;
    float torque = 450, maxRpm = 6000, maxSteer = 0.6f, suspFreq = 1.6f, suspDamp = 0.5f;
    float grip = 1.2f;        // the tyres' grip on a dry road, in g
    float rearGrip = 1.05f;   // rear tyres against front: above 1 pushes wide, below 1 swings the tail
    float tailGrip = 0.75f;   // sideways grip left at the rear when power spins the wheels
    float comHeight = 0.45f, comForward = 0.05f; // centre of mass: above the road, ahead of the middle
    float antiRoll = 6.f, topSpeed = 50.f, stability = 1.6f;
    std::string body;         // a variation on the style: hatch, wagon, coupe, classic, minivan, crossover, wedge, box, dune
    std::string face, rear;             // which front and tail it wears (car_faces.inl); none: its style's own
    bool ev = false, hybrid = false, combustion = true, ecvt = false; float motor = 0, motorForce = 0; // battery only, or engine and motor; kilowatts, and newtons at the road
    bool clad = false;                  // dark plastic along the bottom and round the arches
    int wheelPick = -1;                 // wheels it leaves the works on, where the style's own would not do
    float flare = 0;                    // wheel arches swollen by this much more
    std::vector<float> gears{3.1f, 2.05f, 1.48f, 1.14f, 0.9f};
    float downforce = 0.05f;  // at 50 m/s, as a share of the car's weight
    float frontShare = .45f, transferShare = .35f, tyreProfile = 50.f, escThreshold = .14f;
    std::string drive = "fwd";
    bool locked = true;       // all-wheel drive: the axles are always coupled (trucks); false: a clutch between them that closes on demand
    bool esc = true;          // has stability control at all
    int engine = 0;           // which engine it sounds like (EngineKind)
    float brakes = 1.5f;      // stopping grip against cornering grip: well above 1, so the pedal feels strong
    float drop = 0;           // sits this much lower on its springs (m)
    int centre = 0;                      // axle::Centre: what joins the axles
    float wetGrip = 1.f, dirtGrip = 1.f; // how these tyres do in the rain and off the road, against ordinary ones
    std::vector<vec3> colors;
    int weight = 1;
    int plane = -1;           // aircraft::Kind: flies (plane.cpp)
    // GPU meshes (shared by all vehicles of this type)
    GpuMesh* paintMesh = nullptr;
    GpuMesh* trimMesh = nullptr;
    GpuMesh* glassMesh = nullptr;
    GpuMesh *farPaint = nullptr, *farTrim = nullptr;
    GpuMesh* screenMesh = nullptr; // the lit pages on its screens
    GpuMesh *cabinMesh = nullptr, *fineMesh = nullptr, *steerMesh = nullptr, *needleMesh = nullptr;
    int wheelStyle = 0;
    vec3 seat{0.38f, 0, 0};   // the driver's hips, in body space
    float seatDrop = 0.3f;    // hips above the cabin floor
    vec3 eye{0};              // the driver's eyes for the view from the seat, in body space
    vec3 lightBar{0};         // middle of the police light bar, in body space
    vec3 spoilerAt{0}; float spoilerHalf = 0; // where a spoiler goes, body space, and half its width; 0: this car takes none
    uint32_t wingEnd = 0, farWingEnd = 0;     // the maker's own wing: the first indices of the trim
    float cabinF = 0.8f, cabinR = -1.f, deckLow = -0.4f; // the cabin's ends, and a little above the bottom edge of the body
    // kept in memory so that a crashed car can have its own bent copy
    std::shared_ptr<CarMeshes> nearSource, farSource;
    GpuMesh* partMesh[(int)CarPart::COUNT]{};  // parts lying in the road, centred on themselves
    vec3 partAt[(int)CarPart::COUNT]{};
};

class VehicleLibrary {
public:
    bool loadDefs();         // the numbers only (no graphics)
    bool load(Renderer& r);
    void destroy(Renderer& r);
    const VehicleDef* get(const std::string& id) const;
    const VehicleDef* randomCivilian(Rng& rng) const;
    std::vector<VehicleDef> defs;
    GpuMesh* wheelMesh[6][2][4]{}; // by WheelStyle; full, distant; from tall tyre walls to hardly any
    GpuMesh* roofLoad[3]{};     // a box, boards, ladders
    GpuMesh *spoiler[8]{}, *dashLamp[3]{}, *glowPatch = nullptr, *glowTube = nullptr; // painted and black part of each; light on the road, and where it comes from
    static vec3 randomPaint(const VehicleDef& d, Rng& r);
};

// Camera-relative instance from a world matrix.
InstanceData makeInstance(const mat4& m, dvec3 cam);

class CarDamage;

struct WheelState { bool contact = false; float slide = 0, heat = 0; /* heat: 0..1, how long and hard it has been dragged: smoke needs that */ vec3 point{0}, normal{0, 1, 0}; }; // slide: 0 rolling .. 1 scrubbing hard

// What a workshop has done to a car. 0 is always how the maker built it.
struct CarMods {
    uint8_t engine = 0, turbo = 0, brakes = 0, tyres = 0, springs = 0; // stages; tyres: 1 sport, 2 slick, 3 all-terrain
    uint8_t rim = 0, tint = 0;                                         // rim colour (RIMS in vehicle.cpp), darkness of the windows
    uint8_t profile = 0;                                               // tyre walls: 1 low, 2 ultra low, 3 tall
    uint8_t spoiler = 0, glow = 0;                                     // 1 none, 2 lip, 3 ducktail, 4 street wing, 5 race wing; colour of the lights under the sills
    bool operator==(const CarMods&) const = default;
    static constexpr int MOST[5] = {3, 2, 3, 3, 2}, PROFILES = 4, RIM_COLOURS = 8, TINTS = 4, SPOILERS = 6, GLOWS = 8;
    void clamp() { engine = std::min<uint8_t>(engine, 3); turbo = std::min<uint8_t>(turbo, 2); brakes = std::min<uint8_t>(brakes, 3); tyres = std::min<uint8_t>(tyres, 3); springs = std::min<uint8_t>(springs, 2); profile = std::min<uint8_t>(profile, PROFILES - 1);
                   rim = std::min<uint8_t>(rim, RIM_COLOURS - 1); tint = std::min<uint8_t>(tint, TINTS - 1);
                   spoiler = std::min<uint8_t>(spoiler, SPOILERS - 1); glow = std::min<uint8_t>(glow, GLOWS - 1); }
};

// Inside. 0 is always the maker's own; mesh.vert unpacks bits().
struct CarInterior {
    uint8_t seats = 0, hide = 0, colour = 0, insert = 0, stitch = 0, trim = 0; // seats: 1 buckets; hide: cloth, leather, suede, quilted, perforated
    static constexpr int SEATS = 2, HIDES = 6, COLOURS = 13, STITCHES = 9, TRIMS = 7;
    float bits() const { return (float)(seats | hide << 1 | colour << 4 | insert << 8 | stitch << 12 | trim << 16); }
    void clamp() { seats = std::min<uint8_t>(seats, SEATS - 1); hide = std::min<uint8_t>(hide, HIDES - 1); colour = std::min<uint8_t>(colour, COLOURS - 1);
                   insert = std::min<uint8_t>(insert, COLOURS - 1); stitch = std::min<uint8_t>(stitch, STITCHES - 1); trim = std::min<uint8_t>(trim, TRIMS - 1); }
};

const VehicleDef& planeDef(int kind); vec3 planeOrigin(int kind);

struct CarLook { vec3 paint{0.8f}; uint32_t livery = 0; int8_t wheel = -1; CarMods mods; CarInterior cabin; }; // everything a workshop can change

struct VehicleInput { float throttle = 0, brake = 0, steer = 0; bool handbrake = false; };

class Vehicle {
public:
    Vehicle(Physics& phys, const VehicleDef& def, vec3 pos, float yaw, vec3 paint);
    ~Vehicle();
    void setInput(const VehicleInput& in, float dt);
    void prePhysics(float dt);   // forces, input → controller
    void postPhysics();          // snapshot transforms for interpolation
    void render(Renderer& r, const VehicleLibrary& lib, dvec3 camPos, float alpha, bool headlights, float time, bool inside = false) const;

    // ---- a plane (plane.cpp)
    flight::Stick stick; flight::State air; vec3 gust{0};
    bool gearDown = true, grounded = true; float wheelsDownBy = 1, afloat = 0, heightUnder = 0, turnProp = 0;
    vec3 planeDoor(int side) const;
    // what the instruments show: the hardest of the last fifth of a second, then dying away
    struct Readout { float now = 0, peak = 0, keep = 0; void feed(float v, float dt) { now = v; if (v >= peak) { peak = v; keep = 0.2f; } else if ((keep -= dt) <= 0) peak = std::max(v, peak - dt * 5.f); } } showDrift, showEsc, showAbs;
    void glide(vec3 vel, float turn); // moved by hand: into a workshop, on its turntable
    vec3 position() const { return curPos; }
    quat rotation() const { return curRot; }
    vec3 interpPosition(float a) const { return glm::mix(prevPos, curPos, a); }
    quat interpRotation(float a) const { return glm::slerp(prevRot, curRot, a); }
    vec3 velocity() const;
    vec3 forward() const { return curRot * vec3(0, 0, 1); }
    float speed() const { return glm::length(velocity()); }
    int wheelsDown() const;      // how many touch the ground
    float yawRate() const;      // rad/s about world up, + = turning left
    float forwardSpeed() const { return glm::dot(velocity(), forward()); }
    float rpm() const;           // the engine in the physics: runs far ahead of the car whenever the tyres or clutch slip
    bool burning() const { return engineOn && !def.ev; } // a hybrid in town runs on its motor alone
    float engineRevs() const { return revsShown; } // what a driver hears and reads off the dial
    int gear() const;
    // Front doors, 0 left 1 right. openDoor asks for it to stand open; it swings there and back by itself.
    void openDoor(int side, bool open) { doorWant[side & 1] = open ? 1.f : 0.f; }
    JPH::BodyID doorBody[2]; // the panels in the physics world while they stand open
    bool swingDoors(float dt);      // once per frame; true when one has just shut
    bool openDoorBox(int side, CollisionBox& out) const; // the panel of a door that stands open. False: it is shut, or gone
    float doorOpen(int side) const { return doorAt[side & 1]; }
    vec3 doorHandle(int side, float a) const; // outside handle, in the world
    const VehicleInput& traceControls() const { return input; }
    float traceCompression(int i) const {
        const float omega = 6.2831853f * def.suspFreq;
        return wheelLen[i] > 0 && omega > 0 ? def.clearance + .1f - def.drop + 9.81f/(omega*omega) - wheelLen[i] : 0.f;
    }
    vec3 traceBefore{0};
    float traceImpulse = 0;
    float tireSlip() const { return slip; }
    bool brakeLamps() const { return braking && occupied; }
    float brakeWork() const { return braking ? pedal * grip4 : 0.f; } // 0..1, for the sound: pedal while the wheels are on the ground
    float grip4 = 1;                // share of the wheels touching the road
    const WheelState& wheel(int i) const { return wheels[i]; }
    float steerLimit() const;                 // most the front wheels turn at this speed (radians)
    float steerFor(float wheelAngle) const;   // stick position that gives this wheel angle, for the AI drivers
    float throttleAmount() const { return appliedThrottle; }
    bool shifting() const { return shiftTime > 0.04f; }
    void resetUpright();
    void place(vec3 pos, float yaw); // put it somewhere else, standing still
    bool driven = false;        // the player has had it
    vec3 doorPosition(int side = 0) const; // where people get in and out: 0 the driver's side, 1 the other
    void flingDoor(int side) { flung[side & 1] = 0.9f; } // thrown open on the move; the wind shuts it again
    std::string debugWheels() const; // per-wheel contact / suspension info for diagnostics
    float bodyBottomOffset() const { return bodyHalfH; }
    JPH::BodyID bodyId() const { return body; }
    float consoleBrakeScale = 1.f; // per instance, never saved
    int esc = 2;                   // stability control: 2 on, 1 sport (lets it slide some), 0 off. Only the player can turn it down
    float absWork = 0;             // 0..1 the anti-lock brakes chattering, for the pad
    float drifting() const { return driftHold > 0 ? drift : 0.f; }
    float escWork = 0;             // 0..1 what it is doing right now, for the lamp
    float tuck = 0;                // front-drive car just let off the pedal in a bend: the tail helps it round
    float centreLock = 0;          // 0..1 how far the clutch between the axles is closed
    float devPower = 1.f, devGrip = 1.f, devRear = 1.f; // the developer menu
    float raceBrakes = 1.f;        // during a race: real stopping distances, and a pedal with more travel
private:
    const VehicleDef* maker;       // the model in the library
    VehicleDef own;                // this one's figures
public:
    const VehicleDef& def = own;
    const VehicleDef& stock() const { return *maker; }
    static VehicleDef tuned(const VehicleDef& stock, const CarMods& m);
    void fit(const CarMods& m);    // puts the parts on; the car should be standing still
    CarMods mods; CarInterior cabin;
    uint32_t kept = 0;             // the player's own car: its number in Game::myCars, else 0
    vec3 paint;
    // What sets this one apart from others of its model: two-tone and stripes, dirt, wheels, something on the roof.
    void dress(Rng& r);
    uint32_t livery = 0;      // bits for the paint shader: 0-2 scheme, 3-5 dirt, 6-8 second colour, 9-10 finish: metallic, gloss, matte, pearl
    int8_t wheelChoice = -1, load = -1, wallShown = -1; // wallShown: a tyre profile being looked at in a workshop, not fitted yet
    bool braking = false;
    float pushed = -1;        // a plane: m/s a tug moves it tail first; less than 0: none
    bool occupied = false;
    static inline const Vehicle* screensOf = nullptr; // whose screens the live picture was drawn for
    bool gentle = false;      // an ordinary driver: pulls away without spinning the wheels
    int signal = 0;           // indicators: 1 left, -1 right
    bool hazard = false;
    float steerAmount() const { return steerSmoothed; }
    float upsideDownTimer = 0;
    bool playerDriving = false; // the player's car rights itself after a while upside down; others stay on their roof
    float tumble = 0;           // seconds left in which the anti-tip assist is off (after big hits and blasts)
    float sideTimer = 0;        // resting on its side
    // Sideways the tyres hold more than their figure at street speeds, less so the faster it goes: a block's corner is
    // 15 m across, and real grip would mean taking every one of them at a crawl.
    static float biteAt(float v) { return lerpf(1.32f, 1.04f, saturate((v - 14.f) / 26.f)) + 0.18f * smoothstepf(5.f, 10.f, v) * (1.f - smoothstepf(17.f, 28.f, v)); } // extra through town corners
    float bite = 1.f, brakeTurn = 0.88f, held = 0, lastShove = 0;
    float gripScale = 1.f;    // < 1 on wet roads and loose ground
    float wheelGrip[4] = {1, 1, 1, 1}; // the same for each wheel, for the player's car: two wheels on the grass pull it round
    float draft = 0;          // 0..1 tucked in behind another car: less air to push
    bool offRoad = false;     // on sand, grass or dirt
    float scraping = 0;       // 0..1 bodywork dragged along something, fades (for the sound)
    float lastImpact = 0;     // sudden velocity change in the latest physics step, in g
    float blow = 0;           // the hardest one since the last drawn frame: physics steps and frames don't line up, so per-frame code reads this
    float thump = 0;          // 0..1 how hard the suspension was hit since the last drawn frame
    void newFrame() { blow = blowNext; thump = thumpNext; blowNext = thumpNext = 0; }
    static constexpr float HEALTH = 1400.f, CRASH_FLOOR = 350.f, BURNS_AT = 200.f; // crashes alone wear a car down to the floor, never to the fire
    mat4 bodyMatrix(float alpha) const; // the bodywork, rocking on its springs; the wheels don't
    // damage: bullets / crashes / blasts lower health; below 25% the engine burns and the car explodes
    float health = HEALTH;
    float condition() const;    // 0..1, what a buyer sees: bodywork first, then what is under it
    bool wrecked = false;
    float burnTimer = -1.f;
    float fuel = 0.7f;        // 0..1 of a tank (game_fuel.cpp)
    bool dry = false;         // nothing left in it: creeps
    bool flatTyres = false;   // at least one tyre is down, until repaired
    uint8_t flats = 0;        // which: one bit a wheel
    float regen() const;
    int fuelLevel() const, engineLevel() const; // 0 fine, 1 amber, 2 red: tank or battery; engine
    float cough = 0; bool engineDead() const; // shot or battered to a standstill, however good the bodywork
    bool popTyre(int i);      // false: it was flat already
    int flatCount() const { int n = 0; for (int i = 0; i < 4; i++) n += flats >> i & 1; return n; }
    vec3 wheelAt(int i) const;
    int tyreOnRay(vec3 from, vec3 dir, float reach, float& at) const; // the first tyre a bullet meets, -1 for none
    void applyImpulse(vec3 impulse, vec3 at);
    CarDamage& damage();                 // made on first use
    const CarDamage* damaged() const { return dmg.get(); }
    void repair();
    static float peakPower(const VehicleDef& d);
    static int bendBudget;               // dents that may still be worked into meshes this frame

private:
    void flyStep(float dt); float sinking = 0, wave = 0, backing = 0;
    static float f_drag(float along, float plan, bool floats) { return along * (floats ? lerpf(0.30f, 0.045f, plan) : 0.9f) + (floats ? 0.f : along * std::fabs(along) * 0.05f); }
    float tailHeld = 0;
    bool flying = false;
    float doorAt[2]{}, doorWant[2]{}, flung[2]{};
    struct DoorViews { GpuMesh m[4][5], bare, bareFar; };
    mutable std::unique_ptr<DoorViews> doors; // stretches of the body meshes, drawn apart while a door is open
    Physics& phys;
    JPH::BodyID body;
    JPH::Ref<JPH::VehicleConstraint> constraint;
    VehicleInput input;
    float steerSmoothed = 0;
    float appliedThrottle = 0;
    bool appliedReverse = false;
    float slip = 0;
    float drift = 0;           // 1 = sliding on purpose (handbrake), fades out
    float tailFree = 0;        // 0..1 how far the power may push the tail out, with nobody and nothing to stop it
    float driftOut = 0;        // how long he has steered against a slide
    float driftHold = 0;       // seconds a slide begun with the handbrake or the power is left to the driver before the electronics may have it back
    float pathRate = 0;        // how fast the direction of travel turns, rad/s, + = left
    float absPhase = 0, brakeFeel = 1, tailLoose = 1;
    bool handbrakeOn = false;
    void buildDrive();         // wheels, springs, engine and tyres from def
    void dropDrive();
    void shiftGears(float forwardIn, float dt);
    float revsShown = 900;
    bool eased = false;       // pushed along directly this step (gentle)
    bool direct = false;      // the engine's pull goes in at the tyres
    float treadSpin = 0;      // m/s the driven tyres turn faster than the road goes by
    float enginePull = 0, driveUse[4]{};   // newtons at full throttle; the share of each tyre's grip that driving takes
    bool drives(int i) const;
    void drive(float pedal);
    void steady(float yawError, float want, float slide, float hold, int grounded); // single wheels braked to bring it back in line
    float pushing = 0;         // seconds it has been going straighter than asked
    float escCut = 0;          // share of the engine's pull it takes away
    int wallLook() const;      // which of the four wheel meshes
    bool engineOn = true; float engineHold = 0; // hybrids
    int gearNow = 1; float shiftWait = 0, shiftTime = 0, thrSmooth = 0, finalDrive = 3.4f;
    WheelState wheels[4];
    vec3 prevPos{0}, curPos{0};
    quat prevRot{1, 0, 0, 0}, curRot{1, 0, 0, 0};
    vec3 lastVel{0};
    float climb = 0, kerbed = 0; // how fast the road is taking it up; seconds since a kerb
    float blowNext = 0, thumpNext = 0, wheelLen[4]{};
    vec2 sway{0}, swayPrev{0}, swayRate{0}; // extra pitch and roll of the body, radians
    float pedal = 0;           // brake pedal now, 0..1
    float stopHold = 0;        // keeps the brakes on for a moment after stopping, before the pedal means reverse
    mat4 wheelLocal[4];
    float bodyHalfH = 0.5f;
    std::unique_ptr<CarDamage> dmg;
};
