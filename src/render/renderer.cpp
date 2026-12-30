#include "render/renderer.h"
#include <glm/gtc/type_ptr.hpp>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iterator>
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
#include "shaders/water_cut.frag.h"
#include "shaders/post.vert.h"
#include "shaders/tonemap.frag.h"
#include "shaders/tonemap.vert.h"
#include "shaders/ui.vert.h"
#include "shaders/ui.frag.h"
#include "shaders/skin.vert.h"
#include "shaders/skin.frag.h"
#include "shaders/skinshadow.vert.h"
#include "shaders/rain.vert.h"
#include "shaders/rain.frag.h"
#include "shaders/trans.frag.h"
#include "shaders/mesh_solid.frag.h"
#include "shaders/skin_solid.frag.h"
#include "shaders/cloud.frag.h"
#include "shaders/dome.frag.h"
#include "shaders/bloom_pre.frag.h"
#include "shaders/bloom_x.frag.h"
#include "shaders/bloom_y.frag.h"
#ifndef __ANDROID__
#include "shaders/r_mesh.vert.h"
#include "shaders/r_mesh.frag.h"
#include "shaders/r_mesh_solid.frag.h"
#include "shaders/r_skin.vert.h"
#include "shaders/r_skin.frag.h"
#include "shaders/r_skin_solid.frag.h"
#include "shaders/r_sky.frag.h"
#include "shaders/r_water.frag.h"
#include "shaders/r_water_cut.frag.h"
#include "shaders/r_trans.frag.h"
#include "shaders/r_rain.frag.h"
#include "shaders/r_tonemap.frag.h"
#include "shaders/rich_taa.frag.h"
#endif

#ifdef __ANDROID__
constexpr int SKIN_FRAMES = 1;
#else
constexpr int SKIN_FRAMES = 2; // this frame's people and, behind them, their bones of the last one
#endif

