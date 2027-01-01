#include "game/pilot.h"
#pragma once
#include "game/dispatch_radio.h"
namespace builder { struct StreetIndex; }
#include "game/interaction.h"
#include "airport/operations.h"
#include "game/city.h"
#include <map>
#include "game/drive_trace.h"
#include "game/melee.h"
#include "game/police_spawn.h"
#include "game/race_line.h"
#include "game/race_timing.h"
#include "render/renderer.h"
#include "platform/input.h"
#include "world/world.h"
#include "game/physics.h"
#include "game/vehicle.h"
#include "game/player.h"
#include "audio/audio.h"
#include <memory>
#include <functional>
#include "core/settings.h"
#include "game/weather.h"
#include "game/peds.h"
#include "game/traffic.h"
#include "game/weapons.h"
#include "game/street_rules.h"
#include "game/effects.h"

struct SDL_Window;

struct GameStartOptions {
    uint64_t seed = 0; // debug: vary the crowd, police and aim (0 = the usual)
    float hour = 18.2f;
    bool hasPos = false; float x = 0, z = 0;
    float yaw = 0, pitch = -0.15f;
    bool inCar = false, autoDrive = false, autoRun = false, showMap = false, forceTouch = false, lowQuality = false, fly = false;
    bool bot = false, god = false; // --bot: a test bot plays the active job; --god: it can't die
    std::string testPlace;   // --place name: put the test mission there
    int lineup = 0; float lineupGap = 0.9f, lineupTurn = 0; vec3 lineupCam{5.5f, 1.3f, 0}; uint64_t seedPeople = 5;
    bool openPause = false;
    bool editor = false;     // the World Builder: the map can be changed while it runs
    bool noSave = false;     // debug switches in use: leave the saved game alone
    int testRace = -1;       // debug: --race n, start this race at once
    int testMission = -1;    // debug: start a mission of this type at once, next to its place
    float camDist = 0, camHeight = 0;
    bool camFixed = false; vec3 camPos{0}; // --campos x,y,z: fixed debug camera (uses --yaw/--pitch), spawn unaffected
    float simSeconds = 0;
    std::string vehicleId = "sports"; // --vehicle id (for --car)
    vec3 orbit{0};          // --orbit angle,dist,height: look at the player's car from this side (0 = from the front)
    bool firstPerson = false; // --fp
    float autoSlide = 0;     // --slide t: pull the handbrake for t seconds when --steer kicks in
    float autoSteerAt = 3.f; // --steerat t: when --steer kicks in
    bool navSet = false; vec2 navTo{0}; // --goto x,z: starts with a destination set
    float autoSteer = 0; // --steer s: auto-drive steers s (-1..1, + = right) after 3 s (handling tests)
    WeatherMode weather = WeatherMode::Dynamic; // --weather dynamic|clear|rain|storm
    uint32_t weatherSeed = 0;                   // --weatherseed n (0 = random)
    bool crowdTest = false;
    int startWanted = 0;                        // --wanted n: start with n stars (testing)
    bool openShop = false;                      // --shop: open the shop menu if spawned at a counter (testing)
    int testWeapon = -1;                        // --weapon n: give everything, hold weapon n, aim and fire after 2 s (testing)                     // --crowd: spawn pedestrians close by (testing)
};

constexpr int PAUSE_ITEMS = 18, SAVE_SLOTS = 4, GRAPHICS_ITEMS = 14;
// Quality settings from the saved graphics options (mobile picks lighter defaults for "auto").
QualitySettings qualityFromSettings(bool mobile);
extern bool rayTracingReady;

CarLook lookOf(const Vehicle& v); // paint, parts and cabin as they are now
// Combined counters on older maps, separate Circuit Cove on newer ones.
template<class T = LandmarkType> constexpr T electronicsCounter() {
    if constexpr (requires { T::Electronics; }) return T::Electronics;
    else return T::Store;
}

