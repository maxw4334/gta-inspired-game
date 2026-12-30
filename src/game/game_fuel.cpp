// Petrol: a tank lasts about 25 minutes of ordinary driving, and an empty one still creeps to the next pump. Stop beside a
// pump to fill up or to have the car put right. Settings > Fuel use turns the drain off; the pumps still repair.
#include "game/game.h"
#include "core/settings.h"
#include "render/ui.h"
#include <algorithm>

namespace { constexpr float TANK_SECONDS = 25.f * 60.f, FULL_PRICE = 62.f, FILL_SECONDS = 9.f, REPAIR_SECONDS = 3.2f; }

// placeGasStation puts the four service spots 1.6 m outboard of the dispensers.
static vec3 dispenser(vec3 spot, int i) {
    return spot + vec3(i < 2 ? 1.6f : -1.6f, 1.f, 0);
}

bool Game::pumpOffline(vec3 center) const {
    for (const auto& f : pumpFires)
        if (gameTime < f.until && glm::length(center-f.center)<.1f) return true;
    return false;
}

bool Game::ignitePump(vec3 point, bool blast) {
    bool lit = false;
    for (const auto& l : world.data.landmarks) {
        if (l.type != LandmarkType::GasStation || l.spots.size()<4) continue;
        for (int i=0; i<4; ++i) {
            vec3 c = dispenser(l.spots[l.spots.size()-4+i],i);
            vec3 d = point-c;
            if (blast ? glm::length(d)>4.8f :
                (std::fabs(d.x)>.46f || std::fabs(d.y)>.85f || std::fabs(d.z)>.36f)) continue;
            if (pumpOffline(c)) continue;
            pumpFires.push_back({c,gameTime+(blast ? .36 : .06),gameTime+90.});
            lit = true;
        }
    }
    return lit;
}

bool Game::atPump(vec3 at) const {
    for (auto& l : world.data.landmarks) if (l.type == LandmarkType::GasStation && glm::length(vec2(l.pos.x - at.x, l.pos.z - at.z)) < 60.f)
        for (int i=0; i<4 && l.spots.size()>=4; ++i) {
            vec3 s = l.spots[l.spots.size()-4+i];
            if (glm::length(vec2(s.x-at.x,s.z-at.z)) < 3.4f && !pumpOffline(dispenser(s,i))) return true;
        }
    return false;
}

