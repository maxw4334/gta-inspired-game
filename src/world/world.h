#pragma once
#include "world/worldgen.h"
#include "render/renderer.h"
#include "world/voxels.h"
#include "game/physics.h"
#include "world/edits.h"
#include <climits>
#include <memory>
#include <map>

// Runtime side of the world: GPU meshes per chunk, physics, and per-frame chunk submission.
class World {
public:
    bool init(Renderer& r, Physics& p, uint32_t seed);
    void destroy(Renderer& r);
    void submit(Renderer& r, dvec3 cam, const QualitySettings& q, bool tight, float alpha = 1.f); // tight: something solid stands within a metre of the camera
    vec3 nearestRoadPoint(vec3 p) const;
    bool paved(vec2 p) const;   // on a sealed road, its pavement, or in the built-up middle of the city
    WorldData data;
    // What was put on the map by hand (builder/layer.h). It stands on its own: moved, added or taken away while the game runs.
    void setPlaced(Renderer& r, Physics& p, const std::vector<Placed>& all);
    void movePlaced(size_t i, const Placed& to) { if (i < data.placed.size()) data.placed[i] = to; } // only the picture, while it is being dragged
    GpuMesh* shapeOf(Renderer& r, const std::string& model); // for the one still in the hand
    // The whole city again after an edit: made on any thread, put in place on the main one.
    struct ChunkSum { uint64_t mesh[9]{}, boxes = 0; };
    struct Next { std::unique_ptr<WorldData> data; std::vector<uint32_t> night; std::vector<ChunkSum> sums; };
    static std::unique_ptr<Next> build(uint32_t seed, const MapEdits& edits);
    void replace(Renderer& r, Physics& p, Next& n);
    float minute = 720;            // of the day, for the boats that call at the restaurants
    void drawPlaced(); void sail(Physics& p, float dt); // the ships, once a physics step
    bool editable = false; // keeps what setPlaced() needs to begin again (the World Builder)
    // Street lamps stand on their own so that a car can knock them down. They are back up once the player has gone far away.
    static constexpr float LAMP_H = 7.5f, SIGN_H = 2.8f; // road signs give way in the same manner
    struct Lamp { vec3 pos; vec2 arm; JPH::BodyID body; int fallen = -1; int sign = -1; int node = -1; bool gone = false; /* in the way of something placed by hand */ bool thin() const { return sign >= 0 && node < 0; } float height() const { return thin() ? SIGN_H : LAMP_H; } };
    struct FallenLamp { int lamp; JPH::BodyID body; vec3 prevP, p; quat prevQ, q; };
    float clock = 0;             // seconds, for the traffic lights
    std::vector<uint32_t> nightBase; // lamplight on the ground without what was placed by hand
    std::vector<Lamp> lamps;
    std::vector<FallenLamp> fallen;
    float poleAcross(vec3 from, vec3 to, float room) const; // how far along (0..1) the first street lamp, signal or sign stands in the way, with so much room round it; 2: none
    bool gantryNear(vec3 p, vec3 way, float behind, float ahead) const; // a sign over the road he is on, no further off than this
    int lampHit(vec3 at, quat rot, vec3 half, vec3 step) const; // a standing lamp that a box moving by step would run into, or -1
    void nightLamps(vec3 focus, std::vector<Lighting::Lamp>& out) const; // the street lamps round here
    void knockLamp(Physics& p, int i, vec3 vel);
    void updateLamps(Physics& p, vec3 player);   // once per physics step

