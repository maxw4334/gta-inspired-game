#include "core/settings.h"
#include "core/common.h"
#include <nlohmann/json.hpp>
#include <cstdio>
#include <fstream>
#include <sstream>

Settings g_settings;

void Settings::load() {
    std::ifstream f(userDataPath("settings.json"));
    if (!f) return;
    std::stringstream ss; ss << f.rdbuf();
    auto j = nlohmann::json::parse(ss.str(), nullptr, false);
    if (j.is_discarded() || !j.is_object()) return;
    levels.set(0, j.value("sfxVolume", levels.sfx));
    levels.set(1, j.value("musicVolume", levels.music));
    levels.set(2, j.value("carVolume", levels.cars));
    radioEnabled = j.value("radioEnabled", radioEnabled);
    perfOverlay = j.value("perfOverlay", perfOverlay);
    vsync = j.value("vsync", vsync);
    pacing = j.value("pacing", pacing);
    fpsLimit = j.value("fpsLimit", fpsLimit);
    antiAliasing = j.value("antiAliasing", antiAliasing);
    renderScale = j.value("renderScale", renderScale);
    shadows = j.value("shadows", shadows);
    phoneShadows = j.value("phoneShadows", phoneShadows);
#if defined(__ANDROID__)
    if (phoneShadows < 1) shadows = -1; // once, in 0.34.1: back to the default
#endif
    phoneShadows = 1;
    viewDistance = j.value("viewDistance", viewDistance);
    streets = j.value("streets", streets);
    fovOffset = j.value("fovOffset", fovOffset); carCamera = j.value("carCamera", carCamera); aimAssist = j.value("aimAssist", aimAssist); fuel = j.value("fuel", fuel);
    bloom = j.value("bloom", bloom);
    vignette = j.value("vignette", vignette);
    hdr = j.value("hdr", hdr); hdrPeak = j.value("hdrPeak", hdrPeak); hdrPaper = j.value("hdrPaper", hdrPaper);
}

void Settings::save() const {
    nlohmann::json j = {{"sfxVolume", levels.sfx}, {"musicVolume", levels.music}, {"carVolume", levels.cars},
                       {"radioEnabled", radioEnabled}, {"perfOverlay", perfOverlay}, {"vsync", vsync}, {"pacing", pacing}, {"fpsLimit", fpsLimit},
                       {"antiAliasing", antiAliasing}, {"renderScale", renderScale}, {"shadows", shadows}, {"phoneShadows", 1},
                       {"viewDistance", viewDistance}, {"streets", streets}, {"fovOffset", fovOffset}, {"carCamera", carCamera}, {"aimAssist", aimAssist}, {"fuel", fuel}, {"bloom", bloom}, {"vignette", vignette},
                       {"hdr", hdr}, {"hdrPeak", hdrPeak}, {"hdrPaper", hdrPaper}};
    std::ofstream f(userDataPath("settings.json"));
    if (f) f << j.dump(2);
}
