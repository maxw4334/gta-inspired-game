// The loadout wheel: held open, time slows, and what the stick or the mouse points at is taken when it is let go. One page for the
// guns, by kind, one for what he wears and carries. Two things can be kept for quick use. Groups and goods: data/venues.json (GPT's).
#include "game/game.h"
#include "game/gun_mesh.h"
#include "render/ui.h"
#include <algorithm>

namespace {
struct Group { const char* name; std::vector<int> ids; };
const Group GUNS[] = {{"Pistols", {1, 9, 10, 11, 6, 19}}, {"SMGs", {12, 2}}, {"Shotguns", {13, 3, 14}}, {"Rifles", {4, 7, 8, 15, 20}}, {"Heavy", {17, 18}}, {"Thrown", {5, 16}}, {"Fists", {0}}};
const char* const THINGS[] = {"Outfit", "Hat", "Glasses", "Armor", "Pockets"};
constexpr int NG = 7, NT = 5;
// Each gun from the side, out of the model that is in his hands.
struct Side { std::vector<std::array<vec2, 3>> t; std::vector<float> lit; vec2 mn{1e9f}, mx{-1e9f}; };
const Side& side(int id) {
    static Side all[W_COUNT]; Side& s = all[id]; if (!s.t.empty() || id == W_FIST) return s; MeshBuilder m; if (id == W_GRENADE || id == W_MOLOTOV) buildShell(id, m); else buildGun(id, m);
    struct F { float x; std::array<vec2, 3> p; float l; }; std::vector<F> f; for (size_t i = 0; i + 2 < m.idx.size(); i += 3) { vec3 v[3]; for (int k = 0; k < 3; k++) { const auto& q = m.verts[m.idx[i + k]].pos; v[k] = vec3(q[0], q[1], q[2]); } const vec3 n = glm::cross(v[1] - v[0], v[2] - v[0]); const float l = glm::length(n); if (l < 1e-9f || n.x / l > -.05f) continue; F a; a.x = (v[0].x + v[1].x + v[2].x) / 3; a.l = .62f + .38f * saturate(n.y / l * .6f + .5f) - .1f * (1 + n.x / l); for (int k = 0; k < 3; k++) { a.p[k] = {v[k].z, -v[k].y}; s.mn = glm::min(s.mn, a.p[k]); s.mx = glm::max(s.mx, a.p[k]); } f.push_back(a); }
    std::sort(f.begin(), f.end(), [](auto& a, auto& b) { return a.x > b.x; }); for (auto& a : f) { s.t.push_back(a.p); s.lit.push_back(a.l); } return s;
}
void gunIcon(int id, vec2 c, float wide, float tall, vec4 col) { const Side& s = side(id); if (s.t.empty()) { ui::circle(c.x - wide * .08f, c.y, tall * .34f, col); ui::rect(c.x - wide * .08f - tall * .30f, c.y - tall * .30f, tall * .62f, tall * .20f, col); return; } const vec2 z = s.mx - s.mn, m = (s.mx + s.mn) * .5f; const float k = std::min(wide / z.x, tall / z.y); for (size_t i = 0; i < s.t.size(); i++) ui::triangle(c + (s.t[i][0] - m) * k, c + (s.t[i][1] - m) * k, c + (s.t[i][2] - m) * k, vec4(vec3(col) * s.lit[i], col.a)); }
void thingIcon(int k, vec2 c, float r, vec4 col) {
    switch (k) {
    case 0: ui::rect(c.x - r * .42f, c.y - r * .5f, r * .84f, r * 1.15f, col); ui::triangle(c + vec2(-r * .42f, -r * .5f), c + vec2(-r, 0), c + vec2(-r * .42f, r * .1f), col); ui::triangle(c + vec2(r * .42f, -r * .5f), c + vec2(r, 0), c + vec2(r * .42f, r * .1f), col); break;
    case 1: ui::circle(c.x - r * .1f, c.y, r * .55f, col); ui::rect(c.x - r * .75f, c.y + r * .12f, r * 1.75f, r * .22f, col); break;
    case 2: ui::rect(c.x - r * .95f, c.y - r * .28f, r * .8f, r * .5f, col); ui::rect(c.x + r * .15f, c.y - r * .28f, r * .8f, r * .5f, col); ui::rect(c.x - r * .2f, c.y - r * .22f, r * .4f, r * .12f, col); break;
    case 3: ui::rect(c.x - r * .55f, c.y - r * .7f, r * 1.1f, r * .8f, col); ui::triangle(c + vec2(-r * .55f, r * .1f), c + vec2(r * .55f, r * .1f), c + vec2(0, r * .85f), col); break;
    default: ui::rect(c.x - r * .6f, c.y - r * .35f, r * 1.2f, r * 1.05f, col); ui::ring(c.x, c.y - r * .4f, r * .42f, col); }
}
void dressAs(Outfit& o, const Outfit& w) { o.shirt = w.shirt; o.pants = w.pants; o.shoes = w.shoes; o.shirt2 = w.shirt2; o.top = w.top; o.bottom = w.bottom; o.shoe = w.shoe; o.looks.pattern = w.looks.pattern; o.looks.loose = w.looks.loose; }
}
std::string Game::itemName(const std::string& id) { std::string n = id; for (char& c : n) if (c == '_') c = ' '; if (!n.empty()) n[0] = (char)toupper(n[0]); return n; }
std::vector<std::string> Game::pockets() const { std::vector<std::string> v; for (auto& [id, n] : hood.bag) if (n > 0) v.push_back(id); return v; }