class Game {
public:
    DriveTrace recorder;
    FrameProfile lastFrame; // timings of the last whole frame, for the overlay (set by main)
    bool mobileDevice = false; // lighter graphics defaults (set before init)
    bool init(Renderer* r, Input* in, SDL_Window* w, const GameStartOptions& opt);
    void update(float dt);
    void render();
    void shutdown();
    void onFocusLost();
    bool wantsQuit = false;

private:
    friend class Editor; // src/editor: the World Builder, a program of its own
    interaction::TapHold contextButton;
    int workoutZone() const;
    bool pumpShortcut=false;
    bool canPumpShortcut() const;
    std::string zonePrompt(const char* verb);
    bool bare = false;   // nothing drawn over the picture
    Renderer* renderer = nullptr;
    Input* input = nullptr;
    SDL_Window* window = nullptr;
    GameStartOptions opts;
    Physics physics;
    World world;
    VehicleLibrary vehicleLib;
    Player player;
    swimming::State swim;
    bool afloat() const { return swim.active && !swim.wading; } // out of his depth: no gun, no cover, no talking
    vec3 swimPrevious{0}; float swimRim = 0; // how far off the side of the pool is while he climbs out
    void climbPose(HumanPose& p) const;
    bool swimCorrected = false;
    Audio audio;
    Weather weather;
    Ragdolls ragdolls;
    int playerRag = 0;        // the player's body while wasted or tumbling
    vec3 playerKick{0};       // what knocked them down
    PedSystem peds;
    TrafficSystem traffic;
    Rng aiRng{2024};
    std::vector<TrafficBody> trafficBodies;
    std::vector<PedObstacle> pedObstacles;
    // combat
    Effects effects;
    Arsenal arsenal;
    float playerHealth = 100, playerArmor = 0;
    brawl::State fists; // GPT's: when a block was well timed, and the buttons held over
    struct Melee { // game_melee.cpp
        uint32_t foe = 0, held = 0, turn = 0, body = 0;            // who he is at it with; whose head he has hold of; whose go it is among the others; who is being gone through
        float hot = 0, stun = 0, stepT = 0, knock = 0, near_ = 0, face = 0, leave = 0, loot = -1; vec3 back{0}; // hot: seconds since the last blow, counted down
        int step = 0, last = 0, square = 0, taught = 0; bool riposte = false, swing = false;
    } melee;
    bool canBrawl() const;
    Ped* brawlTarget(float reach);
    bool throwBlow(int asked = 0);
    void blowLands();
    void updateMelee(float dt);
    void foeBrawls(Ped& p, float d, float dt);
    void foeLands(Ped& p, float d);
    void updateLoot(float dt);
    bool circuitKit = false, storeScanner = false;
    struct Gadgets { bool laser = false, scanner = false, tag = false; int jammers = 0; } gadgets; // from Circuit Cove: steadier shots, hearing when units are sent, the last car on the map, alarm calls held up (one each)
    uint32_t tagged = 0; // the car last driven
    struct Counter { int lm = -1, mode = 0, seen = 0, jammed = -1; uint32_t who = 0; std::vector<vec3> way; size_t at = 0; float t = 0; bool told = false, fight = false; vec3 ease{0}; } counter; // game_counter.cpp: the shop he is near, and who works there
    bool clerkServes(int lm) const;
    void closeCounter(); void updateCounter(float dt); void jamAlarm();
    void drawCounter(float W, float H, float s);
    void robMark(int index, float x, float y, float r) const;
    static bool watchCounter(const Landmark& l) {
        return l.name=="Calusa Watch & Jewelry" || l.name=="Meridian Pawn";
    }
    static bool commercial(const Landmark& l) { return watchCounter(l) || l.type==electronicsCounter(); }
    static bool counterTarget(const Landmark& l) {
        return l.enterable && l.shop.empty() && shop_loot::buyer(l.name)==shop_loot::Buyer::None &&
            ((l.type == LandmarkType::Store && city::retail.storeTill && l.name.rfind("Jetstream Fitness",0)!=0) ||
             (l.type==LandmarkType::Clothes && city::retail.clothesTill) ||
             (l.type==LandmarkType::Burger && city::retail.foodTill) || l.type == LandmarkType::Sneakers || l.type == electronicsCounter());
    }
    const char* robberyLabel(int index) const;
    bool heldShot = false; // the trigger is pulled, the gun still on its way up
    float bloom = 0;        // the crosshair spreading with each shot
    float aimBlend = 0, fireHold = 0, shake = 0, hitMarker = 0, hurtFlash = 0, playerHitCooldown = 0;
    float wastedTimer = -1;
    struct Grenade { vec3 pos, vel; float fuse, spin; int weapon=W_GRENADE; };
    std::vector<Grenade> grenades;
    struct FirePatch { vec3 pos; float life=6.f, tick=0; };
    std::vector<FirePatch> incendiaries;
    bool aimingNow() const;
    bool swimEntry = true; float fallSpeed = 0; // for the splash going in
    struct AimLock { uint32_t id = 0, last = 0; float age = 0, held = 0, gone = 0, hidden = 0; vec2 turning{0}, was{0}, going{0}; float letGo = 0; vec2 nudge{0}; bool flicked = false; } aimLock; // game_aim.cpp
    bool isThreat(const Ped& p) const;
    uint32_t pickTarget(float side, bool threatsAhead = false);
    bool steerAim(float dt); // true: the view is being held on somebody
    void updateCombat(float dt);
    void fireWeapon();
    vec3 muzzlePos() const;
    void explode(vec3 pos, float power, Vehicle* source, float damage=-1);
    // game_driveby.cpp: a gun out of the car window
    struct DriveBy { bool on = false; float blend = 0, rise = 0, side = 1, calm = 0; Vehicle* broke = nullptr; int brokeSide = 0; } lean;
    void updateDriveBy(float dt); vec3 windowMuzzle() const; void leanPose(HumanPose& pose, vec3& seat) const; void leanGun(HumanPose& pose, BonePose& bp, const mat4& root) const;
    // game_dev.cpp: the developer menu, F6
    struct Dev { float rear=1, density=100; bool belt=false,freezeWanted=false; int fixedStars=0; bool open = false, freeze = false, drive = true, god = false, ammo = false, quiet = false, clock = false, fly = false, flying = false, byKey = false, tested = false, boxes = false, roads = false, parking = false, splines = false, telemetry = false;
        int tab = 0, at = 0, scroll = 0, drag = -1; float power = 1, grip = 1, pace = 1, flySpeed = 24, held = -1; vec3 eye{0}; vec2 last{0}; std::vector<Vehicle*> made; } dev;
    bool updateDev(float& dt); void drawDev(float W, float H); void drawDevWorld(float W, float H); void devSpawn(const VehicleDef& d, bool drive); void devGo(vec3 to);
    void devPage(int tab, void* rows);
    pilot::Seat<Vehicle,Actions> flight;
    bool pilotInput();
    bool boardPlane(Vehicle*,int);
    struct DevRow { std::string group,label,command; };
    int garageCount(int group) const {
        int n=0;
        if(group>=1 && group<=3) for(auto& l:world.data.landmarks) n+=garageGroup(l)==group;
        return n;
    }
    float devGet(const std::string& key) const;
    std::vector<DevRow> devRows() const;
    std::string devCommand(std::string command);
    static int garageGroup(const Landmark& l) {
        if(l.type==LandmarkType::Safehouse) return 1;
        if(l.type!=LandmarkType::Garage) return 0;
        return l.garage==4 ? 1 : l.garage==3 ? 3 : l.garage<3 ? 2 : 0;
    }
    struct Residence { int stash=0; std::map<int,bool> bought; std::map<uint32_t,int> bay; } home;
    void initWestern();
    void updateWestern(float dt);
    // game_blast.cpp: petrol pumps that go up, tyres that go down
    struct GasPump { vec3 at; float hurt = 0, fuse = -1, since = 0; bool blown = false; };
    // game_air.cpp: planes that fly from the airfield, its radar and wind sock
    struct Plane { int kind = 0; float s = 0, speed = 0, wait = 0, yaw = 0, pitch = 0, bank = 0, power = 0, turn = 0, gear = 1; vec3 pos{0}, prev{0}; quat rot{1, 0, 0, 0}, prevRot{1, 0, 0, 0}; bool fresh = true; JPH::BodyID body; };
    struct Air { std::vector<Plane> planes; float clock = 0, struck = 0; GpuMesh *sockMesh = nullptr, *radarMesh = nullptr, *body[2][2] = {}, *prop[2][2] = {};
        // the player's (game_flight.cpp)
        struct Own { int kind = 0; std::unique_ptr<Vehicle> v; vec3 home{0}; float yaw = 0; vec3 paint{1}, trim{1}; GpuMesh* body[2] = {}; bool extra = false; float gone = 0, quiet = 0; };
        std::vector<Own> fleet; GpuMesh *blades[5][2] = {}, *cabin[5] = {}; bool stocked = false, fresh = false, seen = false, tested = false; float tip = 0, boom = 0, lastYaw = 0, lastPitch = 0, testHead = 0; vec2 look{0}; vec3 viewDir{0, 0, 1}, viewUp{0, 1, 0}; } air;
    struct AirHold { float pitch = 0, roll = 0, yaw = 0, side = 1; bool home = false; float push = 0; } airHold; bool atGate(const Vehicle& v) const;
    bool roomForPlane(int kind, vec3 at, float yaw); Vehicle* makePlane(int kind, vec3 at, float yaw, vec3 paint, vec3 trim, bool extra); void dropPlane(size_t i); vec3 seaMooring(float& yaw);
    void bindFlight(); void fly(Vehicle& v, const Actions& a, float dt); bool flyTest(Vehicle& v, flight::Stick& s, float dt); void stepPlanes(float dt, bool after); void updateFleet(float dt); void renderFleet(); bool planeCamera(float dt); void drawPlaneHud(float W, float H, float s);
    city::Config cityData;
    city::Order meal;
    city::Training gym;
    bool visitVenue(float dt,bool use);
    // game_wheel.cpp: the loadout wheel, what is in his pockets and what he has taken off
    neighborhood::Player hood; struct Wheel { bool open = false; float show = 0; int tab = 0, pick = -1, item = 0; vec2 point{0}; int gun[7] = {-1, -1, -1, -1, -1, -1, -1}; } wheel; struct Closet { bool ready = false; Outfit other; uint8_t hat = 0; vec3 hatColor{.1f}; int glasses = 0; float armor = 0; } closet;
    float updateWheel(float dt); void wheelTake(); void drawWheel(float W, float H, float s) const; void consume(const std::string& id); float focus() const; std::vector<std::string> pockets() const; static std::string itemName(const std::string& id);
    void gymPose(HumanPose& p, mat4& root); void renderGym(); struct GymLook { float swing = 0, rate = 0, turn = 0; int blow = 0, station = 0; double at = 0; GpuMesh* bag = nullptr; } gymLook; // game_gym.cpp
    void renderBeach(); std::vector<uint8_t> bathers; std::vector<double> bathersBack; int bathersHour = -1; // game_beach.cpp: 0 nobody, 1 somebody; until when the place stays empty after a fright

