#include "game/passability.h"
#include "builder/port.h"
#include "game/road_guidance.h"
#include <cstring>
#include "game/game.h"
#include "game/city_config.h"
#include "game/district_life.h"
#include "game/street_awareness.h"
#include "game/pace.h"
#include "game/chase_camera.h"
#include "game/car_damage.h"
#include "game/sky.h"
#include "render/ui.h"
#include "game/map_icons.h"
#include <SDL3/SDL.h>
#include <algorithm>

int carPrice(const std::string&);

static constexpr float FIXED_DT = 1.f / 60.f;
static constexpr float HOURS_PER_SECOND = 24.f / (48.f * 60.f); // one in-game day = 48 minutes


bool Game::init(Renderer* r, Input* in, SDL_Window* w, const GameStartOptions& opt) {
    renderer = r; input = in; window = w; opts = opt;
    hour = opt.hour; bindFlight();
    std::string carsDoc,sitesDoc,armsDoc;
    if(loadGameFile("data/vehicles.json",carsDoc) && loadGameFile("data/venues.json",sitesDoc) && loadGameFile("data/weapons.json",armsDoc)){
        try{ cityData=city::load(carsDoc,sitesDoc,armsDoc); }
        catch(const std::exception& ex){LOGE("City config rejected: %s",ex.what());}
    }else LOGE("City data missing - using stock tables");
    showMap = opt.showMap;
    if (const char* e = getenv("BK_OVERLAY")) g_settings.perfOverlay = std::clamp(atoi(e), 0, 2); // debug
    if (const char* e = getenv("BK_MAPSORT")) nav.sort = std::clamp(atoi(e), 0, 18);
    if (opt.navSet) { nav.picked = true; nav.dest = opt.navTo; }

    // Loading frame
    {
        VkExtent2D e = renderer->screenSize();
        Lighting L = computeLighting(hour, 0.1f, 0);
        CameraView cv; cv.pos = dvec3(0, 50, 0); cv.forward = glm::normalize(vec3(0.3f, 0.05f, 1));
        ui::begin(&renderer->ui(), (float)e.width, (float)e.height, e.height / 1080.f);
        float s = e.height / 1080.f;
        ui::rect(0, 0, (float)e.width, (float)e.height, vec4(0.02f, 0.02f, 0.05f, 0.85f));
        ui::text(e.width * 0.5f, e.height * 0.42f, "BREAKAWAY", 72 * s, vec4(1, 0.35f, 0.65f, 1), 1);
        ui::text(e.width * 0.5f, e.height * 0.42f + 100 * s, "Building Port Solace...", 26 * s, vec4(0.8f, 0.9f, 1, 1), 1);
        renderer->renderFrame(cv, L, {}, 0);
    }

    physics.init();
    world.editable = opts.editor;
    if (!world.init(*renderer, physics, 1337)) return false;
    streetNames = world.data.streetNames; // one table for signs, GPS and police radio
    placedMarks();
    if (!vehicleLib.load(*renderer)) return false;
    {
        MeshBuilder mb; mb.addBox(vec3(0), vec3(0.5f), vec3(1), MatParams(), 0, true);
        cube = renderer->createMesh(mb);
        MeshBuilder hm; MatParams hp; hm.addSphere(vec3(0, 0.02f, 0), 0.142f, 14, vec3(1), hp); hm.addTube(vec3(0, -0.035f, 0), vec3(0, 0.0f, 0), 0.160f, 0.146f, 16, vec3(0.8f), hp); hm.addBox(vec3(0, 0.05f, 0.135f), vec3(0.05f, 0.03f, 0.02f), vec3(0.4f), hp); // a tactical helmet, for when it comes off
        helmetMesh = renderer->createMesh(hm);
    }
    initHumans(*renderer, opt.lowQuality); if (!getenv("BK_NOMOCAP")) mocap::load();
    slots.resize(world.data.parking.size());
    effects.ground = [this](vec3 p) { RayHit h = physics.castRay(p + vec3(0, 0.3f, 0), vec3(0, -1, 0), 12.f, true); return h.hit ? h.point.y : p.y - 50.f; };
    effects.init(*renderer);
    arsenal.give(W_PISTOL, 48); arsenal.select(W_PISTOL);
    if (opt.testWeapon >= 0) {
        for (int w = 1; w < W_COUNT; w++) arsenal.give(w, 300);
        arsenal.select(opt.testWeapon);
    }
    ragdolls.init(&physics);
    peds.init(&world.data, &physics, &ragdolls, opt.lowQuality);
    if (opt.crowdTest) peds.spawnMin = 0.f;
    if (opt.seed) { aiRng = Rng(opt.seed * 7919); peds.seed(opt.seed * 104729); }
    traffic.init(&world.data, opt.lowQuality); if (const char* n = getenv("BK_CARS")) traffic.maxCars = atoi(n); // debug

    for(const auto& lm:world.data.landmarks) if(lm.type==LandmarkType::Safehouse) {
        world.data.spawnPos=lm.pos; break;
    }
    vec3 spawn = world.data.spawnPos;
    float yaw = world.data.spawnYaw;
    if (opt.hasPos) { spawn = vec3(opt.x, world.data.heightAt(opt.x, opt.z) + 0.3f, opt.z); yaw = opt.yaw; }
    // stand on whatever is there (sidewalk slab, bridge)
    RayHit h = physics.castRay(spawn + vec3(0, 60, 0), vec3(0, -1, 0), 120, true);
    if (h.hit) spawn.y = h.point.y + 0.05f;
    for (auto& l : world.data.landmarks) // inside a shop: stand on its floor, not its roof
        if (l.enterable && spawn.x > l.inMn.x && spawn.x < l.inMx.x && spawn.z > l.inMn.y && spawn.z < l.inMx.y)
            spawn.y = l.floorY + 0.05f;
    player.init(physics, spawn, yaw);
    LOGI("Spawn at %.1f %.2f %.1f", spawn.x, spawn.y, spawn.z);
    if (opt.startWanted > 0) { wantedStars = std::min(opt.startWanted, 5); wantedHeat = 0; lastSeenPos = spawn; unitSpawnTimer = 0.5f; }
    camYaw = yaw; camPitch = opt.pitch; firstPerson = opt.firstPerson;

    if (opt.inCar) {
        Rng rr(7);
        const VehicleDef* d = vehicleLib.get(opt.vehicleId) ? vehicleLib.get(opt.vehicleId) : vehicleLib.get("sports");
        vec3 p = opt.hasPos ? spawn : spawn + glm::angleAxis(yaw, vec3(0, 1, 0)) * vec3(0, 0, 5.f); // out on the street
        float cy = opt.hasPos ? yaw : yaw + PI * 0.5f;
        RayHit g = physics.castRay(p + vec3(0, 30, 0), vec3(0, -1, 0), 60, true);
        if (g.hit) p.y = g.point.y;
        Vehicle* v = spawnVehicle(*d, p + vec3(0, 0.1f, 0), cy, d->colors[0], -1);
        camYaw = cy;
        enterVehicle(v);
    } else if (interiorAt(spawn) < 0) {
        bool inGarage = false;
        // a car waiting at the curb next to the safehouse
        const VehicleDef* d = vehicleLib.get("sports");
        vec3 p = spawn + glm::angleAxis(yaw, vec3(0, 1, 0)) * vec3(-4.5f, 0, 3.f); // parked at the kerb
        if (!opt.hasPos) for (auto& l : world.data.landmarks) if (l.type == LandmarkType::Safehouse && l.spots.size() > 1) { p = l.spots[1] + vec3(0, 0.3f, 0); inGarage = true; }
        RayHit g = physics.castRay(p + vec3(0, inGarage ? 1 : 30, 0), vec3(0, -1, 0), 60, true);
        if (g.hit) p.y = g.point.y;
        starter = spawnVehicle(*d, p, inGarage ? yaw : yaw + PI * 0.5f, d->colors[1], -1); // his own two-car garage, nose out
    }
    streamVehicles();

    // Weather: start part-way through a session so the sky already has some history.
    {
        uint32_t seed = opt.weatherSeed ? opt.weatherSeed : (uint32_t)SDL_GetPerformanceCounter();
        const WorldData* wd = &world.data;
        weather.init(seed, [wd](float x, float z) { return wd->heightAt(x, z); });
        if (opt.weather != WeatherMode::Dynamic) weather.setMode(opt.weather, vec2(spawn.x, spawn.z));
        weather.prewarm(opt.weather == WeatherMode::Dynamic ? 300.f : 90.f, hour, spawn);
        renderer->setWeatherMap(weather.map.data(), Weather::MAP_N, Weather::MAP_ORIGIN, Weather::MAP_SIZE);
        weather.mapDirty = false;
    }
    audioOk = audio.init();
    showToast("Welcome to Port Solace", 4.f);
    if (getenv("BK_ROAD_CHECK")) { // debug: run along every lane looking for anything solid or a step in the road
        int bad = 0;
        for (size_t ei = 0; ei < world.data.edges.size(); ei++) {
            const RoadEdge& e = world.data.edges[ei];
            for (int from : {e.a, e.b}) {
                TrafficLane l = traffic.lane((int)ei, from);
                float len = glm::length(l.b - l.a), lastY = -1e9f;
                vec2 dir = (l.b - l.a) / std::max(len, 0.01f);
                std::string what;
                for (float s = 0; s < len && what.empty(); s += 1.f) {
                    vec2 q = l.a + dir * s;
                    float yy = lerpf(l.y0, l.y1, s / len);
                    RayHit g2 = physics.castRay(vec3(q.x, yy + 3.f, q.y), vec3(0, -1, 0), 8.f, true);
                    if (!g2.hit) { what = "hole"; }
                    else {
                        float y = g2.point.y;
                        if (lastY > -1e8f && std::fabs(y - lastY) > 0.3f) what = "step " + std::to_string(y - lastY);
                        lastY = y;
                        for (float side : {-0.8f, 0.f, 0.8f}) {
                            vec3 o = vec3(q.x, y + 0.7f, q.y) + vec3(-dir.y, 0, dir.x) * side;
                            if (physics.castRay(o, vec3(dir.x, 0, dir.y), 1.f, true).hit) what = "blocked";
                        }
                    }
                    if (!what.empty()) { bad++; LOGI("road check: lane of edge %zu (%s%s) at %.0f,%.0f: %s", ei, e.bridge ? "bridge " : "", e.type == RoadType::Dirt ? "dirt" : "road", q.x, q.y, what.c_str()); }
                }
            }
        }
        LOGI("road check: %d bad lanes of %zu", bad, world.data.edges.size() * 2);
    }
    initMissions();
    initRaces();
    saveEnabled = !opts.noSave || getenv("BK_SAVE"); // BK_SAVE: test runs keep their progress too
    loadProgress();
    if (getenv("BK_COVERLIST")) { listCover(); for (size_t i = 0; i < world.data.landmarks.size(); i++) if (auto t = world.data.landmarks[i].type; t == LandmarkType::Docks || t == LandmarkType::Airstrip) dropBay((int)i); }
    if (opts.openShop && counterNear(player.position()) >= 0) openShop(counterNear(player.position()));
    if (const char* b = getenv("BK_BUY"); b && shopOpen >= 0) // debug: with --shop, buy these items, counted from 0: "3,12"
        for (std::string rest = b; !rest.empty(); rest = rest.find(',') == std::string::npos ? "" : rest.substr(rest.find(',') + 1)) { shopSel = std::clamp(atoi(rest.c_str()), 0, (int)shopItems.size() - 1); shopBuy(shopSel); }
    return true;
}

Vehicle* Game::spawnVehicle(const VehicleDef& d, vec3 pos, float yaw, vec3 color, int slot) {
    vehicles.push_back({std::make_unique<Vehicle>(physics, d, pos, yaw, color), slot});
    static int made = 0; vehicles.back().v->fuel = 0.38f + 0.55f * glm::fract(++made * 0.618f);
    if (slot >= 0) slots[slot].spawned = true;
    return vehicles.back().v.get();
}

void Game::streamVehicles() {
    vec3 pp = current ? current->position() : player.position();
    const float spawnR = 210.f, despawnR = 300.f; { static const char* b = getenv("BK_BUSY"); traffic.busy = racing() ? 0 : b ? std::clamp(atoi(b), 0, 3) : g_settings.busy; }
    // despawn far, unused vehicles
    for (size_t i = 0; i < vehicles.size();) {
        Vehicle* v = vehicles[i].v.get();
        vec3 rel = v->position() - vec3(cam.pos);
        float cd = glm::length(rel);
        bool unseen = cd > 45.f && glm::dot(rel / std::max(cd, 0.1f), cam.forward) < 0.35f;
        // hopelessly stuck or abandoned traffic is quietly tidied away once nobody is looking
        bool stale = vehicles[i].ai && unseen && (!vehicles[i].ai->enabled || vehicles[i].ai->blocked > 40.f);
        if (v != current && !vehicles[i].police && !vehicles[i].mission && (stale || glm::length(v->position() - pp) > (vehicles[i].ai ? (mobileDevice?250.f:300.f) + (traffic.busy ? 80.f : 0.f) : despawnR))) { // moving traffic is kept close, where it can be seen
            if(!stale&&vehicles[i].ai&&vehicles[i].ai->enabled){
                auto& ai=*vehicles[i].ai;
                if(ai.destination>=0&&ai.destination<int(world.data.parking.size())){
                    float metres=glm::length(v->position()-world.data.parking[ai.destination].pos);
                    traffic.remote.push_back({ai.tripId,ai.destination,metres/11.f+traffic.view.delay(ai.edge,ai.from)});
                }
            }
            if (vehicles[i].slot >= 0) slots[vehicles[i].slot].spawned = false;
            vehicles.erase(vehicles.begin() + i);
        } else i++;
    }
    fillTraffic(pp);
    // parked cars, the nearest first; the first time all at once, then a few at a time
    int movingCount = 0;
    for (const auto& e : vehicles) if (e.ai && e.ai->enabled) ++movingCount;
    const size_t most = renderer->quality.streets == 0 ? traffic.maxCars + 10 : (traffic.maxCars < 24 ? 52 : 140) * (traffic.busy ? traffic.more() * 1.1f : 1.f);
    int budget = vehicles.size() < 3 ? 60 : 6;
    std::vector<std::pair<float, size_t>> open;
    for (size_t s = 0; s < world.data.parking.size(); s++) {
        if (slots[s].shut && glm::length(world.data.parking[s].pos - pp) > despawnR) slots[s].spawned = slots[s].shut = false;
        if (!slots[s].spawned && !(racing() && raceRoad(vec2(world.data.parking[s].pos.x, world.data.parking[s].pos.z), 1.5f))) { float d = glm::length(world.data.parking[s].pos - pp); if (d < spawnR) open.push_back({d, s}); }
    }
    std::sort(open.begin(), open.end());
    for (auto [dist, s] : open) {
        if (budget <= 0) break;
        auto& ps = world.data.parking[s];
        static const bool old = getenv("BK_OLD") != nullptr; // debug: as it was, twins and all
        // somebody's car is standing there already (the saved one is put back where it was left, often in the very spot it came from).
        // The place stays shut until the player has been away: it would only ever make the same car again, right behind the first.
        bool taken = false;
        const vec2 axis(std::sin(ps.yaw),std::cos(ps.yaw)), across(-axis.y,axis.x);
        for (auto& e : vehicles) {
            const vec3 r = e.v->position() - ps.pos;
            if (std::fabs(r.y) > 2.5f || std::fabs(r.x) > 9.f || std::fabs(r.z) > 9.f) continue;
            const vec3 f = e.v->forward(), size = e.v->def.size;
            const float c = std::fabs(glm::dot(axis,vec2(f.x,f.z))), sn = std::fabs(glm::dot(across,vec2(f.x,f.z)));
            if (guidance::bayFits(glm::dot(axis,vec2(r.x,r.z)), glm::dot(across,vec2(r.x,r.z)),
                    .5f*(c*size.z+sn*size.x), .5f*(sn*size.z+c*size.x))) { taken = true; break; }
        }
        if (taken && !old) { slots[s].spawned = slots[s].shut = true; continue; }
        if (vehicles.size() + (size_t)std::max(0, traffic.maxCars - movingCount) >= most) { // full: the farthest parked car makes room, if it is a good way farther off
            size_t far_ = vehicles.size(); float fd = std::max(dist + 35.f, 120.f);
            for (size_t i = 0; i < vehicles.size(); i++) {
                auto& e = vehicles[i];
                if (e.slot < 0 || e.stolen || e.police || e.mission || e.ai || e.v.get() == current) continue;
                float d = glm::length(e.v->position() - pp); if (d > fd) { fd = d; far_ = i; }
            }
            if (far_ == vehicles.size()) break;
            eraseVehicle(vehicles[far_].v.get());
        }
        Rng rr(s * 7919 + 13);
        if (!ps.import && !rr.chance(traffic.busy ? (ps.lot ? 0.83f : 0.68f) : 0.75f)) { slots[s].spawned = true; continue; } // leave some spots empty (stay empty until streamed out)
        const VehicleDef* d = vehicleLib.randomCivilian(rr);
        if (ps.district == District::Downtown && rr.chance(0.25f)) d = vehicleLib.get("taxi");
        if (ps.import) { static const char* NEW[] = {"exec", "coupe", "mid", "slope", "grand", "nordic", "regal", "boxst", "quat", "ix", "sports", "boxer", "rover", "sweep", "hybrid", "ix"}; if (auto* in = vehicleLib.get(NEW[rr.next() % 16])) d = in; } // fresh off the ship
        if (d->size.z > 5.75f || d->size.x > 2.45f) d = vehicleLib.get("sedan");
        vec3 col = VehicleLibrary::randomPaint(*d, rr);
        bool twin = false; // the player's own came from here before the game was loaded
        for (auto& e : vehicles) if ((e.v->driven || e.v->kept) && d->colors.size() > 1 && e.v->def.id == d->id && glm::length(e.v->paint - col) < 0.004f) { twin = true; break; }
        if (twin && !old) { slots[s].spawned = slots[s].shut = true; continue; }
        // A few arriving customers start in the lot aisle and drive the
        // final metres into their bay. No teleport at the end of the manoeuvre.
        bool arriving = ps.lot && ps.aisle >= 4.f && dist > 38.f && !racing() && !wantedStars &&
                        movingCount < traffic.maxCars + 2 && s % 5 == 0;
        const vec3 start = ps.pos - vec3(axis.x,0,axis.y) * ps.aisle;
        if (arriving) {
            for (auto& other : vehicles)
                if (glm::length(other.v->position()-start)<5.8f) arriving = false;
            for (auto& ped : peds.peds)
                if (glm::length(ped.pos-start)<4.f) arriving = false;
        }
        Vehicle* parked = spawnVehicle(*d, arriving ? start : ps.pos, ps.yaw, col, (int)s);
        parked->dress(rr);
        if (arriving) {
            auto& entry = vehicles.back();
            entry.ai = std::make_unique<DriverAI>();
            entry.ai->bay = (int)s;
            parked->occupied = true;
            ++movingCount;
        }
        budget--;
    }
}

// Keeps the moving cars where the player is.
void Game::fillTraffic(vec3 pp) {
    traffic.focus = vec2(pp.x, pp.z);
    if (static vec3 last(1e9f); true) { traffic.filling = !racing() && glm::length(pp - last) > 120.f; last = pp; } // a new place, all at once: the streets are already full
    for (int i = 0; i < (racing() ? 1 : traffic.filling ? 260 : traffic.maxCars < 24 ? 2 : 4) * (traffic.busy ? 3 : 1); i++) spawnTraffic(pp);
    traffic.filling = false;

}

static int lastDraws = 0; // as the corner of the screen had it
void Game::spawnTraffic(vec3 pp) {
    int n = 0;
    for (auto& e : vehicles) if (e.ai && e.ai->enabled) n++;
    const auto here = district_life::area(world.data.districtAt(pp.x,pp.z),pp.x,pp.z);
    const int localCap = int(traffic.maxCars*(dev.density*.01f)*(traffic.busy ? std::max(.9f, district_life::at(here,hour).traffic)*traffic.more() : district_life::at(here,hour).traffic)+.5f);
    if (static const bool tell = getenv("BK_DENSITY") != nullptr; tell) if (static double next = 0; gameTime > next) { next = gameTime + 2.0; int near_ = 0, in = 0, parked = 0, stuck = 0; float pace = 0; for (auto& e : vehicles) { const bool on = e.ai && e.ai->enabled; const float d = glm::length(e.v->position() - pp); near_ += on && d < 90.f; in += on && d < 350.f; parked += !on; if (on) { pace += e.v->speed(); stuck += e.ai->blocked > 10.f; } }
        FrameProfile mean; for (auto& f : profHistory) { mean.update += f.update / 240.f; mean.physics += f.physics / 240.f; mean.stream += f.stream / 240.f; }
        LOGI("density %.0f: %d moving of %d, %d within 350 m, %d within 90 m, %d standing, %.1f m/s, %d stuck, sim %.2f ms, physics %.2f ms, stream %.2f ms, %d draws", gameTime, n, localCap, in, near_, parked, pace / std::max(1, n), stuck, mean.update, mean.physics, mean.stream, lastDraws); }
    if (n >= (racing() ? (traffic.maxCars < 24 ? 8 : 15) : localCap)) return;
    vec3 pos; float yaw; DriverAI ai;
    if (!traffic.pickSpawn(pp, vec3(cam.pos), cam.forward, traffic.filling ? 22.f : 50.f, traffic.maxCars < 24 ? 150.f : 180.f, aiRng, pos, yaw, ai)) return;
    if (racing() && raceRoad(vec2(pos.x, pos.z), 3.f)) return; // closed for the race
    const bool open = traffic.busy && TrafficSystem::openRoad(world.data.edges[ai.edge]); const float pace = open ? 11.f : 0.f; const vec3 way(std::sin(yaw), 0, std::cos(yaw)); // busy: on an open road he comes in at speed, so nobody behind has to brake for him
    for (auto& e : vehicles) { const vec3 r = e.v->position() - pos; if (glm::length(r) < 14.f) return; if (open && std::fabs(r.y) < 4.f && std::fabs(r.x * way.z - r.z * way.x) < 2.2f) { const float along = glm::dot(r, way), his = e.v->speed(); if (along > 0 ? along < 9.f + 1.25f * pace + std::max(0.f, pace * pace - his * his) / 10.f : -along < 9.f + 1.25f * his + std::max(0.f, his * his - pace * pace) / 10.f) return; } }
    RayHit g = physics.castRay(pos + vec3(0, 3.5f, 0), vec3(0, -1, 0), 10, true); // low enough to start under a tunnel roof
    if (g.hit) pos.y = g.point.y;
    const auto area = district_life::area(world.data.districtAt(pos.x,pos.z),pos.x,pos.z);
    auto choose = [&]() -> const VehicleDef* {
        const auto zone=world.data.districtAt(pos.x,pos.z);
        int district=zone==District::Beach?1:zone==District::Residential?2:
            zone==District::Industrial || zone==District::Port?3:zone==District::Glades?4:
            zone==District::Downtown || zone==District::Midtown?0:5;
        const auto region=zone==District::Brava||zone==District::Beach||zone==District::Keys?nightlife::Zone::Coast:
                          zone==District::Industrial||zone==District::Port?nightlife::Zone::Harbor:nightlife::Zone::Town;
        const bool commercial=region==nightlife::Zone::Harbor||zone==District::Downtown||zone==District::Midtown;
        if(!racing()&&(commercial||region!=nightlife::Zone::Town)){
            if(auto id=nightlife::model(region,commercial,hour,false,aiRng.next()))
                if(auto car=vehicleLib.get(id))return car;
        }
        if(auto id=cityData.choose(district,aiRng.next()))if(auto car=vehicleLib.get(id))return car;
        if (area != district_life::Area::Other)
            if (const char* id = district_life::model(area,aiRng.next()))
                if (auto* car = vehicleLib.get(id)) return car;
        if (const auto dd = world.data.districtAt(pos.x, pos.z); (dd == District::Industrial || dd == District::Port) && aiRng.chance(0.4f)) { static const char* const WORK[] = {"pickup", "ridge", "van", "boxtruck", "pickup"}; return vehicleLib.get(WORK[aiRng.next() % 5]); }
        return vehicleLib.randomCivilian(aiRng);
    };
    const VehicleDef* d = choose();
    vec3 col = VehicleLibrary::randomPaint(*d, aiRng);
    for (int t = 0; t < 5; t++) { // not the same model as one already about, if it can be helped
        bool twin = false;
        for (auto& e : vehicles) twin |= &e.v->def == d && glm::length(e.v->position() - pos) < 90.f && (t < 2 || glm::length(e.v->paint - col) < 0.25f);
        if (!twin) break;
        if (d->id != "taxi") d = choose();
        col = VehicleLibrary::randomPaint(*d, aiRng);
    }
    Vehicle* v = spawnVehicle(*d, pos + vec3(0, 0.15f, 0), yaw, col, -1);
    if (pace > 0) { physics.bodies().ActivateBody(v->bodyId()); physics.bodies().SetLinearVelocity(v->bodyId(), toJ(way * pace)); }
    v->dress(aiRng);
    v->occupied = true; // someone is driving it (headlights at night, steering assist)
    traffic.assignTrip(ai,v->bodyId().GetIndexAndSequenceNumber());
    vehicles.back().ai = std::make_unique<DriverAI>(ai);
}

Vehicle* Game::nearestEnterable(float maxDist) {
    Vehicle* best = nullptr; float bd = maxDist;
    for (auto& e : vehicles) {
        if (e.v->speed() > 5.f) continue;
        float d = glm::length(e.v->position() - player.position());
        if (e.v.get() == mission.car && d < maxDist) return mission.car; // the one the job is about
        if (d < bd) { bd = d; best = e.v.get(); }
    }
    return best;
}