// What a thing does, at once: GPT's numbers, his effects.
void Game::consume(const std::string& id) {
    const auto it = cityData.places.items.find(id); if (it == cityData.places.items.end() || hood.bag[id] <= 0) return; const auto& b = it->second.buff; if (b.stat == "health" && playerHealth >= 99.5f) { showToast("You're healthy", 1.4f); return; }
    --hood.bag[id]; hood.buffs[b.stat] = b; if (b.stat == "health") playerHealth = std::min(100.f, playerHealth + b.amount); if (b.stat == "stamina") player.endurance = std::min(1.f, player.endurance + b.amount * .06f);
    char t[96]; snprintf(t, sizeof t, b.stat == "health" ? "%s: +%d health" : b.stat == "focus" ? "%s: %d%% steadier aim for a while" : b.stat == "stamina" ? "%s: catches his breath, +%d" : "%s", itemName(id).c_str(), b.amount); showToast(t, 2.2f); if (audioOk) audio.playUI(Sfx::Click, .7f, .8f);
}
float Game::focus() const { const auto it = hood.buffs.find("focus"); return it == hood.buffs.end() ? 1.f : 1.f - saturate(it->second.amount / 100.f); }

void Game::wheelTake() {
    Wheel& w = wheel; if (w.pick < 0) return;
    if (w.tab == 0) { const int id = w.gun[w.pick]; if (id >= 0 && !(id != W_FIST && arsenal.total(id) <= 0)) { if (id != arsenal.current && arsenal.equip(id, false) && audioOk) audio.playUI(Sfx::Rack, .5f, 1.1f); } else if (id >= 0) showToast("No ammo for it", 1.5f); return; }
    Outfit& o = player.outfit; if (w.pick == 0) { Outfit now = o; dressAs(o, closet.ready ? closet.other : player.ownLook); closet.other = now; closet.ready = true; showToast("Changed clothes", 1.4f); }
    else if (w.pick == 1) { if (o.hat != HAT_NONE) { closet.hat = o.hat; closet.hatColor = o.hatColor; o.hat = HAT_NONE; } else if (closet.hat != HAT_NONE) { o.hat = closet.hat; o.hatColor = closet.hatColor; } else showToast("No hat: Shade Shack sells them", 2.f); }
    else if (w.pick == 2) { const int on = o.shades ? 1 : o.looks.glasses; if (on) { closet.glasses = on == 1 ? 1 : 2; o.shades = false; o.looks.glasses = 0; } else if (closet.glasses) { o.shades = closet.glasses == 1; o.looks.glasses = closet.glasses == 2; } else showToast("No glasses: Shade Shack sells them", 2.f); }
    else if (w.pick == 3) { if (playerArmor > .5f) { closet.armor = playerArmor; playerArmor = 0; showToast("Armor off", 1.4f); } else if (closet.armor > .5f) { playerArmor = closet.armor; closet.armor = 0; showToast("Armor on", 1.4f); } else showToast("No armor: the gun shop sells it", 2.f); }
    else { const auto v = pockets(); if (v.empty()) showToast("Your pockets are empty: shops sell things to go", 2.2f); else consume(v[std::clamp(w.item, 0, (int)v.size() - 1)]); }
}