    // Fences give way a bay at a time: struck, one lies down flat where it stood, on the far side. Up again once he has gone far away.
    struct FencePos { int chunk = -1, bay = -1; explicit operator bool() const { return chunk >= 0; } };
    FencePos fenceHit(vec3 at, quat rot, vec3 half, vec3 step) const; // a standing bay that a box moving by step would run into
    const FenceBay& fenceAt(FencePos f) const { return fences[f.chunk].bays[f.bay]; }
    void layFence(Renderer& r, Physics& p, FencePos f, vec3 vel, vec3 where);
    void updateFences(Renderer& r, Physics& p, vec3 player, float dt); // once a frame
private:
    struct Fences { MeshBuilder geo[2]; std::vector<FenceBay> bays; std::vector<uint8_t> down; size_t own = 0, verts[2]{}, idx[2]{}; GpuMesh* mesh[2]{}; JPH::BodyID body; }; std::vector<Fences> fences; // by chunk; own...: how much of it the city brought along
    struct FlatBay { FencePos at; GpuMesh* mesh[2]{}; vec3 foot{0}, axis{1, 0, 0}; float age = 0, to = 1.5f; }; std::vector<FlatBay> flat;
    std::vector<std::vector<uint32_t>> fenceCells; static constexpr float FENCE_CELL = 16.f; static constexpr int FENCE_N = (int)(CHUNKS * CHUNK_SIZE / FENCE_CELL);
    void takeFences(ChunkData& c, int chunk); void raiseFences(Renderer& r, Physics& p, int chunk); void fenceBody(Physics& p, int chunk); void hideFlat(Renderer& r, int chunk); void mapFences(); void dropFlat(Renderer& r, size_t i);
    static void weigh(const WorldData& d, std::vector<ChunkSum>& out); std::vector<ChunkSum> sums; JPH::BodyID ground;
    struct Shape { GpuMesh *whole = nullptr, *plain = nullptr; float radius = 1; }; std::map<std::string, Shape> shapes; // of the placed things, by model
    struct Vessel { size_t placed; int which; JPH::BodyID body; int slip = -1; }; std::vector<Vessel> vessels; std::vector<JPH::BodyID> placedBodies; struct Solid { JPH::BodyID body; size_t parts = 0; }; std::vector<Solid> solid; // of each chunk
    struct Before { std::vector<CollisionBox> boxes; std::vector<Plant> plants; }; std::vector<Before> before; std::vector<ParkingSpot> parkingBefore; // as generated
    std::vector<std::vector<int>> lampCells; // by chunk
    Voxels voxels;                           // for bounced light on desktops
    GpuMesh* lampMesh = nullptr;
    std::vector<GpuMesh*> signMesh; GpuMesh* waterMesh[4]{}; void raiseWaters(Renderer& r) { for (int k = 0; k < 4; k++) { r.destroyMesh(waterMesh[k]); waterMesh[k] = data.waterMesh[k].empty() ? nullptr : r.createMesh(data.waterMesh[k]); data.waterMesh[k] = {}; } }
    JPH::BodyID standPost(Physics& p, const Lamp& l) const;
    GpuMesh* plantMesh[(int)PlantKind::COUNT][PLANT_SHAPES][PLANT_LODS]{};
    GpuMesh* grassMesh[GRASS_SHAPES]{};
    struct GrassCell { int x = INT_MIN, z = 0; float y = 0; vec3 n{0, 1, 0}; float tall = 1; bool on = false; }; // remembered round the camera
    std::vector<GrassCell> grassCells;
    void growGrass(GrassCell& c) const;
    static constexpr float COVER_CELL = 2.f;
    std::vector<uint8_t> cover;                    // per 2 m square: 0 bare ground, 1 grass laid on a block or a dirt road, 2 something hard
    void mapCover();
    void submitGrass(Renderer& r, dvec3 cam, float radius);
    std::vector<std::vector<uint16_t>> roadCells; // edges near each 64 m square
    void buildRoadCells();
    struct ChunkGpu { GpuMesh* terrain[2]{}; GpuMesh* main = nullptr; GpuMesh* farMesh = nullptr; GpuMesh* detail = nullptr; GpuMesh* front = nullptr; GpuMesh* trim = nullptr; vec2 mn{0}, mx{0}; };
    ChunkGpu gpu[CHUNKS][CHUNKS];
};
