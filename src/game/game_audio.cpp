// What the player hears: gathers the world around the camera for the mixer and turns events into sounds.
#include "game/game.h"
#include "game/district_life.h"

// The physics gives every engine the same slow idle and a rev limit picked for the gearing. What is heard turns over the
// range such an engine really has: a heavy diesel is all done where a sports car is getting going.
static float engineSpeed(const Vehicle& v) {
    const EngineVoice& e = ENGINE_VOICES[v.def.engine];
    float r = v.engineRevs(); if (r < 50.f || !v.def.combustion || (v.def.hybrid && !v.burning())) return 0; // on the motor alone there is no exhaust to hear
    if (v.def.ecvt) r = lerpf(1250.f, v.def.maxRpm * 0.86f, std::pow(saturate(v.throttleAmount()), 1.3f)) * lerpf(0.8f, 1.f, saturate(v.speed() / 22.f)); // no gears: it turns as hard as it is asked to, whatever the speed
    return e.idle + clampf((r - 900.f) / (v.def.maxRpm - 900.f), 0.f, 1.02f) * (e.redline - e.idle);
}

// What the tyres roll on, by GPT's table of surfaces.
Surface Game::surfaceUnder(const Vehicle& v, float wet) const {
    const vec3 p = v.position(); const District d = world.data.districtAt(p.x, p.z);
    if (v.offRoad) { for (auto& e : world.data.edges) if (e.type == RoadType::Dirt) { const vec2 a = world.data.nodes[e.a].pos, n = world.data.nodes[e.b].pos - a, q = vec2(p.x, p.z) - a; const float t = saturate(glm::dot(q, n) / std::max(glm::dot(n, n), 1.f)); if (glm::length(q - n * t) < e.width * 0.5f + 1.f) return SURF_GRAVEL; } return SURF_SAND; }
    const float y = world.data.heightAt(p.x, p.z); const bool deck = p.y - y > 3.f || tunnelDeep > 0.3f; // bridges, the tunnel and the airport are poured, streets are rolled
    return wet > 0.35f && tunnelDeep < 0.2f ? SURF_WET : deck || (d == District::Port && p.z < -500) ? SURF_CONCRETE : SURF_ASPHALT;
}
// What stands between the ear and something: a ray, and what houses are made of there.
Barrier Game::wallBetween(vec3 ear, vec3 p) {
    const int in = interiorAt(ear), there = interiorAt(p); if (in >= 0 && in == there) return WALL_NONE; if (in >= 0 || there >= 0) { const auto& l = world.data.landmarks[in >= 0 ? in : there]; return (in >= 0 ? p : ear).z > l.inMx.y - 0.5f ? WALL_GLASS : WALL_DRYWALL; } // shops are glass to the street
    const vec3 d = p - ear; const float l = glm::length(d); if (l < 3.f) return WALL_NONE; const RayHit h = physics.castRay(ear, d / l, l - 1.6f, true); if (!h.hit) return WALL_NONE; if (p.y < ear.y - 2.f && h.point.y < ear.y && std::fabs(h.point.y - world.data.heightAt(h.point.x, h.point.z)) < 0.4f) return WALL_NONE; // a rise in the ground, not a wall
    switch (world.data.districtAt(h.point.x, h.point.z)) { case District::Downtown: case District::Meridian: case District::Port: case District::Industrial: return WALL_CONCRETE; case District::Residential: case District::Glades: case District::Keys: case District::Islet: return WALL_WOOD; default: return WALL_BRICK; }
}

void Game::later(float delay, Sfx s, vec3 pos, float vol, float pitch) {
    if (audioOk && pendingSounds.size() < 32) pendingSounds.push_back({delay, s, pos, vol, pitch});
}

void Game::shotSound(int kind, vec3 at) {
    if (!audioOk) return;
    const Sfx k[] = {Sfx::Punch, Sfx::Pistol, Sfx::Smg, Sfx::Shotgun, Sfx::Rifle, Sfx::Click};
    audio.play(k[std::min(std::max(kind, 0), 5)], at);
}