// Before anything else uses the controls. Returns how fast time runs.
float Game::updateWheel(float dt) {
    Actions& a = input->a; Wheel& w = wheel; hood.tick(dt); const bool can = !current && !paused && !showMap && shopOpen < 0 && !garage.open && !dev.open && wastedTimer < 0 && bustedTimer < 0 && !tumble.down && transfer.remaining <= 0 && !flight.active && !grapple.on && heist.act.what == 0 && payday.act.what == 0;
    static const char* test = getenv("BK_WHEEL"); int tab = 0, pick = 0, all = 0; if (test && sscanf(test, "%d,%d,%d", &tab, &pick, &all) >= 1 && gameTime > .6) { a.wheelHeld = true; if (all && hood.bag.empty()) { for (int i = 1; i < W_COUNT; i++) arsenal.give(i, 40); for (auto& [id, _] : cityData.places.items) hood.bag[id] = 2; hood.quick = {"coffee", "burger"}; } } // debug: "page,segment,everything" keeps it open
    if (!w.open && can && !a.wheelHeld) for (int k = 0; k < 2; k++) if (a.quickUse == k + 1) { if (hood.quick[k].empty()) showToast("Nothing kept for quick use", 1.6f); else if (hood.bag[hood.quick[k]] <= 0) showToast("None left", 1.4f); else consume(hood.quick[k]); }
    if (can && a.wheelHeld && !w.open) { w.open = true; w.point = vec2(0); w.pick = -1; w.item = 0; for (int g = 0; g < NG; g++) { int best = -1; for (int id : GUNS[g].ids) if (arsenal.owned[id] && (best < 0 || id == arsenal.current || (w.gun[g] == id && best != arsenal.current))) best = id; w.gun[g] = best; } if (test) { w.tab = tab; } }
    if (w.open && (!a.wheelHeld || !can)) { if (can) wheelTake(); w.open = false; a.firePressed = false; }
    w.show += ((w.open ? 1.f : 0.f) - w.show) * expDecay(16.f, dt); if (!w.open) return 1.f;
    const int n = w.tab ? NT : NG; if (a.wheelTab) { w.tab ^= 1; w.point = vec2(0); w.pick = -1; if (audioOk) audio.playUI(Sfx::Click, .5f, 1.2f); return .2f; }
    if (glm::length(a.lookStick) > .45f) w.point = glm::normalize(a.lookStick); else if (glm::length(a.move) > .6f && input->lastDevice == InputDevice::Gamepad) w.point = glm::normalize(vec2(a.move.x, -a.move.y)); else { w.point += a.lookDelta * 9.f; if (const float l = glm::length(w.point); l > 1) w.point /= l; }
    if (test) w.point = {std::sin((pick + .5f) / n * 2 * PI), -std::cos((pick + .5f) / n * 2 * PI)};
    const int was = w.pick; if (glm::length(w.point) > .35f) w.pick = (int)(std::fmod(std::atan2(w.point.x, -w.point.y) + 2 * PI, 2 * PI) / (2 * PI) * n) % n; if (w.pick != was && audioOk && !test) audio.playUI(Sfx::Click, .35f, 1.5f);
    const int by = (a.wheelNext || a.weaponNext ? 1 : 0) - (a.wheelPrev || a.weaponPrev ? 1 : 0); if (by && w.pick >= 0) { if (w.tab == 0) { const auto& ids = GUNS[w.pick].ids; int i = (int)(std::find(ids.begin(), ids.end(), w.gun[w.pick]) - ids.begin()); for (size_t k = 0; k < ids.size(); k++) { i = (i + by + (int)ids.size()) % (int)ids.size(); if (arsenal.owned[ids[i]]) { w.gun[w.pick] = ids[i]; break; } } } else if (w.pick == 4) { const int m = (int)pockets().size(); if (m) w.item = (w.item + by + m) % m; } }
    if (a.quickUse && w.tab == 1 && w.pick == 4) { const auto v = pockets(); if (!v.empty()) { const int k = a.quickUse - 1; hood.quick[k] = v[std::clamp(w.item, 0, (int)v.size() - 1)]; if (hood.quick[1 - k] == hood.quick[k]) hood.quick[1 - k].clear(); showToast(itemName(hood.quick[k]) + (k ? ": quick use 2" : ": quick use 1"), 1.6f); } }
    a.lookDelta = a.lookStick = vec2(0); if (input->lastDevice == InputDevice::Gamepad) a.move = vec2(0); a.fire = a.firePressed = a.aim = a.jumpPressed = a.coverPressed = a.reloadPressed = a.enterExitPressed = a.weaponNext = a.weaponPrev = a.choiceA = a.choiceB = a.resetVehiclePressed = a.mapPressed = a.timeSkip = a.fpsTogglePressed = false; a.weaponSlot = -1; return .2f;
}

