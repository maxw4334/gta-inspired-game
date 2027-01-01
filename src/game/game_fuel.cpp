#include "game/neighborhood.h"
// Petrol: a tank lasts about 25 minutes of ordinary driving, and an empty one still creeps to the next pump. Stop beside a
// pump to fill up or to have the car put right. Settings > Fuel use turns the drain off; the pumps still repair.
#include "game/game.h"
#include "core/settings.h"
#include "render/ui.h"
#include "game/car_damage.h"
#include <algorithm>

namespace { constexpr float TANK_SECONDS = 25.f * 60.f, FULL_PRICE = 62.f, FILL_SECONDS = 2.6f, CHARGE_SECONDS = 3.6f, REPAIR_SECONDS = 3.2f; }

bool Game::atPump(vec3 at) const {
    for (auto& l : world.data.landmarks) if (l.type == LandmarkType::GasStation && glm::length(vec2(l.pos.x - at.x, l.pos.z - at.z)) < 60.f)
        for (auto& s : l.spots) if (glm::length(vec2(s.x - at.x, s.z - at.z)) < 3.4f) { bool gone = false; for (auto& g : gasPumps) gone |= g.blown && glm::length(vec2(g.at.x - s.x, g.at.z - s.z)) < 2.2f; if (!gone) return true; }
    return false;
}

bool Game::atCharger(vec3 at) const { for (auto& c : world.data.chargers) if (glm::length(vec2(c.x - at.x, c.z - at.z)) < 4.6f && std::fabs(c.y - at.y) < 3.f) return true; return false; }

bool Game::canPumpShortcut() const {
    if(!current||current->wrecked||current->speed()>=.7f||wantedStars||garage.open||
       input->a.throttle>.2f||!g_settings.fuel||pump.busy||current->fuel>=.97f)return false;
    return current->def.ev?atCharger(current->position()):atPump(current->position());
}

