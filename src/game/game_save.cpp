// Progress: money, weapons, outfit, time of day and which jobs are done, kept in save.json next to the settings.
// Also where the player is and what they are driving. Saved by itself once a minute when nothing is going on, after every job
// and purchase, when the game loses focus and on quitting; and in three slots of the player's own from the pause menu.
#include "game/game.h"
#include <nlohmann/json.hpp>
#include <cstdio>
#include <algorithm>
#include <ctime>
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

static std::string slotFile(int slot, const char* ext) { return userDataPath((slot ? "save" + std::to_string(slot) + ext : std::string("save") + ext).c_str()); }

static json carJson(const std::string& model, const CarLook& k) {
    return {{"model", model}, {"paint", col(k.paint)}, {"livery", k.livery}, {"wheel", k.wheel}, {"engine", k.mods.engine}, {"turbo", k.mods.turbo}, {"brakes", k.mods.brakes},
            {"tyres", k.mods.tyres}, {"springs", k.mods.springs}, {"profile", k.mods.profile}, {"rim", k.mods.rim}, {"tint", k.mods.tint}, {"spoiler", k.mods.spoiler}, {"glow", k.mods.glow},
            {"cabin", {k.cabin.seats, k.cabin.hide, k.cabin.colour, k.cabin.insert, k.cabin.stitch, k.cabin.trim}}};
}
static CarLook readLook(const json& o) {
    CarLook k;
    auto small = [&](const char* key, int most) { return (uint8_t)std::clamp(o.value(key, 0), 0, most); };
    k.paint = glm::clamp(readCol(o.value("paint", json()), vec3(0.8f)), vec3(0), vec3(1)); k.livery = o.value("livery", 0u) & 2047u; k.wheel = (int8_t)std::clamp(o.value("wheel", 0), 0, 4);
    k.mods.engine = small("engine", 3); k.mods.turbo = small("turbo", 2); k.mods.brakes = small("brakes", 3); k.mods.tyres = small("tyres", 3); k.mods.springs = small("springs", 2); k.mods.profile = small("profile", 3);
    k.mods.rim = small("rim", 7); k.mods.tint = small("tint", 3); k.mods.spoiler = small("spoiler", 5); k.mods.glow = small("glow", 7);
    if (o.contains("cabin") && o["cabin"].is_array() && o["cabin"].size() == 6) {
        uint8_t* q[6] = {&k.cabin.seats, &k.cabin.hide, &k.cabin.colour, &k.cabin.insert, &k.cabin.stitch, &k.cabin.trim};
        for (int i = 0; i < 6; i++) if (o["cabin"][i].is_number_integer()) *q[i] = (uint8_t)std::clamp(o["cabin"][i].get<int>(), 0, 255);
        k.cabin.clamp();
    }
    return k;
}

