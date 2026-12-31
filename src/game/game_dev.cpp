// The developer menu: F6, or "Developer menu" in the pause menu. A panel down the left side while the game goes on beside it.
// Mouse, arrows with Enter and Esc, or D-pad with A and B (LB and RB, or Q and E, turn the pages). Rows are made afresh every
// frame from what the game has: vehicles.json, the weapons, the places on the map. Nothing here is saved.
#include "game/game.h"
#include "core/settings.h"
#include "render/ui.h"
#include <algorithm>
#include <cstring>
#include <functional>

namespace {
enum Kind { Button, Toggle, Slider, Heading };
struct Row { Kind kind; std::string label, value; std::function<void(int)> act; float at = 0; std::function<void(float)> set; }; // at: 0..1 along a slider; act: -1, +1 by the arrows, 0 a press
const char* const TABS[] = {"Vehicles", "Player", "World", "Police", "Tuning"};
constexpr int TAB_N = 5; constexpr float ROW = 38.f, WIDTH = 520.f, TOP = 150.f;
std::string num(float v, int digits = 2) { char b[32]; snprintf(b, sizeof b, "%.*f", digits, v); return b; }
}

struct DevRows { // builds a page
    std::vector<Row> rows;
    void head(const std::string& s) { rows.push_back({Heading, s, "", nullptr, 0, nullptr}); }
    void press(const std::string& s, std::function<void()> f, const std::string& value = "") { rows.push_back({Button, s, value, [f](int k) { if (k == 0) f(); }, 0, nullptr}); }
    void flag(const std::string& s, bool& v) { bool* p = &v; rows.push_back({Toggle, s, v ? "On" : "Off", [p](int) { *p = !*p; }, 0, nullptr}); }
    void pick(const std::string& s, const std::string& now, std::function<void(int)> f) { rows.push_back({Button, s, "< " + now + " >", [f](int k) { f(k ? k : 1); }, 0, nullptr}); }
    void slide(const std::string& s, float& v, float lo, float hi, float step, int digits = 2, const char* unit = "") { float* p = &v; rows.push_back({Slider, s, num(v, digits) + unit, [p, lo, hi, step](int k) { *p = std::clamp(*p + step * k, lo, hi); }, saturate((v - lo) / (hi - lo)), [p, lo, hi, step](float u) { *p = std::clamp(lo + std::round(u * (hi - lo) / step) * step, lo, hi); }}); }
};

void Game::devSpawn(const VehicleDef& d, bool drive) {
    const vec3 from = playerTargetPos(); const float yaw = current ? std::atan2(current->forward().x, current->forward().z) : camYaw; const vec3 f(std::sin(yaw), 0, std::cos(yaw)), side(f.z, 0, -f.x);
    vec3 at = from + f * (current ? 9.f : 5.f + d.size.z * 0.5f); 
    for (float turn : {0.f, 0.6f, -0.6f, 1.2f, -1.2f, 3.1f}) { // somewhere with room
        const vec3 way = glm::angleAxis(turn, vec3(0, 1, 0)) * f; at = from + way * (current ? 9.f : 5.f + d.size.z * 0.5f); bool free_ = !physics.castRay(from + vec3(0, 1, 0), way, glm::length(at - from) + d.size.z * 0.5f, true).hit;
        for (auto& e : vehicles) free_ = free_ && glm::length(e.v->position() - at) > 5.f; if (free_) break; }
    const RayHit h = physics.castRay(at + vec3(0, 3, 0), vec3(0, -1, 0), 12, true); if (h.hit) at.y = h.point.y;
    const float across = current ? yaw : yaw + PI * 0.5f; // side on when he stands there, so that the door is near
    Vehicle* v = spawnVehicle(d, at + vec3(0, 0.25f, 0), across, d.colors.empty() ? vec3(0.5f) : d.colors[aiRng.next() % d.colors.size()], -1); v->fuel = 1.f; vehicles.back().stolen = false; dev.made.push_back(v);
    showToast(d.name, 1.5f); (void)side;
    if (drive) { if (current) current->occupied = false; current = v; v->occupied = true; camCar = nullptr; }
}

