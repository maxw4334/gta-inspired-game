#pragma once
#include "render/vk.h"
#include "render/mesh.h"
#include "core/lighting.h"

// A stretch of a big mesh: the triangles in one square of ground.
struct MeshPart { uint32_t first, count; vec3 center; float radius; };
struct GpuMesh {
    std::vector<MeshPart> parts; // empty: it is always drawn whole
    Buffer vbuf, ibuf;
    uint32_t indexCount = 0, firstIndex = 0;
    bool leafy = false;         // leaves and what people hold: rays don't look for these
    bool sharedIndices = false; // the index buffer belongs to another mesh
    vec3 center{0};   // bounding sphere in mesh space
    float radius = 0;
};

// One person: bone matrices (3x4 rows, camera-relative), colours and a few numbers. Mirrors shaders/skin.glsl.
constexpr int MAX_SKIN_BONES = 32;
struct SkinInstance {
    vec4 bones[MAX_SKIN_BONES * 3];
    vec4 palette[8];
    vec4 params[10]; // blink..., style..., then what makes this body its own (shaders/skin.glsl)
};
constexpr uint32_t MAX_SKINS = 192;

constexpr int MAX_LAMP_SHADOWS = 9, MAX_CAR_LIGHTS = 8, MAX_GLINTS = 8;
constexpr int SHADE_CELLS = 48; constexpr float SHADE_CELL = 2.f; // the ground round the camera in squares: which lamps throw a shadow there
enum LocalTile { TILE_HEAD = MAX_LAMP_SHADOWS, TILE_SPOT, TILE_CONTACT, TILE_COUNT }; // the lamps come first; 4 x 3 in one picture

struct Lighting {
    vec3 sunDir{0, 1, 0};
    vec3 sunColor{1};
    float sunVisible = 1;
    vec3 zenith{0.2f, 0.4f, 0.8f}, horizon{0.6f, 0.7f, 0.9f};
    vec3 ambientSky{0.3f}, ambientGround{0.2f};
    float fogDensity = 0.0004f, fogFalloff = 0.01f;
    vec3 moonDir{0, -1, 0};
    float moonIntensity = 0;
    float night = 0;       // 0 day .. 1 full night (stars)
    float cityLights = 0;  // windows/streetlights on
    float exposure = 1;
    float eye = 1;         // how far the eye has yet to get used to the light where it is (1 = done)
    float wetness = 0;
    float clouds = 0;
    // weather (see game/weather.h)
    vec2 wind{0};            // ground wind m/s (world xz)
    float windStrength = 0;  // 0..1
    float flash = 0;         // lightning brightening 0..1
    vec2 cloudOffset{0};     // integrated cloud drift (m)
    float rain = 0;          // rain at the camera 0..1 (streak density)
    float rainVisible = 1;   // 0 indoors: no streaks
    float storm = 0;         // storminess at the camera 0..1
    vec3 strikePos{0};       // world position of the latest lightning strike
    float waveScale = 1;     // sea state
    vec3 pointPos{0};        // one dynamic point light (explosion / muzzle flash / fire)
    vec3 pointColor{0};
    float pointRadius = 0;   // 0 = off
    // a searchlight (police helicopter): world position, direction, cos of the cone half-angle, intensity (0 = off)
    vec3 spotPos{0}, spotDir{0, -1, 0};
    float spotCos = 0.97f, spotIntensity = 0;
    // Street lamps near the player, which cast shadows of whoever stands or drives under them. The light itself is in the
    // night map (world/nightlight.cpp), so these repeat its figures: amp / h2 as in Canvas::splat, strength fades one in or out.
    struct Lamp { vec3 pos{0}; float amp = 1, h2 = 52; vec3 colour{1}; };
    std::vector<Lamp> lamps;                  // every one near the camera; the renderer picks those whose shadows and reflections can be seen
    // Other people's cars: headlights, and the red of the brake lamps on the road behind.
    struct Car { vec3 pos{0}, dir{0, 0, 1}; float half = 2.2f, head = 0, brake = 0; };
    std::vector<Car> cars;                    // up to MAX_CAR_LIGHTS
    // walk-in interior near the player: everything inside this box gets indoor light (no sun/sky, no rain)
    bool hasInterior = false, workshop = false; vec3 interiorMin{0}, interiorMax{0};
};

