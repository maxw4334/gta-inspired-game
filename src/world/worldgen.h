#pragma once
// Deterministic generation of the map: a Florida-style state with a mainland city,
// a barrier-island beach strip, glades to the west and a chain of keys to the south-east.
#include "render/mesh.h"

constexpr float WORLD_HALF = 2048.f;
constexpr int HM_N = 1024;             // heightmap samples per side
constexpr float HM_STEP = 4.f;         // metres between samples
constexpr float HM_ORIGIN = -WORLD_HALF;
constexpr float WATER_LEVEL = 0.f;
constexpr float CHUNK_SIZE = 256.f;
constexpr int CHUNKS = 16;

enum class District : uint8_t { Ocean, Downtown, Midtown, Residential, Industrial, Glades, Beach, Keys, Islet };
const char* districtName(District d);

enum class RoadType : uint8_t { Street, Avenue, Highway, Dirt };

struct RoadNode { vec2 pos; float y; float size = 0; int degree = 0; bool bridge = false; bool through = false; }; // through: a boulevard runs straight across (no square)
struct RoadEdge { int a, b; float width; RoadType type; bool bridge; bool boulevard = false; };

struct CollisionBox { vec3 center; vec3 half; quat rot{1, 0, 0, 0}; };

enum class LandmarkType : uint8_t { Safehouse, Police, Fire, Hospital, GunShop, Clothes, CarDealer, Garage, Bar,
                                   GasStation, Diner, Nightclub, Motel, Bank, Construction, Docks, Mansion, Airstrip };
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
};

struct ParkingSpot { vec3 pos; float yaw; District district; };

// Pedestrian walking loop around a block: a rectangle down the middle of its sidewalk band.
struct SidewalkLoop { vec2 mn, mx; float y; District district; };

struct ChunkData {
    MeshBuilder terrain[2];  // LOD0 / LOD1
    MeshBuilder main;        // roads, sidewalks, buildings
    MeshBuilder farMesh;         // simplified buildings for distance
    MeshBuilder detail;      // props: palms, lamps, rooftop clutter
    std::vector<CollisionBox> boxes;
};

struct WorldData {
    std::vector<float> height;       // HM_N*HM_N, final (roads flattened)
    std::vector<uint8_t> district;   // HM_N*HM_N
    std::vector<RoadNode> nodes;
    std::vector<RoadEdge> edges;
    std::vector<Landmark> landmarks;
    std::vector<ParkingSpot> parking;
    std::vector<SidewalkLoop> sidewalks;
    std::vector<std::vector<int>> nodeEdges; // edges touching each node (filled after generation)
    ChunkData chunks[CHUNKS][CHUNKS];
    std::vector<uint32_t> mapImage;  // minimap RGBA, MAP_RES^2
    static constexpr int MAP_RES = 1024;
    vec3 spawnPos{0};
    float spawnYaw = 0;

    float heightAt(float x, float z) const;  // bilinear
    District districtAt(float x, float z) const;
    ChunkData& chunkAt(float x, float z);
};

void generateWorld(WorldData& w, uint32_t seed);
