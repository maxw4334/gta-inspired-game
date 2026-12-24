#include "render/renderer.h"
#include <algorithm>
#include <cstring>
#include "stb_image_write.h"
#include "shaders/mesh.vert.h"
#include "shaders/mesh.frag.h"
#include "shaders/shadow.vert.h"
#include "shaders/sky.vert.h"
#include "shaders/sky.frag.h"
#include "shaders/water.vert.h"
#include "shaders/water.frag.h"
#include "shaders/post.vert.h"
#include "shaders/tonemap.frag.h"
#include "shaders/ui.vert.h"
#include "shaders/ui.frag.h"
#include "shaders/skin.vert.h"
#include "shaders/skin.frag.h"
#include "shaders/skinshadow.vert.h"
#include "shaders/rain.vert.h"
#include "shaders/rain.frag.h"
#include "shaders/trans.frag.h"

struct GlobalsUBO {
    mat4 viewProj, invViewProj, shadowMat[2];
    vec4 camPos, sunDir, sunColor, ambientSky, ambientGround, fogColor, skyZenith, moonDir, headlightPos, headlightDir, params, worldInfo;
    vec4 wind, cloudInfo, strike, weatherInfo;
    vec4 pointLight, pointColor;
    vec4 interiorMin, interiorMax;
    vec4 spotPos, spotDir;
};

static uint16_t floatToHalf(float f) {
    uint32_t x; memcpy(&x, &f, 4);
    uint32_t sign = (x >> 16) & 0x8000;
    int32_t exp = ((x >> 23) & 0xff) - 127 + 15;
    uint32_t mant = x & 0x7fffff;
    if (exp <= 0) return (uint16_t)sign;
    if (exp >= 31) return (uint16_t)(sign | 0x7c00);
    return (uint16_t)(sign | (exp << 10) | (mant >> 13));
}