struct CameraView {
    dvec3 pos{0};
    vec3 forward{0, 0, -1}, up{0, 1, 0};
    float fovY = 1.0f;
    float nearZ = 0.15f;
};

struct Headlight { bool on = false; float power = 1.f; vec3 relPos{0}; vec3 dir{0, 0, -1}; };

// Vertex for the 2D overlay (HUD, touch controls, minimap).
struct UIVertex { float x, y, u, v, tu, tv; uint8_t col[4]; uint8_t mode[4]; };

struct QualitySettings {
    float renderScale = 1.0f;
    uint32_t shadowSize = 2048;   // per cascade
    float viewDistance = 2600.f;
    float shadowDistance = 260.f;
    float cascade0 = 45.f;
    uint32_t localShadow = 1024; // shadows of lamps and headlights, and under feet and cars: size of each (0: none)
    int carLights = 8;           // cars near the player that light the road
    float carDetail = 60.f;    // metres within which cars show their full model, windows and people
    uint32_t rainDrops = 9000; // streaks at full rain intensity
    uint32_t msaa = 1;         // 1, 2, 4 or 8 samples for the scene
    bool fxaa = false;         // post-process edge smoothing (with msaa == 1)
    bool bloom = true, vignette = true;
    // Desktops only, and only without MSAA (needs to know what is in each pixel):
    bool taa = false;          // temporal anti-aliasing: each frame drawn a fraction of a pixel off, laid over the ones before
    float sharpness = 0.5f;    // 0..1, with taa
    int ssr = 0, gi = 0;       // reflections of what is in the picture, bounced light: 0 off, 1 low, 2 high
    bool rtReflections = false, rtShadows = false; // rays through the triangles, where the graphics card can; budgetFps: how fast they must let the game run (0: whatever they cost)
    int budgetFps = 0;
    bool autoScale = false;    // lower the render scale (from renderScale down to half) to hold autoTargetMs on the GPU
    float autoTargetMs = 13.5f;
    float holdMs = 0;          // a fixed scale gives way a little (to 3/4) while frames take longer than this (0: never)
    float grass = 0;          // blades of grass out to this many metres (0: none)
    int streets = 2;          // trees and parked cars: 0 light, 1 full on a phone, 2 full
    bool fineSky = true;      // clouds with depth
    bool shadowsInOnePass = false; // phones: both halves of the map in one pass over all of it, nothing kept from the frame before. Half a map at a time flickered with every camera move on an S26 Ultra
    int farShadowEvery = 1;    // redraw the far shadow cascade every n-th frame
};

class Renderer {
public:
    bool init(VkContext* ctx, const QualitySettings& q);
    void shutdown();

    GpuMesh* createMesh(const MeshBuilder& mb);
    void destroyMesh(GpuMesh* m);
    GpuMesh* shareMesh(const GpuMesh* m);                                 // same triangles, vertices of its own (updateVertices)
    void updateVertices(GpuMesh* m, const std::vector<Vertex>& v);        // no waiting: the old ones go once the GPU is done with them

    void setHeightmap(const std::vector<uint16_t>& halfHeights, uint32_t n, float origin, float size, float waterLevel);
    void setNightLight(const std::vector<uint32_t>& rgba, uint32_t n); // lamplight on the ground (world/nightlight.cpp)
    void setMapImage(const std::vector<uint32_t>& rgba, uint32_t w, uint32_t h);
    // Weather field (RGBA8 n×n: cloud, rain, wetness, storm) covering [origin, origin+size]² in world xz.
    // Copied now, uploaded inside the next frame's command buffer.
    void setWeatherMap(const uint8_t* rgba, uint32_t n, float origin, float size);

    // The city in blocks round the camera (world/voxels.h), for bounced light. corner: world position of the first block.
    void setVoxels(std::vector<uint32_t>&& rgba, uint32_t nx, uint32_t ny, uint32_t nz, float size, dvec3 corner);