// Someone else's bullet: a crack and a hiss if it goes past close to the ear.
void Game::bulletPass(vec3 from, vec3 to) {
    if (!audioOk) return;
    vec3 ear(cam.pos), d = to - from;
    float t = glm::dot(ear - from, d) / std::max(glm::dot(d, d), 1e-3f);
    if (t < 0.05f || t > 1.f) return;
    vec3 closest = from + d * t;
    float miss = glm::length(closest - ear);
    if (miss < 5.f) audio.play(Sfx::Whiz, closest, 1.f - miss / 6.f);
}

void Game::bulletHit(vec3 at, vec3 normal, bool metal) {
    effects.impact(at, normal, metal);
    if (audioOk) audio.play(metal ? Sfx::HitMetal : Sfx::HitStone, at);
}

void Game::updateAudio(float dt) {
    updateDispatch(dt); // it can be read without any sound
    if (!audioOk) return;
    const Actions& a = input->a;
    if (const char* status = audio.updateRadio(current && !current->wrecked, a.radioPressed, radioCar != 0))
        showToast(status, 2.5f);
    vec3 ear(cam.pos), fwd = cam.forward, pp = current ? current->position() : player.position();
    vec3 right = glm::cross(fwd, vec3(0, 1, 0));
    right = glm::length(right) > 1e-3f ? glm::normalize(right) : vec3(1, 0, 0);

    for (size_t i = 0; i < pendingSounds.size();) {
        auto& p = pendingSounds[i];
        if ((p.t -= dt) > 0) { i++; continue; }
        audio.play(p.s, p.pos, p.vol, p.pitch);
        pendingSounds[i] = pendingSounds.back(); pendingSounds.pop_back();
    }

    AudioScene s;
    s.ear = ear; s.right = right; s.forward = fwd; s.indoors = indoors; s.tunnel = tunnelDeep;
    // the radio of the car one has just got out of plays on behind its doors, until one is far off, it is wrecked or somebody takes it
    if (current && !flight.active) radioCar = current->wrecked ? 0 : current->bodyId().GetIndexAndSequenceNumber();
    if (!current && radioCar) { const Vehicle* from = nullptr; for (auto& e : vehicles) if (e.v->bodyId().GetIndexAndSequenceNumber() == radioCar && !e.v->wrecked && !(e.ai && e.ai->enabled)) from = e.v.get();
        if (from && glm::length(from->position() - ear) < 45.f) { s.radioOut = 1; s.radioPos = from->position() + from->rotation() * vec3(0.7f, 0.5f, 0.3f); s.radioVel = from->velocity(); } else { radioCar = 0; s.radioOut = 0; } }
    s.vel = current ? current->velocity() : player.velocity;
    bool inCar = current && firstPerson;
    s.muffle = inCar ? 0.8f : indoors ? 0.7f : 0.f;
    s.airSpeed = current ? current->speed() * (inCar ? 0.8f : 1.f) : 0.f;
    s.horn = current && a.horn;
    if (current) s.hornPitch = ENGINE_VOICES[current->def.engine].horn;
    s.rain = weather.localRain;
    s.wind = weather.windStrength;

    // ---- walls around: one ray a frame, so the echo of a street, an alley or a field is roughly right
    {
        int k = echoRay++ & 7;
        if (const int o = echoRay % 5; true) { // five more go up, one a frame: a bridge deck, an arcade, a tunnel
            static const vec3 UP[5] = {{0, 1, 0}, {0.5f, 0.8f, 0}, {-0.5f, 0.8f, 0}, {0, 0.8f, 0.5f}, {0, 0.8f, -0.5f}}; const RayHit h = physics.castRay(ear, glm::normalize(UP[o]), 22.f, true); overhead[o] = h.hit ? 1.f - h.fraction * 0.6f : 0.f;
            float sum = 0; for (float q : overhead) sum += q; s.overhead = sum / 5.f; }
        float ang = k * PI / 4 + 0.2f;
        RayHit h = physics.castRay(ear, glm::normalize(vec3(std::cos(ang), 0.12f, std::sin(ang))), 70.f, true);
        echoDist[k] = h.hit ? std::max(2.f, h.fraction * 70.f) : 0.f;
        float hits = 0, sum = 0;
        for (float d : echoDist) if (d > 0) { hits += saturate(1.6f - d / 50.f); sum += d; }
        int n = 0; for (float d : echoDist) n += d > 0;
        s.enclosure = indoors ? 0.55f : saturate(hits / 6.f);
        s.roomSize = indoors ? 5.f : n ? sum / n : 60.f;
        if (tunnelDeep > 0) { // a long hard pipe: loud, close echoes and a tail that goes on
            const float k = saturate(tunnelDeep * 1.6f);
            s.enclosure = lerpf(s.enclosure, 1.f, k); s.roomSize = lerpf(s.roomSize, 34.f, k);
            s.wind *= 1.f - 0.8f * k; s.rain *= 1.f - k; s.airSpeed *= 1.f - 0.42f * k; // what is heard in there is the car and its echo, not a storm
        }
    }

    // ---- which of GPT's rooms this is (data/acoustics.json)
    if (const int room = interiorAt(ear); room >= 0) { const LandmarkType t = world.data.landmarks[room].type; s.zone = t == LandmarkType::Bar || t == LandmarkType::Nightclub || t == LandmarkType::Diner ? ZONE_BAR : t == LandmarkType::Bank || t == LandmarkType::Hospital || t == LandmarkType::Police ? ZONE_BANK : t == LandmarkType::Garage || t == LandmarkType::CarDealer ? ZONE_HANGAR : ZONE_MART; }
    else if (tunnelDeep > 0.15f) s.zone = ZONE_TUNNEL;
    else if (s.overhead > 0.72f) s.zone = world.data.districtAt(ear.x, ear.z) == District::Port && ear.y < 12.f && s.enclosure > 0.45f ? ZONE_HANGAR : ZONE_OVERPASS; // a roof over the whole sky: a hangar out at the airport, else a bridge
    // ---- the city, the marsh and the sea
    District d = world.data.districtAt(pp.x, pp.z);
    float bed = d == District::Downtown || d == District::Midtown || d == District::Meridian ? 1.f : d == District::Glades || d == District::Rock || d == District::Keys || d == District::Islet ? 0.08f : 0.45f;
    float quiet = hour < 5.f || hour > 23.f ? 0.55f : 1.f;
    s.city = bed * quiet;
    const auto area = district_life::area(d,pp.x,pp.z);
    const float night = district_life::nightlife(hour);
    s.swamp = 0.f;
    if (area == district_life::Area::Marsh) {
        s.city = .08f*quiet;
        s.swamp = .56f + .44f*night;
    } else if (area == district_life::Area::Suburb) {
        s.city = .29f*quiet;
        s.swamp = .11f*night;
    } else if (area == district_life::Area::Island) {
        s.city = .41f + .34f*night;
    }
    s.city *= 1.f - .92f*tunnelDeep;
    s.swamp *= 1.f - .92f*tunnelDeep;
    float shore = 1e9f;
    for (int k = 0; k < 8; k++) {
        float ang = k * PI / 4;
        for (float r = 0; r < 120 && r < shore; r += 20)
            if (world.data.heightAt(pp.x + std::cos(ang) * r, pp.z + std::sin(ang) * r) < 0) shore = std::min(shore, r);
    }
    float surf = 1.f - saturate(shore / 120.f);
    if (area == district_life::Area::Island) surf = std::min(1.f,surf*1.2f);
    surf *= 1.f - .92f*tunnelDeep;
    waveTimer -= dt;
    if (surf > 0.03f && waveTimer <= 0) { // each wave is its own recording, so the sea never loops
        audio.playUI(Sfx::Wave, surf * (s.muffle > 0 ? 0.4f : 1.f) * aiRng.range(0.7f, 1.1f), aiRng.range(0.85f, 1.05f), aiRng.range(-0.7f, 0.7f));
        waveTimer = aiRng.range(1.3f, 2.6f);
    }

    // ---- running cars: the player's, then the nearest others
    auto fill = [&](CarSound& c, const Vehicle& v) {
        c.key = (uint64_t)(uintptr_t)&v;
        c.pos = v.position(); c.vel = v.velocity();
        c.rpm = engineSpeed(v); c.load = v.shifting() ? 0.1f : v.throttleAmount(); // off the gas between gears
        c.speed = v.speed(); if (v.def.motor > 0) c.motor = saturate(std::max(v.throttleAmount(), v.regen() * 0.55f));
        c.slip = v.speed() > 1.5f || v.throttleAmount() > 0.6f ? saturate(v.tireSlip()) : 0.f;
        c.brake = v.brakeWork();
        c.wet = saturate(weather.wetnessAt(vec2(c.pos.x, c.pos.z)));
        c.kind = (EngineKind)v.def.engine; c.offRoad = v.offRoad; c.scrape = v.scraping; c.surface = surfaceUnder(v, c.wet);
    };
    engineDelay = std::max(0.f, engineDelay - dt); passTimer = std::max(0.f, passTimer - dt);
    static const bool trace = getenv("BK_ENGINE_TRACE") != nullptr; // debug: what the player's car sounds like, twice a second
    if (static float next = 0; trace && current && (next -= dt) <= 0) {
        next = 0.5f;
        LOGI("engine %s: %s %.0f rpm, gear %d, %.0f mph (drift %.2f stability %.2f anti-lock %.2f)", current->def.id.c_str(), ENGINE_NAMES[current->def.engine], engineSpeed(*current), current->gear(), current->speed() * 2.237f, current->showDrift.peak, current->showEsc.peak, current->showAbs.peak);
    }
    if (current && !current->wrecked && !flight.active) { fill(s.cars[0], *current); s.cars[0].engineOn = engineDelay <= 0 || a.throttle > 0.2f; }
    std::vector<std::pair<float, Vehicle*>> nearby;
    for (auto& e : vehicles) {
        if (e.v.get() == current || e.v->wrecked) continue;
        bool running = (e.ai && e.ai->enabled) || (e.police && e.v->occupied) || e.v->speed() > 3.f;
        float dist = glm::length(e.v->position() - ear);
        if (running && dist < 110.f) nearby.push_back({dist, e.v.get()});
        if (inTunnel && dist < 8.f && passTimer <= 0) { // the slap of air as something goes by between the walls
            const vec3 to = e.v->position() - ear, rel = e.v->velocity() - s.vel; const float v = glm::length(rel), now = glm::dot(to, rel);
            if (v > 9.f && now < 0 && now + v * v * 0.12f > 0) { audio.playUI(Sfx::Wave, saturate((v - 9.f) / 40.f) * (1.f - dist / 10.f) * (inCar ? 0.13f : 0.24f), 1.7f, clampf(glm::dot(to, right) / 6.f, -0.8f, 0.8f)); passTimer = 0.35f; }
        }
    }
    std::sort(nearby.begin(), nearby.end(), [](auto& x, auto& y) { return x.first < y.first; });
    if (nearby.size() > AUDIO_CARS - 1) nearby.resize(AUDIO_CARS - 1);
    // a car keeps the slot it already has, so voices don't jump about
    uint64_t used[AUDIO_CARS]{};
    for (int pass = 0; pass < 2; pass++)
        for (auto& [dist, v] : nearby) {
            uint64_t key = (uint64_t)(uintptr_t)v;
            int slot = 0;
            for (int i = 1; i < AUDIO_CARS; i++) if (used[i] == key) slot = -1;
            if (slot < 0) continue;
            for (int i = 1; i < AUDIO_CARS && !slot; i++) if (pass == 0 ? carSlots[i] == key : used[i] == 0) slot = i;
            if (slot > 0) { used[slot] = key; fill(s.cars[slot], *v); }
        }
    std::copy(used, used + AUDIO_CARS, carSlots);

    // ---- sirens and the helicopter
    s.sirenDuck = policeRadio.playing() ? 0.56f : 1.f; // 5 dB
    if (wantedStars > 0) {
        std::vector<std::pair<float, Vehicle*>> cops;
        for (auto& u : units) if (u.car && !u.car->wrecked && u.mode == PoliceUnit::Chase) {
            float dist = glm::length(u.car->position() - ear);
            if (dist < 450.f) cops.push_back({dist, u.car});
        }
        std::sort(cops.begin(), cops.end(), [](auto& x, auto& y) { return x.first < y.first; });
        for (size_t i = 0; i < cops.size() && i < AUDIO_SIRENS; i++) s.sirens[i] = {(uint64_t)(uintptr_t)cops[i].second, cops[i].second->position(), cops[i].second->velocity(), cops[i].first < 45.f};
    }
    else if (stop.phase == 1 && stop.car && std::fmod(stop.timer, 7.f) < 2.2f) // a burst now and then: pull over
        s.sirens[0] = {(uint64_t)(uintptr_t)stop.car, stop.car->position(), stop.car->velocity(), true};
    else if (event.kind == StreetEvent::Chase || (event.kind == StreetEvent::Stop && event.stage == 1)) // after somebody else
        for (auto& u : units) if (u.car && u.car == event.other && !u.car->wrecked) s.sirens[0] = {(uint64_t)(uintptr_t)u.car, u.car->position(), u.car->velocity(), glm::length(u.car->position() - ear) < 45.f};
    { float best = 900.f; for (size_t i = 0; i < air.planes.size(); i++) { auto& p = air.planes[i]; if (const float d = glm::length(p.pos - ear); d < best && p.power > 0.05f) { best = d; s.planePos = p.pos; s.planeVel = p.rot * vec3(0, 0, p.speed); s.plane = p.power; s.planeKey = (int)i + 1; } } }
    for (size_t i = 0; i < air.fleet.size(); i++) { const Vehicle& v = *air.fleet[i].v; if (v.air.power < .02f && &v != current) continue; const float d = glm::length(v.position() - ear); if (&v != current && (d > 900.f || (s.plane > 0 && d > glm::length(s.planePos - ear)))) continue;
        s.planePos = v.position() + v.rotation() * vec3(0, 0, v.def.plane == 3 ? -3.f : 3.f); s.planeVel = v.velocity(); s.plane = std::max(.14f, v.air.power) * (&v == current && firstPerson ? .8f : 1.f); s.planeKey = 100 + (int)i; s.planeJet = v.def.plane == 3; if (&v == current) break; }
    s.heli = heli.active; s.heliPos = heli.pos;
    { // who is behind a house: two rays a frame, one after the other, and none for traffic far off
        static std::map<uint64_t, std::pair<Barrier, int>> known; static int frame = 0, turn = 0; frame++; struct Ask { uint64_t key; vec3 at; Barrier* to; }; std::vector<Ask> ask; for (int i = 1; i < AUDIO_CARS; i++) if (s.cars[i].key && glm::length(s.cars[i].pos - ear) < 75.f) ask.push_back({s.cars[i].key, s.cars[i].pos + vec3(0, 0.6f, 0), &s.cars[i].wall}); for (auto& c : s.sirens) if (c.key) ask.push_back({c.key ^ 1, c.pos + vec3(0, 1.4f, 0), &c.wall}); if (s.heli) ask.push_back({3, s.heliPos, &s.heliWall});
        for (int k = 0; k < 2 && !ask.empty(); k++) { const Ask& a = ask[turn++ % ask.size()]; known[a.key] = {wallBetween(ear, a.at), frame}; } for (auto& a : ask) if (auto it = known.find(a.key); it != known.end()) *a.to = it->second.first; if (frame % 600 == 0) std::erase_if(known, [&](auto& q) { return frame - q.second.second > 600; });
        if (!audio.wallTo) audio.wallTo = [this](vec3 p) { return wallBetween(vec3(cam.pos), p); };
    }
    audio.setScene(s);

    // ---- knocks and crashes, anyone's
    for (auto& e : vehicles) {
        Vehicle& v = *e.v;
        e.crashQuiet = std::max(0.f, e.crashQuiet - dt);
        float dv = v.blow * 9.81f / 60.f; // m/s lost in an instant
        if (v.thump > 0.05f && dv < 0.9f && e.crashQuiet <= 0 && glm::length(v.position() - ear) < 60.f) { e.crashQuiet = 0.18f; audio.play(Sfx::Bump, v.position(), 0.18f + 0.45f * v.thump, 0.62f); } // springs taking a kerb or a landing
        if (dv < 0.9f || e.crashQuiet > 0 || glm::length(v.position() - ear) > 250.f) continue;
        e.crashQuiet = 0.22f;
        float deep = 1.06f - 0.14f * saturate(v.def.mass / 3500.f);
        if (dv > 9.f) audio.play(Sfx::Smash, v.position(), 0.65f + 0.5f * saturate((dv - 9.f) / 12.f), deep);
        else if (dv > 3.5f) audio.play(Sfx::Crash, v.position(), 0.5f + 0.6f * saturate((dv - 3.5f) / 6.f), deep);
        else audio.play(Sfx::Bump, v.position(), 0.25f + 0.75f * saturate((dv - 0.9f) / 3.f));
    }

    // ---- feet
    auto stepAt = [&](vec3 at, float speed, float vol) {
        audio.play(world.paved(vec2(at.x, at.z)) || indoors ? Sfx::Step : Sfx::StepSoft, at, vol * (0.55f + 0.75f * saturate(speed / 6.f)), 1.04f - 0.10f * saturate(speed / 7.f));
    };
    if (!current && player.pose.speed > 0.5f && player.grounded()) {
        int step = player.pose.mo.k > 0.5f ? player.pose.mo.strikes : (int)(player.pose.phase / PI);
        if (step != lastStep) { lastStep = step; stepAt(player.position(), player.pose.speed, 1.f); }
    }
    for (auto& p : peds.peds) {
        if (p.state == Ped::Dead || p.state == Ped::Down || p.pose.speed < 0.5f || glm::length(p.pos - ear) > 14.f) continue;
        int step = p.pose.mo.k > 0.5f ? p.pose.mo.strikes : (int)(p.pose.phase / PI);
        if (step != p.lastStep) { p.lastStep = step; stepAt(p.pos, p.pose.speed, 0.7f); }
    }
    for (vec3 at : peds.falls) later(0.45f, Sfx::Fall, at, 1.f);
    peds.falls.clear();

    // ---- hands: reloading and the handbrake
    int w = arsenal.current;
    if (arsenal.reloading() && !wasReloading && w != W_FIST && w != W_GRENADE) {
        vec3 at = player.position() + vec3(0, 1.2f, 0);
        if (w == W_SHOTGUN) {
            for (float t = 0.1f; t < arsenal.def().reload - 0.6f; t += 0.45f) later(t, Sfx::ReloadShell, at, 0.9f);
            later(arsenal.def().reload - 0.55f, Sfx::Rack, at);
        } else later(0.05f, w == W_PISTOL ? Sfx::ReloadPistol : Sfx::ReloadMag, at, 1.f, w == W_PISTOL ? 1.15f : 1.f);
    }
    wasReloading = arsenal.reloading();
    bool hb = current && a.handbrake;
    if (hb && !wasHandbrake) audio.play(Sfx::Handbrake, pp, 0.7f);
    wasHandbrake = hb;
}
