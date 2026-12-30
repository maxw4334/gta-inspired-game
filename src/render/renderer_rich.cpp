// Desktops: what lies behind temporal anti-aliasing, reflections of the picture itself and bounced light. Where everything was a frame
// ago, the images those passes share, and a helper to run them. Phones keep the plain path: wantRich() says no there.
#include "render/renderer.h"
#include <unordered_map>

#ifdef __ANDROID__
bool Renderer::wantRich(const QualitySettings&) const { return false; }
void Renderer::richInit() {}
void Renderer::richShutdown() {}
void Renderer::richDescriptors() {}
void Renderer::matchMovers(dvec3) {}
void Renderer::matchSkins(SkinInstance*, dvec3) {}
void Renderer::keepForNext(const CameraView&, const mat4&, float) {}
void Renderer::richPass(VkCommandBuffer, std::initializer_list<Image*>, uint32_t, uint32_t, VkPipeline, const void*, uint32_t, bool) {}
#else

constexpr uint32_t RICH_IMAGES = 16;

bool Renderer::wantRich(const QualitySettings& q) const { return ctx->canWriteSurface && q.msaa <= 1 && (q.taa || q.ssr > 0 || q.gi > 0 || q.rtReflections || q.rtShadows); }

void Renderer::richInit() {
    VkDevice d = ctx->device;
    VkSamplerCreateInfo si{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
    si.magFilter = si.minFilter = VK_FILTER_NEAREST;
    si.addressModeU = si.addressModeV = si.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    vkCreateSampler(d, &si, nullptr, &pointClamp);
    VkDescriptorSetLayoutBinding b[RICH_IMAGES]{};
    for (uint32_t i = 0; i < RICH_IMAGES; i++) b[i] = {i, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr};
    VkDescriptorSetLayoutCreateInfo li{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
    li.bindingCount = RICH_IMAGES; li.pBindings = b;
    vkCreateDescriptorSetLayout(d, &li, nullptr, &richSetLayout);
    VkDescriptorPoolSize ps{VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, RICH_IMAGES * FRAMES_IN_FLIGHT};
    VkDescriptorPoolCreateInfo pi{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
    pi.maxSets = FRAMES_IN_FLIGHT; pi.poolSizeCount = 1; pi.pPoolSizes = &ps;
    vkCreateDescriptorPool(d, &pi, nullptr, &richPool);
    VkDescriptorSetLayout l[FRAMES_IN_FLIGHT]; for (auto& x : l) x = richSetLayout;
    VkDescriptorSetAllocateInfo ai{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
    ai.descriptorPool = richPool; ai.descriptorSetCount = FRAMES_IN_FLIGHT; ai.pSetLayouts = l;
    vkAllocateDescriptorSets(d, &ai, richSets);
}

void Renderer::richShutdown() {
    VkDevice d = ctx->device;
    for (auto& b : wasBuf) ctx->destroyBuffer(b);
    if (richPool) vkDestroyDescriptorPool(d, richPool, nullptr);
    if (richSetLayout) vkDestroyDescriptorSetLayout(d, richSetLayout, nullptr);
    if (pointClamp) vkDestroySampler(d, pointClamp, nullptr);
    richPool = VK_NULL_HANDLE; richSetLayout = VK_NULL_HANDLE; pointClamp = VK_NULL_HANDLE;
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
        VkWriteDescriptorSet w[RICH_IMAGES]{};
        for (uint32_t k = 0; k < RICH_IMAGES; k++) {
            w[k].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET; w[k].dstSet = richSets[i]; w[k].dstBinding = k; w[k].descriptorCount = 1;
            w[k].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER; w[k].pImageInfo = &ii[k];
        }
        vkUpdateDescriptorSets(ctx->device, RICH_IMAGES, w, 0, nullptr);
    }
}

void Renderer::richPass(VkCommandBuffer cmd, std::initializer_list<Image*> out, uint32_t w, uint32_t h, VkPipeline pipe, const void* push, uint32_t bytes, bool keep) {
    VkRenderingAttachmentInfo ca[4]; uint32_t n = 0;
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
        memcpy(to[i].bones, best < 0 ? skins[i].bones : skinsBefore[best].bones, sizeof to[i].bones);
        if (best >= 0) for (int b = 0; b < MAX_SKIN_BONES; b++) for (int c = 0; c < 3; c++) to[i].bones[b * 3 + c].w += shift[c];
    }
}

void Renderer::keepForNext(const CameraView& cam, const mat4& steady, float time) {
    movedBefore.swap(moved); skinsBefore.swap(skins); skinBoundsBefore.swap(skinBounds);
    if (haveBefore && (glm::length(cam.pos - camBefore) > 25.0 || glm::dot(cam.forward, lookBefore) < 0.3f)) historyValid = false; // a cut
    camBefore = cam.pos; lookBefore = cam.forward; steadyBefore = steady; timeBefore = time; haveBefore = true;
}
#endif