    // Per-frame submission. Instances are camera-relative.
    // fade: may it come within a metre of the camera (0 no, 1 yes, -1 decide from its size)? Those are drawn with a version of
    // the shader that dissolves what blocks the view, which costs more. key: distance used to draw near things first (-1: work it out).
    void draw(GpuMesh* mesh, const InstanceData& inst, bool castShadow = true, int fade = -1, float key = -1.f);
    void castsInLamplight(GpuMesh* mesh = nullptr) { if (!items.empty()) items.back().post = mesh ? mesh : items.back().mesh; } // the thing just drawn is a post, a sign or a tree (mesh: a simpler stand-in)
    void drawShadow(GpuMesh* mesh, const InstanceData& inst); // casts a shadow without being seen itself (simpler stand-ins)
    // See-through surfaces (materials 20 window, 21 tyre mark, 22 puff): blended after everything solid, far to near.
    void drawTrans(GpuMesh* mesh, const InstanceData& inst);
    // What moves: name it before drawing its parts (any address that stays the same), nullptr when done, so that the picture knows how it
    // has moved since the last frame. The first part drawn stands for the whole. Things drawn without a name stand still.
    void mover(const void* key) { moverKey = key; }
    // People: add the skeleton once, then draw any number of parts with it. relCenter / radius bound the whole person.
    int addSkin(const SkinInstance& s, vec3 relCenter, float radius); // -1 when full
    void drawSkin(GpuMesh* mesh, GpuMesh* shadowMesh, int skin);
    std::vector<UIVertex>& ui() { return uiVerts; }
    // The picture on the screens of cars (MAT_EMISSIVE 40): drawn with the same brush, redrawn whenever anything is put in here.
    static constexpr uint32_t SCREEN_W = 1024, SCREEN_H = 768;
    std::vector<UIVertex>& carScreen() { return screenVerts; }
    void (*overlay)(VkCommandBuffer) = nullptr; // drawn last, straight onto the screen (the World Builder's windows)

    // Records and presents a frame. Returns false if nothing was drawn.
    bool renderFrame(const CameraView& cam, const Lighting& light, const Headlight& head, float time);

    // Captures the next presented frame to a PNG (debug / testing).
    void requestScreenshot(const std::string& path) { screenshotPath = path; }

    // The undersea tunnel: where its ramps start, half width, and how far each ramp runs before the roof begins.
    void setTunnel(vec2 a, vec2 b, float half, float cut) { tunnelA = a; tunnelB = b; tunnelHalf = half; tunnelCut = cut; }
    vec2 tunnelA{0}, tunnelB{0}; float tunnelHalf = 0, tunnelCut = 0;
    VkExtent2D screenSize() const { return ctx->swapExtent; }
    // Change quality at runtime (rebuilds whatever the change needs: targets, shadow map, pipelines).
    VkFormat pipeSwapFormat = VK_FORMAT_UNDEFINED; // what the last pass was built for
    void applyQuality(const QualitySettings& q);
    uint32_t maxMsaa() const;
    QualitySettings quality;
    mat4 lastViewProj{1.f};
    int drawCalls = 0;
    VkContext* context() const { return ctx; }
    uint64_t trianglesDrawn = 0;
    float currentScale() const { return liveScale; } // render scale in use (moves when autoScale is on)

private:
    VkContext* ctx = nullptr;
    VkDescriptorSetLayout setLayout = VK_NULL_HANDLE;
    VkDescriptorPool descPool = VK_NULL_HANDLE;
    VkDescriptorSet sets[FRAMES_IN_FLIGHT]{};
    VkPipelineLayout meshLayout = VK_NULL_HANDLE, shadowLayout = VK_NULL_HANDLE, waterLayout = VK_NULL_HANDLE,
                     postLayout = VK_NULL_HANDLE, uiLayout = VK_NULL_HANDLE;
    VkPipeline meshPipe = VK_NULL_HANDLE, skinPipe = VK_NULL_HANDLE, skinShadowPipe = VK_NULL_HANDLE, shadowPipe = VK_NULL_HANDLE, skyPipe = VK_NULL_HANDLE,
               waterPipe = VK_NULL_HANDLE, waterCutPipe = VK_NULL_HANDLE, tonemapPipe = VK_NULL_HANDLE, uiPipe = VK_NULL_HANDLE, screenPipe = VK_NULL_HANDLE,
               rainPipe = VK_NULL_HANDLE, transPipe = VK_NULL_HANDLE, meshSolidPipe = VK_NULL_HANDLE, skinSolidPipe = VK_NULL_HANDLE,
               cloudPipe = VK_NULL_HANDLE, domePipe = VK_NULL_HANDLE, bloomPrePipe = VK_NULL_HANDLE, bloomXPipe = VK_NULL_HANDLE, bloomYPipe = VK_NULL_HANDLE;
    VkPipelineLayout rainLayout = VK_NULL_HANDLE, skinShadowLayout = VK_NULL_HANDLE;
    VkSampler linearClamp = VK_NULL_HANDLE, shadowSampler = VK_NULL_HANDLE, linearRepeat = VK_NULL_HANDLE;

