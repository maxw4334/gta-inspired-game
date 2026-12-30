#include "render/rays.h"
#ifdef __ANDROID__
void Rays::init(VkContext*) {}
void Rays::shutdown() {}
void Rays::drop() {}
void Rays::update(VkCommandBuffer, std::vector<Thing>&, uint64_t) {}
void Rays::forget(VkBuffer) {}
#else
#include <algorithm>
#include <memory>

VkDeviceAddress Rays::address(VkBuffer b) const { VkBufferDeviceAddressInfo i{VK_STRUCTURE_TYPE_BUFFER_DEVICE_ADDRESS_INFO}; i.buffer = b; return vkGetBufferDeviceAddress(ctx->device, &i); }

static constexpr VkBufferUsageFlags AS_STORE = VK_BUFFER_USAGE_ACCELERATION_STRUCTURE_STORAGE_BIT_KHR | VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT, AS_SCRATCH = VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT;

void Rays::init(VkContext* c) {
    if (!c->rayQuery) return;
    ctx = c;
    VkPhysicalDeviceAccelerationStructurePropertiesKHR ap{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_ACCELERATION_STRUCTURE_PROPERTIES_KHR}; VkPhysicalDeviceProperties2 p2{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2}; p2.pNext = &ap;
    vkGetPhysicalDeviceProperties2(ctx->gpu, &p2); scratchAlign = std::max<VkDeviceSize>(ap.minAccelerationStructureScratchOffsetAlignment, 64);
    VkAccelerationStructureGeometryKHR g{VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_GEOMETRY_KHR}; g.geometryType = VK_GEOMETRY_TYPE_INSTANCES_KHR; g.geometry.instances = {VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_GEOMETRY_INSTANCES_DATA_KHR};
    VkAccelerationStructureBuildGeometryInfoKHR b{VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_BUILD_GEOMETRY_INFO_KHR}; b.type = VK_ACCELERATION_STRUCTURE_TYPE_TOP_LEVEL_KHR; b.flags = VK_BUILD_ACCELERATION_STRUCTURE_PREFER_FAST_BUILD_BIT_KHR; b.geometryCount = 1; b.pGeometries = &g;
    VkAccelerationStructureBuildSizesInfoKHR s{VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_BUILD_SIZES_INFO_KHR}; const uint32_t most = MOST;
    vkGetAccelerationStructureBuildSizesKHR(ctx->device, VK_ACCELERATION_STRUCTURE_BUILD_TYPE_DEVICE_KHR, &b, &most, &s);
    for (int i = 0; i < FRAMES_IN_FLIGHT; i++) {
        tops[i].buf = ctx->createBuffer(s.accelerationStructureSize, AS_STORE, false);
        VkAccelerationStructureCreateInfoKHR ci{VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_CREATE_INFO_KHR}; ci.buffer = tops[i].buf.buf; ci.size = s.accelerationStructureSize; ci.type = b.type;
        vkCreateAccelerationStructureKHR(ctx->device, &ci, nullptr, &tops[i].as);
        topScratch[i] = ctx->createBuffer(s.buildScratchSize + scratchAlign, AS_SCRATCH, false);
        insts[i] = ctx->createBuffer(sizeof(VkAccelerationStructureInstanceKHR) * MOST, VK_BUFFER_USAGE_ACCELERATION_STRUCTURE_BUILD_INPUT_READ_ONLY_BIT_KHR | VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT, true);
        lists[i] = ctx->createBuffer(sizeof(Entry) * MOST, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, true);
    }
}

void Rays::retire(Tree& t) { old.push_back({t, now}); t = {}; }

void Rays::forget(VkBuffer v) {
    for (auto i = blas.lower_bound({v, 0, 0}); i != blas.end() && std::get<0>(i->first) == v;) { retire(i->second); i = blas.erase(i); }
}

void Rays::drop() {
    if (!ctx) return;
    auto gone = [&](Tree& t) { if (t.as) vkDestroyAccelerationStructureKHR(ctx->device, t.as, nullptr); ctx->destroyBuffer(t.buf); t = {}; };
    for (auto& b : blas) gone(b.second);
    for (auto& o : old) gone(o.t);
    for (auto& s : oldScratch) ctx->destroyBuffer(s.first);
    blas.clear(); old.clear(); oldScratch.clear();
}

void Rays::shutdown() {
    if (!ctx) return;
    drop();
    for (int i = 0; i < FRAMES_IN_FLIGHT; i++) { if (tops[i].as) vkDestroyAccelerationStructureKHR(ctx->device, tops[i].as, nullptr); ctx->destroyBuffer(tops[i].buf); ctx->destroyBuffer(topScratch[i]); ctx->destroyBuffer(insts[i]); ctx->destroyBuffer(lists[i]); }
    ctx = nullptr;
}