void Game::updateFuel(float dt) {
    pump.dark = std::max(0.f, pump.dark - dt * 1.6f);
    if (!current || current->wrecked) { pump.busy = 0; return; }
    Vehicle& v = *current; const Actions& a = input->a;
    if (g_settings.fuel && !racing() && !mission.active && v.occupied) {
        const float was = v.fuel, load = 0.22f + 0.95f * v.throttleAmount() * saturate(v.engineRevs() / v.def.maxRpm + 0.25f);
        v.fuel = std::max(0.f, v.fuel - dt / TANK_SECONDS * load * clampf(v.def.mass / 1500.f, 0.8f, 1.6f));
        if (was > 0.12f && v.fuel <= 0.12f) showToast("Low on gas", 3.f);
        if (was > 0.f && v.fuel <= 0.f) showToast("Out of gas. It will creep to a pump", 4.f);
    } else if (!g_settings.fuel) v.fuel = std::max(v.fuel, 0.5f);
    v.dry = g_settings.fuel && v.fuel <= 0.f;
    static const char* script = getenv("BK_PUMP"); const bool test = script; // debug: "fuel,health" puts the car at the nearest pump like that and takes whatever is offered
    if (static bool placed = false; test && !placed && gameTime > 1.0) {
        placed = true; vec3 to(0); float bd = 1e9f, f = 0.2f, h = 700;
        for (auto& l : world.data.landmarks) if (l.type == LandmarkType::GasStation) for (auto& q : l.spots) if (float d = glm::length(q - v.position()); d < bd) { bd = d; to = q; }
        sscanf(script, "%f,%f", &f, &h); v.place(to + vec3(0, 0.6f, 0), 0); v.fuel = f; v.health = h;
    }
    const bool here = v.speed() < 0.7f && wantedStars == 0 && !garage.open && atPump(v.position());
    if (!here || a.throttle > 0.2f) { if (pump.busy == 1 && pump.cost > 0) showToast("Gas: $" + std::to_string(pump.cost), 2.f); pump = {0, 0, 0, 0, pump.dark}; return; }
    if (pump.busy == 1) { // the nozzle is in: paid for as it goes
        const float add = std::min(dt / FILL_SECONDS, 1.f - v.fuel); pump.paid += add * FULL_PRICE;
        while (pump.paid >= 1.f && money > 0) { pump.paid -= 1.f; money--; pump.cost++; }
        if (money > 0) v.fuel = std::min(1.f, v.fuel + add);
        if (v.fuel >= 0.999f || money <= 0) { showToast((money <= 0 ? "That's all your money: $" : "Full tank: $") + std::to_string(pump.cost), 2.5f); if (audioOk) audio.playUI(Sfx::Cash, 0.7f); pump.busy = 0; pump.cost = 0; }
        offer("Stop", nullptr); if (a.choiceA) pump.busy = 0;
        return;
    }
    if (pump.busy == 2) {
        pump.t += dt; pump.dark = std::max(pump.dark, saturate(std::min(pump.t, REPAIR_SECONDS - pump.t) * 2.4f));
        if (!pump.done && pump.t > REPAIR_SECONDS * 0.5f) { pump.done = true; v.repair(); if (v.kept) noteCar(v); hour += 0.5f; if (hour >= 24.f) hour -= 24.f; }
        if (pump.t > REPAIR_SECONDS) { pump = {}; showToast("Good as new", 2.f); if (audioOk) audio.playUI(Sfx::Chime, 0.7f); }
        return;
    }
    const bool hurt = v.health < Vehicle::HEALTH - 25.f || v.damaged() || v.flatTyres, thirsty = g_settings.fuel && v.fuel < 0.97f;
    const int fill = std::max(1, (int)std::ceil((1.f - v.fuel) * FULL_PRICE)), fix = 80 + (int)(clampf(1.f - v.health / Vehicle::HEALTH, 0.f, 1.f) * 95.f) * 10;
    if (!hurt && !thirsty) return;
    char one[40], two[40]; snprintf(one, sizeof one, "Fill up $%d", fill); snprintf(two, sizeof two, "Repair $%d", fix);
    offer(thirsty ? one : nullptr, hurt ? two : nullptr);
    if (thirsty && (a.choiceA || (test && !hurt))) { if (money <= 0) showToast("No money", 1.5f); else { pump = {}; pump.busy = 1; if (audioOk) audio.playUI(Sfx::Click, 0.8f, 0.7f); } }
    else if (hurt && (a.choiceB || test)) { if (money < fix) showToast("Not enough money", 1.5f); else { money -= fix; pump = {}; pump.busy = 2; } }
}

// The tank, under the revs: a thin line that turns amber, then red.
void Game::drawFuel(float x, float y, float w, float s) const {
    if (!g_settings.fuel || !current) return;
    const float f = current->fuel; const vec4 c = f > 0.25f ? vec4(0.85f, 0.9f, 1.f, 0.85f) : f > 0.12f ? vec4(1.f, 0.75f, 0.25f, 0.95f) : vec4(1.f, 0.35f, 0.3f, 0.6f + 0.35f * std::sin((float)gameTime * 5.f));
    ui::rect(x, y, w, 5 * s, vec4(0, 0, 0, 0.4f)); ui::rect(x, y, w * f, 5 * s, c);
    ui::text(x - 8 * s, y - 5 * s, "GAS", 13 * s, vec4(0.8f, 0.9f, 1.f, 0.8f), 2);
}