void Game::enterVehicle(Vehicle* v) {
    for (auto& e : vehicles) {
        if (e.v.get() == v && e.police) policeCarTaken(v);
        if (e.v.get() == v && e.ai) {
            // carjacking: the driver bails out and runs
            if (e.ai->enabled) {
                e.confront = 0;
                peds.spawnFleeing(v->doorPosition(0), player.position(), e.seats > 0 ? &e.crew[0] : nullptr);
                Ped& driver = peds.peds.back();
                driver.witness = false; oustedId = driver.id;
                if (getenv("BK_STREET_TRACE")) LOGI("street %.2f: carjack %s at %.1f %.1f, player %.1f %.1f", gameTime, v->def.id.c_str(), v->position().x, v->position().z, player.position().x, player.position().z);
                jack = {};
                jack.driver = driver.id;
                jack.car = v->bodyId().GetIndexAndSequenceNumber();
                jack.side = boardTime > 0 ? transfer.side : 0;
                jack.roll = aiRng.f();
                const bool armed = !gunAway && arsenal.current != W_FIST && arsenal.def().slot != armory::Slot::Throwable && aimBlend > .35f;
                jack.intent = street::reaction(jack.roll,armed,false);
                driver.temper = jack.intent == street::Intent::Fight ? Ped::Brave : Ped::Timid;
                if (boardTime > 0) jackOut(*v, driver);
                reportCrime(15.f, 1, v->position(), true);
            }
            e.ai.reset();
        }
    }
    if (audioOk) {
        vec3 door = v->doorPosition();
        bool running = v->occupied || v->speed() > 1.f;
        audio.play(Sfx::DoorOpen, door);
        if (boardTime <= 0) later(0.5f, Sfx::DoorClose, door); // otherwise when the door gets there
        float on = std::max(0.55f, boardTime - 0.12f);
        if (!running && !traffic.security.pending) { if (v->def.motor > 0) later(on, Sfx::Chime, v->position(), 0.6f, 1.25f); else later(on, Sfx::CarStart, v->position(), 1.f, ENGINE_VOICES[v->def.engine].starter); engineDelay = on + 0.8f; }
    }
    if (!v->occupied && !v->wrecked)
        for (auto& e : vehicles) if (e.v.get() == v && e.slot >= 0 && !e.stolen) { e.stolen = true; reportCrime(8.f, 1, v->position(), true); } // breaking into a parked car in front of an officer
    arsenal.enterCar(); heldShot=false;
    current = v; v->driven = true;
    v->occupied = true;
    v->playerDriving = true; v->gentle = false;
    player.setEnabled(false);
    physics.bodies().ActivateBody(v->bodyId());
    // vehicle up-right if it was lying on its side
    if ((v->rotation() * vec3(0, 1, 0)).y < 0.5f) v->resetUpright();
    camDist = v->def.size.z * 1.25f + 2.8f;
    showToast(v->def.name, 2.f);
}

void Game::exitVehicle(int side) {
    if(flight.active && flight.active==current){flight.control(*current,false);flight.clear();}
    if (!current) return;
    if (side < -1) side = doorSide(*current);
    vec3 door = current->doorPosition(std::max(side, 0));
    if (side < 0) { // boxed in on both sides: over the back, or the front
        const float l = current->def.size.z * 0.5f + 0.6f;
        const bool behind = !physics.castRay(current->position(), -current->forward(), l + 0.3f, true).hit;
        door = current->position() + current->forward() * (behind ? -l : l);
    }
    RayHit h = physics.castRay(door + vec3(0, 1.6f, 0), vec3(0, -1, 0), 10, true);
    if (h.hit) door.y = h.point.y + 0.05f;
    else door.y = std::max(door.y, world.data.heightAt(door.x, door.z) + 0.05f);
    float yaw = std::atan2(current->forward().x, current->forward().z);
    if (audioOk) { audio.play(Sfx::DoorOpen, door); if (opts.bot || current->speed() >= 3.f) later(0.45f, Sfx::DoorClose, door, 0.9f); }
    current->occupied = false;
    current->playerDriving = false;
    current->setInput({0, 0, 0, true}, FIXED_DT);
    current = nullptr;
    arsenal.leaveCar(); heldShot=false;
    player.setEnabled(true);
    player.teleport(door, yaw);
    camDist = 4.2f;
}

void Game::onFocusLost() {
    saveProgress(); // on a phone this may be the last thing that runs
    if (!paused) { paused = true; menuIndex = 0; menuPage = 0; }
    input->setRelativeMouse(window, false);
}

// Keep the map, chimes and driver on the same vehicle-specific route.
void Game::checkRoadRoute(float dt){
    vec2 goal;
    auto& drive=traffic.autoDrive;
    if(!current||flight.active||racing()||!navTarget(goal)){
        nav.checkedCar=nullptr;drive.recovery=-1;
        if(drive.active)drive.stop("Cancelled");
        return;
    }
    bool changed=nav.checkedCar!=current||glm::length(goal-nav.checkedGoal)>1.f;
    bool replanned=nav.timer>=.9999f||drive.replan; drive.replan=false;
    if(!changed&&!replanned&&drive.recovery>=0&&drive.active)return;
    if(!changed&&!replanned&&(nav.checkIn-=dt)>0)return;
    nav.checkedCar=current;nav.checkedGoal=goal;nav.checkIn=.8f;
    routing::Graph graph(world.data);
    graph.solid=traffic.solidLines;
    auto profile=routing::profile(current->def);
    for(auto& u:units)if(u.block&&u.car)graph.obstacle(u.blockPos,2,true);
    if(changed)nav.past=0;
    nav.past=std::max(0.f,nav.past-.8f); // seconds for which cars that stand about are no reason to look for another way
    if(nav.past<=0)for(auto& e:vehicles){
        if(e.v.get()==current||e.v->speed()>.5f)continue;
        if(e.v->wrecked||(!e.ai&&!e.v->occupied))
            graph.obstacle(e.v->position(),e.v->def.size.x*.5f,e.v->wrecked);
    }
    for(int edge:traffic.blockedRoads)graph.mask[edge].blocked=true;
    for(auto [edge,height]:traffic.overhead)graph.mask[edge].clearance=height;
    if(!changed&&!replanned&&!nav.path.empty()&&!wrongWay()){
        bool open=true;
        for(size_t j=nav.at;j<nav.directed.size();++j){
            if(j>=traffic.gpsLanes.size()||!graph.laneFits(nav.directed[j],traffic.gpsLanes[j],profile)){open=false;break;}
        }
        if(open)return;
    }
    vec3 f=current->forward();
    auto result=graph.route(current->position(),{f.x,f.z},goal,profile);
    if(result.edges.empty()&&nav.past<=0){ // a car left in the road closes it only if there is another way: otherwise whoever drives goes round it
        routing::Graph open(world.data);open.solid=traffic.solidLines;
        for(auto& u:units)if(u.block&&u.car)open.obstacle(u.blockPos,2,true);
        for(int edge:traffic.blockedRoads)open.mask[edge].blocked=true;
        for(auto [edge,height]:traffic.overhead)open.mask[edge].clearance=height;
        graph.mask=open.mask;nav.past=25.f;
        result=graph.route(current->position(),{f.x,f.z},goal,profile);
    }
    // Probe only candidate roads. Failed headroom checks survive subsequent
    // searches in this world, without multiplying ray casts by the entire graph.
    while(!result.edges.empty()){
        bool blocked=false;
        for(int state:result.edges){
            int i=state/2;
            if(traffic.overhead.count(i))continue;
            auto& edge=world.data.edges[i];
            auto& a=world.data.nodes[edge.a];auto& b=world.data.nodes[edge.b];
            float span=glm::length(b.pos-a.pos);
            int samples=std::max(1,int(std::ceil(span/8.f)));
            float clearance=100.f;
            for(int k=0;k<samples;k++){
                float t=(k+.5f)/samples;
                vec2 p=a.pos+(b.pos-a.pos)*t;
                vec3 at(p.x,std::lerp(a.y,b.y,t)+.55f,p.y);
                auto hit=physics.castRay(at,vec3(0,1,0),8.f,true);
                if(hit.hit)clearance=std::min(clearance,.55f+hit.fraction*8.f);
            }
            traffic.overhead[i]=clearance;
            graph.mask[i].clearance=clearance;
            if(clearance<profile.height+.25f)blocked=true;
        }
        if(!blocked)break;
        result=graph.route(current->position(),{f.x,f.z},goal,profile);
    }
    traffic.gpsEdges=result.edges;traffic.gpsLanes=std::move(result.lanes);
    nav.directed=std::move(result.edges);
    nav.path=std::move(result.points);nav.at=0;nav.turns.clear();
    nav.here=nav.path.empty()?vec2(current->position().x,current->position().z):nav.path.front();
    nav.plannedTo=goal;nav.timer=1.f;
    drive.recovery=result.recovery;drive.legs=0;drive.settle=0;
    if(nav.path.empty()){
        if(nav.routeStatus!="no_passable_route"||changed)showToast("No passable route",2.f);
        drive.stop("no_passable_route");
    }else{
        findTurns();
        if(drive.active)drive.joining=true;
    }
    nav.routeStatus=result.status;
}

void Game::fixedStep(float dt) {
    const Actions& a = input->a;
    if (current && current==flight.active) flight.step(*current,a,dt);
    else if (current) {
        VehicleInput vi{a.throttle, a.brake, a.steer, a.handbrake};
        if (opts.autoDrive) { vi.throttle = 0.75f; vi.steer = gameTime > opts.autoSteerAt ? opts.autoSteer : 0.f; vi.brake = 0; vi.handbrake = opts.autoSlide > 0 && gameTime > opts.autoSteerAt && gameTime < opts.autoSteerAt + opts.autoSlide; }
        if (opts.bot && botDriving) { if (botBrake) vi = {0, 1.f, 0, false}; else policeDrive(botUnit, dt, vi); }
        if (racing() && !race.cars.empty()) {
            if (race.stage == Race::Countdown) vi = {0, 0, a.steer, true};
            else if (opts.bot) raceDrive(race.cars[0], dt, vi);
        }
        if (tumble.leaving) vi = {0, 0, a.steer * 0.5f, false}; // nobody is on the brake
        else if (transfer.remaining > 0) vi = {0, 0, 0, true};
        current->setInput(vi, dt);
    }
    // what AI drivers must avoid: every vehicle, the player and pedestrians on foot
    trafficBodies.clear();
    for (auto& e : vehicles) {
        vec3 f = e.v->forward();
        vec2 f2(f.x, f.z);
        const bool staged = (event.kind == StreetEvent::Stop && event.stage == 0) && (e.v.get() == event.car || e.v.get() == event.other); // at the kerb for a while: others go round
        bool driven = !staged && ((e.ai && e.ai->enabled) || (e.police && e.v->occupied) || (e.v.get() == current && road.still < 7.f));
        trafficBodies.push_back({e.v->position(), e.v->velocity(), e.v->def.size.z * 0.5f, e.v.get(), glm::length(f2) > 0.1f ? glm::normalize(f2) : vec2(0), e.v->def.size.x * 0.5f,
                                 !driven && e.v->speed() < 0.4f, e.v->signal, e.v.get() == current,
                                 e.v->bodyId().GetIndexAndSequenceNumber(), e.ai && (e.ai->waiting || e.ai->bay >= 0 || e.ai->hold > 0)});
    }
    if (!current) {
        footStill = glm::length(player.velocity) < 0.3f ? footStill + dt : 0.f;
        trafficBodies.push_back({player.position(), player.velocity, 0.5f, &player});
        trafficBodies.back().player = true; trafficBodies.back().parked = footStill > 6.f; // someone standing in the road: they go round in the end
    }
    for (auto& p : air.fleet) if (p.v->position().y < 6.f) { const vec3 f = p.v->forward(); trafficBodies.push_back({p.v->position(), p.v->velocity(), p.v->def.size.z * .5f, p.v.get(), glm::normalize(vec2(f.x, f.z) + vec2(1e-5f, 0)), 2.5f, p.v->speed() < .4f}); }
    traffic.newStep(dt); traffic.clock = world.clock;
    for (auto& p : peds.peds) if (p.state != Ped::Dead) { trafficBodies.push_back({p.pos, p.vel, 0.45f, &p}); trafficBodies.back().kerb = p.state == Ped::Walk; }
    traffic.sirens.clear();
    if (wantedStars > 0)
        for (auto& u : units)
            if (u.car && u.inCar == u.seats && u.mode == PoliceUnit::Chase) traffic.sirens.push_back({u.car->position(), u.car->velocity(), 1.f, u.car});
    if (stop.phase == 1 && stop.car) traffic.sirens.push_back({stop.car->position(), stop.car->velocity(), 1.f, stop.car});
    for (auto& u : units) if (preyOf(u)) traffic.sirens.push_back({u.car->position(), u.car->velocity(), 1.f, u.car});
    for (auto& e : vehicles) {
        Vehicle* v = e.v.get();
        if (v != current) {
            if (e.police) {
                PoliceUnit* u = nullptr;
                for (auto& pu : units) if (pu.car == v) u = &pu;
                VehicleInput vi{0, 0, 0, true};
                if (u && u->inCar == u->seats && u->mode != PoliceUnit::OnFoot && (v->rotation() * vec3(0, 1, 0)).y > 0.5f) {
                    if (u->patrol && u->mode == PoliceUnit::Leave && !u->pulling && !preyOf(*u)) { // on patrol: drives like everyone else
                        if (u->lane.edge < 0) traffic.join(*v, u->lane);
                        traffic.drive(u->lane, *v, trafficBodies, dt, aiRng, vi.throttle, vi.brake, vi.steer);
                        vi.handbrake = false;
                        if (vi.brake > .02f && !u->lane.reversingNow && glm::dot(v->velocity(),v->forward()) < 1.2f) { vi.brake = 0; vi.handbrake = true; } // the pedal would start to reverse
                        u->lane.enabled = true; u->lane.stuck = 0;
                        v->signal = traffic.turnSignal(u->lane, vec2(v->position().x, v->position().z));
                    } else { u->lane = DriverAI{}; policeDrive(*u, dt, vi); }
                }
                v->setInput(vi, dt);
                v->occupied = u && u->inCar > 0;
                v->prePhysics(dt);
                continue;
            }
            if (Racer* r = racing() ? racerOf(v) : nullptr) {
                VehicleInput vi{0, 0, 0, true};
                if (race.stage != Race::Countdown && !r->out) raceDrive(*r, dt, vi);
                v->setInput(vi, dt);
                v->prePhysics(dt);
                continue;
            }
            if (e.ai && e.ai->enabled && (v->rotation() * vec3(0, 1, 0)).y < 0.5f && v->speed() < 3.f) {
                // rolled over: the driver crawls out and runs
                e.ai->enabled = false;
                peds.spawnFleeing(v->position() + vec3(0, -0.4f, 0) + v->rotation() * vec3(v->def.size.x * 0.5f + 0.9f, 0, 0), v->position() + vec3(0, 0, 1), e.seats > 0 ? &e.crew[0] : nullptr);
            }
            if (e.ai && e.ai->enabled) {
                if (v->lastImpact > 9.f && !e.ai->panic) { e.ai->panic = true; e.ai->panicTimer = 5.f; }
                VehicleInput vi;
                if (e.ai->edge >= 0) traffic.drive(*e.ai, *v, trafficBodies, dt, aiRng, vi.throttle, vi.brake, vi.steer);
                else vi = {0,0,0,true};
                if (vi.brake > .02f && !e.ai->reversingNow && glm::dot(v->velocity(),v->forward()) < 1.2f) { vi.brake = 0; vi.handbrake = true; } // the pedal would start to reverse
                v->signal = traffic.turnSignal(*e.ai, vec2(v->position().x, v->position().z));
                // Occasional, forward-only parking. Keep normal road behaviour
                // until a free space has a clear approach on this side.
                auto& motor = *e.ai;
                const vec3 pos = v->position(), nose = v->forward();
                const vec2 f(nose.x,nose.z), right(-f.y,f.x);
                const bool inLot = e.slot >= 0 && motor.bay == e.slot && world.data.parking[e.slot].lot;
                if (inLot) motor.waiting = false;
                else if (motor.panic || wantedStars || racing() || e.mission || v->driven ||
                    v->def.size.z > 5.4f || v->def.size.x > 2.3f || event.car == v || event.other == v)
                    motor.bay = -1;
                else if (motor.bay < 0 && (motor.bayScan -= dt) <= 0) {
                    motor.bayScan = motor.destination>=0?.55f:6.f + float(v->bodyId().GetIndexAndSequenceNumber() % 7);
                    if (v->speed() > 2.f && v->speed() < 12.f && motor.edge >= 0 && world.data.edges[motor.edge].type != RoadType::Highway && !motor.waiting && !motor.backing) {
                        for (size_t j = 0; j < slots.size(); ++j) {
                            if (!slots[j].spawned || slots[j].shut || world.data.parking[j].lot) continue;
                            const auto& bay = world.data.parking[j];
                            if(motor.destination>=0&&motor.destination<int(world.data.parking.size())&&glm::length(bay.pos-world.data.parking[motor.destination].pos)>65.f)continue;
                            const vec3 r = bay.pos - pos;
                            if (std::fabs(r.y)>1.6f || std::fabs(r.x)>24.f || std::fabs(r.z)>24.f) continue;
                            const vec2 delta(r.x,r.z), axis(std::sin(bay.yaw),std::cos(bay.yaw));
                            const float x = glm::dot(delta,right), z = glm::dot(delta,f);
                            if (x < 1.3f || x > 4.f || z < 12.f || z > 22.f || glm::dot(f,axis) < .98f) continue;
                            const vec3 ray(delta.x,0,delta.y);
                            if (physics.castRay(pos + vec3(0,.4f,0), glm::normalize(ray),glm::length(ray),true).hit) continue;
                            bool free = true;
                            for (const auto& other : vehicles)
                                if (other.slot == (int)j || (other.ai && other.ai->bay == (int)j)) free = false;
                            if (!free) continue;
                            motor.bay = (int)j; motor.bayTime = 0; break;
                        }
                    }
                }
                if (motor.bay >= 0) {
                    const auto& bay = world.data.parking[motor.bay];
                    vec2 axis(std::sin(bay.yaw),std::cos(bay.yaw)), normal(-axis.y,axis.x);
                    vec2 delta(bay.pos.x-pos.x,bay.pos.z-pos.z);
                    const float left = glm::dot(delta,axis), offset = glm::dot(delta,normal);
                    bool clear = true;
                    for (const auto& b : trafficBodies) {
                        if (b.id == v || std::fabs(b.pos.y-pos.y)>2.f) continue;
                        vec2 rel(b.pos.x-pos.x,b.pos.z-pos.z);
                        float z = glm::dot(rel,axis);
                        if (z < -1.f || z > left + b.radius + 2.9f) continue;
                        float blend = clampf(z/std::max(left - 3.f,1.f),0.f,1.f);
                        if (std::fabs(glm::dot(rel,normal)-offset*blend) < b.halfW+v->def.size.x*.5f+.35f) clear = false;
                    }
                    if (inLot && !clear) {
                        vi = {0,0,0,true};
                    } else if (!clear || motor.backing > 0 || (motor.bayTime += dt)>11.f || left < -.6f || glm::dot(f,axis)<.78f) {
                        motor.bay = -1;
                    } else {
                        vi.handbrake = false;
                        v->signal = -1;
                        const float heading = std::atan2(glm::dot(axis,right),glm::dot(axis,f));
                        const float error = heading + std::atan2(offset, std::max(2.f,left*.48f));
                        vi.steer = v->steerFor(clampf(error*1.25f,-.5f,.5f));
                        float target = std::min(5.f, std::max(0.f,left*.86f));
                        if (motor.waiting) target = 0;
                        const float diff = target - v->forwardSpeed();
                        vi.throttle = clampf(diff*.32f,0.f,.45f);
                        vi.brake = clampf(-diff*.6f,0.f,1.f);
                        vi.handbrake = target < .4f && v->speed()<1.f;
                        if (vi.handbrake) {
                            vi.throttle = vi.brake = 0;
                            if (std::fabs(offset)<.42f && std::fabs(heading)<.15f && left < .5f) {
                                e.slot = motor.bay; motor.enabled = false; v->occupied = false;
                            } else if (!motor.waiting) motor.bay = -1;
                        }
                    }
                }
                // Recheck after the parking controller. A partial brake selects
                // reverse at low forward speed on the AI powertrain.
                if(!motor.reversingNow&&vi.brake>.02f&&glm::dot(v->velocity(),v->forward())<1.2f){
                    vi.throttle=vi.brake=0;vi.handbrake=true;
                }
                v->gentle = !e.ai->panic;
                v->setInput(vi, dt);
                if (inLot && motor.bay < 0) { motor.enabled = false; motor.bay = e.slot; }
                if (!motor.enabled && e.slot >= 0 && motor.bay == e.slot) { v->signal = 0; e.ai.reset(); }
            } else {
                if (e.ai) v->occupied = false;
                v->signal = 0;
                v->setInput({0, 0, 0, true}, dt);
            }
        }
        v->prePhysics(dt);
    }
    static const char* carState = getenv("BK_CAR"); // debug: look at a wreck or at the indicators
    if (carState && current) { if (carState[0] == 'w') { current->wrecked = true; current->paint = vec3(0.08f); } else current->hazard = true; }
    swimCorrected = false;
    if (current || wastedTimer >= 0 || tumble.down || bustedTimer >= 0) swim = {};
    // player movement relative to the camera
    vec2 mv(0);
    if (!current) {
        float sx = std::sin(camYaw), cz = std::cos(camYaw);
        mv = vec2(sx * a.move.y - cz * a.move.x, cz * a.move.y + sx * a.move.x);
        if (opts.autoRun && bustedTimer < 0) mv = vec2(std::sin((float)gameTime * 0.25f), std::cos((float)gameTime * 0.25f)); // debug: jog in a wide circle
        bool sprint = a.sprint;
        if (static const bool about = getenv("BK_UTURN") != nullptr; about) { // debug: sprint one way for two seconds, then back
            static float t = 0; t += dt; mv = vec2(0, t < 2.f ? 1 : -1); sprint = true;
            if (*getenv("BK_UTURN") == '2') sprint = false, mv.y = std::max(mv.y, 0.f); // or jog, and stop dead
            if (t > 1.9f && t < 3.2f && (int)(t * 60) % 4 == 0) LOGI("uturn t=%.2f yaw=%.0f speed=%.1f x=%.2f z=%.2f", t - 2.f, player.yaw * 57.3f, glm::length(vec2(player.velocity.x, player.velocity.z)), player.position().x, player.position().z);
        }
        if (static const char* w = getenv("BK_WALK"); w) { float x = 0, y = 0; int run = 0; float until = 1e9f; sscanf(w, "%f,%f,%d,%f", &x, &y, &run, &until); const bool go = gameTime < until; mv = go ? vec2(x, y) : vec2(0); sprint = go && run != 0; } // debug: keep going that way (world x, z)
        if (wastedTimer >= 0) mv = vec2(0);
        bool strafe = aimingNow(); float face = camYaw;
        if (arsenal.current == W_FIST && !swim.active) { strafe = melee.square != 0; if (strafe) { face = melee.face; sprint = false; } } // bare hands: squared up to somebody, not to the view
        if (cover.on && jumpQueued) { leaveCover(); jumpQueued = false; }
        if (cover.on && !stepCover(dt, mv, sprint, strafe, face)) sprint = a.sprint;
        if (static const char* pl = getenv("BK_POOL"); pl) { // debug: into the pool with that number, near the side towards +x
            static bool in = false; if (!in && gameTime > 0.8 && !world.data.pools.empty()) { in = true; const auto& q = world.data.pools[atoi(pl) % world.data.pools.size()]; player.teleport({q.x + q.halfX - 1.5f, q.surface + 0.05f, q.z}, 0); LOGI("pool at %.1f %.1f %.1f", q.x + q.halfX, q.surface, q.z); }
            if (in && (int)(gameTime * 60) % 12 == 0) LOGI("pool climb %.2f sink %.2f rim %.2f active %d y %.2f x %.2f", swim.climb, swim.sink, swimRim, swim.active, player.position().y, player.position().x);
        }
        const vec3 here = player.position();
        if (player.enabled && wastedTimer < 0 && bustedTimer < 0 && !tumble.down && transfer.remaining <= 0) {
            const swimming::Pool* basin = nullptr;
            const float level = world.data.waterLevelAt(here.x,here.z,here.y); // the sea, or a lake with a level of its own
            if (here.y > WATER_LEVEL) for (const auto& pool : world.data.pools)
                if (pool.contains(here.x,here.y,here.z)) { basin = &pool; break; }
            const float depth = level-world.data.heightAt(here.x,here.z);
            const float along = world.data.tunnel.along({here.x,here.z},0.8f);
            // A swimmer can cross the roofed section on the surface.
            const bool tunnel = along >= 0 && (here.y < -3.f || !world.data.tunnel.covered(here));
            swim.update(dt,here.y-level,depth,basin,tunnel,mv.x,mv.y,sprint,here.x,here.z);
            if (swim.climb > 0) { // out over the side: facing it, hands on the rim
                const float dx = basin ? basin->halfX - std::fabs(here.x - basin->x) : 0.f, dz = basin ? basin->halfZ - std::fabs(here.z - basin->z) : 0.f;
                swimRim = std::max(0.f, swim.nx != 0 ? dx : dz);
                player.yaw += clampf(wrapAngle(std::atan2(swim.nx, swim.nz) - player.yaw) * expDecay(9.f, dt), -6.f * dt, 6.f * dt);
            }
            if (swim.active) {
                if (cover.on) leaveCover();
                sprint = false; strafe = strafe && swim.wading;
                jumpQueued = false;
                // Invert the walk/run input curve so the collision controller
                // follows the swimmer's glide rather than a full running stride.
                float stick = pace::stickFor(swim.speed);
                mv = vec2(swim.vx,swim.vz)*(stick/std::max(0.001f,swim.speed));
            }
        } else swim = {};
        player.pose.swim = swim.blend; player.fixedUpdate(dt, mv, sprint, jumpQueued && wastedTimer < 0, strafe, face);
        if (swim.active && !swim.pool && !swim.wading) {
            vec3 p = player.position();
            const float level = world.data.waterLevelAt(p.x,p.z,p.y); float depth = level-world.data.heightAt(p.x,p.z);
            if (depth >= 0.68f) {
                float y = level + swim.floatHeight(depth);
                if (p.y < y-0.016f) {
                    // Keep horizontal contacts resolved by the normal character sweep.
                    vec3 velocity = player.velocity;
                    p.y = y;
                    swimPrevious = here;
                    swimCorrected = true;
                    player.teleport(p,player.yaw);
                    player.launch({velocity.x,0,velocity.z});
                }
            }
        }
        if (swim.active && !swim.wading) { // white water where the arms go in and the feet beat, a big one when he drops in from above
            const vec3 f(std::sin(player.yaw), 0, std::cos(player.yaw)), left(f.z, 0, -f.x), go(swim.vx, 0, swim.vz);
            vec3 top = player.position(); top.y += 1.36f - swim.sink; // a little proud of still water, or the swell hides it
            static float stroke = 0; const float was = stroke, now = stroke = player.pose.stroke;
            if (swimEntry) { swimEntry = false; const float hard = saturate((-fallSpeed - 1.f) / 9.f); effects.splash(top, go, 0.35f + 0.9f * hard); if (audioOk) audio.play(Sfx::Wave, top, 0.35f + 0.5f * hard, 1.9f - 0.5f * hard); }
            const float lay = smoothstepf(0.35f, 1.1f, swim.speed);
            if (lay > 0.4f) for (int i = 0; i < 2; i++) {
                const float at = i ? PI : 0.f; // the arm is furthest forward here, and goes in
                if (std::floor((now - at) / (2.f * PI)) != std::floor((was - at) / (2.f * PI))) { effects.splash(top + f * 0.65f + left * (i ? -0.22f : 0.22f), go, 0.32f * lay); if (audioOk) audio.play(Sfx::Wave, top, 0.13f, 2.3f + 0.2f * i); }
                if (std::floor((now * 3.f + at) / (2.f * PI)) != std::floor((was * 3.f + at) / (2.f * PI))) effects.splash(top - f * 1.15f + left * (i ? -0.1f : 0.1f), go, 0.12f + 0.10f * lay); // the feet
            }
        } else { swimEntry = true; fallSpeed = player.velocity.y; }
        jumpQueued = false;
    }
    if (wastedTimer >= 0 && !current && !playerRag) { // the player drops where they stood
        BonePose bp;
        solveHuman(skeleton(player.outfit.female), player.pose, bp);
        playerRag = ragdolls.spawn(bp, player.position() + vec3(0, 0.02f, 0), glm::angleAxis(player.yaw, vec3(0, 1, 0)), 1.f, player.outfit.female, player.velocity, playerKick);
        if (!playerRag) playerRag = -1;
        playerKick = vec3(0);
    }
    if (opts.lineup == 5 || opts.lineup == 7) renderLineup(true);
    static const bool knock = getenv("BK_KNOCK") != nullptr; // debug: everyone nearby is bowled over after a second
    if (static bool set = false; knock && *getenv("BK_KNOCK") == '3' && !set && current && gameTime > 0.25) { // 3: three people stood in front of the car (send it off with BK_LAUNCH)
        set = true; int n = 0; vec3 f = current->forward(), at = current->position() + f * (current->def.size.z * 0.5f + 5.f);
        for (auto& p : peds.peds) if (n < 3 && !p.cop) { p.state = Ped::Cower; p.panic = 20; p.companion = 0; p.pos = at + vec3(f.z, 0, -f.x) * ((n - 1) * 0.75f); p.pos.y = player.position().y; p.threat = p.pos + f * 20.f; n++; }
    }
    if (static bool done = false; knock && *getenv("BK_KNOCK") != '3' && !done && gameTime > (*getenv("BK_KNOCK") == '2' ? 2.2 : 1.0)) { // 2: everyone nearby is shot, a little later
        done = true;
        for (size_t i = 0; i < peds.peds.size(); i++)
            if (float away = glm::length(peds.peds[i].pos - player.position()); *getenv("BK_KNOCK") == '2') { // BK_PART: 0 head .. 8 shin (body_hit.h), else a different one for everybody; BK_SIDE 1: the right one; BK_ROUNDS: how many
                if (away < 30.f) { static const char* part = getenv("BK_PART"); static const int side = getenv("BK_SIDE") ? 1 : 0, rounds = getenv("BK_ROUNDS") ? atoi(getenv("BK_ROUNDS")) : 1;
                    for (int k = 0; k < rounds; k++) peds.shootAt((int)i, part ? atoi(part) : (int)(i % 9), side, player.position() + vec3(0, 1.4f, 0), WEAPONS[W_PISTOL].damage, street_motion::bullet(WEAPONS[W_PISTOL].impulse)); } }
            else if (away < 30.f) peds.damage((int)i, i % 4 == 0 ? 500.f : 40.f, glm::angleAxis((float)i, vec3(0, 1, 0)) * vec3(0, 2.f, 7.f));
    }
    double tp = nowMs();
    hitLamps(dt); hitFences(dt);
    if (recorder.active) {
        recorder.beginTick();
        for (auto& e : vehicles) e.v->traceBefore = e.v->velocity();
    }
    stepPlanes(dt, false);
    if(current)for(auto& e:vehicles)if(e.ai)e.preImpact=e.v->velocity();
    world.minute = hour * 60; world.sail(physics, dt); physics.step(dt);
    stepPlanes(dt, true);
    if (recorder.active) for (auto& e : vehicles)
        e.v->traceImpulse = e.v->def.mass * glm::length(e.v->velocity()-e.v->traceBefore);
    world.updateLamps(physics, playerTargetPos());
    world.clock += dt;
    ragdolls.watcher = playerTargetPos();
    ragdolls.postStep(dt);
    g_prof.physics += (float)(nowMs() - tp); g_prof.physSteps++;
    updateCrashes(dt);
    // Only a square, level rear impact with a sudden longitudinal momentum transfer.
    if(current&&!flight.active&&current->forwardSpeed()>8.f){
        vec3 nose=current->forward();
        for(auto& e:vehicles){
            auto& car=*e.v;
            if(!e.ai||&car==current||car.wrecked||glm::dot(nose,car.forward())<.88f)continue;
            if(std::none_of(touches.begin(),touches.end(),[&](const auto& hit){
                return hit.fresh&&((hit.a==car.bodyId()&&hit.b==current->bodyId())||
                       (hit.b==car.bodyId()&&hit.a==current->bodyId()));
            }))continue;
            vec3 delta=car.position()-current->position();
            float gap=glm::dot(delta,nose)-.5f*(car.def.size.z+current->def.size.z);
            if(gap<-.9f||gap>1.f||std::abs(delta.y)>.55f||std::abs(nose.y)>.1f||
               std::abs(delta.x*nose.z-delta.z*nose.x)>.72f)continue;
            auto& bi=physics.bodies();
            auto id=car.bodyId();
            vec3 after=fromJ(bi.GetLinearVelocity(id));
            vec3 before=e.preImpact;
            if(glm::dot(after-before,nose)<2.f||std::abs(before.y)>1.f)continue;
            if(after.y>1.6f){after.y=1.6f;bi.SetLinearVelocity(id,toJ(after));}
            vec3 axis=glm::normalize(vec3(-nose.z,0,nose.x));
            vec3 spin=fromJ(bi.GetAngularVelocity(id));
            float pitch=glm::dot(spin,axis);
            if(std::abs(pitch)>1.1f)bi.SetAngularVelocity(id,toJ(spin-axis*(pitch-std::clamp(pitch,-1.1f,1.1f))));
        }
    }


    if (static bool dented = false; !dented && current && gameTime > 0.3) { // debug: BK_CRASH="x,z,dirx,dirz,speed,halfwidth;..." dents the player's car
        dented = true;
        if (const char* c = getenv("BK_AHEAD")) { // debug: "police" or a car id, stood 16 m in front with someone in it
            const bool behind = *c == '-'; if (behind) c++; // "-police": behind instead
            vec3 at = current->position() + current->forward() * (behind ? -16.f : 16.f);
            float yw = std::atan2(current->forward().x, current->forward().z) + (behind ? 0.f : PI * 0.5f);
            const VehicleDef* d = vehicleLib.get(c);
            Vehicle* v = spawnVehicle(*d, at, yw, d->colors[0], -1);
            v->occupied = true;
            if (!strcmp(c, "police")) { vehicles.back().police = true; PoliceUnit u; u.car = v; u.patrol = true; u.mode = PoliceUnit::Leave; u.cruise = 0.1f; units.push_back(std::move(u)); }
            else { DriverAI ai; traffic.join(*v, ai); ai.hold = 3.f; vehicles.back().ai = std::make_unique<DriverAI>(ai); }
        }
        if (getenv("BK_LAMP") && !world.lamps.empty()) { // debug: 14 m short of the nearest street lamp (s: road sign), along the kerb
            const World::Lamp* b = &world.lamps[0];
            for (auto& l : world.lamps) if ((*getenv("BK_LAMP") == 's') == (l.sign >= 0) && glm::length(l.pos - current->position()) < glm::length(b->pos - current->position())) b = &l;
            vec3 along(b->arm.y, 0, -b->arm.x);
            current->place(b->pos - along * 14.f + vec3(0.35f * b->arm.x, 0.1f, 0.35f * b->arm.y), std::atan2(along.x, along.z)); current->postPhysics(); current->newFrame();
        }
        if (const char* l = getenv("BK_LAUNCH")) { physics.bodies().ActivateBody(current->bodyId()); physics.bodies().SetLinearVelocity(current->bodyId(), toJ(current->forward() * (float)atof(l))); } // debug: thrown forward at this speed
        std::vector<DamageEvent> ev;
        if (const char* c = getenv("BK_CRASH"))
            for (; c && *c; c = strchr(c, ';') ? strchr(c, ';') + 1 : nullptr) {
                float x, z, dx, dz, sp, w;
                if (sscanf(c, "%f,%f,%f,%f,%f,%f", &x, &z, &dx, &dz, &sp, &w) != 6) break;
                vec3 h = current->def.size * 0.5f, dir = glm::normalize(vec3(dx, 0, dz)), at(x * h.x, -0.2f, z * h.z), t(std::fabs(dir.z) > 0.6f ? w : 0.f, 0, std::fabs(dir.z) > 0.6f ? 0.f : w), pts[2] = {at - t, at + t};
                current->damage().hit(pts, 2, dir, sp, ev);
            }
        if (!ev.empty()) crashEvents(*current, ev);
    }
    for (auto& e : vehicles) {
        Vehicle& v = *e.v;
        v.postPhysics();
        if (recorder.active) {
            const auto id = v.bodyId().GetIndexAndSequenceNumber();
            const vec3 pos = v.position(), vel = v.velocity(), f = v.forward();
            const auto& ctl = v.traceControls();
            const auto* ai = e.ai.get();
            const char* role = current == &v ? "player" : e.police ? "police" :
                ai && ai->enabled ? "traffic" : v.occupied ? "occupied" : "parked";
            const char* state = !ai || !ai->enabled ? "none" : ai->backing>0 ? "reverse" :
                ai->yieldTime>0 ? "yield" : ai->pass>0 ? "pass" : ai->waiting ? "wait" :
                ai->panic ? "panic" : ai->blocked>.1f ? "blocked" : "drive";
            float impact = 0;
            for (const auto& hit : touches) if (hit.a == v.bodyId() || hit.b == v.bodyId())
                impact = std::max(impact,hit.speed);
            recorder.mix(id);
            for (float n : {pos.x,pos.y,pos.z,vel.x,vel.y,vel.z,f.x,f.y,f.z,ctl.throttle,ctl.brake,ctl.steer,impact})
                recorder.sample(n);
            recorder.mix(ctl.handbrake);
            recorder.mix(current == &v);
            recorder.mix(ai ? ai->edge+1 : 0);
            recorder.mix(ai ? ai->to+1 : 0);
            for (auto c=state; *c; ++c) recorder.mix(*c);
            auto& log = recorder.csv;
            log << recorder.ticks << ',' << recorder.frames << ',' << lastFrame.frame << ',' << id << ',' << role
                << ',' << pos.x << ',' << pos.y << ',' << pos.z << ',' << f.x << ',' << f.z
                << ',' << vel.x << ',' << vel.y << ',' << vel.z << ',' << v.speed()
                << ',' << ctl.throttle << ',' << ctl.brake << ',' << ctl.steer << ',' << ctl.handbrake
                << ',' << v.lastImpact << ',' << v.traceImpulse << ',' << impact << ',' << state
                << ',' << (ai?ai->edge:-1) << ',' << (ai?ai->to:-1) << ',' << (ai?ai->lane:-1)
                << ',' << (ai?ai->blocked:0.f) << ',' << (ai?ai->limit:0.f) << ',' << v.def.size.x << ',' << v.def.size.z;
            for (int i=0;i<4;++i) {
                const auto& w = v.wheel(i);
                recorder.mix(w.contact); recorder.sample(w.slide); recorder.sample(v.traceCompression(i));
                log << ',' << w.contact << ',' << w.slide << ',' << v.traceCompression(i);
            }
            log << '\n';
        }
        // tyres dragged over the ground: marks on tarmac, smoke when it's hard, dirt thrown up off the road
        vec3 vp = v.position();
        if (v.speed() < 1.f && v.throttleAmount() < 0.5f) continue;
        if (glm::length(vp - vec3(cam.pos)) > 90.f) continue;
        bool wet = weather.wetnessAt(vec2(vp.x, vp.z)) > 0.4f;
        for (int i = 0; i < 4; i++) {
            const WheelState& w = v.wheel(i);
            float s = w.contact ? w.slide : 0.f;
            if (!v.offRoad) effects.skid((uint64_t)(uintptr_t)&v * 4 + i, w.point, w.normal, v.def.wheelWidth * 0.9f, s > 0.2f && v.speed() > 2.5f ? saturate((s - 0.1f) * (wet ? 0.35f : 0.9f)) * smoothstepf(2.5f, 6.f, v.speed()) : 0.f); // a car shuffled about at walking pace leaves none
            float roll = v.offRoad ? saturate((v.speed() - 6.f) / 20.f) * 0.5f : 0.f;
            float puff = std::max(v.offRoad ? s : saturate((w.heat - 0.22f) * 1.5f) * s * (wet ? 0.15f : 1.f), roll);
            if (w.contact && puff > 0.05f && aiRng.chance(dt * (5.f + 17.f * puff))) effects.tyreSmoke(w.point, v.velocity(), puff, v.offRoad);
        }
    }
    if (recorder.active) recorder.endTick();
    if (race.stage == Race::Running || race.stage == Race::Over) stepRaceClock(dt);
}