void Game::devGo(vec3 to) {
    if (current) { const vec3 r = world.nearestRoadPoint(to); current->place(vec3(r.x, r.y + 0.4f, r.z), std::atan2(current->forward().x, current->forward().z)); }
    else player.teleport(to + vec3(0, 0.3f, 0), player.yaw);
    camTrail = to; traffic.nearEdges.clear();
}

void Game::devPage(int tab, void* out) {
    DevRows& r = *(DevRows*)out; Dev& d = dev; auto say = [this](const std::string& c) { showToast(devCommand(c), 1.8f); };
    switch (tab) {
    case 0:
        r.flag("Get in when spawned", d.drive);
        if (current) {
            r.head(current->def.name);
            r.press("Repair", [this] { current->repair(); }, std::to_string((int)std::lround(current->condition() * 100)) + "%"); r.press("Fill up", [this] { current->fuel = 1.f; }, std::to_string((int)std::lround(current->fuel * 100)) + "%");
            r.press("Best of every part", [say] { say("maxmods"); }); r.press("Turn it over", [this] { const vec3 p = current->position(); current->place(p + vec3(0, 0.8f, 0), std::atan2(current->forward().x, current->forward().z)); }); r.press("Next color", [this] { const auto& c = current->stock().colors; if (!c.empty()) { static int k = 0; current->paint = c[++k % c.size()]; } });
        }
        r.head("Planes"); for (const auto& row : devRows()) if (row.group == "Planes") r.press(row.label, [this, cmd = row.command] { showToast(devCommand(cmd), 2.f); });
        r.press("Remove the cars I spawned", [this] { for (auto* v : dev.made) { bool there = false; for (auto& e : vehicles) there |= e.v.get() == v; if (there && v != current) eraseVehicle(v); } dev.made.clear(); if (current) dev.made.push_back(current); }, std::to_string(d.made.size()));
        r.head("Spawn"); { std::vector<const VehicleDef*> all; for (auto& v : vehicleLib.defs) all.push_back(&v); std::sort(all.begin(), all.end(), [](auto* a, auto* b) { return a->name < b->name; });
            for (auto* v : all) r.press(v->name, [this, v] { devSpawn(*v, dev.drive); }, std::string(v->ev ? "EV " : v->hybrid ? "hybrid " : "") + v->drive); } break;
    case 1:
        r.flag("Cannot be hurt", d.god); r.flag("Ammunition never runs out", d.ammo); r.press("Health and armor", [this] { playerHealth = 100; playerArmor = 100; }, std::to_string((int)playerHealth) + " / " + std::to_string((int)playerArmor));
        r.flag("Seat belt: never thrown out", d.belt); r.pick("Money", "$" + std::to_string(money), [this](int k) { money = std::max(0, money + k * 1000); }); r.press("Add $100,000", [this] { money += 100000; }); r.press("Stolen goods, $5,000", [say] { say("goods"); }); r.press("Marked bills, $10,000", [say] { say("bills"); }, "$" + std::to_string(marked));
        r.head("Weapons"); r.press("All of them", [this] { for (int w = 1; w < W_COUNT; w++) arsenal.give(w, w == W_GRENADE ? 10 : 200); }); for (int w = 1; w < W_COUNT; w++) r.press(WEAPONS[w].name, [this, w] { arsenal.give(w, w == W_GRENADE ? 5 : 90); arsenal.select(w); }, std::to_string(arsenal.total(w)));
        r.head("Gadgets"); r.flag("Laser sight", gadgets.laser); r.flag("Police scanner", gadgets.scanner); r.flag("Car tag", gadgets.tag); r.pick("Alarm jammers", std::to_string(gadgets.jammers), [this](int k) { gadgets.jammers = std::max(0, gadgets.jammers + k); }); r.flag("Bandana", player.outfit.mask); break;
    case 2: {
        const int h = (int)hour, m = (int)((hour - h) * 60); char t[16]; snprintf(t, sizeof t, "%d:%02d", h, m); r.slide("Time of day", hour, 0.f, 23.75f, 0.25f, 2); r.rows.back().value = t; r.flag("Stop the clock", d.clock);
        static const char* W[] = {"Dynamic", "Clear", "Rain", "Storm"}; r.pick("Weather", W[(int)weather.mode()], [this](int k) { const vec3 p = playerTargetPos(); weather.setMode((WeatherMode)(((int)weather.mode() + k + 4) % 4), vec2(p.x, p.z)); });
        r.flag("Free camera", d.fly); r.slide("Camera speed", d.flySpeed, 2.f, 200.f, 2.f, 0, " m/s");
        if (nav.picked && !nav.path.empty()) r.press("Go to the map marker", [this] { const vec2 p = nav.path.back(); devGo(vec3(p.x, world.data.heightAt(p.x, p.y), p.y)); });
        r.head("Nearest"); for (auto& [label, key] : {std::pair{"Home", "home"}, {"Airfield", "airfield"}, {"Docks", "docks"}, {"Fence", "fence"}, {"Mod shop", "mods"}}) { const std::string c = std::string("go ") + key; r.press(label, [say, c] { say(c); }); }
        r.head("Go to"); std::vector<int> all(world.data.landmarks.size()); for (size_t i = 0; i < all.size(); i++) all[i] = (int)i; std::sort(all.begin(), all.end(), [&](int a, int b) { return world.data.landmarks[a].name < world.data.landmarks[b].name; });
        for (int i : all) { const auto& l = world.data.landmarks[i]; const vec3 p = l.pos; r.press(l.name, [this, p] { devGo(p); }, num(glm::length(p - playerTargetPos()) / 1609.34f, 1) + " mi"); } break; }
    case 3:
        r.pick("Stars", std::to_string(wantedStars), [this, say](int k) { say("wanted " + std::to_string(std::clamp(wantedStars + k, 0, 5))); });
        r.press("Lose the police", [this] { clearWanted(nullptr); }); r.flag("Police leave me alone", d.quiet); r.flag("Stars stay as they are", d.freezeWanted);
        r.head("Traffic"); r.slide("Traffic", d.density, 0, 200, 5, 0, "%");
        r.press("Clear the streets", [say] { say("cleartraffic"); }); r.head("Planes"); for (size_t i = 0; i < air.planes.size(); i++) { auto& p = air.planes[i]; r.press(p.kind ? "Twin" : "Small plane", [this, i] { air.planes[i].wait = 0; }, p.pos.y > 4 ? num(p.pos.y, 0) + " m up" : p.wait > 0 ? "send it off" : "on the ground"); } break;
    default:
        r.head(current ? current->def.name : "Get in a car to tune it"); if (current) { r.slide("Power", d.power, 0.25f, 4.f, 0.05f, 2, "x"); r.slide("Grip", d.grip, 0.3f, 2.f, 0.02f, 2, "x"); r.slide("Brakes", current->consoleBrakeScale, 0.5f, 2.5f, 0.05f, 2, "x"); r.slide("Rear grip", d.rear, 0.5f, 2.5f, 0.05f, 2, "x"); static const char* E[] = {"Off", "Sport", "On"}; r.pick("Stability control", E[std::clamp(g_settings.esc, 0, 2)], [](int k) { g_settings.esc = (g_settings.esc + k + 3) % 3; }); }
        r.slide("Game speed", d.pace, 0.25f, 2.f, 0.05f, 2, "x"); r.head("Show"); r.flag("Telemetry of the car", d.telemetry); r.flag("Solid boxes", d.boxes); r.flag("Ranks of the roads", d.roads); r.flag("Parking places", d.parking); r.flag("Where the traffic is going", d.splines);
        r.head(""); r.press("Reset to defaults", [this] { devCommand("reset"); if (current) current->consoleBrakeScale = 1; g_settings.esc = 2; dev.telemetry = dev.boxes = dev.roads = dev.parking = dev.splines = dev.clock = dev.fly = dev.god = dev.ammo = dev.quiet = false; dev.belt = dev.freezeWanted = false; });
    }
}

