#pragma once
#include "builder/nature.h"
#include "game/swimming.h"
// Deterministic generation of the map: a Florida-style state with a mainland city,
// a barrier-island beach strip, glades to the west and a chain of keys to the south-east.
#include "world/foliage.h"
#include "render/mesh.h"
#include <memory>
namespace builder { struct StreetIndex; }

constexpr float WORLD_HALF = 2048.f;
constexpr int HM_N = 1024;             // heightmap samples per side
constexpr float HM_STEP = 4.f;         // metres between samples
constexpr float HM_ORIGIN = -WORLD_HALF;
constexpr float WATER_LEVEL = 0.f;
constexpr float CHUNK_SIZE = 256.f;
constexpr int CHUNKS = 16;

enum class District : uint8_t { Ocean, Downtown, Midtown, Residential, Industrial, Glades, Beach, Keys, Islet, Brava, Meridian, Port, Rock };
const char* districtName(District d);

enum class RoadType : uint8_t { Street, Avenue, Highway, Dirt };

struct RoadNode { vec2 pos; float y; float size = 0; int degree = 0; bool bridge = false; bool through = false;
    enum Control : uint8_t { None, Lights, Yield, AllWay }; // who goes first (junctions.inl); Yield: the smaller road stops
    uint8_t control = None; vec2 main{1, 0}; bool ring = false; /* on a roundabout: whoever is on it goes first */ bool eased = false; /* only there to round off a crest */ bool coupled = false; /* each road stops short by a measure of its own: RoadEdge::End::back */ }; // through: a boulevard runs straight across (no square)
struct RoadEdge { int a, b; float width; RoadType type; bool bridge; bool boulevard = false; bool tunnel = false; bool rural = false; bool hung = false; uint8_t tier = 0; // 1 highway, 2 arterial, 3 collector, 4 local (road_tiers.inl)
    // each end: how far from the node the roads across begin, where to stop, whether to, and whether people cross there
    struct End { float back = 0, stop = 0; bool halt = false, crossing = false; } endA, endB;
    // for roads somebody drew (edits.h). oneWay: from a to b only; ring: part of a roundabout; run: metres from where the road began
    bool oneWay = false, drawn = false, median = false, walk = false, ring = false; uint8_t lanes = 0; const char* kind = nullptr; float run = 0; bool first = false; /* whoever is on it goes first, round its corners too: the airport's loop */ // lanes: of a one-way road; kind: of builder/coupling.h
    const End& end(int node) const { return node == a ? endA : endB; } };
struct Signal { enum Light : uint8_t { Red, Amber, Green } light = Red; bool walk = false, hurry = false; float left = 0, since = 0; }; // hurry: finish crossing, do not start // rural: no pavement beside it; hung: carried by cables, no piers

struct CollisionBox { vec3 center; vec3 half; quat rot{1, 0, 0, 0}; bool post = false; bool placed = false; bool fence = false; }; // fence: gives way to a car (FenceBay). // post: a street lamp, which has a body of its own
struct StreetLamp { vec3 pos; vec2 arm; int sign = -1; int node = -1; }; // foot of the pole; which way the lamp hangs, or the sign looks (sign: index into WorldData::signs; node: the junction whose traffic lights it carries)
vec3 lampColour(vec3 pos); // white downtown and on the bridges, amber elsewhere

enum class LandmarkType : uint8_t { Safehouse, Police, Fire, Hospital, GunShop, Clothes, CarDealer, Garage, Bar,
                                   Store, Barber, Pharmacy, Burger, Sneakers, Hats, Tattoo, Electronics, // small walk-in shops
                                   GasStation, Diner, Nightclub, Motel, Bank, Construction, Docks, Mansion, Airstrip, Payday };