    float foodTrip=-1,foodDelay=25,foodWait=0;
    struct AirportState {
        psia::Security security;
        psia::Dispatch dispatch;
        Vehicle* scheduled=nullptr;
        psia::Mover ground[6]{}, travelers[8]{};
        uint32_t ids[8]{}, patrons[4]{};
        bool ready=false, cleared=false;
    } airport;
    void updateAirport(float dt);
    void updateAir(float dt); void renderAir(); void shutdownAir();
    std::vector<GasPump> gasPumps; Vehicle* shootAt = nullptr; // (the second for tests only)
    GasPump* pumpNear(vec3 at, float within);
    void updateBlasts(float dt);
    void renderBlasts();
    void popTyre(Vehicle& v, int i);
    void limp(Vehicle& v, float dt);
    void crossSpikes(float dt);
    void damageVehicle(Vehicle* v, float dmg, vec3 at, vec3 dir);
    void explodeVehicle(Vehicle* v);
    // crashes (game_crash.cpp)
    struct Debris { GpuMesh* mesh = nullptr; vec3 pos{0}, vel{0}, spin{0}, color{1}; quat rot{1, 0, 0, 0}; float age = 0; bool still = false; };
    std::vector<Debris> debris;
    struct Soft { vec3 pos{0}, vel{0}, spin{0}, way{0}; quat rot{1, 0, 0, 0}; float bend = 0, bendV = 0; bool loose = false, still = false; }; std::vector<Soft> soft; const void* softOf = nullptr; GpuMesh* softMesh[2] = {}; void updateSoft(float dt); void renderSoft(); // game_soft.cpp
    vec3 engineSpot(const Vehicle& v) const; // where its smoke comes from: front, middle or rear
    std::vector<Touch> touches;
    double lastGlass = -1;
    void updateCrashes(float dt);
    void hitLamps(float dt); void hitFences(float dt);      // cars about to run into street lamps
    void crashEvents(Vehicle& v, const std::vector<struct DamageEvent>& ev);
    void renderDebris();
    void hurtPlayer(float dmg, vec3 kick = vec3(0), bool armoured = true);
    void respawnAtHospital();
    Vehicle* vehicleForBody(JPH::BodyID id);
    void drawCombatHud(float W, float H, float s);
    bool audioOk = false;
    GpuMesh* cube = nullptr; GpuMesh* helmetMesh = nullptr; GpuMesh* pumpMesh[2] = {}; // a gas pump, whole and burnt out

    // shops (game_shops.cpp): walk-in landmarks with a counter, plus the drive-in Fresh Coat
    struct ShopItem { std::string label, note; int price; int kind; int arg; };
    std::vector<ShopItem> shopItems;
    int shopOpen = -1, shopSel = 0;   // landmark index of the open shop menu
    float garageCooldown = 0;
    bool inTunnel = false;
    float tunnelDeep = 0;  // how far inside it the camera is, 0..1 over the first 45 m from a mouth
    double eyeAt = 0; float darkEye = 0;     // 1: used to the dark, out where there is no lamp
    float eye = 0;         // -1 dazzled .. 1 still used to the light: follows tunnelDeep late
    bool indoors = false;             // camera inside a walk-in interior (no rain)
    int interiorAt(vec3 p) const;
    int counterNear(vec3 p) const;
    void openShop(int lm);
    void buildShopItems();
    void shopBuy(int i);
    bool updateShop();                // true while the shop menu has the controls
    // how a theft feels, the card of the car and the Auto Drive camera (game_theft.cpp)
    struct Hands { uint32_t id = 0; int stage = 0, arcs = 1, in = 0; float age = 0, seed = 0, half = 0.2f, good = 0, tick = 0, needle[2] = {}, sweet[2] = {}; } hands; // stage: 1 at the door, 2 at the ignition; -1..1 along the arcs
    struct DoorWalk { uint32_t id = 0; int side = 0, points = 0, at = 0; bool there = false; float age = 0; vec3 path[4]{}; } doorWalk;
    struct CarCard { Vehicle* look = nullptr; vec4 hint{0}; const Vehicle* car = nullptr; float inCar = 0; bool open = false, told = false, trigger = false; float held = 0, show = 0, age = 0; vec4 all{0}, toggle{0}, less{0}, more{0}; } carCard;
    // game_cine.cpp: the pictures taken while the car drives itself
    struct Cine {
        enum Shot { Hero, Windscreen, Flank, Kerb, Crane, Shoulder, Wide, SHOTS };
        bool driving = false, on = false, showing = false, slow = false, manual = false; int shot = -1, last = -1, tries = 0;
        float left = 0, age = 0, away = 0, bars = 0, side = 1, hidden = 0, crowd = 0, pole = 0, pace = 0, seed = 0, clock = 0; vec3 spot{0}, lag{0}, lastVel{0};
    } cine;
    bool cineBegin(int shot); float cineShare(int shot) const;
    Vehicle* carById(uint32_t id);
    static constexpr bool LOCK_GAME = false; // needles to keep in the green for locks, ignitions and safes: off since 0.46.1, two thumbs on a phone could not do it
    float workHands(float dt, bool cabin, bool premium);
    bool stepToDoor(float dt, Vehicle& v);
    void smashDoorGlass(Vehicle& v);
    void theftPose(HumanPose& p, const mat4& root);
    void hotwirePose(HumanPose& p) const;
    void drawTheft(float W, float H, float s);
    Vehicle* cardCar() const; // the one driven, or the one he is standing beside
    void updateCarCard(float dt);
    void drawCarCard(float W, float H, float s);
    void updateCine(float dt);
    bool cineCamera(vec3& want, vec3& f, float& fov);
    void drawCineBars(float W, float H);
    // the workshop and the player's own cars (game_garage.cpp)
    struct MyCar { uint32_t id = 0; std::string model; CarLook look; vec3 pos{0}; float yaw = 0; bool wrecked = false, bought = false; float fuel = 0.8f; }; // bought: from the dealer, so it sells for what it is worth
    std::vector<MyCar> myCars; uint32_t lastCarId = 0; Vehicle* starter = nullptr;
    struct GarageRow { std::string label, note; int price = 0, act = 0; };
    struct GarageMenu { bool open = false, sure = false; int lm = -1, page = 0, sel = 0, root = 0, sub = 0; Vehicle* car = nullptr; CarLook now, look; std::vector<GarageRow> rows; float age = 0; vec3 eye{0}, at{0};
        int phase = 0; float run = 0, takes = 1, way = 1, rush = 2, back = 1, spin = 0, high = 0; vec2 from{0}, dir{0}; } garage; // phase: driving in, on the turntable, at rest; back: -1 when reversing in
    struct RollOut { Vehicle* car = nullptr; int lm = -1; float age = 0, pace = 0; } rollOut;
    void driveBay(float dt);
    void clearBay(const Landmark& l);
    float frameDt = 1.f / 60.f;
    bool garageInside() const;
    MyCar* myCar(uint32_t id);
    Vehicle* liveCar(uint32_t id);
    void noteCar(Vehicle& v);
    Vehicle* bringCar(MyCar& c, vec3 pos, float yaw);
    void fetchCar(int i);
    int partPrice(int page, int i) const;
    int sellPrice(const Vehicle& v) const;
    void garageRows();
    void openGarage(int lm);
    void closeGarage();
    void garagePick();
    void updateGarageMenu(float dt);
    void garageCamera(vec3& eye, vec3& f);
    void drawGarage(float W, float H, float s);
    void updateGarage(float dt);
    void renderClerks();
    void renderLineup(bool spawnOnly = false);
    void drawShop(float W, float H, float s);
    void drawShopPrompt(float W, float H, float s);