// True: nothing else happens this frame.
bool Game::updateDev(float& dt) {
    Dev& d = dev; Actions& a = input->a; dt *= d.pace;
    static const char* test = getenv("BK_DEV"); if (test && !d.tested && gameTime > 1) { d.tested = true; d.open = true; d.tab = atoi(test); if (std::strchr(test, 'x')) d.boxes = d.roads = d.parking = d.splines = d.telemetry = true; } // debug: opens at this page; x: everything shown
    if (test && std::strchr(test, 's')) { // debug: every car, then every place, then all of it cleared away
        static int n = 0, wait = 0; const int cars = (int)vehicleLib.defs.size(), places = (int)world.data.landmarks.size();
        if (++wait % 12 == 0) { if (n < cars) devSpawn(vehicleLib.defs[n], n % 3 != 0); else if (n == cars) { DevRows r; devPage(0, &r); for (auto& q : r.rows) if (q.label.rfind("Remove", 0) == 0) q.act(0); LOGI("dev: %zu cars left", vehicles.size()); }
            else if (n < cars + 1 + places) { if (n == cars + 1 + places / 2 && current) { current->occupied = false; current = nullptr; } devGo(world.data.landmarks[n - cars - 1].pos); } else if (n == cars + 1 + places) LOGI("dev: been everywhere, at %.1f above ground", playerTargetPos().y - world.data.heightAt(playerTargetPos().x, playerTargetPos().z)); n++; for (int t = 0; t < 5; t++) { DevRows r; devPage(t, &r); } }
    }
    if (input->devPressed) { input->devPressed = false; d.open = !d.open && !paused && !showMap && shopOpen < 0 && !garage.open; if (audioOk) audio.playUI(Sfx::Click, 0.35f); }
    if (paused || showMap || shopOpen >= 0 || garage.open) d.open = false;
    if (current) { current->devPower = d.power; current->devGrip = d.grip; current->devRear = d.rear; for (auto& e : vehicles) if (e.v.get() != current) e.v->devPower = e.v->devGrip = e.v->devRear = 1; }
    if (d.god) { playerHealth = 100; } if (d.ammo) for (int w = 1; w < W_COUNT; w++) if (arsenal.owned[w]) { arsenal.reserve[w] = std::max(arsenal.reserve[w], 60); if (w != W_GRENADE) arsenal.clip[w] = std::max(arsenal.clip[w], 2); else arsenal.clip[w] = std::max(arsenal.clip[w], 1); }
    if (d.quiet && (wantedStars || traffic.reports.pending.stars)) clearWanted(nullptr);
    if (d.clock) { if (d.held < 0) d.held = hour; if (!d.open) hour = d.held; else d.held = hour; } else d.held = -1;
    if (d.fly && !d.flying) { d.flying = true; d.eye = vec3(cam.pos); } if (!d.fly) d.flying = false;
    if (!d.open) {
        if (d.flying) { // the sticks and keys carry the camera; he stands still meanwhile
            const vec3 f(std::sin(camYaw) * std::cos(camPitch), std::sin(camPitch), std::cos(camYaw) * std::cos(camPitch)), right = glm::normalize(glm::cross(f, vec3(0, 1, 0))); vec2 mv = a.move; if (glm::length(mv) < 0.05f) mv = vec2(a.steer, a.throttle - a.brake);
            d.eye += (f * mv.y + right * mv.x) * d.flySpeed * (a.sprint ? 3.f : 1.f) * dt; const vec2 look = a.lookDelta, stick = a.lookStick; const bool pause_ = a.pausePressed; a = Actions{}; a.lookDelta = look; a.lookStick = stick; a.pausePressed = pause_;
        }
        return false;
    }
    auto rowsNow = [&] { DevRows r; devPage(d.tab, &r); return std::move(r.rows); };
    std::vector<Row> rows = rowsNow(); const int N = (int)rows.size(); auto live = [&](int i) { return rows[i].kind != Heading; };
    if (a.tabNext || a.tabPrev) { d.tab = (d.tab + (a.tabNext ? 1 : TAB_N - 1)) % TAB_N; d.at = 0; d.scroll = 0; rows = rowsNow(); }
    const int n = (int)rows.size(); d.at = std::clamp(d.at, -1, std::max(0, n - 1));
    if (a.menuDown || a.menuUp) { const int k = a.menuDown ? 1 : -1; for (int i = 0; i < n + 1; i++) { d.at += k; if (d.at >= n) d.at = -1; if (d.at < -1) d.at = n - 1; if (d.at < 0 || live(d.at)) break; } d.byKey = true; }
    const VkExtent2D e = renderer->screenSize(); const float s = std::min(e.height / 1080.f, e.width / 1100.f), x0 = 24 * s; const int seen = std::max(4, (int)((e.height / s - TOP - 90.f) / ROW));
    const vec2 p = a.pointerPressed ? a.pointerPos : input->pointer(); const bool inside = p.x > x0 && p.x < x0 + WIDTH * s; int over = -2;
    if (inside && p.y > 98 * s && p.y < 138 * s) over = -1; if (inside && p.y > TOP * s) { const int i = d.scroll + (int)((p.y / s - TOP) / ROW); if (i < std::min(n, d.scroll + seen) && live(i)) over = i; }
    if (glm::length(p - d.last) > 2.f) { d.byKey = false; d.last = p; } if (!d.byKey && over > -2) d.at = over;
    if (a.weaponNext) d.scroll++; if (a.weaponPrev && !a.tabPrev) d.scroll--; d.scroll = std::clamp(d.scroll, 0, std::max(0, n - seen)); if (d.byKey && d.at >= 0) { if (d.at < d.scroll + 1) d.scroll = std::max(0, d.at - 1); if (d.at > d.scroll + seen - 2) d.scroll = std::min(std::max(0, n - seen), d.at - seen + 2); }
    const bool freezeRow = d.at == -1; bool did = false; auto run = [&](int k) { if (freezeRow) { d.freeze = !d.freeze; did = true; } else if (d.at >= 0 && d.at < n && rows[d.at].act) { rows[d.at].act(k); did = true; } };
    if (a.pointerPressed && inside && p.y > 50 * s && p.y < 92 * s) { d.tab = std::clamp((int)((p.x - x0) / (WIDTH * s / TAB_N)), 0, TAB_N - 1); d.at = 0; d.scroll = 0; did = true; }
    else if (a.pointerPressed && over > -2) { d.at = over; if (over == -1) { d.freeze = !d.freeze; did = true; } else if (rows[over].kind == Slider) d.drag = over; else run(rows[over].value.rfind("< ", 0) == 0 ? (p.x < x0 + WIDTH * s * 0.75f ? -1 : 1) : 0); }
    if (!input->pointerHeld()) d.drag = -1; if (d.drag >= 0 && d.drag < n && rows[d.drag].set) rows[d.drag].set(saturate((p.x - x0 - WIDTH * s * 0.48f) / (WIDTH * s * 0.34f)));
    if (a.confirm) run(0); if (a.menuLeft) run(-1); if (a.menuRight) run(1); if (did && audioOk) audio.playUI(Sfx::Click, 0.3f);
    if (a.back || a.pausePressed) d.open = false;
    a = Actions{}; if (current) a.brake = current->speed() < 1.f ? 0.f : 0.25f; // hands off: it rolls to a stop
    return d.freeze && d.open;
}