bool Game::saveProgress(int slot) {
    if (!saveEnabled) return false;
    json j;
    j["version"] = 1;
    j["money"] = money;
    { json bag = json::object(); for (auto& [id, n] : hood.bag) if (n > 0) bag[id] = n; json o = json::object(); const Outfit& w = closet.other; auto c3 = [](vec3 v) { return json{v.x, v.y, v.z}; }; if (closet.ready) o = {{"shirt", c3(w.shirt)}, {"pants", c3(w.pants)}, {"shoes", c3(w.shoes)}, {"shirt2", c3(w.shirt2)}, {"top", w.top}, {"bottom", w.bottom}, {"shoe", w.shoe}, {"pattern", w.looks.pattern}, {"loose", w.looks.loose}};
      j["pockets"] = {{"bag", bag}, {"quick", {hood.quick[0], hood.quick[1]}}, {"hat", closet.hat}, {"hatColor", c3(closet.hatColor)}, {"glasses", closet.glasses}, {"armor", closet.armor}, {"other", o}}; }
    j["cardio"]=gym.cardio; j["boxing"]=gym.boxing;
    j["storeScanner"] = storeScanner;
    j["circuitKit"] = circuitKit;
    j["gadgets"] = {{"laser", gadgets.laser}, {"scanner", gadgets.scanner}, {"tag", gadgets.tag}, {"jammers", gadgets.jammers}};
    j["keyCloner"] = traffic.security.keyCloner;
    j["armor"] = playerArmor;
    j["take"] = take; j["marked"] = marked;
    j["lessonSample"]=lessonSample;
    j["lessonsDone"]=lessonsDone;
    j["jewelry"]=fenceBag.part(shop_loot::Kind::Jewelry);
    j["tech"]=fenceBag.part(shop_loot::Kind::Tech);
    j["cargo"]=fenceBag.part(shop_loot::Kind::Cargo);
    j["stolenGoods"] = fenceBag.value();
    { json rest = json::array(); for (auto& [i, left] : shopRest) if (left > 0) rest.push_back({i, left}); if (heist.lm >= 0 && heist.touched) rest.push_back({heist.lm, 720.f}); if (payday.lm >= 0 && payday.touched) rest.push_back({payday.lm, 1500.f}); j["robbed"] = rest; }
    j["hour"] = hour;
    j["stash"]=home.stash;
    for(auto& a:home.bought) if(a.second) j["wardrobe"].push_back(a.first);
    j["missionsPassed"] = missionsPassed;
    json w = json::array();
    for (int i = 1; i < W_COUNT; i++) w.push_back({{"owned", arsenal.owned[i]}, {"clip", arsenal.clip[i]}, {"reserve", arsenal.reserve[i]}, {"mods",arsenal.mods[i]}, {"unlocked",arsenal.unlocked[i]}});
    j["weapons"] = w;
    j["held"] = arsenal.stowed>=0 ? arsenal.stowed : arsenal.current;
    j["belt"]=arsenal.belt; j["shoulder"]=arsenal.shoulder; j["pouch"]=arsenal.pouch;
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
    if (current && current->kept) noteCar(*current);
    for (auto& c : myCars) {
        json o = carJson(c.model, c.look);
        if(home.bay.count(c.id) && !liveCar(c.id)) o["bay"]=home.bay.at(c.id);
        o["pos"] = col(c.pos); o["yaw"] = c.yaw; o["wrecked"] = c.wrecked; o["fuel"] = c.fuel; o["bought"] = c.bought; o["last"] = current && current->kept == c.id;
        mc.push_back(o);
    }
    j["cars"] = mc;
    // where they are, unless that is no place to come back to
    const vec3 at = current ? current->position() : player.position();
    if (wastedTimer < 0 && bustedTimer < 0 && !tumble.down && !(at.y < -2.f && world.data.tunnel.along({at.x, at.z}, 0.8f) < 0)) {
        const vec3 f = current ? current->forward() : vec3(std::sin(player.yaw), 0, std::cos(player.yaw));
        json h = {{"pos", col(at)}, {"yaw", std::atan2(f.x, f.z)}, {"driving", current != nullptr}};
        Vehicle* car = current; float bd = 30.f; // or the car they came in, left close by
        if (!car) for (auto& e : vehicles) if (float d = glm::length(e.v->position() - at); e.v->driven && !e.police && d < bd) { bd = d; car = e.v.get(); }
        if (car && !car->wrecked && !car->kept) {
            const auto vehicleId = car->bodyId().GetIndexAndSequenceNumber();
            h["car"] = carJson(car->stock().id, lookOf(*car)); h["car"]["health"] = car->health; h["car"]["fuel"] = car->fuel;
            h["car"]["tracker"] = int(traffic.security.tracker(vehicleId));
            h["car"]["ignitionLocked"] = traffic.security.locked(vehicleId);
            h["car"]["pos"] = col(car->position()); h["car"]["yaw"] = std::atan2(car->forward().x, car->forward().z);
        }
        here = h.dump();
    }
    if (!here.empty()) j["here"] = json::parse(here);
    j["health"] = wastedTimer >= 0 ? 100.f : playerHealth;
    j["savedAt"] = (int64_t)std::time(nullptr);
    j["place"] = districtName(world.data.districtAt(at.x, at.z));
    // written aside first, so a crash or a dead battery half-way can't destroy the old save
    std::string path = slotFile(slot, ".json"), tmp = slotFile(slot, ".tmp");
    {
        std::ofstream f(tmp, std::ios::trunc);
        if (!f) return false;
        f << j.dump(2);
        f.flush();
        if (!f) return false;
    }
    std::error_code ec;
    std::filesystem::rename(tmp, path, ec);
    if (ec) { LOGE("Could not write %s: %s", path.c_str(), ec.message().c_str()); return false; }
    if (slot == 0) { autosaveTimer = 0; savedMark = 2.f; }
    return true;
}

