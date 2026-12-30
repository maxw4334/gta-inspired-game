// Desktops: what lies behind temporal anti-aliasing, reflections of the picture itself and bounced light. Where everything was a frame
// ago, the images those passes share, and a helper to run them. Phones keep the plain path: wantRich() says no there.
#include "render/globals.h"
#include "render/rays.h"
#include <unordered_map>
#ifndef __ANDROID__
#include "render/pipe.inl"
#include "shaders/rich_taa.frag.h"
#include "shaders/rich_ssr.frag.h"
#include "shaders/rich_settle.frag.h"
#include "shaders/rich_mirror.frag.h"
#include "shaders/rich_view.frag.h"
#include "shaders/rich_probes.frag.h"
#include "shaders/rich_light.frag.h"
#include "shaders/rich_lightsettle.frag.h"
#include "shaders/rich_bounce.frag.h"
#include "shaders/rt_rich_ssr.frag.h"
extern VkPipelineCache pipeCache;
#endif

#ifdef __ANDROID__
bool Renderer::wantRich(const QualitySettings&) const { return false; }
void Renderer::richInit() {}
void Renderer::richShutdown() {}
void Renderer::richDescriptors() {}
void Renderer::matchMovers(dvec3) {}
void Renderer::matchSkins(SkinInstance*, dvec3) {}
void Renderer::keepForNext(const CameraView&, const mat4&, float) {}
void Renderer::richPipelines(VkShaderModule) {}
void Renderer::richTargets(uint32_t, uint32_t) {}
void Renderer::richDestroyTargets() {}
void Renderer::richDestroyPipelines() {}
void Renderer::richReflect(VkCommandBuffer, VkExtent2D, float) {}
void Renderer::setVoxels(std::vector<uint32_t>&&, uint32_t, uint32_t, uint32_t, float, dvec3) {}
void Renderer::richUpdateLight(VkCommandBuffer, dvec3, GlobalsUBO&) {}
void Renderer::richProbes(VkCommandBuffer) {}
void Renderer::richTrace(VkCommandBuffer, GlobalsUBO&, dvec3) {}
void Renderer::richPass(VkCommandBuffer, std::initializer_list<Image*>, uint32_t, uint32_t, VkPipeline, const void*, uint32_t, bool) {}
#else

constexpr uint32_t RICH_IMAGES = 28; // 28 and 29, where there are rays: src/render/rays.cpp
constexpr int PROBES_X = 32, PROBES_Y = 8, PROBES_Z = 32; constexpr double PROBE_GAP = 6, PROBE_UP = 5; // shaders/rich_probes.glsl

bool Renderer::wantRich(const QualitySettings& q) const { return ctx->canWriteSurface && q.msaa <= 1 && (q.taa || q.ssr > 0 || q.gi > 0 || q.rtReflections || q.rtShadows); }