void Game::updateFuel(float dt) {
    pump.dark = std::max(0.f, pump.dark - dt * 1.6f);
    if (!current || current->wrecked) { pump.busy = 0; return; }
    Vehicle& v = *current; const Actions& a = input->a;
    if (g_settings.fuel && !racing() && !mission.active && v.occupied) {
        const float was = v.fuel, load = 0.22f + 0.95f * v.throttleAmount() * saturate(v.engineRevs() / v.def.maxRpm + 0.25f);
        const bool sips = v.def.ev || v.def.hybrid; // a battery lasts as long as a tank here, and both get some back on the way down
        v.fuel = std::min(1.f, v.fuel + (sips ? v.regen() * v.speed() * dt * 0.00004f : 0.f));
        v.fuel = std::max(0.f, v.fuel - dt / TANK_SECONDS * (v.def.ev ? 0.75f : v.def.hybrid ? (v.engineRevs() > 50.f ? 0.75f : 0.12f) : 1.f) * (v.def.ev ? 0.10f + 0.95f * v.throttleAmount() : load) * clampf(v.def.mass / 1500.f, 0.8f, 1.6f));
        if (was > 0.15f && v.fuel <= 0.15f) showToast(v.def.ev ? "Battery low" : "Low on gas", 3.f);
        if (was > 0.f && v.fuel <= 0.f) showToast(v.def.ev ? "Battery empty. It will creep to a charger" : "Out of gas. It will creep to a pump", 4.f);
    } else if (!g_settings.fuel) v.fuel = std::max(v.fuel, 0.5f);
    v.dry = g_settings.fuel && v.fuel <= 0.f;
    static const char* dials = getenv("BK_GAUGES"); // debug: "fuel,engine wear,speed" once, to look at the dash
    if (float f = 1, w = 0, s = 0; dials) { sscanf(dials, "%f,%f,%f", &f, &w, &s); v.fuel = f; if (w > 0) v.damage().engineWear = w; if (s > 0) physics.bodies().SetLinearVelocity(v.bodyId(), toJ(v.forward() * s)); dials = nullptr; }
    static const char* script = getenv("BK_PUMP"); const bool test = script; // debug: "fuel,health" puts the car at the nearest pump like that and takes whatever is offered
    if (static bool placed = false; test && !placed && gameTime > 1.0) {
        placed = true; vec3 to(0); float bd = 1e9f, f = 0.2f, h = 700;
        if (v.def.ev) for (auto& c : world.data.chargers) if (float d = glm::length(c - v.position()); d < bd) { bd = d; to = c - vec3(3.2f, 0, 0); }
        if (!v.def.ev) for (auto& l : world.data.landmarks) if (l.type == LandmarkType::GasStation) for (auto& q : l.spots) if (float d = glm::length(q - v.position()); d < bd) { bd = d; to = q; }
        sscanf(script, "%f,%f", &f, &h); v.place(to + vec3(0, 0.6f, 0), 0); v.fuel = f; v.health = h;
    }
    const bool here = v.speed() < 0.7f && wantedStars == 0 && !garage.open && (v.def.ev ? atCharger(v.position()) : atPump(v.position()));
    const float FULL = v.def.ev ? 24.f : FULL_PRICE, SECONDS = v.def.ev ? CHARGE_SECONDS : FILL_SECONDS;
    if (!here || a.throttle > 0.2f) { if (pump.busy == 1 && pump.cost > 0) showToast(std::string(v.def.ev ? "Charge: $" : "Gas: $") + std::to_string(pump.cost), 2.f); pump = {0, 0, 0, 0, pump.dark}; return; }
    if (pump.busy == 1 && (v.health < pump.hp - 1.f || playerHealth < pump.own - 1.f)) { pump.busy = 0; pump.cost = 0; showToast("Interrupted", 1.5f); return; } // shot at, or run into
    pump.hp = v.health; pump.own = playerHealth;
    if (pump.busy == 1 && v.def.ev) for (auto& c : world.data.chargers) if (glm::length(vec2(c.x - v.position().x, c.z - v.position().z)) < 4.6f) { if ((pump.t -= dt) <= 0) { pump.t = 0.09f; effects.glow(v.position() + v.rotation() * (v.def.nearSource->capAt * vec3(1.f, 1.f, 1.f)) + vec3(0, 0.05f, 0), vec3(0.12f, 0.9f, 0.45f) * (0.75f + 0.25f * std::sin((float)gameTime * 5.f)), 3.f, 0.12f); } break; }
    if (pump.busy == 1) { // the nozzle is in: paid for as it goes
        const float add = std::min(dt / SECONDS, 1.f - v.fuel); pump.paid += add * FULL;
        while (pump.paid >= 1.f && money > 0) { pump.paid -= 1.f; money--; pump.cost++; }
        if (money > 0) v.fuel = std::min(1.f, v.fuel + add);
        if (v.fuel >= 0.999f || money <= 0) { showToast(std::string(money <= 0 ? "That's all your money: $" : v.def.ev ? "Charged: $" : "Full tank: $") + std::to_string(pump.cost), 2.5f); if (audioOk) audio.playUI(v.def.ev ? Sfx::Chime : Sfx::Cash, 0.7f, v.def.ev ? 1.35f : 1.f); pump.busy = 0; pump.cost = 0; }
        offer("Stop", nullptr); if (a.choiceA) pump.busy = 0;
        return;
    }
    if (pump.busy == 2) {
        pump.t += dt; pump.dark = std::max(pump.dark, saturate(std::min(pump.t, REPAIR_SECONDS - pump.t) * 2.4f));
        if (!pump.done && pump.t > REPAIR_SECONDS * 0.5f) { pump.done = true; auto patch=neighborhood::roadside(v.health/Vehicle::HEALTH,v.damaged()?v.damaged()->bodyWear:0.f);
            v.health=patch.health*Vehicle::HEALTH;
            if(v.damaged())v.damage().bodyWear=patch.wear;
            if (v.kept) noteCar(v); hour += 0.5f; if (hour >= 24.f) hour -= 24.f; }
        if (pump.t > REPAIR_SECONDS) { pump = {}; showToast("Roadside patch complete", 2.f); if (audioOk) audio.playUI(Sfx::Chime, 0.7f); }
        return;
    }
    const int fix=neighborhood::roadside(v.health/Vehicle::HEALTH,v.damaged()?v.damaged()->bodyWear:0.f).fee;
    const bool hurt = fix>0 && v.burnTimer<0, thirsty = g_settings.fuel && v.fuel < 0.97f;
    const int fill = std::max(1, (int)std::ceil((1.f - v.fuel) * FULL));
    if (!hurt && !thirsty) return;
    char one[40], two[40]; snprintf(one, sizeof one, v.def.ev ? "Charge $%d" : "Refuel $%d", fill); snprintf(two, sizeof two, "Partial repair $%d", fix);
    if(thirsty&&input->lastDevice==InputDevice::Gamepad)
        snprintf(one,sizeof one,"%s $%d (hold %s)",v.def.ev?"Charge":"Refuel",fill,buttonName("enter"));
    offer(thirsty ? one : nullptr, hurt ? two : nullptr);
    if (thirsty && ((pumpShortcut&&!a.choiceB) || a.choiceA || (test && !hurt))) { if (money <= 0) showToast("No money", 1.5f); else { pump = {}; pump.busy = 1; if (audioOk) audio.playUI(Sfx::Click, 0.8f, 0.7f); } }
    else if (hurt && (a.choiceB || test)) { if (money < fix) showToast("Not enough money", 1.5f); else { money -= fix; pump = {}; pump.busy = 2; } }
}

