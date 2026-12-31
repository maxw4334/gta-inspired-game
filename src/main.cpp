// Breakaway – entry point: window, main loop, platform lifecycle.
#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>
#include <SDL3/SDL_vulkan.h>
#include "core/common.h"
#include "render/vk.h"
#include "render/renderer.h"
#include "platform/input.h"
#include "game/game.h"
#include "game/drivetest.h"
#include "game/weather.h"
#include <map>
#include "core/settings.h"
#include <cstring>
#if defined(SDL_PLATFORM_ANDROID)
#include <dlfcn.h>
#endif
#include <algorithm>

struct Options {
    std::string shotPath, driveTest, soundTest;
    int weatherTest = 0;
    int shotFrames = 0;
    int width = 0, height = 0;
    bool validation = false, vsync = true, profile = false, fast = false;
    GameStartOptions start;
};

static Options parseArgs(int argc, char** argv) {
    Options o;
    bool forceSave = false;
    for (int i = 1; i < argc; i++) {
        std::string a = argv[i];
        auto next = [&]() { return i + 1 < argc ? std::string(argv[++i]) : std::string(); };
        if (a == "--shot") o.shotPath = next();
        else if (a == "--frames") o.shotFrames = std::atoi(next().c_str());
        else if (a == "--size") { std::string s = next(); sscanf(s.c_str(), "%dx%d", &o.width, &o.height); }
        else if (a == "--validation") o.validation = true;
        else if (a == "--novsync") o.vsync = false;
        else if (a == "--profile") o.profile = true; // print CPU timing statistics at exit
        else if (a == "--time") o.start.hour = (float)std::atof(next().c_str());
        else if (a == "--steerat") o.start.autoSteerAt = (float)std::atof(next().c_str());
        else if (a == "--wanted") o.start.startWanted = std::atoi(next().c_str());
        else if (a == "--shop") o.start.openShop = true;
        else if (a == "--pos") { std::string s = next(); o.start.hasPos = sscanf(s.c_str(), "%f,%f", &o.start.x, &o.start.z) == 2; }
        else if (a == "--yaw") o.start.yaw = (float)std::atof(next().c_str()) * PI / 180.f;
        else if (a == "--pitch") o.start.pitch = (float)std::atof(next().c_str()) * PI / 180.f;
        else if (a == "--car") o.start.inCar = true;
        else if (a == "--drive") o.start.autoDrive = true;
        else if (a == "--run") o.start.autoRun = true;
        else if (a == "--bot") o.start.bot = true;
        else if (a == "--god") o.start.god = true;
        else if (a == "--place") o.start.testPlace = next();
        else if (a == "--save") forceSave = true; // use the saved game even in a test run
        else if (a == "--fast") o.fast = true;   // step the game without drawing (all but the last frames before --shot)
        else if (a == "--mission") o.start.testMission = std::atoi(next().c_str());
        else if (a == "--race") { o.start.testRace = std::atoi(next().c_str()); o.start.inCar = true; }
        else if (a == "--vehicle") o.start.vehicleId = next();
        else if (a == "--soundtest") o.soundTest = next(); // render the sound mix to WAV files in a folder
        else if (a == "--weathertest") o.weatherTest = atoi(next().c_str()); // simulate this many game days and print how often each weather comes
        else if (a == "--drivetest") o.driveTest = next(); // handling numbers for one car (or "all"), no window
        else if (a == "--steer") o.start.autoSteer = (float)std::atof(next().c_str());
        else if (a == "--orbit") { std::string v = next(); sscanf(v.c_str(), "%f,%f,%f", &o.start.orbit.x, &o.start.orbit.y, &o.start.orbit.z); }
        else if (a == "--fp") o.start.firstPerson = true;
        else if (a == "--slide") o.start.autoSlide = (float)std::atof(next().c_str());
        else if (a == "--camdist") o.start.camDist = (float)std::atof(next().c_str());
        else if (a == "--camheight") o.start.camHeight = (float)std::atof(next().c_str());
        else if (a == "--lineup" && i + 1 < argc) o.start.lineup = atoi(argv[++i]);
        else if (a == "--lineupturn" && i + 1 < argc) o.start.lineupTurn = (float)atof(argv[++i]) * PI / 180.f;
        else if (a == "--lineupcam" && i + 1 < argc) sscanf(argv[++i], "%f,%f,%f", &o.start.lineupCam.x, &o.start.lineupCam.y, &o.start.lineupCam.z);
        else if (a == "--lineupgap" && i + 1 < argc) o.start.lineupGap = (float)atof(argv[++i]);
        else if (a == "--peopleseed" && i + 1 < argc) o.start.seedPeople = (uint64_t)atoi(argv[++i]);
        else if (a == "--pause") o.start.openPause = true;
        else if (a == "--map") o.start.showMap = true;
        else if (a == "--goto" && i + 1 < argc) o.start.navSet = sscanf(argv[++i], "%f,%f", &o.start.navTo.x, &o.start.navTo.y) == 2;
        else if (a == "--touch") o.start.forceTouch = true;
        else if (a == "--seed" && i + 1 < argc) o.start.seed = strtoull(argv[++i], nullptr, 10);
        else if (a == "--low") o.start.lowQuality = true;
        else if (a == "--fly") o.start.fly = true;
        else if (a == "--campos") { std::string s = next(); vec3& c = o.start.camPos; o.start.camFixed = sscanf(s.c_str(), "%f,%f,%f", &c.x, &c.y, &c.z) == 3; }
        else if (a == "--weather") {
            std::string w = next();
            o.start.weather = w == "clear" ? WeatherMode::Clear : w == "rain" ? WeatherMode::Rain : w == "storm" ? WeatherMode::Storm : WeatherMode::Dynamic;
        }
        else if (a == "--weatherseed") o.start.weatherSeed = (uint32_t)std::atoi(next().c_str());
        else if (a == "--weapon") o.start.testWeapon = std::atoi(next().c_str());
        else if (a == "--crowd") o.start.crowdTest = true;
        else if (a == "--simtime") o.start.simSeconds = (float)std::atof(next().c_str());
    }
    o.start.noSave = !o.shotPath.empty() || o.fast || o.start.bot || o.start.god || o.start.testMission >= 0 || o.start.testRace >= 0 || o.start.testWeapon >= 0 ||
                     o.start.startWanted > 0 || o.start.openShop || o.start.autoDrive || o.start.autoRun;
    if (forceSave) o.start.noSave = false;
    return o;
}