void Renderer::richInit() {
    VkDevice d = ctx->device;
    VkSamplerCreateInfo si{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
    si.magFilter = si.minFilter = VK_FILTER_NEAREST;
    si.addressModeU = si.addressModeV = si.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    vkCreateSampler(d, &si, nullptr, &pointClamp);
    if (ctx->rayQuery && ctx->canWriteSurface) { rays = new Rays; rays->init(ctx); }
    VkDescriptorSetLayoutBinding b[RICH_IMAGES + 2]{};
    for (uint32_t i = 0; i < RICH_IMAGES; i++) b[i] = {i, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr};
    VkDescriptorSetLayoutCreateInfo li{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
    b[28] = {28, VK_DESCRIPTOR_TYPE_ACCELERATION_STRUCTURE_KHR, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr}; b[29] = {29, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr};
    li.bindingCount = RICH_IMAGES + (rays ? 2 : 0); li.pBindings = b;
    vkCreateDescriptorSetLayout(d, &li, nullptr, &richSetLayout);
    VkDescriptorPoolSize ps[3] = {{VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, RICH_IMAGES * FRAMES_IN_FLIGHT}, {VK_DESCRIPTOR_TYPE_ACCELERATION_STRUCTURE_KHR, FRAMES_IN_FLIGHT}, {VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, FRAMES_IN_FLIGHT}};
    VkDescriptorPoolCreateInfo pi{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
    pi.maxSets = FRAMES_IN_FLIGHT; pi.poolSizeCount = rays ? 3 : 1; pi.pPoolSizes = ps;
    vkCreateDescriptorPool(d, &pi, nullptr, &richPool);
    VkDescriptorSetLayout l[FRAMES_IN_FLIGHT]; for (auto& x : l) x = richSetLayout;
    VkDescriptorSetAllocateInfo ai{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
    ai.descriptorPool = richPool; ai.descriptorSetCount = FRAMES_IN_FLIGHT; ai.pSetLayouts = l;
    vkAllocateDescriptorSets(d, &ai, richSets);
    if (rays) for (int i = 0; i < FRAMES_IN_FLIGHT; i++) {
        const VkAccelerationStructureKHR top = rays->top(i); const VkDescriptorBufferInfo bi{rays->list(i), 0, VK_WHOLE_SIZE};
        VkWriteDescriptorSetAccelerationStructureKHR as{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET_ACCELERATION_STRUCTURE_KHR}; as.accelerationStructureCount = 1; as.pAccelerationStructures = &top;
        VkWriteDescriptorSet w[2]{}; for (auto& x : w) { x.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET; x.dstSet = richSets[i]; x.descriptorCount = 1; }
        w[0].pNext = &as; w[0].dstBinding = 28; w[0].descriptorType = VK_DESCRIPTOR_TYPE_ACCELERATION_STRUCTURE_KHR; w[1].dstBinding = 29; w[1].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER; w[1].pBufferInfo = &bi;
        vkUpdateDescriptorSets(d, 2, w, 0, nullptr);
    }
}

void Renderer::richShutdown() {
    VkDevice d = ctx->device;
    if (rays) { rays->shutdown(); delete rays; rays = nullptr; }
    for (auto& b : wasBuf) ctx->destroyBuffer(b);
    for (auto& b : voxelStaging) ctx->destroyBuffer(b);
    ctx->destroyImage(voxelTex);
    if (richPool) vkDestroyDescriptorPool(d, richPool, nullptr);
    if (richSetLayout) vkDestroyDescriptorSetLayout(d, richSetLayout, nullptr);
    if (pointClamp) vkDestroySampler(d, pointClamp, nullptr);
    richPool = VK_NULL_HANDLE; richSetLayout = VK_NULL_HANDLE; pointClamp = VK_NULL_HANDLE;
}

void Renderer::richPipelines(VkShaderModule vs) {
    VkDevice d = ctx->device;
    VkDescriptorSetLayout two[2] = {setLayout, richSetLayout};
    VkPushConstantRange pr{VK_SHADER_STAGE_FRAGMENT_BIT | VK_SHADER_STAGE_VERTEX_BIT, 0, 80};
    VkPipelineLayoutCreateInfo li{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
    li.setLayoutCount = 2; li.pSetLayouts = two; li.pushConstantRangeCount = 1; li.pPushConstantRanges = &pr;
    vkCreatePipelineLayout(d, &li, nullptr, &richLayout);
    auto make = [&](const uint32_t* code, size_t bytes, VkFormat to, bool adds = false, int outputs = 1) {
        PipeDesc p; p.vs = vs; p.fs = ctx->createShader(code, bytes); p.layout = richLayout; p.color = to; p.adds = adds; p.also.assign(outputs - 1, to);
        VkPipeline out = buildPipeline(d, p, pipeCache); vkDestroyShaderModule(d, p.fs, nullptr); return out;
    };
#define PASS(name, ...) make(spv_##name, sizeof(spv_##name), __VA_ARGS__)
    const VkFormat f16 = VK_FORMAT_R16G16B16A16_SFLOAT;
    if (quality.taa) taaPipe = PASS(rich_taa_frag, f16);
    if (richMirror) { ssrPipe = tracing && quality.rtReflections ? PASS(rich_ssr_frag_rt, f16) : PASS(rich_ssr_frag, f16); settlePipe = PASS(rich_settle_frag, f16); mirrorPipe = PASS(rich_mirror_frag, ctx->hdrFormat, true); }
    if (richLight) { probePipe = PASS(rich_probes_frag, f16, false, 6); lightPipe = PASS(rich_light_frag, f16); lightSettlePipe = PASS(rich_lightsettle_frag, f16); bouncePipe = PASS(rich_bounce_frag, ctx->hdrFormat, true); }
    if (getenv("BK_VIEW")) viewPipe = PASS(rich_view_frag, ctx->hdrFormat);
}

void Renderer::richDestroyPipelines() {
    for (auto* p : {&taaPipe, &ssrPipe, &settlePipe, &mirrorPipe, &viewPipe, &probePipe, &lightPipe, &lightSettlePipe, &bouncePipe}) if (*p) { vkDestroyPipeline(ctx->device, *p, nullptr); *p = VK_NULL_HANDLE; }
    if (richLayout) { vkDestroyPipelineLayout(ctx->device, richLayout, nullptr); richLayout = VK_NULL_HANDLE; }
}

void Renderer::richTargets(uint32_t w, uint32_t h) {
    const VkImageUsageFlags both = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT; const VkFormat f16 = VK_FORMAT_R16G16B16A16_SFLOAT;
    tracedPer = quality.ssr >= 2 && (uint64_t)w * h <= 2600000 ? 1 : 2; // above 1440p every other pixel is as fine as every one is at 1080p, for a quarter of the work
    if (richMirror) {
        const uint32_t tw = (w + tracedPer - 1) / tracedPer, th = (h + tracedPer - 1) / tracedPer;
        traced = ctx->createImage(tw, th, f16, both, VK_IMAGE_ASPECT_COLOR_BIT);
        for (auto& i : settled) i = ctx->createImage(tw, th, f16, both, VK_IMAGE_ASPECT_COLOR_BIT);
    }
    if (richLight) {
        base = ctx->createImage(w, h, VK_FORMAT_R8G8B8A8_UNORM, both, VK_IMAGE_ASPECT_COLOR_BIT);
        lightPer = quality.gi >= 2 || (uint64_t)w * h <= 4000000 ? 2 : 3; // on Low at 4K every third pixel each way: 720p of light, under half the work
        const uint32_t lw = (w + lightPer - 1) / lightPer, lh = (h + lightPer - 1) / lightPer;
        lightRaw = ctx->createImage(lw, lh, f16, both, VK_IMAGE_ASPECT_COLOR_BIT);
        for (auto& i : light) i = ctx->createImage(lw, lh, f16, both, VK_IMAGE_ASPECT_COLOR_BIT);
        for (auto& set : probes) for (auto& i : set) i = ctx->createImage(PROBES_X * PROBES_Y, PROBES_Z, f16, both, VK_IMAGE_ASPECT_COLOR_BIT);
    }
    ctx->immediateSubmit([&](VkCommandBuffer cb) {
        for (auto& set : probes) for (auto& i : set) if (i.img)
            VkContext::imageBarrier(cb, i.img, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_PIPELINE_STAGE_2_NONE, 0, VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, VK_ACCESS_2_SHADER_READ_BIT);
        for (auto* set : {history, settled, light}) for (int k = 0; k < FRAMES_IN_FLIGHT; k++) if (set[k].img)
            VkContext::imageBarrier(cb, set[k].img, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_PIPELINE_STAGE_2_NONE, 0, VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, VK_ACCESS_2_SHADER_READ_BIT);
    });
    historyValid = settledValid = probesValid = false;
}

void Renderer::richDestroyTargets() {
    ctx->destroyImage(base); ctx->destroyImage(lightRaw); for (auto& i : light) ctx->destroyImage(i); for (auto& set : probes) for (auto& i : set) ctx->destroyImage(i);
    ctx->destroyImage(traced); for (auto& i : settled) ctx->destroyImage(i); }

// The solid world is drawn: reflections are looked for in it and added before glass, smoke and rain go over the top.
void Renderer::richReflect(VkCommandBuffer cmd, VkExtent2D ext, float nearZ) {
    static const int view = getenv("BK_VIEW") ? atoi(getenv("BK_VIEW")) : 0;
    if (!richMirror && !richLight && !view) return;
    const int fi = ctx->frameIndex; const float per = (float)tracedPer;
    auto scene = [&](bool read) {
        const VkImageLayout a = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, b = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        const VkPipelineStageFlags2 sa = VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT, sb = VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT;
        const VkAccessFlags2 aa = VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT | VK_ACCESS_2_COLOR_ATTACHMENT_READ_BIT, ab = VK_ACCESS_2_SHADER_READ_BIT;
        if (read) VkContext::imageBarrier(cmd, hdr.img, a, b, sa, aa, sb, ab); else VkContext::imageBarrier(cmd, hdr.img, b, a, sb, ab, sa, aa);
    };
    scene(true);
    struct { vec4 size, how, more; } pc{vec4(0, 0, per, nearZ), vec4((float)(frameNo % 1024), quality.ssr >= 2 ? 56.f : quality.ssr ? 32.f : 0.f, settledArea), vec4(0)};
    const float still = settledValid && haveBefore ? 1.f : 0.f; const bool mirrors = quality.ssr > 0 || (tracing && quality.rtReflections);
    if (richLight && voxelReady) { // first, so that mirrors show it too
        const uint32_t w = std::min((ext.width + lightPer - 1) / lightPer, lightRaw.w), h = std::min((ext.height + lightPer - 1) / lightPer, lightRaw.h); auto lp = pc;
        lp.size = vec4(w, h, lightPer, nearZ); lp.how.y = quality.gi >= 2 ? 3.f : 1.f; lp.more.x = still;
        richPass(cmd, {&lightRaw}, w, h, lightPipe, &lp, sizeof lp);
        richPass(cmd, {&light[fi]}, w, h, lightSettlePipe, &lp, sizeof lp);
        richPass(cmd, {&hdr}, ext.width, ext.height, bouncePipe, &lp, sizeof lp, true);
    }
    settledValid = true; settledArea = vec2((float)((ext.width + 1) / 2) / ((hdr.w + 1) / 2), (float)((ext.height + 1) / 2) / ((hdr.h + 1) / 2));
    if (mirrors) {
        const uint32_t w = std::min((ext.width + tracedPer - 1) / tracedPer, traced.w), h = std::min((ext.height + tracedPer - 1) / tracedPer, traced.h);
        pc.size.x = (float)w; pc.size.y = (float)h; pc.more.x = still; pc.more.y = rayShare;
        richPass(cmd, {&traced}, w, h, ssrPipe, &pc, sizeof pc);
        richPass(cmd, {&settled[fi]}, w, h, settlePipe, &pc, sizeof pc);
        richPass(cmd, {&hdr}, ext.width, ext.height, mirrorPipe, &pc, sizeof pc, true);
    }
    if (view && viewPipe) { pc.more = vec4((float)view, 1, 0, 0); richPass(cmd, {&hdr}, ext.width, ext.height, viewPipe, &pc, sizeof pc, true); }
    scene(false);
}

void Renderer::setVoxels(std::vector<uint32_t>&& rgba, uint32_t nx, uint32_t ny, uint32_t nz, float size, dvec3 corner) {
    voxelPixels = std::move(rgba); voxelDim = {nx, ny, nz}; voxelSize = size; voxelCorner = corner; voxelDirty = true;
}

// Brings new blocks in and works out where the probes stand. Whole steps, so that a probe stays where it is while the camera moves.
void Renderer::richUpdateLight(VkCommandBuffer cmd, dvec3 cam, GlobalsUBO& u) {
    if (!richLight) return;
    const int fi = ctx->frameIndex;
    if (voxelDirty) {
        const VkDeviceSize bytes = voxelPixels.size() * 4; const bool fresh_ = !voxelTex.img;
        if (fresh_) { voxelTex = ctx->createVolume(voxelDim.x, voxelDim.y, voxelDim.z, VK_FORMAT_R8G8B8A8_UNORM); for (auto& b : voxelStaging) b = ctx->createBuffer(bytes, VK_BUFFER_USAGE_TRANSFER_SRC_BIT, true); vkDeviceWaitIdle(ctx->device); richDescriptors(); }
        memcpy(voxelStaging[fi].mapped, voxelPixels.data(), bytes); vmaFlushAllocation(ctx->allocator, voxelStaging[fi].alloc, 0, VK_WHOLE_SIZE);
        VkContext::imageBarrier(cmd, voxelTex.img, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, VK_ACCESS_2_SHADER_READ_BIT, VK_PIPELINE_STAGE_2_TRANSFER_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT);
        VkBufferImageCopy c{}; c.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1}; c.imageExtent = {voxelDim.x, voxelDim.y, voxelDim.z};
        vkCmdCopyBufferToImage(cmd, voxelStaging[fi].buf, voxelTex.img, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &c);
        VkContext::imageBarrier(cmd, voxelTex.img, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_PIPELINE_STAGE_2_TRANSFER_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT, VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, VK_ACCESS_2_SHADER_READ_BIT);
        voxelDirty = false; voxelReady = true; voxelPixels = {};
    }
    if (!voxelReady) return;
    const dvec3 first((std::floor(cam.x / PROBE_GAP) - PROBES_X / 2) * PROBE_GAP + 3, std::floor(cam.y / PROBE_UP) * PROBE_UP - 7.5, (std::floor(cam.z / PROBE_GAP) - PROBES_Z / 2) * PROBE_GAP + 3);
    const dvec3 moved_ = (first - probeCorner) / dvec3(PROBE_GAP, PROBE_UP, PROBE_GAP); probeCorner = first;
    u.voxelAt = vec4(vec3(voxelCorner - cam), voxelSize); u.probeAt = vec4(vec3(first - cam), 0);
    u.probeShift = vec4(glm::clamp(glm::round(vec3(moved_)), vec3(-100), vec3(100)), 0);
}

// What rays can meet: everything here that throws a shadow, the big pieces of the city further off, and cars as they are seen. Leaves are
// left out, and so are people, whose triangles are nowhere to be had.
void Renderer::richTrace(VkCommandBuffer cmd, GlobalsUBO& u, dvec3) {
    if (!tracing) return;
    rayShare = rayBudget.update(g_prof.gpu, g_prof.frame * 0.001f, quality.budgetFps);
    u.probeAt.w = rayShare; u.probeShift.w = (float)(frameNo % 4096);
    std::vector<Rays::Thing> things;
    const float far_ = quality.rtReflections ? 450.f : 90.f;
    for (auto& it : items) {
        if (!it.seen || it.mesh->leafy || !(it.shadow || it.moved >= 0 || it.mesh->radius > 40.f)) continue;
        const vec3& c = it.mesh->center; const vec4 &a = it.inst.row0, &b = it.inst.row1, &e = it.inst.row2;
        const vec3 p(a.w + glm::dot(vec3(a), c), b.w + glm::dot(vec3(b), c), e.w + glm::dot(vec3(e), c)); const float r = it.mesh->radius * std::max(glm::length(vec3(a)), std::max(glm::length(vec3(b)), glm::length(vec3(e)))), d = std::max(glm::length(p) - r, 0.f);
        if (d > far_ || d > 60.f + r * 90.f) continue;
        things.push_back({it.mesh, it.inst, d});
    }
    rays->update(cmd, things, frameNo);
    if (static const bool say = getenv("BK_RAYS"); say && frameNo % 10 == 5) LOGI("rays: %zu things, %zu trees (%.0f MB), %zu to come, share %.2f", rays->count, rays->trees(), rays->bytes() / 1048576.0, rays->waiting, rayShare);
}

void Renderer::richProbes(VkCommandBuffer cmd) {
    if (!voxelReady) return;
    auto& p = probes[ctx->frameIndex];
    const vec4 pc[3] = {vec4(PROBES_X * PROBES_Y, PROBES_Z, 1, 0), vec4((float)(frameNo % 4096), quality.gi >= 2 ? 32.f : 16.f, probesValid ? 1.f : 0.f, 0), vec4(0)};
    richPass(cmd, {&p[0], &p[1], &p[2], &p[3], &p[4], &p[5]}, PROBES_X * PROBES_Y, PROBES_Z, probePipe, pc, sizeof pc);
    probesValid = true;
}

// Frames take turns with the two history images: set i is for the frame that writes history[i] and reads the other.
void Renderer::richDescriptors() {
    if (!richPool || !rich || !motion.view) return;
    for (int i = 0; i < FRAMES_IN_FLIGHT; i++) {
        const VkImageLayout ro = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        VkDescriptorImageInfo ii[RICH_IMAGES];
        for (auto& x : ii) x = {pointClamp, noiseTex.view, ro}; // nothing there
        auto put = [&](int k, VkSampler s, const Image& im, VkImageLayout l) { if (im.view) ii[k] = {s, im.view, l}; };
        put(0, linearClamp, hdr, ro);
        put(1, pointClamp, depth, VK_IMAGE_LAYOUT_DEPTH_READ_ONLY_OPTIMAL);
        put(2, pointClamp, motion, ro);
        put(3, pointClamp, surface, ro);
        put(4, pointClamp, mirror, ro);
        put(5, linearClamp, history[(i + 1) % FRAMES_IN_FLIGHT], ro);
        put(6, pointClamp, fresh, ro);
        put(7, pointClamp, traced, ro); put(8, linearClamp, settled[(i + 1) % FRAMES_IN_FLIGHT], ro); put(9, pointClamp, settled[i], ro);
        put(10, pointClamp, voxelTex, ro);
        for (int k = 0; k < 6; k++) { put(11 + k, pointClamp, probes[(i + 1) % FRAMES_IN_FLIGHT][k], ro); put(17 + k, pointClamp, probes[i][k], ro); }
        put(23, pointClamp, base, ro); put(24, pointClamp, lightRaw, ro); put(25, linearClamp, light[(i + 1) % FRAMES_IN_FLIGHT], ro); put(26, pointClamp, light[i], ro);
        VkWriteDescriptorSet w[RICH_IMAGES]{};
        for (uint32_t k = 0; k < RICH_IMAGES; k++) {
            w[k].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET; w[k].dstSet = richSets[i]; w[k].dstBinding = k; w[k].descriptorCount = 1;
            w[k].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER; w[k].pImageInfo = &ii[k];
        }
        vkUpdateDescriptorSets(ctx->device, RICH_IMAGES, w, 0, nullptr);
    }
}

void Renderer::richPass(VkCommandBuffer cmd, std::initializer_list<Image*> out, uint32_t w, uint32_t h, VkPipeline pipe, const void* push, uint32_t bytes, bool keep) {
    VkRenderingAttachmentInfo ca[8]; uint32_t n = 0;
    for (Image* i : out) {
        VkContext::imageBarrier(cmd, i->img, keep ? VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL : VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
                                VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT, VK_ACCESS_2_SHADER_READ_BIT | VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT,
                                VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT, VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT | VK_ACCESS_2_COLOR_ATTACHMENT_READ_BIT);
        ca[n] = {VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
        ca[n].imageView = i->view; ca[n].imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
        ca[n].loadOp = keep ? VK_ATTACHMENT_LOAD_OP_LOAD : VK_ATTACHMENT_LOAD_OP_DONT_CARE; ca[n].storeOp = VK_ATTACHMENT_STORE_OP_STORE; n++;
    }
    VkRenderingInfo ri{VK_STRUCTURE_TYPE_RENDERING_INFO};
    ri.renderArea = {{0, 0}, {w, h}}; ri.layerCount = 1; ri.colorAttachmentCount = n; ri.pColorAttachments = ca;
    vkCmdBeginRendering(cmd, &ri);
    VkViewport v{0, 0, (float)w, (float)h, 0, 1};
    vkCmdSetViewport(cmd, 0, 1, &v); vkCmdSetScissor(cmd, 0, 1, &ri.renderArea);
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipe);
    const VkDescriptorSet two[2] = {sets[ctx->frameIndex], richSets[ctx->frameIndex]};
    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, richLayout, 0, 2, two, 0, nullptr);
    if (bytes) vkCmdPushConstants(cmd, richLayout, VK_SHADER_STAGE_FRAGMENT_BIT | VK_SHADER_STAGE_VERTEX_BIT, 0, bytes, push);
    vkCmdDraw(cmd, 3, 1, 0, 0);
    vkCmdEndRendering(cmd);
    for (Image* i : out)
        VkContext::imageBarrier(cmd, i->img, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                                VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT, VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT, VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, VK_ACCESS_2_SHADER_READ_BIT);
}

static mat4 fromRows(const vec4* r) { return glm::transpose(mat4(r[0], r[1], r[2], vec4(0, 0, 0, 1))); }

// Each part is looked up under the name of the thing it belongs to. A part that wasn't drawn last time (another level of detail, a door
// that has just opened) goes along with the first part of the thing, which stands for all of it.
void Renderer::matchMovers(dvec3 cam) {
    itemWas.resize(moved.size());
    const vec3 shift = haveBefore ? vec3(camBefore - cam) : vec3(0); // last frame's camera seen from this one's
    std::unordered_map<const void*, std::pair<size_t, size_t>> where;
    for (size_t i = 0; i < movedBefore.size();) { size_t j = i; while (j < movedBefore.size() && movedBefore[j].key == movedBefore[i].key) j++; where.emplace(movedBefore[i].key, std::make_pair(i, j)); i = j; }
    for (size_t i = 0; i < moved.size();) {
        const void* key = moved[i].key; size_t end = i; while (end < moved.size() && moved[end].key == key) end++;
        const auto old = haveBefore ? where.find(key) : where.end(); bool leadKnown = false; mat4 lead(1.f);
        for (size_t k = i; k < end; k++) {
            Rows& to = itemWas[k]; to = moved[k].at;
            if (old == where.end()) continue;
            if (!leadKnown) { // how the whole of it has moved
                const mat4 now = fromRows(moved[i].at.r); mat4 was = fromRows(movedBefore[old->second.first].at.r); was[3] += vec4(shift, 0);
                if (std::fabs(glm::determinant(mat3(now))) > 1e-9f) lead = was * glm::inverse(now);
                leadKnown = true;
                if (glm::length(vec3(was[3]) - vec3(now[3])) > 12.f) break; // put somewhere else, not moved
            }
            const Moved* same = nullptr;
            for (size_t o = old->second.first; o < old->second.second; o++) if (movedBefore[o].mesh == moved[k].mesh && movedBefore[o].nth == moved[k].nth) { same = &movedBefore[o]; break; }
            if (same) { to = same->at; to.r[0].w += shift.x; to.r[1].w += shift.y; to.r[2].w += shift.z; }
            else { const mat4 m = glm::transpose(lead * fromRows(moved[k].at.r)); for (int c = 0; c < 3; c++) to.r[c] = m[c]; }
        }
        i = end;
    }
}

// People have no names here, but each looks like nobody else: same colours and build, and closest to where they stood.
void Renderer::matchSkins(SkinInstance* to, dvec3 cam) {
    const vec3 shift = haveBefore ? vec3(camBefore - cam) : vec3(0);
    for (size_t i = 0; i < skins.size(); i++) {
        int best = -1; float bestD = 3.f;
        if (haveBefore) for (size_t k = 0; k < skinsBefore.size(); k++) {
            const float d = glm::length(vec3(skinBoundsBefore[k]) + shift - vec3(skinBounds[i]));
            if (d < bestD && !memcmp(skins[i].palette, skinsBefore[k].palette, sizeof skins[i].palette) && !memcmp(&skins[i].params[2], &skinsBefore[k].params[2], sizeof(vec4) * 5)) { bestD = d; best = (int)k; }
        }
        // Worked out here and then sent in one go. `to` is the graphics card's own memory: writing is quick, but every single read goes over
        // the bus and back, and adding the shift in place cost 3 ms a frame on a desktop.
        static thread_local decltype(skins[i].bones) bones; memcpy(bones, best < 0 ? skins[i].bones : skinsBefore[best].bones, sizeof bones);
        if (best >= 0) for (int b = 0; b < MAX_SKIN_BONES; b++) for (int c = 0; c < 3; c++) bones[b * 3 + c].w += shift[c];
        memcpy(to[i].bones, bones, sizeof bones);
    }
}

void Renderer::keepForNext(const CameraView& cam, const mat4& steady, float time) {
    movedBefore.swap(moved); skinsBefore.swap(skins); skinBoundsBefore.swap(skinBounds);
    if (haveBefore && (glm::length(cam.pos - camBefore) > 25.0 || glm::dot(cam.forward, lookBefore) < 0.3f)) historyValid = settledValid = false; // a cut
    camBefore = cam.pos; lookBefore = cam.forward; steadyBefore = steady; timeBefore = time; haveBefore = true;
}
#endif
