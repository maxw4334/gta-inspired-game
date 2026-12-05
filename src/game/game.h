#pragma once
#include "render/renderer.h"
#include "platform/input.h"
#include "world/world.h"
#include "game/physics.h"
#include "game/vehicle.h"
#include "game/player.h"
#include "audio/audio.h"
#include <memory>

struct SDL_Window;

struct GameStartOptions {
    float hour = 18.2f;
    bool hasPos = false; float x = 0, z = 0;
    float yaw = 0, pitch = -0.15f;
    bool inCar = false, autoDrive = false, showMap = false, forceTouch = false, lowQuality = false, fly = false;
    float camDist = 0, camHeight = 0;
    bool camFixed = false; vec3 camPos{0}; // --campos x,y,z: fixed debug camera (uses --yaw/--pitch), spawn unaffected
    float simSeconds = 0;
};

class Game {
public:
    bool init(Renderer* r, Input* in, SDL_Window* w, const GameStartOptions& opt);
    void update(float dt);
    void render();
    void shutdown();
    void onFocusLost();
    bool wantsQuit = false;

private:
    Renderer* renderer = nullptr;
    Input* input = nullptr;
    SDL_Window* window = nullptr;
    GameStartOptions opts;
    Physics physics;
    World world;
    VehicleLibrary vehicleLib;
    Player player;
    Audio audio;
    bool audioOk = false;
    GpuMesh* cube = nullptr;

    struct ParkedSlot { bool spawned = false; };
    std::vector<ParkedSlot> slots;
    struct VehicleEntry { std::unique_ptr<Vehicle> v; int slot = -1; };
    std::vector<VehicleEntry> vehicles;
    Vehicle* current = nullptr;     // vehicle the player is driving
    float streamTimer = 0;

    // camera
    float camYaw = 0, camPitch = -0.15f, camDist = 4.2f, lookIdle = 0;
    bool firstPerson = false;
    CameraView cam;
    float fovBoost = 0;

    // state
    float hour = 18.2f;
    float accumulator = 0, alpha = 0;
    double gameTime = 0;
    bool paused = false, showMap = false, showFps = true;
    int menuIndex = 0;
    int money = 500;
    float fps = 0, fpsTimer = 0; int fpsFrames = 0;
    District lastDistrict = District::Ocean; float districtTimer = 0;
    std::string toast; float toastTimer = 0;
    float rumbleCooldown = 0;
    int lastStep = 0;
    bool jumpQueued = false;

    void fixedStep(float dt);
    void streamVehicles();
    Vehicle* spawnVehicle(const VehicleDef& d, vec3 pos, float yaw, vec3 color, int slot);
    Vehicle* nearestEnterable(float maxDist);
    void enterVehicle(Vehicle* v);
    void exitVehicle();
    void updateCamera(float dt);
    void drawHud(const Lighting& L);
    void drawMinimap(float cx, float cy, float r, float alphaV);
    void drawFullMap();
    void drawPause();
    void showToast(const std::string& s, float t = 3.f) { toast = s; toastTimer = t; }
    const char* buttonName(const char* action) const;
};