    // robbing a gas station (game_robbery.cpp)
    struct Heist {
        neighborhood::Social social;
        enum Mode : uint8_t { Calm, Caught, Stall, Refuse, Till, TillDone, ToSafe, Safe, Beaten, Fight, Run, Gone } mode = Calm; // the clerk's
        struct Guest { uint32_t id = 0; int does = 0, was = 0, spot = 0; /* 1 cowers, 2 runs, 3 fights */ float wait = 0; std::vector<vec3> way; size_t at = 0; };
        struct Doing { int what = 0; float t = 0, need = 0; vec3 at{0}; } act;
        struct Gain { int cash; bool goods; float left; };
        int lm = -1; uint32_t clerk = 0; std::vector<Guest> guests; std::vector<vec3> way; size_t at = 0; std::vector<Gain> gains;
        float t = 0, held = 0, gunOff = 9, nerve = 0, wary = 0, heard = 0, rest = 30, done = 0, left = 0, later = -1, panel = -1, swing = 0, lid = 0, pick = 0, scoop = 0, vault = -1;
        shop_loot::Response answer = shop_loot::Response::Comply; int trip = 0, handed = 0, onCounter = 0, told = 0, shots = 0, heardShots = 0;
        int till = 0, box = 0, safe = 0, glass[2] = {0, 0}; bool smashed[2] = {false, false}, snack = false;
        bool fresh = true, open = false, unlocked = false, tapeRuns = true, touched = false, robbed = false, loud = false, guns = false, reported = false, presses = false, asked = false, warned = false, booked = false, disarmed = false, gone = false;
        vec3 from{0}, to{0}; JPH::BodyID door;
    } heist;
    // a payday lender (game_payday.cpp)
    struct Payday {
        struct Doing { int what = 0; float t = 0, need = 0; vec3 at{0}; } act; struct Gain { int cash, kind; float left; }; std::vector<Gain> gains;
        int lm = -1; uint32_t guard = 0, teller[2] = {0, 0}, keeper = 0; JPH::BodyID door[3]; bool open[3] = {false, false, false}; float swing[3] = {0, 0, 0}, lid = 0, fuse = -1; // doors: staff, steel, back
        int tray = 0, onTray = 0, drawer[2] = {0, 0}, safe = 0, goods[2] = {0, 0}, shots = 0, heard = 0, mood[2] = {0, 0}; // mood: 0 calm, 1 hands up, 2 filling the tray, 3 down behind the counter
        float wary = 0, confront = 0, guardHeld = 0, guardDraw = 0, guardLoose = 0, nerve = 0, fear[2] = {0, 0}, t[2] = {0, 0}, idle[2] = {0, 0}, button = -1, answer = 0, scoop = 0, shaken = 0, call = 0, keeperHeld = 0;
        bool fresh = true, touched = false, robbed = false, booked = false, reported = false, calledIn = false, gone = false, loud = false, panelOff = false, cracked = false, warned = false, calmed = false, yield = false, guardMad = false, guardOut = false, told = false, asked = false, keeperDone = false; float bang = 0, word = 0; std::vector<uint32_t> dead;
    } payday;
    std::vector<GpuMesh*> ownMeshes; // made the first time they are drawn, let go of at the end
    shop_loot::Goods fenceBag; // on the player, independent of vehicle security and the yard
    int marked = 0; // marked bills carried: no good until a fence has changed them
    float markedRate() const; void openPayday(int lm); void closePayday(); bool payRecord(); void payReport(const char* how, float within); void payEarn(int amount, int kind); int paydayChoice(vec3& at) const;
    void paydayInput(float dt); void updatePayday(float dt); void paydayPose(HumanPose& p, const mat4& root) const; void renderPayday(); void drawPayday(float W, float H, float s); void paydayBot(float dt);
    int take = 0; float away = 0; // cash carried, not his yet
    std::map<int, float> shopRest; // seconds until a robbed one has anything again
    int goodsHeld() const;
    void openStation(int lm); void closeStation();
    bool onRecord(); void tipOff(const char* how, float within = 0); void earn(int cash, bool goods);
    int heistChoice(vec3& at) const;
    void heistInput(float dt); void updateHeist(float dt); void robberyBot(float dt);
    void heistPose(HumanPose& p, const mat4& root) const;
    void drawDuffel(const BonePose& bp, const mat4& root); void renderHeist();
    float hudDrop() const; void drawHeist(float W, float H, float s);
    void drawHands(float W, float H, float s, const char* title, float progress, bool cabin);

