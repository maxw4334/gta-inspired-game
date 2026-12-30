#pragma once
#include "world/worldgen.h"
#include <future>

// The city in blocks of two metres with the colours of what stands there: enough for light to bounce off (desktops only).
// Kept as a list for each chunk; the blocks round the camera are put together on another thread whenever it has moved on far enough.
class Voxels {
public:
    static constexpr float SIZE = 2.f;
    static constexpr int NX = 128, NY = 40, NZ = 128;
    ~Voxels() { if (job.valid()) job.wait(); }
    void add(int chunk, const ChunkData& c);     // before the chunk's meshes are let go; any thread, one chunk each
    void ground(const WorldData& w);             // colours of the open ground, from the terrain meshes
    // True when a new block has been made: at (camera of then in the middle), NX x NY x NZ with x fastest. Colour as in the meshes;
    // a: 0 air, 255 plain, 160 a front with windows, 96 gives light at night.
    bool follow(const WorldData& w, dvec3 cam, std::vector<uint32_t>& out, dvec3& corner);
private:
    struct Block { int16_t x, y, z; uint32_t rgba; };
    std::vector<Block> lists[CHUNKS * CHUNKS];
    std::vector<uint32_t> soil;                  // HM_N x HM_N
    std::future<std::vector<uint32_t>> job;
    glm::ivec3 at{INT_MIN}, next{0};
    std::vector<uint32_t> build(const WorldData& w, glm::ivec3 o) const;
};
