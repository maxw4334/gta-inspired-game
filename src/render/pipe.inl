// One description for every kind of graphics pipeline the renderer uses. Included by renderer.cpp and renderer_rich.cpp.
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
    bool adds = false; // light on light
    std::vector<VkFormat> also; // more colour outputs after the first
    bool alsoAdds = false;      // those are added up
};

static VkPipeline buildPipeline(VkDevice d, const PipeDesc& p, VkPipelineCache cache) {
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
    if (p.adds) { cb.blendEnable = VK_TRUE; cb.srcColorBlendFactor = cb.dstColorBlendFactor = cb.srcAlphaBlendFactor = cb.dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE; cb.colorBlendOp = cb.alphaBlendOp = VK_BLEND_OP_ADD; }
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
    if (vkCreateGraphicsPipelines(d, cache, 1, &gi, nullptr, &pipe) != VK_SUCCESS) LOGE("Pipeline creation failed");
    return pipe;
}

