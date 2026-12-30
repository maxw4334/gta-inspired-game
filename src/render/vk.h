#pragma once
// Vulkan 1.3 context: instance/device/swapchain plus small resource helpers.
#include <volk.h>
#include <vk_mem_alloc.h>
#include "core/common.h"
#include <functional>

struct SDL_Window;

#define VK_CHECK(x) do { VkResult r_ = (x); if (r_ != VK_SUCCESS) { LOGE("Vulkan error %d at %s:%d", (int)r_, __FILE__, __LINE__); } } while (0)

struct Buffer {
    VkBuffer buf = VK_NULL_HANDLE;
    VmaAllocation alloc = nullptr;
    void* mapped = nullptr;
    VkDeviceSize size = 0;
};

struct Image {
    VkImage img = VK_NULL_HANDLE;
    VkImageView view = VK_NULL_HANDLE;
    VmaAllocation alloc = nullptr;
    VkFormat format = VK_FORMAT_UNDEFINED;
    uint32_t w = 0, h = 0;
};

constexpr int FRAMES_IN_FLIGHT = 2;

struct FrameData {
    VkCommandPool pool = VK_NULL_HANDLE;
    VkCommandBuffer cmd = VK_NULL_HANDLE;
    VkCommandBuffer cmd2 = VK_NULL_HANDLE; // the part that touches the swapchain image
    VkFence fence = VK_NULL_HANDLE;
    VkSemaphore imageAcquired = VK_NULL_HANDLE;
};

class VkContext {
public:
    bool init(SDL_Window* window, bool validation);
    void shutdown();

    // Android lifecycle: the surface disappears when the app goes to background.
    void destroySurface();
    bool recreateSurface();
    bool recreateSwapchain();
    bool hasSurface() const { return surface != VK_NULL_HANDLE; }

    // Returns false if the frame should be skipped (minimized / out of date).
    bool beginFrame(VkCommandBuffer& cmdOut);
    // Hands everything recorded so far to the GPU and returns the buffer for the rest: only the rest has to wait
    // until the screen gives back an image, so the GPU can start on the world straight away.
    VkCommandBuffer splitFrame();
    void endFrame();

    Buffer createBuffer(VkDeviceSize size, VkBufferUsageFlags usage, bool hostVisible);
    void destroyBuffer(Buffer& b);
    // Uploads through a staging buffer, blocking. Only for load-time data.
    Buffer createStaticBuffer(const void* data, VkDeviceSize size, VkBufferUsageFlags usage);
    Image createImage(uint32_t w, uint32_t h, VkFormat fmt, VkImageUsageFlags usage, VkImageAspectFlags aspect, VkSampleCountFlagBits samples = VK_SAMPLE_COUNT_1_BIT);
    Image createVolume(uint32_t w, uint32_t h, uint32_t d, VkFormat fmt);  // three-dimensional, to be read; filled by copying
    void destroyImage(Image& i);
    void uploadImage(Image& img, const void* data, size_t bytes); // whole mip 0, leaves SHADER_READ_ONLY
    void immediateSubmit(const std::function<void(VkCommandBuffer)>& fn);
    void deferDestroy(Buffer b); // destroy after frames in flight have finished

    VkShaderModule createShader(const uint32_t* code, size_t bytes);

    static void imageBarrier(VkCommandBuffer cmd, VkImage img, VkImageLayout from, VkImageLayout to,
                             VkPipelineStageFlags2 srcStage, VkAccessFlags2 srcAccess,
                             VkPipelineStageFlags2 dstStage, VkAccessFlags2 dstAccess,
                             VkImageAspectFlags aspect = VK_IMAGE_ASPECT_COLOR_BIT);

