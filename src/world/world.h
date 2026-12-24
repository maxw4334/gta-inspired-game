#pragma once
#include "world/worldgen.h"
#include "render/renderer.h"
#include "game/physics.h"

// Runtime side of the world: GPU meshes per chunk, physics, and per-frame chunk submission.
class World {
public:
    bool init(Renderer& r, Physics& p, uint32_t seed);
    void destroy(Renderer& r);
    void submit(Renderer& r, dvec3 cam, const QualitySettings& q, bool tight); // tight: something solid stands within a metre of the camera
    vec3 nearestRoadPoint(vec3 p) const;
    bool paved(vec2 p) const;   // on a sealed road, its pavement, or in the built-up middle of the city
    WorldData data;

private:
    std::vector<std::vector<uint16_t>> roadCells; // edges near each 64 m square
    void buildRoadCells();
    struct ChunkGpu { GpuMesh* terrain[2]{}; GpuMesh* main = nullptr; GpuMesh* farMesh = nullptr; GpuMesh* detail = nullptr; vec2 mn{0}, mx{0}; };
    ChunkGpu gpu[CHUNKS][CHUNKS];
};