// The engine lamp: amber once it has lost a quarter, red and blinking with a third left, steady red when it has given up.
void Game::drawEngineLamp(float x, float y, float s) const {
    const int level = current ? current->engineLevel() : 0; if (!level || (level > 1 && !current->engineDead() && std::fmod(gameTime, 0.7) > 0.45)) return;
    const vec4 c = level > 1 ? vec4(1.f, 0.28f, 0.22f, 0.95f) : vec4(1.f, 0.70f, 0.15f, 0.95f);
    ui::rect(x + 7 * s, y + 5 * s, 17 * s, 14 * s, c); ui::rect(x + 10 * s, y, 11 * s, 2.5f * s, c); ui::rect(x + 14 * s, y + 2 * s, 3 * s, 3 * s, c); // block, filler cap
    ui::rect(x + 24 * s, y + 8 * s, 4 * s, 11 * s, c); ui::rect(x + 28 * s, y + 6 * s, 3 * s, 12 * s, c); ui::rect(x + 3 * s, y + 10 * s, 4 * s, 3 * s, c); ui::rect(x, y + 6 * s, 3 * s, 11 * s, c); // sump side, fan
    ui::triangle({x + 7 * s, y + 5 * s}, {x + 7 * s, y + 19 * s}, {x + 4 * s, y + 13 * s}, c);
    ui::triangle({x + 17 * s, y + 6.5f * s}, {x + 11.5f * s, y + 13 * s}, {x + 16 * s, y + 13 * s}, vec4(0, 0, 0, 0.8f)); ui::triangle({x + 14 * s, y + 18 * s}, {x + 19.5f * s, y + 11 * s}, {x + 15 * s, y + 11 * s}, vec4(0, 0, 0, 0.8f));
}

// The tank, under the revs: a thin line that turns amber, then red.
void Game::drawFuel(float x, float y, float w, float s) const {
    if (!g_settings.fuel || !current) return;
    const float f = current->fuel; const vec4 c = current->fuelLevel() == 0 ? vec4(0.85f, 0.9f, 1.f, 0.85f) : current->fuelLevel() == 1 ? vec4(1.f, 0.75f, 0.25f, 0.95f) : vec4(1.f, 0.35f, 0.3f, 0.6f + 0.35f * std::sin((float)gameTime * 5.f));
    ui::rect(x, y, w, 5 * s, vec4(0, 0, 0, 0.4f)); ui::rect(x, y, w * f, 5 * s, c);
    const float ix = x - 34 * s, iy = y - 11 * s; const vec4 hole(0, 0, 0, 0.75f); // a pump, or a battery
    if (current->def.ev) { ui::rect(ix, iy + 4 * s, 24 * s, 15 * s, c); ui::rect(ix + 4 * s, iy + 1 * s, 4 * s, 3 * s, c); ui::rect(ix + 16 * s, iy + 1 * s, 4 * s, 3 * s, c); ui::triangle({ix + 14 * s, iy + 5 * s}, {ix + 7 * s, iy + 12.5f * s}, {ix + 12.5f * s, iy + 12.5f * s}, hole); ui::triangle({ix + 10 * s, iy + 18 * s}, {ix + 17 * s, iy + 10.5f * s}, {ix + 11.5f * s, iy + 10.5f * s}, hole); }
    else { ui::rect(ix + 3 * s, iy, 13 * s, 20 * s, c); ui::rect(ix + 1 * s, iy + 18 * s, 17 * s, 3 * s, c); ui::rect(ix + 5.5f * s, iy + 3 * s, 8 * s, 6 * s, hole); ui::rect(ix + 16 * s, iy + 10 * s, 4 * s, 2 * s, c); ui::rect(ix + 19 * s, iy + 10 * s, 2 * s, 8 * s, c); ui::rect(ix + 19 * s, iy + 16 * s, 5 * s, 2 * s, c); ui::rect(ix + 22 * s, iy + 5 * s, 2 * s, 13 * s, c); ui::triangle({ix + 18.5f * s, iy + 2 * s}, {ix + 24 * s, iy + 7 * s}, {ix + 22 * s, iy + 7 * s}, c); }
}