    // police and wanted level (game_police.cpp)
    struct PoliceUnit {
        Vehicle* car = nullptr;
        uint32_t cops[4] = {0, 0, 0, 0};
        int seats = 2;                       // crew size (SWAT vans carry four)
        bool swat = false;
        bool foot = false;                   // a beat officer who joined in: no car
        bool patrol = false;                 // cruising the streets while nobody is wanted
        int inCar = 2;                       // officers still in the car
        enum Mode { Chase, OnFoot, Leave } mode = Chase;
        std::vector<vec2> route; size_t routeAt = 0; float routeTimer = 0;
        float stuck = 0, reverse = 0, exitDelay = 0, age = 0, mired = 0, wedged = 0; // mired: seconds it has stood in the way of things with the suspect not far off
        vec3 wander{0}; float wanderTimer = 0;
        vec3 search{0}; float searchTimer = -1; // sweeping the roads around the last-seen point (<0: not yet)
        int weapon = 1;
        DriverAI lane;                       // ordinary driving while on patrol
        float cruise = 17.f;                 // speed when not chasing
        bool pulling = false;                // following the player for a traffic stop
        // roadblock: parked across the road ahead of the player, officers out behind it, until the player is past
        bool block = false; vec3 blockPos{0}; vec2 blockDir{0}; float blockTimer = 0;
    };
    std::vector<PoliceUnit> units;
    struct SpikeStrip { vec3 a, b; float life; };
    std::vector<SpikeStrip> spikes;
    float roadblockTimer = 4.f;
    bool spawnRoadblock(vec3 pp, vec3 vel);
    // police helicopter (4+ stars): circles the player, searchlight at night, a marksman in the door
    struct Heli {
        bool active = false;
        vec3 pos{0}, vel{0}, lightAt{0};
        float yaw = 0, rotor = 0, radius = 30, health = 700, fireTimer = 3, crash = -1, orbit = 0, leave = -1, spin = 0, seenTimer = 0;
        bool sees = false;
    } heli;
    float heliCooldown = 0, heliLos = 0;
    void updateHeli(float dt);
    void renderHeli(Lighting& L);
    bool heliRaycast(vec3 from, vec3 dir, float maxDist, float& dist) const;
    void damageHeli(float dmg);
    int wantedStars = 0;
    int starsDue = 0; float starGap = 0; // more stars on their way, and the wait until the next
    float wantedHeat = 0, unseenTime = 0, unitSpawnTimer = 0, losTimer = 0, crimeCooldown = 0, ramCooldown = 0; bool wantedSpotted = false;
    float bustTimer = 0, bustedTimer = -1;
    bool officerSees = false, interceptAhead = true; vec2 lastSeenWay{0}; int lastSeenEdge = -1; float lastSeenSpeed = 0, edgeCheck = 0; bool fastRoad(int edge) const; int roadAt(vec3 p) const; float searchFor(int stars, bool spotted) const; float sightHold = 0; // what the last look found; a blink of cover is not losing them
    dispatch::Radio policeRadio;
    const dispatch::Call* beginDispatch();
    std::shared_ptr<builder::StreetIndex> streetNames;
    builder::StreetIndex& streetIndex();
    std::string dispatchStreet(vec3 at); int dispatchGround(vec3 at);
    Surface surfaceUnder(const Vehicle& v, float wet) const; Barrier wallBetween(vec3 ear, vec3 p); // game_audio.cpp
    std::string turnOnto(bool here) const; // game_nav.cpp
    void updateDispatch(float dt); struct Line { float left = 0; bool on = false; dispatch::Call call; int count = 0; } radioLine; std::string lastStreet; // game_dispatch.cpp

    bool copsSeePlayer = false;
    vec3 lastSeenPos{0};
    void reportCrime(float heat, int minStars, vec3 at, bool copMustSee = false, float hearing = 1e6f);
    void updatePolice(float dt);
    void chaseBot(float dt); // debug
    void policeDrive(PoliceUnit& u, float dt, VehicleInput& vi);
    void copShoot(Ped& cop, float dist, float dt);
    police_spawn::Ask policeAsk(vec3 pp) const;
    bool spawnPoliceUnit(vec3 pp, bool swat = false, bool patrol = false);
    void updateBeat(float dt);          // foot and car patrols, officers joining and leaving the chase
    float patrolTimer = 6.f;
    void eraseVehicle(Vehicle* v);
    void policeCarTaken(Vehicle* v);
    void clearWanted(const char* msg);
    void finishBust();
    void nightCars(Lighting& L, bool lights);
    void renderSirens(Lighting& L);
    void drawWantedHud(float x, float y, float s);
    std::vector<vec2> findRoute(vec2 from, vec2 to) const;
    int nearestNode(vec2 p) const;
    bool lineOfSight(vec3 a, vec3 b);
    bool coverSight(vec3 a, vec3 b);    // like lineOfSight, but cars block it too
    enum CopTactic : uint8_t { TacNone, TacMove, TacHide, TacPeek };
    bool findCover(Ped& c, vec3 pp);
    void copCombat(Ped& c, float d, vec3 pp, float dt);
    struct Grapple { // held down by an officer (game_grapple.cpp)
        bool on = false; uint32_t cop = 0; int count = 0; // count: tackles so far in this chase; each is harder to get out of
        float t = 0, meter = 0.5f, kick = 0, down = 0, grace = 0, onFoot = 0;
    } grapple;
    bool tackleLands(const Ped& c); void startGrapple(Ped& c); void holdDown(Ped& c, float dt); void letGo();
    void updateGrapple(float dt); mat4 grappleRoot(vec3 p) const; void drawGrapple(float W, float H, float s);
    float bustLimit() const { return current ? 2.5f : 2.2f; }
    bool inFight() const;               // shooting going on: nothing on screen that isn't about that
    struct Retry { bool ready = false; int stage = 0; float wait = 0; std::string car; vec3 color{0.8f}; } retry; // after a job goes wrong
    void retryJob(bool fromCheckpoint);
    bool bustTackled = false;           // the current bust started with a tackle (the player is on the ground)
    float shotAgo = 99;                // seconds since the player last fired a gun
    float armedSeen = 0;                // seconds the cops still treat the player as armed
    struct Orders { // game_officer.cpp: one or two stars, officers who can see him
        enum Stage : uint8_t { Tell, Cuff, Chase } stage = Tell; uint32_t contact = 0, by = 0; // who goes over to him; who has the stun gun out
        float since = 0, still = 0, away = 0, quiet = 0, speak = 0.6f, shock = -1, rest = 0; int told = 0; bool fired = false, hit = false; vec3 miss{0};
    } orders;
    bool lethalForce() const; bool underFire(const Ped& c) const;
    std::vector<CollisionBox> openDoors; // the metal of every car door that stands open, for people and bullets
    bool doorRay(vec3 from, vec3 dir, float far_, vec3& at, vec3& n) const;
    void updateOrders(float dt); void arrestTest();
    bool copOrders(Ped& c, float d, vec3 pp, vec3 post, bool hasCar, bool sees, float dt);
    vec3 playerTargetPos() const { return current ? current->position() : player.position(); }

    void forceWanted(int stars, vec3 at);