void Game::drawDev(float W, float H) {
    Dev& d = dev; drawDevWorld(W, H); if (!d.open) { if (d.fly) ui::text(W * 0.5f, H * 0.93f, "Free camera: F6 to end it", 20 * ui::scale(), vec4(1, 1, 1, 0.7f), 1); return; }
    const float s = std::min(H / 1080.f, W / 1100.f), x0 = 24 * s, w = WIDTH * s; DevRows page; devPage(d.tab, &page); const auto& rows = page.rows; const int n = (int)rows.size(), seen = std::max(4, (int)((H / s - TOP - 90.f) / ROW)); const vec4 white(1, 1, 1, 0.96f), soft(0.68f, 0.73f, 0.82f, 0.95f), teal(0.36f, 0.95f, 0.86f, 1), pink(1.f, 0.42f, 0.70f, 1);
    ui::rect(x0 - 10 * s, 12 * s, w + 20 * s, H - 24 * s, vec4(0.02f, 0.025f, 0.05f, 0.82f)); ui::rect(x0 - 10 * s, 12 * s, w + 20 * s, 4 * s, pink); ui::text(x0, 24 * s, "DEVELOPER MENU", 18 * s, pink);
    for (int i = 0; i < TAB_N; i++) { const float tw = w / TAB_N, x = x0 + i * tw; if (i == d.tab) ui::rect(x, 50 * s, tw - 3 * s, 38 * s, vec4(1.f, 0.42f, 0.70f, 0.35f)); ui::text(x + tw * 0.5f, 61 * s, TABS[i], 16 * s, i == d.tab ? white : soft, 1); }
    if (d.at == -1) ui::rect(x0, 98 * s, w, 38 * s, vec4(1, 1, 1, 0.14f)); ui::text(x0 + 10 * s, 109 * s, "Freeze the game", 17 * s, white); ui::text(x0 + w - 12 * s, 109 * s, d.freeze ? "On" : "Off", 17 * s, d.freeze ? teal : soft, 2);
    for (int i = d.scroll; i < std::min(n, d.scroll + seen); i++) {
        const Row& r = rows[i]; const float y = (TOP + (i - d.scroll) * ROW) * s; if (r.kind == Heading) { ui::text(x0 + 4 * s, y + 14 * s, r.label.c_str(), 14 * s, pink); continue; }
        if (i == d.at) ui::rect(x0, y, w, (ROW - 3) * s, vec4(1, 1, 1, 0.14f)); std::string label = r.label; const float room = r.kind == Slider ? w * 0.44f : w - ui::textWidth(r.value.c_str(), 16 * s) - 40 * s; while (label.size() > 4 && ui::textWidth(label.c_str(), 17 * s) > room) label.pop_back();
        ui::text(x0 + 10 * s, y + 10 * s, label.c_str(), 17 * s, white); ui::text(x0 + w - 12 * s, y + 11 * s, r.value.c_str(), 16 * s, r.kind == Toggle && r.value == "On" ? teal : soft, 2);
        if (r.kind == Slider) { const float x = x0 + w * 0.48f, l = w * 0.34f; ui::rect(x, y + 16 * s, l, 5 * s, vec4(1, 1, 1, 0.18f)); ui::rect(x, y + 16 * s, l * r.at, 5 * s, teal); ui::circle(x + l * r.at, y + 18.5f * s, 7 * s, white); }
    }
    if (n > seen) { const float t = TOP * s, l = seen * ROW * s; ui::rect(x0 + w + 2 * s, t, 4 * s, l, vec4(1, 1, 1, 0.1f)); ui::rect(x0 + w + 2 * s, t + l * d.scroll / n, 4 * s, l * seen / n, vec4(1, 1, 1, 0.5f)); }
    const char* hint = input->lastDevice == InputDevice::Gamepad ? "D-pad  A choose  B close  LB / RB page" : input->lastDevice == InputDevice::Touch ? "Tap a row. Back closes" : "Click, or arrows and Enter   Q / E page"; ui::text(x0, H - 46 * s, hint, 14 * s, soft);
}

