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
}

void Settings::save() const {
    nlohmann::json j = {{"perfOverlay", perfOverlay}, {"vsync", vsync}, {"pacing", pacing}, {"fpsLimit", fpsLimit}};
    std::ofstream f(userDataPath("settings.json"));
    if (f) f << j.dump(2);
}