    // people reacting to threats, and lesser crimes (game_street.cpp)
    neighborhood::Social roadsideTalk;
    uint32_t speakerDriver=0;
    float streetTimer = 0, aimCrime = 0, callCooldown = 0, fightLos = 0, violence = 0; // violence: seconds since-ish the player last let rip
    struct VehicleEntry;
    void updateStreet(float dt);
    // driving and what others make of it (game_road.cpp)
    struct RoadManners {
        DriverAI lane; float timer = 0;                         // the lane the player is in, looked up now and then
        int node = -1; vec2 dir{0}; float stopAt = 0;           // the lights ahead
        bool redAhead = false; float still = 0, fast = 0;       // seconds stood still away from a light; seconds far too fast
        float heat = 0;                                         // 0..1: how badly it has been going lately
        int signal = 0; bool byHand = false; float turned = 0, linger = 0; // indicators
    } road;
    float footStill = 0;
    struct TrafficStop { Vehicle* car = nullptr; int phase = 0; /* 1 told to pull over, 2 the officer walks up */ float timer = 0, still = 0, running = 0, rest = 0; int fine = 0; const char* why = ""; } stop;
    void updateRoad(float dt);
    void roadStats(float dt);
    void updateStop(float dt);
    void endStop(bool fled);
    void ranLight(int node, float speed);
    void trafficOffence(const char* why, int fine);
    void unsettle(VehicleEntry& e, float how);
    void honk(VehicleEntry& e, bool lean);
    void provoke(Ped& p, bool draw);
    void facedWithGun(Ped& p, float d);
    void driverOut(VehicleEntry& e, bool angry);
    void rammed(VehicleEntry& e, float speed, bool atFault);

    // things that happen in the street by themselves (game_events.cpp)
    struct StreetEvent {
        enum Kind : uint8_t { None, Stop, Chase, Mugging, Row } kind = None;
        int stage = 0, line = -1, warned = 0, cash = 0; bool bolts = false, dropped = false, took = false;
        float timer = 0, age = 0, crowd = 0, still = 0, turn = 0;
        Vehicle *car = nullptr, *other = nullptr; // other: the patrol car, or the second driver's
        uint32_t a = 0, b = 0;                    // the officer; robber and victim; the two drivers
        vec3 at{0};
    } event;
    float eventRest = 35.f; int lastEvent = 0, eventCount = 0;
    std::string speech; float speechTimer = 0;
    BonePose outPose; float outBlend = 0; double outAt = 0; // how he stood when he had got out of the car, fading into how he moves
    // talking to strangers (game_talk.cpp)
    struct Talk { uint32_t who = 0, past = 0; float t = 0, heat = 0, due = -1, leaving = 0, rest = 0, quiet = 0, mine = 99, theirs = 99; int said = 0, asked = 0, how = 0; uint8_t myHands = 0, theirHands = 0; float near_ = 0; } talk;
    const std::string& line(const char* kind);
    void startTalk(Ped& p, float heat);
    void endTalk(int how);          // 0 walks on, 1 runs, 2 fists, 3 a gun
    void updateTalk(float dt);
    void talkPose(HumanPose& p) const;
    bool gunAway = true; float idleGun = 99.f, holster = 0; int holsterFor = 0; // the gun put away while nothing is going on
    void updateHolster(float dt);
    std::string choice[2]; float choiceAge = 1.f;
    void offer(const char* a, const char* b);
    void drawChoices(float W, float H, float s);
    // petrol (game_fuel.cpp)
    struct Pump { int busy = 0; float t = 0, paid = 0; int cost = 0; float dark = 0; bool done = false; float hp = 0, own = 0; } pump; // busy: 1 filling, 2 being repaired
    void drawEngineLamp(float x, float y, float s) const;
    bool atPump(vec3 at) const;
    bool atCharger(vec3 at) const;
    void updateFuel(float dt);
    void drawFuel(float x, float y, float w, float s) const;
    VehicleEntry* entryOf(const Vehicle* v);
    void say(const char* who, const char* line, vec3 at, float secs);
    bool kerbSpot(float nearest, float farthest, vec3& pos, float& yaw, DriverAI& ai);
    Vehicle* eventCar(vec3 pos, float yaw, const DriverAI& ai);
    PoliceUnit* eventPatrol(vec3 pos, float yaw);
    bool startEvent(StreetEvent::Kind kind);
    vec3 eventPlace();
    bool eventDisturbed(vec3 at);
    void endEvent(const char* why);
    void updateEvents(float dt);
    void drawSpeech(float W, float H, float s);
    // the car a patrol is after when it isn't the player's
    Vehicle* preyOf(const PoliceUnit& u) { return event.kind == StreetEvent::Chase && u.car && u.car == event.other && u.inCar == u.seats && entryOf(event.car) ? event.car : nullptr; }

    // missions (game_missions.cpp)
    enum class MissionType : uint8_t { Hit, Steal, Robbery, Courier, Takedown, Turf, Getaway };
    static constexpr int BIG_JOB_AFTER = 3; // ordinary jobs for a contact before they offer their big one
    struct Contact { std::string name, intro; int landmark = -1; vec3 pos{0}; std::vector<MissionType> offers; int done = 0; bool bigDone = false; int regional=0;
        int authoredPlace=-1, authoredDest=-1, authoredPay=0;
        std::string authoredTitle, authoredBrief;
        bool bigReady() const { return !regional && done >= BIG_JOB_AFTER && !bigDone; } };
    // one part of a multi-stage job
    struct JobStep { MissionType type; int place = -1, dest = -1; std::string title, brief; int reward = 0; const char* carId = nullptr; };
    struct Mission {
        city::Run beats;
        city::Visit visit;
        int western=0; int lesson=0, score=0, haul=0;
        uint32_t scanId=0;
        bool soldGoods=false, washed=false;
        int saleBalance=-1;
        bool active = false;
        MissionType type = MissionType::Hit;
        int contact = -1, place = -1, dest = -1, stage = 0;
        std::string title, brief, objective, targetName, crewName;
        const char* carId = "sports";
        uint32_t crew = 0xc03030;
        float timer = -1, elapsed = 0, hold = 0, holdNeed = 10, losTimer = 0, crewHp = 0, escape = 0, fled = 0;
        int crewAlive = 0, reward = 0, payout = 0, cp = 0;
        std::vector<uint32_t> enemies; uint32_t target = 0;
        Vehicle* car = nullptr;
        float runnerGap = 0, lastSeenAge = 0;
        vec3 marker{0}; bool markerOn = false; float markerR = 4.f;
        std::vector<vec3> route;
        bool alerted = false;
        int crewStart = 0; vec3 anchor{0}; Vehicle* left = nullptr; // anchor: where the runner's car last got anywhere; left: the one they climb out of
        // big jobs: several parts played one after another, paid out together at the end
        std::vector<JobStep> steps; int step = 0, pot = 0;
        std::string bigTitle;
        bool lastStep() const { return step + 1 >= (int)steps.size(); }
    };
    std::vector<Contact> contacts;
    Mission mission, jobStart, cargoSave; // jobStart: the current part as it was given
    std::vector<int> recentPlaces;
    MissionType lastMissionType = MissionType::Turf;
    int missionsPassed = 0, missionsFailed = 0;
    float bannerTimer = -1, briefTimer = -1, contactCooldown = 0;
    bool bannerPassed = false;
    std::string bannerSub, bannerTitle; // title: empty for a mission
    void initMissions();
    void initBuyers(); void placedMarks(); void setWorld(World::Next& next); void setLayout(const std::vector<Placed>& all);
    void finishHotWheels(uint32_t id);
    int lessonsDone = 0; bool lessonSample=false;
    bool training() const { return mission.active && mission.lesson==1; }
    void startLesson(int ci);
    void updateLesson(float dt);
    void updateScore(float dt);
    void updateMissions(float dt);
    void startMission(int contact, int forceType = -1);
    bool rollMission(Mission& m, int place = -1, int dest = -1); // fill in place, reward and brief for m.type
    void beginMission(Mission& m);
    void startBigJob(int contact);
    bool nextStep();                    // on to the next part of a big job; false if there isn't one
    void releaseCrew();
    void endMission(bool passed, const std::string& why);
    int pickPlace(std::initializer_list<LandmarkType> types, int avoid);
    vec3 placeCenter(int landmark) const;
    vec3 dropBay(int landmark);
    void spawnCrew(int count, bool withTarget);
    Vehicle* spawnRunner(vec3 around, const char* id);
    bool missionCarAlive();
    void updateCrew(float dt, vec3 pp); void crewShaken(vec3 pp, int alive);
    void renderMissionMarkers();
    void drawMissionHud(float W, float H, float s);