int Game::workoutZone() const {
    auto& site=cityData.venue;
    if(current||!airport.ready||!site.enabled||wastedTimer>=0||bustedTimer>=0||
       flight.active||shopOpen>=0)return 0;
    auto at=playerTargetPos();
    if(at.y<=0||at.y>=6)return 0;
    city::Point here{at.x,at.z};
    return city::distance(here,site.cardio)<1.55f?1:city::distance(here,site.bag)<1.55f?2:0;
}

std::string Game::zonePrompt(const char* verb){
    return interaction::prompt(buttonName("enter"),verb,input->lastDevice==InputDevice::Touch,
        input->lastDevice==InputDevice::Gamepad&&nearestEnterable(4.5f));
}

void Game::update(float dt) {
    if (static int testFrames = 0; getenv("BK_TEST_QUALITY") && ++testFrames % 5 == 0 && testFrames <= 90) {
        const int k = testFrames / 5; // debug: anti-aliasing, shadows and the desktop's light, changed while running
        g_settings.antiAliasing = k % 4 == 3 || mobileDevice ? k % 6 : 5; g_settings.shadows = k % 5;
#ifndef __ANDROID__
        auto& l = g_settings.lighting; l.ssr = k % 3; l.gi = k / 2 % 3; l.rtReflections = k % 4 == 1; l.rtShadows = k % 5 > 2;
#endif
        renderer->applyQuality(qualityFromSettings(mobileDevice));
    }
    const bool held_ = updateDev(dt);
    dt *= updateWheel(dt);
    if (current) current->esc = g_settings.esc;
    const Actions& a = input->a;
    fpsFrames++; fpsTimer += dt;
    if (fpsTimer > 0.5f) { fps = fpsFrames / fpsTimer; fpsFrames = 0; fpsTimer = 0; }
    if (a.fpsTogglePressed) { g_settings.perfOverlay = (g_settings.perfOverlay + 1) % 3; g_settings.save(); }
    { // the numbers shown, smoothed
        float k = 0.06f;
        for (auto m : {&FrameProfile::events, &FrameProfile::update, &FrameProfile::physics, &FrameProfile::stream, &FrameProfile::render, &FrameProfile::gpu, &FrameProfile::gpuShadow, &FrameProfile::gpuWorld, &FrameProfile::gpuPost, &FrameProfile::gpuRich})
            gpuShown.*m += (lastFrame.*m - gpuShown.*m) * k;
    }
    profHistory[profHead] = lastFrame; profHead = (profHead + 1) % 240;
    input->flying = flight.active && flight.active == current;
    input->setTouchContext(paused || showMap || shopOpen >= 0 || garage.open ? TouchContext::Menu : (current ? TouchContext::Vehicle : TouchContext::OnFoot));

    if (a.pausePressed && garage.open && !paused) { input->a.back = true; input->a.pausePressed = false; }
    if (a.mapPressed && garage.open) input->a.mapPressed = false;
    if (a.pausePressed && shopOpen >= 0) { shopOpen = -1; input->a.pausePressed = false; }
    if (a.pausePressed) {
        if (showMap) showMap = false;
        else if (paused && menuPage != 0 && menuPage != 5) openMenuPage(menuPage == 6 ? 1 : 0); // back out of a sub-page first
        else { paused = !paused; menuIndex = 0; menuPage = 0; }
    }
    if (a.mapPressed && !paused) {
        showMap = !showMap;
        vec3 at = current ? current->position() : player.position(); nav.pointer = vec2(at.x + WORLD_HALF, at.z + WORLD_HALF) / (2 * WORLD_HALF); nav.pointing = false;
    } else if (showMap && !paused) updateMapPointer(dt);
    input->mapOpen = showMap;
    if(paused||showMap||dev.open||garage.open||shopOpen>=0)contextButton={};
    if (!paused && !input->consoleCommand.empty() && input->consoleCommand!="traffic") {
        showToast(devCommand(input->consoleCommand),3.f);
        input->consoleCommand.clear();
    }
    if (!paused) { updateNav(dt); checkRoadRoute(dt); }
    input->setRelativeMouse(window, !paused && !showMap && !dev.open);
    if (audioOk) audio.pause(paused);
    if (paused) {
        const int N = pageItems();
        if (a.back && menuPage == 5) { paused = false; menuPage = 0; return; }
        if (a.back && menuPage != 0) { openMenuPage(menuPage == 6 ? 1 : 0); return; }
        if (a.menuUp || a.menuDown || a.pausePressed) newGameConfirm = 0;
        if (a.menuUp) menuIndex = (menuIndex + N - 1) % N;
        if (a.menuDown) menuIndex = (menuIndex + 1) % N;
        if (a.confirm) pauseActivate(menuIndex, 1);
        if (a.menuRight) pauseActivate(menuIndex, 1);
        if (a.menuLeft) pauseActivate(menuIndex, -1);
        if (a.pointerPressed) {
            VkExtent2D e = renderer->screenSize();
            float s = e.height / 1080.f;
            for (int i = 0; i < N; i++) {
                float y = e.height * menuTop() + i * menuStep() * s;
                float dx = a.pointerPos.x - e.width * 0.5f;
                if (std::fabs(a.pointerPos.y - y - 14 * s) < menuStep() * 0.5f * s && std::fabs(dx) < 550 * s) {
                    menuIndex = i;
                    if (menuPage == 4 && i < 3 && std::fabs(dx) <= 300*s) {
                        int value = int(std::lround((dx/(600*s) + 0.5f)*100));
                        g_settings.levels.set(i, value);
                        g_settings.save();
                    } else pauseActivate(i, isSetting(i) && dx < 0 ? -1 : 1);
                    break;
                }
            }
        }
        return;
    }
    if (held_) return; // the developer menu has stopped the world
    if (a.timeSkip) hour += dt * 0.5f;
    hour = std::fmod(hour + dt * HOURS_PER_SECOND, 24.f);
    gameTime += dt;
    if (wastedTimer >= 0 || bustedTimer >= 0 || (transfer.entering != bool(current) && !tumble.leaving)) transfer.remaining = 0;
    if (transfer.remaining > 0) {
        transfer.tick(dt);
        if (!transfer.entering && !transfer.pulled && transfer.remaining < 0.42f * transfer.quick && glm::length(input->a.move) > 0.5f) transfer.remaining = 0; // he is out and wants to be off: the door is pushed shut in passing
        if (transfer.entering) {
            exitCar = current; // still rolling: keep up with the door
            vec3 door = SeatTransfer::make(*current, transfer.side, transfer.path[0], transfer.startYaw, true).threshold; door.y = transfer.threshold.y;
            vec3 moved = door - transfer.threshold;
            if (Ped* d = oustedId ? peds.find(oustedId) : nullptr; d && d->transfer.remaining > 0) { d->transfer.seat += moved; d->transfer.threshold += moved; d->pos += moved; d->transfer.yaw = std::atan2(current->forward().x, current->forward().z); }
            transfer.path[transfer.points - 1] = transfer.threshold = door;
        }
        bool there = false; for (auto& e : vehicles) there |= e.v.get() == exitCar;
        if (there && !tumble.leaving) exitCar->openDoor(transfer.side, transfer.remaining > 0 && transfer.doorWanted());
        else if (!there) exitCar = nullptr;
    }
    updateJack(dt);
    if (jack.driver) {
        using street::Intent;
        jack.elapsed += dt;
        Ped* d = peds.find(jack.driver);
        if (!d || !d->alive() || d->state == Ped::Down || !current ||
            current->bodyId().GetIndexAndSequenceNumber() != jack.car || wastedTimer >= 0 || bustedTimer >= 0) {
            if (d && d->alive()) d->witness = true;
            jack = {};
        } else if (transfer.remaining > 0 || d->transfer.remaining > 0) {
            if (a.throttle > .4f && jack.intent == Intent::Flee)
                jack.intent = street::reaction(jack.roll,false,true);
        } else {
            jack.drag += dt;
            const float speed = current->speed();
            if (jack.intent == Intent::Clinging) {
                if (speed > 12.f || jack.drag >= 2.4f) {
                    if (speed > 1.f) peds.topple(*d,current->velocity()*.65f);
                    jack.intent = Intent::Flee;
                } else if (speed < .5f && jack.drag > .85f) jack.intent = Intent::Fight;
            }
            if (jack.intent == Intent::Fight && speed > 1.f) jack.intent = Intent::Flee;
            if (jack.intent == Intent::Fight && jack.drag >= .35f) {
                provoke(*d,false);
                jack = {};
            } else if (jack.intent == Intent::Surrender || jack.intent == Intent::Flee) {
                if (jack.intent == Intent::Surrender) {
                    peds.cower(*d,current->position(),3.f);
                    d->pose.handsUp = 1.f;
                }
                d->witness = true;
                jack = {};
            }
        }
    }
    updateTumble(dt);
    updateAutosave(dt);
    for (auto& e : vehicles) {
        if (e.slot >= 0 && !e.ai && !e.police && !e.mission && !e.stolen && !e.v->kept &&
            e.v.get() != current && !(e.v.get() == exitCar && transfer.remaining > 0) &&
            (e.v->doorOpen(0) > 0 || e.v->doorOpen(1) > 0)) {
            e.v->openDoor(0,false);
            e.v->openDoor(1,false);
        }
        if (e.v->swingDoors(dt) && audioOk) audio.play(Sfx::DoorClose, e.v->position() + vec3(0, 0.2f, 0));
    }
    if (opts.openPause && gameTime > 2.0) { opts.openPause = false; paused = true; menuIndex = 10; }
    if (const char* e = getenv("BK_MENU")) { paused = true; sscanf(e, "%d,%d", &menuPage, &menuIndex); if ((menuPage == 2 || menuPage == 3) && slotText[1].empty()) readSlots(); } // debug: open this menu page at this row

    updateBot(dt);
    if (static const char* seq = getenv("BK_DOOR"); seq) { // debug: press the enter key at these times
        float t0 = (float)gameTime - dt;
        for (const char* q = seq; q && *q; q = strchr(q, ','), q = q ? q + 1 : q) if (float w = (float)atof(q); w > t0 && w <= (float)gameTime) input->a.enterExitPressed = true;
    }
    if (static const char* seq = getenv("BK_SEQ"); seq) { // debug: "2.0s1 4.0l1": at these times save (s), load (l) a slot, new game (n), kill (k), arrest (b)
        float t0 = (float)gameTime - dt; static float clock = 0; clock += dt; (void)t0;
        for (const char* q = seq; q && *q; q = strchr(q, ' '), q = q ? q + 1 : q) {
            char what = 0; int slot = 0; float w = 0; sscanf(q, "%f%c%d", &w, &what, &slot);
            if (!(w > clock - dt && w <= clock)) continue;
            if (what == 's') saveProgress(slot); else if (what == 'l') loadGame(slot); else if (what == 'n') newGame();
            else if (what == 'k') hurtPlayer(500.f, vec3(0, 1, 3), false); else if (what == 'b') bustedTimer = 4.f;
            else if (what == 'g') { // an officer right behind, diving
                forceWanted(1, player.position()); const vec3 f(std::sin(player.yaw), 0, std::cos(player.yaw));
                if (Ped* c = peds.find(peds.spawnCop(player.position() - f * 1.8f, player.yaw, W_PISTOL, -1))) { c->diveT = 0; c->vel = f * 8.8f; startGrapple(*c); }
            }
            else if (what == 'r') retryJob(slot == 0);
            else if (what == 'c') { // cars standing in one another, and the parked ones nearest
                int twins = 0; for (size_t i = 0; i < vehicles.size(); i++) for (size_t k = 0; k < i; k++) if (vec3 r = vehicles[i].v->position() - vehicles[k].v->position(); glm::length(vec2(r.x, r.z)) < 1.6f) twins++;
                LOGI("cars %d, one in another: %d", (int)vehicles.size(), twins);
                for (auto& e : vehicles) if (e.slot >= 0 && glm::length(e.v->position() - player.position()) < 70.f) LOGI("parked %s at %.3f %.3f %.3f yaw %.4f paint %.4f %.4f %.4f", e.v->def.id.c_str(), e.v->position().x, e.v->position().y, e.v->position().z, std::atan2(e.v->forward().x, e.v->forward().z), e.v->paint.x, e.v->paint.y, e.v->paint.z);
            }
            else if (what == 'f') endMission(false, "You got arrested");
            LOGI("seq %c%d at %.1f: %.1f %.1f %.1f in %s $%d hp %.0f", what, slot, w, player.position().x, player.position().y, player.position().z, current ? current->def.id.c_str() : "-", money, playerHealth);
        }
        if (std::fmod(clock, 1.f) < dt) LOGI("seq . at %.1f: %.1f %.1f %.1f in %s $%d hp %.0f tumble %d transfer %.1f", clock, player.position().x, player.position().y, player.position().z, current ? current->def.id.c_str() : "-", money, playerHealth, (int)tumble.down, transfer.remaining);
    }
    frameDt = dt; updateGarageMenu(dt);
    updateCarCard(dt); traffic.autoDrive.setCard(carCard.open); updateCine(dt);
    if (afloat() && !current) {
        auto& action = input->a;
        action.aim = action.fire = action.firePressed = action.coverPressed = false;
    }
    bool doorTap=false,zoneHold=false;
    pumpShortcut=false;
    if(input->lastDevice==InputDevice::Gamepad&&!flight.active&&!paused&&!showMap&&shopOpen<0&&!garage.open&&
       (a.enterExitPressed||contextButton.pending)){
        vec3 at{};
        const bool maskZone=training()&&mission.stage<2&&!player.outfit.mask&&
            glm::length(player.position()-world.data.landmarks[mission.place].pos)<18.f;
        bool pumpZone=current&&canPumpShortcut();
        bool overlap=current?pumpZone:nearestEnterable(4.5f)&&(maskZone||workoutZone()||counterNear(player.position())>=0||
            heistChoice(at)!=0||paydayChoice(at)!=0);
        if(overlap||contextButton.pending){
            int count=0;auto ids=SDL_GetGamepads(&count);bool down=false;
            for(int i=0;i<count;i++)if(auto pad=SDL_GetGamepadFromID(ids[i]))
                down|=SDL_GetGamepadButton(pad,SDL_GAMEPAD_BUTTON_NORTH);
            SDL_free(ids);
            auto action=contextButton.tick(a.enterExitPressed,down,overlap,dt);
            zoneHold=action==interaction::Action::Use;
            pumpShortcut=zoneHold&&pumpZone;
            input->a.enterExitPressed=zoneHold&&!pumpShortcut;
            doorTap=action==interaction::Action::Door;
        }
    }else contextButton={};
    heistInput(dt); paydayInput(dt); chaseBot(dt);
    if(pilotInput()) input->a.enterExitPressed=false;
    updateShop(); // strips movement / combat input while the shop menu is open
    if (bustedTimer >= 0 || transfer.remaining > 0 || tumble.down) {
        Actions& m = input->a; m.coverPressed = false;
        m.move = vec2(0); m.sprint = false; m.jumpPressed = false; m.fire = false; m.aim = false; m.firePressed = false;
        m.enterExitPressed = false; m.throttle = m.brake = m.steer = 0;
    }
    updateGrapple(dt);
    if (static const char* c = getenv("BK_COVER"); c) { // debug: "press,aimFrom,aimTo,stickX,stickY,stickFrom,stickTo" in seconds
        static float v[7] = {1, 99, 99, 0, 0, 99, 99}; static bool got = false; if (!got) { got = true; sscanf(c, "%f,%f,%f,%f,%f,%f,%f", v, v + 1, v + 2, v + 3, v + 4, v + 5, v + 6); }
        const float t = (float)gameTime; input->a.coverPressed |= t >= v[0] && t - dt < v[0];
        if (t > v[1] && t < v[2]) input->a.aim = true;
        if (t > v[5] && t < v[6]) input->a.move = vec2(v[3], v[4]);
    }
    if (!afloat() && a.coverPressed && !current && wastedTimer < 0 && bustedTimer < 0 && transfer.remaining <= 0 && !tumble.down) { takeCover(); if (getenv("BK_COVER")) LOGI("cover %d kind high=%d car=%d at %.1f %.1f", cover.on, cover.high, cover.car != nullptr, cover.home.x, cover.home.z); }
    if (static const char* e = getenv("BK_USE"); e) { static float t = (float)atof(e); if (gameTime > t) { input->a.enterExitPressed = true; t = 1e9f; } } // debug: the use key, at this second
    if (a.jumpPressed) jumpQueued = true;
    const bool usedVenue=visitVenue(dt,a.enterExitPressed && !flight.active && wastedTimer<0);
    if (!usedVenue && (a.enterExitPressed||doorTap) && !flight.active && wastedTimer < 0 && bustedTimer<0 && transfer.remaining<=0 && !tumble.down) {
        int shop = current||doorTap ? -1 : counterNear(player.position());
        Vehicle* v = current ? current : nearestEnterable(4.5f);
        if (!current && shop >= 0) openShop(shop);
        else if (v&&!zoneHold) {
            bool entering = !current;
            vec3 from = player.position();
            float facing = player.yaw;
            int side = doorSide(*v);
            if (!current && side == 0 && farDoor(*v)) side = 1; // he stands at the other door, and somebody is in the way over there
            const bool upright = (v->rotation() * vec3(0, 1, 0)).y > 0.7f;
            bool animate = !opts.bot && v->speed() < 3.f && upright && side >= 0;
            if (!entering && !opts.bot && upright && side >= 0 && v->speed() >= 3.f) { bailOut(side); goto left; }
            bool driver = false;
            for (auto& e : vehicles) if (e.v.get() == v && e.ai && e.ai->enabled) driver = true;
            if (animate && entering) {
                transfer = SeatTransfer::make(*v, side, from, facing, true, pace::SEAT, driver ? side == 1 ? 0.10f : 1.00f : 0.f); // time to have the driver out first
                if (side == 1) transfer.slideOver(v->rotation() * vec3(v->def.seat.x * 2.f, 0, 0), 0.45f);
                boardTime = transfer.duration;
            }
            if (entering) enterVehicle(v); else exitVehicle(side);
            boardTime = 0;
            if (animate && !entering && !current) { transfer = SeatTransfer::make(*v, side, player.position(), facing, false, wantedStars > 0 ? pace::SEAT_HURRY : pace::SEAT); if (side == 1) transfer.slideOver(v->rotation() * vec3(v->def.seat.x * 2.f, 0, 0), 0.40f); player.teleport(transfer.threshold, player.yaw); player.velocity = vec3(0); exitCar = v; }
        }
    }
    left:;
    if (a.cameraPressed) firstPerson = !firstPerson;
    if(flight.active)flight.cockpit=firstPerson;
    if (a.resetVehiclePressed && current) { if (race.stage == Race::Running) placeRacer(race.cars[0], race.cars[0].s, 0.f); else current->resetUpright(); }

    accumulator += dt;
    int steps = 0;
    while (accumulator >= FIXED_DT && steps < 5) { fixedStep(FIXED_DT); accumulator -= FIXED_DT; steps++; }
    if (steps == 5) accumulator = 0;
    alpha = accumulator / FIXED_DT;
    for (auto& e : vehicles) e.v->newFrame(); for (auto& p : air.fleet) p.v->newFrame();
    if (afloat() && !current) {
        Actions& waterInput = input->a;
        waterInput.fire = waterInput.firePressed = waterInput.aim = waterInput.coverPressed = false;
        heldShot = false; fireHold = 0;
    }
    updateHolster(dt);
    updateBlasts(dt);
    updateAir(dt);
    updateAirport(dt);
    updateCombat(dt);
    updateCover(dt);
    updateGarage(dt);
    indoors = interiorAt(vec3(cam.pos)) >= 0;
    inTunnel = world.data.tunnel.covered(vec3(cam.pos));
    {
        const auto& t = world.data.tunnel; const float s = inTunnel ? t.along({(float)cam.pos.x, (float)cam.pos.z}) : 0;
        tunnelDeep = inTunnel ? smoothstepf(0.f, 45.f, std::min(s, t.len - s) - t.cut) : 0.f;
        if (tunnelDeep > 0 || eye > 0) { eye += (tunnelDeep - eye) * expDecay(1.1f, dt); if (eye < 0.003f && tunnelDeep <= 0) eye = 0; }
    }

    // A submerged vehicle releases its occupant at the waterline. Keep
    // the tunnel and genuine out-of-world recovery separate from swimming.
    vec3 pp = current ? current->position() : player.position();
    const float reach = WORLD_HALF + (flight.active ? 900.f : -2.f); // a plane needs room to come round in
    bool outside = std::abs(pp.x) >= reach || std::abs(pp.z) >= reach;
    bool underground = world.data.tunnel.along({pp.x,pp.z},0.8f) >= 0 && pp.y > -16.f;
    if (outside || (pp.y < -2.f && !underground && world.data.heightAt(pp.x,pp.z) > -0.68f)) {
        if (current) exitVehicle();
        swim = {};
        player.teleport(world.nearestRoadPoint(pp), player.yaw);
        showToast("Back on shore");
    } else if (const float level = world.data.waterLevelAt(pp.x,pp.z,pp.y); !underground && pp.y < level-2.f && wastedTimer < 0 && !tumble.down) {
        if (current) { exitVehicle(); transfer.remaining = 0; }
        vec3 surface = player.position();
        surface.y = std::max(level-1.26f,world.data.heightAt(surface.x,surface.z)+0.05f);
        player.teleport(surface,player.yaw);
    }

    streamTimer -= dt;
    if (streamTimer <= 0) { double ts = nowMs(); streamVehicles(); streamTimer = 0.25f; g_prof.stream = (float)(nowMs() - ts); }

    // pedestrians
    {
        pedObstacles.clear();
        peds.afterDark=hour<6 || hour>=19;
        peds.rain=weather.wetnessAt(vec2(pp.x,pp.z));
        for (auto& e : vehicles) {
            Vehicle* v = e.v.get();
            vec3 vel = v->velocity();
            bool horn=e.ai && e.ai->honk>0;
            bool rev=v->throttleAmount()>.68f && v->engineRevs()>2700;
            bool light=peds.afterDark && (v->occupied || current==v);
            if ((!horn && !rev && glm::length(vel)<.25f) || glm::length(v->position()-pp)>180.f)continue;
            pedObstacles.push_back({v->position(), v->rotation(), v->def.size * 0.5f, vel, v == current,horn,rev,light});
        }
        for (auto& p : air.fleet) if (p.v->speed() > 2.5f && p.v->position().y < 7.f && glm::length(p.v->position() - pp) < 180.f) pedObstacles.push_back({p.v->position(), p.v->rotation(), vec3(2.6f, 1.2f, p.v->def.size.z * .5f), p.v->velocity(), p.v.get() == current});
        peds.cars.clear();
        for (auto& e : vehicles) {
            Vehicle* v = e.v.get();
            if (v->speed() > 2.6f || (v->rotation() * vec3(0, 1, 0)).y < 0.5f || glm::length(v->position() - pp) > 130.f) continue;
            vec3 f = v->forward();
            peds.cars.push_back({v->position(), v->def.size * 0.5f, glm::angleAxis(std::atan2(f.x, f.z), vec3(0, 1, 0))});
        }
        openDoors.clear();
        for (auto& e : vehicles) if (glm::length(e.v->position() - pp) < 130.f) for (int k = 0; k < 2; k++) if (CollisionBox b; e.v->openDoorBox(k, b)) openDoors.push_back(b);
        peds.cars.insert(peds.cars.end(), openDoors.begin(), openDoors.end());
        peds.clock = world.clock;
        peds.update(dt, current ? current->position() : player.position(), player.velocity, vec3(cam.pos), cam.forward, !current, pedObstacles);
        if(peds.streetVoice.line && speechTimer<=0 && !talk.who && !mission.active && !wantedStars)
            say(peds.streetVoice.who,peds.streetVoice.line,peds.streetSpeaker,2.f);
        if (!current) {
            int cash = peds.collectPickups(player.position());
            if (cash > 0) { money += cash; showToast("+$" + std::to_string(cash), 1.5f); }
        }
    }
    updateRoad(dt);
    updateStreet(dt);
    updateHeist(dt); updatePayday(dt);
    if (current) tagged = current->bodyId().GetIndexAndSequenceNumber();
    choiceAge += dt;
    updateTalk(dt);
    updateLoot(dt);
    updateFuel(dt);
    input->choices[0] = choiceAge <= 0 ? choice[0] : std::string(); input->choices[1] = choiceAge <= 0 ? choice[1] : std::string();
    updateEvents(dt);
    updatePolice(dt);
    updateMissions(dt);
    updateRaces(dt);

    if ((int)(gameTime / 5.0) != (int)((gameTime - dt) / 5.0)) {
        int ai = 0, off = 0; float sp = 0;
        for (auto& e : vehicles) if (e.ai) { if (e.ai->enabled) { ai++; sp += e.v->speed(); } else off++; }
        int down = 0; for (auto& p : peds.peds) if (p.state == Ped::Dead || p.state == Ped::Down) down++;
        int leaning = 0; for (auto& e : vehicles) if ((e.v->rotation() * vec3(0, 1, 0)).y < 0.88f && (e.v->rotation() * vec3(0, 1, 0)).y >= 0.5f) leaning++;
        if (leaning) LOGI("  %d vehicles propped up at an angle", leaning);
        int flipped = 0; for (auto& e : vehicles) if ((e.v->rotation() * vec3(0, 1, 0)).y < 0.5f) flipped++;
        if (flipped) LOGI("  %d vehicles on their side or roof", flipped);
        int wrecks = 0, burning = 0; for (auto& e : vehicles) { wrecks += e.v->wrecked; burning += !e.v->wrecked && e.v->burnTimer >= 0; }
        if (wrecks || burning) LOGI("  %d wrecks, %d burning", wrecks, burning);
        if (wantedStars > 0 || !units.empty()) {
            int cops = 0; for (auto& p : peds.peds) if (p.cop && p.alive()) cops++;
            float nearest = 1e9f; for (auto& u : units) if (u.car) nearest = std::min(nearest, glm::length(u.car->position() - (current ? current->position() : player.position())));
            LOGI("  police: %d stars, %zu units, %d officers on foot, nearest car %.0f m, seen=%d unseen=%.1fs health=%.0f busted=%.1f",
                 wantedStars, units.size(), cops, nearest, (int)copsSeePlayer, unseenTime, playerHealth, bustedTimer);
        }
        LOGI("t=%.0f peds=%zu (%d down) traffic=%d (avg %.1f m/s, %d gave up) vehicles=%zu money=%d", gameTime, peds.peds.size(), down, ai, ai ? sp / ai : 0.f, off, vehicles.size(), money);
    }
    static const bool policeTrace = getenv("BK_POLICE_TRACE") != nullptr;
    if (policeTrace && (int)gameTime != (int)(gameTime - dt))
        for (auto& u : units) if (u.car) {
            vec3 c = u.car->position();
            LOGI("  [%.0f] unit %.0f,%.0f spd=%.1f mode=%d route %zu/%zu aim=(%.0f,%.0f) search=%.1f seen=%d lastSeen=(%.0f,%.0f)", gameTime, c.x, c.z, u.car->speed(), (int)u.mode, u.routeAt, u.route.size(),
                 u.route.empty() ? 0.f : u.route[std::min(u.routeAt, u.route.size() - 1)].x, u.route.empty() ? 0.f : u.route[std::min(u.routeAt, u.route.size() - 1)].y, u.searchTimer, (int)copsSeePlayer, lastSeenPos.x, lastSeenPos.z);
        }
    if (policeTrace && (int)gameTime != (int)(gameTime - dt)) {
        for (auto& c : peds.peds) if (c.cop)
            LOGI("  [%.0f] cop %u at %.1f,%.1f d=%.1f st=%d tac=%d crouch=%.2f cover=(%.1f,%.1f) peek=(%.1f,%.1f) move=%d aim=%d dive=%.2f hp=%.0f", gameTime, c.id, c.pos.x, c.pos.z,
                 glm::length(c.pos - pp), (int)c.state, (int)c.tactic, c.pose.crouch, c.cover.x, c.cover.z, c.peek.x, c.peek.z, (int)c.copMove, (int)c.aiming, c.diveT, c.health);
        if (bustedTimer >= 0) LOGI("  [%.0f] busted %.1f tackled=%d", gameTime, bustedTimer, (int)bustTackled);
        if (heli.active) LOGI("  [%.0f] heli %.0f,%.0f,%.0f d=%.0f sees=%d hp=%.0f crash=%.1f light=(%.0f,%.0f)", gameTime, heli.pos.x, heli.pos.y, heli.pos.z,
                              glm::length(heli.pos - pp), (int)heli.sees, heli.health, heli.crash, heli.lightAt.x, heli.lightAt.z);
    }
    // weather
    weather.update(dt, hour, pp);
    if (weather.mapDirty) {
        renderer->setWeatherMap(weather.map.data(), Weather::MAP_N, Weather::MAP_ORIGIN, Weather::MAP_SIZE);
        weather.mapDirty = false;
    }
    for (auto& v : vehicles) {
        vec3 vp = v.v->position();
        if (v.v->speed() > 1.f || v.v.get() == current) v.v->offRoad = !world.paved(vec2(vp.x, vp.z));
        bool chunky = v.v->def.style == "suv" || v.v->def.style == "pickup"; // these don't mind sand and grass
        v.v->gripScale = lerpf(1.f, 0.83f * v.v->def.wetGrip, weather.wetnessAt(vec2(vp.x, vp.z))) * (v.v->offRoad && v.v.get() != current ? (chunky ? 0.94f : 0.8f) : 1.f);
        if (v.v.get() == current) { // wheel by wheel, and the hole other cars punch in the air
            for (int i = 0; i < 4; i++) {
                vec3 w = v.v->wheel(i).contact ? v.v->wheel(i).point : vp;
                v.v->wheelGrip[i] = world.paved(vec2(w.x, w.z)) ? 1.f : std::min(1.f, (chunky ? 0.94f : 0.82f) * v.v->def.dirtGrip);
            }
            float draft = 0; vec3 f = v.v->forward();
            if (v.v->speed() > 18.f) for (auto& o : vehicles) {
                vec3 d = o.v->position() - vp; float ahead = glm::dot(d, f);
                if (o.v.get() == current || ahead < 3.f || ahead > 28.f || glm::dot(o.v->velocity(), f) < 14.f) continue;
                draft = std::max(draft, saturate(1.6f - glm::length(d - f * ahead) / 1.6f) * saturate((30.f - ahead) / 18.f));
            }
            v.v->draft += (draft - v.v->draft) * expDecay(2.5f, dt);
        } else { std::fill(v.v->wheelGrip, v.v->wheelGrip + 4, 1.f); v.v->draft = 0; }
        if (v.v->flats) limp(*v.v, dt);
    }
    for (size_t i = 0; i < weather.thunder.size();) {
        auto& t = weather.thunder[i];
        if (t.delay <= 0) {
            if (audioOk) audio.playUI(t.range == 0 ? Sfx::ThunderNear : t.range == 1 ? Sfx::ThunderMid : Sfx::ThunderFar, t.volume, 1.f, aiRng.range(-0.6f, 0.6f));
            if (t.volume > 0.6f) input->rumble(0.25f * t.volume, 0.5f * t.volume, t.range == 0 ? 500 : 900);
            weather.thunder[i] = weather.thunder.back(); weather.thunder.pop_back();
        } else i++;
    }

    // rumble on crashes
    rumbleCooldown -= dt;
    if (current && current->absWork > 0.4f && rumbleCooldown <= 0) { input->rumble(0.10f, 0.22f * current->absWork, 90); rumbleCooldown = 0.08f; } // the pedal kicks back
    if (current && current->blow > 2.5f && rumbleCooldown <= 0) {
        float k = saturate((current->blow - 2.5f) / 10.f);
        shake = std::max(shake, saturate((current->blow - 6.f) / 60.f) * 1.3f);
        input->rumble(0.4f + k * 0.6f, 0.3f + k * 0.7f, 220);
        rumbleCooldown = 0.3f;
    }
    updateCamera(dt);
    updateAudio(dt);
    if (opts.autoDrive && current && (int)(gameTime * 2) != (int)((gameTime - dt) * 2)) {
        vec3 p = current->position();
        RayHit g = physics.castRay(p + vec3(0, 5, 0), vec3(0, -1, 0), 20, true);
        if (opts.autoSteer != 0) { LOGI("t=%.1f speed=%.1f mph yawRate=%.1f deg/s upY=%.2f", gameTime, current->speed() * 2.237f, current->yawRate() * 57.3f, (current->rotation() * vec3(0, 1, 0)).y); }
        else LOGI("car pos=(%.1f %.2f %.1f) bodyBottom=%.3f hm=%.3f ray=%.3f%s", p.x, p.y, p.z, p.y - current->bodyBottomOffset(),
             world.data.heightAt(p.x, p.z), g.hit ? g.point.y : -99.f, current->debugWheels().c_str());
    }

    District d = world.data.districtAt(pp.x, pp.z);
    if (d != lastDistrict && d != District::Ocean) { lastDistrict = d; districtTimer = 4.f; }
    districtTimer -= dt;
    if (bustedTimer < 0 && wastedTimer < 0 && bannerTimer <= 0) toastTimer -= dt; // after the big words
}

