// Progress: money, weapons, outfit, time of day and which jobs are done, kept in save.json next to the settings.
// Saved after every job and purchase, when the game loses focus and on quitting.
#include "game/game.h"
#include <nlohmann/json.hpp>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <sstream>

using nlohmann::json;

static json col(vec3 c) { return json::array({c.x, c.y, c.z}); }
static vec3 readCol(const json& j, vec3 d) {
    if (!j.is_array() || j.size() != 3) return d;
    for (auto& v : j) if (!v.is_number()) return d;
    return vec3(j[0].get<float>(), j[1].get<float>(), j[2].get<float>());
}

void Game::saveProgress() {
    if (!saveEnabled) return;
    json j;
    j["version"] = 1;
    j["money"] = money;
    j["armor"] = playerArmor;
    j["hour"] = hour;
    j["missionsPassed"] = missionsPassed;
    json w = json::array();
    for (int i = 1; i < W_COUNT; i++) w.push_back({{"owned", arsenal.owned[i]}, {"clip", arsenal.clip[i]}, {"reserve", arsenal.reserve[i]}});
    j["weapons"] = w;
    j["held"] = arsenal.current;
    j["outfit"] = {{"shirt", col(player.outfit.shirt)}, {"pants", col(player.outfit.pants)}, {"shoes", col(player.outfit.shoes)}, {"shirt2", col(player.outfit.shirt2)},
                   {"top", player.outfit.top}, {"bottom", player.outfit.bottom}, {"shoe", player.outfit.shoe},
                   {"pattern", player.outfit.looks.pattern}, {"loose", player.outfit.looks.loose}, {"hairStyle", player.outfit.hairStyle}, {"hair", col(player.outfit.hair)}, {"beard", player.outfit.beard}, {"beardKind", player.outfit.looks.beard},
                   {"hat", player.outfit.hat}, {"hatColor", col(player.outfit.hatColor)}, {"shades", player.outfit.shades}, {"glasses", player.outfit.looks.glasses}, {"ink", player.outfit.looks.ink}};
    json cs = json::object();
    for (auto& c : contacts) cs[c.name] = {{"done", c.done}, {"bigDone", c.bigDone}};
    j["contacts"] = cs;
    json rs = json::object();
    for (auto& e : raceEvents) if (e.place > 0) rs[e.name] = {{"place", e.place}, {"best", e.best}};
    j["races"] = rs;
    json mc = json::array();
    for (auto& c : myCars) mc.push_back({{"model", c.model}, {"paint", col(c.look.paint)}, {"livery", c.look.livery}, {"wheel", c.look.wheel}, {"engine", c.look.mods.engine}, {"turbo", c.look.mods.turbo}, {"brakes", c.look.mods.brakes},
                                        {"tyres", c.look.mods.tyres}, {"springs", c.look.mods.springs}, {"rim", c.look.mods.rim}, {"tint", c.look.mods.tint}, {"cabin", {c.look.cabin.seats, c.look.cabin.hide, c.look.cabin.colour, c.look.cabin.insert, c.look.cabin.stitch, c.look.cabin.trim}}, {"pos", col(c.pos)}, {"yaw", c.yaw}, {"wrecked", c.wrecked}, {"bought", c.bought}, {"last", current && current->kept == c.id}});
    j["cars"] = mc;
    // written aside first, so a crash or a dead battery half-way can't destroy the old save
    std::string path = userDataPath("save.json"), tmp = userDataPath("save.tmp");
    {
        std::ofstream f(tmp, std::ios::trunc);
        if (!f) return;
        f << j.dump(2);
        f.flush();
        if (!f) return;
    }
    std::error_code ec;
    std::filesystem::rename(tmp, path, ec);
    if (ec) LOGE("Could not write save.json: %s", ec.message().c_str());
}