// Start-up failed: say why on screen (otherwise Android just sits on the splash screen), then quit.
static int fatal(SDL_Window* window, const char* what) {
    std::string msg = std::string(what) + "\n\n" + lastErrorMessage() + "\n\nLog: " + logFilePath();
    SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "Breakaway", msg.c_str(), window);
    SDL_Quit();
    return 1;
}

// The screen's brightness figures come from the system where it knows them, unless the player has set their own.
static void applyHdrSettings(VkContext& vk, SDL_Window* window, bool mobile) {
    SDL_PropertiesID p = SDL_GetWindowProperties(window);
    float white = SDL_GetFloatProperty(p, SDL_PROP_WINDOW_SDR_WHITE_LEVEL_FLOAT, 1.f) * 80.f, room = SDL_GetFloatProperty(p, SDL_PROP_WINDOW_HDR_HEADROOM_FLOAT, 1.f);
    vk.hdrPaper = (float)g_settings.hdrPaper;
    vk.hdrPeak = g_settings.hdrPeak > 0 ? (float)g_settings.hdrPeak : room > 1.2f ? std::clamp(white * room, 400.f, 4000.f) : 1000.f;
    vk.setHdr(g_settings.hdr < 0 ? !mobile : g_settings.hdr > 0); // only ever takes effect on a screen that offers it
}

#if defined(SDL_PLATFORM_ANDROID)
// Android 12 and later say how near the device is to throttling. Looked up by name, as the game also runs on older ones.
static void readHeat() {
    using Acquire = void* (*)(); using Headroom = float (*)(void*, int);
    static void* lib = dlopen("libandroid.so", RTLD_NOW);
    static Acquire acquire = lib ? (Acquire)dlsym(lib, "AThermal_acquireManager") : nullptr;
    static Headroom headroom = lib ? (Headroom)dlsym(lib, "AThermal_getThermalHeadroom") : nullptr;
    static void* manager = acquire && headroom ? acquire() : nullptr;
    static double next = 0;
    if (!manager || nowMs() < next) return;
    next = nowMs() + 5000; // asked too often it answers nothing
    float h = headroom(manager, 0);
    if (h == h && h > 0) g_heat = h;
}
#endif