void Game::updateCamera(float dt) {
    const Actions& a = input->a;
    cam.up = vec3(0, 1, 0);
    rearView = current && a.lookBehind && transfer.remaining <= 0 && wastedTimer < 0 && bustedTimer < 0;
    float rearYaw = 0, rearPitch = 0;
    if (!current || current != camCar || firstPerson || rearView || garage.open) chaseCompression = 0;
    bool lookInput = glm::length(a.lookDelta) > 0.0001f || glm::length(a.lookStick) > 0.05f;
    if (!rearView) {
        if (!steerAim(dt)) {
            const float slow = current ? 1.f : lerpf(0.88f, 0.55f, aimBlend); // finer with a gun up
            lookEase += (a.lookStick - lookEase) * expDecay(glm::length(a.lookStick) > glm::length(lookEase) ? 9.f : 16.f, dt); // the view has weight as well, and stops sooner than it starts
            camYaw -= a.lookDelta.x + lookEase.x * input->stickLookSpeed * slow * dt;
            camPitch -= a.lookDelta.y + lookEase.y * input->stickLookSpeed * 0.7f * slow * dt;
        }
    } else lookInput = false;
    camPitch = clampf(camPitch, -1.3f, 0.9f);
    lookIdle = lookInput ? 0.f : lookIdle + dt;
    if (!current && !firstPerson && !rearView && !cover.on && aimBlend < 0.05f && wastedTimer < 0 && lookIdle > 0.5f && input->lastDevice != InputDevice::KeyboardMouse) {
        // One thumb is enough to get about: while he goes round a corner the view comes round after him, but not when he is coming towards it.
        const vec2 v(player.velocity.x, player.velocity.z); const float sp = glm::length(v), off = wrapAngle(std::atan2(v.x, v.y) - camYaw);
        const float want = std::sin(off) * smoothstepf(0.8f, 3.5f, sp) * 1.1f * smoothstepf(0.5f, 1.1f, lookIdle);
        if (sp > 0.8f && std::fabs(off) < 2.5f) camYaw += want * dt;
    }

    if (planeCamera(dt)) return;
    vec3 pivot; float dist; vec3 ignoreFwd(0);
    if (current) {
        vec3 p = current->interpPosition(alpha);
        quat q = current->interpRotation(alpha);
        vec3 f = q * vec3(0, 0, 1);
        float carYaw = std::atan2(f.x, f.z);
        const float away = g_settings.carCamera * 0.5f;
        float spd = current->speed();
        vec3 vel = current->velocity();
        // how hard the car is speeding up or braking, smoothed: the camera hangs back, then catches up
        float fwd = current->forwardSpeed();
        if (camCar != current) { camCar = current; camFwd = fwd; camSurge = camSlide = 0; }
        float acc = dt > 1e-5f ? clampf((fwd - camFwd) / dt, -14.f, 10.f) : 0.f;
        camFwd = fwd;
        camSurge += (acc - camSurge) * expDecay(3.f, dt);
        // and to the side: in a corner the picture keeps to the old line for a moment while the car leans away along the new one
        const float across = dt > 1e-5f ? clampf(current->yawRate() * fwd, -15.f, 15.f) : 0.f; // + = to the left
        camSlide += (across - camSlide) * expDecay(2.6f, dt);
        if (lookIdle > 1.0f && spd > 2.f) {
            // in a slide, look between where the nose points and where the car is actually going
            float target = carYaw;
            if (fwd > 3.f) target += clampf(wrapAngle(std::atan2(vel.x, vel.z) - carYaw), -0.9f, 0.9f) * 0.55f * saturate((spd - 4.f) / 6.f);
            target += clampf(current->yawRate() * 0.05f, -0.08f, 0.08f) * saturate((spd - 5.f) / 8.f); // barely ahead of it: the car is seen to swing round before the picture does
            // eases in after the player lets go of the look stick; tighter at speed so fast corners stay in view
            float follow = lerpf(1.9f, 3.4f, saturate(spd / 35.f)) * saturate((lookIdle - 1.0f) * 1.5f);
            float error = wrapAngle(target - camYaw);
            if (firstPerson) camYaw += error * expDecay(follow, dt);
            else {
                // Catch a corner sooner without amplifying tiny corrections on straights.
                follow *= 1.f + 0.28f * smoothstepf(0.12f, 0.65f, std::fabs(error));
                camYaw += chase::yawStep(error, follow, dt);
            }
            float slope = std::asin(clampf(f.y, -0.5f, 0.5f)); // follow the road up and down ramps
            camPitch += (lerpf(lerpf(-0.085f, -0.19f, away), lerpf(-0.065f, -0.13f, away), saturate(spd / 45.f)) + slope * 0.6f - camPitch) * expDecay(1.8f, dt);
        }
        const float len = current->def.size.z; // close: the car fills a quarter of the picture at rest and a fifth at 60 mph, seen from just over its roof
        pivot = p + vec3(0, current->def.size.y * 0.5f + lerpf(0.22f, 0.72f, away), 0);
        if (!rearView && !firstPerson) pivot -= vec3(std::cos(camYaw), 0, -std::sin(camYaw)) * (camSlide * lerpf(0.030f, 0.042f, away));
        dist = lerpf(len + 1.6f, len * 1.75f + 0.5f, away) + saturate(spd / 50.f) * 0.9f + camSurge * lerpf(0.07f, 0.095f, away);
        if (lean.blend > 0) { dist = lerpf(dist, len * 0.5f + 1.9f, lean.blend); pivot += vec3(0, 0.42f, 0) * lean.blend; lookIdle = 0; } // close in over the roof, and the view is his own
        fovBoost += (saturate((spd - 10.f) / 45.f) * 0.24f - fovBoost) * expDecay(2.f, dt);
        // a little shudder from rough ground and from real speed
        float buzz = (current->offRoad ? saturate(spd / 18.f) * 0.022f : 0.f) + saturate((spd - 34.f) / 22.f) * 0.011f;
        if (buzz > 0 && !paused) pivot += vec3(std::sin((float)gameTime * 41.f), std::sin((float)gameTime * 53.f + 1.f), std::sin((float)gameTime * 47.f + 2.f)) * buzz;
        // Keep the forward camera and minimap tracking the drive. Use the
        // external collision-tested boom even when looking back from the cabin.
        if (rearView) {
            rearYaw = carYaw + PI;
            rearPitch = -0.17f - 0.6f * std::asin(clampf(f.y, -0.5f, 0.5f));
        }
        if (firstPerson && !rearView && !cine.showing) {
            vec3 seat = vec3(current->bodyMatrix(alpha) * vec4(current->def.eye, 1)); // the driver's eyes
            if (static const bool hold = getenv("BK_HOLD") != nullptr; hold) camYaw = carYaw + opts.yaw, camPitch = opts.pitch; // debug: keep looking where --yaw and --pitch say
            else if (lookIdle > 0.4f) { camYaw += wrapAngle(carYaw - camYaw) * expDecay(6.f, dt); camPitch += (-0.05f - camPitch) * expDecay(4.f, dt); }
            if (transfer.remaining > 0) seat = glm::mix(transfer.eyes(player.outfit.female), seat, smoothstepf(0.18f, 0.f, transfer.remaining));
            cam.pos = dvec3(seat);
            cam.forward = vec3(std::sin(camYaw) * std::cos(camPitch), std::sin(camPitch), std::cos(camYaw) * std::cos(camPitch));
            cam.fovY = 1.15f + fovBoost * 0.5f;
            cam.nearZ = 0.05f;
            return;
        }
    } else {
        vec3 p = player.interpPosition(alpha);
        if (swimCorrected && swim.active) p = glm::mix(swimPrevious,player.position(),alpha);
        p.y -= swim.sink;
        if (BonePose bp; playerRag > 0 && ragdolls.pose(playerRag, alpha, bp)) p = bp.b[B_PELVIS].p - vec3(0, 0.75f, 0);
        else if (tumble.lying) p.y += tumble.low * smoothstepf(0.f, 1.f, tumble.fall);
        { // the view hangs back a little as he sets off and drifts on a little as he stops; close on him with a gun up
            const vec3 gap = p - camTrail; if (glm::length(gap) > 3.f || opts.camFixed) camTrail = p;
            else camTrail += vec3(gap.x, 0, gap.z) * expDecay(lerpf(9.f, 22.f, aimBlend), dt) + vec3(0, gap.y * expDecay(14.f, dt), 0);
            if (!firstPerson) p = camTrail;
        }
        pivot = p + vec3(0, 1.55f + 0.08f * aimBlend - (cover.kind == 0 || cover.kind == 2 ? 0.38f : 0.f) * cover.blend, 0);
        const float close = melee.near_ * (1 - aimBlend); pivot.y -= 0.16f * close;
        dist = lerpf(lerpf(camDist, 2.9f, close), 2.15f, aimBlend);
        fovBoost += (0.f - fovBoost) * expDecay(2.f, dt);
        if (firstPerson && wastedTimer < 0 && !tumble.down) {
            vec3 eye = p + vec3(0, 1.68f, 0) + vec3(std::sin(player.yaw), 0, std::cos(player.yaw)) * 0.12f;
            if (transfer.remaining > 0) eye = glm::mix(transfer.eyes(player.outfit.female), eye, smoothstepf(0.22f, 0.f, transfer.remaining));
            cam.pos = dvec3(eye);
            cam.forward = vec3(std::sin(camYaw) * std::cos(camPitch), std::sin(camPitch), std::cos(camYaw) * std::cos(camPitch));
            cam.fovY = 1.15f; cam.nearZ = 0.05f;
            return;
        }
    }
    if (opts.camDist > 0) dist = opts.camDist;
    float viewYaw = rearView ? rearYaw : camYaw;
    float viewPitch = rearView ? rearPitch : camPitch;
    vec3 f(std::sin(viewYaw) * std::cos(viewPitch), std::sin(viewPitch), std::cos(viewYaw) * std::cos(viewPitch));
    vec3 right = glm::normalize(glm::cross(f, vec3(0, 1, 0)));
    if (current && lean.blend > 0) pivot += right * (-lean.side * 0.55f * lean.blend);
    if (!current) pivot += right * lerpf(0.35f, 0.76f, std::max({aimBlend, cover.blend * 0.8f, talk.near_, melee.near_ * 0.7f})) * cover.shoulder; // over-the-shoulder
    vec3 want;
    RayHit h = physics.castRay(pivot, -f, dist + 0.3f, true);
    float clearDist = h.hit ? std::max(0.4f, h.fraction * (dist + 0.3f) - 0.3f) : dist;
    if (current && !rearView && !firstPerson && !garage.open)
        clearDist = chase::boom(dist, clearDist, chaseCompression, dt);
    want = pivot - f * clearDist;
    float ground = world.data.heightAt(want.x, want.z);
    if (want.y < ground + 0.3f) want.y = ground + 0.3f;
    if (want.y < WATER_LEVEL + 0.4f && world.data.tunnel.along({want.x, want.z}) < 0) want.y = WATER_LEVEL + 0.4f;
    if (dev.flying) { want = dev.eye; f = vec3(std::sin(camYaw) * std::cos(camPitch), std::sin(camPitch), std::cos(camYaw) * std::cos(camPitch)); lookIdle = 0; }
    if (opts.fly) {
        want = vec3(opts.x, opts.camHeight > 0 ? opts.camHeight : 60.f, opts.z);
        f = vec3(std::sin(opts.yaw) * std::cos(opts.pitch), std::sin(opts.pitch), std::cos(opts.yaw) * std::cos(opts.pitch));
    }
    if (opts.camFixed) {
        want = opts.camPos;
        if (static const char* sweep = getenv("BK_SWEEP"); sweep) { // debug: "degrees a frame,frame at which it looks along --yaw"
            static const float base = opts.yaw; static int k = 0; float by = 0; int end = 0; sscanf(sweep, "%f,%d", &by, &end); opts.yaw = base + by * (++k - end) * PI / 180.f;
        }
        f = vec3(std::sin(opts.yaw) * std::cos(opts.pitch), std::sin(opts.pitch), std::cos(opts.yaw) * std::cos(opts.pitch));
    }
    if (Vehicle* seen = current ? current : exitCar; opts.orbit.y > 0 && seen) {
        float ang = std::atan2(seen->forward().x, seen->forward().z) + opts.orbit.x * PI / 180.f;
        vec3 c = seen->interpPosition(alpha);
        want = c + vec3(std::sin(ang) * opts.orbit.y, opts.orbit.z, std::cos(ang) * opts.orbit.y);
        f = glm::normalize(c - want);
        fovBoost = -0.35f;
    }
    float shotFov = 0; const bool shot = cineCamera(want, f, shotFov);
    if (static const char* e = getenv("BK_AIRCAM"); e && !air.planes.empty()) { const auto& p = air.planes[atoi(e) & 1]; want = p.pos + glm::angleAxis(p.yaw, vec3(0, 1, 0)) * vec3(11.f, 3.4f, -13.f); f = glm::normalize(p.pos + vec3(0, 1.5f, 0) - want); } // debug: beside a plane
    if (garage.open && garage.car == current && current) { garageCamera(want, f); fovBoost = -0.16f; }
    if (opts.lineup > 0) { // in front of the people, looking at them
        vec3 b = player.position(), pf(std::sin(opts.yaw), 0, std::cos(opts.yaw));
        want = b - pf * opts.lineupCam.x + vec3(0, opts.lineupCam.y, 0) + vec3(-pf.z, 0, pf.x) * opts.lineupCam.z;
        f = glm::normalize(pf + vec3(0, std::sin(opts.pitch), 0));
    }
    static const bool watchHeli = getenv("BK_WATCH_HELI") != nullptr; // debug: look up at the police helicopter
    if (watchHeli && heli.active) {
        vec3 pp = playerTargetPos();
        vec3 d = heli.pos - pp; d.y = 0;
        d = glm::length(d) > 1.f ? glm::normalize(d) : vec3(0, 0, 1);
        want = pp - d * 9.f + vec3(0, 2.5f, 0);
        f = glm::normalize(heli.pos - want);
    }
    static const char* watchEvent = getenv("BK_EVENTCAM"); // debug: look at what is going on in the street, from this many degrees round and this far
    if (watchEvent && event.kind != StreetEvent::None) {
        float deg = 0, far_ = 7.f; sscanf(watchEvent, "%f,%f", &deg, &far_);
        vec3 c = eventPlace() + vec3(0, 0.7f, 0); if (Ped* p = peds.find(event.a)) c = p->pos + vec3(0, 1.f, 0);
        const float ang = deg * PI / 180.f; want = c + vec3(std::sin(ang) * far_, far_ * 0.3f, std::cos(ang) * far_); f = glm::normalize(c - want);
    }
    static const bool watchFall = getenv("BK_KNOCK") && *getenv("BK_KNOCK") != '2'; // debug: follow the first person bowled over
    if (watchFall) {
        static uint32_t id = 0;
        for (auto& p : peds.peds) if (!id && p.state == Ped::Down) id = p.id;
        if (Ped* p = peds.find(id)) { want = p->pos + vec3(2.6f, 2.0f, 2.2f); f = glm::normalize(p->pos + vec3(0, 0.6f, 0) - want); }
    }
    if (shake > 0.001f) {
        float t = (float)gameTime;
        f += right * (std::sin(t * 61.f) * 0.02f * shake) + vec3(0, std::sin(t * 47.f + 1.f) * 0.02f * shake, 0);
    }
    if (static const char* e = getenv("BK_CAMSWING"); e && testFrame < atoi(e)) { // debug: the camera swings round until this frame, then is where it would have been: the picture should not know
        const float a = (float)(atoi(e) - testFrame) * 0.026f; const quat q = glm::angleAxis(a, vec3(0, 1, 0)); const vec3 c = player.position(); want = c + q * (want - c); f = q * f;
    }
    testFrame++;
    if (static const char* e = getenv("BK_FOLLOW"); e) { // debug: beside the n-th nearest person of the start, this many degrees round from the front
        static uint32_t who = 0; static int nth = 0; static float round = 50.f; sscanf(e, "%d,%f", &nth, &round);
        if (!who && gameTime > 2.0) { std::vector<std::pair<float, uint32_t>> all; for (auto& q : peds.peds) if (!q.cop) all.push_back({glm::length(q.pos - player.position()), q.id}); std::sort(all.begin(), all.end()); if (nth < (int)all.size()) who = all[nth].second; }
        if (Ped* q = peds.find(who); q && testFrame % 60 == 0) LOGI("follow %u t=%.1f state %d at %.1f,%.1f going %.2f may %.2f halt %.1f health %.0f unsteady %.2f stoop %.2f down %.1f", who, gameTime, (int)q->state, q->pos.x, q->pos.z, glm::length(vec2(q->vel.x, q->vel.z)), injuryState(*q).maxSpeed, q->halt, q->health, q->unsteady, q->pose.stoop, q->timer);
        if (Ped* q = peds.find(who)) { const float a = q->yaw + round * PI / 180.f; const vec3 at = q->pos + vec3(0, 0.8f, 0); want = at + vec3(std::sin(a), 0.35f, std::cos(a)) * 3.f; f = at - want; }
    }
    if (!shot && !garage.open && !firstPerson && opts.lineup <= 0) { // not inside another car, nor the swing of a door: it goes over the top
        float up = 0;
        for (auto& e : vehicles) {
            const Vehicle& v = *e.v; if (e.v.get() == current && transfer.remaining <= 0) continue;
            const vec3 l = glm::conjugate(v.interpRotation(alpha)) * (want - v.interpPosition(alpha)), h = v.def.size * 0.5f; const float side = transfer.remaining > 0 ? 1.1f : 0.35f;
            const float in = std::min({h.x + side - std::fabs(l.x), h.z + 0.35f - std::fabs(l.z), 0.35f}); // 0 at the edge: no jump
            if (in > 0 && l.y < h.y + 0.45f && l.y > -h.y - 0.5f) up = std::max(up, (h.y + 0.45f - l.y) * smoothstepf(0.f, 0.35f, in));
        }
        camLift += (up - camLift) * expDecay(up > camLift ? 14.f : 4.f, dt);
        if (camLift > 0.01f) { want.y += camLift; f = glm::normalize(f - vec3(0, camLift * 0.16f, 0)); }
    } else camLift = 0;
    if (static const char* e = getenv("BK_BODYCAM"); e && !current) { // debug: watch the player from this many degrees round from the front, this far off and this high; the aim is unchanged
        float deg = 90, off = 3, high = 1.1f; sscanf(e, "%f,%f,%f", &deg, &off, &high);
        const float a2 = player.yaw + deg * PI / 180.f; const vec3 at = player.interpPosition(alpha) + vec3(0, 0.95f, 0);
        want = at + vec3(std::sin(a2) * off, high - 0.95f, std::cos(a2) * off); f = at - want;
    }
    cam.pos = dvec3(want);
    cam.forward = glm::normalize(f);
    cam.fovY = 0.96f + fovBoost - 0.22f * aimBlend;
    { // a shot: the picture is knocked back and a little askew, and settles with the shoulders
        const Kick& k = player.pose.kick; const float on = !current && wastedTimer < 0 ? 1.f : 0.f;
        cam.fovY += on * k.a[Kick::Back] * 0.7f; cam.pos -= dvec3(cam.forward * (on * k.a[Kick::Back] * 1.3f));
        cam.up = glm::normalize(vec3(0, 1, 0) + right * (on * (k.a[Kick::Side] * 0.5f + k.a[Kick::Twist] * 0.10f)));
    }
    cam.nearZ = 0.15f;
    if (shot) { cam.fovY = shotFov; cam.nearZ = 0.08f; }
    if (garageInside()) { cam.fovY = 1.02f; cam.nearZ = 0.05f; }
}

