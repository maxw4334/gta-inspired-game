#include "render/vk.h"
#include <SDL3/SDL.h>
#include <SDL3/SDL_vulkan.h>
#include <algorithm>
#include <cstring>

static VKAPI_ATTR VkBool32 VKAPI_CALL debugCallback(VkDebugUtilsMessageSeverityFlagBitsEXT sev,
    VkDebugUtilsMessageTypeFlagsEXT, const VkDebugUtilsMessengerCallbackDataEXT* data, void*) {
    if (sev >= VK_DEBUG_UTILS_MESSAGE_SEVERITY_WARNING_BIT_EXT) LOGE("[vk] %s", data->pMessage);
    return VK_FALSE;
}

bool VkContext::init(SDL_Window* win, bool validation) {
    window = win;
    auto gipa = (PFN_vkGetInstanceProcAddr)SDL_Vulkan_GetVkGetInstanceProcAddr();
    if (!gipa) { LOGE("No Vulkan loader: %s", SDL_GetError()); return false; }
    volkInitializeCustom(gipa);
    uint32_t loaderVersion = volkGetInstanceVersion();
    if (loaderVersion < VK_API_VERSION_1_3) { LOGE("Vulkan 1.3 loader required (have %u.%u)", VK_API_VERSION_MAJOR(loaderVersion), VK_API_VERSION_MINOR(loaderVersion)); return false; }

    Uint32 extCount = 0;
    const char* const* sdlExts = SDL_Vulkan_GetInstanceExtensions(&extCount);
    std::vector<const char*> exts(sdlExts, sdlExts + extCount);
    {   // lets the driver list colour spaces beyond plain sRGB
        uint32_t en = 0; vkEnumerateInstanceExtensionProperties(nullptr, &en, nullptr);
        std::vector<VkExtensionProperties> ep(en); vkEnumerateInstanceExtensionProperties(nullptr, &en, ep.data());
        for (auto& e : ep) if (!strcmp(e.extensionName, VK_EXT_SWAPCHAIN_COLOR_SPACE_EXTENSION_NAME)) { exts.push_back(VK_EXT_SWAPCHAIN_COLOR_SPACE_EXTENSION_NAME); break; }
    }
    std::vector<const char*> layers;
    if (validation) {
        uint32_t n = 0; vkEnumerateInstanceLayerProperties(&n, nullptr);
        std::vector<VkLayerProperties> lp(n); vkEnumerateInstanceLayerProperties(&n, lp.data());
        for (auto& l : lp) if (!strcmp(l.layerName, "VK_LAYER_KHRONOS_validation")) layers.push_back("VK_LAYER_KHRONOS_validation");
        exts.push_back(VK_EXT_DEBUG_UTILS_EXTENSION_NAME);
    }
    VkApplicationInfo app{VK_STRUCTURE_TYPE_APPLICATION_INFO};
    app.pApplicationName = "Breakaway"; app.pEngineName = "Breakaway"; app.apiVersion = VK_API_VERSION_1_3;
    VkInstanceCreateInfo ici{VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO};
    ici.pApplicationInfo = &app;
    ici.enabledExtensionCount = (uint32_t)exts.size(); ici.ppEnabledExtensionNames = exts.data();
    ici.enabledLayerCount = (uint32_t)layers.size(); ici.ppEnabledLayerNames = layers.data();
    if (vkCreateInstance(&ici, nullptr, &instance) != VK_SUCCESS) { LOGE("vkCreateInstance failed"); return false; }
    volkLoadInstanceOnly(instance);
    if (validation) {
        VkDebugUtilsMessengerCreateInfoEXT di{VK_STRUCTURE_TYPE_DEBUG_UTILS_MESSENGER_CREATE_INFO_EXT};
        di.messageSeverity = VK_DEBUG_UTILS_MESSAGE_SEVERITY_WARNING_BIT_EXT | VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT;
        di.messageType = VK_DEBUG_UTILS_MESSAGE_TYPE_GENERAL_BIT_EXT | VK_DEBUG_UTILS_MESSAGE_TYPE_VALIDATION_BIT_EXT | VK_DEBUG_UTILS_MESSAGE_TYPE_PERFORMANCE_BIT_EXT;
        di.pfnUserCallback = debugCallback;
        if (vkCreateDebugUtilsMessengerEXT) vkCreateDebugUtilsMessengerEXT(instance, &di, nullptr, &debugMessenger);
    }
    if (!SDL_Vulkan_CreateSurface(window, instance, nullptr, &surface)) { LOGE("Surface: %s", SDL_GetError()); return false; }

    // Pick a GPU: Vulkan 1.3, graphics+present queue, prefer discrete.
    uint32_t n = 0; vkEnumeratePhysicalDevices(instance, &n, nullptr);
    std::vector<VkPhysicalDevice> devs(n); vkEnumeratePhysicalDevices(instance, &n, devs.data());
    int bestScore = -1;
    for (auto d : devs) {
        VkPhysicalDeviceProperties p; vkGetPhysicalDeviceProperties(d, &p);
        if (p.apiVersion < VK_API_VERSION_1_3) continue;
        uint32_t qn = 0; vkGetPhysicalDeviceQueueFamilyProperties(d, &qn, nullptr);
        std::vector<VkQueueFamilyProperties> qp(qn); vkGetPhysicalDeviceQueueFamilyProperties(d, &qn, qp.data());
        for (uint32_t i = 0; i < qn; i++) {
            VkBool32 present = VK_FALSE; vkGetPhysicalDeviceSurfaceSupportKHR(d, i, surface, &present);
            if ((qp[i].queueFlags & VK_QUEUE_GRAPHICS_BIT) && present) {
                int score = p.deviceType == VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU ? 3 : p.deviceType == VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU ? 2 : 1;
                if (!strncmp(p.deviceName, "Microsoft Direct3D12", 20)) score = 0; // Windows on ARM may also list Vulkan translated to Direct3D: slower than the real driver
                if (score > bestScore) { bestScore = score; gpu = d; queueFamily = i; gpuProps = p; }
                break;
            }
        }
    }
    if (!gpu) { LOGE("No Vulkan 1.3 GPU found"); return false; }
    LOGI("GPU: %s (Vulkan %u.%u.%u)", gpuProps.deviceName, VK_API_VERSION_MAJOR(gpuProps.apiVersion), VK_API_VERSION_MINOR(gpuProps.apiVersion), VK_API_VERSION_PATCH(gpuProps.apiVersion));

    VkPhysicalDeviceFeatures supported; vkGetPhysicalDeviceFeatures(gpu, &supported);
    float prio = 1.f;
    VkDeviceQueueCreateInfo qci{VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO};
    qci.queueFamilyIndex = queueFamily; qci.queueCount = 1; qci.pQueuePriorities = &prio;
    VkPhysicalDeviceVulkan13Features f13{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES};
    f13.dynamicRendering = VK_TRUE; f13.synchronization2 = VK_TRUE;
    VkPhysicalDeviceFeatures2 f2{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2};
    f2.pNext = &f13;
    f2.features.samplerAnisotropy = supported.samplerAnisotropy;
    f2.features.depthClamp = supported.depthClamp;
    f2.features.independentBlend = supported.independentBlend; canWriteSurface = supported.independentBlend && gpuProps.limits.maxColorAttachments >= 6;
    std::vector<const char*> devExts = {VK_KHR_SWAPCHAIN_EXTENSION_NAME};
    {
        uint32_t en = 0; vkEnumerateDeviceExtensionProperties(gpu, nullptr, &en, nullptr);
        std::vector<VkExtensionProperties> ep(en); vkEnumerateDeviceExtensionProperties(gpu, nullptr, &en, ep.data());
        auto has = [&](const char* name) { for (auto& e : ep) if (!strcmp(e.extensionName, name)) return true; return false; };
        if (has(VK_KHR_PRESENT_ID_EXTENSION_NAME) && has(VK_KHR_PRESENT_WAIT_EXTENSION_NAME)) {
            VkPhysicalDevicePresentWaitFeaturesKHR pw{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PRESENT_WAIT_FEATURES_KHR};
            VkPhysicalDevicePresentIdFeaturesKHR pid{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PRESENT_ID_FEATURES_KHR};
            pid.pNext = &pw;
            VkPhysicalDeviceFeatures2 q2{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2}; q2.pNext = &pid;
            vkGetPhysicalDeviceFeatures2(gpu, &q2);
            presentWaitSupported = pid.presentId && pw.presentWait;
        }
        if (has(VK_EXT_HDR_METADATA_EXTENSION_NAME)) { hdrMetadata = true; devExts.push_back(VK_EXT_HDR_METADATA_EXTENSION_NAME); }
        if (presentWaitSupported) { devExts.push_back(VK_KHR_PRESENT_ID_EXTENSION_NAME); devExts.push_back(VK_KHR_PRESENT_WAIT_EXTENSION_NAME); }
    }
    VkPhysicalDeviceAccelerationStructureFeaturesKHR asOn{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_ACCELERATION_STRUCTURE_FEATURES_KHR};
    VkPhysicalDeviceRayQueryFeaturesKHR rqOn{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_RAY_QUERY_FEATURES_KHR};
    VkPhysicalDeviceBufferDeviceAddressFeatures daOn{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_BUFFER_DEVICE_ADDRESS_FEATURES};
#ifndef __ANDROID__
    {
        uint32_t en = 0; vkEnumerateDeviceExtensionProperties(gpu, nullptr, &en, nullptr);
        std::vector<VkExtensionProperties> ep(en); vkEnumerateDeviceExtensionProperties(gpu, nullptr, &en, ep.data());
        auto has = [&](const char* name) { for (auto& e : ep) if (!strcmp(e.extensionName, name)) return true; return false; };
        if (!getenv("BK_NORT") && has(VK_KHR_RAY_QUERY_EXTENSION_NAME) && has(VK_KHR_ACCELERATION_STRUCTURE_EXTENSION_NAME) && has(VK_KHR_DEFERRED_HOST_OPERATIONS_EXTENSION_NAME)) {
            asOn.pNext = &rqOn; rqOn.pNext = &daOn;
            VkPhysicalDeviceFeatures2 q2{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2}; q2.pNext = &asOn; vkGetPhysicalDeviceFeatures2(gpu, &q2);
            rayQuery = asOn.accelerationStructure && rqOn.rayQuery && daOn.bufferDeviceAddress;
        }
        LOGI("Ray tracing: %s", rayQuery ? "available" : "not available");
    }
#endif
    VkPhysicalDevicePresentWaitFeaturesKHR pwOn{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PRESENT_WAIT_FEATURES_KHR};
    VkPhysicalDevicePresentIdFeaturesKHR pidOn{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PRESENT_ID_FEATURES_KHR};
    if (presentWaitSupported) { pwOn.presentWait = VK_TRUE; pidOn.presentId = VK_TRUE; pidOn.pNext = &pwOn; f13.pNext = &pidOn; }
    LOGI("Present-wait frame pacing: %s", presentWaitSupported ? "available" : "not available");
    if (rayQuery) {
        for (const char* e : {VK_KHR_RAY_QUERY_EXTENSION_NAME, VK_KHR_ACCELERATION_STRUCTURE_EXTENSION_NAME, VK_KHR_DEFERRED_HOST_OPERATIONS_EXTENSION_NAME}) devExts.push_back(e);
        asOn = {VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_ACCELERATION_STRUCTURE_FEATURES_KHR}; rqOn = {VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_RAY_QUERY_FEATURES_KHR}; daOn = {VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_BUFFER_DEVICE_ADDRESS_FEATURES};
        asOn.accelerationStructure = rqOn.rayQuery = daOn.bufferDeviceAddress = VK_TRUE; asOn.pNext = &rqOn; rqOn.pNext = &daOn; daOn.pNext = f13.pNext; f13.pNext = &asOn;
    }
    VkDeviceCreateInfo dci{VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO};
    dci.pNext = &f2; dci.queueCreateInfoCount = 1; dci.pQueueCreateInfos = &qci;
    dci.enabledExtensionCount = (uint32_t)devExts.size(); dci.ppEnabledExtensionNames = devExts.data();
    if (vkCreateDevice(gpu, &dci, nullptr, &device) != VK_SUCCESS) { LOGE("vkCreateDevice failed"); return false; }
    volkLoadDevice(device);
    vkGetDeviceQueue(device, queueFamily, 0, &queue);

    VmaVulkanFunctions vf{};
    vf.vkGetInstanceProcAddr = vkGetInstanceProcAddr; vf.vkGetDeviceProcAddr = vkGetDeviceProcAddr;
    VmaAllocatorCreateInfo aci{};
    aci.physicalDevice = gpu; aci.device = device; aci.instance = instance;
    aci.vulkanApiVersion = VK_API_VERSION_1_3; aci.pVulkanFunctions = &vf;
    if (rayQuery) aci.flags |= VMA_ALLOCATOR_CREATE_BUFFER_DEVICE_ADDRESS_BIT;
    if (vmaCreateAllocator(&aci, &allocator) != VK_SUCCESS) { LOGE("VMA init failed"); return false; }

    auto fmtOk = [&](VkFormat f, VkFormatFeatureFlags need) {
        VkFormatProperties fp; vkGetPhysicalDeviceFormatProperties(gpu, f, &fp);
        return (fp.optimalTilingFeatures & need) == need;
    };
    for (VkFormat f : {VK_FORMAT_D32_SFLOAT, VK_FORMAT_X8_D24_UNORM_PACK32, VK_FORMAT_D16_UNORM})
        if (fmtOk(f, VK_FORMAT_FEATURE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_FORMAT_FEATURE_SAMPLED_IMAGE_BIT)) { depthFormat = f; break; }
    // Shadow maps are read with the hardware's own smoothing. Many phone GPUs can't do that with 32-bit depth: they answer with
    // the nearest texel, and every edge is a staircase that crawls as the camera turns. Take the first format that can.
    {
        const VkFormatFeatureFlags need = VK_FORMAT_FEATURE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_FORMAT_FEATURE_SAMPLED_IMAGE_BIT | VK_FORMAT_FEATURE_SAMPLED_IMAGE_FILTER_LINEAR_BIT;
        const bool small = getenv("BK_D16") != nullptr; // debug: 16 bits
        shadowFormat = depthFormat;
        const VkFormat big[] = {VK_FORMAT_D32_SFLOAT, VK_FORMAT_X8_D24_UNORM_PACK32, VK_FORMAT_D16_UNORM}, little[] = {VK_FORMAT_D16_UNORM, VK_FORMAT_X8_D24_UNORM_PACK32, VK_FORMAT_D32_SFLOAT};
        for (VkFormat f : small ? little : big) if (fmtOk(f, need)) { shadowFormat = f; break; }
        LOGI("Shadow depth format %d (smooth 32-bit reads: %s)", (int)shadowFormat, fmtOk(VK_FORMAT_D32_SFLOAT, need) ? "yes" : "no");
    }
    hdrFormat = fmtOk(VK_FORMAT_B10G11R11_UFLOAT_PACK32, VK_FORMAT_FEATURE_COLOR_ATTACHMENT_BIT | VK_FORMAT_FEATURE_SAMPLED_IMAGE_FILTER_LINEAR_BIT)
        ? VK_FORMAT_B10G11R11_UFLOAT_PACK32 : VK_FORMAT_R16G16B16A16_SFLOAT;
    smallHdrFormat = hdrFormat;

    for (auto& f : frames) {
        VkCommandPoolCreateInfo pci{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
        pci.queueFamilyIndex = queueFamily; pci.flags = VK_COMMAND_POOL_CREATE_TRANSIENT_BIT;
        vkCreateCommandPool(device, &pci, nullptr, &f.pool);
        VkCommandBufferAllocateInfo cai{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
        cai.commandPool = f.pool; cai.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY; cai.commandBufferCount = 1;
        vkAllocateCommandBuffers(device, &cai, &f.cmd);
        vkAllocateCommandBuffers(device, &cai, &f.cmd2);
        VkFenceCreateInfo fci{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO}; fci.flags = VK_FENCE_CREATE_SIGNALED_BIT;
        vkCreateFence(device, &fci, nullptr, &f.fence);
        VkSemaphoreCreateInfo sci{VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO};
        vkCreateSemaphore(device, &sci, nullptr, &f.imageAcquired);
    }
    VkCommandPoolCreateInfo pci{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
    pci.queueFamilyIndex = queueFamily; pci.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
    vkCreateCommandPool(device, &pci, nullptr, &uploadPool);
    VkFenceCreateInfo fci{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
    vkCreateFence(device, &fci, nullptr, &uploadFence);

    return createSwapchain();
}

bool VkContext::createSwapchain() {
    VkSurfaceCapabilitiesKHR caps;
    if (vkGetPhysicalDeviceSurfaceCapabilitiesKHR(gpu, surface, &caps) != VK_SUCCESS) return false;
    int pw = 0, ph = 0; SDL_GetWindowSizeInPixels(window, &pw, &ph);
    VkExtent2D ext = caps.currentExtent;
    if (ext.width == 0xFFFFFFFF) {
        ext.width = std::clamp((uint32_t)pw, caps.minImageExtent.width, caps.maxImageExtent.width);
        ext.height = std::clamp((uint32_t)ph, caps.minImageExtent.height, caps.maxImageExtent.height);
    }
    if (ext.width == 0 || ext.height == 0) return false; // minimized
    if (pw > 0 && ph > 0 && (pw > ph) != (ext.width > ext.height) && pw != ph) std::swap(ext.width, ext.height); // the window knows which way up it is
    VkSurfaceTransformFlagBitsKHR transform = (caps.supportedTransforms & VK_SURFACE_TRANSFORM_IDENTITY_BIT_KHR) ? VK_SURFACE_TRANSFORM_IDENTITY_BIT_KHR : caps.currentTransform;
    if (caps.currentTransform & (VK_SURFACE_TRANSFORM_ROTATE_90_BIT_KHR | VK_SURFACE_TRANSFORM_ROTATE_180_BIT_KHR | VK_SURFACE_TRANSFORM_ROTATE_270_BIT_KHR)) transform = caps.currentTransform;
    static const int testTurn = getenv("BK_TURN") ? atoi(getenv("BK_TURN")) : 0; // debug: draw as if the panel were turned
    VkSurfaceTransformFlagBitsKHR drawn = testTurn == 90 ? VK_SURFACE_TRANSFORM_ROTATE_90_BIT_KHR : testTurn == 180 ? VK_SURFACE_TRANSFORM_ROTATE_180_BIT_KHR : testTurn == 270 ? VK_SURFACE_TRANSFORM_ROTATE_270_BIT_KHR : transform;
    VkExtent2D img = ext;
    if (transform & (VK_SURFACE_TRANSFORM_ROTATE_90_BIT_KHR | VK_SURFACE_TRANSFORM_ROTATE_270_BIT_KHR)) std::swap(img.width, img.height);

    uint32_t n = 0; vkGetPhysicalDeviceSurfaceFormatsKHR(gpu, surface, &n, nullptr);
    std::vector<VkSurfaceFormatKHR> fmts(n); vkGetPhysicalDeviceSurfaceFormatsKHR(gpu, surface, &n, fmts.data());
    VkSurfaceFormatKHR chosen = fmts[0];
    for (auto& f : fmts)
        if ((f.format == VK_FORMAT_B8G8R8A8_UNORM || f.format == VK_FORMAT_R8G8B8A8_UNORM) && f.colorSpace == VK_COLOR_SPACE_SRGB_NONLINEAR_KHR) { chosen = f; break; }
    // HDR: ten bits with absolute brightness if there is such a format, else floating point.
    const VkSurfaceFormatKHR *pq = nullptr, *lin = nullptr;
    for (auto& f : fmts) {
        if ((f.format == VK_FORMAT_A2B10G10R10_UNORM_PACK32 || f.format == VK_FORMAT_A2R10G10B10_UNORM_PACK32) && f.colorSpace == VK_COLOR_SPACE_HDR10_ST2084_EXT && !pq) pq = &f;
        if (f.format == VK_FORMAT_R16G16B16A16_SFLOAT && f.colorSpace == VK_COLOR_SPACE_EXTENDED_SRGB_LINEAR_EXT) lin = &f;
    }
    hdrOffered = pq || lin;
#if defined(SDL_PLATFORM_WINDOWS)
    // Drivers may list HDR while Windows has it switched off, and the picture would come out grey.
    if (!SDL_GetBooleanProperty(SDL_GetWindowProperties(window), SDL_PROP_WINDOW_HDR_ENABLED_BOOLEAN, false)) hdrOffered = false;
#endif
    output = Output::Sdr;
    if (wantHdr && hdrOffered) { chosen = pq ? *pq : *lin; output = pq ? Output::Pq : Output::Linear; }
    if (static const char* t = getenv("BK_HDR_TEST"); t) output = *t == '2' ? Output::Linear : Output::Pq; // debug: HDR values in an ordinary window, for reading back
    swapFormat = chosen.format;

    vkGetPhysicalDeviceSurfacePresentModesKHR(gpu, surface, &n, nullptr);
    std::vector<VkPresentModeKHR> modes(n); vkGetPhysicalDeviceSurfacePresentModesKHR(gpu, surface, &n, modes.data());
    VkPresentModeKHR mode = VK_PRESENT_MODE_FIFO_KHR;
    if (!vsync) {
        if (std::find(modes.begin(), modes.end(), VK_PRESENT_MODE_MAILBOX_KHR) != modes.end()) mode = VK_PRESENT_MODE_MAILBOX_KHR;
        else if (std::find(modes.begin(), modes.end(), VK_PRESENT_MODE_IMMEDIATE_KHR) != modes.end()) mode = VK_PRESENT_MODE_IMMEDIATE_KHR;
    }
    uint32_t count = std::max(caps.minImageCount + 1, 3u);
    if (caps.maxImageCount) count = std::min(count, caps.maxImageCount);

    swapSupportsTransferSrc = (caps.supportedUsageFlags & VK_IMAGE_USAGE_TRANSFER_SRC_BIT) != 0;
    VkSwapchainCreateInfoKHR sci{VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR};
    sci.surface = surface; sci.minImageCount = count;
    sci.imageFormat = chosen.format; sci.imageColorSpace = chosen.colorSpace;
    sci.imageExtent = img; sci.imageArrayLayers = 1;
    sci.imageUsage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | (swapSupportsTransferSrc ? VK_IMAGE_USAGE_TRANSFER_SRC_BIT : 0);
    sci.imageSharingMode = VK_SHARING_MODE_EXCLUSIVE;
    sci.preTransform = transform;
    // Android drivers often only offer INHERIT; take the first mode the surface supports.
    sci.compositeAlpha = VK_COMPOSITE_ALPHA_INHERIT_BIT_KHR;
    for (VkCompositeAlphaFlagBitsKHR a : {VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR, VK_COMPOSITE_ALPHA_INHERIT_BIT_KHR,
                                          VK_COMPOSITE_ALPHA_PRE_MULTIPLIED_BIT_KHR, VK_COMPOSITE_ALPHA_POST_MULTIPLIED_BIT_KHR})
        if (caps.supportedCompositeAlpha & a) { sci.compositeAlpha = a; break; }
    sci.presentMode = mode; sci.clipped = VK_TRUE;
    sci.oldSwapchain = swapchain;
    VkSwapchainKHR newSwap;
    if (vkCreateSwapchainKHR(device, &sci, nullptr, &newSwap) != VK_SUCCESS) { LOGE("Swapchain creation failed"); return false; }
    destroySwapchain();
    swapchain = newSwap;
    swapExtent = ext; imageExtent = img; swapTransform = drawn;
    if (testTurn == 90 || testTurn == 270) swapExtent = {ext.height, ext.width};
    vkGetSwapchainImagesKHR(device, swapchain, &n, nullptr);
    swapImages.resize(n); vkGetSwapchainImagesKHR(device, swapchain, &n, swapImages.data());
    for (auto img : swapImages) {
        VkImageViewCreateInfo vci{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
        vci.image = img; vci.viewType = VK_IMAGE_VIEW_TYPE_2D; vci.format = swapFormat;
        vci.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
        VkImageView v; vkCreateImageView(device, &vci, nullptr, &v); swapViews.push_back(v);
        VkSemaphoreCreateInfo semi{VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO};
        VkSemaphore s; vkCreateSemaphore(device, &semi, nullptr, &s); renderDone.push_back(s);
    }
    swapchainDirty = false; swapSuboptimal = false; swapRebuilds++;
    swapFirstId = presentId + 1;
    LOGI("Swapchain %ux%u, %zu images, present mode %d, transform %d, format %d, %s (HDR %s)", img.width, img.height, swapImages.size(), (int)mode, (int)transform, (int)swapFormat,
         output == Output::Sdr ? "SDR" : output == Output::Pq ? "HDR10" : "scRGB", hdrOffered ? "offered" : "not offered");
    if (output == Output::Pq && hdrMetadata && vkSetHdrMetadataEXT) {
        VkHdrMetadataEXT md{VK_STRUCTURE_TYPE_HDR_METADATA_EXT};
        md.displayPrimaryRed = {0.708f, 0.292f}; md.displayPrimaryGreen = {0.170f, 0.797f}; md.displayPrimaryBlue = {0.131f, 0.046f}; md.whitePoint = {0.3127f, 0.3290f};
        md.maxLuminance = hdrPeak; md.minLuminance = 0.0001f; md.maxContentLightLevel = hdrPeak; md.maxFrameAverageLightLevel = hdrPaper;
        vkSetHdrMetadataEXT(device, 1, &swapchain, &md);
    }
    return true;
}

void VkContext::destroySwapchain() {
    for (auto v : swapViews) vkDestroyImageView(device, v, nullptr);
    for (auto s : renderDone) vkDestroySemaphore(device, s, nullptr);
    swapViews.clear(); renderDone.clear(); swapImages.clear();
    if (swapchain) vkDestroySwapchainKHR(device, swapchain, nullptr);
    swapchain = VK_NULL_HANDLE;
}

bool VkContext::recreateSwapchain() {
    if (!surface) return false;
    vkDeviceWaitIdle(device);
    return createSwapchain();
}

void VkContext::destroySurface() {
    if (!device) return;
    vkDeviceWaitIdle(device);
    destroySwapchain();
    if (surface) SDL_Vulkan_DestroySurface(instance, surface, nullptr);
    surface = VK_NULL_HANDLE;
}

bool VkContext::recreateSurface() {
    if (surface) return true;
    if (!SDL_Vulkan_CreateSurface(window, instance, nullptr, &surface)) { LOGE("Surface: %s", SDL_GetError()); return false; }
    VkBool32 present = VK_FALSE; vkGetPhysicalDeviceSurfaceSupportKHR(gpu, queueFamily, surface, &present);
    return createSwapchain();
}

vec4 VkContext::swapRotation() const {
    switch (swapTransform) {
    case VK_SURFACE_TRANSFORM_ROTATE_90_BIT_KHR: return {0, 1, -1, 0};
    case VK_SURFACE_TRANSFORM_ROTATE_180_BIT_KHR: return {-1, 0, 0, -1};
    case VK_SURFACE_TRANSFORM_ROTATE_270_BIT_KHR: return {0, -1, 1, 0};
    default: return {1, 0, 0, 1};
    }
}

bool VkContext::beginFrame(VkCommandBuffer& cmdOut) {
    if (!surface) return false;
    if (swapSuboptimal && swapchain && !swapchainDirty) {
        // Android reports this on every frame for some setups. Rebuilding means waiting for an idle GPU, so do it only
        // when the screen has really turned or changed size.
        swapSuboptimal = false;
        VkSurfaceCapabilitiesKHR caps;
        if (vkGetPhysicalDeviceSurfaceCapabilitiesKHR(gpu, surface, &caps) == VK_SUCCESS) {
            bool sized = caps.currentExtent.width != 0xFFFFFFFF;
            bool turned = (caps.currentTransform & (VK_SURFACE_TRANSFORM_IDENTITY_BIT_KHR | VK_SURFACE_TRANSFORM_ROTATE_90_BIT_KHR | VK_SURFACE_TRANSFORM_ROTATE_180_BIT_KHR | VK_SURFACE_TRANSFORM_ROTATE_270_BIT_KHR)) && caps.currentTransform != swapTransform;
            if ((sized && std::minmax(caps.currentExtent.width, caps.currentExtent.height) != std::minmax(swapExtent.width, swapExtent.height)) || (turned && !getenv("BK_TURN"))) swapchainDirty = true;
        }
    }
    if (!swapchain || swapchainDirty) { if (!recreateSwapchain()) return false; }
    FrameData& f = frames[frameIndex];
    if (presentWaitSupported && pacing && vsync && presentId >= swapFirstId + paceBehind) {
        VkResult pr = vkWaitForPresentKHR(device, swapchain, presentId - paceBehind, 100ull * 1000 * 1000); // 100 ms safety timeout
        if (pr == VK_ERROR_OUT_OF_DATE_KHR || pr == VK_ERROR_SURFACE_LOST_KHR) { swapchainDirty = true; return false; }
    }
    vkWaitForFences(device, 1, &f.fence, VK_TRUE, UINT64_MAX);

    // Free resources whose last use has finished.
    for (size_t i = 0; i < pendingDestroy.size();) {
        if (pendingDestroy[i].frame + FRAMES_IN_FLIGHT < frameCounter) { destroyBuffer(pendingDestroy[i].b); pendingDestroy[i] = pendingDestroy.back(); pendingDestroy.pop_back(); }
        else i++;
    }

    VkResult r = vkAcquireNextImageKHR(device, swapchain, UINT64_MAX, f.imageAcquired, VK_NULL_HANDLE, &imageIndex);
    if (r == VK_ERROR_OUT_OF_DATE_KHR || r == VK_ERROR_SURFACE_LOST_KHR) { swapchainDirty = true; return false; }
    if (r == VK_SUBOPTIMAL_KHR) swapSuboptimal = true;
    else if (r != VK_SUCCESS) return false;
    vkResetFences(device, 1, &f.fence);
    vkResetCommandPool(device, f.pool, 0);
    VkCommandBufferBeginInfo bi{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
    bi.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    vkBeginCommandBuffer(f.cmd, &bi);
    cmdOut = f.cmd;
    return true;
}

VkCommandBuffer VkContext::splitFrame() {
    FrameData& f = frames[frameIndex];
    vkEndCommandBuffer(f.cmd);
    VkCommandBufferSubmitInfo cbi{VK_STRUCTURE_TYPE_COMMAND_BUFFER_SUBMIT_INFO};
    cbi.commandBuffer = f.cmd;
    VkSubmitInfo2 si{VK_STRUCTURE_TYPE_SUBMIT_INFO_2};
    si.commandBufferInfoCount = 1; si.pCommandBufferInfos = &cbi;
    vkQueueSubmit2(queue, 1, &si, VK_NULL_HANDLE);
    VkCommandBufferBeginInfo bi{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
    bi.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    vkBeginCommandBuffer(f.cmd2, &bi);
    return f.cmd2;
}

void VkContext::endFrame() {
    FrameData& f = frames[frameIndex];
    vkEndCommandBuffer(f.cmd2);
    VkSemaphoreSubmitInfo wait{VK_STRUCTURE_TYPE_SEMAPHORE_SUBMIT_INFO};
    wait.semaphore = f.imageAcquired; wait.stageMask = VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT | VK_PIPELINE_STAGE_2_TRANSFER_BIT;
    VkSemaphoreSubmitInfo signal{VK_STRUCTURE_TYPE_SEMAPHORE_SUBMIT_INFO};
    signal.semaphore = renderDone[imageIndex]; signal.stageMask = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT;
    VkCommandBufferSubmitInfo cbi{VK_STRUCTURE_TYPE_COMMAND_BUFFER_SUBMIT_INFO};
    cbi.commandBuffer = f.cmd2;
    VkSubmitInfo2 si{VK_STRUCTURE_TYPE_SUBMIT_INFO_2};
    si.waitSemaphoreInfoCount = 1; si.pWaitSemaphoreInfos = &wait;
    si.commandBufferInfoCount = 1; si.pCommandBufferInfos = &cbi;
    si.signalSemaphoreInfoCount = 1; si.pSignalSemaphoreInfos = &signal;
    double tp = nowMs();
    vkQueueSubmit2(queue, 1, &si, f.fence);

    VkPresentInfoKHR pi{VK_STRUCTURE_TYPE_PRESENT_INFO_KHR};
    pi.waitSemaphoreCount = 1; pi.pWaitSemaphores = &renderDone[imageIndex];
    pi.swapchainCount = 1; pi.pSwapchains = &swapchain; pi.pImageIndices = &imageIndex;
    VkPresentIdKHR pidInfo{VK_STRUCTURE_TYPE_PRESENT_ID_KHR};
    uint64_t thisId = presentId + 1;
    if (presentWaitSupported) { pidInfo.swapchainCount = 1; pidInfo.pPresentIds = &thisId; pi.pNext = &pidInfo; }
    VkResult r = vkQueuePresentKHR(queue, &pi);
    g_prof.present = (float)(nowMs() - tp);
    if (presentWaitSupported && r >= 0) presentId = thisId;
    if (r == VK_SUBOPTIMAL_KHR) swapSuboptimal = true;
    if (r == VK_ERROR_OUT_OF_DATE_KHR || r == VK_ERROR_SURFACE_LOST_KHR) swapchainDirty = true;
    frameIndex = (frameIndex + 1) % FRAMES_IN_FLIGHT;
    frameCounter++;
}

Buffer VkContext::createBuffer(VkDeviceSize size, VkBufferUsageFlags usage, bool hostVisible) {
    Buffer b; b.size = size;
    VkBufferCreateInfo bci{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
    if (rayQuery && (usage & (VK_BUFFER_USAGE_VERTEX_BUFFER_BIT | VK_BUFFER_USAGE_INDEX_BUFFER_BIT))) usage |= VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT | VK_BUFFER_USAGE_ACCELERATION_STRUCTURE_BUILD_INPUT_READ_ONLY_BIT_KHR | VK_BUFFER_USAGE_STORAGE_BUFFER_BIT;
    bci.size = size; bci.usage = usage;
    VmaAllocationCreateInfo aci{};
    aci.usage = VMA_MEMORY_USAGE_AUTO;
    if (hostVisible) aci.flags = VMA_ALLOCATION_CREATE_HOST_ACCESS_SEQUENTIAL_WRITE_BIT | VMA_ALLOCATION_CREATE_MAPPED_BIT;
    VmaAllocationInfo info{};
    if (vmaCreateBuffer(allocator, &bci, &aci, &b.buf, &b.alloc, &info) != VK_SUCCESS) { LOGE("Buffer alloc failed (%llu bytes)", (unsigned long long)size); return {}; }
    b.mapped = info.pMappedData;
    return b;
}

void VkContext::destroyBuffer(Buffer& b) {
    if (b.buf) vmaDestroyBuffer(allocator, b.buf, b.alloc);
    b = {};
}

void VkContext::deferDestroy(Buffer b) { if (b.buf) pendingDestroy.push_back({b, frameCounter}); }

void VkContext::immediateSubmit(const std::function<void(VkCommandBuffer)>& fn) {
    VkCommandBufferAllocateInfo cai{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
    cai.commandPool = uploadPool; cai.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY; cai.commandBufferCount = 1;
    VkCommandBuffer cmd; vkAllocateCommandBuffers(device, &cai, &cmd);
    VkCommandBufferBeginInfo bi{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
    bi.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    vkBeginCommandBuffer(cmd, &bi);
    fn(cmd);
    vkEndCommandBuffer(cmd);
    VkSubmitInfo si{VK_STRUCTURE_TYPE_SUBMIT_INFO};
    si.commandBufferCount = 1; si.pCommandBuffers = &cmd;
    vkQueueSubmit(queue, 1, &si, uploadFence);
    vkWaitForFences(device, 1, &uploadFence, VK_TRUE, UINT64_MAX);
    vkResetFences(device, 1, &uploadFence);
    vkFreeCommandBuffers(device, uploadPool, 1, &cmd);
}

Buffer VkContext::createStaticBuffer(const void* data, VkDeviceSize size, VkBufferUsageFlags usage) {
    Buffer staging = createBuffer(size, VK_BUFFER_USAGE_TRANSFER_SRC_BIT, true);
    memcpy(staging.mapped, data, size);
    vmaFlushAllocation(allocator, staging.alloc, 0, VK_WHOLE_SIZE);
    Buffer b = createBuffer(size, usage | VK_BUFFER_USAGE_TRANSFER_DST_BIT, false);
    immediateSubmit([&](VkCommandBuffer cmd) {
        VkBufferCopy c{0, 0, size};
        vkCmdCopyBuffer(cmd, staging.buf, b.buf, 1, &c);
    });
    destroyBuffer(staging);
    return b;
}

Image VkContext::createImage(uint32_t w, uint32_t h, VkFormat fmt, VkImageUsageFlags usage, VkImageAspectFlags aspect, VkSampleCountFlagBits samples) {
    Image i; i.w = w; i.h = h; i.format = fmt;
    VkImageCreateInfo ici{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
    ici.imageType = VK_IMAGE_TYPE_2D; ici.format = fmt; ici.extent = {w, h, 1};
    ici.mipLevels = 1; ici.arrayLayers = 1; ici.samples = samples;
    ici.tiling = VK_IMAGE_TILING_OPTIMAL; ici.usage = usage;
    VmaAllocationCreateInfo aci{}; aci.usage = VMA_MEMORY_USAGE_AUTO;
    if (vmaCreateImage(allocator, &ici, &aci, &i.img, &i.alloc, nullptr) != VK_SUCCESS) { LOGE("Image alloc failed %ux%u", w, h); return {}; }
    VkImageViewCreateInfo vci{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
    vci.image = i.img; vci.viewType = VK_IMAGE_VIEW_TYPE_2D; vci.format = fmt;
    vci.subresourceRange = {aspect, 0, 1, 0, 1};
    vkCreateImageView(device, &vci, nullptr, &i.view);
    return i;
}

Image VkContext::createVolume(uint32_t w, uint32_t h, uint32_t d, VkFormat fmt) {
    Image i; i.w = w; i.h = h; i.format = fmt;
    VkImageCreateInfo ici{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
    ici.imageType = VK_IMAGE_TYPE_3D; ici.format = fmt; ici.extent = {w, h, d}; ici.mipLevels = 1; ici.arrayLayers = 1; ici.samples = VK_SAMPLE_COUNT_1_BIT;
    ici.tiling = VK_IMAGE_TILING_OPTIMAL; ici.usage = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
    VmaAllocationCreateInfo aci{}; aci.usage = VMA_MEMORY_USAGE_AUTO;
    if (vmaCreateImage(allocator, &ici, &aci, &i.img, &i.alloc, nullptr) != VK_SUCCESS) { LOGE("Volume alloc failed"); return {}; }
    VkImageViewCreateInfo vci{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
    vci.image = i.img; vci.viewType = VK_IMAGE_VIEW_TYPE_3D; vci.format = fmt; vci.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
    vkCreateImageView(device, &vci, nullptr, &i.view);
    return i;
}

void VkContext::destroyImage(Image& i) {
    if (i.view) vkDestroyImageView(device, i.view, nullptr);
    if (i.img) vmaDestroyImage(allocator, i.img, i.alloc);
    i = {};
}

void VkContext::uploadImage(Image& img, const void* data, size_t bytes) {
    Buffer staging = createBuffer(bytes, VK_BUFFER_USAGE_TRANSFER_SRC_BIT, true);
    memcpy(staging.mapped, data, bytes);
    vmaFlushAllocation(allocator, staging.alloc, 0, VK_WHOLE_SIZE);
    immediateSubmit([&](VkCommandBuffer cmd) {
        imageBarrier(cmd, img.img, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                     VK_PIPELINE_STAGE_2_NONE, 0, VK_PIPELINE_STAGE_2_TRANSFER_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT);
        VkBufferImageCopy c{};
        c.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
        c.imageExtent = {img.w, img.h, 1};
        vkCmdCopyBufferToImage(cmd, staging.buf, img.img, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &c);
        imageBarrier(cmd, img.img, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                     VK_PIPELINE_STAGE_2_TRANSFER_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT,
                     VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_2_VERTEX_SHADER_BIT, VK_ACCESS_2_SHADER_READ_BIT);
    });
    destroyBuffer(staging);
}

VkShaderModule VkContext::createShader(const uint32_t* code, size_t bytes) {
    VkShaderModuleCreateInfo ci{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};
    ci.codeSize = bytes; ci.pCode = code;
    VkShaderModule m = VK_NULL_HANDLE;
    VK_CHECK(vkCreateShaderModule(device, &ci, nullptr, &m));
    return m;
}

void VkContext::imageBarrier(VkCommandBuffer cmd, VkImage img, VkImageLayout from, VkImageLayout to,
                             VkPipelineStageFlags2 srcStage, VkAccessFlags2 srcAccess,
                             VkPipelineStageFlags2 dstStage, VkAccessFlags2 dstAccess, VkImageAspectFlags aspect) {
    VkImageMemoryBarrier2 b{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2};
    b.srcStageMask = srcStage; b.srcAccessMask = srcAccess;
    b.dstStageMask = dstStage; b.dstAccessMask = dstAccess;
    b.oldLayout = from; b.newLayout = to;
    b.srcQueueFamilyIndex = b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    b.image = img; b.subresourceRange = {aspect, 0, 1, 0, 1};
    VkDependencyInfo di{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
    di.imageMemoryBarrierCount = 1; di.pImageMemoryBarriers = &b;
    vkCmdPipelineBarrier2(cmd, &di);
}

void VkContext::shutdown() {
    if (!device) return;
    vkDeviceWaitIdle(device);
    for (auto& p : pendingDestroy) destroyBuffer(p.b);
    pendingDestroy.clear();
    for (auto& f : frames) {
        vkDestroyCommandPool(device, f.pool, nullptr);
        vkDestroyFence(device, f.fence, nullptr);
        vkDestroySemaphore(device, f.imageAcquired, nullptr);
    }
    vkDestroyCommandPool(device, uploadPool, nullptr);
    vkDestroyFence(device, uploadFence, nullptr);
    destroySwapchain();
    vmaDestroyAllocator(allocator);
    vkDestroyDevice(device, nullptr);
    if (surface) SDL_Vulkan_DestroySurface(instance, surface, nullptr);
    if (debugMessenger) vkDestroyDebugUtilsMessengerEXT(instance, debugMessenger, nullptr);
    vkDestroyInstance(instance, nullptr);
    device = VK_NULL_HANDLE;
}