void Game::drawWheel(float W, float H, float s) const {
    const Wheel& w = wheel; if (w.show < .02f) return; const float k = w.show; const vec2 c(W * .5f, H * .5f); const float r1 = 330 * s * (.9f + .1f * k), r0 = 150 * s; const int n = w.tab ? NT : NG; const vec4 white(1, 1, 1, k), soft(.72f, .78f, .86f, k), pink(1, .4f, .7f, k); ui::rect(0, 0, W, H, vec4(.01f, .01f, .03f, .45f * k));
    for (int i = 0; i < n; i++) { const float a0 = i * 2 * PI / n + .012f, a1 = (i + 1) * 2 * PI / n - .012f, m = (a0 + a1) * .5f; const bool on = w.pick == i; const int id = w.tab ? 0 : w.gun[i]; const bool have = w.tab || id >= 0; ui::sector(c, r0, r1 + (on ? 10 * s : 0), a0, a1, on ? vec4(.95f, .34f, .62f, .80f * k) : vec4(.05f, .06f, .10f, (have ? .78f : .45f) * k)); const vec2 p = c + vec2(std::sin(m), -std::cos(m)) * ((r0 + r1) * .5f); const vec4 ink = have ? white : vec4(.5f, .55f, .62f, .6f * k);
        if (w.tab == 0) { if (have) { gunIcon(id, p - vec2(0, 10 * s), 128 * s, 58 * s, ink); const int all = (int)GUNS[i].ids.size(); int own = 0, at = 0; for (int q : GUNS[i].ids) { if (!arsenal.owned[q]) continue; if (q == id) at = own; own++; } ui::text(p.x, p.y + 27 * s, GUNS[i].name, 14 * s, ink, 1, false); if (id != W_FIST) { char b[40]; snprintf(b, sizeof b, "%d", arsenal.total(id)); ui::text(p.x, p.y + 45 * s, b, 13 * s, arsenal.total(id) ? soft : vec4(1, .5f, .4f, k), 1, false); } if (own > 1) for (int q = 0; q < own; q++) ui::circle(p.x + (q - (own - 1) * .5f) * 11 * s, p.y - 48 * s, (q == at ? 4.f : 2.6f) * s, q == at ? white : soft); (void)all; } else { ui::text(p.x, p.y - 4 * s, GUNS[i].name, 14 * s, ink, 1, false); ui::text(p.x, p.y + 14 * s, "none", 12 * s, ink, 1, false); } }
        else { const Outfit& o = player.outfit; const bool worn = i == 0 ? true : i == 1 ? o.hat != HAT_NONE : i == 2 ? o.shades || o.looks.glasses : i == 3 ? playerArmor > .5f : !pockets().empty(), got = worn || (i == 1 && closet.hat != HAT_NONE) || (i == 2 && closet.glasses) || (i == 3 && closet.armor > .5f); thingIcon(i, p - vec2(0, 14 * s), 30 * s, worn ? white : got ? soft : vec4(.5f, .55f, .62f, .5f * k)); ui::text(p.x, p.y + 30 * s, THINGS[i], 15 * s, ink, 1, false); int many = 0; for (auto& [_, q] : hood.bag) many += q; char b[40]; snprintf(b, sizeof b, "%d", many); ui::text(p.x, p.y + 50 * s, i == 0 ? "change" : i == 4 ? b : worn ? i == 3 ? (snprintf(b, sizeof b, "on, %d%%", (int)playerArmor), b) : "on" : got ? "off" : "none", 12 * s, soft, 1, false); } }
    // the two pages
    const char* T[] = {"WEAPONS", "ITEMS"}; for (int i = 0; i < 2; i++) { const float x = c.x + (i ? 8 : -168) * s, y = c.y - r1 - 64 * s; ui::rect(x, y, 160 * s, 36 * s, w.tab == i ? vec4(.95f, .34f, .62f, .85f * k) : vec4(.05f, .06f, .10f, .78f * k)); ui::text(x + 80 * s, y + 10 * s, T[i], 18 * s, white, 1, false); }
    // in the middle: what is pointed at
    std::string name, sub; if (w.pick >= 0 && w.tab == 0) { const int id = w.gun[w.pick]; if (id >= 0) { name = WEAPONS[id].name; if (id != W_FIST) { char b[64]; snprintf(b, sizeof b, "%d in it, %d to spare", arsenal.clip[id], arsenal.reserve[id]); sub = b; std::string m; if (arsenal.mods[id] & armory::Suppressor) m += "Suppressor  "; if (arsenal.mods[id] & armory::Optic) m += "Sight  "; if (arsenal.mods[id] & armory::Extended) m += "Long mag"; if (!m.empty()) ui::text(c.x, c.y + 44 * s, m.c_str(), 12 * s, soft, 1, false); } } else { name = GUNS[w.pick].name; sub = "None yet"; } }
    else if (w.pick >= 0) { name = THINGS[w.pick]; if (w.pick == 4) { const auto v = pockets(); if (v.empty()) sub = "Empty"; else { const auto& id = v[std::clamp(w.item, 0, (int)v.size() - 1)]; const auto& it = cityData.places.items.at(id); name = itemName(id) + " x" + std::to_string(hood.bag.at(id)); sub = "+" + std::to_string(it.buff.amount) + " " + it.buff.stat; ui::text(c.x, c.y + 44 * s, input->lastDevice == InputDevice::Gamepad ? "X, Y: keep for quick use" : "7, 8: keep for quick use", 12 * s, soft, 1, false); } } }
    else { name = w.tab ? "Items" : "Weapons"; sub = input->lastDevice == InputDevice::Gamepad ? "RB other page, D-pad next one" : input->lastDevice == InputDevice::Touch ? "Slide, then let go" : "Q other page, wheel next one"; }
    const float fit = std::min(1.f, 2 * (r0 - 22 * s) / std::max(1.f, ui::textWidth(name.c_str(), 24 * s))); ui::circle(c.x, c.y, r0 - 6 * s, vec4(.04f, .05f, .08f, .82f * k)); ui::text(c.x, c.y - 24 * s, name.c_str(), 24 * s * fit, white, 1, false); ui::text(c.x, c.y + 12 * s, sub.c_str(), 15 * s, soft, 1, false);
    for (int q = 0; q < 2; q++) { const float x = c.x + (q ? 12 : -192) * s, y = c.y + r1 + 24 * s; ui::rect(x, y, 180 * s, 46 * s, vec4(.05f, .06f, .10f, .78f * k)); const bool pad = input->lastDevice == InputDevice::Gamepad; ui::text(x + 12 * s, y + 14 * s, pad ? q ? "Y" : "X" : q ? "8" : "7", 18 * s, pink, 0, false); const auto& id = hood.quick[q]; const auto it = hood.bag.find(id); ui::text(x + 38 * s, y + 15 * s, id.empty() ? "Quick use" : (itemName(id) + " x" + std::to_string(it == hood.bag.end() ? 0 : it->second)).c_str(), 15 * s, id.empty() ? soft : white, 0, false); }
}