// Debug (--lineup N): people side by side. 8 reactions, 1 outfits, 2 walk to sprint, 3 weapons and actions, 4 the outfits again walking,
// 5 knocked down (ragdolls), 6 police, SWAT and gangs.
void Game::renderLineup(bool spawnOnly) {
    vec3 base = player.position(), f(std::sin(player.yaw), 0, std::cos(player.yaw)), rt(-f.z, 0, f.x);
    int n = opts.lineup == 3 ? 10 : 9;
    Rng r(opts.seedPeople);
    static int dolls[10] = {};
    const bool draw = !spawnOnly;
    for (int i = 0; i < n; i++) {
        HumanPose p; p.seed = i * 0.77f; p.time = (float)gameTime;
        Outfit o = opts.lineup == 1 || (opts.lineup >= 4 && opts.lineup < 13) ? randomPerson(r) : player.outfit;
        if (opts.lineup == 2) { static const float V[] = {0, 1.3f, 1.3f, 1.3f, 3.f, 5.2f, 5.2f, 7.6f, 7.6f}; p.move = vec2(0, V[i]); p.phase = i * 1.1f; }
        if (getenv("BK_WEAR") && (opts.lineup == 2 || opts.lineup >= 13)) { o.top = TOP_JACKET; o.shirt = vec3(1.f, 0.25f, 0.6f); o.shirt2 = vec3(0.1f); o.looks.loose = (float)atof(getenv("BK_WEAR")); if (getenv("BK_ARM")) p.weapon = atoi(getenv("BK_ARM")); } // debug: a jacket that wide
        if (opts.lineup >= 13) { p.move = vec2(0, opts.lineup * 0.1f); p.phase = i * 2 * PI / 8.f; } // N/10 m/s, one whole stride
        if (opts.lineup == 4) { p.move = vec2(0, 1.35f); p.phase = (float)gameTime * 2 * PI * 1.35f / strideLength(1.35f) + i; }
        if (opts.lineup == 8) { // hand on the hip, pockets, knocked four ways, stopping, winded
            if (i < 3) p.trait = i < 2 ? 4 : 3;
            if (i >= 3 && i < 7) { static const vec2 W[] = {{0, 1}, {0, -1}, {1, 0}, {-1, 0}}; p.shove = W[i - 3] * 0.8f; p.move = W[i - 3] * 1.3f; p.phase = i * 0.9f; }
            if (i == 7) { p.move = vec2(0, 2.f); p.accel = vec2(0, -8.f); }
            if (opts.lineupGap < 1.f && getenv("BK_WOUND")) { p = HumanPose{}; p.seed = i * 0.77f; p.time = (float)gameTime; p.wound = 1; p.woundAt = i % 4; if (i > 5) { p.weapon = W_PISTOL; p.aim = i == 8; } }
            if (i == 8) p.tired = 1;
        }
        if (opts.lineup == 10) { // a blow from start to end (BK_BLOW=kind,arm), or taking one (kind < 0); 0: standing ready, blocking, held
            int k = 0, arm = 0; if (const char* e = getenv("BK_BLOW")) sscanf(e, "%d,%d", &k, &arm); p.fists = 1; o = player.outfit;
            if (k > 0) { p.strike = (uint8_t)k; p.strikeArm = (uint8_t)arm; p.strikeT = strikeShape(k).hit * i / 5.f; if (i > 5) p.strikeT = lerpf(strikeShape(k).hit, 1.f, (i - 5) / 4.f); }
            else if (k < 0) { p.reelKind = (uint8_t)-k; p.reelSide = arm ? -1.f : 1.f; p.reelT = i / 9.f; p.fists = i % 2 ? 0.f : 1.f; }
            else { p.block = i == 2 || i == 3; p.grabbed = i == 4 ? 1.f : 0.f; if (i > 4) { static const vec2 W[] = {{0, 1.3f}, {0, -1.f}, {1, 0}, {-1, 0}}; p.move = W[i - 5]; p.phase = i; } }
        }
        if (opts.lineup == 9) { // getting up: off hands and knees, then from sitting, propped on either hand
            static const float G[] = {1, 0.5f, 0, 1, 1, 0.5f, 0, 0, 0};
            p.ground = G[i]; p.groundKind = i > 2; p.groundSide = i == 4 ? -1.f : 1.f; p.crouch = i == 7 ? 0.5f : i == 8 ? 0.f : 1.f;
        }
        if (opts.lineup == 3) {
            if (i < 4) { p.weapon = i + 1; p.aim = 1; }
            if (i == 4) p.weapon = 4;
            if (i == 5) { p.weapon = 1; p.aim = 1; p.crouch = 1; }
            if (i == 6) { p.weapon = 4; p.crouch = 1; }
            if (i == 7) p.punch = 0.45f;
            if (i == 8) p.handsUp = 1;
            if (i == 9) p.airborne = 1;
        }
        if (opts.lineup == 6) {
            static Outfit crew[10];
            static bool made = false;
            if (!made) {
                made = true;
                std::vector<Ped> keep = peds.peds;
                static const uint32_t COL[] = {0xb03030, 0x30a050, 0x7a3aa0};
                for (int k = 0; k < n; k++) {
                    uint32_t id = k < 6 ? peds.spawnCop(vec3(0), 0, k < 4 ? 1 : 4, -1, k >= 4) : peds.spawnGang(vec3(0), 0, 2, COL[k - 6], 100);
                    crew[k] = peds.find(id)->outfit;
                }
                peds.peds = keep;
            }
            o = crew[i];
            p.weapon = i < 4 ? 0 : (i < 6 ? W_RIFLE : W_SMG); p.twoHanded = true;
        }
        vec3 at = base + rt * ((i - (n - 1) * 0.5f) * opts.lineupGap);
        mat4 root = glm::translate(mat4(1.f), at) * glm::rotate(mat4(1.f), player.yaw + opts.lineupTurn, vec3(0, 1, 0));
        if (opts.lineup == 7) {
            p.handsUp = i % 2 ? 0.f : 1.f;
            quat q = glm::angleAxis(player.yaw + opts.lineupTurn, vec3(0, 1, 0)); BonePose bp;
            if (!dolls[i]) { solveHuman(skeleton(o.female), p, bp); dolls[i] = ragdolls.spawn(bp, at + vec3(0, 0.02f, 0), q, 1.f, o.female, vec3(0), q * vec3(0, 0, -1.2f)); }
            if (draw && ragdolls.pose(dolls[i], 1.f, bp)) { drawHumanPosed(*renderer, mat4(1.f), bp, p, o, cam.pos); continue; }
        }
        if (opts.lineup == 5) {
            static const vec3 K[] = {{0, 0.8f, -2.5f}, {0, 0.8f, 2.5f}, {3, 1, 0}, {0, 3, -9}, {0, 4, 9}, {0, 0, 0}, {1, 7, -3}, {-2, 0.5f, 1}, {0, 2.5f, -14}};
            if (i > 3) p.move = vec2(0, 1.35f), p.phase = (float)i;
            quat q = glm::angleAxis(player.yaw + opts.lineupTurn, vec3(0, 1, 0));
            BonePose bp;
            if (!dolls[i]) { solveHuman(skeleton(o.female), p, bp); dolls[i] = ragdolls.spawn(bp, at + vec3(0, 0.02f, 0), q, 1.f, o.female, q * vec3(0, 0, p.move.y), q * K[i], i % 3 != 2); }
            if (draw && ragdolls.pose(dolls[i], 1.f, bp)) { drawHumanPosed(*renderer, mat4(1.f), bp, p, o, cam.pos); continue; }
        }
        if (draw) drawHuman(*renderer, root, p, o, cam.pos);
    }
}

// Whoever is sitting in the cars near the camera, seen through the glass.
void Game::renderCrews() {
    float reach = std::min(renderer->quality.carDetail, 45.f);
    for (auto& e : vehicles) {
        Vehicle& v = *e.v;
        if (v.wrecked) continue;
        bool mine = &v == current;
        if (mine && transfer.remaining > 0) continue;
        bool eyes = mine && firstPerson && !rearView && !cine.showing; // seen from the seat: arms, legs and chest, no head
        vec3 p = v.interpPosition(alpha);
        if (glm::length(p - vec3(cam.pos)) > reach || (!mine && !v.occupied && !(e.ai && e.ai->enabled))) continue;
        int n = 1;
        if (e.police && !mine) {
            for (auto& u : units) if (u.car == &v) n = std::min(u.inCar, 2);
            if (n <= 0) continue;
        }
        if (e.seats < 0) {
            Rng r((uint64_t)(uintptr_t)&v / 64 + 5);
            for (auto& o : e.crew) o = e.police ? policeOutfit(r, v.def.id == "swat") : randomPerson(r);
            for (auto& o : e.crew) if (o.hairStyle == HAIR_AFRO) o.hairStyle = HAIR_CURLY; // headroom
            e.seats = r.chance(0.3f) ? 2 : 1;
        }
        if (!e.police && !mine) n = e.seats;
        mat4 body = v.bodyMatrix(alpha);
        for (int i = 0; i < n; i++) {
            const Outfit& o = mine ? player.outfit : e.crew[i];
            HumanPose pose;
            pose.seat = 1; pose.driving = i == 0; pose.steer = v.steerAmount(); pose.time = (float)gameTime; pose.seed = (float)((uintptr_t)&v / 64 % 97) + i;
            pose.seatDrop = v.def.seatDrop;
            pose.lookYaw = i == 0 ? -v.steerAmount() * 0.45f : 0.15f * std::sin((float)gameTime * 0.4f + pose.seed);
            pose.bank = clampf(-v.yawRate() * v.forwardSpeed() * 0.02f, -0.25f, 0.25f);
            if (mine && i == 0) hotwirePose(pose);
            if (eyes) { pose.noHead = true; pose.seed = 8; pose.lookYaw = 0; } // 8: the shader's mark for things close to the eye
            vec3 s = v.def.seat; if (i) s.x = -s.x;
            if (mine && i == 0 && lean.blend > 0.01f) leanPose(pose, s);
            mat4 root = body * glm::translate(mat4(1.f), s) * glm::scale(mat4(1.f), vec3(v.def.style == "sports" ? 0.93f : 0.97f));
            BonePose bp;
            solveHuman(skeleton(o.female), pose, bp); if (mine && i == 0 && lean.blend > 0.35f) leanGun(pose, bp, root);
            drawHumanPosed(*renderer, root, bp, pose, o, cam.pos);
        }
    }
}

