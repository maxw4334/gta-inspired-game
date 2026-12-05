#pragma once
#include "world/worldgen.h"
#include "render/renderer.h"
#include "game/physics.h"

// Runtime side of the world: GPU meshes per chunk, physics, and per-frame chunk submission.
class World {
public:
    bool init(Renderer& r, Physics& p, uint32_t seed);
    void destroy(Renderer& r);
    void submit(Renderer& r, dvec3 cam, const QualitySettings& q);
    vec3 nearestRoadPoint(vec3 p) const;
    WorldData data;

private:
    struct ChunkGpu { GpuMesh* terrain[2]{}; GpuMesh* main = nullptr; GpuMesh* farMesh = nullptr; GpuMesh* detail = nullptr; vec2 mn{0}, mx{0}; };
    ChunkGpu gpu[CHUNKS][CHUNKS];
};