bool Game::loadProgress(int slot) {
    if (!saveEnabled) return false;
    std::ifstream f(slotFile(slot, ".json"));
    if (!f) return false;
    std::stringstream ss; ss << f.rdbuf();
    json j = json::parse(ss.str(), nullptr, false);
    if (j.is_discarded() || !j.is_object()) {
        LOGE("Save %d is damaged; starting fresh (kept as .bad)", slot);
        f.close();
        std::error_code ec;
        std::filesystem::rename(slotFile(slot, ".json"), slotFile(slot, ".bad"), ec);
        return false;
    }
    const bool stay = slot == 0 && (opts.hasPos || opts.inCar); // a test run that says where to start
    const bool goBack = !stay && j.contains("here") && j["here"].is_object();
    try {
        money = std::max(0, j.value("money", money));
        hood = {}; closet = {}; if (j.contains("pockets") && j["pockets"].is_object()) { const json& k = j["pockets"]; if (k.contains("bag") && k["bag"].is_object()) for (auto& [id, n] : k["bag"].items()) if (cityData.places.items.count(id) && n.is_number_integer()) hood.bag[id] = std::clamp(n.get<int>(), 0, 99); if (k.contains("quick") && k["quick"].is_array()) for (size_t i = 0; i < 2 && i < k["quick"].size(); i++) if (k["quick"][i].is_string() && cityData.places.items.count(k["quick"][i].get<std::string>())) hood.quick[i] = k["quick"][i].get<std::string>();
            closet.hat = (uint8_t)std::clamp(k.value("hat", 0), 0, 20); closet.hatColor = readCol(k.value("hatColor", json()), vec3(.1f)); closet.glasses = std::clamp(k.value("glasses", 0), 0, 2); closet.armor = clampf(k.value("armor", 0.f), 0, 100);
            if (k.contains("other") && k["other"].is_object() && k["other"].contains("top")) { const json& o = k["other"]; Outfit& w = closet.other; w.shirt = readCol(o.value("shirt", json()), w.shirt); w.pants = readCol(o.value("pants", json()), w.pants); w.shoes = readCol(o.value("shoes", json()), w.shoes); w.shirt2 = readCol(o.value("shirt2", json()), w.shirt2); w.top = (uint8_t)std::clamp(o.value("top", 0), 0, (int)TOP_SCRUBS); w.bottom = (uint8_t)std::clamp(o.value("bottom", 0), 0, (int)BOT_SHORTS); w.shoe = (uint8_t)std::clamp(o.value("shoe", 0), 0, (int)SHOE_DRESS); w.looks.pattern = (uint8_t)std::clamp(o.value("pattern", 0), 0, (int)PAT_HALVES); w.looks.loose = clampf(o.value("loose", 0.f), 0, 1); closet.ready = true; } }
        gym={};gym.cardio=std::clamp(j.value("cardio",0),0,10);gym.boxing=std::clamp(j.value("boxing",0),0,10);
        traffic.autoDrive = {}; traffic.security = {};
        fists = {};
        storeScanner = j.value("storeScanner", false);
        circuitKit = j.value("circuitKit", false);
        gadgets = {}; if (j.contains("gadgets") && j["gadgets"].is_object()) { const auto& g = j["gadgets"]; gadgets = {g.value("laser", false), g.value("scanner", false), g.value("tag", false), std::clamp(g.value("jammers", 0), 0, 3)}; }
        traffic.security.keyCloner = j.value("keyCloner", false);
        lessonSample=j.value("lessonSample",false);
        lessonsDone=std::clamp(j.value("lessonsDone",0),0,3);
        fenceBag.restore(j.value("stolenGoods",0),j.value("jewelry",0),j.value("tech",0),j.value("cargo",0));
        closeStation(); closePayday(); closeCounter(); traffic.security.shop = {}; take = std::max(0, j.value("take", 0)); marked = std::max(0, j.value("marked", 0)); shopRest.clear();
        if (j.contains("robbed") && j["robbed"].is_array()) for (auto& o : j["robbed"]) if (o.is_array() && o.size() == 2 && o[0].is_number_integer() && o[1].is_number()) shopRest[o[0].get<int>()] = clampf(o[1].get<float>(), 0.f, 36000.f);
        playerHealth = clampf(j.value("health", 100.f), 10.f, 100.f);
        playerArmor = clampf(j.value("armor", 0.f), 0.f, 100.f);
        home={}; home.stash=std::clamp(j.value("stash",0),0,2000000000);
        if(j.contains("wardrobe")) for(auto& a:j["wardrobe"]) if(a.is_number_integer()) home.bought[a.get<int>()]=true;
        hour = clampf(j.value("hour", hour), 0.f, 23.99f);
        missionsPassed = std::max(0, j.value("missionsPassed", 0));
        if (j.contains("weapons") && j["weapons"].is_array())
            for (int i = 1; i < W_COUNT && i - 1 < (int)j["weapons"].size(); i++) {
                const json& w = j["weapons"][i - 1];
                arsenal.owned[i] = w.value("owned", false);
                arsenal.unlocked[i]=arsenal.owned[i]?(w.value("unlocked",0u)&WEAPONS[i].compatible()):0u;
                arsenal.mods[i]=w.value("mods",0u)&arsenal.unlocked[i];
                arsenal.clip[i] = std::clamp(w.value("clip", 0), 0, arsenal.capacity(i));
                arsenal.reserve[i] = std::clamp(w.value("reserve", 0), 0, 9999);
            }
        auto stored=[&](const char* key,armory::Slot slot){
            int w=j.value(key,0);
            if(w<=0 || w>=W_COUNT || !arsenal.owned[w])return 0;
            auto got=WEAPONS[w].slot;
            return got==slot || (slot==armory::Slot::Longarm && got==armory::Slot::Heavy)?w:0;
        };
        arsenal.belt=stored("belt",armory::Slot::Sidearm);
        arsenal.shoulder=stored("shoulder",armory::Slot::Longarm);
        arsenal.pouch=stored("pouch",armory::Slot::Throwable);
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
                c.id = ++lastCarId; c.look = readLook(o);
                c.pos = readCol(o.value("pos", json()), vec3(0)); c.yaw = o.value("yaw", 0.f); c.wrecked = o.value("wrecked", false); c.fuel = clampf(o.value("fuel", 0.8f), 0.f, 1.f); c.bought = o.value("bought", false);
                int bay=o.value("bay",0);
                if(bay==1 || bay==2) home.bay[c.id]=bay;
                myCars.push_back(c);
                if (!goBack && o.value("last", false) && !c.wrecked && starter && !current) { // the one last driven waits outside in place of the loaner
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
        if (goBack) {
            const json& h = j["here"];
            vec3 at = readCol(h.value("pos", json()), vec3(0)); const float yaw = h.value("yaw", 0.f); const bool driving = h.value("driving", false);
            auto ground = [&](vec3 p, float up) { RayHit g = physics.castRay(p + vec3(0, up, 0), vec3(0, -1, 0), 80.f, true); return g.hit ? g.point.y : -1e9f; };
            auto clear = [&](vec3 p) { // whatever has been put there meanwhile
                for (size_t k = 0; k < vehicles.size();) { Vehicle* v = vehicles[k].v.get(); const size_t was = vehicles.size();
                    if (v != current && !v->kept && glm::length(v->position() - p) < 5.5f) { if (v == starter) starter = nullptr; eraseVehicle(v); }
                    if (vehicles.size() == was) k++; }
            };
            const bool sane = std::isfinite(at.x + at.y + at.z + yaw) && std::fabs(at.x) < WORLD_HALF && std::fabs(at.z) < WORLD_HALF && ground(at, 0.5f) > -30.f;
            if (sane) {
                Vehicle* car = nullptr;
                if (h.contains("car")) {
                    const json& o = h["car"]; const VehicleDef* d = vehicleLib.get(o.value("model", "")); vec3 cp = readCol(o.value("pos", json()), at);
                    if (d && d->id == o.value("model", "") && std::isfinite(cp.x + cp.y + cp.z) && glm::length(cp - at) < 60.f) {
                        MyCar c; c.model = d->id; c.look = readLook(o); c.fuel = clampf(o.value("fuel", 0.7f), 0.f, 1.f); clear(cp); cp.y = std::max(ground(cp, 0.5f), -30.f);
                        car = bringCar(c, cp, o.value("yaw", 0.f));
                        if (car) {
                            const auto vehicleId = car->bodyId().GetIndexAndSequenceNumber();
                            int tracker = o.value("tracker", 0);
                            if (tracker == 1 || tracker == 2) {
                                theft::Device device{vehicleId};
                                device.arm(tracker == 2);
                                traffic.security.devices.push_back(device);
                            }
                            if (o.value("ignitionLocked", false)) traffic.security.ignitionLocks.push_back(vehicleId);
                        }
                        if (car) { car->kept = 0; car->driven = true; car->health = clampf(o.value("health", Vehicle::HEALTH), Vehicle::HEALTH * 0.3f, Vehicle::HEALTH); }
                    }
                } else if (driving)
                    for (size_t k = 0; k < myCars.size() && !car; k++) if (j["cars"][k].value("last", false) && !myCars[k].wrecked) { clear(at); car = bringCar(myCars[k], vec3(at.x, std::max(ground(at, 0.5f), -30.f), at.z), yaw); }
                if (driving && car) { boardTime = 0; enterVehicle(car); }
                else {
                    if (driving) { vec3 road = world.nearestRoadPoint(at); at = road; } // the car is gone: beside the road, not in the middle of nowhere
                    player.teleport(vec3(at.x, std::max(ground(at, 0.6f), -30.f) + 0.05f, at.z), yaw);
                }
                camYaw = yaw;
                here = h.dump();
            }
        }
    } catch (const json::exception& e) { LOGE("Save %d: %s", slot, e.what()); }
    LOGI("Progress loaded: $%d, %d jobs done", money, missionsPassed);
    showToast("Welcome back to Port Solace", 4.f);
    return true;
}

void Game::resetGame() {
    grenades.clear(); spikes.clear(); for (auto& g : gasPumps) g = {g.at}; peds.helmets.clear(); pump = {};
    endRace("New game"); bannerTimer = -1;
    for (auto& e : raceEvents) { e.place = 0; e.best = 0; }
    if (mission.active) { releaseCrew(); mission = Mission{}; }
    clearWanted(nullptr);
    if (current) exitVehicle();
    letGo(); grapple = {}; retry.ready = false;
    transfer.remaining = 0; endTumble(); if (playerRag > 0) ragdolls.release(playerRag); playerRag = 0; wastedTimer = bustedTimer = -1; here.clear();
    showMap = false; shopOpen = -1; closeStation(); closePayday(); closeCounter(); take = marked = 0; shopRest.clear();
    traffic.security = {}; traffic.autoDrive = {};
    lessonsDone=0; lessonSample=false; fenceBag={};
    hood={};closet={};gym={};meal={};money = 2500; playerHealth = 100; playerArmor = 0; missionsPassed = missionsFailed = 0;
    for (auto& e : vehicles) e.v->kept = 0;
    home={}; myCars.clear(); garage = {};
    fists = {};
    storeScanner = circuitKit = false; gadgets = {}; tagged = 0;
    arsenal = Arsenal{};
    arsenal.give(W_PISTOL, 48);
    arsenal.select(W_PISTOL);
    for (auto& c : contacts) { c.done = 0; c.bigDone = false; }
    player.outfit = player.ownLook;
    recentPlaces.clear();
    hour = 18.2f;
    player.teleport(world.data.spawnPos + vec3(0, 0.2f, 0), world.data.spawnYaw);
    camYaw = world.data.spawnYaw;
}

void Game::newGame() {
    resetGame();
    saveProgress();
    showToast("Welcome to Port Solace", 4.f);
}

void Game::loadGame(int slot) {
    if (!std::ifstream(slotFile(slot, ".json"))) return;
    resetGame();
    if (!loadProgress(slot)) showToast("That save could not be read", 4.f);
    else if (slot) saveProgress(); // carry on from here
}

std::string Game::whySaveNot() const {
    if (wantedStars > 0) return "Not while the police are after you";
    if (mission.active) return "Finish the job first";
    if (racing()) return "Finish the race first";
    if (wastedTimer >= 0 || bustedTimer >= 0 || tumble.down || tumble.leaving) return "Not right now";
    return saveEnabled ? "" : "Saving is off in this test run";
}

void Game::updateAutosave(float dt) {
    savedMark -= dt; autosaveTimer += dt;
    if (autosaveTimer > 60.f && whySaveNot().empty() && !stop.phase && transfer.remaining <= 0 && violence <= 0) saveProgress();
}

void Game::readSlots() {
    for (int i = 0; i < SAVE_SLOTS; i++) {
        const std::string name = i ? "Slot " + std::to_string(i) : "Autosave";
        slotUsed[i] = false; slotText[i] = name + ": empty";
        std::ifstream f(slotFile(i, ".json"));
        if (!f) continue;
        std::stringstream ss; ss << f.rdbuf();
        json j = json::parse(ss.str(), nullptr, false);
        if (j.is_discarded() || !j.is_object()) { slotText[i] = name + ": damaged"; continue; }
        try {
            slotUsed[i] = true;
            char when[40] = ""; if (std::time_t t = (std::time_t)j.value("savedAt", (int64_t)0); t > 0) if (std::tm* l = std::localtime(&t)) std::strftime(when, sizeof when, ", %d %b %H:%M", l);
            slotText[i] = name + ": " + j.value("place", std::string("Port Solace")) + ", $" + std::to_string(j.value("money", 0)) + ", " + std::to_string(j.value("missionsPassed", 0)) + " jobs" + when;
        } catch (const json::exception&) { slotUsed[i] = false; slotText[i] = name + ": damaged"; }
    }
}