void Game::render() {
    VkExtent2D e = renderer->screenSize();
    float W = (float)e.width, H = (float)e.height;
    Lighting L = computeLighting(hour, weather.localCloud, weather.localRain, weather.localStorm);
    L.wind = weather.wind;
    L.windStrength = weather.windStrength;
    L.flash = weather.flash;
    L.cloudOffset = weather.cloudOffset;
    L.strikePos = weather.strikePos;
    L.waveScale = 0.7f + 1.5f * weather.windStrength;
    L.rainVisible = indoors || inTunnel ? 0.f : 1.f;
    L.eye = 1.f + 0.30f * (1.f - L.night) * eye - 0.22f * (1.f - L.night) * std::max(0.f, tunnelDeep - eye); // the day is too bright for a second on the way out, the lamps too dim on the way in
    {
        int in = interiorAt(player.interpPosition(alpha));
        if (in < 0) in = interiorAt(vec3(cam.pos));
        if (in >= 0) {
            const Landmark& l = world.data.landmarks[in];
            L.hasInterior = true; L.workshop = l.type == LandmarkType::Garage;
            L.interiorMin = vec3(l.inMn.x, l.floorY - 0.5f, l.inMn.y);
            L.interiorMax = vec3(l.inMx.x, l.ceilY, l.inMx.y);
        }
    }
    renderer->quality.viewDistance = renderer->quality.viewDistance; // (quality presets live in the renderer)
    bool tight = false; // a wall or ceiling right next to the camera?
    for (int i = 0; i < 9 && !tight; i++) {
        float an = i * PI * 0.25f;
        tight = physics.castRay(vec3(cam.pos), i < 8 ? vec3(std::sin(an), 0, std::cos(an)) : vec3(0, 1, 0), 1.3f, true).hit;
    }
    lap("rays"); world.submit(*renderer, cam.pos, renderer->quality, tight || indoors, alpha); lap("world");
    // Ground arrows share the map route. Anchor samples to route distance so
    // they stay on the road as the player moves. No shadow casters.
    if (current && !indoors && !garageInside() && nav.at + 1 < nav.path.size() && !wrongWay()) {
        const float reach = clampf(55.f + current->speed() * 3.5f, 75.f, 170.f), warn = clampf(current->speed() * 2.6f, 26.f, 75.f); // gold from here on: about two and a half seconds to brake
        float walked = 0;
        int count = 0;
        vec2 start = nav.here;
        float base = current->position().y - current->def.size.y * .5f;
        for (size_t i = nav.at + 1; i < nav.path.size() && walked < reach && count < 16; ++i) {
            const vec2 end = nav.path[i], line = end - start;
            const float length = glm::length(line);
            if (length < .05f) { start = end; continue; }
            const vec2 dir = line / length, right(-dir.y, dir.x);
            const int node = nearestNode(end);
            const float finish = node >= 0 ? world.data.nodes[node].y : world.data.heightAt(end.x,end.y);
            const bool turn = i < nav.turns.size() && nav.turns[i] && i + 1 < nav.path.size();
            const float spacing = turn ? 9.f : 13.f;
            const vec3 car = current->position(); // in the lane he is in, on the leg he is on; beyond the corner, the near lane
            const float lane = i == nav.at + 1 ? clampf(glm::dot(vec2(car.x, car.z) - nav.here, right), 1.6f, 6.5f) : 2.f;
            for (float left = 2.f + spacing * std::floor((length - 2.f) / spacing);
                 left > 0 && count < 16; left -= spacing) {
                const float ahead = walked + length - left;
                if (ahead < 5.f || ahead > reach) continue;
                const vec2 p = end - dir * left + right * lane;
                vec2 aim = dir;
                if (turn && left < 16.f) { // the last ones lean round the corner
                    vec2 out = nav.path[i+1] - end;
                    if (glm::length(out) > .1f) aim = glm::normalize(out);
                }
                const float road = world.data.heightAt(p.x,p.y);
                float y = lerpf(base, finish, 1.f - left / length);
                if (std::fabs(y - road) < 1.f) y = road;
                if (const RayHit h = physics.castRay(vec3(p.x, y + 1.8f, p.y), vec3(0, -1, 0), 3.6f, true); h.hit) y = h.point.y; // on the asphalt, not in it
                for (float sign : {-1.f, 1.f}) {
                    vec2 wing = aim * 2.3f + vec2(-aim.y,aim.x) * (1.05f * sign); // long ones: from behind the wheel the road is seen edge on
                    vec2 mid = p + aim * 1.1f - wing * .5f;
                    mat4 m(vec4(wing.y*.21f,0,-wing.x*.21f,0), vec4(0,.03f,0,0),
                           vec4(wing.x,0,wing.y,0), vec4(mid.x,y+.05f,mid.y,1));
                    InstanceData arrow = makeInstance(m,cam.pos);
                    arrow.color = turn && left < warn ? vec4(1,.72f,.12f,1) : vec4(1,.22f,.66f,1);
                    arrow.params = vec4(1.2f,0,0,0);
                    renderer->draw(cube,arrow,false);
                }
                ++count;
            }
            start = end; base = finish; walked += length;
        }
    }
    bool lights = L.cityLights > 0.3f;
    Vehicle::bendBudget = 1; // spread over frames: a pile-up must not cause a hitch
    for (auto& v : vehicles) v.v->render(*renderer, vehicleLib, cam.pos, alpha, v.v.get() == current ? lights : (lights && v.v->occupied), (float)gameTime, ((firstPerson && !rearView) || garageInside()) && (v.v.get() == current || (transfer.remaining > 0 && v.v.get() == exitCar)));
    lap("cars"); renderDebris();
    renderCrews(); lap("crews");
    peds.render(*renderer, cube, cam.pos, alpha); lap("peds");
    renderClerks(); renderHeist(); renderPayday(); renderGym(); renderSoft();
    if (opts.lineup > 0) renderLineup();
    effects.render(*renderer, cube, cam.pos);
    for (auto& g : grenades) {
        mat4 m = glm::translate(mat4(1.f), g.pos); const float v = glm::length(g.vel); if (WEAPONS[g.weapon].slot != armory::Slot::Throwable && v > 1.f) { const vec3 f = g.vel / v, s = glm::normalize(glm::cross(std::fabs(f.y) > .95f ? vec3(1, 0, 0) : vec3(0, 1, 0), f)); m = m * mat4(vec4(s, 0), vec4(glm::cross(f, s), 0), vec4(f, 0), vec4(0, 0, 0, 1)) * glm::rotate(mat4(1.f), g.spin, vec3(0, 0, 1)); } else m = m * glm::rotate(mat4(1.f), g.spin, glm::normalize(vec3(1, 0.3f, 0.2f)));
        if (GpuMesh* sm = shellMesh(g.weapon)) renderer->draw(sm, makeInstance(m, cam.pos));
    }
    {
        vec3 lp, lc; float lr;
        if (effects.light(lp, lc, lr)) { L.pointPos = lp; L.pointColor = lc; L.pointRadius = lr; }
    }
    renderSirens(L);
    renderHeli(L);
    renderAir();
    renderMissionMarkers();
    renderRaces();
    if (!opts.lineup && transfer.remaining > 0 && wastedTimer < 0 && bustedTimer < 0) {
        if (current) transfer.seat = vec3(current->bodyMatrix(alpha) * vec4(current->def.seat * vec3(transfer.side ? -1.f : 1.f, 1, 1), 1));
        if (current && tumble.leaving) { // the car carries them along
            SeatTransfer now = SeatTransfer::make(*current, transfer.side, current->doorPosition(transfer.side), 0, false);
            transfer.threshold = now.threshold + current->interpPosition(alpha) - current->position(); transfer.yaw = now.yaw;
        }
        transfer.hasHandle = exitCar != nullptr;
        if (exitCar) transfer.handle = exitCar->doorHandle(transfer.side, alpha);
        transfer.draw(*renderer, player.outfit, cam.pos, 1.f, firstPerson, &outPose); outBlend = transfer.entering ? 0.f : 1.f; outAt = gameTime;
    } else if (!opts.lineup && !current && (!firstPerson || wastedTimer >= 0 || tumble.down)) {
        vec3 p = player.interpPosition(alpha);
        if (swimCorrected && swim.active) p = glm::mix(swimPrevious,player.position(),alpha);
        p.y -= swim.sink;
        mat4 root = glm::translate(mat4(1.f), p) * glm::rotate(mat4(1.f), player.interpYaw(alpha), vec3(0, 1, 0));
        if (grapple.down > 0) root = grappleRoot(p);
        if (wastedTimer >= 0) root = glm::translate(mat4(1.f), p + vec3(0, 0.14f, 0)) * glm::rotate(mat4(1.f), player.yaw, vec3(0, 1, 0)) * glm::rotate(mat4(1.f), -PI * 0.5f * saturate((5.f - wastedTimer) * 3.f), vec3(1, 0, 0));
        if (BonePose bp; playerRag > 0 && ragdolls.pose(playerRag, alpha, bp)) {
            HumanPose limp = player.pose;
            limp.weapon = 0; limp.time = -1.f;
            drawHumanPosed(*renderer, mat4(1.f), bp, limp, player.outfit, cam.pos); if (take > 0 || goodsHeld() > 0) drawDuffel(bp, mat4(1.f));
        } else if (tumble.lying) {
            HumanPose up = player.pose; solveHuman(skeleton(player.outfit.female), up, bp); riseBlend(*tumble.lying, tumble.fall, bp);
            drawHumanPosed(*renderer, glm::rotate(glm::translate(mat4(1.f), player.position()), player.yaw, vec3(0, 1, 0)), bp, up, player.outfit, cam.pos);
        } else { HumanPose now = player.poseAt(alpha); theftPose(now, root); heistPose(now, root); paydayPose(now, root); talkPose(now); climbPose(now); mat4 at_ = root; gymPose(now, at_);
            if (outBlend > 0) { outBlend = 1.f - (float)(gameTime - outAt) / 0.30f; if (outBlend > 1) outBlend = 0; }
            if (outBlend > 0) { BonePose to; solveHuman(skeleton(player.outfit.female), now, to); const float k = smoothstepf(0.f, 1.f, outBlend); for (int i = 0; i < BONE_COUNT; i++) { quat q = outPose.b[i].q; if (glm::dot(q, to.b[i].q) < 0) q = -q; to.b[i].p = glm::mix(to.b[i].p, outPose.b[i].p, k); to.b[i].q = glm::slerp(to.b[i].q, q, k); } drawHumanPosed(*renderer, at_, to, now, player.outfit, cam.pos); }
            else drawHuman(*renderer, at_, now, player.outfit, cam.pos); if (take > 0 || goodsHeld() > 0 || marked > 0) { BonePose bag; solveHuman(skeleton(player.outfit.female), now, bag); drawDuffel(bag, root); } }
    }
    drawLightning();
    Headlight head;
    if (current && lights) {
        quat q = current->interpRotation(alpha);
        vec3 p = current->interpPosition(alpha);
        int out = current->damaged() ? current->damaged()->lampsBroken() : 0;
        head.on = out < 2; head.power = out ? 0.5f : 1.f;
        head.relPos = vec3(dvec3(p + q * vec3(0, 0.1f, current->def.size.z * 0.5f)) - cam.pos);
        head.dir = q * glm::normalize(vec3(0, -0.12f, 1));
    }
    lap("other"); if (L.cityLights > 0.02f) {
        world.nightLamps(vec3(cam.pos), L.lamps);
        float lit = 75.f; for (auto& l : L.lamps) lit = std::min(lit, glm::length(vec2(l.pos.x - (float)cam.pos.x, l.pos.z - (float)cam.pos.z))); // to the nearest lamp
        const float want = smoothstepf(13.f, 30.f, lit) * L.night * (current ? 0.45f : 1.f) * (L.hasInterior ? 0.f : 1.f);
        darkEye += (want - darkEye) * expDecay(want > darkEye ? 0.7f : 1.8f, clampf((float)(gameTime - eyeAt), 0.f, 1.f)); eyeAt = gameTime; // away from the lamps the eyes get used to the moonlight, over a couple of seconds
        if (static const bool tell = getenv("BK_EYE") != nullptr; tell) LOGI("eye: lamp %.0f m, want %.2f, dark %.2f, night %.2f, sky %.4f moon %.3f", lit, want, darkEye, L.night, L.ambientSky.y, L.moonIntensity);
        L.eye *= 1.f + 1.3f * darkEye;
        L.ambientSky += vec3(0.018f, 0.022f, 0.034f) * darkEye; L.ambientGround += vec3(0.009f, 0.0105f, 0.0145f) * darkEye; L.moonIntensity += 0.20f * darkEye;
        nightCars(L, lights);
    }
    drawCarScreens(L.night);
    lap("lamps"); ui::begin(&renderer->ui(), W, H, H / 1080.f);
    if (!bare) drawHud(L); lap("hud");
    CameraView shown = cam;
    shown.fovY = clampf(cam.fovY + g_settings.fovOffset * PI / 180.f, 0.5f, 2.2f);
    if(!current && !gunAway && !cine.showing && aimBlend>0 && arsenal.optic()>1){
        const float zoom=lerpf(1.f,arsenal.optic(),saturate(aimBlend));
        shown.fovY=2.f*std::atan(std::tan(shown.fovY*.5f)/zoom);
    }
    renderer->renderFrame(shown, L, head, (float)gameTime);
}

// The cars whose headlights and brake lamps are worth working out: the nearest ones, fading out before they lose their place.
void Game::nightCars(Lighting& L, bool lights) {
    struct Near { float d; const Vehicle* v; }; std::vector<Near> best;
    vec3 focus = vec3(cam.pos) + cam.forward * 14.f;
    for (auto& e : vehicles) {
        const Vehicle& v = *e.v;
        if (v.wrecked || !v.occupied) continue;
        if (float d = glm::length(v.interpPosition(alpha) - focus); d < 75.f) best.push_back({d, &v});
    }
    const size_t most = (size_t)std::min(renderer->quality.carLights, MAX_CAR_LIGHTS), n = std::min(best.size(), most + 1);
    std::partial_sort(best.begin(), best.begin() + n, best.end(), [](const Near& a, const Near& b) { return a.d < b.d; });
    const float edge = n > most ? best[most].d : 75.f;
    for (size_t k = 0; k < std::min(n, most); k++) {
        const Vehicle& v = *best[k].v; float s = smoothstepf(edge, edge * 0.75f, best[k].d) * saturate(L.cityLights * 1.5f);
        quat q = v.interpRotation(alpha); int out = v.damaged() ? v.damaged()->lampsBroken() : 0;
        Lighting::Car c;
        c.pos = v.interpPosition(alpha) + q * vec3(0, 0.1f, 0); c.dir = q * glm::normalize(vec3(0, -0.10f, 1)); c.half = v.def.size.z * 0.5f;
        c.head = &v == current || !lights ? 0.f : s * (out >= 2 ? 0.f : out ? 0.45f : 0.9f); // the player's own are the renderer's Headlight
        c.brake = s * (v.brakeLamps() ? 1.5f : lights ? 0.30f : 0.f);
        L.cars.push_back(c);
    }
}

const char* Game::buttonName(const char* action) const {
    bool pad = input->lastDevice == InputDevice::Gamepad;
    bool ps = pad && (input->gamepadName.find("DualSense") != std::string::npos || input->gamepadName.find("PS") != std::string::npos);
    std::string act = action;
    if (input->lastDevice == InputDevice::Touch) return act == "enter" ? "ENTER" : act == "fire" ? "FIRE" : act == "radio" ? "RADIO" : "";
    if (act == "enter") return pad ? (ps ? "Triangle" : "Y") : "F";
    if (act == "fire") return pad ? (ps ? "R2" : "RT") : "Click";
    if (act == "radio") return pad ? (ps ? "Circle" : "B") : "J";
    if (act == "reload") return pad ? (ps ? "Circle" : "B") : "R";
    if (act == "jump") return pad ? (ps ? "Cross" : "A") : "Space";
    if (act == "map") return pad ? "D-Pad Down" : "M";
    return "";
}

void Game::drawHud(const Lighting& L) {
    carCard.hint = vec4(0);
    (void)L;
    vec2 sc = ui::screen();
    float s = ui::scale();
    float W = sc.x, H = sc.y;
    if (!showMap) drawCineBars(W, H);
    if (!showMap) drawDev(W, H);
    if (pump.dark > 0) ui::rect(0, 0, W, H, vec4(0, 0, 0, pump.dark));
    drawWheel(W, H, s);
    if (showMap) { drawFullMap(); }
    else {
        // minimap
        float r = 116 * s;
        float mx = 34 * s + r, my = H - 44 * s - r;
        if (input->lastDevice == InputDevice::Touch) { r = 94 * s; mx = 0.16f * H + r; my = 20 * s + r; } // in the corner, past PAUSE and above where the thumb rests
        const bool wanted_ = current || nav.picked || wantedStars > 0 || mission.active || racing(); mapSeen = wanted_ ? (float)gameTime + 6.f : std::min(mapSeen, (float)gameTime + 6.f);
        mapOut += ((g_settings.minimap == 1 && gameTime > mapSeen ? 1.f : 0.f) - mapOut) * 0.10f; if (mapOut < 0.003f) mapOut = 0;
        if (g_settings.minimap == 2) { if (shopOpen < 0 && !garage.open && !dev.open) drawCompass(W, H); }
        else if (shopOpen < 0 && !garage.open && !dev.open && mapOut < 0.98f) { if (input->lastDevice == InputDevice::Touch) my -= mapOut * (2 * r + 60 * s); else my += mapOut * (2 * r + 80 * s); drawMinimap(mx, my, r, 0.92f); }
        if (shopOpen < 0 && !garage.open && briefTimer <= 0) { // the next turn: over the map, or to the left of it on a phone
            if (input->lastDevice == InputDevice::Touch) drawTurnPanel(mx + r + 22 * s, my - 31 * s, 270 * s);
            else drawTurnPanel(mx - r, my - r - 82 * s, std::max(2 * r, 264 * s));
        }
        // clock & money
        int hh = (int)hour, mm = (int)((hour - hh) * 60);
        char buf[64];
        snprintf(buf, sizeof(buf), "%02d:%02d", hh, mm);
        bool touchHud = input->lastDevice == InputDevice::Touch;
        float tx = W - 40 * s, ty = 34 * s;
        if (touchHud) { tx = W - 0.31f * H; ty = 0.035f * H; } // left of the MAP/CAM buttons
        if (!garage.open) ui::text(tx, ty, buf, 34 * s, vec4(1, 1, 1, 0.95f), 2);
        snprintf(buf, sizeof(buf), "$%d", money);
        if (!garage.open) ui::text(tx, ty + 52 * s, buf, 34 * s, vec4(0.45f, 1.f, 0.55f, 1), 2);
        if (!garage.open) ui::text(tx, ty + (96 + hudDrop()) * s, weather.describe(), 18 * s, vec4(0.8f, 0.88f, 1.f, 0.85f), 2);
        drawWantedHud(tx, ty + (124 + hudDrop()) * s, s);
        if (g_settings.perfOverlay > 0 && shopOpen < 0 && !garage.open) {
            drawPerfOverlay(dev.open ? 580 * s : 20 * s, touchHud ? 250 * s : 16 * s); // on a phone, under the map and its bars
        }
        // vehicle speed
        drawGarage(W, H, s);
        if (current && garage.open) {}
        else if (flight.active && current) drawPlaneHud(W, H, s);
        else if (current && firstPerson && !rearView && input->lastDevice != InputDevice::Touch) { // at the wheel the dashboard says it: nothing in front of its map
            const int look = current->def.nearSource->look; const float x = W - 24 * s, y = H - 34 * s; // 3 and up have the speed in figures
            if (look < 3) { const int g = current->gear(); snprintf(buf, sizeof buf, "%d MPH   %s", (int)std::lround(current->speed() * 2.23694f), g < 0 ? "R" : g == 0 ? "N" : current->def.ev ? "D" : std::to_string(g).c_str()); ui::text(x, y, buf, 20 * s, vec4(1, 1, 1, 0.9f), 2); }
            if (const Vehicle& v = *current; v.def.esc && v.escWork > 0.12f && std::fmod(gameTime, 0.16) < 0.10) ui::text(x - 200 * s, y + 3 * s, "ESC", 15 * s, vec4(1, 0.72f, 0.15f, 1), 2);
        }
        else if (current) {
            float mph = current->speed() * 2.23694f;
            snprintf(buf, sizeof(buf), "%d", (int)std::lround(mph));
            float bx = W - 60 * s, by = H - 150 * s;
            if (input->lastDevice == InputDevice::Touch) { bx = W * 0.5f + 60 * s; by = H - 120 * s; }
            ui::text(bx, by, buf, 64 * s, vec4(1, 1, 1, 0.95f), 2);
            int g = current->gear();
            snprintf(buf, sizeof(buf), "MPH   %s", g < 0 ? "R" : g == 0 ? "N" : current->def.ev ? "D" : ( std::to_string(g).c_str()));
            ui::text(bx, by + 76 * s, buf, 18 * s, vec4(0.8f, 0.9f, 1, 0.9f), 2);
            // rpm bar
            float rf = current->def.ev ? current->throttleAmount() * 0.85f : saturate(current->engineRevs() / current->def.maxRpm); // an electric one shows the power it draws
            ui::rect(bx - 220 * s, by + 104 * s, 220 * s, 8 * s, vec4(0, 0, 0, 0.4f));
            if (const float back = current->def.ev ? saturate(current->regen() / 1.15f) : 0.f; back > 0.03f) ui::rect(bx - 220 * s, by + 104 * s, 220 * s * back * 0.4f, 8 * s, vec4(0.25f, 0.95f, 0.5f, 0.9f)); // coming back into the battery
            else ui::rect(bx - 220 * s, by + 104 * s, 220 * s * rf, 8 * s, rf > 0.85f ? vec4(1, 0.3f, 0.3f, 0.9f) : vec4(1, 0.4f, 0.75f, 0.9f));
            drawFuel(bx - 220 * s, by + 118 * s, 220 * s, s); drawEngineLamp(bx - 218 * s, by + 44 * s, s);
            // stability control: the lamp flickers while it works, and stays on while it is turned down
            if (const Vehicle& v = *current; !v.def.esc || v.esc < 2 || v.escWork > 0.12f) {
                const char* what = !v.def.esc || !v.esc ? "ESC OFF" : v.escWork > 0.12f ? "ESC" : "ESC SPORT"; const bool on = v.escWork > 0.12f;
                if (!on || std::fmod(gameTime, 0.16) < 0.10) ui::text(bx - 220 * s, by + 78 * s, what, 15 * s, on ? vec4(1, 0.72f, 0.15f, 1) : vec4(1, 0.72f, 0.15f, 0.6f));
            }
        } else if (int station=workoutZone();station&&gym.remaining<=0&&gym.cooldown<=0) {
            auto hint=zonePrompt(station==1?"run on treadmill":"train on heavy bag");
            ui::text(W*.5f,H*.7f,hint.c_str(),22*s,vec4(1),1);
        } else if (counterNear(player.position()) >= 0 || shopOpen >= 0) {
            drawShopPrompt(W, H, s);
        } else if (Vehicle* v = heist.act.what == 0 && payday.act.what == 0 && wastedTimer < 0 && bustedTimer < 0 && transfer.remaining <= 0 && !traffic.security.attempt.active && !cover.on && !grapple.on && !(aimBlend > 0.4f) ? nearestEnterable(inFight() ? 2.2f : 4.5f) : nullptr; v && [&] {
            const float speed = glm::length(vec2(player.velocity.x, player.velocity.z));
            if (speed > 3.6f || v->speed() > 1.5f) return false;
            const int side = doorSide(*v);
            if (side < 0) return false;
            const vec3 delta = v->doorPosition(side) - player.position();
            const float distance = glm::length(vec2(delta.x, delta.z));
            const float facing = (delta.x * std::sin(player.yaw) + delta.z * std::cos(player.yaw)) / std::max(.01f, distance);
            return street_awareness::hint(speed, v->speed(), distance, facing);
        }()) {
            std::string msg = std::string("Press ") + buttonName("enter") + " to drive the " + v->def.name;
            if (input->lastDevice == InputDevice::Touch) msg = "Tap ENTER to drive the " + v->def.name;
            ui::rect(W * 0.5f - ui::textWidth(msg.c_str(), 22 * s) * 0.5f - 18 * s, H * 0.7f - 12 * s, ui::textWidth(msg.c_str(), 22 * s) + 36 * s, 46 * s, vec4(0, 0, 0, 0.5f));
            ui::text(W * 0.5f, H * 0.7f, msg.c_str(), 22 * s, vec4(1, 1, 1, 1), 1);
        }
        // district name
        if (districtTimer > 0 && !garage.open) {
            float al = saturate(districtTimer);
            if (touchHud) ui::text(W * 0.5f, H * 0.14f, districtName(lastDistrict), 30 * s, vec4(1, 0.85f, 0.4f, al), 1);
            else if (current && firstPerson && !rearView) ui::text(W * 0.5f, 34 * s, districtName(lastDistrict), 24 * s, vec4(1, 0.85f, 0.4f, al), 1); // above the road, not over the dashboard
            else ui::text(W - 40 * s, H - (current ? 230 : 90) * s, districtName(lastDistrict), 30 * s, vec4(1, 0.85f, 0.4f, al), 2);
        }
        if (savedMark > 0 && !garage.open) ui::text(touchHud ? W * 0.5f : W - 40 * s, H - 40 * s, "Saved", 18 * s, vec4(0.8f, 0.9f, 1.f, 0.8f * saturate(savedMark)), touchHud ? 1 : 2);
        drawSpeech(W, H, s);
        if (!showMap && !garage.open) drawChoices(W, H, s);
        if (toastTimer > 0 && bustedTimer < 0 && wastedTimer < 0 && bannerTimer <= 0) {
            float toastY = touchHud ? H * 0.20f : briefTimer > 0 && mission.active && !inFight() ? H * 0.25f : H * 0.20f; // below the top-centre minimap on touch
            const float tx = garage.open || shopOpen >= 0 ? W * 0.68f : W * 0.5f, ta = saturate(toastTimer), tw = ui::textWidth(toast.c_str(), 30 * s) + 36 * s;
            const bool alarm = toast.find("alarm") != std::string::npos;
            ui::rect(tx - tw * 0.5f, toastY - 11 * s, tw, 46 * s, vec4(0.02f, 0.02f, 0.03f, 0.62f * ta)); if (alarm) ui::rect(tx - tw * 0.5f, toastY - 11 * s, 6 * s, 46 * s, vec4(1.f, 0.30f, 0.20f, ta));
            ui::text(tx, toastY, toast.c_str(), 30 * s, alarm ? vec4(1.f, 0.80f, 0.72f, ta) : vec4(1, 1, 1, ta), 1);
        }
    }
    if (!showMap && !garage.open) { drawCombatHud(W, H, s); drawGrapple(W, H, s); }
    if (!showMap) drawMissionHud(W, H, s);
    if (!showMap) drawRaceHud(W, H, s);
    // Beside any car, whichever end of it: how to see its card
    if (Vehicle* v = !current && !showMap && !paused && shopOpen < 0 && carCard.show < .1f && counterNear(player.position()) < 0 && heist.act.what == 0 && payday.act.what == 0 && !aimingNow() && !cover.on && !grapple.on && wantedStars == 0 &&
                     wastedTimer < 0 && bustedTimer < 0 && transfer.remaining <= 0 && !traffic.security.attempt.active && glm::length(vec2(player.velocity.x, player.velocity.z)) < 2.f ? nearestEnterable(4.2f) : nullptr; v && v->speed() < .5f) {
        const bool touch_ = input->lastDevice == InputDevice::Touch; const std::string more = v->def.name + (touch_ ? ": tap here for details" : std::string(": hold ") + buttonName("radio") + " for details");
        const float width = ui::textWidth(more.c_str(), 17 * s) + 36 * s, high = (touch_ ? 46 : 30) * s;
        carCard.hint = vec4((W - width) * .5f, H * .7f + 40 * s, width, high);
        ui::rect(carCard.hint.x, carCard.hint.y, width, high, vec4(0, 0, 0, .5f));
        ui::text(W * .5f, carCard.hint.y + (high - 17 * s) * .5f, more.c_str(), 17 * s, vec4(.92f, .96f, 1, 1), 1);
    }
    if (!showMap) { drawShop(W, H, s); drawTheft(W, H, s); drawHeist(W, H, s); drawPayday(W, H, s); drawCounter(W, H, s); drawCarCard(W, H, s); }
    input->drawTouchOverlay(W, H);
    if (paused) drawPause();
}