    Buffer ubo[FRAMES_IN_FLIGHT];
    Buffer instanceBuf[FRAMES_IN_FLIGHT];
    Buffer uiBuf[FRAMES_IN_FLIGHT], screenBuf[FRAMES_IN_FLIGHT]; size_t screenCapacity = 0;
    Buffer skinBuf[FRAMES_IN_FLIGHT];      // SkinInstance[MAX_SKINS]
    Buffer skinIndexBuf[FRAMES_IN_FLIGHT]; // per-instance vertex data: which skin
    uint32_t skinIndexCapacity = 0;
    std::vector<SkinInstance> skins;
    std::vector<vec4> skinBounds;
    struct SkinItem { GpuMesh* mesh; uint32_t skin; };
    std::vector<SkinItem> skinItems, skinShadowItems;
    size_t instanceCapacity = 0, uiCapacity = 0;

    Image hdr, hdrMsaa, depth, shadowMap, localMap, heightTex, nightTex, mapTex, weatherTex, noiseTex, cloudTex, domeTex, screenTex, bloomTex[2];
    struct { dvec3 from[2]{}; int half = 0, strip = -1; vec3 sun{0}; float cover = -1; bool drawn = false; } dome; // which picture of the clouds is shown, and how far the next one has got
    float liveScale = 1.f, scaleTimer = 0; double scaleGpu = 0, scaleFrame = 0; int scaleFrames = 0;
    VkQueryPool queries = VK_NULL_HANDLE; bool queryUsed[FRAMES_IN_FLIGHT]{};
    struct Cascade { mat4 vp{1.f}; dvec3 cam{0}, mid{0}; bool valid = false; } cascades[2]; // as last drawn
    uint64_t frameNo = 0;
    void readTimers();
    void updateScale();
    Buffer weatherStaging[FRAMES_IN_FLIGHT];
    std::vector<uint8_t> weatherPixels;
    float mapRain = 0; // heaviest rain anywhere on the map
    bool weatherDirty = false, weatherInitialized = false;
    float weatherOrigin = -4096.f, weatherSize = 8192.f;
    bool shadowInitialized = false, localInitialized = false, wasMoon = false;
    void createLocalMap();
    GpuMesh* waterGrid = nullptr;
    float waterLevel = 0, heightOrigin = -2048.f, heightSize = 4096.f;

