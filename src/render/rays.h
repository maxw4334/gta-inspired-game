#pragma once
#include "render/renderer.h"
#include <map>
#include <tuple>

// Ray tracing in hardware (VK_KHR_ray_query; desktops whose graphics card has it). Holds one tree of triangles for every mesh that rays
// can meet, made when it first comes near and kept until it has long been out of reach, and one small tree over all of them per frame.
class Rays {
public:
    void init(VkContext* c);
    void shutdown();
    void drop();                                         // rays turned off, and the graphics card idle: gives the memory back
    bool ready() const { return ctx != nullptr; }
    struct Thing { const GpuMesh* mesh; InstanceData inst; float d; };
    // Before the world is drawn. Makes a few of the trees still missing, nearest first, then the one over all of them.
    void update(VkCommandBuffer cmd, std::vector<Thing>& things, uint64_t frame);
    void forget(VkBuffer vertices);                      // about to be freed
    VkAccelerationStructureKHR top(int frame) const { return tops[frame].as; }
    VkBuffer list(int frame) const { return lists[frame].buf; }
    size_t count = 0, waiting = 0;
    size_t trees() const { return blas.size(); }
    size_t bytes() const { size_t b = 0; for (auto& t : blas) b += t.second.buf.size; return b; }
private:
    struct Tree { VkAccelerationStructureKHR as = VK_NULL_HANDLE; Buffer buf; VkDeviceAddress at = 0; uint64_t used = 0; };
    struct Entry { uint32_t verts[2], idx[2]; vec4 color, params; }; // what a shader needs to know about something it met (shaders/rich_rays.glsl)
    using Key = std::tuple<VkBuffer, uint32_t, uint32_t>;
    static constexpr uint32_t MOST = 2048;
    VkContext* ctx = nullptr;
    std::map<Key, Tree> blas;
    Tree tops[FRAMES_IN_FLIGHT]; Buffer lists[FRAMES_IN_FLIGHT], insts[FRAMES_IN_FLIGHT], topScratch[FRAMES_IN_FLIGHT];
    struct Old { Tree t; uint64_t frame; }; std::vector<Old> old; std::vector<std::pair<Buffer, uint64_t>> oldScratch;
    uint64_t now = 0; VkDeviceSize scratchAlign = 256;
    VkDeviceAddress address(VkBuffer b) const;
    void retire(Tree& t);
};