bool Renderer::init(VkContext* c, const QualitySettings& q) {
    ctx = c; quality = q;
    quality.msaa = std::min(std::max(quality.msaa, 1u), maxMsaa());
    VkDevice d = ctx->device;

    VkSamplerCreateInfo si{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
    si.magFilter = si.minFilter = VK_FILTER_LINEAR;
    si.addressModeU = si.addressModeV = si.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    si.maxLod = 0;
    vkCreateSampler(d, &si, nullptr, &linearClamp);
    si.compareEnable = VK_TRUE; si.compareOp = VK_COMPARE_OP_LESS_OR_EQUAL;
    si.borderColor = VK_BORDER_COLOR_FLOAT_OPAQUE_WHITE;
    vkCreateSampler(d, &si, nullptr, &shadowSampler);

    VkDescriptorSetLayoutBinding b[7]{};
    b[0] = {0, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 1, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, nullptr};
    for (int i = 1; i < 6; i++) b[i] = {(uint32_t)i, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, nullptr};
    b[6] = {6, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, VK_SHADER_STAGE_VERTEX_BIT, nullptr};
    VkDescriptorSetLayoutCreateInfo lci{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
    lci.bindingCount = 7; lci.pBindings = b;
    vkCreateDescriptorSetLayout(d, &lci, nullptr, &setLayout);
    VkDescriptorPoolSize ps[3] = {{VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, FRAMES_IN_FLIGHT}, {VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 5 * FRAMES_IN_FLIGHT}, {VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, FRAMES_IN_FLIGHT}};
    VkDescriptorPoolCreateInfo pci{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
    pci.maxSets = FRAMES_IN_FLIGHT; pci.poolSizeCount = 3; pci.pPoolSizes = ps;
    vkCreateDescriptorPool(d, &pci, nullptr, &descPool);
    VkDescriptorSetLayout layouts[FRAMES_IN_FLIGHT];
    for (auto& l : layouts) l = setLayout;
    VkDescriptorSetAllocateInfo ai{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
    ai.descriptorPool = descPool; ai.descriptorSetCount = FRAMES_IN_FLIGHT; ai.pSetLayouts = layouts;
    vkAllocateDescriptorSets(d, &ai, sets);

    for (int i = 0; i < FRAMES_IN_FLIGHT; i++) ubo[i] = ctx->createBuffer(sizeof(GlobalsUBO), VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT, true);
    for (int i = 0; i < FRAMES_IN_FLIGHT; i++) skinBuf[i] = ctx->createBuffer(sizeof(SkinInstance) * MAX_SKINS, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, true);

    // Placeholder 1x1 textures until the world provides real ones.
    uint16_t h0 = floatToHalf(-50.f);
    heightTex = ctx->createImage(1, 1, VK_FORMAT_R16_SFLOAT, VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT, VK_IMAGE_ASPECT_COLOR_BIT);
    ctx->uploadImage(heightTex, &h0, 2);
    uint32_t white = 0xffffffff;
    mapTex = ctx->createImage(1, 1, VK_FORMAT_R8G8B8A8_UNORM, VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT, VK_IMAGE_ASPECT_COLOR_BIT);
    ctx->uploadImage(mapTex, &white, 4);
    uint32_t dry = 0;
    weatherTex = ctx->createImage(1, 1, VK_FORMAT_R8G8B8A8_UNORM, VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT, VK_IMAGE_ASPECT_COLOR_BIT);
    ctx->uploadImage(weatherTex, &dry, 4);

    shadowMap = ctx->createImage(quality.shadowSize * 2, quality.shadowSize, ctx->depthFormat,
                                 VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT, VK_IMAGE_ASPECT_DEPTH_BIT);
    if (!createPipelines()) return false;
    if (!createTargets()) return false;
    buildWaterGrid();
    return true;
}

static VkPipelineShaderStageCreateInfo stage(VkShaderStageFlagBits s, VkShaderModule m) {
    VkPipelineShaderStageCreateInfo i{VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO};
    i.stage = s; i.module = m; i.pName = "main";
    return i;
}

struct PipeDesc {
    VkShaderModule vs = VK_NULL_HANDLE, fs = VK_NULL_HANDLE;
    std::vector<VkVertexInputBindingDescription> bindings;
    std::vector<VkVertexInputAttributeDescription> attrs;
    VkCullModeFlags cull = VK_CULL_MODE_NONE;
    bool depthTest = false, depthWrite = false, blend = false, premul = false, depthBias = false, depthClamp = false;
    VkCompareOp depthOp = VK_COMPARE_OP_GREATER_OR_EQUAL;
    VkFormat color = VK_FORMAT_UNDEFINED, depth = VK_FORMAT_UNDEFINED;
    VkPipelineLayout layout = VK_NULL_HANDLE;
    VkSampleCountFlagBits samples = VK_SAMPLE_COUNT_1_BIT;
};

static VkPipeline buildPipeline(VkDevice d, const PipeDesc& p) {
    std::vector<VkPipelineShaderStageCreateInfo> stages{stage(VK_SHADER_STAGE_VERTEX_BIT, p.vs)};
    if (p.fs) stages.push_back(stage(VK_SHADER_STAGE_FRAGMENT_BIT, p.fs));
    VkPipelineVertexInputStateCreateInfo vi{VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
    vi.vertexBindingDescriptionCount = (uint32_t)p.bindings.size(); vi.pVertexBindingDescriptions = p.bindings.data();
    vi.vertexAttributeDescriptionCount = (uint32_t)p.attrs.size(); vi.pVertexAttributeDescriptions = p.attrs.data();
    VkPipelineInputAssemblyStateCreateInfo ia{VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO};
    ia.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
    VkPipelineViewportStateCreateInfo vp{VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO};
    vp.viewportCount = 1; vp.scissorCount = 1;
    VkPipelineRasterizationStateCreateInfo rs{VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO};
    rs.polygonMode = VK_POLYGON_MODE_FILL; rs.cullMode = p.cull; rs.frontFace = VK_FRONT_FACE_COUNTER_CLOCKWISE;
    rs.lineWidth = 1.f; rs.depthBiasEnable = p.depthBias; rs.depthClampEnable = p.depthClamp;
    VkPipelineMultisampleStateCreateInfo ms{VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO};
    ms.rasterizationSamples = p.samples;
    VkPipelineDepthStencilStateCreateInfo ds{VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO};
    ds.depthTestEnable = p.depthTest; ds.depthWriteEnable = p.depthWrite; ds.depthCompareOp = p.depthOp;
    VkPipelineColorBlendAttachmentState cb{};
    cb.colorWriteMask = 0xf;
    if (p.blend) {
        cb.blendEnable = VK_TRUE;
        cb.srcColorBlendFactor = p.premul ? VK_BLEND_FACTOR_ONE : VK_BLEND_FACTOR_SRC_ALPHA; cb.dstColorBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA; cb.colorBlendOp = VK_BLEND_OP_ADD;
        cb.srcAlphaBlendFactor = VK_BLEND_FACTOR_ONE; cb.dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA; cb.alphaBlendOp = VK_BLEND_OP_ADD;
    }
    VkPipelineColorBlendStateCreateInfo cbs{VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO};
    cbs.attachmentCount = p.color ? 1 : 0; cbs.pAttachments = &cb;
    VkDynamicState dyn[] = {VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR, VK_DYNAMIC_STATE_DEPTH_BIAS};
    VkPipelineDynamicStateCreateInfo dys{VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO};
    dys.dynamicStateCount = p.depthBias ? 3 : 2; dys.pDynamicStates = dyn;
    VkPipelineRenderingCreateInfo rci{VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO};
    rci.colorAttachmentCount = p.color ? 1 : 0; rci.pColorAttachmentFormats = &p.color;
    rci.depthAttachmentFormat = p.depth;
    VkGraphicsPipelineCreateInfo gi{VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO};
    gi.pNext = &rci;
    gi.stageCount = (uint32_t)stages.size(); gi.pStages = stages.data();
    gi.pVertexInputState = &vi; gi.pInputAssemblyState = &ia; gi.pViewportState = &vp;
    gi.pRasterizationState = &rs; gi.pMultisampleState = &ms; gi.pDepthStencilState = &ds;
    gi.pColorBlendState = &cbs; gi.pDynamicState = &dys; gi.layout = p.layout;
    VkPipeline pipe = VK_NULL_HANDLE;
    if (vkCreateGraphicsPipelines(d, VK_NULL_HANDLE, 1, &gi, nullptr, &pipe) != VK_SUCCESS) LOGE("Pipeline creation failed");
    return pipe;
}

bool Renderer::createPipelines() {
    VkDevice d = ctx->device;
    auto layout = [&](uint32_t pushSize, VkShaderStageFlags stages, bool withSet) {
        VkPushConstantRange pr{stages, 0, pushSize};
        VkPipelineLayoutCreateInfo li{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
        li.setLayoutCount = withSet ? 1 : 0; li.pSetLayouts = &setLayout;
        li.pushConstantRangeCount = pushSize ? 1 : 0; li.pPushConstantRanges = &pr;
        VkPipelineLayout l; vkCreatePipelineLayout(d, &li, nullptr, &l); return l;
    };
    meshLayout = layout(0, 0, true);
    shadowLayout = layout(64, VK_SHADER_STAGE_VERTEX_BIT, false);
    skinShadowLayout = layout(64, VK_SHADER_STAGE_VERTEX_BIT, true);
    waterLayout = layout(16, VK_SHADER_STAGE_VERTEX_BIT, true);
    postLayout = layout(16, VK_SHADER_STAGE_FRAGMENT_BIT, true);
    uiLayout = layout(16, VK_SHADER_STAGE_VERTEX_BIT, true);
    rainLayout = layout(32, VK_SHADER_STAGE_VERTEX_BIT, true);

#define SHADER(name) ctx->createShader(spv_##name, sizeof(spv_##name))
    VkShaderModule meshV = SHADER(mesh_vert), meshF = SHADER(mesh_frag), shadowV = SHADER(shadow_vert);
    VkShaderModule skyV = SHADER(sky_vert), skyF = SHADER(sky_frag), waterV = SHADER(water_vert), waterF = SHADER(water_frag);
    VkShaderModule postV = SHADER(post_vert), toneF = SHADER(tonemap_frag), uiV = SHADER(ui_vert), uiF = SHADER(ui_frag);
    VkShaderModule rainV = SHADER(rain_vert), rainF = SHADER(rain_frag), transF = SHADER(trans_frag);
    VkShaderModule skinV = SHADER(skin_vert), skinF = SHADER(skin_frag), skinSV = SHADER(skinshadow_vert);
#undef SHADER

    std::vector<VkVertexInputBindingDescription> meshBind = {
        {0, sizeof(Vertex), VK_VERTEX_INPUT_RATE_VERTEX}, {1, sizeof(InstanceData), VK_VERTEX_INPUT_RATE_INSTANCE}};
    std::vector<VkVertexInputAttributeDescription> meshAttr = {
        {0, 0, VK_FORMAT_R32G32B32_SFLOAT, offsetof(Vertex, pos)},
        {1, 0, VK_FORMAT_R8G8B8A8_SNORM, offsetof(Vertex, normal)},
        {2, 0, VK_FORMAT_R8G8B8A8_UNORM, offsetof(Vertex, color)},
        {3, 0, VK_FORMAT_R32G32_SFLOAT, offsetof(Vertex, uv)},
        {4, 0, VK_FORMAT_R8G8B8A8_UINT, offsetof(Vertex, params)},
        {5, 1, VK_FORMAT_R32G32B32A32_SFLOAT, offsetof(InstanceData, row0)},
        {6, 1, VK_FORMAT_R32G32B32A32_SFLOAT, offsetof(InstanceData, row1)},
        {7, 1, VK_FORMAT_R32G32B32A32_SFLOAT, offsetof(InstanceData, row2)},
        {8, 1, VK_FORMAT_R32G32B32A32_SFLOAT, offsetof(InstanceData, color)},
        {9, 1, VK_FORMAT_R32G32B32A32_SFLOAT, offsetof(InstanceData, params)}};

    PipeDesc p;
    p.vs = meshV; p.fs = meshF; p.bindings = meshBind; p.attrs = meshAttr;
    p.cull = VK_CULL_MODE_BACK_BIT; p.depthTest = p.depthWrite = true;
    const VkSampleCountFlagBits sceneSamples = (VkSampleCountFlagBits)quality.msaa;
    p.color = ctx->hdrFormat; p.depth = ctx->depthFormat; p.layout = meshLayout; p.samples = sceneSamples;
    meshPipe = buildPipeline(d, p);
    {
        PipeDesc t = p;
        t.fs = transF; t.cull = VK_CULL_MODE_NONE; t.depthWrite = false; t.blend = t.premul = true;
        transPipe = buildPipeline(d, t);
    }

    PipeDesc s;
    s.vs = shadowV; s.bindings = meshBind;
    s.attrs = {meshAttr[0], meshAttr[5], meshAttr[6], meshAttr[7]};
    s.depthTest = s.depthWrite = true; s.depthOp = VK_COMPARE_OP_LESS_OR_EQUAL; s.depthBias = true;
    VkPhysicalDeviceFeatures f; vkGetPhysicalDeviceFeatures(ctx->gpu, &f);
    s.depthClamp = f.depthClamp; // pancaking keeps casters behind the near plane
    s.depth = ctx->depthFormat; s.layout = shadowLayout;
    shadowPipe = buildPipeline(d, s);

    {   // people: same vertex size, with joints and weights where the uv would be
        PipeDesc k = p;
        k.vs = skinV; k.fs = skinF;
        k.bindings = {{0, sizeof(Vertex), VK_VERTEX_INPUT_RATE_VERTEX}, {1, 4, VK_VERTEX_INPUT_RATE_INSTANCE}};
        k.attrs = {{0, 0, VK_FORMAT_R32G32B32_SFLOAT, offsetof(Vertex, pos)},
                   {1, 0, VK_FORMAT_A2B10G10R10_UNORM_PACK32, offsetof(Vertex, normal)},
                   {2, 0, VK_FORMAT_R8G8B8A8_UNORM, offsetof(Vertex, color)},
                   {3, 0, VK_FORMAT_R8G8B8A8_UINT, offsetof(Vertex, uv)},
                   {4, 0, VK_FORMAT_R8G8B8A8_UNORM, offsetof(Vertex, uv) + 4},
                   {5, 0, VK_FORMAT_R8G8B8A8_UINT, offsetof(Vertex, params)},
                   {6, 1, VK_FORMAT_R32_UINT, 0}};
        skinPipe = buildPipeline(d, k);
        PipeDesc ks = s;
        ks.vs = skinSV; ks.layout = skinShadowLayout; ks.bindings = k.bindings;
        ks.attrs = {k.attrs[0], k.attrs[3], k.attrs[4], k.attrs[6]};
        skinShadowPipe = buildPipeline(d, ks);
    }

    PipeDesc sk;
    sk.vs = skyV; sk.fs = skyF; sk.depthTest = true; sk.depthWrite = false; sk.depthOp = VK_COMPARE_OP_GREATER_OR_EQUAL;
    sk.color = ctx->hdrFormat; sk.depth = ctx->depthFormat; sk.layout = meshLayout; sk.samples = sceneSamples;
    skyPipe = buildPipeline(d, sk);

    PipeDesc w;
    w.vs = waterV; w.fs = waterF;
    w.bindings = {{0, 8, VK_VERTEX_INPUT_RATE_VERTEX}};
    w.attrs = {{0, 0, VK_FORMAT_R32G32_SFLOAT, 0}};
    w.cull = VK_CULL_MODE_NONE; w.depthTest = w.depthWrite = true;
    w.color = ctx->hdrFormat; w.depth = ctx->depthFormat; w.layout = waterLayout; w.samples = sceneSamples;
    waterPipe = buildPipeline(d, w);

    PipeDesc t;
    t.vs = postV; t.fs = toneF; t.color = ctx->swapFormat; t.layout = postLayout;
    tonemapPipe = buildPipeline(d, t);

    PipeDesc u;
    u.vs = uiV; u.fs = uiF; u.blend = true; u.color = ctx->swapFormat; u.layout = uiLayout;
    u.bindings = {{0, sizeof(UIVertex), VK_VERTEX_INPUT_RATE_VERTEX}};
    u.attrs = {{0, 0, VK_FORMAT_R32G32_SFLOAT, offsetof(UIVertex, x)},
               {1, 0, VK_FORMAT_R32G32_SFLOAT, offsetof(UIVertex, u)},
               {2, 0, VK_FORMAT_R32G32_SFLOAT, offsetof(UIVertex, tu)},
               {3, 0, VK_FORMAT_R8G8B8A8_UNORM, offsetof(UIVertex, col)},
               {4, 0, VK_FORMAT_R8G8B8A8_UINT, offsetof(UIVertex, mode)}};
    uiPipe = buildPipeline(d, u);

    PipeDesc rn;
    rn.vs = rainV; rn.fs = rainF; rn.blend = true; rn.depthTest = true; rn.depthWrite = false;
    rn.color = ctx->hdrFormat; rn.depth = ctx->depthFormat; rn.layout = rainLayout; rn.samples = sceneSamples;
    rainPipe = buildPipeline(d, rn);

    for (auto m : {meshV, meshF, shadowV, skyV, skyF, waterV, waterF, postV, toneF, uiV, uiF, rainV, rainF, transF, skinV, skinF, skinSV}) vkDestroyShaderModule(d, m, nullptr);
    return meshPipe && skinPipe && skinShadowPipe && shadowPipe && skyPipe && waterPipe && tonemapPipe && uiPipe && rainPipe && transPipe;
}

bool Renderer::createTargets() {
    uint32_t w = std::max(1u, (uint32_t)(ctx->swapExtent.width * quality.renderScale));
    uint32_t h = std::max(1u, (uint32_t)(ctx->swapExtent.height * quality.renderScale));
    hdr = ctx->createImage(w, h, ctx->hdrFormat, VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT, VK_IMAGE_ASPECT_COLOR_BIT);
    VkSampleCountFlagBits ss = (VkSampleCountFlagBits)quality.msaa;
    depth = ctx->createImage(w, h, ctx->depthFormat, VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT, VK_IMAGE_ASPECT_DEPTH_BIT, ss);
    if (quality.msaa > 1)
        hdrMsaa = ctx->createImage(w, h, ctx->hdrFormat, VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSIENT_ATTACHMENT_BIT, VK_IMAGE_ASPECT_COLOR_BIT, ss);
    updateDescriptors();
    return hdr.img && depth.img;
}

void Renderer::destroyTargets() {
    ctx->destroyImage(hdr);
    ctx->destroyImage(hdrMsaa);
    ctx->destroyImage(depth);
}

uint32_t Renderer::maxMsaa() const {
    VkPhysicalDeviceProperties pr; vkGetPhysicalDeviceProperties(ctx->gpu, &pr);
    VkSampleCountFlags f = pr.limits.framebufferColorSampleCounts & pr.limits.framebufferDepthSampleCounts;
    for (uint32_t s : {8u, 4u, 2u}) if (f & s) return s;
    return 1;
}

void Renderer::destroyPipelines() {
    VkDevice d = ctx->device;
    for (auto p : {meshPipe, skinPipe, skinShadowPipe, shadowPipe, skyPipe, waterPipe, tonemapPipe, uiPipe, rainPipe, transPipe}) if (p) vkDestroyPipeline(d, p, nullptr);
    for (auto l : {meshLayout, shadowLayout, skinShadowLayout, waterLayout, postLayout, uiLayout, rainLayout}) if (l) vkDestroyPipelineLayout(d, l, nullptr);
    meshPipe = skinPipe = skinShadowPipe = shadowPipe = skyPipe = waterPipe = tonemapPipe = uiPipe = rainPipe = transPipe = VK_NULL_HANDLE;
    meshLayout = shadowLayout = skinShadowLayout = waterLayout = postLayout = uiLayout = rainLayout = VK_NULL_HANDLE;
}

void Renderer::applyQuality(const QualitySettings& nq) {
    QualitySettings q = nq;
    q.msaa = std::min(std::max(q.msaa, 1u), maxMsaa());
    if (q.msaa != 1 && q.msaa != 2 && q.msaa != 4 && q.msaa != 8) q.msaa = 1;
    bool newShadow = q.shadowSize != quality.shadowSize;
    bool newMsaa = q.msaa != quality.msaa;
    if (newShadow || newMsaa) vkDeviceWaitIdle(ctx->device);
    quality = q;
    if (newShadow) {
        ctx->destroyImage(shadowMap);
        shadowMap = ctx->createImage(quality.shadowSize * 2, quality.shadowSize, ctx->depthFormat,
                                     VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT, VK_IMAGE_ASPECT_DEPTH_BIT);
        shadowInitialized = false;
        updateDescriptors();
    }
    if (newMsaa) {
        destroyPipelines();
        createPipelines();
        destroyTargets();
        createTargets();
    }
    LOGI("Quality: scale %.2f, msaa %ux, fxaa %d, shadows %u/%.0f m, view %.0f m", quality.renderScale, quality.msaa, (int)quality.fxaa,
         quality.shadowSize, quality.shadowDistance, quality.viewDistance);
}

void Renderer::updateDescriptors() {
    for (int i = 0; i < FRAMES_IN_FLIGHT; i++) {
        VkDescriptorBufferInfo bi{ubo[i].buf, 0, sizeof(GlobalsUBO)};
        VkDescriptorImageInfo ii[5] = {
            {shadowSampler, shadowMap.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL},
            {linearClamp, heightTex.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL},
            {linearClamp, hdr.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL},
            {linearClamp, mapTex.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL},
            {linearClamp, weatherTex.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL}};
        VkDescriptorBufferInfo si{skinBuf[i].buf, 0, VK_WHOLE_SIZE};
        VkWriteDescriptorSet w[7]{};
        for (int k = 0; k < 7; k++) {
            w[k].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
            w[k].dstSet = sets[i]; w[k].dstBinding = k; w[k].descriptorCount = 1;
            w[k].descriptorType = k == 0 ? VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER : k == 6 ? VK_DESCRIPTOR_TYPE_STORAGE_BUFFER : VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
            if (k == 0) w[k].pBufferInfo = &bi; else if (k == 6) w[k].pBufferInfo = &si; else w[k].pImageInfo = &ii[k - 1];
        }
        vkUpdateDescriptorSets(ctx->device, 7, w, 0, nullptr);
    }
}

void Renderer::buildWaterGrid() {
    // Dense near the camera, coarse far away: positions warped by a power curve.
    const int N = 160;
    const float extent = std::max(quality.viewDistance * 3.f, 6000.f); // reach the horizon so the sea never ends in a visible edge
    std::vector<vec2> verts;
    std::vector<uint32_t> idx;
    for (int z = 0; z <= N; z++)
        for (int x = 0; x <= N; x++) {
            auto warp = [&](int i) { float t = (float)i / N * 2.f - 1.f; return (t < 0 ? -1.f : 1.f) * std::pow(std::fabs(t), 2.8f) * extent; };
            verts.push_back({warp(x), warp(z)});
        }
    for (int z = 0; z < N; z++)
        for (int x = 0; x < N; x++) {
            uint32_t a = z * (N + 1) + x, b = a + 1, c = a + N + 1, d2 = c + 1;
            idx.insert(idx.end(), {a, c, b, b, c, d2});
        }
    waterGrid = new GpuMesh;
    waterGrid->vbuf = ctx->createStaticBuffer(verts.data(), verts.size() * sizeof(vec2), VK_BUFFER_USAGE_VERTEX_BUFFER_BIT);
    waterGrid->ibuf = ctx->createStaticBuffer(idx.data(), idx.size() * 4, VK_BUFFER_USAGE_INDEX_BUFFER_BIT);
    waterGrid->indexCount = (uint32_t)idx.size();
}

GpuMesh* Renderer::createMesh(const MeshBuilder& mb) {
    if (mb.idx.empty()) return nullptr;
    auto* m = new GpuMesh;
    m->vbuf = ctx->createStaticBuffer(mb.verts.data(), mb.verts.size() * sizeof(Vertex), VK_BUFFER_USAGE_VERTEX_BUFFER_BIT);
    m->ibuf = ctx->createStaticBuffer(mb.idx.data(), mb.idx.size() * 4, VK_BUFFER_USAGE_INDEX_BUFFER_BIT);
    m->indexCount = (uint32_t)mb.idx.size();
    m->center = (mb.bmin + mb.bmax) * 0.5f;
    m->radius = glm::length(mb.bmax - mb.bmin) * 0.5f;
    return m;
}

int Renderer::addSkin(const SkinInstance& s, vec3 c, float radius) {
    if (skins.size() >= MAX_SKINS) return -1;
    skins.push_back(s); skinBounds.push_back(vec4(c, radius));
    return (int)skins.size() - 1;
}

void Renderer::drawSkin(GpuMesh* mesh, GpuMesh* shadowMesh, int skin) {
    if (mesh) skinItems.push_back({mesh, (uint32_t)skin});
    if (shadowMesh) skinShadowItems.push_back({shadowMesh, (uint32_t)skin});
}

void Renderer::destroyMesh(GpuMesh* m) {
    if (!m) return;
    ctx->deferDestroy(m->vbuf); ctx->deferDestroy(m->ibuf);
    delete m;
}

void Renderer::setHeightmap(const std::vector<uint16_t>& h, uint32_t n, float origin, float size, float wl) {
    vkDeviceWaitIdle(ctx->device);
    ctx->destroyImage(heightTex);
    heightTex = ctx->createImage(n, n, VK_FORMAT_R16_SFLOAT, VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT, VK_IMAGE_ASPECT_COLOR_BIT);
    ctx->uploadImage(heightTex, h.data(), h.size() * 2);
    heightOrigin = origin; heightSize = size; waterLevel = wl;
    updateDescriptors();
}

void Renderer::setMapImage(const std::vector<uint32_t>& rgba, uint32_t w, uint32_t h) {
    vkDeviceWaitIdle(ctx->device);
    ctx->destroyImage(mapTex);
    mapTex = ctx->createImage(w, h, VK_FORMAT_R8G8B8A8_UNORM, VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT, VK_IMAGE_ASPECT_COLOR_BIT);
    ctx->uploadImage(mapTex, rgba.data(), rgba.size() * 4);
    updateDescriptors();
}

void Renderer::setWeatherMap(const uint8_t* rgba, uint32_t n, float origin, float size) {
    weatherOrigin = origin; weatherSize = size;
    if (weatherTex.w != n) {
        vkDeviceWaitIdle(ctx->device);
        ctx->destroyImage(weatherTex);
        weatherTex = ctx->createImage(n, n, VK_FORMAT_R8G8B8A8_UNORM, VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT, VK_IMAGE_ASPECT_COLOR_BIT);
        ctx->uploadImage(weatherTex, rgba, (size_t)n * n * 4);
        for (auto& b : weatherStaging) { ctx->destroyBuffer(b); b = ctx->createBuffer((VkDeviceSize)n * n * 4, VK_BUFFER_USAGE_TRANSFER_SRC_BIT, true); }
        updateDescriptors();
        return;
    }
    weatherPixels.assign(rgba, rgba + (size_t)n * n * 4);
    weatherDirty = true;
}

void Renderer::drawTrans(GpuMesh* mesh, const InstanceData& inst) {
    if (mesh) transItems.push_back({mesh, inst, false});
}

void Renderer::draw(GpuMesh* mesh, const InstanceData& inst, bool castShadow) {
    if (mesh) items.push_back({mesh, inst, castShadow});
}

static mat4 reversedInfinitePerspective(float fovY, float aspect, float zNear) {
    float f = 1.f / std::tan(fovY * 0.5f);
    mat4 p(0.f);
    p[0][0] = f / aspect;
    p[1][1] = -f;      // Vulkan clip space has Y down
    p[2][3] = -1.f;
    p[3][2] = zNear;   // depth = near / -z  (1 at near plane, 0 at infinity)
    return p;
}

bool Renderer::renderFrame(const CameraView& cam, const Lighting& L, const Headlight& head, float time) {
    VkCommandBuffer cmd;
    double tw = nowMs();
    bool ok = ctx->beginFrame(cmd);
    g_prof.wait = (float)(nowMs() - tw);
    if (!ok) { items.clear(); transItems.clear(); skins.clear(); skinBounds.clear(); skinItems.clear(); skinShadowItems.clear(); uiVerts.clear(); return false; }

    // Render targets follow the swapchain size.
    uint32_t wantW = std::max(1u, (uint32_t)(ctx->swapExtent.width * quality.renderScale));
    uint32_t wantH = std::max(1u, (uint32_t)(ctx->swapExtent.height * quality.renderScale));
    if (hdr.w != wantW || hdr.h != wantH || (quality.msaa > 1) != (hdrMsaa.img != VK_NULL_HANDLE)) {
        vkDeviceWaitIdle(ctx->device);
        destroyTargets(); createTargets();
    }

    int fi = ctx->frameIndex;
    VkExtent2D ext{hdr.w, hdr.h};
    float aspect = (float)ext.width / ext.height;
    mat4 view = glm::lookAt(vec3(0), cam.forward, cam.up);
    mat4 proj = reversedInfinitePerspective(cam.fovY, aspect, cam.nearZ);
    mat4 vp = proj * view;
    lastViewProj = vp;

    // ---- Shadow cascades (stable: snapped to texels in world space) ----
    vec3 Ld = glm::normalize(L.sunDir.y > 0.05f ? L.sunDir : (L.moonIntensity > 0 ? L.moonDir : vec3(0.3f, 1, 0.2f)));
    if (Ld.y < 0.15f) Ld = glm::normalize(vec3(Ld.x, 0.15f, Ld.z));
    vec3 lUp = std::fabs(Ld.y) > 0.99f ? vec3(1, 0, 0) : vec3(0, 1, 0);
    vec3 lRight = glm::normalize(glm::cross(lUp, Ld));
    vec3 lUp2 = glm::cross(Ld, lRight);
    mat4 shadowVP[2], shadowSample[2];
    float radii[2] = {quality.cascade0, quality.shadowDistance};
    for (int c = 0; c < 2; c++) {
        float r = radii[c];
        dvec3 centerW = cam.pos + dvec3(cam.forward * (r * 0.55f));
        float texel = 2.f * r / quality.shadowSize;
        double cx = glm::dot(centerW, dvec3(lRight)), cy = glm::dot(centerW, dvec3(lUp2)), cz = glm::dot(centerW, dvec3(Ld));
        cx = std::floor(cx / texel) * texel; cy = std::floor(cy / texel) * texel;
        dvec3 snapped = dvec3(lRight) * cx + dvec3(lUp2) * cy + dvec3(Ld) * cz;
        vec3 rel = vec3(snapped - cam.pos);
        float depthRange = 600.f;
        mat4 lv = glm::lookAt(rel + Ld * depthRange * 0.5f, rel, lUp2);
        mat4 lp = glm::ortho(-r, r, -r, r, 0.f, depthRange);
        shadowVP[c] = lp * lv;
        mat4 bias(1.f);
        bias[0][0] = 0.5f; bias[1][1] = 0.5f; bias[3][0] = 0.5f; bias[3][1] = 0.5f;
        shadowSample[c] = bias * shadowVP[c];
    }

    // Weather field: copy through this frame's staging buffer. The barriers order it after earlier frames'
    // shader reads and before this frame's.
    if (weatherDirty && weatherStaging[fi].buf) {
        memcpy(weatherStaging[fi].mapped, weatherPixels.data(), weatherPixels.size());
        vmaFlushAllocation(ctx->allocator, weatherStaging[fi].alloc, 0, VK_WHOLE_SIZE);
        VkContext::imageBarrier(cmd, weatherTex.img, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                                VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_2_VERTEX_SHADER_BIT, VK_ACCESS_2_SHADER_READ_BIT,
                                VK_PIPELINE_STAGE_2_TRANSFER_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT);
        VkBufferImageCopy c{};
        c.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
        c.imageExtent = {weatherTex.w, weatherTex.h, 1};
        vkCmdCopyBufferToImage(cmd, weatherStaging[fi].buf, weatherTex.img, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &c);
        VkContext::imageBarrier(cmd, weatherTex.img, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                                VK_PIPELINE_STAGE_2_TRANSFER_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT,
                                VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_2_VERTEX_SHADER_BIT, VK_ACCESS_2_SHADER_READ_BIT);
        weatherDirty = false;
    }

    GlobalsUBO u{};
    u.viewProj = vp; u.invViewProj = glm::inverse(vp);
    u.shadowMat[0] = shadowSample[0]; u.shadowMat[1] = shadowSample[1];
    u.camPos = vec4(vec3(cam.pos), time);
    u.sunDir = vec4(L.sunDir, L.sunVisible);
    u.sunColor = vec4(L.sunColor, L.night);
    u.ambientSky = vec4(L.ambientSky, L.exposure);
    u.ambientGround = vec4(L.ambientGround, L.fogDensity);
    u.fogColor = vec4(L.horizon, L.fogFalloff);
    u.skyZenith = vec4(L.zenith, L.clouds);
    u.moonDir = vec4(L.moonDir, L.moonIntensity);
    u.headlightPos = vec4(head.relPos, head.on ? 1.f : 0.f);
    u.headlightDir = vec4(glm::normalize(head.dir), std::cos(0.42f));
    u.params = vec4(1.f / (quality.shadowSize * 2.f), quality.cascade0 * 0.9f, quality.shadowDistance * 0.95f, L.wetness);
    u.worldInfo = vec4(heightOrigin, heightSize, waterLevel, L.cityLights);
    u.wind = vec4(L.wind, L.windStrength, L.flash);
    u.cloudInfo = vec4(L.cloudOffset, L.rain, L.storm);
    u.strike = vec4(vec3(dvec3(L.strikePos) - cam.pos), L.waveScale);
    u.weatherInfo = vec4(weatherOrigin, weatherSize, 0, 0);
    u.pointLight = vec4(vec3(dvec3(L.pointPos) - cam.pos), L.pointRadius);
    u.pointColor = vec4(L.pointColor, 0);
    u.interiorMin = vec4(vec3(dvec3(L.interiorMin) - cam.pos), L.hasInterior ? 1.f : 0.f);
    u.interiorMax = vec4(vec3(dvec3(L.interiorMax) - cam.pos), 0);
    u.spotPos = vec4(vec3(dvec3(L.spotPos) - cam.pos), L.spotIntensity);
    u.spotDir = vec4(glm::normalize(L.spotDir), L.spotCos);
    memcpy(ubo[fi].mapped, &u, sizeof(u));
    vmaFlushAllocation(ctx->allocator, ubo[fi].alloc, 0, VK_WHOLE_SIZE);

    // ---- Build instance buffer, sorted by mesh for batching ----
    std::sort(items.begin(), items.end(), [](const DrawItem& a, const DrawItem& b) { return a.mesh < b.mesh; });
    size_t need = items.size() * 2 + transItems.size() + 16;
    if (need > instanceCapacity || !instanceBuf[fi].buf) {
        size_t cap = std::max<size_t>(need * 2, 8192);
        for (auto& b : instanceBuf) { ctx->deferDestroy(b); b = ctx->createBuffer(cap * sizeof(InstanceData), VK_BUFFER_USAGE_VERTEX_BUFFER_BIT, true); }
        instanceCapacity = cap;
    }
    auto* inst = (InstanceData*)instanceBuf[fi].mapped;
    struct Batch { GpuMesh* mesh; uint32_t first, count; };
    std::vector<Batch> mainBatches, shadowBatches, transBatches;
    uint32_t n = 0;
    // main pass: frustum-cull per item against the view-projection
    auto visible = [&](const DrawItem& it) {
        vec3 c = vec3(it.inst.row0.w, it.inst.row1.w, it.inst.row2.w);
        vec3 lc = vec3(glm::dot(vec3(it.inst.row0), it.mesh->center), glm::dot(vec3(it.inst.row1), it.mesh->center), glm::dot(vec3(it.inst.row2), it.mesh->center));
        c += lc;
        float scale = std::max(glm::length(vec3(it.inst.row0)), std::max(glm::length(vec3(it.inst.row1)), glm::length(vec3(it.inst.row2))));
        float r = it.mesh->radius * scale;
        vec4 clip = vp * vec4(c, 1.f);
        // conservative sphere test in clip space
        if (clip.w < -r) return false;
        float lim = clip.w + r * 2.5f;
        return std::fabs(clip.x) <= lim && std::fabs(clip.y) <= lim;
    };
    for (size_t i = 0; i < items.size(); i++) {
        if (!visible(items[i])) continue;
        inst[n] = items[i].inst;
        if (!mainBatches.empty() && mainBatches.back().mesh == items[i].mesh) mainBatches.back().count++;
        else mainBatches.push_back({items[i].mesh, n, 1});
        n++;
    }
    for (size_t i = 0; i < items.size(); i++) {
        if (!items[i].shadow) continue;
        vec3 c = vec3(items[i].inst.row0.w, items[i].inst.row1.w, items[i].inst.row2.w);
        if (glm::length(c) - items[i].mesh->radius > quality.shadowDistance * 1.3f) continue;
        inst[n] = items[i].inst;
        if (!shadowBatches.empty() && shadowBatches.back().mesh == items[i].mesh) shadowBatches.back().count++;
        else shadowBatches.push_back({items[i].mesh, n, 1});
        n++;
    }
    if (!transItems.empty()) { // far to near, so nearer glass and smoke cover what is behind them
        std::vector<std::pair<float, uint32_t>> order;
        for (uint32_t i = 0; i < transItems.size(); i++) {
            const DrawItem& it = transItems[i];
            if (!visible(it)) continue;
            vec3 lc = it.mesh->center;
            order.push_back({glm::length(vec3(it.inst.row0.w + glm::dot(vec3(it.inst.row0), lc), it.inst.row1.w + glm::dot(vec3(it.inst.row1), lc), it.inst.row2.w + glm::dot(vec3(it.inst.row2), lc))), i});
        }
        std::sort(order.begin(), order.end(), [](auto& a, auto& b) { return a.first > b.first; });
        for (auto& [d, i] : order) {
            inst[n] = transItems[i].inst;
            if (!transBatches.empty() && transBatches.back().mesh == transItems[i].mesh) transBatches.back().count++;
            else transBatches.push_back({transItems[i].mesh, n, 1});
            n++;
        }
    }
    vmaFlushAllocation(ctx->allocator, instanceBuf[fi].alloc, 0, VK_WHOLE_SIZE);

    // ---- People: bones into the storage buffer, one instance index per part drawn ----
    std::vector<Batch> skinBatches, skinShadowBatches;
    if (!skins.empty()) {
        memcpy(skinBuf[fi].mapped, skins.data(), skins.size() * sizeof(SkinInstance));
        vmaFlushAllocation(ctx->allocator, skinBuf[fi].alloc, 0, VK_WHOLE_SIZE);
        uint32_t want = (uint32_t)(skinItems.size() + skinShadowItems.size()) + 16;
        if (want > skinIndexCapacity) {
            skinIndexCapacity = std::max(want * 2, 4096u);
            for (auto& b : skinIndexBuf) { ctx->deferDestroy(b); b = ctx->createBuffer(skinIndexCapacity * 4, VK_BUFFER_USAGE_VERTEX_BUFFER_BIT, true); }
        }
        auto* ids = (uint32_t*)skinIndexBuf[fi].mapped;
        uint32_t k = 0;
        auto fill = [&](std::vector<SkinItem>& list, std::vector<Batch>& out, auto&& keep) {
            std::sort(list.begin(), list.end(), [](const SkinItem& a, const SkinItem& b) { return a.mesh < b.mesh; });
            for (auto& it : list) {
                if (!keep(skinBounds[it.skin])) continue;
                ids[k] = it.skin;
                if (!out.empty() && out.back().mesh == it.mesh) out.back().count++; else out.push_back({it.mesh, k, 1});
                k++;
            }
        };
        fill(skinItems, skinBatches, [&](vec4 b) {
            vec4 clip = vp * vec4(vec3(b), 1.f);
            float lim = clip.w + b.w * 2.5f;
            return clip.w >= -b.w && std::fabs(clip.x) <= lim && std::fabs(clip.y) <= lim;
        });
        fill(skinShadowItems, skinShadowBatches, [&](vec4 b) { return glm::length(vec3(b)) < std::min(quality.shadowDistance, 110.f); });
        vmaFlushAllocation(ctx->allocator, skinIndexBuf[fi].alloc, 0, VK_WHOLE_SIZE);
    }
    auto drawSkins = [&](const std::vector<Batch>& batches) {
        for (auto& b : batches) {
            VkBuffer vbs[2] = {b.mesh->vbuf.buf, skinIndexBuf[fi].buf};
            VkDeviceSize offs[2] = {0, 0};
            vkCmdBindVertexBuffers(cmd, 0, 2, vbs, offs);
            vkCmdBindIndexBuffer(cmd, b.mesh->ibuf.buf, 0, VK_INDEX_TYPE_UINT32);
            vkCmdDrawIndexed(cmd, b.mesh->indexCount, b.count, 0, 0, b.first);
            drawCalls++; trianglesDrawn += (uint64_t)b.mesh->indexCount / 3 * b.count;
        }
    };

    auto drawBatches = [&](const std::vector<Batch>& batches) {
        for (auto& b : batches) {
            VkBuffer vbs[2] = {b.mesh->vbuf.buf, instanceBuf[fi].buf};
            VkDeviceSize offs[2] = {0, 0};
            vkCmdBindVertexBuffers(cmd, 0, 2, vbs, offs);
            vkCmdBindIndexBuffer(cmd, b.mesh->ibuf.buf, 0, VK_INDEX_TYPE_UINT32);
            vkCmdDrawIndexed(cmd, b.mesh->indexCount, b.count, 0, 0, b.first);
            drawCalls++; trianglesDrawn += (uint64_t)b.mesh->indexCount / 3 * b.count;
        }
    };
    drawCalls = 0; trianglesDrawn = 0;

    // ---- Shadow pass ----
    VkContext::imageBarrier(cmd, shadowMap.img, shadowInitialized ? VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL : VK_IMAGE_LAYOUT_UNDEFINED,
                            VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL,
                            VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, VK_ACCESS_2_SHADER_READ_BIT,
                            VK_PIPELINE_STAGE_2_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT,
                            VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT | VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_READ_BIT, VK_IMAGE_ASPECT_DEPTH_BIT);
    shadowInitialized = true;
    {
        VkRenderingAttachmentInfo da{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
        da.imageView = shadowMap.view; da.imageLayout = VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL;
        da.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR; da.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
        da.clearValue.depthStencil = {1.f, 0};
        VkRenderingInfo ri{VK_STRUCTURE_TYPE_RENDERING_INFO};
        ri.renderArea = {{0, 0}, {shadowMap.w, shadowMap.h}}; ri.layerCount = 1; ri.pDepthAttachment = &da;
        vkCmdBeginRendering(cmd, &ri);
        for (int c = 0; c < 2; c++) {
            VkViewport v{(float)(c * quality.shadowSize), 0, (float)quality.shadowSize, (float)quality.shadowSize, 0, 1};
            VkRect2D sc{{(int)(c * quality.shadowSize), 0}, {quality.shadowSize, quality.shadowSize}};
            vkCmdSetViewport(cmd, 0, 1, &v); vkCmdSetScissor(cmd, 0, 1, &sc);
            vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, shadowPipe);
            vkCmdSetDepthBias(cmd, 1.5f, 0.f, 2.0f);
            vkCmdPushConstants(cmd, shadowLayout, VK_SHADER_STAGE_VERTEX_BIT, 0, 64, &shadowVP[c]);
            drawBatches(shadowBatches);
            if (!skinShadowBatches.empty()) {
                vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, skinShadowPipe);
                vkCmdSetDepthBias(cmd, 1.5f, 0.f, 2.0f);
                vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, skinShadowLayout, 0, 1, &sets[fi], 0, nullptr);
                vkCmdPushConstants(cmd, skinShadowLayout, VK_SHADER_STAGE_VERTEX_BIT, 0, 64, &shadowVP[c]);
                drawSkins(skinShadowBatches);
            }
        }
        vkCmdEndRendering(cmd);
    }
    VkContext::imageBarrier(cmd, shadowMap.img, VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                            VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT, VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT,
                            VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, VK_ACCESS_2_SHADER_READ_BIT, VK_IMAGE_ASPECT_DEPTH_BIT);

    // ---- Main HDR pass ----
    VkContext::imageBarrier(cmd, hdr.img, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
                            VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, VK_ACCESS_2_SHADER_READ_BIT,
                            VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT, VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT);
    if (hdrMsaa.img)
        VkContext::imageBarrier(cmd, hdrMsaa.img, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
                                VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT, VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT,
                                VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT, VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT);
    VkContext::imageBarrier(cmd, depth.img, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL,
                            VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT, VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT,
                            VK_PIPELINE_STAGE_2_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT,
                            VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT | VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_READ_BIT, VK_IMAGE_ASPECT_DEPTH_BIT);
    {
        VkRenderingAttachmentInfo ca{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
        ca.imageView = hdr.view; ca.imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
        ca.loadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE; ca.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
        if (hdrMsaa.img) { // render multisampled, resolve into the single-sample HDR image the tonemapper reads
            ca.imageView = hdrMsaa.view; ca.storeOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
            ca.resolveMode = VK_RESOLVE_MODE_AVERAGE_BIT;
            ca.resolveImageView = hdr.view; ca.resolveImageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
        }
        VkRenderingAttachmentInfo da{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
        da.imageView = depth.view; da.imageLayout = VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL;
        da.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR; da.storeOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
        da.clearValue.depthStencil = {0.f, 0}; // reversed-Z
        VkRenderingInfo ri{VK_STRUCTURE_TYPE_RENDERING_INFO};
        ri.renderArea = {{0, 0}, ext}; ri.layerCount = 1;
        ri.colorAttachmentCount = 1; ri.pColorAttachments = &ca; ri.pDepthAttachment = &da;
        vkCmdBeginRendering(cmd, &ri);
        VkViewport v{0, 0, (float)ext.width, (float)ext.height, 0, 1};
        VkRect2D sc{{0, 0}, ext};
        vkCmdSetViewport(cmd, 0, 1, &v); vkCmdSetScissor(cmd, 0, 1, &sc);

        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, meshPipe);
        vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, meshLayout, 0, 1, &sets[fi], 0, nullptr);
        drawBatches(mainBatches);
        if (!skinBatches.empty()) {
            vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, skinPipe);
            vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, meshLayout, 0, 1, &sets[fi], 0, nullptr);
            drawSkins(skinBatches);
        }

        // Ocean: grid follows the camera, snapped so the vertices do not swim.
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, waterPipe);
        vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, waterLayout, 0, 1, &sets[fi], 0, nullptr);
        double snap = 8.0;
        dvec3 sc3 = dvec3(std::floor(cam.pos.x / snap) * snap, 0, std::floor(cam.pos.z / snap) * snap);
        vec4 wc = vec4(float(sc3.x - cam.pos.x), 0, float(sc3.z - cam.pos.z), 0);
        vkCmdPushConstants(cmd, waterLayout, VK_SHADER_STAGE_VERTEX_BIT, 0, 16, &wc);
        VkDeviceSize off = 0;
        vkCmdBindVertexBuffers(cmd, 0, 1, &waterGrid->vbuf.buf, &off);
        vkCmdBindIndexBuffer(cmd, waterGrid->ibuf.buf, 0, VK_INDEX_TYPE_UINT32);
        vkCmdDrawIndexed(cmd, waterGrid->indexCount, 1, 0, 0, 0);

        // Sky last: only fills pixels nothing else covered.
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, skyPipe);
        vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, meshLayout, 0, 1, &sets[fi], 0, nullptr);
        vkCmdDraw(cmd, 3, 1, 0, 0);

        if (!transBatches.empty()) {
            vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, transPipe);
            vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, meshLayout, 0, 1, &sets[fi], 0, nullptr);
            drawBatches(transBatches);
        }

        // Rain streaks in a box that wraps around the camera.
        uint32_t drops = (uint32_t)(saturate(L.rain) * L.rainVisible * quality.rainDrops);
        if (drops > 50) {
            vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, rainPipe);
            vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, rainLayout, 0, 1, &sets[fi], 0, nullptr);
            // fall velocity: ~9 m/s terminal speed, pushed sideways by the wind
            vec4 rp[2] = {vec4(L.wind.x * 0.8f, -9.f, L.wind.y * 0.8f, saturate(L.rain)), vec4(36.f, 0.045f, 0, 0)};
            vkCmdPushConstants(cmd, rainLayout, VK_SHADER_STAGE_VERTEX_BIT, 0, 32, rp);
            vkCmdDraw(cmd, 6, drops, 0, 0);
        }
        vkCmdEndRendering(cmd);
    }
    VkContext::imageBarrier(cmd, hdr.img, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                            VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT, VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT,
                            VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, VK_ACCESS_2_SHADER_READ_BIT);

    // ---- Tonemap + UI into the swapchain ----
    VkImage swapImg = ctx->swapImages[ctx->imageIndex];
    VkContext::imageBarrier(cmd, swapImg, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
                            VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT, 0,
                            VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT, VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT);
    {
        VkRenderingAttachmentInfo ca{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
        ca.imageView = ctx->swapViews[ctx->imageIndex]; ca.imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
        ca.loadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE; ca.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
        VkRenderingInfo ri{VK_STRUCTURE_TYPE_RENDERING_INFO};
        ri.renderArea = {{0, 0}, ctx->swapExtent}; ri.layerCount = 1;
        ri.colorAttachmentCount = 1; ri.pColorAttachments = &ca;
        vkCmdBeginRendering(cmd, &ri);
        VkViewport v{0, 0, (float)ctx->swapExtent.width, (float)ctx->swapExtent.height, 0, 1};
        VkRect2D sc{{0, 0}, ctx->swapExtent};
        vkCmdSetViewport(cmd, 0, 1, &v); vkCmdSetScissor(cmd, 0, 1, &sc);
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, tonemapPipe);
        vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, postLayout, 0, 1, &sets[fi], 0, nullptr);
        // w: bit 0 FXAA, bit 1 bloom
        vec4 tp(L.exposure, quality.vignette ? 0.35f : 0.f, time, float((quality.fxaa && quality.msaa == 1 ? 1 : 0) | (quality.bloom ? 2 : 0)));
        vkCmdPushConstants(cmd, postLayout, VK_SHADER_STAGE_FRAGMENT_BIT, 0, 16, &tp);
        vkCmdDraw(cmd, 3, 1, 0, 0);

        if (!uiVerts.empty()) {
            if (uiVerts.size() > uiCapacity || !uiBuf[fi].buf) {
                size_t cap = std::max<size_t>(uiVerts.size() * 2, 16384);
                for (auto& b : uiBuf) { ctx->deferDestroy(b); b = ctx->createBuffer(cap * sizeof(UIVertex), VK_BUFFER_USAGE_VERTEX_BUFFER_BIT, true); }
                uiCapacity = cap;
            }
            memcpy(uiBuf[fi].mapped, uiVerts.data(), uiVerts.size() * sizeof(UIVertex));
            vmaFlushAllocation(ctx->allocator, uiBuf[fi].alloc, 0, VK_WHOLE_SIZE);
            vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, uiPipe);
            vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, uiLayout, 0, 1, &sets[fi], 0, nullptr);
            vec4 sp(2.f / ctx->swapExtent.width, 2.f / ctx->swapExtent.height, 0, 0);
            vkCmdPushConstants(cmd, uiLayout, VK_SHADER_STAGE_VERTEX_BIT, 0, 16, &sp);
            VkDeviceSize off = 0;
            vkCmdBindVertexBuffers(cmd, 0, 1, &uiBuf[fi].buf, &off);
            vkCmdDraw(cmd, (uint32_t)uiVerts.size(), 1, 0, 0);
        }
        vkCmdEndRendering(cmd);
    }
    bool shot = !screenshotPath.empty() && ctx->swapSupportsTransferSrc;
    if (shot) saveScreenshot(cmd);
    VkContext::imageBarrier(cmd, swapImg, shot ? VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL : VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_PRESENT_SRC_KHR,
                            shot ? VK_PIPELINE_STAGE_2_TRANSFER_BIT : VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT,
                            shot ? VK_ACCESS_2_TRANSFER_READ_BIT : VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT,
                            VK_PIPELINE_STAGE_2_BOTTOM_OF_PIPE_BIT, 0);
    ctx->endFrame();
    if (shot) finishScreenshot();
    items.clear(); transItems.clear(); skins.clear(); skinBounds.clear(); skinItems.clear(); skinShadowItems.clear();
    uiVerts.clear();
    return true;
}

