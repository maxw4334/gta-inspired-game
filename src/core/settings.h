#pragma once
// Player-facing settings, saved to settings.json in the user data folder.
#include <string>
#include "audio/levels.h"

#if !defined(__ANDROID__)
#include "core/lighting.h"
#endif

struct Settings {
#if !defined(__ANDROID__)
    lighting::Options lighting;
#endif
    AudioLevels levels;
    int blood_gore_level=1; // 0 off, 1 transient, 2 also allow attached decals
    bool radioEnabled = true;
    int hrtf = 1; // sound made for headphones: 0 off, 1 as the device says, 2 on
    int perfOverlay = 2;    // 0 off, 1 FPS counter, 2 FPS + frame-time graph
    bool vsync = true;
    bool pacing = true;     // present-wait frame pacing (when the driver supports it)
    int fpsLimit = 0;       // 0 = unlimited, else frames per second
    // graphics (-1 = the platform's default)
    bool lightingChosen = false; // false until settings with a lighting part have been read: main() then picks what suits the graphics card
#ifndef __ANDROID__
    void suitLighting() { lighting = {}; if (!builtInGpu) lighting.ssr = lighting.gi = 1; }
#endif
    int antiAliasing = -1;  // 0 off, 1 FXAA, 2 MSAA 2x, 3 MSAA 4x, 4 MSAA 8x, 5 TAA (not on phones)
    int sharpness = 5;      // 0..10, with TAA
    int renderScale = -1;   // index into RENDER_SCALES
    int phoneShadows = 0;   // 1: the phone's shadow setting was put back to its default in 0.34.1
    int shadows = -1;       // 0 off, 1 low, 2 medium, 3 high, 4 ultra
    int viewDistance = -1;  // 0 near, 1 medium, 2 far, 3 max
    int streets = -1;       // 0 light, 1 full: how detailed the trees are and how many cars are parked
    int busy = 0;           // a test: 0 the traffic as it is, 1 to 3 fuller roads and car parks
    int carCamera = 0;      // 0 close, 1 medium, 2 far
    int minimap = 0;        // 0 always, 1 only when there is something to find, 2 a compass instead
    bool cineBars = true;   // black bars while the car drives itself
    int esc = 2;            // the player's stability control: 0 off, 1 sport, 2 on
    int aimAssist = 2;      // controller and touch: 0 off, 1 only brings the sights onto someone, 2 stays on them
    bool fuel = true;       // cars use petrol
    int fovOffset = 0;      // degrees added to the camera's field of view
    bool bloom = true, vignette = true;
    int hdr = -1;           // -1: on when the computer's own HDR is on (phones: off), 0 off, 1 on
    int hdrPeak = 0;        // nits; 0: what the screen reports
    int hdrPaper = 200;     // nits for white in menus and sunlit paper
    bool builtInGpu = false; // not saved: a tablet or laptop without its own graphics card, which gets lighter defaults
    void load();
    void save() const;
};

extern Settings g_settings;