void Rays::update(VkCommandBuffer cmd, std::vector<Thing>& things, uint64_t frame) {
    if (!ctx) return;
    now = frame; const int fi = ctx->frameIndex;
    old.erase(std::remove_if(old.begin(), old.end(), [&](Old& o) { if (o.frame + FRAMES_IN_FLIGHT + 1 >= now) return false; vkDestroyAccelerationStructureKHR(ctx->device, o.t.as, nullptr); ctx->destroyBuffer(o.t.buf); return true; }), old.end());
    oldScratch.erase(std::remove_if(oldScratch.begin(), oldScratch.end(), [&](auto& s) { if (s.second + FRAMES_IN_FLIGHT + 1 >= now) return false; ctx->destroyBuffer(s.first); return true; }), oldScratch.end());
    for (auto i = blas.begin(); i != blas.end();) if (i->second.used + 900 < now) { retire(i->second); i = blas.erase(i); } else ++i;

    std::sort(things.begin(), things.end(), [](const Thing& a, const Thing& b) { return a.d < b.d; });
    if (things.size() > MOST) things.resize(MOST);
    // ---- trees for meshes seen for the first time ----
    struct Job { VkAccelerationStructureGeometryKHR g; VkAccelerationStructureBuildGeometryInfoKHR b; VkAccelerationStructureBuildRangeInfoKHR r; VkDeviceSize scratch; };
    std::vector<std::unique_ptr<Job>> jobs; uint32_t tris = 0; VkDeviceSize scratch = 0; waiting = 0;
    for (auto& t : things) {
        const GpuMesh& m = *t.mesh; const Key k{m.vbuf.buf, m.firstIndex, m.indexCount}; auto f = blas.find(k);
        if (f != blas.end()) { f->second.used = now; continue; }
        const uint32_t n = m.indexCount / 3; if (!n) continue;
        if (tris && tris + n > 300000) { waiting++; continue; } // the rest in the frames to come
        tris += n;
        auto j = std::make_unique<Job>(); *j = {};
        j->g = {VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_GEOMETRY_KHR}; j->g.geometryType = VK_GEOMETRY_TYPE_TRIANGLES_KHR; j->g.flags = VK_GEOMETRY_OPAQUE_BIT_KHR;
        auto& tr = j->g.geometry.triangles; tr = {VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_GEOMETRY_TRIANGLES_DATA_KHR};
        tr.vertexFormat = VK_FORMAT_R32G32B32_SFLOAT; tr.vertexStride = sizeof(Vertex); tr.vertexData.deviceAddress = address(m.vbuf.buf); tr.maxVertex = (uint32_t)(m.vbuf.size / sizeof(Vertex)) - 1;
        tr.indexType = VK_INDEX_TYPE_UINT32; tr.indexData.deviceAddress = address(m.ibuf.buf) + (VkDeviceSize)m.firstIndex * 4;
        j->b = {VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_BUILD_GEOMETRY_INFO_KHR}; j->b.type = VK_ACCELERATION_STRUCTURE_TYPE_BOTTOM_LEVEL_KHR; j->b.flags = VK_BUILD_ACCELERATION_STRUCTURE_PREFER_FAST_TRACE_BIT_KHR; j->b.geometryCount = 1; j->b.pGeometries = &j->g;
        j->r = {n, 0, 0, 0};
        VkAccelerationStructureBuildSizesInfoKHR s{VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_BUILD_SIZES_INFO_KHR};
        vkGetAccelerationStructureBuildSizesKHR(ctx->device, VK_ACCELERATION_STRUCTURE_BUILD_TYPE_DEVICE_KHR, &j->b, &n, &s);
        Tree t2; t2.buf = ctx->createBuffer(s.accelerationStructureSize, AS_STORE, false); if (!t2.buf.buf) break;
        VkAccelerationStructureCreateInfoKHR ci{VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_CREATE_INFO_KHR}; ci.buffer = t2.buf.buf; ci.size = s.accelerationStructureSize; ci.type = j->b.type;
        vkCreateAccelerationStructureKHR(ctx->device, &ci, nullptr, &t2.as);
        VkAccelerationStructureDeviceAddressInfoKHR ai{VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_DEVICE_ADDRESS_INFO_KHR}; ai.accelerationStructure = t2.as; t2.at = vkGetAccelerationStructureDeviceAddressKHR(ctx->device, &ai);
        t2.used = now; j->b.dstAccelerationStructure = t2.as; j->scratch = scratch; scratch += (s.buildScratchSize + scratchAlign - 1) / scratchAlign * scratchAlign;
        blas[k] = t2; jobs.push_back(std::move(j));
    }
    auto wait = [&](VkPipelineStageFlags2 to, VkAccessFlags2 access) {
        VkMemoryBarrier2 mb{VK_STRUCTURE_TYPE_MEMORY_BARRIER_2}; mb.srcStageMask = VK_PIPELINE_STAGE_2_ACCELERATION_STRUCTURE_BUILD_BIT_KHR; mb.srcAccessMask = VK_ACCESS_2_ACCELERATION_STRUCTURE_WRITE_BIT_KHR; mb.dstStageMask = to; mb.dstAccessMask = access;
        VkDependencyInfo di{VK_STRUCTURE_TYPE_DEPENDENCY_INFO}; di.memoryBarrierCount = 1; di.pMemoryBarriers = &mb; vkCmdPipelineBarrier2(cmd, &di);
    };
    if (!jobs.empty()) {
        Buffer sb = ctx->createBuffer(scratch + scratchAlign, AS_SCRATCH, false); oldScratch.push_back({sb, now});
        const VkDeviceAddress from = (address(sb.buf) + scratchAlign - 1) / scratchAlign * scratchAlign;
        std::vector<VkAccelerationStructureBuildGeometryInfoKHR> b; std::vector<const VkAccelerationStructureBuildRangeInfoKHR*> r;
        for (auto& j : jobs) { j->b.scratchData.deviceAddress = from + j->scratch; b.push_back(j->b); r.push_back(&j->r); }
        vkCmdBuildAccelerationStructuresKHR(cmd, (uint32_t)b.size(), b.data(), r.data());
        wait(VK_PIPELINE_STAGE_2_ACCELERATION_STRUCTURE_BUILD_BIT_KHR, VK_ACCESS_2_ACCELERATION_STRUCTURE_READ_BIT_KHR);
    }
    // ---- and the one over everything, new every frame ----
    auto* in = (VkAccelerationStructureInstanceKHR*)insts[fi].mapped; auto* le = (Entry*)lists[fi].mapped; uint32_t n = 0;
    for (auto& t : things) {
        const GpuMesh& m = *t.mesh; auto f = blas.find({m.vbuf.buf, m.firstIndex, m.indexCount}); if (f == blas.end()) continue;
        VkAccelerationStructureInstanceKHR x{}; memcpy(x.transform.matrix, &t.inst.row0, 48);
        x.instanceCustomIndex = n; x.mask = 0xff; x.flags = VK_GEOMETRY_INSTANCE_TRIANGLE_FACING_CULL_DISABLE_BIT_KHR; x.accelerationStructureReference = f->second.at; in[n] = x;
        const VkDeviceAddress v = address(m.vbuf.buf), i = address(m.ibuf.buf) + (VkDeviceSize)m.firstIndex * 4;
        le[n] = {{(uint32_t)v, (uint32_t)(v >> 32)}, {(uint32_t)i, (uint32_t)(i >> 32)}, t.inst.color, t.inst.params}; n++;
    }
    count = n;
    vmaFlushAllocation(ctx->allocator, insts[fi].alloc, 0, VK_WHOLE_SIZE); vmaFlushAllocation(ctx->allocator, lists[fi].alloc, 0, VK_WHOLE_SIZE);
    VkAccelerationStructureGeometryKHR g{VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_GEOMETRY_KHR}; g.geometryType = VK_GEOMETRY_TYPE_INSTANCES_KHR;
    g.geometry.instances = {VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_GEOMETRY_INSTANCES_DATA_KHR}; g.geometry.instances.data.deviceAddress = address(insts[fi].buf);
    VkAccelerationStructureBuildGeometryInfoKHR b{VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_BUILD_GEOMETRY_INFO_KHR}; b.type = VK_ACCELERATION_STRUCTURE_TYPE_TOP_LEVEL_KHR; b.flags = VK_BUILD_ACCELERATION_STRUCTURE_PREFER_FAST_BUILD_BIT_KHR;
    b.geometryCount = 1; b.pGeometries = &g; b.dstAccelerationStructure = tops[fi].as; b.scratchData.deviceAddress = (address(topScratch[fi].buf) + scratchAlign - 1) / scratchAlign * scratchAlign;
    VkAccelerationStructureBuildRangeInfoKHR r{n, 0, 0, 0}; const VkAccelerationStructureBuildRangeInfoKHR* pr = &r;
    vkCmdBuildAccelerationStructuresKHR(cmd, 1, &b, &pr);
    wait(VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, VK_ACCESS_2_ACCELERATION_STRUCTURE_READ_BIT_KHR);
}
#endif