inline bool isShop(LandmarkType t) { return t >= LandmarkType::Bar && t <= LandmarkType::Electronics; } // kinds there are many of
struct Landmark {
    LandmarkType type; std::string name; vec3 pos; vec3 color;
    // walk-in interior (shops, hospital, bar): a hollow ground floor with a counter
    bool enterable = false;
    vec3 counter{0};        // where the player stands to shop
    vec3 clerk{0};          // clerk behind the counter (faces +z)
    vec2 inMn{0}, inMx{0};  // interior floor rectangle
    float floorY = 0, ceilY = 0;
    // outdoor places: the lot they fill and good spots for people / props in missions (guard posts, cover)
    vec2 areaMn{0}, areaMx{0};
    std::vector<vec3> spots;
    // a gas station's shop (gas_shop.inl): places in it that matter to whoever works there, shops there or robs it
    enum ShopSpot { BackDoor, Alley, Store, StaffIn, StaffOut, OfficeOut, Office, Safe, AtSafe, CashBox, Till, Snacks, FrontIn, FrontOut, Browse1, Browse2, Browse3, Aisle, Keypad, Recorder, Case0, Case1, SHOP_SPOTS };
    std::vector<vec3> shop;
    // a payday lender (payday_shop.inl): the same for who works there and who robs it (game_payday.cpp)
    enum PaySpot { PFrontOut, PFrontIn, PWindow0, PWindow1, PTeller0, PTeller1, PGuard, PStaffDoor, PStaffOut, PStaffIn, POffice, PBay, PDrawer0, PDrawer1, PPanel, PSteel, PSteelOut, PStockIn, PSafe, PAtSafe, PLoot0, PLoot1, PKeeper, PBackDoor, PBackIn, PAlley, PGlass, PAY_SPOTS };
    std::vector<vec3> pay;
    int garage = 0; // which workshop: 0 Fresh Coat, 1 Apex (performance), 2 Afterglow (looks), 3 Low Tide (no questions): data/garages.json
};

struct ParkingSpot { vec3 pos; float yaw; District district; bool lot = false; float aisle = 0; bool import = false; /* fresh off a ship */ };

// Pedestrian walking loop around a block: a rectangle down the middle of its sidewalk band.
struct SidewalkLoop { vec2 mn, mx; float y; District district; bool sand = false; }; // sand: open ground, no kerbs and no roads to cross

// A few metres of fence, from post to post. It stands on its own, so that a car can lay it flat: World::hitFence.
struct FenceBay { enum Kind : uint8_t { Wood, Iron, Chain, Hoarding }; vec3 a{0}, b{0}; float height = 1; uint8_t kind = Chain; uint32_t from[2]{}, to[2]{}; CollisionBox box; }; // from, to: its vertices in ChunkData::fence
struct ChunkData {
    MeshBuilder terrain[2];  // LOD0 / LOD1
    MeshBuilder main;        // roads, sidewalks, buildings
    MeshBuilder farMesh;         // simplified buildings for distance
    MeshBuilder detail;      // props: benches, railings, rooftop clutter
    MeshBuilder front;       // what stands out from buildings: balconies, awnings, ledges, boards
    MeshBuilder trim;        // small things on buildings, drawn close by only: doors, letters, bars
    MeshBuilder fence[2];    // fences: what is seen from afar, and wires and bars
    std::vector<FenceBay> bays;
    std::vector<CollisionBox> boxes;
    std::vector<StreetLamp> lamps;
    std::vector<Plant> plants;
    struct Lawn { vec2 mn, mx; float y; };
    std::vector<Lawn> lawns; // grass laid on top of a block; elsewhere it grows on the terrain
};

// Something put on the map by hand (builder/layer.h): a model of world/prefabs.h, where it stands and what it is in the game.
struct Slip { vec3 at{0}; float yaw = 0; int from = 0, until = 0, every = 0; }; // where a boat can tie up, and when one calls (minutes of the day; every 0: nobody does)
struct Placed { std::string id, model; vec3 pos{0}; quat rot{1, 0, 0, 0}; vec3 scale{1}; std::string tag; std::vector<Slip> slips; };