// Instead of the map: which way he looks, and where the places that matter lie.
void Game::drawCompass(float W, float H) {
    const float s = ui::scale(), w = 300 * s, cx = W * 0.5f, y = input->lastDevice == InputDevice::Touch ? 16 * s : H - 64 * s; const vec3 me = playerTargetPos();
    ui::rect(cx - w - 14 * s, y, 2 * w + 28 * s, 34 * s, vec4(0.03f, 0.04f, 0.07f, 0.55f)); auto at = [&](float a) { return std::remainder(camYaw - a, 2 * PI); }; // to the right is clockwise
    for (int i = 0; i < 24; i++) { const float a = PI - i * PI / 12, d = at(a); if (std::fabs(d) > 1.35f) continue; const float x = cx + d / 1.35f * w; if (i % 6 == 0) { static const char* N[] = {"N", "E", "S", "W"}; ui::text(x, y + 8 * s, N[i / 6], 18 * s, i ? vec4(1, 1, 1, 0.95f) : vec4(1, 0.42f, 0.70f, 1), 1); } else ui::rect(x - s, y + (i % 3 ? 14 : 10) * s, 2 * s, (i % 3 ? 7 : 14) * s, vec4(1, 1, 1, 0.45f)); }
    auto mark = [&](vec2 p, vec4 col) { const vec2 d = p - vec2(me.x, me.z); if (glm::length(d) < 4) return; const float x = cx + std::clamp(at(std::atan2(d.x, d.y)) / 1.35f, -1.f, 1.f) * w; ui::triangle({x - 8 * s, y - 13 * s}, {x + 8 * s, y - 13 * s}, {x, y - 1 * s}, col); };
    for (auto& l : world.data.landmarks) if (l.type == LandmarkType::Safehouse) mark({l.pos.x, l.pos.z}, mapicon::family(l)); if (nav.picked) mark(nav.dest, vec4(1.f, 0.42f, 0.78f, 1)); else if (vec2 to; navTarget(to)) mark(to, vec4(1.f, 0.8f, 0.1f, 1)); if (wantedStars) for (auto& u : units) if (u.car) mark({u.car->position().x, u.car->position().z}, vec4(1, 0.2f, 0.2f, 0.9f));
}

void Game::drawMinimap(float cx, float cy, float r, float alphaV) {
    vec3 pp = current ? current->interpPosition(alpha) : player.interpPosition(alpha);
    float metersRadius = current ? lerpf(220.f, 420.f, saturate(current->speed() / 40.f)) : 200.f;
    float uvr = metersRadius / (2 * WORLD_HALF);
    vec2 cuv((pp.x + WORLD_HALF) / (2 * WORLD_HALF), (pp.z + WORLD_HALF) / (2 * WORLD_HALF));
    ui::circle(cx, cy, r + 5 * ui::scale(), vec4(0, 0, 0, 0.55f));
    ui::minimap(cx, cy, r, cuv, uvr, PI - camYaw, alphaV);
    vec2 camF(std::sin(camYaw), std::cos(camYaw)), camR(-std::cos(camYaw), std::sin(camYaw));
    float k = r / metersRadius;
    drawRoute([&](vec2 w) { vec2 d = w - vec2(pp.x, pp.z); return vec2(cx, cy) + vec2(glm::dot(d, camR), -glm::dot(d, camF)) * k; }, vec2(cx, cy), r * 0.985f, 7 * ui::scale());
    // landmarks
    for (auto& l : world.data.landmarks) {
        vec2 d(l.pos.x - pp.x, l.pos.z - pp.z);
        vec2 sp(glm::dot(d, camR) * k, -glm::dot(d, camF) * k);
        float len = glm::length(sp);
        if (len > r * 0.9f && l.type != LandmarkType::Safehouse) continue; // only home is always on it
        if (len > r * 0.9f) sp *= r * 0.9f / len;
        float ir = 10.f * ui::scale();
        mapicon::draw(l, cx + sp.x, cy + sp.y, ir);
        robMark(int(&l - world.data.landmarks.data()), cx + sp.x + ir * 0.85f, cy + sp.y - ir * 0.75f, ir * 0.62f);
    }
    // police: flashing red / blue blips
    {
        bool flip = (int)(gameTime * 4.f) % 2 == 0;
        auto blip = [&](vec3 w, float size) {
            vec2 d(w.x - pp.x, w.z - pp.z);
            vec2 sp(glm::dot(d, camR) * k, -glm::dot(d, camF) * k);
            float len = glm::length(sp);
            if (len > r * 0.95f) sp *= r * 0.95f / len;
            ui::circle(cx + sp.x, cy + sp.y, size + 2 * ui::scale(), vec4(0, 0, 0, 0.7f));
            ui::circle(cx + sp.x, cy + sp.y, size, flip && wantedStars > 0 ? vec4(1, 0.15f, 0.2f, 1) : vec4(0.25f, 0.45f, 1, 1));
        };
        for (auto& u : units) if (u.car) blip(u.car->position(), 6 * ui::scale());
        for (auto& c : peds.peds) if (c.cop && c.alive()) blip(c.pos, 4 * ui::scale());
        if (heli.active) blip(heli.pos, 7 * ui::scale());
    }
    if (gadgets.tag && !current) if (const Vehicle* v = carById(tagged)) {
        const vec2 d(v->position().x - pp.x, v->position().z - pp.z); vec2 sp(glm::dot(d, camR) * k, -glm::dot(d, camF) * k); if (const float len = glm::length(sp); len > r * 0.95f) sp *= r * 0.95f / len;
        ui::circle(cx + sp.x, cy + sp.y, 7 * ui::scale(), vec4(0, 0, 0, 0.8f)); ui::circle(cx + sp.x, cy + sp.y, 5 * ui::scale(), vec4(0.16f, 0.85f, 0.78f, 1));
    }
    // missions: contacts when free; the objective, enemies and target car on a job
    {
        auto dot = [&](vec3 w, float size, vec4 col, bool clampEdge) {
            vec2 d(w.x - pp.x, w.z - pp.z);
            vec2 sp(glm::dot(d, camR) * k, -glm::dot(d, camF) * k);
            float len = glm::length(sp);
            if (len > r * 0.92f) { if (!clampEdge) return; sp *= r * 0.92f / len; }
            ui::circle(cx + sp.x, cy + sp.y, size + 2 * ui::scale(), vec4(0, 0, 0, 0.75f));
            ui::circle(cx + sp.x, cy + sp.y, size, col);
        };
        vec4 gold(1.f, 0.8f, 0.1f, 1.f), red(0.95f, 0.15f, 0.12f, 1.f);
        const vec4 cyan(0.15f, 0.85f, 1.f, 1.f);
        if (racing()) { for (auto& c : race.cars) if (!c.me && !c.out && c.car) dot(c.car->position(), 6 * ui::scale(), cyan, true); }
        for (auto& c : myCars) if (!c.wrecked && !(current && current->kept == c.id)) { const vec2 d(c.pos.x - pp.x, c.pos.z - pp.z), sp(glm::dot(d, camR) * k, -glm::dot(d, camF) * k); if (glm::length(sp) < r * 0.9f) mapicon::car(cx + sp.x, cy + sp.y, 9 * ui::scale()); }
        if (racing()) {} else if (!mission.active) for (auto& e : raceEvents) dot(e.pos, 6 * ui::scale(), cyan, false);
        if (event.kind != StreetEvent::None && !racing()) { vec3 q = eventPlace(); if (glm::length(q - pp) < 170.f) dot(q, 6 * ui::scale(), event.kind == StreetEvent::Mugging ? red : vec4(0.92f, 0.92f, 0.95f, 1.f), false); }
        if (racing()) {}
        else if (!mission.active) { for (auto& c : contacts) { // the three who give the main jobs are always on the rim; the others only when near
            const vec2 d(c.pos.x - pp.x, c.pos.z - pp.z); vec2 sp(glm::dot(d, camR) * k, -glm::dot(d, camF) * k); const float len = glm::length(sp); if (len > r * 0.88f) { if (c.regional) continue; sp *= r * 0.88f / len; }
            mapicon::pin(cx + sp.x, cy + sp.y, 7 * ui::scale(), !c.regional, c.bigReady()); } }
        else {
            if (mission.markerOn) dot(mission.marker, 8 * ui::scale(), gold, true);
            else if (mission.stage == 0) dot(world.data.landmarks[mission.place].pos, 8 * ui::scale(), gold, true);
            for (uint32_t id : mission.enemies)
                if (const Ped* e = peds.find(id); e && e->alive()) dot(e->pos, (id == mission.target ? 6.f : 4.f) * ui::scale(), red, id == mission.target);
            if (mission.car && mission.type == MissionType::Takedown) dot(mission.car->position(), 7 * ui::scale(), red, true);
        }
    }
    if (nav.picked) { // the chosen place
        vec2 d = nav.dest - vec2(pp.x, pp.z), sp(glm::dot(d, camR) * k, -glm::dot(d, camF) * k); float len = glm::length(sp);
        if (len > r * 0.92f) sp *= r * 0.92f / len;
        ui::circle(cx + sp.x, cy + sp.y, 10 * ui::scale(), vec4(0.1f, 0.02f, 0.1f, 0.9f)); ui::circle(cx + sp.x, cy + sp.y, 7.5f * ui::scale(), vec4(1.f, 0.42f, 0.78f, 1.f));
    }
    // player arrow
    float yawP = current ? std::atan2(current->forward().x, current->forward().z) : player.interpYaw(alpha);
    float ang = -(yawP - camYaw);
    auto rot = [&](vec2 v) { return vec2(v.x * std::cos(ang) - v.y * std::sin(ang), v.x * std::sin(ang) + v.y * std::cos(ang)); };
    float as = 13 * ui::scale();
    vec2 c(cx, cy);
    ui::triangle(c + rot({0, -as}), c + rot({as * 0.7f, as * 0.7f}), c + rot({-as * 0.7f, as * 0.7f}), vec4(1, 1, 1, 1));
    ui::ring(cx, cy, r + 5 * ui::scale(), vec4(1, 1, 1, 0.25f));
    // north marker
    vec2 n = vec2(glm::dot(vec2(0, -1), camR), -glm::dot(vec2(0, -1), camF)) * (r + 2 * ui::scale());
    ui::circle(cx + n.x, cy + n.y, 12 * ui::scale(), vec4(0.1f, 0.1f, 0.1f, 0.95f));
    ui::text(cx + n.x, cy + n.y - 6 * ui::scale(), "N", 12 * ui::scale(), vec4(1, 1, 1, 1), 1, false);
}

// A jagged bolt from the cloud base to the strike point, drawn as bright stretched boxes while it flickers.
void Game::drawLightning() {
    if (weather.boltTime <= 0) return;
    int frame = (int)(weather.boltTime * 40.f);
    if (frame % 4 == 1) return; // flicker
    Rng r(weather.boltSeed);
    vec3 ground = weather.strikePos;
    vec3 top = ground + vec3(r.range(-150, 150), CLOUD_BASE_H, r.range(-150, 150));
    float glow = 250.f * saturate(weather.boltTime / 0.15f + 0.3f);
    auto segment = [&](vec3 a, vec3 b, float w) {
        vec3 d = b - a;
        float len = glm::length(d);
        if (len < 0.1f) return;
        vec3 y = d / len;
        w = std::max(w, (float)glm::length(dvec3((a + b) * 0.5f) - cam.pos) * 0.005f * w / 4.f); // stay ~2 px wide far away
        vec3 x = glm::normalize(glm::cross(std::fabs(y.y) > 0.9f ? vec3(1, 0, 0) : vec3(0, 1, 0), y));
        vec3 z = glm::cross(x, y);
        mat4 m(vec4(x * w, 0), vec4(y * len, 0), vec4(z * w, 0), vec4((a + b) * 0.5f, 1));
        InstanceData inst = makeInstance(m, cam.pos);
        inst.color = vec4(0.85f, 0.9f, 1.f, 1);
        inst.params = vec4(glow, 0, 0, 0);
        renderer->draw(cube, inst, false);
    };
    const int N = 16;
    vec3 prev = top;
    for (int i = 1; i <= N; i++) {
        float t = (float)i / N;
        vec3 p = glm::mix(top, ground, t);
        if (i < N) p += vec3(r.range(-40, 40), r.range(-15, 15), r.range(-40, 40)) * (1.f - t * 0.5f);
        segment(prev, p, 4.f);
        // forks
        if (i > 2 && i < N - 4 && r.chance(0.16f)) {
            vec3 q = p;
            float a = r.range(0, 2 * PI);
            vec3 dir = glm::normalize(vec3(std::cos(a), -0.7f, std::sin(a)));
            for (int k = 0; k < 3; k++) {
                vec3 q2 = q + dir * r.range(50, 90) + vec3(r.range(-20, 20), r.range(-10, 10), r.range(-20, 20));
                segment(q, q2, 2.f);
                q = q2;
            }
        }
        prev = p;
    }
}

void Game::drawFullMap() {
    vec2 sc = ui::screen();
    float s = ui::scale();
    const MapPage page = mapPage();
    const float size = page.size, x0 = page.x, y0 = page.y;
    ui::rect(0, 0, sc.x, sc.y, vec4(0, 0, 0, 0.6f));
    ui::mapRect(x0, y0, size, size, vec2(0), vec2(1), 1.f);
    // weather radar: rain from the weather field, green → yellow → red, magenta in thunderstorms
    {
        const int N = Weather::MAP_N;
        float cellW = Weather::MAP_SIZE / N;
        int i0 = (int)((-WORLD_HALF - Weather::MAP_ORIGIN) / cellW), i1 = (int)((WORLD_HALF - Weather::MAP_ORIGIN) / cellW);
        float px = size / (i1 - i0);
        for (int y = i0; y < i1; y++) {
            for (int x = i0; x < i1; x++) {
                const uint8_t* c = &weather.map[(y * N + x) * 4];
                float rr = c[1] / 255.f, st = c[3] / 255.f;
                if (rr < 0.05f) continue;
                vec3 col = rr < 0.4f ? glm::mix(vec3(0.1f, 0.8f, 0.3f), vec3(1, 0.9f, 0.2f), rr / 0.4f)
                                     : glm::mix(vec3(1, 0.9f, 0.2f), vec3(1, 0.2f, 0.15f), saturate((rr - 0.4f) / 0.4f));
                if (st > 0.6f) col = glm::mix(col, vec3(0.9f, 0.2f, 0.9f), saturate((st - 0.6f) * 3.f));
                ui::rect(x0 + (x - i0) * px, y0 + (y - i0) * px, px + 0.5f, px + 0.5f, vec4(col, 0.18f + 0.3f * saturate(rr * 1.5f)));
            }
        }
    }
    auto toMap = [&](vec3 p) { return vec2(x0 + (p.x + WORLD_HALF) / (2 * WORLD_HALF) * size, y0 + (p.z + WORLD_HALF) / (2 * WORLD_HALF) * size); };
    drawRoute([&](vec2 w) { return toMap(vec3(w.x, 0, w.y)); }, vec2(0), 0.f, 6 * s);
    auto mark = [&](vec3 p, float rad, vec4 col) { vec2 q = toMap(p); ui::circle(q.x, q.y, rad + 2 * s, vec4(0, 0, 0, 0.8f)); ui::circle(q.x, q.y, rad, col); };
    for (auto& l : world.data.landmarks) {
        if (!onMap(l)) continue;
        vec2 m = toMap(l.pos);
        mapicon::draw(l, m.x, m.y, (nav.sort ? 14 : 10) * s, nav.picked && glm::length(nav.dest - vec2(l.pos.x, l.pos.z)) < 1.f);
        robMark(int(&l - world.data.landmarks.data()), m.x + 11 * s, m.y - 10 * s, 9 * s);
    }
    vec3 pp = current ? current->position() : player.position();
    if (!mission.active) for (auto& e : raceEvents) mark(e.pos, 6 * s, vec4(0.15f, 0.85f, 1.f, 1.f));
    if (!nav.sort || nav.sort == 8) { std::vector<vec3> put; for (auto& c : world.data.chargers) { bool near_ = false; for (auto& q : put) near_ |= glm::length(q - c) < 30; if (near_) continue; put.push_back(c); const vec2 q = toMap(c); mapicon::service(mapicon::EvCharger, q.x + (nav.sort ? 0 : 7 * s), q.y - (nav.sort ? 0 : 7 * s), (nav.sort ? 13 : 7) * s); } } // the chargers themselves
    if (!mission.active) for (int main_ = 0; main_ < 2; main_++) for (auto& c : contacts) if ((c.regional == 0) == (main_ == 1) && (main_ || !nav.sort || jobsOnMap())) { const vec2 q = toMap(c.pos); mapicon::pin(q.x, q.y, (main_ ? 9 : 7) * s, main_, c.bigReady()); }
    else if (vec2 to; !nav.picked && navTarget(to)) mark(vec3(to.x, 0, to.y), 8 * s, vec4(1.f, 0.8f, 0.1f, 1.f));
    if (nav.picked) mark(vec3(nav.dest.x, 0, nav.dest.y), 9 * s, vec4(1.f, 0.42f, 0.78f, 1.f));
    if (gadgets.tag && !current) if (const Vehicle* v = carById(tagged)) mark(v->position(), 7 * s, vec4(0.16f, 0.85f, 0.78f, 1.f));
    vec2 m = toMap(pp);
    ui::circle(m.x, m.y, 9 * s, vec4(1, 1, 1, 1));
    ui::circle(m.x, m.y, 5 * s, vec4(0.15f, 0.35f, 1.f, 1));
    if (nav.pointing) { // the pointer
        vec2 q = vec2(x0, y0) + nav.pointer * size;
        for (vec2 d : {vec2(1, 0), vec2(-1, 0), vec2(0, 1), vec2(0, -1)}) ui::rect(q.x + d.x * 15 * s - (d.x != 0 ? 7 : 1.5f) * s, q.y + d.y * 15 * s - (d.y != 0 ? 7 : 1.5f) * s, (d.x != 0 ? 14 : 3) * s, (d.y != 0 ? 14 : 3) * s, vec4(1, 1, 1, 0.95f));
    }
    const char* how = input->lastDevice == InputDevice::Gamepad ? "RIGHT STICK + A: destination   D-PAD: sort   A: nearest" : input->lastDevice == InputDevice::Touch ? "TAP the map or the list to go there, beside it to close" : "CLICK the map or the list to go there   UP / DOWN: sort";
    ui::rect(x0 + size * 0.5f - ui::textWidth(how, 16 * s) * 0.5f - 12 * s, y0 + size - 40 * s, ui::textWidth(how, 16 * s) + 24 * s, 32 * s, vec4(0, 0, 0, 0.6f));
    ui::text(x0 + size * 0.5f, y0 + size - 32 * s, how, 16 * s, vec4(1, 1, 1, 0.95f), 1);
    { // what is done to cars, and by which picture one knows it
        int have[mapicon::SERVICES] = {}; for (auto& l : world.data.landmarks) if (const int k = mapicon::service(l); k >= 0) have[k]++; have[mapicon::EvCharger] = (int)world.data.chargers.size(); int n = 0; for (int h : have) n += h > 0; const float row = 27 * s, w = 208 * s, lx = x0 + 10 * s, ly = y0 + size - 48 * s - n * row - 20 * s; ui::rect(lx, ly, w, n * row + 16 * s, vec4(0.02f, 0.02f, 0.05f, 0.72f)); int i = 0; for (int k = 0; k < mapicon::SERVICES; k++) if (have[k]) { const float y = ly + 8 * s + (i++ + 0.5f) * row; mapicon::service(k, lx + 20 * s, y, 9 * s); ui::text(lx + 40 * s, y - 7 * s, mapicon::serviceName(k), 14 * s, vec4(1, 1, 1, 0.95f)); } }
    { const char* key = "$  can be robbed"; const float w = ui::textWidth(key, 15 * s); ui::rect(x0 + 10 * s, y0 + 10 * s, w + 20 * s, 28 * s, vec4(0, 0, 0, 0.6f)); ui::text(x0 + 20 * s, y0 + 16 * s, key, 15 * s, vec4(0.36f, 1.f, 0.56f, 1.f)); }
    drawMapList(page);
}

static const int FPS_LIMITS[] = {0, 30, 60, 120, 144, 165, 240};
static const float RENDER_SCALES[] = {0.5f, 0.6f, 0.7f, 0.8f, 0.9f, 1.0f, 1.25f, 1.5f, 2.0f};
static const int N_SCALES = 9;
static const char* AA_NAMES[] = {"Off", "FXAA", "MSAA 2x", "MSAA 4x", "MSAA 8x", "TAA"};
static const char* SHADOW_NAMES[] = {"Off", "Low", "Medium", "High", "Ultra"};
static const char* VIEW_NAMES[] = {"Near", "Medium", "Far", "Max"};

static int resolvedAA(bool mobile) { static const char* e = getenv("BK_AA"); if (e && !mobile) return std::clamp(atoi(e), 0, 5); return g_settings.antiAliasing >= 0 ? std::min(g_settings.antiAliasing, mobile ? 1 + 3 : 5) : (mobile ? 1 : 5); }
static bool autoScales(bool mobile) { return mobile || g_settings.builtInGpu; }
static int resolvedScale(bool mobile) { return g_settings.renderScale >= 0 ? std::min(g_settings.renderScale, N_SCALES - 1) : (autoScales(mobile) ? 2 : 5); }
static int resolvedShadows(bool mobile) { static const char* e = getenv("BK_SHADOWS"); if (e) return std::clamp(atoi(e), 0, 4); return g_settings.shadows >= 0 ? std::min(g_settings.shadows, 4) : (mobile ? 1 : g_settings.builtInGpu ? 2 : 3); }
static int resolvedView(bool mobile) { return g_settings.viewDistance >= 0 ? std::min(g_settings.viewDistance, 3) : (mobile ? 0 : g_settings.builtInGpu ? 1 : 2); }

bool rayTracingReady = false; // the graphics card can follow rays (set once at the start)
QualitySettings qualityFromSettings(bool mobile) {
    QualitySettings q; if (static const bool as = getenv("BK_PHONE") != nullptr; as) mobile = true; // debug: draw as on a phone
    int aa = resolvedAA(mobile);
    q.fxaa = aa == 1;
    q.msaa = aa >= 2 && aa < 5 ? (1u << (aa - 1)) : 1u;
#ifndef __ANDROID__
    if (!mobile) {
        if (static const char* e = getenv("BK_LIGHT"); e && strlen(e) >= 4) { auto& o = g_settings.lighting; o.ssr = e[0] - '0'; o.gi = e[1] - '0'; o.rtReflections = e[2] == '1'; o.rtShadows = e[3] == '1'; } // debug: SSR, bounced light, RT reflections, RT shadows
        q.taa = aa == 5; q.sharpness = g_settings.sharpness * 0.1f;
        const lighting::Options l = g_settings.lighting.effective(rayTracingReady);
        q.ssr = l.ssr; q.gi = l.gi; q.rtReflections = l.rtReflections; q.rtShadows = l.rtShadows; q.budgetFps = l.targetFps;
    }
#endif
    q.autoScale = autoScales(mobile) && g_settings.renderScale < 0;
    q.renderScale = q.autoScale ? 1.f : RENDER_SCALES[resolvedScale(mobile)];
    q.holdMs = autoScales(mobile) && !q.autoScale && (g_settings.fpsLimit == 0 || g_settings.fpsLimit >= 60) ? 1000.f / 60.f : 0.f;
    q.farShadowEvery = 1; q.shadowsInOnePass = mobile;
    q.grass = mobile ? 0.f : g_settings.builtInGpu ? 15.f : 28.f;
    q.fineSky = !mobile;
    q.streets = g_settings.streets == 0 ? 0 : mobile ? 1 : 2;
    if (const char* e = getenv("BK_SCALE")) { q.autoScale = false; q.holdMs = 0; q.renderScale = (float)atof(e); } // debug: fixed render scale
    static const uint32_t shSize[] = {1280, 1280, 2048, 2048, 4096};
    static const float shDist[] = {0.f, 150.f, 200.f, 260.f, 380.f}, shC0[] = {34.f, 34.f, 40.f, 45.f, 55.f};
    int sh = resolvedShadows(mobile);
    static const uint32_t local[] = {0, 512, 768, 1024, 1536};
    q.localShadow = local[sh]; q.carLights = mobile ? 5 : 8;
    q.shadowSize = shSize[sh]; q.shadowDistance = shDist[sh]; q.cascade0 = shC0[sh];
    static const float vd[] = {1400.f, 2000.f, 2600.f, 3400.f};
    q.viewDistance = vd[resolvedView(mobile)];
    q.rainDrops = mobile ? 3500 : 9000;
    q.carDetail = mobile ? 32.f : 65.f;
    if (const char* e = getenv("BK_CARDETAIL")) q.carDetail = (float)atof(e); // debug: look at the distant models up close
    q.bloom = g_settings.bloom; q.vignette = g_settings.vignette;
    return q;
}