    // street races (game_race.cpp)
    struct RaceEvent { std::string name; std::vector<vec2> via; bool loop; int laps, prize; vec3 pos{0}; float best = 0; int place = 0; std::vector<vec2> knots; std::vector<float> widths; };
    struct Racer {
        std::string name; Vehicle* car = nullptr; bool me = false;
        float s = 0;               // metres driven along the course since its first point, laps included
        float off = 0;             // from the middle of the road
        double finish = -1; int order = 0, grid = 0; bool out = false;
        race_timing::Splits splits;
        float skill = 1, dodge = 0, stuck = 0, reverse = 0;
        std::vector<float> speeds;
    };
    struct Race {
        enum Stage { None, Countdown, Running, Over } stage = None;
        int event = -1, laps = 1; float timer = 0, clock = 0, total = 0, startS = 0, lost = 0, still = 0, left = 0, wrong = 0; int beeps = 0;
        int ticks = 0;
        RaceLine line; std::vector<Racer> cars; // the player's comes first
        int place = 0;
    } race;
    std::vector<RaceEvent> raceEvents;
    int raceNear = -1; float raceHold = 0, raceQuiet = 0;
    bool racing() const { return race.stage != Race::None; }
    bool raceRoad(vec2 p, float margin) const;   // on the closed course
    void initRaces();
    void startRace(int event);
    void endRace(const char* why);
    void updateRaces(float dt);
    void stepRaceClock(float dt);
    void raceDrive(Racer& r, float dt, VehicleInput& vi);
    void placeRacer(Racer& r, float s, float side);
    Racer* racerOf(const Vehicle* v);
    int racePlace(const Racer& r) const;
    void renderRaces();
    void drawRaceHud(float W, float H, float s);
    void raceNav();
    void findTurns();                   // of nav.path

    // progress (game_save.cpp)
    bool saveEnabled = true;            // off for test runs started with debug switches
    // Slot 0 is the autosave, 1..3 are the player's own (game_save.cpp)
    bool loadProgress(int slot = 0);
    bool saveProgress(int slot = 0);
    void loadGame(int slot);
    void resetGame();
    void updateAutosave(float dt);
    std::string whySaveNot() const;     // empty: now is a good time
    void readSlots();
    std::string slotText[4]; bool slotUsed[4]{};
    float autosaveTimer = 0, savedMark = 0;
    std::string here; // the last good place to come back to, as saved
    void newGame();
    int newGameConfirm = 0;

    // test bot (game_bot.cpp)
    PoliceUnit botUnit;                  // borrows the police cars' route following
    bool botDriving = false, botBrake = false;
    float botStuck = 0, botWall = 0, botWanted = 0; float botBlocked = 0;
    vec3 botLast{0};
    vec3 botFleeTo{0};
    std::vector<vec2> botPath; size_t botPathAt = 0;
    void updateBot(float dt);
    vec3 botFlee(vec3 pp);

    struct ParkedSlot { bool spawned = false, shut = false; };
    std::vector<ParkedSlot> slots;
    struct VehicleEntry { std::unique_ptr<Vehicle> v; int slot = -1; std::unique_ptr<DriverAI> ai; bool police = false; bool mission = false; float crashQuiet = 0; float ramQuiet = 0, confront = 0; vec3 was{0}; /* velocity a step ago */ bool gunpoint = false; bool stolen = false; bool shaken = false; Outfit crew[2]; int seats = -1; /* people aboard, decided when first seen */ int airportRole=-1; bool airportDriver=false; vec3 preImpact{0}; };
    std::vector<VehicleEntry> vehicles;
    SeatTransfer transfer;
    street::Jack jack;
    // carjacking, what it looks like (game_jack.cpp)
    struct Leaving { Vehicle* car; uint32_t ped; int side; bool done = false; }; std::vector<Leaving> leaving;
    Vehicle* jackCar = nullptr; bool jackDoor = false; float hangRise = 0; // jackDoor: he came in by the far side, they go out by their own door
    bool farDoor(const Vehicle& v) const;
    void jackOut(Vehicle& v, Ped& driver); void updateJack(float dt); void letGoOfCar(Ped& d, vec3 vel, const char* why);
    uint32_t oustedId = 0;      // the driver being pulled out of the car the player is taking
    Vehicle* exitCar = nullptr; // the car the player is climbing out of
    Vehicle* current = nullptr;     // vehicle the player is driving
    float streamTimer = 0;

    // camera
    vec3 camTrail{0}; vec2 lookEase{0}; float aimRise = 0;
    float camYaw = 0, camPitch = -0.15f, camDist = 4.2f, lookIdle = 0;
    bool firstPerson = false;
    bool rearView = false; // rendered view can differ from the selected camera
    CameraView cam;
    float fovBoost = 0;
    float chaseCompression = 0;
    const Vehicle* camCar = nullptr; float camFwd = 0, camSurge = 0, camSlide = 0, camLift = 0; // driving camera: last car, speed and smoothed acceleration

