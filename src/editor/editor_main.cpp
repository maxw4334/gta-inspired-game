// Breakaway World Builder. See editor.h; it is built beside the game on computers, never for phones.
#include "editor/editor.h"
#include "core/settings.h"
#include "render/ui.h"
#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>
#include <cstring>
#include <memory>

static int fatal(SDL_Window* w, const char* what) { const std::string m = std::string(what) + "\n\n" + lastErrorMessage() + "\n\nLog: " + logFilePath(); SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "Breakaway World Builder", m.c_str(), w); SDL_Quit(); return 1; }

int main(int argc, char** argv) {
    std::string shot, script, many; int frames = 60, w = 0, h = 0; bool check = false; GameStartOptions o; o.hour = 14.f; o.weather = WeatherMode::Clear;
    for (int i = 1; i < argc; i++) { const std::string a = argv[i]; auto next = [&] { return i + 1 < argc ? std::string(argv[++i]) : std::string(); }; if (a == "--shot") shot = next(); else if (a == "--frames") frames = atoi(next().c_str()); else if (a == "--size") sscanf(next().c_str(), "%dx%d", &w, &h); else if (a == "--validation") check = true; else if (a == "--script") script = next(); else if (a == "--low") o.lowQuality = true; else if (a == "--time") o.hour = (float)atof(next().c_str()); }
    if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMEPAD | SDL_INIT_AUDIO)) return fatal(nullptr, "SDL could not start.");
    SDL_WindowFlags flags = SDL_WINDOW_VULKAN | SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY; if (!w) { w = 1600; h = 900; flags |= SDL_WINDOW_MAXIMIZED; }
    SDL_Window* window = SDL_CreateWindow("Breakaway World Builder", w, h, flags); if (!window) return fatal(nullptr, "Could not create the window.");
    g_settings.load(); VkContext vk; vk.vsync = g_settings.vsync; if (!vk.init(window, check)) return fatal(window, "Could not start Vulkan 1.3. Please update your graphics driver."); g_settings.builtInGpu = vk.gpuProps.deviceType == VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU; if (!g_settings.lightingChosen) g_settings.suitLighting(); rayTracingReady = vk.rayQuery;
    Renderer renderer; if (!renderer.init(&vk, qualityFromSettings(o.lowQuality))) return fatal(window, "The renderer could not start."); Input input; input.init();
    auto editor = std::make_unique<Editor>(); editor->script = script; if (!editor->init(&renderer, &input, window, o)) return fatal(window, "The World Builder could not start.");
    std::vector<int> also; if (const char* e = getenv("BK_FRAMES")) for (const char* p = e; *p;) { also.push_back(atoi(p)); while (*p && *p != ',') p++; if (*p) p++; }
    Uint64 last = SDL_GetPerformanceCounter(); int frame = 0; bool away = false;
    while (!editor->wantsQuit) {
        input.beginFrame(); SDL_Event e;
        while (SDL_PollEvent(&e)) {
            if (e.type == SDL_EVENT_QUIT) { if (!shot.empty()) editor->wantsQuit = true; else { editor->askQuit(); if (!editor->wantsQuit && editor->playing) editor->playing = true; } continue; }
            if (e.type == SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED || e.type == SDL_EVENT_WINDOW_DISPLAY_CHANGED) vk.swapchainDirty = true; if (e.type == SDL_EVENT_WINDOW_MINIMIZED) away = true; if (e.type == SDL_EVENT_WINDOW_RESTORED || e.type == SDL_EVENT_WINDOW_MAXIMIZED) away = false;
            if (e.type == SDL_EVENT_KEY_DOWN && e.key.key == SDLK_F11) SDL_SetWindowFullscreen(window, !(SDL_GetWindowFlags(window) & SDL_WINDOW_FULLSCREEN)); editor->event(e);
        }
        if (away || !vk.hasSurface()) { SDL_Delay(50); last = SDL_GetPerformanceCounter(); continue; }
        vk.setVsync(g_settings.vsync); vk.setHdr(false); const Uint64 now = SDL_GetPerformanceCounter(); float dt = std::min(0.1f, (float)((now - last) / (double)SDL_GetPerformanceFrequency())); last = now; if (!shot.empty()) dt = 1 / 60.f;
        input.finalize(dt); if (!shot.empty()) { if (frame == frames) renderer.requestScreenshot(shot); for (int f : also) if (f == frame) renderer.requestScreenshot(shot + "." + std::to_string(f) + ".png"); }
        editor->frame(dt); if (!shot.empty() && ++frame > frames + 1) break;
    }
    editor->shutdown(); editor.reset(); renderer.shutdown(); vk.shutdown(); SDL_DestroyWindow(window); SDL_Quit(); return 0;
}