std::string Game::pauseItemText(int i) const {
    static const char* overlay[] = {"Off", "FPS", "FPS + frame graph"};
    char buf[96];
    if (menuPage == 1) {
        switch (i) {
        case 0: {
            if (!mobileDevice) return std::string("Anti-aliasing and lighting: ") + AA_NAMES[resolvedAA(mobileDevice)] + "  >";
            std::string t = std::string("Anti-aliasing: ") + AA_NAMES[resolvedAA(mobileDevice)];
            if (resolvedAA(mobileDevice) >= 2 && resolvedAA(mobileDevice) < 5 && renderer->quality.msaa < (1u << (resolvedAA(mobileDevice) - 1)))
                t += " (GPU max " + std::to_string(renderer->quality.msaa) + "x)";
            return t;
        }
        case 1:
            if (renderer->quality.autoScale) { snprintf(buf, sizeof(buf), "Render scale: Auto (%d%% now)", (int)std::lround(renderer->currentScale() * 100)); return buf; }
            snprintf(buf, sizeof(buf), renderer->currentScale() < renderer->quality.renderScale - 0.01f ? "Render scale: %d%% (%d%% now, to hold 60)" : "Render scale: %d%%", (int)std::lround(RENDER_SCALES[resolvedScale(mobileDevice)] * 100), (int)std::lround(renderer->currentScale() * 100)); return buf;
        case 2: return std::string("Shadows: ") + SHADOW_NAMES[resolvedShadows(mobileDevice)];
        case 3: return std::string("View distance: ") + VIEW_NAMES[resolvedView(mobileDevice)];
        case 4: snprintf(buf, sizeof(buf), "Field of view: %+d", g_settings.fovOffset); return g_settings.fovOffset ? buf : "Field of view: Default";
        case 5: return std::string("Bloom: ") + (g_settings.bloom ? "On" : "Off");
        case 6: return std::string("Vignette: ") + (g_settings.vignette ? "On" : "Off");
        case 7: {
            const VkContext* c = renderer->context();
            if (!c->hdrOffered) return "HDR: Not available";
            return std::string("HDR: ") + (c->wantHdr ? "On" : "Off");
        }
        case 8: if (!g_settings.hdrPeak) { snprintf(buf, sizeof(buf), "HDR peak brightness: Auto (%.0f nits)", renderer->context()->hdrPeak); return buf; }
            snprintf(buf, sizeof(buf), "HDR peak brightness: %d nits", g_settings.hdrPeak); return buf;
        case 9: snprintf(buf, sizeof(buf), "HDR white level: %d nits", g_settings.hdrPaper); return buf;
        case 10: return std::string("Trees and parked cars: ") + (g_settings.streets == 0 ? "Light" : "Full");
        case 11: { static const char* N[] = {"Close", "Medium", "Far"}; return std::string("Driving camera: ") + N[std::clamp(g_settings.carCamera, 0, 2)]; }
        case 12: { static const char* N[] = {"Normal", "Medium", "High", "Dense"}; return std::string("Traffic (test): ") + N[std::clamp(g_settings.busy, 0, 3)]; }
        case 13: return "Reset to defaults";
        default: return "Back";
        }
    }
#ifndef __ANDROID__
    if (menuPage == 6) {
        const int aa = resolvedAA(mobileDevice); const bool ms = aa >= 2 && aa < 5;
        if (i == 0) return std::string("Anti-aliasing: ") + AA_NAMES[aa] + (ms && renderer->quality.msaa < (1u << (aa - 1)) ? " (GPU max " + std::to_string(renderer->quality.msaa) + "x)" : "");
        if (i == 1) return aa == 5 ? "Sharpness: " + std::to_string(g_settings.sharpness * 10) + "%" : "Sharpness: only with TAA";
        if (i >= 8) return "Back";
        return g_settings.lighting.label(i - 2, rayTracingReady) + (ms && i > 2 ? "  (not with MSAA)" : "");
    }
#endif
    if (menuPage == 5) return i == 0 ? (retry.stage >= 2 && jobStart.type == MissionType::Steal ? "Try again from the stolen car" : "Try again near the job") : i == 1 ? "Start the job over" : "Leave it";
    if (menuPage == 4) {
        if (i == 3) return g_settings.radioEnabled ? "Car radio: On" : "Car radio: Off";
        if (i == 4) { static const char* H[] = {"Off", "Auto", "On"}; return std::string("HRTF: ") + H[g_settings.hrtf] + (g_settings.hrtf == 1 || !audio.spatialOn() ? std::string("  (") + audio.hrtfStatus() + ")" : ""); }
        if (i == 5) { const char* t = audioOk ? audio.testing() : nullptr; return std::string("Speaker test") + (t ? std::string(": ") + t : ""); }
        if (i == 6) return "Back";
        static const char* names[] = {"Sound effects", "Music", "Cars"};
        return std::string(names[i]) + "   " + std::to_string(g_settings.levels.slider(i)) + "%";
    }
    if (menuPage >= 2) {
        const int slot = menuPage == 2 ? i + 1 : i;
        if (slot >= SAVE_SLOTS) return "Back";
        if (newGameConfirm && i == menuIndex) return menuPage == 2 ? "Save over this one? Press again" : "Load? What is not saved is lost. Press again";
        return slotText[slot];
    }
    switch (i) {
    case 0: return "Resume";
    case 1: return "Save game";
    case 2: return "Load game";
    case 3: return "Graphics settings";
    case 4: return "Audio settings";
    case 5: return std::string("Performance overlay: ") + overlay[g_settings.perfOverlay];
    case 6: return std::string("V-Sync: ") + (g_settings.vsync ? "On" : "Off");
    case 7: return std::string("Frame pacing: ") + (!renderer->context()->presentWaitSupported ? "Not supported" : (g_settings.pacing ? "On" : "Off"));
    case 8: if (g_settings.fpsLimit) snprintf(buf, sizeof(buf), "FPS limit: %d", g_settings.fpsLimit); else snprintf(buf, sizeof(buf), "FPS limit: Off"); return buf;
    case 9: { static const char* wm[] = {"Dynamic", "Clear", "Rain", "Storm"}; return std::string("Weather: ") + wm[(int)weather.mode()]; }
    case 10: { static const char* N[] = {"Off", "Light", "Lock on"}; return std::string("Aim assist (controller, touch): ") + N[std::clamp(g_settings.aimAssist, 0, 2)]; }
    case 11: return std::string("Fuel use: ") + (g_settings.fuel ? "On" : "Off");
    case 12: { static const char* N[] = {"Off", "Sport", "On"}; return std::string("Stability control: ") + N[std::clamp(g_settings.esc, 0, 2)]; }
    case 13: return std::string("Auto Drive film bars: ") + (g_settings.cineBars ? "On" : "Off");
    case 14: { static const char* N[] = {"Always", "When needed", "Compass"}; return std::string("Minimap: ") + N[std::clamp(g_settings.minimap, 0, 2)]; }
    case 15: return "Developer menu";
    case 16: return newGameConfirm ? "Erase saved progress? Press again" : "New game";
    default: return "Quit";
    }
}

static int cycle(int v, int n, int dir) { return (v + n + dir) % n; }

void Game::pauseActivate(int i, int dir) {
#ifndef __ANDROID__
    if (menuPage == 6) {
        if (i >= 8) { if (dir > 0) openMenuPage(1); return; }
        if (i == 0) g_settings.antiAliasing = cycle(resolvedAA(mobileDevice), 6, dir);
        else if (i == 1) g_settings.sharpness = std::clamp(g_settings.sharpness + dir, 0, 10);
        else g_settings.lighting.step(i - 2, dir, rayTracingReady);
        renderer->applyQuality(qualityFromSettings(mobileDevice));
        g_settings.save();
        return;
    }
#endif
    if (menuPage == 1) {
        switch (i) {
        case 0: if (!mobileDevice) { if (dir > 0) openMenuPage(6); return; }
            g_settings.antiAliasing = cycle(resolvedAA(mobileDevice), 5, dir); break;
        case 1: // phones and tablets have one step below 50%: automatic
            if (autoScales(mobileDevice)) g_settings.renderScale = std::clamp(g_settings.renderScale + dir, -1, N_SCALES - 1);
            else g_settings.renderScale = std::clamp(resolvedScale(mobileDevice) + dir, 0, N_SCALES - 1);
            break;
        case 2: g_settings.shadows = cycle(resolvedShadows(mobileDevice), 5, dir); break;
        case 3: g_settings.viewDistance = cycle(resolvedView(mobileDevice), 4, dir); break;
        case 4: g_settings.fovOffset = std::clamp(g_settings.fovOffset + dir * 5, -10, 25); break;
        case 5: g_settings.bloom = !g_settings.bloom; break;
        case 6: g_settings.vignette = !g_settings.vignette; break;
        case 7: if (renderer->context()->hdrOffered) g_settings.hdr = renderer->context()->wantHdr ? 0 : 1; break;
        case 8: {
            static const int P[] = {0, 400, 600, 800, 1000, 1300, 1600, 2000, 3000, 4000}; int k = 0;
            for (int j = 0; j < 10; j++) if (P[j] <= g_settings.hdrPeak) k = j;
            g_settings.hdrPeak = P[std::clamp(k + dir, 0, 9)]; break;
        }
        case 9: g_settings.hdrPaper = std::clamp(g_settings.hdrPaper + dir * 20, 100, 400); break;
        case 10: g_settings.streets = g_settings.streets == 0 ? -1 : 0; break;
        case 11: g_settings.carCamera = cycle(std::clamp(g_settings.carCamera, 0, 2), 3, dir); break;
        case 12: g_settings.busy = cycle(std::clamp(g_settings.busy, 0, 3), 4, dir); break;
        case 13: { // back to this device's defaults
            if (dir <= 0) return;
            Settings d;
            g_settings.antiAliasing = d.antiAliasing; g_settings.sharpness = d.sharpness;
#ifndef __ANDROID__
            g_settings.suitLighting();
#endif
            g_settings.renderScale = d.renderScale; g_settings.shadows = d.shadows;
            g_settings.viewDistance = d.viewDistance; g_settings.fovOffset = d.fovOffset; g_settings.bloom = d.bloom; g_settings.vignette = d.vignette;
            g_settings.streets = d.streets; g_settings.busy = d.busy; g_settings.hdr = d.hdr; g_settings.hdrPeak = d.hdrPeak; g_settings.hdrPaper = d.hdrPaper;
            break;
        }
        default: if (dir > 0) openMenuPage(0); return;
        }
        renderer->applyQuality(qualityFromSettings(mobileDevice));
        g_settings.save();
        return;
    }
    if (menuPage == 5) { if (dir < 0) return; paused = false; menuPage = 0; if (i < 2) retryJob(i == 0); return; }
    if (menuPage == 4) {
        if (i == 6) { openMenuPage(0); return; }
        if (i == 5) { if (audioOk) audio.testSpeakers(); return; }
        if (i == 4) { g_settings.hrtf = (g_settings.hrtf + (dir < 0 ? 2 : 1)) % 3; if (audioOk) audio.setHrtf(g_settings.hrtf); }
        else if (i == 3) g_settings.radioEnabled = !g_settings.radioEnabled;
        else g_settings.levels.set(i, g_settings.levels.slider(i) + 5*dir);
        g_settings.save();
        return;
    }
    if (menuPage >= 2) {
        if (dir <= 0) { newGameConfirm = 0; return; }
        const int slot = menuPage == 2 ? i + 1 : i;
        if (slot >= SAVE_SLOTS) { openMenuPage(0); return; }
        if (menuPage == 2) {
            if (!whySaveNot().empty()) return;
            if (slotUsed[slot] && !newGameConfirm) { newGameConfirm = 1; return; }
            newGameConfirm = 0;
            const bool ok = saveProgress(slot);
            if (!ok) { slotText[slot] = "Could not write the save"; return; }
            openMenuPage(0); paused = false; showToast("Game saved", 2.5f);
        } else {
            if (!slotUsed[slot]) return;
            if (!newGameConfirm) { newGameConfirm = 1; return; }
            newGameConfirm = 0; openMenuPage(0); paused = false; loadGame(slot);
        }
        return;
    }
    switch (i) {
    case 0: if (dir > 0) paused = false; return;
    case 1: if (dir > 0) openMenuPage(2); return;
    case 2: if (dir > 0) openMenuPage(3); return;
    case 3: if (dir > 0) openMenuPage(1); return;
    case 4: if (dir > 0) openMenuPage(4); return;
    case 5: g_settings.perfOverlay = (g_settings.perfOverlay + 3 + dir) % 3; break;
    case 6: g_settings.vsync = !g_settings.vsync; break;
    case 7: g_settings.pacing = !g_settings.pacing; break;
    case 8: {
        int n = (int)(sizeof(FPS_LIMITS) / sizeof(int)), k = 0;
        for (int j = 0; j < n; j++) if (FPS_LIMITS[j] == g_settings.fpsLimit) k = j;
        g_settings.fpsLimit = FPS_LIMITS[(k + n + dir) % n];
        break;
    }
    case 9: {
        int n = (int)WeatherMode::Count;
        vec3 pp = current ? current->position() : player.position();
        weather.setMode((WeatherMode)(((int)weather.mode() + n + dir) % n), vec2(pp.x, pp.z));
        return; // a testing switch, not saved
    }
    case 10: g_settings.aimAssist = cycle(std::clamp(g_settings.aimAssist, 0, 2), 3, dir); break;
    case 11: g_settings.fuel = !g_settings.fuel; break;
    case 12: g_settings.esc = cycle(std::clamp(g_settings.esc, 0, 2), 3, dir); break;
    case 13: g_settings.cineBars = !g_settings.cineBars; break;
    case 14: g_settings.minimap = cycle(std::clamp(g_settings.minimap, 0, 2), 3, dir); break;
    case 15: if (dir > 0) { paused = false; input->devPressed = true; } return;
    case 16:
        if (dir <= 0) { newGameConfirm = 0; return; }
        if (!newGameConfirm) { newGameConfirm = 1; return; }
        newGameConfirm = 0; newGame(); paused = false; return;
    default: if (dir > 0) wantsQuit = true; return;
    }
    g_settings.save();
}

void Game::openMenuPage(int page) {
    newGameConfirm = 0;
    menuIndex = page ? 0 : menuPage == 6 ? 3 : menuPage == 2 ? 1 : menuPage == 3 ? 2 : menuPage == 4 ? 4 : 3;
    menuPage = page;
    if (page == 2 || page == 3) readSlots();
}

void Game::drawPause() {
    vec2 sc = ui::screen();
    float s = ui::scale();
    ui::rect(0, 0, sc.x, sc.y, vec4(0.02f, 0.0f, 0.05f, 0.65f));
    ui::text(sc.x * 0.5f, sc.y * 0.14f, menuPage == 1 ? "GRAPHICS" : menuPage == 6 ? "SMOOTHING AND LIGHT" : menuPage == 2 ? "SAVE GAME" : menuPage == 3 ? "LOAD GAME" : menuPage == 4 ? "AUDIO" : menuPage == 5 ? "JOB FAILED" : "PAUSED", 64 * s, vec4(1, 0.35f, 0.65f, 1), 1);
    int n = pageItems();
    for (int i = 0; i < n; i++) {
        float y = sc.y * menuTop() + i * menuStep() * s;
        bool sel = i == menuIndex;
        std::string t = pauseItemText(i);
        float half = std::max(300.f * s, ui::textWidth(t.c_str(), 28 * s) * 0.5f + 24 * s);
        if (sel) ui::rect(sc.x * 0.5f - half, y - 11 * s, half * 2, (menuStep() - 4) * s, vec4(1, 0.3f, 0.6f, 0.35f));
        if ((menuPage == 4 && i < 3) || (menuPage == 6 && i == 1 && resolvedAA(mobileDevice) == 5)) {
            float left = sc.x*0.5f-300*s, bar = y+(menuPage == 6 ? 36 : 43)*s;
            float fill = 6*s*(menuPage == 6 ? g_settings.sharpness*10 : g_settings.levels.slider(i));
            ui::rect(left,bar,600*s,7*s,vec4(0.24f,0.26f,0.32f,1));
            if (fill > 0) ui::rect(left,bar,fill,7*s,vec4(1,0.32f,0.61f,1));
            ui::circle(left+fill,bar+3.5f*s,9*s,vec4(1));
        }
        if (isSetting(i)) // buttons for fingers and the mouse; the whole left / right half of the row works too
            for (float side : {-1.f, 1.f}) {
                float bx = sc.x * 0.5f + side * 500 * s, by = y + 14 * s;
                ui::rect(bx - 44 * s, by - (menuStep() * 0.5f - 3) * s, 88 * s, (menuStep() - 6) * s, vec4(1, 0.35f, 0.65f, sel ? 0.55f : 0.28f));
                ui::rect(bx - 13 * s, by - 2.5f * s, 26 * s, 5 * s, vec4(1));
                if (side > 0) ui::rect(bx - 2.5f * s, by - 13 * s, 5 * s, 26 * s, vec4(1));
            }
        ui::text(sc.x * 0.5f, y, t.c_str(), 28 * s, sel ? vec4(1, 1, 1, 1) : vec4(0.8f, 0.8f, 0.85f, 1), 1);
    }
    if (menuPage == 4) ui::text(sc.x*0.5f, sc.y*0.79f, audio.radioStatus(), 24*s, vec4(0.55f,0.95f,0.88f,1),1);
    const char* hint = menuPage == 5 ? "The checkpoint puts you in a car close to the job."
                     : menuPage == 4 && menuIndex == 4 ? "Auto lets Windows or the headset decide. On: for headphones it does not recognize. Off: for speakers."
                     : menuPage == 4 && menuIndex == 5 ? "A chime from the left, the right, in front, behind and above."
                     : menuPage == 4 ? "Tap a slider or use left/right. Radio plays WAV, MP3 and FLAC in the Radio folder."
                     : menuPage == 1 && menuIndex >= 7 && menuIndex <= 9 ? (renderer->context()->hdrOffered ? "HDR makes lamps, neon and the sun brighter than white. Peak: what your screen can reach. White level: menus and daylight."
                                                                             : "HDR needs a screen that offers it. On Windows, switch on HDR in the display settings first.")
                     : menuPage == 2 ? (whySaveNot().empty() ? "Where you are, the car, your money and gear, garage and jobs done." : "")
                     : menuPage == 3 ? "The game also saves by itself every minute, after jobs and when you leave."
                     : menuPage == 6 ? (menuIndex == 0 ? "TAA builds each picture on the ones before it: the smoothest edges, and no crawling detail." : menuIndex == 1 ? "Brings back fine detail after TAA. Turn it down if edges look outlined." : "Real reflections and light need TAA, FXAA or no anti-aliasing. Each one costs frame rate: try them one at a time.")
                     : menuPage == 1 ? "The buttons (or left/right) change a setting. It applies at once and is saved."
                                     : "The buttons (or left/right) change a setting. Settings are saved automatically.";
    if (menuPage == 2) if (std::string no = whySaveNot(); !no.empty()) ui::text(sc.x * 0.5f, sc.y * 0.72f, no.c_str(), 26 * s, vec4(1, 0.75f, 0.4f, 1), 1);
    ui::text(sc.x * 0.5f, sc.y * 0.9f, hint, 18 * s, vec4(0.7f, 0.7f, 0.8f, 0.8f), 1);
}

// Frame-time graph: one bar per frame for the last 240 frames, split into CPU work (pink),
// waiting for the GPU/display (blue) and the rest of the frame interval (grey).
// The same figures everywhere: what a phone shows and what a desktop shows can be put side by side.
void Game::drawPerfOverlay(float x, float y) {
    const float s = ui::scale(), size = 15 * s, line = 21 * s; const vec4 col(1, 1, 0.6f, 0.9f);
    int steps = 0; float avg = 0, worst = 0, cpu = 0, sim = 0, phys = 0, draw = 0, wait = 0, present = 0;
    for (auto& p : profHistory) {
        avg += p.frame; worst = std::max(worst, p.frame); cpu += p.events + p.update + p.physics + p.stream + p.render;
        sim += p.update; phys += p.physics; steps += p.physSteps; draw += p.render; wait += p.wait; present += p.present;
    }
    const float n = 1.f / 240.f; const FrameProfile& gp = gpuShown; const VkExtent2D full = renderer->screenSize(); const float rs = renderer->currentScale();
    char t[5][160];
    lastDraws = renderer->drawCalls;
    snprintf(t[0], sizeof t[0], "%.0f FPS   %d draws   %.1fM tris   %dx%d (%d%%)", fps, renderer->drawCalls, renderer->trianglesDrawn / 1e6, (int)(full.width * rs), (int)(full.height * rs), (int)std::lround(rs * 100));
    snprintf(t[1], sizeof t[1], "frame %.1f ms, worst %.1f", avg * n, worst);
    if (g_heat >= 0) snprintf(t[1] + strlen(t[1]), sizeof t[1] - strlen(t[1]), "   heat %d%%", (int)std::lround(g_heat * 100));
    snprintf(t[2], sizeof t[2], "CPU %.1f ms: sim %.1f, draw %.1f   physics %.2f ms a step, %.0f a second", cpu * n, sim * n, draw * n, steps ? phys / steps : 0.f, avg > 1.f ? steps * 1000.f / avg : 0.f); // fewer steps than pictures: shared out over the pictures it rounded to nothing
    snprintf(t[3], sizeof t[3], "GPU %.1f ms: shadows %.1f (%s), world %.1f, finish %.1f", gp.gpu, gp.gpuShadow, SHADOW_NAMES[resolvedShadows(mobileDevice)], gp.gpuWorld, gp.gpuPost);
    if (gp.gpuRich > 0.005f) snprintf(t[3] + strlen(t[3]), sizeof t[3] - strlen(t[3]), ", light and reflections %.1f", gp.gpuRich);
    snprintf(t[4], sizeof t[4], "wait %.1f, present %.1f", wait * n, present * n);
    if (traffic.autoDrive.active) { const DriverAI& d = traffic.gpsDriver; snprintf(t[4] + strlen(t[4]), sizeof t[4] - strlen(t[4]), d.stopped_seconds > 0 ? "   Auto Drive: %s, %.0f s" : "   Auto Drive: %s", d.stopped_seconds > 0 ? traffic_debug::code(d.stop_reason, d.wantLane >= 0) : "DRIVING", d.stopped_seconds); }
    float w = 0; for (auto& l : t) w = std::max(w, ui::textWidth(l, size));
    ui::rect(x - 8 * s, y - 6 * s, w + 16 * s, 5 * line + 8 * s, vec4(0, 0, 0, 0.42f));
    for (int i = 0; i < 5; i++) ui::text(x, y + i * line, t[i], size, col);
    if (g_settings.perfOverlay > 1) drawPerfGraph(x - 8 * s, y + 5 * line + 8 * s, std::max(w + 16 * s, 420 * s), 90 * s);
}

void Game::drawPerfGraph(float x, float y, float w, float h) {
    float s = ui::scale();
    const float scaleMs = 20.f; // full height = 20 ms
    ui::rect(x, y, w, h, vec4(0, 0, 0, 0.45f));
    float bw = w / 240.f;
    for (int i = 0; i < 240; i++) {
        const FrameProfile& p = profHistory[(profHead + i) % 240];
        float cpu = p.events + p.update + p.physics + p.stream + p.render;
        float waitT = p.wait + p.present;
        float total = std::max(p.frame, cpu + waitT);
        float bx = x + i * bw;
        auto seg = [&](float from, float len, vec4 c) {
            float y0 = y + h - std::min(from + len, scaleMs) / scaleMs * h;
            float y1 = y + h - std::min(from, scaleMs) / scaleMs * h;
            if (y1 > y0) ui::rect(bx, y0, std::max(bw, 1.f), y1 - y0, c);
        };
        seg(0, cpu, vec4(1, 0.35f, 0.7f, 0.95f));
        seg(cpu, waitT, vec4(0.3f, 0.6f, 1, 0.85f));
        seg(cpu + waitT, total - cpu - waitT, vec4(0.75f, 0.75f, 0.75f, 0.6f));
    }
    // reference lines at 60 / 144 / 240 Hz
    for (float ms : {16.67f, 6.94f, 4.17f}) {
        float ly = y + h - ms / scaleMs * h;
        ui::rect(x, ly, w, 1.f, vec4(1, 1, 0.6f, 0.35f));
    }
}

void Game::shutdown() {
    grenades.clear();incendiaries.clear();
    std::destroy_at(&airport); std::construct_at(&airport); // parts of it cannot be assigned
    flight={};
    saveProgress();
    audio.shutdown();
    ragdolls.clear();
    vehicles.clear();
    current = nullptr;
    player.shutdown();
    effects.destroy(*renderer);
    shutdownHumans(*renderer);
    vehicleLib.destroy(*renderer);
    for (auto* m : ownMeshes) renderer->destroyMesh(m); ownMeshes.clear();
    shutdownAir();
    for (auto*& m : softMesh) { renderer->destroyMesh(m); m = nullptr; } renderer->destroyMesh(gymLook.bag); gymLook.bag = nullptr; renderer->destroyMesh(cube); renderer->destroyMesh(helmetMesh); for (auto*& m : pumpMesh) { renderer->destroyMesh(m); m = nullptr; }
    world.destroy(*renderer);
    physics.shutdown();
}

#include "airport/runtime.inl"