struct WorldData {
    // Everything of the city's that stands on a lot of its own: what the bulldozer can have. fixed: the game needs it.
    struct Lot { vec3 center, half; const char* what = ""; bool fixed = false, gone = false; vec2 key{0}; }; // key: the middle of the lot as the city was laid out, whatever a road has since cut off it
    std::vector<Lot> lots;
    struct Gantry { vec3 at; vec2 dir; float half; }; std::vector<Gantry> gantries; // signs over the road: where, which way the road runs, how far to either side
    struct Street { vec2 a, b; float y, width; bool fixed; }; std::vector<Street> streets; // the city's own roads before any edit: what the bulldozer goes by
    std::vector<Placed> placed;
    std::vector<swimming::Pool> pools;
    struct Water { builder::nature::Body body; vec2 mn{0}, mx{0}; bool carve = true, over = false; float bank = 0.35f; }; std::vector<Water> waters; MeshBuilder waterMesh[4]; // drawn by hand: nature.inl
    float waterLevelAt(float x, float z, float y) const; // how high the water stands here: the sea, or a lake of its own; y: how high the one who asks is
    std::vector<float> height;       // HM_N*HM_N, final (roads flattened)
    std::vector<uint8_t> district;   // HM_N*HM_N
    std::vector<RoadNode> nodes;
    std::vector<RoadEdge> edges;
    std::vector<Landmark> landmarks;
    std::vector<ParkingSpot> parking;
    std::shared_ptr<builder::StreetIndex> streetNames; // street_names.h
    struct Bather { vec3 pos; float yaw; enum Kind : uint8_t { Lounger, Flat, Towel, Sat, Shore } kind; }; std::vector<Bather> bathers; // where people lie, sit and stand about on the beach (game_beach.cpp)
    std::vector<vec3> chargers;      // foot of each charging post for electric cars
    std::vector<MeshBuilder> signs;  // every kind of road sign on a post, looking along +x
    std::vector<SidewalkLoop> sidewalks;
    std::vector<std::vector<int>> nodeEdges; // edges touching each node (filled after generation)
    ChunkData chunks[CHUNKS][CHUNKS];
    struct Soft { vec3 at; float yaw; uint8_t kind; }; std::vector<Soft> soft; // barrels (0) and bending posts (1) where ramps part: world/gores.inl
    std::vector<uint32_t> mapImage;  // minimap RGBA, MAP_RES^2
#ifdef __ANDROID__
    static constexpr int MAP_RES = 1024;
#else
    static constexpr int MAP_RES = 2048; // 2 m to a dot
#endif
    // The road under the bay: open cut down from each mouth, then a tube along the seabed.
    struct Air { vec3 radar{0}, beacon{0}, sock{0}; vec2 mn{0}, mx{0}; struct Stand { int kind; vec3 at; float yaw; vec3 paint, trim; }; std::vector<Stand> stands; /* planes to fly */ } air; // what moves at the airfield: game_air.cpp
    struct Tunnel {
        vec2 a{0}, b{0}; float ya = 0, yb = 0, len = 0, half = 0, cut = 0; // half width inside; cut: how far in the roof starts
        // how far along p is, or -1 if it is off to the side by more than pad
        float along(vec2 p, float pad = 0.f) const {
            if (half <= 0) return -1.f;
            vec2 d = (b - a) / len, r = p - a;
            float s = glm::dot(r, d);
            return s < 0 || s > len || std::fabs(r.x * d.y - r.y * d.x) > half + pad ? -1.f : s;
        }
        bool covered(vec3 p) const { float s = along({p.x, p.z}); return s > cut && s < len - cut && p.y < 0.f; }
    } tunnel;
    vec3 spawnPos{0};
    float spawnYaw = 0;

    float heightAt(float x, float z) const;  // bilinear
    Signal signalAt(int node, vec2 dir, float t) const; // for whoever travels along dir, at t seconds
    District districtAt(float x, float z) const;
    ChunkData& chunkAt(float x, float z);
};

void buildStreetLamp(MeshBuilder& mb); // foot at the origin, hanging out toward +x
struct MapEdits;
void generateWorld(WorldData& w, uint32_t seed, const MapEdits* edits = nullptr);
