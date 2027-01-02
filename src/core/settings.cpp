#include "core/settings.h"
#include "core/common.h"
#include <nlohmann/json.hpp>
#include <algorithm>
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
    #if !defined(__ANDROID__)
    if (auto it=j.find("lighting"); it!=j.end() && it->is_object()) {
        const auto& l=*it;
        auto number=[&](const char* key,int fallback) {
            auto v=l.find(key);
            return v!=l.end() && v->is_number_integer() ? v->get<int>() : fallback;
        };
        auto flag=[&](const char* key) {
            auto v=l.find(key);
            return v!=l.end() && v->is_boolean() && v->get<bool>();
        };
        lighting.ssr=number("ssr",0);
        lighting.gi=number("gi",0);
        lighting.rtReflections=flag("rtReflections");
        lighting.rtShadows=flag("rtShadows");
        lighting.targetFps=number("targetFps",120);
        lighting.sanitize(); lightingChosen = true;
    }
#endif
    levels.set(0, j.value("sfxVolume", levels.sfx));
    levels.set(1, j.value("musicVolume", levels.music));
    levels.set(2, j.value("carVolume", levels.cars));
    if(auto i=j.find("blood_gore_level");i!=j.end()&&i->is_number_integer())
        blood_gore_level=int(std::clamp(i->get<double>(),0.,2.));
    radioEnabled = j.value("radioEnabled", radioEnabled); hrtf = std::min(std::max(j.value("hrtf", hrtf), 0), 2);
    perfOverlay = j.value("perfOverlay", perfOverlay);
    vsync = j.value("vsync", vsync);
    pacing = j.value("pacing", pacing);
    fpsLimit = j.value("fpsLimit", fpsLimit);
    antiAliasing = j.value("antiAliasing", antiAliasing); sharpness = std::min(10, std::max(0, j.value("sharpness", sharpness)));
#if !defined(__ANDROID__)
    if (!lightingChosen) antiAliasing = -1; // once, in 0.47: MSAA leaves no room for the new light and reflections
#endif
    renderScale = j.value("renderScale", renderScale);
    shadows = j.value("shadows", shadows);
    phoneShadows = j.value("phoneShadows", phoneShadows);
#if defined(__ANDROID__)
    if (phoneShadows < 1) shadows = -1; // once, in 0.34.1: back to the default
#endif
    phoneShadows = 1;
    viewDistance = j.value("viewDistance", viewDistance);
    streets = j.value("streets", streets); busy = std::max(0, std::min(3, j.value("busyRoads", busy)));
    fovOffset = j.value("fovOffset", fovOffset); carCamera = j.value("carCamera", carCamera); minimap = j.value("minimap", minimap); aimAssist = j.value("aimAssist", aimAssist); fuel = j.value("fuel", fuel); cineBars = j.value("cineBars", cineBars); esc = std::min(2, std::max(0, j.value("esc", esc)));
    bloom = j.value("bloom", bloom);
    vignette = j.value("vignette", vignette);
    hdr = j.value("hdr", hdr); hdrPeak = j.value("hdrPeak", hdrPeak); hdrPaper = j.value("hdrPaper", hdrPaper);
}

void Settings::save() const {
    nlohmann::json j = {{"sfxVolume", levels.sfx}, {"musicVolume", levels.music}, {"carVolume", levels.cars},
                       {"blood_gore_level", blood_gore_level}, {"radioEnabled", radioEnabled}, {"hrtf", hrtf}, {"perfOverlay", perfOverlay}, {"vsync", vsync}, {"pacing", pacing}, {"fpsLimit", fpsLimit},
                       {"antiAliasing", antiAliasing}, {"sharpness", sharpness}, {"renderScale", renderScale}, {"shadows", shadows}, {"phoneShadows", 1},
                       {"viewDistance", viewDistance}, {"streets", streets}, {"busyRoads", busy}, {"fovOffset", fovOffset}, {"carCamera", carCamera}, {"minimap", minimap}, {"aimAssist", aimAssist}, {"fuel", fuel}, {"cineBars", cineBars}, {"esc", esc}, {"bloom", bloom}, {"vignette", vignette},
                       {"hdr", hdr}, {"hdrPeak", hdrPeak}, {"hdrPaper", hdrPaper}};
#if !defined(__ANDROID__)
    j["lighting"]={{"ssr",lighting.ssr},{"gi",lighting.gi},{"rtReflections",lighting.rtReflections},
                   {"rtShadows",lighting.rtShadows},{"targetFps",lighting.targetFps}};
#endif
    std::ofstream f(userDataPath("settings.json"));
    if (f) f << j.dump(2);
}