int main(int argc, char** argv) {
    Options opt = parseArgs(argc, argv);
    if (!opt.soundTest.empty()) return Audio::soundTest(opt.soundTest.c_str());
    if (opt.weatherTest > 0) { // what the player gets in the first quarter of an hour of a session, over many sessions. BK_BASE: first seed
        std::map<std::string, float> share; int stormy = 0, wetRuns = 0, claps = 0; float total = 0;
        int base = getenv("BK_BASE") ? atoi(getenv("BK_BASE")) : 0;
        for (int run = 0; run < opt.weatherTest; run++) {
            Weather w; w.init(1000 + (base + run) * 77, [](float x, float z) { return std::fabs(x) < 1000 && std::fabs(z) < 1500 ? 3.f : -5.f; });
            float hour = (base + run) % 2 ? 18.2f : std::fmod((base + run) * 3.7f, 24.f); // new games start at 18:12, saved ones anywhere
            vec3 at(1200, 0, -700);
            w.prewarm(getenv("BK_PRE") ? (float)atof(getenv("BK_PRE")) : 300.f, hour, at);
            bool st = false, wet = false;
            for (int t = 0; t < 900; t++) {
                hour = std::fmod(hour + 24.f / 2880.f, 24.f);
                w.update(1.f, hour, at);
                for (auto& th : w.thunder) claps += th.volume > 0.15f;
                w.thunder.clear();
                std::string d = w.describe(); if (d == "Clear") d = "Sunny";
                st |= d == "Thunderstorm"; wet |= w.localRain > 0.1f;
                share[d]++; total++;
            }
            stormy += st; wetRuns += wet;
        }
        for (auto& [k, v] : share) printf("SHARE %s %.0f\n", k.c_str(), v);
        printf("RUNS %d stormy %d wet %d claps %d seconds %.0f\n", opt.weatherTest, stormy, wetRuns, claps, total);
        return 0;
    }
    if (!opt.driveTest.empty()) {
        Physics phys; phys.init();
        VehicleLibrary lib;
        if (lib.loadDefs()) runDriveTest(phys, lib, opt.driveTest);
        phys.shutdown();
        return 0;
    }

    SDL_SetHint(SDL_HINT_ORIENTATIONS, "LandscapeLeft LandscapeRight");
    SDL_SetHint(SDL_HINT_ANDROID_TRAP_BACK_BUTTON, "1");
    if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMEPAD | SDL_INIT_AUDIO)) {
        SDL_Log("SDL_Init failed: %s", SDL_GetError());
        return 1;
    }
    LOGI("Breakaway starting (%s)", SDL_GetPlatform());

    bool mobile = false;
#if defined(SDL_PLATFORM_ANDROID)
    mobile = true;
#endif
    SDL_WindowFlags flags = SDL_WINDOW_VULKAN | SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY;
    int w = opt.width, h = opt.height;
    if (mobile) { flags |= SDL_WINDOW_FULLSCREEN; w = h = 0; }
    else if (!w) {
        // Borderless fullscreen on the desktop by default.
        const SDL_DisplayMode* dm = SDL_GetDesktopDisplayMode(SDL_GetPrimaryDisplay());
        w = dm ? dm->w : 1920; h = dm ? dm->h : 1080;
        if (opt.shotPath.empty()) flags |= SDL_WINDOW_FULLSCREEN;
    }
    SDL_Window* window = SDL_CreateWindow("Breakaway", w, h, flags);
    if (!window) { LOGE("Window: %s", SDL_GetError()); return fatal(nullptr, "Could not create the window."); }

    g_settings.load();
    if (!opt.vsync) g_settings.vsync = false;
    VkContext vk;
    vk.vsync = mobile ? true : g_settings.vsync;
    applyHdrSettings(vk, window, mobile);
    if (!vk.init(window, opt.validation)) return fatal(window, "Could not start Vulkan 1.3. Please update your graphics driver.");
    g_settings.builtInGpu = !mobile && (vk.gpuProps.deviceType == VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU || getenv("BK_BUILTIN"));
#ifndef __ANDROID__
    if (!mobile && !g_settings.lightingChosen) g_settings.suitLighting();