void Game::loadProgress() {
    if (!saveEnabled) return;
    std::ifstream f(userDataPath("save.json"));
    if (!f) return;
    std::stringstream ss; ss << f.rdbuf();
    json j = json::parse(ss.str(), nullptr, false);
    if (j.is_discarded() || !j.is_object()) {
        LOGE("save.json is damaged; starting fresh (kept as save.bad)");
        f.close();
        std::error_code ec;
        std::filesystem::rename(userDataPath("save.json"), userDataPath("save.bad"), ec);
        return;
    }
    try {
        money = std::max(0, j.value("money", money));
        playerArmor = clampf(j.value("armor", 0.f), 0.f, 100.f);
        hour = clampf(j.value("hour", hour), 0.f, 23.99f);
        missionsPassed = std::max(0, j.value("missionsPassed", 0));
        if (j.contains("weapons") && j["weapons"].is_array())
            for (int i = 1; i < W_COUNT && i - 1 < (int)j["weapons"].size(); i++) {
                const json& w = j["weapons"][i - 1];
                arsenal.owned[i] = w.value("owned", false);
                arsenal.clip[i] = std::clamp(w.value("clip", 0), 0, WEAPONS[i].mag);
                arsenal.reserve[i] = std::clamp(w.value("reserve", 0), 0, 9999);
            }
        arsenal.sidearm(); // an old save may have none, or not a bullet left
        { int h = std::clamp(j.value("held", (int)W_PISTOL), 0, W_COUNT - 1); arsenal.select(h == W_FIST || arsenal.total(h) > 0 ? h : W_PISTOL); }
        if (j.contains("outfit")) {
            const json& o = j["outfit"];
            player.outfit.shirt = readCol(o.value("shirt", json()), player.outfit.shirt);
            player.outfit.pants = readCol(o.value("pants", json()), player.outfit.pants);
            player.outfit.shoes = readCol(o.value("shoes", json()), player.outfit.shoes);
            player.outfit.shirt2 = readCol(o.value("shirt2", json()), player.outfit.shirt2);
            player.outfit.top = (uint8_t)std::clamp(o.value("top", (int)player.outfit.top), 0, (int)TOP_SCRUBS);
            player.outfit.bottom = (uint8_t)std::clamp(o.value("bottom", (int)player.outfit.bottom), 0, (int)BOT_SHORTS);
            player.outfit.shoe = (uint8_t)std::clamp(o.value("shoe", (int)player.outfit.shoe), 0, (int)SHOE_DRESS);
            Outfit& p = player.outfit; Looks& k = p.looks;
            k.pattern = (uint8_t)std::clamp(o.value("pattern", 0), 0, (int)PAT_HALVES); k.patSize = 0.045f; k.loose = clampf(o.value("loose", 0.f), 0.f, 1.f);
            p.hairStyle = (uint8_t)std::clamp(o.value("hairStyle", (int)p.hairStyle), 0, (int)HAIR_RECEDE); p.hair = readCol(o.value("hair", json()), p.hair);
            p.beard = clampf(o.value("beard", p.beard), 0.f, 1.f); k.beard = (uint8_t)std::clamp(o.value("beardKind", 0), 0, 4);
            p.hat = (uint8_t)std::clamp(o.value("hat", 0), 0, (int)HAT_PHONES); p.hatColor = readCol(o.value("hatColor", json()), p.hatColor);
            p.shades = o.value("shades", false); k.glasses = o.value("glasses", false); k.ink = o.value("ink", false);
        }
        if (j.contains("races") && j["races"].is_object())
            for (auto& e : raceEvents)
                if (j["races"].contains(e.name)) { e.place = std::clamp(j["races"][e.name].value("place", 0), 0, 9); e.best = std::max(0.f, j["races"][e.name].value("best", 0.f)); }
        if (j.contains("cars") && j["cars"].is_array())
            for (auto& o : j["cars"]) {
                MyCar c; c.model = o.value("model", ""); const VehicleDef* d = vehicleLib.get(c.model);
                if (!d || d->id != c.model || myCars.size() >= 12) continue;
                auto small = [&](const char* k, int most) { return (uint8_t)std::clamp(o.value(k, 0), 0, most); };
                c.id = ++lastCarId; c.look.paint = glm::clamp(readCol(o.value("paint", json()), vec3(0.8f)), vec3(0), vec3(1)); c.look.livery = o.value("livery", 0u) & 2047u; c.look.wheel = (int8_t)std::clamp(o.value("wheel", 0), 0, 4);
                c.look.mods = {small("engine", 3), small("turbo", 2), small("brakes", 3), small("tyres", 3), small("springs", 2), small("rim", 7), small("tint", 3)};
                if (o.contains("cabin") && o["cabin"].is_array() && o["cabin"].size() == 6) {
                    uint8_t* q[6] = {&c.look.cabin.seats, &c.look.cabin.hide, &c.look.cabin.colour, &c.look.cabin.insert, &c.look.cabin.stitch, &c.look.cabin.trim};
                    for (int k = 0; k < 6; k++) if (o["cabin"][k].is_number_integer()) *q[k] = (uint8_t)std::clamp(o["cabin"][k].get<int>(), 0, 255);
                    c.look.cabin.clamp();
                }
                c.pos = readCol(o.value("pos", json()), vec3(0)); c.yaw = o.value("yaw", 0.f); c.wrecked = o.value("wrecked", false); c.bought = o.value("bought", false);
                myCars.push_back(c);
                if (o.value("last", false) && !c.wrecked && starter && !current) { // the one last driven waits outside in place of the loaner
                    vec3 at = starter->position() - vec3(0, starter->def.clearance + starter->bodyBottomOffset(), 0); float yaw = std::atan2(starter->forward().x, starter->forward().z);
                    eraseVehicle(starter); starter = nullptr; bringCar(myCars.back(), at, yaw);
                }
            }
        if (j.contains("contacts"))
            for (auto& c : contacts)
                if (j["contacts"].contains(c.name)) {
                    c.done = std::max(0, j["contacts"][c.name].value("done", 0));
                    c.bigDone = j["contacts"][c.name].value("bigDone", false);
                }
    } catch (const json::exception& e) { LOGE("save.json: %s", e.what()); }
    LOGI("Progress loaded: $%d, %d jobs done", money, missionsPassed);
    showToast("Welcome back to Port Solace", 4.f);
}

void Game::newGame() {
    endRace("New game"); bannerTimer = -1;
    for (auto& e : raceEvents) { e.place = 0; e.best = 0; }
    if (mission.active) { releaseCrew(); mission = Mission{}; }
    clearWanted(nullptr);
    if (current) exitVehicle();
    money = 2500; playerHealth = 100; playerArmor = 0; missionsPassed = missionsFailed = 0;
    for (auto& e : vehicles) e.v->kept = 0;
    myCars.clear(); garage = {};
    arsenal = Arsenal{};
    arsenal.give(W_PISTOL, 48);
    arsenal.select(W_PISTOL);
    for (auto& c : contacts) { c.done = 0; c.bigDone = false; }
    player.outfit = Player{}.outfit;
    recentPlaces.clear();
    hour = 18.2f;
    player.teleport(world.data.spawnPos + vec3(0, 0.2f, 0), world.data.spawnYaw);
    camYaw = world.data.spawnYaw;
    saveProgress();
    showToast("Welcome to Port Solace", 4.f);
}