void Renderer::saveScreenshot(VkCommandBuffer cmd) {
    VkImage swapImg = ctx->swapImages[ctx->imageIndex];
    VkExtent2D e = ctx->swapExtent;
    shotBuf = ctx->createBuffer((VkDeviceSize)e.width * e.height * 4, VK_BUFFER_USAGE_TRANSFER_DST_BIT, true);
    VkContext::imageBarrier(cmd, swapImg, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                            VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT, VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT,
                            VK_PIPELINE_STAGE_2_TRANSFER_BIT, VK_ACCESS_2_TRANSFER_READ_BIT);
    VkBufferImageCopy c{};
    c.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
    c.imageExtent = {e.width, e.height, 1};
    vkCmdCopyImageToBuffer(cmd, swapImg, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, shotBuf.buf, 1, &c);
    shotPendingPath = screenshotPath;
    screenshotPath.clear();
}

void Renderer::finishScreenshot() {
    vkDeviceWaitIdle(ctx->device);
    vmaInvalidateAllocation(ctx->allocator, shotBuf.alloc, 0, VK_WHOLE_SIZE);
    VkExtent2D e = ctx->swapExtent;
    auto* px = (uint8_t*)shotBuf.mapped;
    bool bgr = ctx->swapFormat == VK_FORMAT_B8G8R8A8_UNORM || ctx->swapFormat == VK_FORMAT_B8G8R8A8_SRGB;
    for (size_t i = 0; i < (size_t)e.width * e.height; i++) {
        if (bgr) std::swap(px[i * 4], px[i * 4 + 2]);
        px[i * 4 + 3] = 255;
    }
    stbi_write_png(shotPendingPath.c_str(), e.width, e.height, 4, px, e.width * 4);
    LOGI("Saved screenshot %s", shotPendingPath.c_str());
    ctx->destroyBuffer(shotBuf);
}

void Renderer::shutdown() {
    if (!ctx || !ctx->device) return;
    VkDevice d = ctx->device;
    vkDeviceWaitIdle(d);
    destroyTargets();
    ctx->destroyImage(shadowMap); ctx->destroyImage(heightTex); ctx->destroyImage(mapTex); ctx->destroyImage(weatherTex);
    for (auto& b : weatherStaging) ctx->destroyBuffer(b);
    if (waterGrid) { ctx->destroyBuffer(waterGrid->vbuf); ctx->destroyBuffer(waterGrid->ibuf); delete waterGrid; }
    for (int i = 0; i < FRAMES_IN_FLIGHT; i++) { ctx->destroyBuffer(ubo[i]); ctx->destroyBuffer(instanceBuf[i]); ctx->destroyBuffer(uiBuf[i]); ctx->destroyBuffer(skinBuf[i]); ctx->destroyBuffer(skinIndexBuf[i]); }
    destroyPipelines();
    vkDestroyDescriptorPool(d, descPool, nullptr);
    vkDestroyDescriptorSetLayout(d, setLayout, nullptr);
    vkDestroySampler(d, linearClamp, nullptr);
    vkDestroySampler(d, shadowSampler, nullptr);
}