// Lines in the world, drawn over the picture.
void Game::drawDevWorld(float W, float H) {
    const Dev& d = dev; if (!(d.boxes || d.roads || d.parking || d.splines || d.telemetry)) return; const vec3 eye(cam.pos), f = glm::normalize(cam.forward), r = glm::normalize(glm::cross(f, vec3(0, 1, 0))), u = glm::cross(r, f); const float k = H * 0.5f / std::tan(cam.fovY * 0.5f);
    auto line = [&](vec3 a, vec3 b, float width, vec4 col) { vec3 p(glm::dot(a - eye, r), glm::dot(a - eye, u), glm::dot(a - eye, f)), q(glm::dot(b - eye, r), glm::dot(b - eye, u), glm::dot(b - eye, f)); if (p.z < 0.2f && q.z < 0.2f) return; if (p.z < 0.2f) p = glm::mix(p, q, (0.2f - p.z) / (q.z - p.z)); if (q.z < 0.2f) q = glm::mix(q, p, (0.2f - q.z) / (p.z - q.z));
        const vec2 A(W * 0.5f + p.x / p.z * k, H * 0.5f - p.y / p.z * k), B(W * 0.5f + q.x / q.z * k, H * 0.5f - q.y / q.z * k); if (std::max(A.x, B.x) < 0 || std::min(A.x, B.x) > W || std::max(A.y, B.y) < 0 || std::min(A.y, B.y) > H) return; vec2 n(B.y - A.y, A.x - B.x); const float l = glm::length(n); if (l < 0.5f) return; n *= width * 0.5f / l; ui::triangle(A + n, B + n, B - n, col); ui::triangle(A + n, B - n, A - n, col); };
    const float px = std::max(1.5f, H / 700.f); const vec3 me = playerTargetPos(); const auto& D = world.data;
    if (d.roads) { const vec4 C[5] = {vec4(1), vec4(1, 0.35f, 0.3f, 0.95f), vec4(1, 0.75f, 0.2f, 0.95f), vec4(0.35f, 0.9f, 1, 0.9f), vec4(0.5f, 1, 0.5f, 0.9f)}; for (auto& e : D.edges) { const auto &a = D.nodes[e.a], &b = D.nodes[e.b]; if (glm::length((a.pos + b.pos) * 0.5f - vec2(me.x, me.z)) < 420.f) line(vec3(a.pos.x, a.y + 0.4f, a.pos.y), vec3(b.pos.x, b.y + 0.4f, b.pos.y), px * (6 - e.tier) * 0.9f, C[std::min<int>(e.tier, 4)]); } }
    if (d.parking) for (auto& s : D.parking) if (glm::length(s.pos - me) < 90.f) { const vec3 a(std::sin(s.yaw) * 2.6f, 0, std::cos(s.yaw) * 2.6f), b(std::cos(s.yaw) * 1.1f, 0, -std::sin(s.yaw) * 1.1f), p = s.pos + vec3(0, 0.15f, 0); const vec4 c(0.4f, 1, 0.6f, 0.8f); line(p + a + b, p + a - b, px, c); line(p + a - b, p - a - b, px, c); line(p - a - b, p - a + b, px, c); line(p - a + b, p + a + b, px, c); }
    if (d.boxes) { auto box = [&](vec3 c, vec3 h, quat q, vec4 col) { vec3 v[8]; for (int i = 0; i < 8; i++) v[i] = c + q * (h * vec3(i & 1 ? 1 : -1, i & 2 ? 1 : -1, i & 4 ? 1 : -1)); for (int i = 0; i < 8; i++) for (int b : {1, 2, 4}) if (!(i & b)) line(v[i], v[i | b], px * 0.8f, col); };
        const int cx = (int)((me.x - HM_ORIGIN) / CHUNK_SIZE), cz = (int)((me.z - HM_ORIGIN) / CHUNK_SIZE); int count = 0; for (int z = std::max(0, cz - 1); z <= std::min(CHUNKS - 1, cz + 1); z++) for (int x = std::max(0, cx - 1); x <= std::min(CHUNKS - 1, cx + 1); x++) for (auto& b : D.chunks[z][x].boxes) if (glm::length(b.center - me) < 38.f + std::min(12.f, glm::length(b.half) * 0.3f) && count++ < 500) box(b.center, b.half, b.rot, vec4(1, 0.55f, 0.2f, 0.75f)); for (auto& e : vehicles) if (glm::length(e.v->position() - me) < 45.f) box(e.v->position(), e.v->def.size * 0.5f, e.v->rotation(), vec4(0.4f, 0.8f, 1, 0.9f)); }
    if (d.splines) for (auto& e : vehicles) if (e.ai && e.ai->edge >= 0 && e.v.get() != current && glm::length(e.v->position() - me) < 160.f) { const TrafficLane l = traffic.lane(e.ai->edge, e.ai->from, e.ai->lane); const vec4 c = e.ai->waiting ? vec4(1, 0.3f, 0.3f, 0.9f) : vec4(0.9f, 0.5f, 1, 0.9f); const vec3 b(l.b.x, l.y1 + 0.5f, l.b.y); line(e.v->position(), b, px, c); if (e.ai->nextEdge >= 0) { const TrafficLane m = traffic.lane(e.ai->nextEdge, e.ai->to, e.ai->nextLane); line(b, vec3(m.a.x, m.y0 + 0.5f, m.a.y), px, c); line(vec3(m.a.x, m.y0 + 0.5f, m.a.y), glm::mix(vec3(m.a.x, m.y0 + 0.5f, m.a.y), vec3(m.b.x, m.y1 + 0.5f, m.b.y), 0.25f), px, c); } }
    if (d.telemetry && current) { // on a phone in two columns at the top, between the map and the money: clear of every button
        const bool touch = input->lastDevice == InputDevice::Touch; const float s = touch ? std::min(H / 1080.f, W / 2340.f) : H / 1080.f, wide = 350 * s, step = 25 * s, x0 = touch ? W * 0.363f : W - 400 * s, y0 = touch ? 30 * s : H * 0.36f; const int rows = 5; int n = 0; const Vehicle& c = *current;
        ui::rect(x0 - 14 * s, y0 - 10 * s, (touch ? 2 * wide + 50 * s : wide + 28 * s), (touch ? rows : 2 * rows) * step + 14 * s, vec4(0.02f, 0.025f, 0.05f, 0.72f)); char b[96];
        auto at = [&] { const int k = n++; return vec2(x0 + (touch && k >= rows ? wide + 22 * s : 0.f), y0 + (touch ? k % rows : k) * step); };
        auto say = [&](const char* a, const std::string& t) { const vec2 p = at(); ui::text(p.x, p.y, a, 16 * s, vec4(0.7f, 0.75f, 0.85f, 1)); ui::text(p.x + wide, p.y, t.c_str(), 16 * s, vec4(1), 2); };
        auto gauge = [&](const char* a, const Vehicle::Readout& v, vec4 col) { const vec2 p = at(); const float w = 120 * s, bx = p.x + wide - w - 52 * s; ui::text(p.x, p.y, a, 16 * s, v.peak > 0.02f ? col : vec4(0.7f, 0.75f, 0.85f, 1)); ui::rect(bx, p.y + 3 * s, w, 10 * s, vec4(1, 1, 1, 0.12f)); ui::rect(bx, p.y + 3 * s, w * saturate(v.peak), 10 * s, col); ui::text(p.x + wide, p.y, num(v.peak).c_str(), 16 * s, vec4(1), 2); };
        const vec3 v = c.velocity(), fw = c.forward(); const float side = v.x * fw.z - v.z * fw.x;
        if (c.def.plane >= 0) { say("Airspeed", num(c.air.air * 2.237f, 0) + " mph"); say("Angle of attack", num(glm::degrees(c.air.aoa), 1) + " deg"); say("Load", num(c.air.load, 1) + " g"); say("Slip", num(glm::degrees(c.air.slip), 1) + " deg"); say("Stall", num(c.air.stall)); say("Climb", num(v.y * 196.85f, 0) + " ft/min"); say("Bank", num(glm::degrees(flight::bank(c.rotation())), 0) + " deg"); say("Power", num(c.air.power * 100, 0) + "%"); say("Condition", num(c.health / Vehicle::HEALTH * 100, 0) + "%"); }
        else { say("Speed", num(c.speed() * 2.237f, 1) + " mph"); snprintf(b, sizeof b, "%d  %.0f rpm", c.gear(), c.rpm()); say("Gear", b); gauge("Drift", c.showDrift, vec4(1, 0.45f, 0.75f, 1)); gauge("Stability control", c.showEsc, vec4(1, 0.72f, 0.2f, 1)); gauge("Anti-lock", c.showAbs, vec4(0.35f, 0.85f, 1, 1));
            say("Slide", num(glm::degrees(std::atan2(side, std::max(1.f, std::fabs(c.forwardSpeed())))), 1) + " deg"); say("Turning", num(glm::degrees(c.yawRate()), 0) + " deg/s"); snprintf(b, sizeof b, "%.0f%% / %.0f%%", c.condition() * 100, c.fuel * 100); say("Condition / fuel", b); }
        snprintf(b, sizeof b, "%.0f, %.0f, %.0f", me.x, me.y, me.z); say("Place", b); }
}