#endif
    rayTracingReady = !mobile && vk.rayQuery;
    QualitySettings q = qualityFromSettings(mobile || opt.start.lowQuality);
    Renderer renderer;
    if (!renderer.init(&vk, q)) { LOGE("Renderer init failed"); return fatal(window, "The renderer could not start."); }

    Input input;
    input.init();
    if (opt.start.forceTouch) { input.touchEnabled = true; input.lastDevice = InputDevice::Touch; }

    if (mobile) opt.start.lowQuality = true; // fewer pedestrians / traffic cars
    Game game;
    if (!game.recorder.open(getenv("BK_RECORD"),getenv("BK_REPLAY"))) {
        LOGE("Trace open failed. Use one prefix, a writable directory and a new name when recording.");
        return fatal(window,"Cannot open driving trace. See log.");
    }
    if (game.recorder.active) opt.start.noSave = true;
    game.mobileDevice = mobile || opt.start.lowQuality;
    if (!game.init(&renderer, &input, window, opt.start)) { LOGE("Game init failed"); return fatal(window, "The game could not start."); }

    bool running = true, paused = false;
    Uint64 last = SDL_GetPerformanceCounter(), prevFrameStart = last;
    std::vector<FrameProfile> profLog;
    int frame = 0;
    while (running) {
        double tev = nowMs();
        input.beginFrame();
        SDL_Event e;
        while (SDL_PollEvent(&e)) {
            int sw = (int)vk.swapExtent.width, sh = (int)vk.swapExtent.height;
            switch (e.type) {
            case SDL_EVENT_QUIT: running = false; break;
            case SDL_EVENT_WINDOW_HDR_STATE_CHANGED: case SDL_EVENT_WINDOW_DISPLAY_CHANGED:
            case SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED: vk.swapchainDirty = true; break;
            case SDL_EVENT_WINDOW_FOCUS_LOST: if (opt.shotPath.empty() && !opt.fast) game.onFocusLost(); break;
            case SDL_EVENT_WILL_ENTER_BACKGROUND: game.onFocusLost(); break;
            case SDL_EVENT_DID_ENTER_BACKGROUND:
                paused = true; vk.destroySurface(); break;
            case SDL_EVENT_DID_ENTER_FOREGROUND:
                paused = false; vk.recreateSurface(); last = SDL_GetPerformanceCounter(); break;
            case SDL_EVENT_KEY_DOWN:
                if (e.key.key == SDLK_F11 || (e.key.key == SDLK_RETURN && (e.key.mod & SDL_KMOD_ALT)))
                    SDL_SetWindowFullscreen(window, !(SDL_GetWindowFlags(window) & SDL_WINDOW_FULLSCREEN));
                break;
            default: break;
            }
            input.handleEvent(e, sw ? sw : 1, sh ? sh : 1);
        }
        if (game.wantsQuit) running = false;
        if (paused || !vk.hasSurface()) { SDL_Delay(50); continue; }

        // Apply settings (cheap; the swapchain is only rebuilt when V-Sync actually changes).
        if (!mobile) vk.setVsync(g_settings.vsync);
        applyHdrSettings(vk, window, mobile);
        // Waiting for the last frame to reach the screen keeps delay low, but only pays off when the GPU has time to spare. Android
        // shows frames a refresh or two late, so there the GPU would sit idle for most of every frame.
        vk.pacing = g_settings.pacing && !mobile;
        if (const SDL_DisplayMode* dm = SDL_GetCurrentDisplayMode(SDL_GetDisplayForWindow(window)); dm && dm->refresh_rate > 1)
            vk.paceBehind = g_prof.gpu * dm->refresh_rate > 750.f ? 1 : 0;
#if defined(SDL_PLATFORM_ANDROID)
        if (g_settings.perfOverlay > 0) readHeat();
#endif
        // FPS limiter: sleep until this frame's slot (SDL_DelayPrecise spins for the last bit).
        if (g_settings.fpsLimit > 0 && opt.shotPath.empty() && !opt.fast) {
            Uint64 freq = SDL_GetPerformanceFrequency();
            Uint64 target = prevFrameStart + freq / (Uint64)g_settings.fpsLimit;
            Uint64 t = SDL_GetPerformanceCounter();
            if (t < target) SDL_DelayPrecise((target - t) * 1000000000ull / freq);
        }
        Uint64 now = SDL_GetPerformanceCounter();
        float dt = (float)((now - last) / (double)SDL_GetPerformanceFrequency());
        last = now;
        if (!opt.shotPath.empty() || opt.fast) { static const float fps = getenv("BK_FPS") ? (float)atof(getenv("BK_FPS")) : 60.f; dt = 1.f / fps; } // deterministic captures; BK_FPS tests other frame rates
        dt = std::min(dt, 0.1f);
        input.finalize(dt);
        if (game.recorder.active && !game.recorder.frame(input.a,input.lastDevice,dt)) break;
        float realFrame = (float)((now - prevFrameStart) / (double)SDL_GetPerformanceFrequency() * 1000.0);
        prevFrameStart = now;
        const FrameProfile whole = g_prof; // the last frame, complete, before it is cleared: what the overlay shows
        g_prof.frame = realFrame; g_prof.events = (float)(nowMs() - tev); g_prof.physics = 0; g_prof.stream = 0; g_prof.physSteps = 0;
        game.lastFrame = whole; game.lastFrame.frame = realFrame;
        double t0 = nowMs();
        game.update(dt);
        double t1 = nowMs();
        g_prof.update = (float)(t1 - t0) - g_prof.physics - g_prof.stream;
        if (!opt.shotPath.empty() && frame == opt.shotFrames) renderer.requestScreenshot(opt.shotPath);
        static const std::vector<int> many = [] { std::vector<int> v; if (const char* e = getenv("BK_FRAMES")) for (const char* p = e; *p; ) { v.push_back(atoi(p)); while (*p && *p != ',') p++; if (*p) p++; } return v; }(); // debug: several pictures out of one run
        if (!opt.shotPath.empty()) for (int f : many) if (f == frame) renderer.requestScreenshot(opt.shotPath + "." + std::to_string(f) + ".png");
        int next = opt.shotFrames; for (int f : many) if (f >= frame) next = std::min(next, f); // the picture coming up
        if (opt.fast && frame < next - 12) { // simulation only
            if (++frame >= opt.shotFrames && opt.shotPath.empty()) running = false;
            continue;
        }
        g_laps = opt.profile && frame > 30; lap(nullptr);
        game.render(); lap("present");
        g_prof.render = (float)(nowMs() - t1) - g_prof.wait - g_prof.present;
        if (opt.profile && frame > 30) profLog.push_back(g_prof);
        frame++;
        if ((!opt.shotPath.empty() || opt.fast) && frame > opt.shotFrames + 1) running = false;
    }
    lapReport();
    if (!profLog.empty()) {
        auto stat = [&](const char* name, float FrameProfile::*m) {
            std::vector<float> v; for (auto& p : profLog) v.push_back(p.*m);
            std::sort(v.begin(), v.end());
            double sum = 0; for (float x : v) sum += x;
            LOGI("%-8s avg %6.2f  p50 %6.2f  p99 %6.2f  max %6.2f ms", name, sum / v.size(), v[v.size() / 2], v[v.size() * 99 / 100], v.back());
        };
        LOGI("Profile over %zu frames:", profLog.size());
        stat("frame", &FrameProfile::frame); stat("update", &FrameProfile::update); stat("physics", &FrameProfile::physics);
        stat("gpu", &FrameProfile::gpu); stat("g.shadow", &FrameProfile::gpuShadow); stat("g.world", &FrameProfile::gpuWorld); stat("g.post", &FrameProfile::gpuPost); stat("g.rich", &FrameProfile::gpuRich);
        stat("stream", &FrameProfile::stream); stat("events", &FrameProfile::events); stat("render", &FrameProfile::render); stat("wait", &FrameProfile::wait); stat("present", &FrameProfile::present);
    }
    if (game.recorder.active) {
        auto& rec = game.recorder;
        rec.finish();
        LOGI("Drive trace %llu frames, %llu physics ticks, first divergent tick %llu (0 = none observed)",
            (unsigned long long)rec.frames,(unsigned long long)rec.ticks,(unsigned long long)rec.drift);
        if (rec.failed) LOGE("Trace incomplete, corrupt, step count mismatch or write error");
    }
    game.shutdown();
    renderer.shutdown();
    vk.shutdown();
    SDL_DestroyWindow(window);
    SDL_Quit();
    return game.recorder.failed ? 2 : game.recorder.drift ? 3 : 0;
}