    struct DrawItem { GpuMesh* mesh; InstanceData inst; bool shadow; int8_t fade = -1; bool seen = true; float key = -1.f; GpuMesh* post = nullptr; int moved = -1; };
    // ---- Desktops: motion, normals and what comes after the world is drawn (renderer_rich.cpp) ----
    struct Rows { vec4 r[3]; };                           // camera-relative placement
    struct Moved { const void* key; GpuMesh* mesh; int nth; Rows at; }; // a part of something that moves
    const void* moverKey = nullptr;
    class Rays* rays = nullptr; bool tracing = false; lighting::Budget rayBudget; float rayShare = 1; // rays.cpp; share: how many the frame rate leaves room for, 0.25..1
    void richTrace(VkCommandBuffer cmd, struct GlobalsUBO& u, dvec3 cam);
    std::vector<Moved> moved, movedBefore;                // this frame's and the last one's, in the order drawn
    std::vector<SkinInstance> skinsBefore; std::vector<vec4> skinBoundsBefore;
    std::vector<Rows> itemWas;                            // by DrawItem::moved
    dvec3 camBefore{0}; vec3 lookBefore{0}; mat4 steadyBefore{1.f}; float timeBefore = 0; bool haveBefore = false;
    bool rich = false, richMirror = false;                // the pipelines and images in use write surface data; and reflections apart
    bool wantRich(const QualitySettings& q) const;
    Image motion, surface, mirror, fresh, history[FRAMES_IN_FLIGHT]; bool historyValid = false;
    Image traced, settled[FRAMES_IN_FLIGHT]; bool settledValid = false; vec2 settledArea{1}; uint32_t lightPer = 2, tracedPer = 2; // reflections: raw, laid over each other; drawn pixels to one of theirs
    Buffer wasBuf[FRAMES_IN_FLIGHT];                      // Rows for each instance of the main pass
    Image base, lightRaw, light[FRAMES_IN_FLIGHT], probes[FRAMES_IN_FLIGHT][6], voxelTex; bool richLight = false, probesValid = false;
    std::vector<uint32_t> voxelPixels; glm::uvec3 voxelDim{0}; float voxelSize = 2; dvec3 voxelCorner{0}, probeCorner{0}; bool voxelDirty = false, voxelReady = false; Buffer voxelStaging[FRAMES_IN_FLIGHT];
    void richUpdateLight(VkCommandBuffer cmd, dvec3 cam, struct GlobalsUBO& u); // blocks and probes, before the world is drawn
    void richProbes(VkCommandBuffer cmd);
    VkDescriptorSetLayout richSetLayout = VK_NULL_HANDLE; VkDescriptorPool richPool = VK_NULL_HANDLE; VkDescriptorSet richSets[FRAMES_IN_FLIGHT]{};
    VkPipelineLayout richLayout = VK_NULL_HANDLE; VkPipeline taaPipe = VK_NULL_HANDLE, ssrPipe = VK_NULL_HANDLE, settlePipe = VK_NULL_HANDLE, mirrorPipe = VK_NULL_HANDLE, viewPipe = VK_NULL_HANDLE, probePipe = VK_NULL_HANDLE, lightPipe = VK_NULL_HANDLE, lightSettlePipe = VK_NULL_HANDLE, bouncePipe = VK_NULL_HANDLE; VkSampler pointClamp = VK_NULL_HANDLE;
    void richInit(); void richShutdown(); void richDescriptors();
    void matchSkins(SkinInstance* to, dvec3 cam);
    void matchMovers(dvec3 cam);                          // where everything was in the last frame
    void keepForNext(const CameraView& cam, const mat4& steady, float time);
    void richPipelines(VkShaderModule fullScreen); void richTargets(uint32_t w, uint32_t h); void richDestroyTargets(); void richDestroyPipelines();
    void richReflect(VkCommandBuffer cmd, VkExtent2D ext, float nearZ); // between the solid world and what can be seen through
    void richPass(VkCommandBuffer cmd, std::initializer_list<Image*> out, uint32_t w, uint32_t h, VkPipeline pipe, const void* push, uint32_t bytes, bool keep = false);
    std::vector<DrawItem> items, transItems;
    std::vector<UIVertex> uiVerts, screenVerts;
    std::string screenshotPath;

    bool createTargets();
    void destroyTargets();
    void updateDescriptors();
    bool createPipelines();
    void destroyPipelines();
    void buildWaterGrid();
    void saveScreenshot(VkCommandBuffer cmd);
    Buffer shotBuf;
    bool shotPending = false;
    std::string shotPendingPath;
    uint64_t shotFrame = 0;
    void finishScreenshot();
};