    // state
    float hour = 18.2f;
    float accumulator = 0, alpha = 0;
    double gameTime = 0;
    bool paused = false, showMap = false;
    FrameProfile profHistory[240]; int profHead = 0; // frame-time graph
    int testFrame = 0; // debug
    FrameProfile gpuShown; // smoothed, for the overlay
    std::string pauseItemText(int i) const;
    void pauseActivate(int i, int dir);
    void drawPerfGraph(float x, float y, float w, float h);
    void drawPerfOverlay(float x, float y);
    int menuIndex = 0, menuPage = 0; // page 0: main, 1: graphics, 2: save, 3: load, 4: audio, 5: a job gone wrong
    bool isSetting(int i) const { return menuPage == 4 ? i < 5 : menuPage == 6 ? i < 8 : menuPage == 1 ? i < GRAPHICS_ITEMS - 2 && (i > 0 || mobileDevice) : (menuPage == 0 && i >= 5 && i <= 14); } // has values to step through
    float menuStep() const { return menuPage == 6 ? 72.f : menuPage == 1 ? 51.f : menuPage == 0 ? 42.f : menuPage == 4 ? 70.f : 64.f; } // between rows, at 1080 lines
    float menuTop() const { return menuPage == 1 ? 0.215f : menuPage == 6 ? 0.235f : menuPage == 4 ? 0.26f : menuPage >= 2 ? 0.3f : 0.205f; }
    int pageItems() const { return menuPage == 5 ? 3 : menuPage == 6 ? 9 : menuPage == 4 ? 7 : menuPage == 1 ? GRAPHICS_ITEMS : menuPage == 2 ? SAVE_SLOTS : menuPage == 3 ? SAVE_SLOTS + 1 : PAUSE_ITEMS; }
    void openMenuPage(int page); // 0 goes back to the row it was opened from
    int money = 2500;
    float fps = 0, fpsTimer = 0; int fpsFrames = 0;
    District lastDistrict = District::Ocean; float districtTimer = 0;
    std::string toast; float toastTimer = 0;
    float rumbleCooldown = 0;
    int lastStep = 0;
    struct PendingSound { float t; Sfx s; vec3 pos; float vol, pitch; };
    std::vector<PendingSound> pendingSounds;
    float overhead[5]{}; uint32_t radioCar = 0;
    float echoDist[8]{}, waveTimer = 0, engineDelay = 0; float passTimer = 0; int echoRay = 0;
    uint64_t carSlots[AUDIO_CARS]{};
    bool wasReloading = false, wasHandbrake = false;
    bool jumpQueued = false;

    void fixedStep(float dt);
    void streamVehicles();
    void spawnTraffic(vec3 pp);
    void fillTraffic(vec3 pp);
    Vehicle* spawnVehicle(const VehicleDef& d, vec3 pos, float yaw, vec3 color, int slot);
    Vehicle* nearestEnterable(float maxDist);
    float boardTime = 0.5f;          // how long getting in takes this time
    void enterVehicle(Vehicle* v);
    void exitVehicle(int side = -2);     // -2: whichever has room, -1: over the end of the car
    int doorSide(const Vehicle& v);      // 0 the driver's, 1 the other if that one is against something, -1 neither
    // Knocked down, or out of a car on the move (game_bail.cpp)
    struct Tumble {
        bool leaving = false;            // door open, about to jump
        bool down = false;               // limp, or on the way up again
        std::shared_ptr<BonePose> lying; // while getting up
        float t = 0, fall = 0, low = 0, toll = 0, owed = 0, speed = 0; bool landed = false;
    } tumble;
    // Behind something (game_cover.cpp)
    struct CoverHit { float dist = 0; vec3 point{0}, n{0}; bool high = false; Vehicle* car = nullptr; };
    struct Cover {
        bool on = false, entering = false, high = false, edge = false, door = false, peeking = false;
        vec3 n{0, 0, 1}, home{0}; int side = 1, kind = 0; Vehicle* car = nullptr; // side: 1 their left with the back to the wall
        float timer = 0, blend = 0, shoulder = 1;
    } cover;
    bool probeCover(vec3 from, vec3 dir, float range, CoverHit& out);
    void takeCover();
    void listCover();
    void leaveCover();
    bool stepCover(float dt, vec2& mv, bool& sprint, bool& strafe, float& face);
    void updateCover(float dt);
    float playerBodyHeight() const;
    bool shotBlocked(vec3 muzzle, vec3 at);
    void bailOut(int side);
    void startTumble(const BonePose& bp, vec3 at, quat q, vec3 vel, float toll);
    void updateTumble(float dt);
    void endTumble();
    void updateCamera(float dt);
    void renderCrews();
    void updateAudio(float dt);
    void later(float delay, Sfx s, vec3 pos, float vol = 1.f, float pitch = 1.f);
    void shotSound(int kind, vec3 at);
    void bulletPass(vec3 from, vec3 to);
    void bulletHit(vec3 at, vec3 normal, bool metal);
    void drawHud(const Lighting& L);
    void drawCompass(float W, float H); bool jobsOnMap() const; float mapSeen = 0, mapOut = 0; void drawMinimap(float cx, float cy, float r, float alphaV);
    void drawFullMap();
    struct MapPage { float x, y, size, lx, ly, lw, row, listY; int rows = 0; std::vector<std::pair<float, int>> near_; };
    MapPage mapPage() const;
    bool onMap(const Landmark& l) const;
    void drawMapList(const MapPage& m) const;
    // finding the way (game_nav.cpp)
    void checkRoadRoute(float dt);
    struct Nav {
        Vehicle* checkedCar=nullptr;
        vec2 checkedGoal{0};
        float checkIn=0, past=0;
        std::string routeStatus;
        std::vector<int> directed;
        bool picked = false, wasPicked = false; vec2 dest{0};      // chosen on the map
        std::vector<vec2> path; std::vector<int> turns; // the way by road; at each point -3..3: round, turn, keep left | right, 0 straight on
        size_t at = 0; vec2 here{0}, plannedTo{1e9f}; float timer = 0;
        vec2 warnedAt{1e9f}; int warned = 0, warnedTurn = 0;    // the turn last announced: once well ahead, once at the junction
        vec2 pointer{0.5f}; bool pointing = false; int sort = 0;
        void fresh() { warnedAt = vec2(1e9f); warned = warnedTurn = 0; } // a new way: announce its turns from the start
    } nav;
    bool wrongWay() const;
    bool navTarget(vec2& to) const;
    void setDestination(vec2 at);
    void planRoute(vec2 from, vec2 to);
    void updateNav(float dt);
    void updateMapPointer(float dt);
    void drawRoute(const std::function<vec2(vec2)>& place, vec2 c, float r, float width) const;
    int nextTurn(float& toIt, float& toEnd) const; void drawCarScreens(float night); // game_screens.cpp: what the glass on the dashboard shows
    void drawTurnPanel(float x, float y, float w) const;
    void drawLightning();
    void drawPause();
    void showToast(const std::string& s, float t = 3.f) { toast = s; toastTimer = t; }
    const char* buttonName(const char* action) const;
};

