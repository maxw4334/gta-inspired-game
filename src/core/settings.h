#pragma once
// Player-facing settings, saved to settings.json in the user data folder.
#include <string>

struct Settings {
    int perfOverlay = 2;    // 0 off, 1 FPS counter, 2 FPS + frame-time graph
    bool vsync = true;
    bool pacing = true;     // present-wait frame pacing (when the driver supports it)
    int fpsLimit = 0;       // 0 = unlimited, else frames per second
    void load();
    void save() const;
};

extern Settings g_settings;