struct GlobalsUBO {
    mat4 viewProj, invViewProj, shadowMat[2];
    vec4 camPos, sunDir, sunColor, ambientSky, ambientGround, fogColor, skyZenith, moonDir, headlightPos, headlightDir, params, worldInfo;
    vec4 wind, cloudInfo, strike, weatherInfo;
    vec4 pointLight, pointColor;
    vec4 interiorMin, interiorMax;
    vec4 spotPos, spotDir;
    vec4 weatherInfo2, tunnel, tunnelInfo;
    vec4 localInfo;
    mat4 localMat[TILE_COUNT];
    vec4 lampPos[MAX_LAMP_SHADOWS], lampInfo[MAX_LAMP_SHADOWS];
    vec4 carPos[MAX_CAR_LIGHTS], carDir[MAX_CAR_LIGHTS];
    vec4 glintPos[MAX_GLINTS], glintCol[MAX_GLINTS], shadeInfo, dome, domeWork;
    uint32_t shade[SHADE_CELLS * SHADE_CELLS];
    mat4 reproj, steady; vec4 frame, jitter; // desktops (shaders/rich.glsl)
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

static VkPipelineCache pipeCache = VK_NULL_HANDLE; // what the driver made of the shaders last time, kept in the user folder
static void savePipelines(VkDevice d, size_t had) {
    size_t n = 0;
    if (!pipeCache || vkGetPipelineCacheData(d, pipeCache, &n, nullptr) != VK_SUCCESS || n == had) return;
    std::vector<char> data(n);
    if (vkGetPipelineCacheData(d, pipeCache, &n, data.data()) != VK_SUCCESS) return;
    std::string to = userDataPath("pipelines.bin"), tmp = to + ".new"; // never leaves half a file behind
    { std::ofstream f(tmp, std::ios::binary); f.write(data.data(), (std::streamsize)n); if (!f) return; }
    std::error_code ec; std::filesystem::rename(tmp, to, ec);
}

bool Renderer::init(VkContext* c, const QualitySettings& q) {
    ctx = c; quality = q;
    quality.msaa = std::min(std::max(quality.msaa, 1u), maxMsaa());
    liveScale = quality.autoScale ? std::min(quality.renderScale, 0.7f) : quality.renderScale;
    VkDevice d = ctx->device;

    VkSamplerCreateInfo si{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
    si.magFilter = si.minFilter = VK_FILTER_LINEAR;
    si.addressModeU = si.addressModeV = si.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    si.maxLod = 0;
    vkCreateSampler(d, &si, nullptr, &linearClamp);
    si.addressModeU = si.addressModeV = si.addressModeW = VK_SAMPLER_ADDRESS_MODE_REPEAT;
    vkCreateSampler(d, &si, nullptr, &linearRepeat);
    si.addressModeU = si.addressModeV = si.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    si.compareEnable = VK_TRUE; si.compareOp = VK_COMPARE_OP_LESS_OR_EQUAL;
    si.borderColor = VK_BORDER_COLOR_FLOAT_OPAQUE_WHITE;
    vkCreateSampler(d, &si, nullptr, &shadowSampler);

    VkDescriptorSetLayoutBinding b[14]{};
    b[0] = {0, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 1, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, nullptr};
    for (int i = 1; i < 6; i++) b[i] = {(uint32_t)i, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, nullptr};
    for (int i = 7; i < 14; i++) b[i] = {(uint32_t)i, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, nullptr};
    b[6] = {6, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, VK_SHADER_STAGE_VERTEX_BIT, nullptr};
    VkDescriptorSetLayoutCreateInfo lci{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
    lci.bindingCount = 14; lci.pBindings = b;
    vkCreateDescriptorSetLayout(d, &lci, nullptr, &setLayout);
    VkDescriptorPoolSize ps[3] = {{VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, FRAMES_IN_FLIGHT}, {VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 12 * FRAMES_IN_FLIGHT}, {VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, FRAMES_IN_FLIGHT}};
    VkDescriptorPoolCreateInfo pci{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
    pci.maxSets = FRAMES_IN_FLIGHT; pci.poolSizeCount = 3; pci.pPoolSizes = ps;
    vkCreateDescriptorPool(d, &pci, nullptr, &descPool);
    VkDescriptorSetLayout layouts[FRAMES_IN_FLIGHT];
    for (auto& l : layouts) l = setLayout;
    VkDescriptorSetAllocateInfo ai{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
    ai.descriptorPool = descPool; ai.descriptorSetCount = FRAMES_IN_FLIGHT; ai.pSetLayouts = layouts;
    vkAllocateDescriptorSets(d, &ai, sets);

    for (int i = 0; i < FRAMES_IN_FLIGHT; i++) ubo[i] = ctx->createBuffer(sizeof(GlobalsUBO), VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT, true);
    for (int i = 0; i < FRAMES_IN_FLIGHT; i++) skinBuf[i] = ctx->createBuffer(sizeof(SkinInstance) * MAX_SKINS * SKIN_FRAMES, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, true);

    richInit();
    // Placeholder 1x1 textures until the world provides real ones.
    uint16_t h0 = floatToHalf(-50.f);
    heightTex = ctx->createImage(1, 1, VK_FORMAT_R16_SFLOAT, VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT, VK_IMAGE_ASPECT_COLOR_BIT);
    ctx->uploadImage(heightTex, &h0, 2);
    uint32_t white = 0xffffffff, black = 0;
    nightTex = ctx->createImage(1, 1, VK_FORMAT_R8G8B8A8_UNORM, VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT, VK_IMAGE_ASPECT_COLOR_BIT);
    ctx->uploadImage(nightTex, &black, 4);
    mapTex = ctx->createImage(1, 1, VK_FORMAT_R8G8B8A8_UNORM, VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT, VK_IMAGE_ASPECT_COLOR_BIT);
    ctx->uploadImage(mapTex, &white, 4);
    uint32_t dry = 0;
    weatherTex = ctx->createImage(1, 1, VK_FORMAT_R8G8B8A8_UNORM, VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT, VK_IMAGE_ASPECT_COLOR_BIT);
    ctx->uploadImage(weatherTex, &dry, 4);

    {   // random values for the shaders' noise2()
        std::vector<uint16_t> v(256 * 256);
        Rng rn(77);
        for (auto& x : v) x = floatToHalf(rn.f());
        noiseTex = ctx->createImage(256, 256, VK_FORMAT_R16_SFLOAT, VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT, VK_IMAGE_ASPECT_COLOR_BIT);
        ctx->uploadImage(noiseTex, v.data(), v.size() * 2);
        std::vector<uint8_t> lit(256 * 256, 255);
        cloudTex = ctx->createImage(256, 256, VK_FORMAT_R8_UNORM, VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT, VK_IMAGE_ASPECT_COLOR_BIT);
        ctx->uploadImage(cloudTex, lit.data(), lit.size());
        const uint32_t ds = getenv("BK_DOME") ? atoi(getenv("BK_DOME")) : ctx->gpuProps.deviceType == VK_PHYSICAL_DEVICE_TYPE_CPU ? 320 : 1024; // two of them side by side
        std::vector<uint16_t> none((size_t)ds * 2 * ds * 4, 0);
        domeTex = ctx->createImage(ds * 2, ds, VK_FORMAT_R16G16B16A16_SFLOAT, VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT, VK_IMAGE_ASPECT_COLOR_BIT);
        ctx->uploadImage(domeTex, none.data(), none.size() * 2);
    }
    if (ctx->gpuProps.limits.timestampComputeAndGraphics) {
        VkQueryPoolCreateInfo qi{VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO};
        qi.queryType = VK_QUERY_TYPE_TIMESTAMP; qi.queryCount = 4 * FRAMES_IN_FLIGHT;
        vkCreateQueryPool(d, &qi, nullptr, &queries);
    }

    shadowMap = ctx->createImage(quality.shadowSize * 2, quality.shadowSize, ctx->shadowFormat,
                                 VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT, VK_IMAGE_ASPECT_DEPTH_BIT);
    createLocalMap();
    std::vector<char> old;
    { std::ifstream f(userDataPath("pipelines.bin"), std::ios::binary); if (f) old.assign(std::istreambuf_iterator<char>(f), {}); }
    VkPipelineCacheCreateInfo keep{VK_STRUCTURE_TYPE_PIPELINE_CACHE_CREATE_INFO};
    keep.initialDataSize = old.size(); keep.pInitialData = old.data(); // the driver ignores data from another driver or card
    if (vkCreatePipelineCache(d, &keep, nullptr, &pipeCache) != VK_SUCCESS) {
        keep.initialDataSize = 0;
        if (vkCreatePipelineCache(d, &keep, nullptr, &pipeCache) != VK_SUCCESS) pipeCache = VK_NULL_HANDLE;
    }
    auto began = std::chrono::steady_clock::now();
    if (!createPipelines()) return false;
    LOGI("Pipelines ready in %.0f ms (%zu bytes kept from before)", std::chrono::duration<float, std::milli>(std::chrono::steady_clock::now() - began).count(), old.size());
    savePipelines(d, old.size());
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
    std::vector<VkFormat> also; // more colour outputs after the first
    bool alsoAdds = false;      // those are added up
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
    std::vector<VkPipelineColorBlendAttachmentState> cbAll{cb}; std::vector<VkFormat> formats{p.color};
    for (VkFormat f : p.also) {
        VkPipelineColorBlendAttachmentState a{}; a.colorWriteMask = 0xf;
        if (p.alsoAdds) { a.blendEnable = VK_TRUE; a.srcColorBlendFactor = a.dstColorBlendFactor = a.srcAlphaBlendFactor = a.dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE; a.colorBlendOp = a.alphaBlendOp = VK_BLEND_OP_ADD; }
        cbAll.push_back(a); formats.push_back(f);
    }
    cbs.attachmentCount = p.color ? (uint32_t)cbAll.size() : 0; cbs.pAttachments = cbAll.data();
    VkDynamicState dyn[] = {VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR, VK_DYNAMIC_STATE_DEPTH_BIAS};
    VkPipelineDynamicStateCreateInfo dys{VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO};
    dys.dynamicStateCount = p.depthBias ? 3 : 2; dys.pDynamicStates = dyn;
    VkPipelineRenderingCreateInfo rci{VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO};
    rci.colorAttachmentCount = p.color ? (uint32_t)formats.size() : 0; rci.pColorAttachmentFormats = formats.data();
    rci.depthAttachmentFormat = p.depth;
    VkGraphicsPipelineCreateInfo gi{VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO};
    gi.pNext = &rci;
    gi.stageCount = (uint32_t)stages.size(); gi.pStages = stages.data();
    gi.pVertexInputState = &vi; gi.pInputAssemblyState = &ia; gi.pViewportState = &vp;
    gi.pRasterizationState = &rs; gi.pMultisampleState = &ms; gi.pDepthStencilState = &ds;
    gi.pColorBlendState = &cbs; gi.pDynamicState = &dys; gi.layout = p.layout;
    VkPipeline pipe = VK_NULL_HANDLE;
    if (vkCreateGraphicsPipelines(d, pipeCache, 1, &gi, nullptr, &pipe) != VK_SUCCESS) LOGE("Pipeline creation failed");
    return pipe;
}

bool Renderer::createPipelines() {
    rich = wantRich(quality); richMirror = rich && (quality.ssr > 0 || quality.rtReflections);
    VkDevice d = ctx->device;
    auto layout = [&](uint32_t pushSize, VkShaderStageFlags stages, bool withSet) {
        VkPushConstantRange pr{stages, 0, pushSize};
        VkPipelineLayoutCreateInfo li{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
        li.setLayoutCount = withSet ? 1 : 0; li.pSetLayouts = &setLayout;
        li.pushConstantRangeCount = pushSize ? 1 : 0; li.pPushConstantRanges = &pr;
        VkPipelineLayout l; vkCreatePipelineLayout(d, &li, nullptr, &l); return l;
    };
    meshLayout = layout(0, 0, true);
    shadowLayout = layout(64, VK_SHADER_STAGE_VERTEX_BIT, true);
    skinShadowLayout = layout(64, VK_SHADER_STAGE_VERTEX_BIT, true);
    waterLayout = layout(16, VK_SHADER_STAGE_VERTEX_BIT, true);
    postLayout = layout(80, VK_SHADER_STAGE_FRAGMENT_BIT | VK_SHADER_STAGE_VERTEX_BIT, true);
    uiLayout = layout(48, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, true);
    rainLayout = layout(32, VK_SHADER_STAGE_VERTEX_BIT, true);

#define SHADER(name) ctx->createShader(spv_##name, sizeof(spv_##name))
    VkShaderModule meshV = SHADER(mesh_vert), meshF = SHADER(mesh_frag), shadowV = SHADER(shadow_vert);
    VkShaderModule skyV = SHADER(sky_vert), skyF = SHADER(sky_frag), waterV = SHADER(water_vert), waterF = SHADER(water_frag), waterCF = SHADER(water_cut_frag);
    VkShaderModule postV = SHADER(post_vert), toneF = SHADER(tonemap_frag), toneV = SHADER(tonemap_vert), uiV = SHADER(ui_vert), uiF = SHADER(ui_frag);
    VkShaderModule rainV = SHADER(rain_vert), rainF = SHADER(rain_frag), transF = SHADER(trans_frag);
    VkShaderModule skinV = SHADER(skin_vert), skinF = SHADER(skin_frag), skinSV = SHADER(skinshadow_vert);
    VkShaderModule meshSF = SHADER(mesh_solid_frag), skinSF = SHADER(skin_solid_frag), cloudF = SHADER(cloud_frag), domeF = SHADER(dome_frag), bloomPF = SHADER(bloom_pre_frag), bloomXF = SHADER(bloom_x_frag), bloomYF = SHADER(bloom_y_frag);
#ifndef __ANDROID__
    if (rich) {
        for (auto m : {meshV, meshF, meshSF, skinV, skinF, skinSF, skyF, waterF, waterCF, transF, rainF, toneF}) vkDestroyShaderModule(d, m, nullptr);
        meshV = SHADER(mesh_vert_r); meshF = SHADER(mesh_frag_r); meshSF = SHADER(mesh_solid_frag_r); skinV = SHADER(skin_vert_r); skinF = SHADER(skin_frag_r); skinSF = SHADER(skin_solid_frag_r);
        skyF = SHADER(sky_frag_r); waterF = SHADER(water_frag_r); waterCF = SHADER(water_cut_frag_r); transF = SHADER(trans_frag_r); rainF = SHADER(rain_frag_r); toneF = SHADER(tonemap_frag_r);
    }
#endif
    // beside the colour: motion, direction and roughness, reflections; things you can see through only say how fresh the picture is there
    const std::vector<VkFormat> also = !rich ? std::vector<VkFormat>{} : richMirror ? std::vector<VkFormat>{VK_FORMAT_R16G16_SFLOAT, VK_FORMAT_A2B10G10R10_UNORM_PACK32, VK_FORMAT_R16G16B16A16_SFLOAT} : std::vector<VkFormat>{VK_FORMAT_R16G16_SFLOAT, VK_FORMAT_A2B10G10R10_UNORM_PACK32};
    const std::vector<VkFormat> alsoTrans = rich ? std::vector<VkFormat>{VK_FORMAT_R8_UNORM} : std::vector<VkFormat>{};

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

    const auto shadowBind = meshBind; const auto shadowAttr = meshAttr;
    if (rich) { // where each thing was in the last frame
        meshBind.push_back({2, 48, VK_VERTEX_INPUT_RATE_INSTANCE});
        for (uint32_t i = 0; i < 3; i++) meshAttr.push_back({10 + i, 2, VK_FORMAT_R32G32B32A32_SFLOAT, i * 16});
    }
    PipeDesc p; p.also = also;
    p.vs = meshV; p.fs = meshF; p.bindings = meshBind; p.attrs = meshAttr;
    p.cull = VK_CULL_MODE_BACK_BIT; p.depthTest = p.depthWrite = true;
    const VkSampleCountFlagBits sceneSamples = (VkSampleCountFlagBits)quality.msaa;
    p.color = ctx->hdrFormat; p.depth = ctx->depthFormat; p.layout = meshLayout; p.samples = sceneSamples;
    meshPipe = buildPipeline(d, p);
    { PipeDesc q = p; q.fs = meshSF; meshSolidPipe = buildPipeline(d, q); }
    {
        PipeDesc t = p;
        t.fs = transF; t.also = alsoTrans; t.alsoAdds = true; t.cull = VK_CULL_MODE_NONE; t.depthWrite = false; t.blend = t.premul = true;
        transPipe = buildPipeline(d, t);
    }

    PipeDesc s;
    s.vs = shadowV; s.bindings = shadowBind;
    s.attrs = {shadowAttr[0], shadowAttr[4], shadowAttr[5], shadowAttr[6], shadowAttr[7]};
    s.depthTest = s.depthWrite = true; s.depthOp = VK_COMPARE_OP_LESS_OR_EQUAL; s.depthBias = true;
    VkPhysicalDeviceFeatures f; vkGetPhysicalDeviceFeatures(ctx->gpu, &f);
    s.depthClamp = f.depthClamp; // pancaking keeps casters behind the near plane
    s.depth = ctx->shadowFormat; s.layout = shadowLayout;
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
        { PipeDesc q = k; q.fs = skinSF; skinSolidPipe = buildPipeline(d, q); }
        PipeDesc ks = s;
        ks.vs = skinSV; ks.layout = skinShadowLayout; ks.bindings = k.bindings;
        ks.attrs = {k.attrs[0], k.attrs[3], k.attrs[4], k.attrs[6]};
        skinShadowPipe = buildPipeline(d, ks);
    }

    PipeDesc sk; sk.also = also;
    sk.vs = skyV; sk.fs = skyF; sk.depthTest = true; sk.depthWrite = false; sk.depthOp = VK_COMPARE_OP_GREATER_OR_EQUAL;
    sk.color = ctx->hdrFormat; sk.depth = ctx->depthFormat; sk.layout = meshLayout; sk.samples = sceneSamples;
    skyPipe = buildPipeline(d, sk);

    PipeDesc w; w.also = also;
    w.vs = waterV; w.fs = waterF;
    w.bindings = {{0, 8, VK_VERTEX_INPUT_RATE_VERTEX}};
    w.attrs = {{0, 0, VK_FORMAT_R32G32_SFLOAT, 0}};
    w.cull = VK_CULL_MODE_NONE; w.depthTest = w.depthWrite = true;
    w.color = ctx->hdrFormat; w.depth = ctx->depthFormat; w.layout = waterLayout; w.samples = sceneSamples;
    waterPipe = buildPipeline(d, w);
    w.fs = waterCF; waterCutPipe = buildPipeline(d, w);

    pipeSwapFormat = ctx->swapFormat;
    PipeDesc t;
    t.vs = toneV; t.fs = toneF; t.color = ctx->swapFormat; t.layout = postLayout;
    tonemapPipe = buildPipeline(d, t);
    t.vs = postV; t.color = ctx->hdrFormat; // off-screen passes are never turned
    t.fs = bloomPF; bloomPrePipe = buildPipeline(d, t);
    t.fs = bloomXF; bloomXPipe = buildPipeline(d, t);
    t.fs = bloomYF; bloomYPipe = buildPipeline(d, t);
    t.fs = cloudF; t.color = VK_FORMAT_R8_UNORM; cloudPipe = buildPipeline(d, t);
    t.fs = domeF; t.color = VK_FORMAT_R16G16B16A16_SFLOAT; domePipe = buildPipeline(d, t);

    PipeDesc u;
    u.vs = uiV; u.fs = uiF; u.blend = true; u.color = ctx->swapFormat; u.layout = uiLayout;
    u.bindings = {{0, sizeof(UIVertex), VK_VERTEX_INPUT_RATE_VERTEX}};
    u.attrs = {{0, 0, VK_FORMAT_R32G32_SFLOAT, offsetof(UIVertex, x)},
               {1, 0, VK_FORMAT_R32G32_SFLOAT, offsetof(UIVertex, u)},
               {2, 0, VK_FORMAT_R32G32_SFLOAT, offsetof(UIVertex, tu)},
               {3, 0, VK_FORMAT_R8G8B8A8_UNORM, offsetof(UIVertex, col)},
               {4, 0, VK_FORMAT_R8G8B8A8_UINT, offsetof(UIVertex, mode)}};
    uiPipe = buildPipeline(d, u);

    PipeDesc rn; rn.also = alsoTrans; rn.alsoAdds = true;
    rn.vs = rainV; rn.fs = rainF; rn.blend = true; rn.depthTest = true; rn.depthWrite = false;
    rn.color = ctx->hdrFormat; rn.depth = ctx->depthFormat; rn.layout = rainLayout; rn.samples = sceneSamples;
    rainPipe = buildPipeline(d, rn);

#ifndef __ANDROID__
    if (rich) {
        VkDescriptorSetLayout two[2] = {setLayout, richSetLayout};
        VkPushConstantRange pr{VK_SHADER_STAGE_FRAGMENT_BIT | VK_SHADER_STAGE_VERTEX_BIT, 0, 80};
        VkPipelineLayoutCreateInfo li{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
        li.setLayoutCount = 2; li.pSetLayouts = two; li.pushConstantRangeCount = 1; li.pPushConstantRanges = &pr;
        vkCreatePipelineLayout(d, &li, nullptr, &richLayout);
        PipeDesc a; a.vs = postV; a.layout = richLayout;
        VkShaderModule f = SHADER(rich_taa_frag); a.fs = f; a.color = VK_FORMAT_R16G16B16A16_SFLOAT; taaPipe = buildPipeline(d, a); vkDestroyShaderModule(d, f, nullptr);
    }
#endif
#undef SHADER
    for (auto m : {meshV, meshF, shadowV, skyV, skyF, waterV, waterF, waterCF, postV, toneV, toneF, uiV, uiF, rainV, rainF, transF, skinV, skinF, skinSV, meshSF, skinSF, cloudF, domeF, bloomPF, bloomXF, bloomYF}) vkDestroyShaderModule(d, m, nullptr);
    return meshPipe && skinPipe && skinShadowPipe && shadowPipe && skyPipe && waterPipe && waterCutPipe && tonemapPipe && uiPipe && rainPipe && transPipe && meshSolidPipe && skinSolidPipe && cloudPipe && domePipe && bloomPrePipe && bloomXPipe && bloomYPipe;
}

bool Renderer::createTargets() {
    uint32_t w = std::max(1u, (uint32_t)(ctx->swapExtent.width * quality.renderScale));
    uint32_t h = std::max(1u, (uint32_t)(ctx->swapExtent.height * quality.renderScale));
    const VkImageUsageFlags both = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;
    hdr = ctx->createImage(w, h, ctx->hdrFormat, both, VK_IMAGE_ASPECT_COLOR_BIT);
    uint32_t pw = w, ph = h; // the picture the last passes start from
    if (rich) {
        motion = ctx->createImage(w, h, VK_FORMAT_R16G16_SFLOAT, both, VK_IMAGE_ASPECT_COLOR_BIT);
        surface = ctx->createImage(w, h, VK_FORMAT_A2B10G10R10_UNORM_PACK32, both, VK_IMAGE_ASPECT_COLOR_BIT);
        fresh = ctx->createImage(w, h, VK_FORMAT_R8_UNORM, both, VK_IMAGE_ASPECT_COLOR_BIT);
        if (richMirror) mirror = ctx->createImage(w, h, VK_FORMAT_R16G16B16A16_SFLOAT, both, VK_IMAGE_ASPECT_COLOR_BIT);
        if (quality.taa) { pw = std::max(w, ctx->swapExtent.width); ph = std::max(h, ctx->swapExtent.height); for (auto& i : history) i = ctx->createImage(pw, ph, VK_FORMAT_R16G16B16A16_SFLOAT, both, VK_IMAGE_ASPECT_COLOR_BIT); }
        ctx->immediateSubmit([&](VkCommandBuffer cb) { for (auto& i : history) if (i.img)
            VkContext::imageBarrier(cb, i.img, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_PIPELINE_STAGE_2_NONE, 0, VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, VK_ACCESS_2_SHADER_READ_BIT); });
        historyValid = false;
    }
    VkSampleCountFlagBits ss = (VkSampleCountFlagBits)quality.msaa;
    depth = ctx->createImage(w, h, ctx->depthFormat, VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | (rich ? VK_IMAGE_USAGE_SAMPLED_BIT : 0), VK_IMAGE_ASPECT_DEPTH_BIT, ss);
    if (quality.msaa > 1)
        hdrMsaa = ctx->createImage(w, h, ctx->hdrFormat, VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSIENT_ATTACHMENT_BIT, VK_IMAGE_ASPECT_COLOR_BIT, ss);
    for (auto& b : bloomTex) b = ctx->createImage((pw + 3) / 4, (ph + 3) / 4, ctx->hdrFormat, VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT, VK_IMAGE_ASPECT_COLOR_BIT);
    updateDescriptors();
    return hdr.img && depth.img && bloomTex[0].img && bloomTex[1].img;
}

void Renderer::destroyTargets() {
    ctx->destroyImage(hdr);
    ctx->destroyImage(motion); ctx->destroyImage(surface); ctx->destroyImage(fresh); ctx->destroyImage(mirror);
    for (auto& i : history) ctx->destroyImage(i);
    ctx->destroyImage(hdrMsaa);
    for (auto& b : bloomTex) ctx->destroyImage(b);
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
    for (auto p : {meshPipe, skinPipe, skinShadowPipe, shadowPipe, skyPipe, waterPipe, waterCutPipe, tonemapPipe, uiPipe, rainPipe, transPipe, meshSolidPipe, skinSolidPipe, cloudPipe, domePipe, bloomPrePipe, bloomXPipe, bloomYPipe}) if (p) vkDestroyPipeline(d, p, nullptr);
    if (taaPipe) { vkDestroyPipeline(d, taaPipe, nullptr); taaPipe = VK_NULL_HANDLE; }
    if (richLayout) { vkDestroyPipelineLayout(d, richLayout, nullptr); richLayout = VK_NULL_HANDLE; }
    for (auto l : {meshLayout, shadowLayout, skinShadowLayout, waterLayout, postLayout, uiLayout, rainLayout}) if (l) vkDestroyPipelineLayout(d, l, nullptr);
    meshPipe = skinPipe = skinShadowPipe = shadowPipe = skyPipe = waterPipe = waterCutPipe = tonemapPipe = uiPipe = rainPipe = transPipe = meshSolidPipe = skinSolidPipe = cloudPipe = domePipe = bloomPrePipe = bloomXPipe = bloomYPipe = VK_NULL_HANDLE;
    meshLayout = shadowLayout = skinShadowLayout = waterLayout = postLayout = uiLayout = rainLayout = VK_NULL_HANDLE;
}

void Renderer::applyQuality(const QualitySettings& nq) {
    QualitySettings q = nq;
    q.msaa = std::min(std::max(q.msaa, 1u), maxMsaa());
    if (q.msaa != 1 && q.msaa != 2 && q.msaa != 4 && q.msaa != 8) q.msaa = 1;
    const auto& lim = ctx->gpuProps.limits;
    if (q.msaa == 2 && !(lim.framebufferColorSampleCounts & lim.framebufferDepthSampleCounts & VK_SAMPLE_COUNT_2_BIT)) q.msaa = maxMsaa() >= 4 ? 4 : 1; // a few drivers skip 2x
    bool newShadow = q.shadowSize != quality.shadowSize || q.localShadow != quality.localShadow;
    if (q.msaa > 1) q.taa = false;
    bool newMsaa = q.msaa != quality.msaa || q.taa != quality.taa || wantRich(q) != rich || (wantRich(q) && (q.ssr > 0 || q.rtReflections)) != richMirror;
    if (newShadow || newMsaa) vkDeviceWaitIdle(ctx->device);
    quality = q;
    if (!quality.autoScale) liveScale = quality.renderScale;
    for (auto& c : cascades) c.valid = false;
    if (newShadow) {
        ctx->destroyImage(localMap); createLocalMap();
        ctx->destroyImage(shadowMap);
        shadowMap = ctx->createImage(quality.shadowSize * 2, quality.shadowSize, ctx->shadowFormat,
                                     VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT, VK_IMAGE_ASPECT_DEPTH_BIT);
        shadowInitialized = false;
        for (auto& c : cascades) c.valid = false;
        updateDescriptors();
    }
    if (newMsaa) {
        destroyPipelines();
        createPipelines();
        destroyTargets();
        createTargets();
    }
    LOGI("Quality: scale %.2f, msaa %ux, fxaa %d, taa %d, ssr %d, gi %d, shadows %u/%.0f m, view %.0f m", quality.renderScale, quality.msaa, (int)quality.fxaa, (int)(rich && quality.taa), rich ? quality.ssr : 0, rich ? quality.gi : 0,
         quality.shadowSize, quality.shadowDistance, quality.viewDistance);
}

void Renderer::createLocalMap() {
    uint32_t s = std::max(quality.localShadow, 16u);
    localMap = ctx->createImage(s * 4, s * 3, ctx->shadowFormat, VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT, VK_IMAGE_ASPECT_DEPTH_BIT);
    localInitialized = false;
}

void Renderer::updateDescriptors() {
    for (int i = 0; i < FRAMES_IN_FLIGHT; i++) {
        VkDescriptorBufferInfo bi{ubo[i].buf, 0, sizeof(GlobalsUBO)};
        VkDescriptorImageInfo ii[12] = {
            {shadowSampler, shadowMap.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL},
            {linearClamp, heightTex.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL},
            {linearClamp, history[i].view ? history[i].view : hdr.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL},
            {linearClamp, mapTex.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL},
            {linearClamp, weatherTex.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL},
            {linearRepeat, noiseTex.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL},
            {linearClamp, cloudTex.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL},
            {linearClamp, bloomTex[0].view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL},
            {linearClamp, bloomTex[1].view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL},
            {linearClamp, nightTex.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL},
            {shadowSampler, localMap.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL},
            {linearClamp, domeTex.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL}};
        VkDescriptorBufferInfo si{skinBuf[i].buf, 0, VK_WHOLE_SIZE};
        VkWriteDescriptorSet w[14]{};
        for (int k = 0; k < 14; k++) {
            w[k].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
            w[k].dstSet = sets[i]; w[k].dstBinding = k; w[k].descriptorCount = 1;
            w[k].descriptorType = k == 0 ? VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER : k == 6 ? VK_DESCRIPTOR_TYPE_STORAGE_BUFFER : VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
            if (k == 0) w[k].pBufferInfo = &bi; else if (k == 6) w[k].pBufferInfo = &si; else w[k].pImageInfo = &ii[k > 6 ? k - 2 : k - 1];
        }
        vkUpdateDescriptorSets(ctx->device, 14, w, 0, nullptr);
    }
    richDescriptors();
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
    // City blocks come 200 m at a time. Sorted into squares, only the squares that are in view, or that the sharp shadows reach, are drawn.
    std::vector<uint32_t> sorted;
    if (glm::length(mb.bmax - mb.bmin) * 0.5f > 60.f && mb.idx.size() >= 3 * 600) {
        auto at = [&](size_t i) { return glm::make_vec3(mb.verts[mb.idx[i]].pos); };
        const float cell = 40.f; const int nx = std::max(1, (int)std::ceil((mb.bmax.x - mb.bmin.x) / cell)), nz = std::max(1, (int)std::ceil((mb.bmax.z - mb.bmin.z) / cell));
        struct Tri { int cell; uint32_t at; }; std::vector<Tri> tris(mb.idx.size() / 3);
        for (size_t t = 0; t < tris.size(); t++) {
            vec3 c = (at(t * 3) + at(t * 3 + 1) + at(t * 3 + 2)) / 3.f - mb.bmin;
            tris[t] = {std::clamp((int)(c.z / cell), 0, nz - 1) * nx + std::clamp((int)(c.x / cell), 0, nx - 1), (uint32_t)t * 3};
        }
        std::stable_sort(tris.begin(), tris.end(), [](const Tri& a, const Tri& b) { return a.cell < b.cell; });
        sorted.reserve(mb.idx.size());
        for (size_t t = 0; t < tris.size();) {
            const uint32_t first = (uint32_t)sorted.size(); vec3 lo(1e9f), hi(-1e9f); const int in = tris[t].cell;
            for (; t < tris.size() && tris[t].cell == in; t++) for (int k = 0; k < 3; k++) { const uint32_t i = mb.idx[tris[t].at + k]; sorted.push_back(i); const vec3 q = glm::make_vec3(mb.verts[i].pos); lo = glm::min(lo, q); hi = glm::max(hi, q); }
            m->parts.push_back({first, (uint32_t)sorted.size() - first, (lo + hi) * 0.5f, glm::length(hi - lo) * 0.5f});
        }
    }
    const std::vector<uint32_t>& idx = sorted.empty() ? mb.idx : sorted;
    m->vbuf = ctx->createStaticBuffer(mb.verts.data(), mb.verts.size() * sizeof(Vertex), VK_BUFFER_USAGE_VERTEX_BUFFER_BIT);
    m->ibuf = ctx->createStaticBuffer(idx.data(), idx.size() * 4, VK_BUFFER_USAGE_INDEX_BUFFER_BIT);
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
    ctx->deferDestroy(m->vbuf);
    if (!m->sharedIndices) ctx->deferDestroy(m->ibuf);
    delete m;
}

GpuMesh* Renderer::shareMesh(const GpuMesh* o) {
    auto* m = new GpuMesh(*o);
    m->vbuf = {}; m->sharedIndices = true;
    return m;
}

void Renderer::updateVertices(GpuMesh* m, const std::vector<Vertex>& v) {
    Buffer b = ctx->createBuffer(v.size() * sizeof(Vertex), VK_BUFFER_USAGE_VERTEX_BUFFER_BIT, true);
    if (!b.buf) return;
    memcpy(b.mapped, v.data(), v.size() * sizeof(Vertex));
    vmaFlushAllocation(ctx->allocator, b.alloc, 0, VK_WHOLE_SIZE);
    ctx->deferDestroy(m->vbuf);
    m->vbuf = b;
}

void Renderer::setHeightmap(const std::vector<uint16_t>& h, uint32_t n, float origin, float size, float wl) {
    vkDeviceWaitIdle(ctx->device);
    ctx->destroyImage(heightTex);
    heightTex = ctx->createImage(n, n, VK_FORMAT_R16_SFLOAT, VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT, VK_IMAGE_ASPECT_COLOR_BIT);
    ctx->uploadImage(heightTex, h.data(), h.size() * 2);
    heightOrigin = origin; heightSize = size; waterLevel = wl;
    updateDescriptors();
}

void Renderer::setNightLight(const std::vector<uint32_t>& rgba, uint32_t n) {
    vkDeviceWaitIdle(ctx->device);
    ctx->destroyImage(nightTex);
    nightTex = ctx->createImage(n, n, VK_FORMAT_R8G8B8A8_UNORM, VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT, VK_IMAGE_ASPECT_COLOR_BIT);
    ctx->uploadImage(nightTex, rgba.data(), rgba.size() * 4);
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
    mapRain = 0;
    for (size_t i = 1; i < weatherPixels.size(); i += 4) mapRain = std::max(mapRain, weatherPixels[i] / 255.f);
    weatherDirty = true;
}

void Renderer::drawTrans(GpuMesh* mesh, const InstanceData& inst) {
    if (mesh) transItems.push_back({mesh, inst, false});
}

void Renderer::draw(GpuMesh* mesh, const InstanceData& inst, bool castShadow, int fade, float key) {
    if (!mesh) return;
    items.push_back({mesh, inst, castShadow, (int8_t)fade, true, key});
    if (moverKey && rich) {
        int nth = 0; for (size_t i = moved.size(); i-- > 0 && moved[i].key == moverKey;) nth += moved[i].mesh == mesh;
        items.back().moved = (int)moved.size(); moved.push_back({moverKey, mesh, nth, {{inst.row0, inst.row1, inst.row2}}});
    }
}

void Renderer::drawShadow(GpuMesh* mesh, const InstanceData& inst) {
    if (mesh) items.push_back({mesh, inst, true, 0, false, 0.f});
}

// How long the GPU took over a frame that has finished (beginFrame waited for it).
void Renderer::readTimers() {
    int fi = ctx->frameIndex;
    if (!queries || !queryUsed[fi]) return;
    uint64_t t[4];
    if (vkGetQueryPoolResults(ctx->device, queries, fi * 4, 4, sizeof(t), t, 8, VK_QUERY_RESULT_64_BIT) != VK_SUCCESS) return;
    double k = ctx->gpuProps.limits.timestampPeriod * 1e-6;
    if (t[3] < t[0] || (t[3] - t[0]) * k > 5000) return;
    g_prof.gpuShadow = (float)((t[1] - t[0]) * k); g_prof.gpuWorld = (float)((t[2] - t[1]) * k); g_prof.gpuPost = (float)((t[3] - t[2]) * k);
    g_prof.gpu = (float)((t[3] - t[0]) * k);
}

// Automatic render scale: about twice a second, move toward the scale whose GPU time meets the target.
void Renderer::updateScale() {
    const bool hold = !quality.autoScale && quality.holdMs > 0;
    if (!quality.autoScale && !hold) { liveScale = quality.renderScale; return; }
    float ms = g_prof.gpu > 0 ? g_prof.gpu : g_prof.frame;
    if (ms <= 0) return;
    scaleGpu += ms; scaleFrame += g_prof.frame; scaleFrames++; scaleTimer += g_prof.frame;
    if (scaleTimer < 450.f || scaleFrames < 8) return;
    const float avg = (float)(scaleGpu / scaleFrames), shown = (float)(scaleFrame / scaleFrames);
    const float target = hold ? quality.holdMs * 0.94f : quality.autoTargetMs, least = hold ? quality.renderScale * 0.75f : 0.5f;
    scaleGpu = scaleFrame = 0; scaleFrames = 0; scaleTimer = 0;
    if (hold && avg > target && shown < quality.holdMs * 1.03f) return; // a GPU that slows its clock and still keeps up is fine
    if (avg > target || avg < target * 0.80f) { // about 3/4 of the time goes with the pixel count
        float want = liveScale * std::sqrt(clampf(1.f + (target * 0.92f / avg - 1.f) * 1.25f, 0.3f, 1.6f));
        want = clampf(want, liveScale - 0.12f, liveScale + 0.05f);
        const float was = liveScale;
        liveScale = clampf(std::round(want * 40.f) / 40.f, least, quality.renderScale);
        if (hold && liveScale != was) LOGI("Render scale %.0f%% to hold 60 (GPU %.1f ms, frame %.1f ms)", liveScale * 100, avg, shown);
    }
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
    if (!ok) { moved.clear(); items.clear(); transItems.clear(); skins.clear(); skinBounds.clear(); skinItems.clear(); skinShadowItems.clear(); uiVerts.clear(); return false; }

    readTimers();
    updateScale();
    frameNo++;
    // Turning HDR on or off changes the format of the screen's images and, on a PC, how finely the scene is kept.
    const VkFormat scene = ctx->output != VkContext::Output::Sdr && quality.fineSky ? VK_FORMAT_R16G16B16A16_SFLOAT : ctx->smallHdrFormat;
    if (pipeSwapFormat != ctx->swapFormat || scene != ctx->hdrFormat) {
        vkDeviceWaitIdle(ctx->device);
        ctx->hdrFormat = scene;
        destroyPipelines(); createPipelines();
        destroyTargets(); createTargets();
    }
    // Render targets follow the swapchain size. With an automatic scale they are made for the largest one and used in part.
    uint32_t wantW = std::max(1u, (uint32_t)(ctx->swapExtent.width * quality.renderScale));
    uint32_t wantH = std::max(1u, (uint32_t)(ctx->swapExtent.height * quality.renderScale));
    if (hdr.w != wantW || hdr.h != wantH || (quality.msaa > 1) != (hdrMsaa.img != VK_NULL_HANDLE)) {
        vkDeviceWaitIdle(ctx->device);
        destroyTargets(); createTargets();
    }

    int fi = ctx->frameIndex;
    VkExtent2D ext{hdr.w, hdr.h};
    if (quality.autoScale || quality.holdMs > 0) ext = {std::clamp((uint32_t)(ctx->swapExtent.width * liveScale), 1u, hdr.w), std::clamp((uint32_t)(ctx->swapExtent.height * liveScale), 1u, hdr.h)};
    vec4 hdrArea((float)ext.width / hdr.w, (float)ext.height / hdr.h, (ext.width - 0.5f) / hdr.w, (ext.height - 0.5f) / hdr.h);
    float aspect = (float)ext.width / ext.height;
    mat4 view = glm::lookAt(vec3(0), cam.forward, cam.up);
    mat4 proj = reversedInfinitePerspective(cam.fovY, aspect, cam.nearZ);
    const mat4 steady = proj * view; // for everything that asks where something is in the picture
    vec2 jitter(0); // in the picture's own pixels
    if (rich && quality.taa) {
        auto halton = [](uint32_t i, uint32_t b) { float f = 1, r = 0; while (i) { f /= b; r += f * (i % b); i /= b; } return r; };
        const float up = std::max(1.f, (float)ctx->swapExtent.width / ext.width); const uint32_t n = std::min(64u, (uint32_t)std::ceil(8.f * up * up));
        const uint32_t i = (uint32_t)(frameNo % n) + 1; jitter = vec2(halton(i, 2), halton(i, 3)) - 0.5f;
        proj[2][0] -= jitter.x * 2.f / ext.width; proj[2][1] -= jitter.y * 2.f / ext.height;
    }
    mat4 vp = proj * view;
    lastViewProj = steady;
    if (rich) matchMovers(cam.pos);

    // ---- Shadow cascades (stable: snapped to texels in world space) ----
    // By night the same map is drawn from the moon.
    const bool moon = L.sunVisible <= 0.f, moonUp = moon && L.moonDir.y > 0.05f && L.night > 0.f;
    if (moon != wasMoon) { cascades[0].valid = cascades[1].valid = false; wasMoon = moon; }
    vec3 Ld = glm::normalize(!moon ? L.sunDir : moonUp ? L.moonDir : vec3(0.3f, 1, 0.2f));
    if (Ld.y < 0.15f) Ld = glm::normalize(vec3(Ld.x, 0.15f, Ld.z));
    vec3 lUp = std::fabs(Ld.y) > 0.99f ? vec3(1, 0, 0) : vec3(0, 1, 0);
    vec3 lRight = glm::normalize(glm::cross(lUp, Ld));
    vec3 lUp2 = glm::cross(Ld, lRight);
    mat4 shadowSample[2];
    bool redraw[2];
    vec3 cascadeRel[2]; // middle of each cascade, relative to the camera
    float radii[2] = {quality.cascade0, quality.shadowDistance};
    vec3 shadowAhead = cam.forward;
    if (static const char* e = getenv("BK_SHADOWTURN"); e) shadowAhead = glm::angleAxis((float)atof(e) * PI / 180.f, vec3(0, 1, 0)) * shadowAhead; // debug: the shadows of a camera turned this far, seen from this one: the picture should not change
    if (static const char* e = getenv("BK_SHADOWSPIN"); e) shadowAhead = glm::angleAxis((float)(atof(e) * frameNo) * PI / 180.f, vec3(0, 1, 0)) * shadowAhead; // debug: the same, turning by so much every frame
    for (int c = 0; c < 2; c++) {
        float r = radii[c];
        dvec3 centerW = cam.pos + dvec3(shadowAhead * (r * 0.55f));
        float texel = 2.f * r / quality.shadowSize;
        // Whole texels from where the picture was last. Counted from the corner of the map instead, a kilometre and more away,
        // the slightest turn of the sun would slide the whole grid along and set every edge boiling.
        dvec3 step = centerW - cascades[c].mid;
        double cx = std::round(glm::dot(step, dvec3(lRight)) / texel) * texel, cy = std::round(glm::dot(step, dvec3(lUp2)) / texel) * texel;
        dvec3 snapped = cascades[c].mid + dvec3(lRight) * cx + dvec3(lUp2) * cy + dvec3(Ld) * glm::dot(step, dvec3(Ld));
        vec3 rel = vec3(snapped - cam.pos);
        float depthRange = 600.f;
        mat4 lv = glm::lookAt(rel + Ld * depthRange * 0.5f, rel, lUp2);
        mat4 lp = glm::ortho(-r, r, -r, r, 0.f, depthRange);
        redraw[c] = (!moon || moonUp) && quality.shadowDistance > 0.f;
        redraw[c] = redraw[c] && (c == 0 || quality.farShadowEvery <= 1 || !cascades[c].valid || frameNo % quality.farShadowEvery == 0);
        cascadeRel[c] = rel;
        if (redraw[c]) { cascades[c].vp = lp * lv; cascades[c].cam = cam.pos; cascades[c].mid = snapped; cascades[c].valid = true; }
        mat4 bias(1.f);
        bias[0][0] = 0.5f; bias[1][1] = 0.5f; bias[3][0] = 0.5f; bias[3][1] = 0.5f;
        // a cascade kept from an earlier frame was drawn relative to where the camera was then
        shadowSample[c] = bias * cascades[c].vp * glm::translate(mat4(1.f), vec3(cam.pos - cascades[c].cam));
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
    u.moonDir = vec4(L.moonDir, L.moonIntensity * (1.f - 0.85f * saturate(L.clouds))); // no crisp shadows out of an overcast sky
    u.headlightPos = vec4(head.relPos, head.on ? head.power : 0.f);
    u.headlightDir = vec4(glm::normalize(head.dir), std::cos(0.42f));
    u.params = vec4(1.f / (quality.shadowSize * 2.f), quality.cascade0 * 0.9f, quality.shadowDistance * 0.95f, L.wetness);
    u.worldInfo = vec4(heightOrigin, heightSize, waterLevel, L.cityLights);
    u.wind = vec4(L.wind, L.windStrength, L.flash);
    u.cloudInfo = vec4(L.cloudOffset, L.rain, L.storm);
    u.strike = vec4(vec3(dvec3(L.strikePos) - cam.pos), L.waveScale);
    // The clouds are drawn a strip a frame into the half not shown; when it is whole, that one is shown.
    int domeFrom = 0, domeTo = 0, domeHalf = 0; const int domeH = (int)domeTex.h;
    {
        constexpr int STRIPS = 24;
        const dvec3 here(cam.pos.x - L.cloudOffset.x, cam.pos.y, cam.pos.z - L.cloudOffset.y); auto& D = dome;
        const bool anew = !D.drawn || glm::length(here - D.from[D.half]) > 500.0 || glm::length(L.sunDir - D.sun) > 0.03f || std::fabs(L.clouds - D.cover) > 0.25f; // somewhere or some time else: all of it now
        if (anew) { D.half ^= 1; D.from[D.half] = here; D.strip = -1; D.drawn = true; domeTo = domeH; }
        else {
            if (++D.strip == STRIPS) { D.half ^= 1; D.strip = 0; }
            if (D.strip == 0) D.from[D.half ^ 1] = here;
            domeFrom = domeH * D.strip / STRIPS; domeTo = domeH * (D.strip + 1) / STRIPS;
        }
        D.sun = L.sunDir; D.cover = L.clouds;
        const int work = anew ? D.half : D.half ^ 1; domeHalf = work;
        u.dome = vec4(vec3(here - D.from[D.half]), (float)D.half);
        u.domeWork = vec4(vec3(D.from[work]), (float)work);
    }
    const double cloudTexel = 6144.0 / 256.0; // matches CLOUD_MAP in common.glsl; whole texels, so the edges don't crawl
    u.weatherInfo = vec4(weatherOrigin, weatherSize, (float)((std::floor(cam.pos.x / cloudTexel) - 128.0) * cloudTexel), (float)((std::floor(cam.pos.z / cloudTexel) - 128.0) * cloudTexel));
    u.pointLight = vec4(vec3(dvec3(L.pointPos) - cam.pos), L.pointRadius);
    u.pointColor = vec4(L.pointColor, 0);
    u.interiorMin = vec4(vec3(dvec3(L.interiorMin) - cam.pos), L.hasInterior ? 1.f : 0.f);
    u.interiorMax = vec4(vec3(dvec3(L.interiorMax) - cam.pos), L.workshop ? 1.f : 0.f);
    u.spotPos = vec4(vec3(dvec3(L.spotPos) - cam.pos), L.spotIntensity);
    u.spotDir = vec4(glm::normalize(L.spotDir), L.spotCos);
    u.weatherInfo2 = vec4(mapRain, quality.fineSky ? 1.f : 0.f, getenv("BK_SHADE") ? 1.f : 0.f, 0);
    u.tunnel = vec4(tunnelA - vec2(cam.pos.x, cam.pos.z), tunnelB - vec2(cam.pos.x, cam.pos.z));
    bool nearTunnel = false;
    if (tunnelHalf > 0) {
        vec2 c2(cam.pos.x, cam.pos.z), ab = tunnelB - tunnelA;
        nearTunnel = glm::length(tunnelA + ab * saturate(glm::dot(c2 - tunnelA, ab) / glm::dot(ab, ab)) - c2) < 700.f;
    }
    u.tunnelInfo = vec4(nearTunnel ? tunnelHalf : 0.f, tunnelCut, glm::length(tunnelB - tunnelA), 0);
    // ---- Shadows of single lights: people and vehicles only, from the nearest lamps, the headlights and the searchlight,
    // and once from straight below, which tells how close the ground is to what stands on it ----
    struct Local { bool on = false; mat4 vp{1.f}; vec3 at{0}, dir{0, -1, 0}; float reach = 0, own = 0; } local[TILE_COUNT];
    if (quality.localShadow > 0) {
        auto look = [](vec3 at, vec3 dir) { return glm::lookAt(at, at + dir, std::fabs(dir.y) > 0.9f ? vec3(0, 0, 1) : vec3(0, 1, 0)); };
        // What stands on the ground near the camera, and where in the grid it puts its shadows.
        struct Caster { vec2 at; float foot, tall, r; bool post; }; std::vector<Caster> casters;
        for (auto& b : skinBounds) if (glm::length(vec3(b)) < 52.f) casters.push_back({vec2(b.x, b.z), b.y - 1.f, 1.9f, 0.7f, false});
        for (auto& it : items) if (!it.seen || it.post) {
            const vec3& mc = it.mesh->center; vec3 o(it.inst.row0.w, it.inst.row1.w, it.inst.row2.w);
            if (it.post) { if (glm::dot(o, o) < 60.f * 60.f) casters.push_back({vec2(o.x, o.z), o.y, 6.5f, 0.6f, true}); continue; }
            vec3 p = o + vec3(glm::dot(vec3(it.inst.row0), mc), glm::dot(vec3(it.inst.row1), mc), glm::dot(vec3(it.inst.row2), mc));
            if (glm::dot(p, p) < 56.f * 56.f) casters.push_back({vec2(p.x, p.z), p.y - 0.8f, 1.6f, it.mesh->radius, false});
        }
        const vec2 ahead = glm::normalize(vec2(shadowAhead.x, shadowAhead.z) + vec2(1e-4f, 0)); const float span = SHADE_CELLS * SHADE_CELL;
        glm::dvec2 corner = glm::floor((glm::dvec2(cam.pos.x, cam.pos.z) + glm::dvec2(ahead * 28.f) - (double)span * 0.5) / (double)SHADE_CELL) * (double)SHADE_CELL;
        const vec2 org = vec2(corner - glm::dvec2(cam.pos.x, cam.pos.z));
        u.shadeInfo = vec4(org, 1.f / SHADE_CELL, 0);
        auto mark = [&](vec2 at, float r, int lamp) { // lamp -1: something stands here
            vec2 a = (at - r - org) / SHADE_CELL, b = (at + r - org) / SHADE_CELL;
            for (int z = std::max(0, (int)std::floor(a.y)); z <= std::min(SHADE_CELLS - 1, (int)std::floor(b.y)); z++)
                for (int x = std::max(0, (int)std::floor(a.x)); x <= std::min(SHADE_CELLS - 1, (int)std::floor(b.x)); x++) {
                    uint32_t& c = u.shade[z * SHADE_CELLS + x];
                    if (lamp < 0) { c |= 0x80000000u; continue; }
                    for (int k = 0; k < 6; k++) { uint32_t v = c >> (k * 4) & 15u; if (v == (uint32_t)lamp + 1) break; if (!v) { c |= (uint32_t)(lamp + 1) << (k * 4); break; } }
                }
        };
        for (auto& c : casters) if (!c.post) mark(c.at, c.r + 0.5f, -1);
        if (L.cityLights > 0.02f && !L.hasInterior) {
            // each shadow as a strip on the ground, from the foot to where the top of it falls
            auto strip = [&](const Lighting::Lamp& l, vec3 at, const Caster& c, vec2& end) {
                const float h = std::sqrt(l.h2); vec2 d = c.at - vec2(at.x, at.z); float D = glm::length(d);
                if (D > 19.f || std::fabs(c.foot - (at.y - h)) > 3.5f || (c.post && D < (l.h2 > 55.f ? 4.8f : 2.4f))) return false; // a lamp isn't in its own light
                const float len = D * h / std::max(h - c.tall, 0.5f);
                end = vec2(at.x, at.z) + d / std::max(D, 0.05f) * std::min(len + 0.3f, 20.f);
                return true;
            };
            auto shown = [&](vec2 a, vec2 b) { for (vec2 p : {a, (a + b) * 0.5f, b}) { float f = glm::dot(p, ahead), l2 = glm::dot(p, p); if (l2 < 400.f || (f > 0 && f * f > 0.10f * l2 && l2 < 48.f * 48.f)) return true; } return false; };
            struct Pick { float d; int i; }; std::vector<Pick> picks;
            for (int i = 0; i < (int)L.lamps.size(); i++) {
                vec3 at = vec3(dvec3(L.lamps[i].pos) - cam.pos); vec2 end; bool use = false, alive = false;
                for (auto& c : casters) if (strip(L.lamps[i], at, c, end) && shown(c.at, end)) { use = true; if (!c.post) { alive = true; break; } }
                if (use) picks.push_back({glm::length(vec2(at.x, at.z) - ahead * 7.f) + (alive ? 0.f : 14.f), i});
            }
            std::sort(picks.begin(), picks.end(), [](const Pick& a, const Pick& b) { return a.d < b.d; });
            const float edge = picks.size() > MAX_LAMP_SHADOWS ? picks[MAX_LAMP_SHADOWS].d : 1e6f; // by the time a lamp loses its place its shadows have gone
            for (int i = 0; i < std::min((int)picks.size(), MAX_LAMP_SHADOWS); i++) {
                const auto& l = L.lamps[picks[i].i]; Local& t = local[i];
                t.at = vec3(dvec3(l.pos) - cam.pos); t.reach = 23.f; t.on = true; t.own = l.h2 > 55.f ? 4.8f : 2.4f;
                u.lampPos[i] = vec4(t.at, saturate((edge - picks[i].d) / 5.f)); // the picture is fitted round the shadows that can be seen: sharper than the whole pool of light
                vec2 end, lo(9.f), hi(-9.f); const float h = std::sqrt(l.h2), step = 0.7f;
                for (auto& c : casters) if (strip(l, t.at, c, end)) {
                    if (shown(c.at, end)) for (int k = 0; k < 2; k++) {
                        vec2 q = ((k ? end : c.at) - vec2(t.at.x, t.at.z)) / h; q.x = -q.x; const float w = (c.r + 0.35f) / h * (k ? 1.8f : 1.f);
                        lo = glm::min(lo, q - w); hi = glm::max(hi, q + w);
                    }
                    const int n = 1 + (int)(glm::length(end - c.at) / 1.2f);
                    for (int k = 0; k <= n; k++) mark(glm::mix(c.at, end, (float)k / n), c.r * (1.f + 0.8f * k / n) + 0.3f, i);
                }
                lo = glm::max(glm::floor(lo / step) * step, vec2(-2.8f)); hi = glm::min(glm::ceil(hi / step) * step, vec2(2.8f)); // in steps, so it doesn't swim
                const float wide = std::max({hi.x - lo.x, hi.y - lo.y, 0.7f}), n0 = 0.4f; hi = lo + wide;
                t.vp = glm::frustum(lo.x * n0, hi.x * n0, lo.y * n0, hi.y * n0, n0, 32.f) * look(t.at, t.dir);
                u.lampInfo[i] = vec4(l.amp, l.h2, clampf(0.012f / wide * quality.localShadow, 1.1f, 2.4f), 0);
            }
        }
        if (head.on && head.power > 0.1f) {
            Local& t = local[TILE_HEAD]; t.on = true; t.at = head.relPos; t.dir = glm::normalize(head.dir); t.reach = 60.f;
            t.vp = glm::perspective(0.9f, 1.f, 0.15f, 70.f) * look(t.at, t.dir);
        }
        if (L.spotIntensity > 0.f) {
            Local& t = local[TILE_SPOT]; t.on = true; t.at = vec3(dvec3(L.spotPos) - cam.pos); t.dir = glm::normalize(L.spotDir); t.reach = 160.f;
            t.vp = glm::perspective(2.f * std::acos(clampf(L.spotCos, 0.5f, 0.9999f)) + 0.02f, 1.f, 5.f, 170.f) * look(t.at, t.dir);
        }
        Local& t = local[TILE_CONTACT]; const float r = 24.f; // whole texels, so the edges don't crawl
        const double tx = 2.0 * r / quality.localShadow; dvec3 mid = cam.pos + dvec3(glm::normalize(vec3(shadowAhead.x, 0, shadowAhead.z) + vec3(1e-4f, 0, 0)) * (r * 0.75f));
        mid.x = std::floor(mid.x / tx) * tx; mid.z = std::floor(mid.z / tx) * tx;
        t.on = true; t.at = vec3(mid - cam.pos) - vec3(0, 40.f, 0); t.dir = vec3(0, 1, 0); t.reach = r;
        t.vp = glm::ortho(-r, r, -r, r, 0.f, 80.f) * look(t.at, t.dir);
        for (int i = 0; i < TILE_COUNT; i++) { mat4 b(1.f); b[0][0] = b[1][1] = b[3][0] = b[3][1] = 0.5f; u.localMat[i] = b * local[i].vp; }
    }
    int nGlints = 0; // lamps mirrored in a wet street
    if (L.cityLights > 0.02f && L.wetness > 0.04f) {
        std::vector<std::pair<float, int>> near_;
        for (int i = 0; i < (int)L.lamps.size(); i++) { vec3 at = vec3(dvec3(L.lamps[i].pos) - cam.pos); float f = glm::dot(at, cam.forward), d = glm::length(at); if (d < 70.f && f > d * 0.35f) near_.push_back({d, i}); }
        std::sort(near_.begin(), near_.end());
        const float edge = near_.size() > MAX_GLINTS ? near_[MAX_GLINTS].first : 70.f;
        for (nGlints = 0; nGlints < std::min((int)near_.size(), MAX_GLINTS); nGlints++) {
            const auto& l = L.lamps[near_[nGlints].second]; float s = saturate((edge - near_[nGlints].first) / 8.f);
            u.glintPos[nGlints] = vec4(vec3(dvec3(l.pos) - cam.pos), 0); u.glintCol[nGlints] = vec4(l.colour / std::max(l.colour.x, 0.1f) * s, 0);
        }
    }
    u.shadeInfo.w = (float)nGlints;
    if (rich) {
        u.steady = steady; u.frame = vec4((float)ext.width, (float)ext.height, 1.f / ext.width, 1.f / ext.height);
        u.reproj = haveBefore ? steadyBefore * glm::translate(mat4(1.f), vec3(cam.pos - camBefore)) : steady;
        u.jitter = vec4(jitter.x * 2.f / ext.width, jitter.y * 2.f / ext.height, richMirror ? 1.f : 0.f, haveBefore ? timeBefore : time);
    }
    const int nCars = std::min({(int)L.cars.size(), quality.carLights, MAX_CAR_LIGHTS});
    for (int i = 0; i < nCars; i++) { const auto& c = L.cars[i]; u.carPos[i] = vec4(vec3(dvec3(c.pos) - cam.pos), c.head); u.carDir[i] = vec4(c.dir * c.half, c.brake); }
    int nLamps = 0; while (nLamps < MAX_LAMP_SHADOWS && local[nLamps].on) nLamps++;
    u.localInfo = vec4(quality.localShadow > 0 ? 1.f / quality.localShadow : 0.f, (float)nLamps, (float)nCars, (float)((moonUp ? 1 : 0) | (local[TILE_HEAD].on ? 2 : 0) | (local[TILE_SPOT].on ? 4 : 0)));
    memcpy(ubo[fi].mapped, &u, sizeof(u));
    vmaFlushAllocation(ctx->allocator, ubo[fi].alloc, 0, VK_WHOLE_SIZE);

    // ---- Build instance buffer, sorted by mesh for batching ----
    // Things that can't come near the camera go through the solid shader; within each kind the nearest batches come first,
    // so the GPU can throw away what they hide before shading it.
    for (auto& it : items) {
        vec3 c = vec3(it.inst.row0.w, it.inst.row1.w, it.inst.row2.w) + vec3(glm::dot(vec3(it.inst.row0), it.mesh->center), glm::dot(vec3(it.inst.row1), it.mesh->center), glm::dot(vec3(it.inst.row2), it.mesh->center));
        float scale = std::max(glm::length(vec3(it.inst.row0)), std::max(glm::length(vec3(it.inst.row1)), glm::length(vec3(it.inst.row2))));
        float d = glm::length(c) - it.mesh->radius * scale;
        if (it.fade < 0) it.fade = d < 1.15f;
        if (it.key < 0) it.key = std::max(d, 0.f);
    }
    std::sort(items.begin(), items.end(), [](const DrawItem& a, const DrawItem& b) { return a.mesh != b.mesh ? a.mesh < b.mesh : a.fade != b.fade ? a.fade < b.fade : a.key < b.key; });
    size_t casters = 0; for (auto& it : items) casters += !it.seen || it.post; // stand-ins for vehicles, and posts
    size_t need = items.size() * 3 + casters * TILE_COUNT + transItems.size() + 16;
    if (need > instanceCapacity || !instanceBuf[fi].buf) {
        size_t cap = std::max<size_t>(need * 2, 8192);
        if (rich) for (auto& b : wasBuf) { ctx->deferDestroy(b); b = {}; }
        for (auto& b : instanceBuf) { ctx->deferDestroy(b); b = ctx->createBuffer(cap * sizeof(InstanceData), VK_BUFFER_USAGE_VERTEX_BUFFER_BIT, true); }
        instanceCapacity = cap;
    }
    if (rich && !wasBuf[fi].buf) wasBuf[fi] = ctx->createBuffer(instanceCapacity * sizeof(Rows), VK_BUFFER_USAGE_VERTEX_BUFFER_BIT, true);
    auto* was = rich ? (Rows*)wasBuf[fi].mapped : nullptr;
    auto* inst = (InstanceData*)instanceBuf[fi].mapped;
    struct Batch { GpuMesh* mesh; uint32_t first, count; float key = 0; uint32_t firstPart = 0, parts = 0; }; // parts: only these stretches of it
    std::vector<Batch> mainBatches[2], shadowBatches[2], transBatches; // main: solid, fading; shadow: per cascade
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
    std::vector<std::pair<uint32_t, uint32_t>> pieces; // first index, count
    // The squares of a big mesh that pass the test, neighbours joined into one draw. False: none do.
    auto cut = [&](const DrawItem& it, Batch& b, auto&& wanted) {
        const float s = std::max(glm::length(vec3(it.inst.row0)), std::max(glm::length(vec3(it.inst.row1)), glm::length(vec3(it.inst.row2))));
        b.firstPart = (uint32_t)pieces.size(); uint32_t end = ~0u;
        for (auto& p : it.mesh->parts) {
            const vec3 c = vec3(it.inst.row0.w, it.inst.row1.w, it.inst.row2.w) + vec3(glm::dot(vec3(it.inst.row0), p.center), glm::dot(vec3(it.inst.row1), p.center), glm::dot(vec3(it.inst.row2), p.center));
            if (!wanted(c, p.radius * s)) continue;
            if (p.first == end) pieces.back().second += p.count; else pieces.push_back({p.first, p.count});
            end = p.first + p.count;
        }
        b.parts = (uint32_t)pieces.size() - b.firstPart;
        return b.parts > 0;
    };
    auto inView = [&](vec3 c, float r) { vec4 q = vp * vec4(c, 1.f); if (q.w < -r) return false; const float lim = q.w + r * 6.f; return std::fabs(q.x) <= lim && std::fabs(q.y) <= lim; };
    for (auto& it : items) {
        if (!it.seen || !visible(it)) continue;
        inst[n] = it.inst;
        if (was) was[n] = it.moved >= 0 ? itemWas[it.moved] : Rows{{it.inst.row0, it.inst.row1, it.inst.row2}};
        auto& list = mainBatches[it.fade ? 1 : 0];
        if (!it.mesh->parts.empty() && !quality.shadowsInOnePass) { Batch b{it.mesh, n, 1, it.key}; if (cut(it, b, inView)) { list.push_back(b); n++; } continue; }
        if (!list.empty() && list.back().mesh == it.mesh && list.back().first + list.back().count == n) list.back().count++;
        else list.push_back({it.mesh, n, 1, it.key}); // the first of a mesh is its nearest
        n++;
    }
    for (auto& l : mainBatches) std::sort(l.begin(), l.end(), [](const Batch& a, const Batch& b) { return a.key < b.key; });
    for (int c = 0; c < 2; c++) {
        if (!redraw[c]) continue;
        for (auto& it : items) {
            if (!it.shadow) continue;
            const vec3& mc = it.mesh->center;
            vec3 p = vec3(it.inst.row0.w + glm::dot(vec3(it.inst.row0), mc), it.inst.row1.w + glm::dot(vec3(it.inst.row1), mc), it.inst.row2.w + glm::dot(vec3(it.inst.row2), mc)) - cascadeRel[c];
            float reach = radii[c] + it.mesh->radius * std::max(glm::length(vec3(it.inst.row0)), std::max(glm::length(vec3(it.inst.row1)), glm::length(vec3(it.inst.row2))));
            if (std::fabs(glm::dot(p, lRight)) > reach || std::fabs(glm::dot(p, lUp2)) > reach) continue; // its shadow falls outside this cascade
            inst[n] = it.inst;
            auto& list = shadowBatches[c];
            if (!it.mesh->parts.empty()) {
                Batch b{it.mesh, n, 1};
                if (cut(it, b, [&](vec3 at, float r) { at -= cascadeRel[c]; return std::fabs(glm::dot(at, lRight)) < radii[c] + r && std::fabs(glm::dot(at, lUp2)) < radii[c] + r; })) { list.push_back(b); n++; }
                continue;
            }
            if (!list.empty() && list.back().mesh == it.mesh) list.back().count++;
            else list.push_back({it.mesh, n, 1});
            n++;
        }
    }
    if (static const char* e = getenv("BK_SHADOWSTAT"); e && frameNo == (uint64_t)atoi(e)) for (int c = 0; c < 2; c++) { // debug: what is drawn into each half
        size_t tris = 0, inst_ = 0; std::vector<std::pair<size_t, const Batch*>> by;
        for (auto& b : shadowBatches[c]) { size_t t = (size_t)b.mesh->indexCount / 3 * b.count; if (b.parts) { t = 0; for (uint32_t k = 0; k < b.parts; k++) t += pieces[b.firstPart + k].second / 3; } tris += t; inst_ += b.count; by.push_back({t, &b}); }
        std::sort(by.begin(), by.end(), [](auto& a, auto& b) { return a.first > b.first; });
        LOGI("shadow half %d: %zu batches, %zu instances, %zu triangles", c, by.size(), inst_, tris);
        for (size_t i = 0; i < std::min<size_t>(by.size(), 12); i++) LOGI("   %zu tris: %u each x%u, radius %.1f", by[i].first, by[i].second->mesh->indexCount / 3, by[i].second->count, by[i].second->mesh->radius);
    }
    std::vector<Batch> localBatches[TILE_COUNT], localSkins[TILE_COUNT];
    auto lit = [&](const Local& t, bool contact, vec3 p, float r) { // could its shadow be seen in this light?
        vec3 d = p - t.at;
        if (contact) return std::fabs(d.x) < t.reach + r && std::fabs(d.z) < t.reach + r;
        if (glm::dot(d, d) > (t.reach + r) * (t.reach + r)) return false;
        float along = glm::dot(d, t.dir);
        return along > 0.f && (t.dir.y < -0.95f || glm::length(d - t.dir * along) < along * 0.62f + r); // whatever is behind the lamp glass, the car itself first of all, is out
    };
    for (int k = 0; k < TILE_COUNT; k++) if (local[k].on)
        for (auto& it : items) {
            if (it.seen && !(it.post && k < MAX_LAMP_SHADOWS)) continue;
            const vec3& mc = it.mesh->center;
            vec3 p(it.inst.row0.w + glm::dot(vec3(it.inst.row0), mc), it.inst.row1.w + glm::dot(vec3(it.inst.row1), mc), it.inst.row2.w + glm::dot(vec3(it.inst.row2), mc));
            if (it.post) { vec3 o(it.inst.row0.w, it.inst.row1.w, it.inst.row2.w); if (glm::length(vec2(o.x - local[k].at.x, o.z - local[k].at.z)) < local[k].own) continue; }
            GpuMesh* m = it.post ? it.post : it.mesh;
            if (!lit(local[k], k == TILE_CONTACT, p, it.mesh->radius * (it.post ? glm::length(vec3(it.inst.row1)) : 1.f))) continue;
            inst[n] = it.inst;
            auto& list = localBatches[k];
            if (!list.empty() && list.back().mesh == m) list.back().count++; else list.push_back({m, n, 1});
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
            if (was) was[n] = {{inst[n].row0, inst[n].row1, inst[n].row2}};
            if (!transBatches.empty() && transBatches.back().mesh == transItems[i].mesh) transBatches.back().count++;
            else transBatches.push_back({transItems[i].mesh, n, 1});
            n++;
        }
    }
    vmaFlushAllocation(ctx->allocator, instanceBuf[fi].alloc, 0, VK_WHOLE_SIZE);
    if (rich) vmaFlushAllocation(ctx->allocator, wasBuf[fi].alloc, 0, VK_WHOLE_SIZE);

    // ---- People: bones into the storage buffer, one instance index per part drawn ----
    std::vector<Batch> skinBatches[2], skinShadowBatches[2];
    if (!skins.empty()) {
        memcpy(skinBuf[fi].mapped, skins.data(), skins.size() * sizeof(SkinInstance));
        if (rich) matchSkins((SkinInstance*)skinBuf[fi].mapped + MAX_SKINS, cam.pos);
        vmaFlushAllocation(ctx->allocator, skinBuf[fi].alloc, 0, VK_WHOLE_SIZE);
        uint32_t want = (uint32_t)(skinItems.size() + skinShadowItems.size() * (2 + TILE_COUNT)) + 16;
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
        for (int f = 0; f < 2; f++) fill(skinItems, skinBatches[f], [&](vec4 b) {
            if ((glm::length(vec3(b)) - b.w < 1.15f) != (f == 1)) return false; // close enough to dissolve?
            vec4 clip = vp * vec4(vec3(b), 1.f);
            float lim = clip.w + b.w * 2.5f;
            return clip.w >= -b.w && std::fabs(clip.x) <= lim && std::fabs(clip.y) <= lim;
        });
        for (int c = 0; c < 2; c++) if (redraw[c]) fill(skinShadowItems, skinShadowBatches[c], [&](vec4 b) {
            vec3 p = vec3(b) - cascadeRel[c];
            return glm::length(vec3(b)) < std::min(quality.shadowDistance, 110.f) && std::fabs(glm::dot(p, lRight)) < radii[c] + b.w && std::fabs(glm::dot(p, lUp2)) < radii[c] + b.w;
        });
        for (int t = 0; t < TILE_COUNT; t++) if (local[t].on) fill(skinShadowItems, localSkins[t], [&](vec4 b) { return lit(local[t], t == TILE_CONTACT, vec3(b), b.w); });
        vmaFlushAllocation(ctx->allocator, skinIndexBuf[fi].alloc, 0, VK_WHOLE_SIZE);
    }
    auto drawSkins = [&](const std::vector<Batch>& batches) {
        for (auto& b : batches) {
            VkBuffer vbs[2] = {b.mesh->vbuf.buf, skinIndexBuf[fi].buf};
            VkDeviceSize offs[2] = {0, 0};
            vkCmdBindVertexBuffers(cmd, 0, 2, vbs, offs);
            vkCmdBindIndexBuffer(cmd, b.mesh->ibuf.buf, 0, VK_INDEX_TYPE_UINT32);
            vkCmdDrawIndexed(cmd, b.mesh->indexCount, b.count, b.mesh->firstIndex, 0, b.first);
            drawCalls++; trianglesDrawn += (uint64_t)b.mesh->indexCount / 3 * b.count;
        }
    };

    auto drawBatches = [&](const std::vector<Batch>& batches) {
        for (auto& b : batches) {
            VkBuffer vbs[3] = {b.mesh->vbuf.buf, instanceBuf[fi].buf, wasBuf[fi].buf};
            VkDeviceSize offs[3] = {0, 0, 0};
            vkCmdBindVertexBuffers(cmd, 0, rich ? 3 : 2, vbs, offs);
            vkCmdBindIndexBuffer(cmd, b.mesh->ibuf.buf, 0, VK_INDEX_TYPE_UINT32);
            if (b.parts) {
                for (uint32_t k = 0; k < b.parts; k++) { const auto& p = pieces[b.firstPart + k]; vkCmdDrawIndexed(cmd, p.second, 1, p.first, 0, b.first); drawCalls++; trianglesDrawn += p.second / 3; }
                continue;
            }
            vkCmdDrawIndexed(cmd, b.mesh->indexCount, b.count, b.mesh->firstIndex, 0, b.first);
            drawCalls++; trianglesDrawn += (uint64_t)b.mesh->indexCount / 3 * b.count;
        }
    };
    drawCalls = 0; trianglesDrawn = 0;

    if (queries) {
        vkCmdResetQueryPool(cmd, queries, fi * 4, 4);
        vkCmdWriteTimestamp2(cmd, VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT, queries, fi * 4); // once the last frame is out of the way, or the wait for it is counted as shadows
        queryUsed[fi] = true;
    }
    // One full-screen triangle into a small image that later passes read.
    auto imagePass = [&](Image& img, uint32_t w, uint32_t h, VkPipeline pipe, const vec4* push, const VkRect2D* part = nullptr) { // part: only this much of it, the rest is kept
        VkContext::imageBarrier(cmd, img.img, part ? VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL : VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
                                VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT, VK_ACCESS_2_SHADER_READ_BIT,
                                VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT, VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT);
        VkRenderingAttachmentInfo ca{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
        ca.imageView = img.view; ca.imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
        ca.loadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE; ca.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
        VkRenderingInfo ri{VK_STRUCTURE_TYPE_RENDERING_INFO};
        ri.renderArea = part ? *part : VkRect2D{{0, 0}, {w, h}}; ri.layerCount = 1; ri.colorAttachmentCount = 1; ri.pColorAttachments = &ca;
        vkCmdBeginRendering(cmd, &ri);
        VkViewport v{0, 0, (float)w, (float)h, 0, 1}; VkRect2D sc = ri.renderArea;
        vkCmdSetViewport(cmd, 0, 1, &v); vkCmdSetScissor(cmd, 0, 1, &sc);
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipe);
        vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, postLayout, 0, 1, &sets[fi], 0, nullptr);
        if (push) vkCmdPushConstants(cmd, postLayout, VK_SHADER_STAGE_FRAGMENT_BIT | VK_SHADER_STAGE_VERTEX_BIT, 0, 32, push);
        vkCmdDraw(cmd, 3, 1, 0, 0);
        vkCmdEndRendering(cmd);
        VkContext::imageBarrier(cmd, img.img, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                                VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT, VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT,
                                VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, VK_ACCESS_2_SHADER_READ_BIT);
    };
    if (L.sunDir.y > 0.02f) imagePass(cloudTex, cloudTex.w, cloudTex.h, cloudPipe, nullptr);
    if (domeTo > domeFrom) { const VkRect2D part{{domeHalf * domeH, domeFrom}, {(uint32_t)domeH, (uint32_t)(domeTo - domeFrom)}}; imagePass(domeTex, domeTex.w, domeTex.h, domePipe, nullptr, &part); }

    // ---- Shadow pass: each cascade is its own half of the map, so one can be kept while the other is redrawn ----
    VkContext::imageBarrier(cmd, shadowMap.img, shadowInitialized ? VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL : VK_IMAGE_LAYOUT_UNDEFINED,
                            VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL,
                            VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, VK_ACCESS_2_SHADER_READ_BIT,
                            VK_PIPELINE_STAGE_2_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT,
                            VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT | VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_READ_BIT, VK_IMAGE_ASPECT_DEPTH_BIT);
    shadowInitialized = true;
    for (int c = 0; c < 2; c++) {
        if (!redraw[c]) continue;
        VkRect2D sc{{(int)(c * quality.shadowSize), 0}, {quality.shadowSize, quality.shadowSize}};
        VkRenderingAttachmentInfo da{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
        da.imageView = shadowMap.view; da.imageLayout = VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL;
        da.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR; da.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
        da.clearValue.depthStencil = {1.f, 0};
        VkRenderingInfo ri{VK_STRUCTURE_TYPE_RENDERING_INFO};
        ri.renderArea = sc; ri.layerCount = 1; ri.pDepthAttachment = &da;
        if (quality.shadowsInOnePass) ri.renderArea = {{0, 0}, {quality.shadowSize * 2, quality.shadowSize}};
        if (c == 0 || !quality.shadowsInOnePass) vkCmdBeginRendering(cmd, &ri);
        VkViewport v{(float)(c * quality.shadowSize), 0, (float)quality.shadowSize, (float)quality.shadowSize, 0, 1};
        vkCmdSetViewport(cmd, 0, 1, &v); vkCmdSetScissor(cmd, 0, 1, &sc);
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, shadowPipe);
        vkCmdSetDepthBias(cmd, 1.5f, 0.f, 2.0f);
        vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, shadowLayout, 0, 1, &sets[fi], 0, nullptr);
        vkCmdPushConstants(cmd, shadowLayout, VK_SHADER_STAGE_VERTEX_BIT, 0, 64, &cascades[c].vp);
        drawBatches(shadowBatches[c]);
        if (!skinShadowBatches[c].empty()) {
            vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, skinShadowPipe);
            vkCmdSetDepthBias(cmd, 1.5f, 0.f, 2.0f);
            vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, skinShadowLayout, 0, 1, &sets[fi], 0, nullptr);
            vkCmdPushConstants(cmd, skinShadowLayout, VK_SHADER_STAGE_VERTEX_BIT, 0, 64, &cascades[c].vp);
            drawSkins(skinShadowBatches[c]);
        }
        if (c == 1 || !quality.shadowsInOnePass) vkCmdEndRendering(cmd);
    }
    VkContext::imageBarrier(cmd, shadowMap.img, VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                            VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT, VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT,
                            VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, VK_ACCESS_2_SHADER_READ_BIT, VK_IMAGE_ASPECT_DEPTH_BIT);

    if (quality.localShadow > 0 || !localInitialized) { // the single lights, side by side in one picture
        VkContext::imageBarrier(cmd, localMap.img, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL,
                                VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, VK_ACCESS_2_SHADER_READ_BIT,
                                VK_PIPELINE_STAGE_2_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT,
                                VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT | VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_READ_BIT, VK_IMAGE_ASPECT_DEPTH_BIT);
        localInitialized = true;
        const uint32_t S = quality.localShadow;
        VkRenderingAttachmentInfo da{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
        da.imageView = localMap.view; da.imageLayout = VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL;
        da.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR; da.storeOp = VK_ATTACHMENT_STORE_OP_STORE; da.clearValue.depthStencil = {1.f, 0};
        VkRenderingInfo ri{VK_STRUCTURE_TYPE_RENDERING_INFO};
        ri.renderArea = {{0, 0}, {localMap.w, localMap.h}}; ri.layerCount = 1; ri.pDepthAttachment = &da;
        if (!quality.shadowsInOnePass && nLamps == 0 && !local[TILE_HEAD].on && !local[TILE_SPOT].on && quality.localShadow > 0) // by day only the dark under feet and cars is wanted: one tile in twelve to clear and keep
            ri.renderArea = {{(int)(TILE_CONTACT % 4 * S), (int)(TILE_CONTACT / 4 * S)}, {S, S}};
        vkCmdBeginRendering(cmd, &ri);
        for (int skin = 0; skin < 2; skin++) {
            vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, skin ? skinShadowPipe : shadowPipe);
            vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, skin ? skinShadowLayout : shadowLayout, 0, 1, &sets[fi], 0, nullptr);
            for (int k = 0; k < TILE_COUNT; k++) {
                auto& list = skin ? localSkins[k] : localBatches[k];
                if (list.empty()) continue;
                VkViewport v{(float)(k % 4 * S), (float)(k / 4 * S), (float)S, (float)S, 0, 1}; VkRect2D sc{{(int)(k % 4 * S), (int)(k / 4 * S)}, {S, S}};
                vkCmdSetViewport(cmd, 0, 1, &v); vkCmdSetScissor(cmd, 0, 1, &sc);
                vkCmdSetDepthBias(cmd, k == TILE_CONTACT ? 0.f : 1.5f, 0.f, k == TILE_CONTACT ? 0.f : 1.5f);
                vkCmdPushConstants(cmd, skin ? skinShadowLayout : shadowLayout, VK_SHADER_STAGE_VERTEX_BIT, 0, 64, &local[k].vp);
                if (skin) drawSkins(list); else drawBatches(list);
            }
        }
        vkCmdEndRendering(cmd);
        VkContext::imageBarrier(cmd, localMap.img, VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                                VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT, VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT,
                                VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, VK_ACCESS_2_SHADER_READ_BIT, VK_IMAGE_ASPECT_DEPTH_BIT);
    }

    if (queries) vkCmdWriteTimestamp2(cmd, VK_PIPELINE_STAGE_2_ALL_GRAPHICS_BIT, queries, fi * 4 + 1);

    // ---- Main HDR pass ----
    VkContext::imageBarrier(cmd, hdr.img, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
                            VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, VK_ACCESS_2_SHADER_READ_BIT,
                            VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT, VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT);
    if (hdrMsaa.img)
        VkContext::imageBarrier(cmd, hdrMsaa.img, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
                                VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT, VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT,
                                VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT, VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT);
    if (rich) for (Image* i : {&motion, &surface, &mirror, &fresh}) if (i->img)
        VkContext::imageBarrier(cmd, i->img, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
                                VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, VK_ACCESS_2_SHADER_READ_BIT, VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT, VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT);
    VkContext::imageBarrier(cmd, depth.img, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL,
                            VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT | (rich ? VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT : 0), VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT,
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
        if (rich) da.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
        VkRenderingInfo ri{VK_STRUCTURE_TYPE_RENDERING_INFO};
        ri.renderArea = {{0, 0}, ext}; ri.layerCount = 1;
        VkRenderingAttachmentInfo many[4] = {ca, ca, ca, ca};
        if (rich) { many[1].imageView = motion.view; many[2].imageView = surface.view; many[3].imageView = mirror.view; }
        ri.colorAttachmentCount = !rich ? 1 : richMirror ? 4 : 3; ri.pColorAttachments = many; ri.pDepthAttachment = &da;
        vkCmdBeginRendering(cmd, &ri);
        VkViewport v{0, 0, (float)ext.width, (float)ext.height, 0, 1};
        VkRect2D sc{{0, 0}, ext};
        vkCmdSetViewport(cmd, 0, 1, &v); vkCmdSetScissor(cmd, 0, 1, &sc);

        vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, meshLayout, 0, 1, &sets[fi], 0, nullptr);
        // people first (small, near, and they hide what is behind them), then the world from near to far
        for (int f = 0; f < 2; f++) if (!skinBatches[f].empty()) {
            vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, f ? skinPipe : skinSolidPipe);
            drawSkins(skinBatches[f]);
        }
        for (int f = 0; f < 2; f++) if (!mainBatches[f].empty()) {
            vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, f ? meshPipe : meshSolidPipe);
            drawBatches(mainBatches[f]);
        }

        // Ocean: grid follows the camera, snapped so the vertices do not swim.
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, nearTunnel ? waterCutPipe : waterPipe);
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

        if (rich) { // what can be seen through comes in a pass of its own, once the solid world has been looked at
            vkCmdEndRendering(cmd);
            for (Image* i : {&motion, &surface, &mirror}) if (i->img)
                VkContext::imageBarrier(cmd, i->img, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                                        VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT, VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT, VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, VK_ACCESS_2_SHADER_READ_BIT);
            VkContext::imageBarrier(cmd, depth.img, VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_DEPTH_READ_ONLY_OPTIMAL,
                                    VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT, VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT,
                                    VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_2_EARLY_FRAGMENT_TESTS_BIT, VK_ACCESS_2_SHADER_READ_BIT | VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_READ_BIT, VK_IMAGE_ASPECT_DEPTH_BIT);
            VkContext::imageBarrier(cmd, hdr.img, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
                                    VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT, VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT, VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT, VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT | VK_ACCESS_2_COLOR_ATTACHMENT_READ_BIT);
            many[0].loadOp = VK_ATTACHMENT_LOAD_OP_LOAD; many[1].imageView = fresh.view; many[1].loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR; many[1].clearValue = {};
            da.imageLayout = VK_IMAGE_LAYOUT_DEPTH_READ_ONLY_OPTIMAL; da.loadOp = VK_ATTACHMENT_LOAD_OP_LOAD; da.storeOp = VK_ATTACHMENT_STORE_OP_NONE;
            ri.colorAttachmentCount = 2;
            vkCmdBeginRendering(cmd, &ri);
            vkCmdSetViewport(cmd, 0, 1, &v); vkCmdSetScissor(cmd, 0, 1, &sc);
        }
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

    if (queries) vkCmdWriteTimestamp2(cmd, VK_PIPELINE_STAGE_2_ALL_GRAPHICS_BIT, queries, fi * 4 + 2);

    // ---- Laid over the frames before it: from here on the picture is history[fi], full size ----
    VkExtent2D post = ext; vec4 postArea = hdrArea; uint32_t postW = hdr.w, postH = hdr.h;
    const bool taa = rich && quality.taa;
    if (rich) VkContext::imageBarrier(cmd, fresh.img, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                                      VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT, VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT, VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, VK_ACCESS_2_SHADER_READ_BIT);
    if (taa) {
        post = {history[fi].w, history[fi].h}; postW = post.width; postH = post.height; postArea = vec4(1, 1, 1 - 0.5f / postW, 1 - 0.5f / postH);
        const vec4 pc[2] = {vec4(ext.width, ext.height, postW, postH), vec4(jitter, std::max(L.exposure * L.eye, 1e-3f), historyValid && haveBefore ? 1.f : 0.f)};
        richPass(cmd, {&history[fi]}, postW, postH, taaPipe, pc, sizeof pc);
        historyValid = true;
    }

    // ---- Glow: bright parts at a quarter of the size, blurred both ways ----
    if (quality.bloom) {
        uint32_t bw = std::min((post.width + 3) / 4, bloomTex[0].w), bh = std::min((post.height + 3) / 4, bloomTex[0].h);
        vec4 small(postArea.x, postArea.y, (bw - 0.5f) / bloomTex[0].w, (bh - 0.5f) / bloomTex[0].h);
        const float over = std::max(1.f, bh / 200.f); // the glow covers the same share of the screen at any resolution
        const float taps = std::min(std::ceil(3.f * over), 12.f); // more of them rather than further apart, or lamps come out in stripes
        vec4 pre[2] = {vec4(0), postArea}, blur[2] = {vec4(taps, 2.0f * over, 0, 0), small};
        imagePass(bloomTex[0], bw, bh, bloomPrePipe, pre);
        imagePass(bloomTex[1], bw, bh, bloomXPipe, blur);
        imagePass(bloomTex[0], bw, bh, bloomYPipe, blur);
    } else {
        VkContext::imageBarrier(cmd, bloomTex[0].img, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                                VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, 0, VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, VK_ACCESS_2_SHADER_READ_BIT);
    }

    // ---- Tonemap + UI into the swapchain ----
    cmd = ctx->splitFrame();
    VkImage swapImg = ctx->swapImages[ctx->imageIndex];
    VkContext::imageBarrier(cmd, swapImg, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
                            VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT, 0,
                            VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT, VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT);
    {
        VkRenderingAttachmentInfo ca{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
        ca.imageView = ctx->swapViews[ctx->imageIndex]; ca.imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
        ca.loadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE; ca.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
        VkRenderingInfo ri{VK_STRUCTURE_TYPE_RENDERING_INFO};
        ri.renderArea = {{0, 0}, ctx->imageExtent}; ri.layerCount = 1;
        ri.colorAttachmentCount = 1; ri.pColorAttachments = &ca;
        vkCmdBeginRendering(cmd, &ri);
        VkViewport v{0, 0, (float)ctx->imageExtent.width, (float)ctx->imageExtent.height, 0, 1};
        VkRect2D sc{{0, 0}, ctx->imageExtent};
        vkCmdSetViewport(cmd, 0, 1, &v); vkCmdSetScissor(cmd, 0, 1, &sc);
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, tonemapPipe);
        vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, postLayout, 0, 1, &sets[fi], 0, nullptr);
        // w: bit 0 FXAA, bit 1 bloom
        const vec4 screen((float)(int)ctx->output, ctx->hdrPaper, std::max(ctx->hdrPeak, ctx->hdrPaper * 1.2f), taa ? quality.sharpness * 1.4f : 0.f);
        vec4 sunAt(0);
        if (L.sunDir.y > -0.02f && L.sunVisible > 0) if (const vec4 q = steady * vec4(L.sunDir * 1000.f, 1.f); q.w > 0) { // in the picture, or a little outside it
            const vec2 a = vec2(q) / q.w * 0.5f + 0.5f; if (a.x > -0.1f && a.x < 1.1f && a.y > -0.1f && a.y < 1.1f) sunAt = vec4(a, smoothstepf(-0.02f, 0.06f, L.sunDir.y), (float)ext.width / ext.height);
        }
        vec4 tp[5] = {vec4(L.exposure * L.eye, quality.vignette ? 0.35f : 0.f, time, float((quality.fxaa && quality.msaa == 1 && !taa ? 1 : 0) | (quality.bloom ? 2 : 0))), postArea, ctx->swapRotation(), screen, sunAt};
        vkCmdPushConstants(cmd, postLayout, VK_SHADER_STAGE_FRAGMENT_BIT | VK_SHADER_STAGE_VERTEX_BIT, 0, 80, tp);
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
            vec4 sp[3] = {vec4(2.f / ctx->swapExtent.width, 2.f / ctx->swapExtent.height, 0, 0), ctx->swapRotation(), screen};
            vkCmdPushConstants(cmd, uiLayout, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, 48, sp);
            VkDeviceSize off = 0;
            vkCmdBindVertexBuffers(cmd, 0, 1, &uiBuf[fi].buf, &off);
            vkCmdDraw(cmd, (uint32_t)uiVerts.size(), 1, 0, 0);
        }
        vkCmdEndRendering(cmd);
    }
    if (queries) vkCmdWriteTimestamp2(cmd, VK_PIPELINE_STAGE_2_ALL_GRAPHICS_BIT, queries, fi * 4 + 3);
    bool shot = !screenshotPath.empty() && ctx->swapSupportsTransferSrc && ctx->swapFormat != VK_FORMAT_R16G16B16A16_SFLOAT;
    if (shot) saveScreenshot(cmd);
    VkContext::imageBarrier(cmd, swapImg, shot ? VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL : VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_PRESENT_SRC_KHR,
                            shot ? VK_PIPELINE_STAGE_2_TRANSFER_BIT : VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT,
                            shot ? VK_ACCESS_2_TRANSFER_READ_BIT : VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT,
                            VK_PIPELINE_STAGE_2_BOTTOM_OF_PIPE_BIT, 0);
    ctx->endFrame();
    if (shot) finishScreenshot();
    if (rich) keepForNext(cam, steady, time); else haveBefore = false;
    moved.clear();
    items.clear(); transItems.clear(); skins.clear(); skinBounds.clear(); skinItems.clear(); skinShadowItems.clear();
    uiVerts.clear();
    return true;
}

