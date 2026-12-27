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
    perfOverlay = j.value("perfOverlay", perfOverlay);
    vsync = j.value("vsync", vsync);
    pacing = j.value("pacing", pacing);
    fpsLimit = j.value("fpsLimit", fpsLimit);
    antiAliasing = j.value("antiAliasing", antiAliasing);
    renderScale = j.value("renderScale", renderScale);
    shadows = j.value("shadows", shadows);
    viewDistance = j.value("viewDistance", viewDistance);
    streets = j.value("streets", streets);
    fovOffset = j.value("fovOffset", fovOffset); carCamera = j.value("carCamera", carCamera);
    bloom = j.value("bloom", bloom);
    vignette = j.value("vignette", vignette);
    hdr = j.value("hdr", hdr); hdrPeak = j.value("hdrPeak", hdrPeak); hdrPaper = j.value("hdrPaper", hdrPaper);
}

void Settings::save() const {
    nlohmann::json j = {{"perfOverlay", perfOverlay}, {"vsync", vsync}, {"pacing", pacing}, {"fpsLimit", fpsLimit},
                       {"antiAliasing", antiAliasing}, {"renderScale", renderScale}, {"shadows", shadows},
                       {"viewDistance", viewDistance}, {"streets", streets}, {"fovOffset", fovOffset}, {"carCamera", carCamera}, {"bloom", bloom}, {"vignette", vignette},
                       {"hdr", hdr}, {"hdrPeak", hdrPeak}, {"hdrPaper", hdrPaper}};
    std::ofstream f(userDataPath("settings.json"));
    if (f) f << j.dump(2);
}
