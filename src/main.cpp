// Breakaway – entry point: window, main loop, platform lifecycle.
#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>
#include <SDL3/SDL_vulkan.h>
#include "core/common.h"
#include "render/vk.h"
#include "render/renderer.h"
#include "platform/input.h"
#include "game/game.h"
#include <cstring>

struct Options {
    std::string shotPath;
    int shotFrames = 0;
    int width = 0, height = 0;
    bool validation = false, vsync = true;
    GameStartOptions start;
};

static Options parseArgs(int argc, char** argv) {
    Options o;
    for (int i = 1; i < argc; i++) {
        std::string a = argv[i];
        auto next = [&]() { return i + 1 < argc ? std::string(argv[++i]) : std::string(); };
        if (a == "--shot") o.shotPath = next();
        else if (a == "--frames") o.shotFrames = std::atoi(next().c_str());
        else if (a == "--size") { std::string s = next(); sscanf(s.c_str(), "%dx%d", &o.width, &o.height); }
        else if (a == "--validation") o.validation = true;
        else if (a == "--novsync") o.vsync = false;
        else if (a == "--time") o.start.hour = (float)std::atof(next().c_str());
        else if (a == "--pos") { std::string s = next(); o.start.hasPos = sscanf(s.c_str(), "%f,%f", &o.start.x, &o.start.z) == 2; }
        else if (a == "--yaw") o.start.yaw = (float)std::atof(next().c_str()) * PI / 180.f;
        else if (a == "--pitch") o.start.pitch = (float)std::atof(next().c_str()) * PI / 180.f;
        else if (a == "--car") o.start.inCar = true;
        else if (a == "--drive") o.start.autoDrive = true;
        else if (a == "--camdist") o.start.camDist = (float)std::atof(next().c_str());
        else if (a == "--camheight") o.start.camHeight = (float)std::atof(next().c_str());
        else if (a == "--map") o.start.showMap = true;
        else if (a == "--touch") o.start.forceTouch = true;
        else if (a == "--low") o.start.lowQuality = true;
        else if (a == "--fly") o.start.fly = true;
        else if (a == "--campos") { std::string s = next(); vec3& c = o.start.camPos; o.start.camFixed = sscanf(s.c_str(), "%f,%f,%f", &c.x, &c.y, &c.z) == 3; }
        else if (a == "--simtime") o.start.simSeconds = (float)std::atof(next().c_str());
    }
    return o;
}

// Start-up failed: say why on screen (otherwise Android just sits on the splash screen), then quit.
static int fatal(SDL_Window* window, const char* what) {
    std::string msg = std::string(what) + "\n\n" + lastErrorMessage() + "\n\nLog: " + logFilePath();
    SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "Breakaway", msg.c_str(), window);
    SDL_Quit();
    return 1;
}

int main(int argc, char** argv) {
    Options opt = parseArgs(argc, argv);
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

    VkContext vk;
    vk.vsync = mobile ? true : opt.vsync;
    if (!vk.init(window, opt.validation)) return fatal(window, "Could not start Vulkan 1.3. Please update your graphics driver.");
    QualitySettings q;
    if (mobile || opt.start.lowQuality) {
        q.renderScale = 0.7f; q.shadowSize = 1024; q.viewDistance = 1400.f; q.shadowDistance = 150.f; q.cascade0 = 30.f;
    }
    Renderer renderer;
    if (!renderer.init(&vk, q)) { LOGE("Renderer init failed"); return fatal(window, "The renderer could not start."); }

    Input input;
    input.init();
    if (opt.start.forceTouch) { input.touchEnabled = true; input.lastDevice = InputDevice::Touch; }

    Game game;
    if (!game.init(&renderer, &input, window, opt.start)) { LOGE("Game init failed"); return fatal(window, "The game could not start."); }

    bool running = true, paused = false;
    Uint64 last = SDL_GetPerformanceCounter();
    int frame = 0;
    while (running) {
        input.beginFrame();
        SDL_Event e;
        while (SDL_PollEvent(&e)) {
            int sw = (int)vk.swapExtent.width, sh = (int)vk.swapExtent.height;
            switch (e.type) {
            case SDL_EVENT_QUIT: running = false; break;
            case SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED: vk.swapchainDirty = true; break;
            case SDL_EVENT_WINDOW_FOCUS_LOST: if (opt.shotPath.empty()) game.onFocusLost(); break;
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

        Uint64 now = SDL_GetPerformanceCounter();
        float dt = (float)((now - last) / (double)SDL_GetPerformanceFrequency());
        last = now;
        if (!opt.shotPath.empty()) dt = 1.f / 60.f; // deterministic captures
        dt = std::min(dt, 0.1f);
        input.finalize(dt);
        game.update(dt);
        if (!opt.shotPath.empty() && frame == opt.shotFrames) renderer.requestScreenshot(opt.shotPath);
        game.render();
        frame++;
        if (!opt.shotPath.empty() && frame > opt.shotFrames + 1) running = false;
    }
    game.shutdown();
    renderer.shutdown();
    vk.shutdown();
    SDL_DestroyWindow(window);
    SDL_Quit();
    return 0;
}