void Renderer::saveScreenshot(VkCommandBuffer cmd) {
    VkImage swapImg = ctx->swapImages[ctx->imageIndex];
    VkExtent2D e = ctx->imageExtent;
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
    VkExtent2D e = ctx->imageExtent;
    auto* px = (uint8_t*)shotBuf.mapped;
    bool bgr = ctx->swapFormat == VK_FORMAT_B8G8R8A8_UNORM || ctx->swapFormat == VK_FORMAT_B8G8R8A8_SRGB;
    if (ctx->swapFormat == VK_FORMAT_A2B10G10R10_UNORM_PACK32 || ctx->swapFormat == VK_FORMAT_A2R10G10B10_UNORM_PACK32) { // HDR10: the top eight bits, not brought back to SDR
        bool r = ctx->swapFormat == VK_FORMAT_A2B10G10R10_UNORM_PACK32;
        for (size_t i = 0; i < (size_t)e.width * e.height; i++) { uint32_t v; memcpy(&v, px + i * 4, 4); px[i * 4 + (r ? 0 : 2)] = (v >> 2) & 255; px[i * 4 + 1] = (v >> 12) & 255; px[i * 4 + (r ? 2 : 0)] = (v >> 22) & 255; }
    }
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
    if (pipeCache) { vkDestroyPipelineCache(d, pipeCache, nullptr); pipeCache = VK_NULL_HANDLE; }
    destroyTargets();
    ctx->destroyImage(shadowMap); ctx->destroyImage(localMap); ctx->destroyImage(heightTex); ctx->destroyImage(nightTex); ctx->destroyImage(mapTex); ctx->destroyImage(weatherTex); ctx->destroyImage(domeTex); ctx->destroyImage(noiseTex); ctx->destroyImage(cloudTex);
    if (queries) vkDestroyQueryPool(d, queries, nullptr);
    for (auto& b : weatherStaging) ctx->destroyBuffer(b);
    if (waterGrid) { ctx->destroyBuffer(waterGrid->vbuf); ctx->destroyBuffer(waterGrid->ibuf); delete waterGrid; }
    for (int i = 0; i < FRAMES_IN_FLIGHT; i++) { ctx->destroyBuffer(ubo[i]); ctx->destroyBuffer(instanceBuf[i]); ctx->destroyBuffer(uiBuf[i]); ctx->destroyBuffer(skinBuf[i]); ctx->destroyBuffer(skinIndexBuf[i]); }
    destroyPipelines(); richShutdown();
    vkDestroyDescriptorPool(d, descPool, nullptr);
    vkDestroyDescriptorSetLayout(d, setLayout, nullptr);
    vkDestroySampler(d, linearClamp, nullptr);
    vkDestroySampler(d, linearRepeat, nullptr);
    vkDestroySampler(d, shadowSampler, nullptr);
}