    SDL_Window* window = nullptr;
    VkInstance instance = VK_NULL_HANDLE;
    VkDebugUtilsMessengerEXT debugMessenger = VK_NULL_HANDLE;
    VkSurfaceKHR surface = VK_NULL_HANDLE;
    VkPhysicalDevice gpu = VK_NULL_HANDLE;
    VkPhysicalDeviceProperties gpuProps{};
    VkDevice device = VK_NULL_HANDLE;
    VkQueue queue = VK_NULL_HANDLE;
    uint32_t queueFamily = 0;
    VmaAllocator allocator = nullptr;

    VkSwapchainKHR swapchain = VK_NULL_HANDLE;
    VkFormat swapFormat = VK_FORMAT_B8G8R8A8_UNORM;
    // How the last pass writes its colours. Sdr: gamma 2.2; Pq: HDR10 (BT.2020, absolute brightness); Linear: scRGB, 1.0 = 80 nits.
    enum class Output { Sdr, Pq, Linear };
    Output output = Output::Sdr;
    bool hdrOffered = false;     // the screen takes HDR pictures at the moment
    bool wantHdr = false;
    void setHdr(bool on) { if (on != wantHdr) { wantHdr = on; if (hdrOffered) swapchainDirty = true; } }
    float hdrPeak = 1000.f, hdrPaper = 200.f; // nits: the brightest light, and white as in menus and paper
    VkExtent2D swapExtent{};     // as the player sees it
    VkExtent2D imageExtent{};    // of the swapchain images: sides swapped when the panel is mounted a quarter turn round
    // Phones scan their panel out in portrait. Drawing the last pass already turned saves the system turning every frame.
    VkSurfaceTransformFlagBitsKHR swapTransform = VK_SURFACE_TRANSFORM_IDENTITY_BIT_KHR;
    vec4 swapRotation() const;   // 2x2 matrix (columns xy, zw) from the picture's clip space to the image's
    std::vector<VkImage> swapImages;
    std::vector<VkImageView> swapViews;
    std::vector<VkSemaphore> renderDone; // one per swapchain image
    bool swapSupportsTransferSrc = false;
    bool vsync = true;
    // Frame pacing with VK_KHR_present_wait: before starting a frame, wait until the previous one is on screen.
    // Keeps frame delivery even (and latency low) under FIFO, where borderless windows on Windows otherwise jitter.
    bool presentWaitSupported = false;
    bool pacing = true;
    uint64_t paceBehind = 0;     // 1: wait for the frame before the last instead (the GPU is busy most of the time)
    uint64_t presentId = 0;      // last id presented
    uint64_t swapFirstId = 1;    // first id presented on the current swapchain
    void setVsync(bool on) { if (on != vsync) { vsync = on; swapchainDirty = true; } }
    bool swapchainDirty = false;
    bool swapSuboptimal = false; // the system says the swapchain could fit better: worth a look, not a rebuild by itself
    int swapRebuilds = 0;

    FrameData frames[FRAMES_IN_FLIGHT];
    uint32_t frameIndex = 0;   // which FrameData
    uint64_t frameCounter = 0;
    uint32_t imageIndex = 0;   // current swapchain image
    VkFormat depthFormat = VK_FORMAT_D32_SFLOAT, shadowFormat = VK_FORMAT_D32_SFLOAT; // the second one can be read smoothed
    bool rayQuery = false;        // the graphics card can follow rays (not looked for on phones)
    bool canWriteSurface = false; // several images at once, each blended its own way
    bool sceneFloat16 = false;   // the screen can show finer steps than hdrFormat holds
    VkFormat smallHdrFormat = VK_FORMAT_B10G11R11_UFLOAT_PACK32;
    VkFormat hdrFormat = VK_FORMAT_B10G11R11_UFLOAT_PACK32;

    VkCommandPool uploadPool = VK_NULL_HANDLE;
    VkFence uploadFence = VK_NULL_HANDLE;

private:
    struct Pending { Buffer b; uint64_t frame; };
    std::vector<Pending> pendingDestroy;
    bool createSwapchain();
    bool hdrMetadata = false;
    void destroySwapchain();
};
