// The World Builder's tools for water and plants. What is drawn goes into builder::Layer like everything else, so it is undone, saved
// and sent the same way; the generator digs the ground and finds the places for the trees (world/nature.inl).
#include "editor/editor.h"
#include "world/water_shape.h"
#include <imgui.h>
#include <algorithm>

namespace {
constexpr uint32_t TEAL = IM_COL32(92, 240, 218, 255), RED = IM_COL32(255, 80, 70, 255), AMBER = IM_COL32(255, 196, 80, 255), WHITE = IM_COL32(240, 246, 250, 255), BLUE = IM_COL32(110, 190, 255, 255);
bool pressed(const char* s, bool on, ImVec2 size = {0, 0}) { if (on) ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.13f, 0.46f, 0.45f, 1)); const bool b = ImGui::Button(s, size); if (on) ImGui::PopStyleColor(); return b; }
void soft(const char* s) { ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.66f, 0.72f, 0.80f, 1)); ImGui::TextWrapped("%s", s); ImGui::PopStyleColor(); }
void tip(const char* s) { if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort)) ImGui::SetTooltip("%s", s); }
const char* const KIND[3][2] = {{"Lake", "Click its corners, and the first one again to close it. The edge is rounded"}, {"Creek or canal", "Click along the middle; Enter finishes. It flows the way you draw it"}, {"Marsh patch", "One click, one shallow pool"}};
const char* const PRESET[4][2] = {{"marsh_tannic", "Marsh, brown"}, {"canal_murky", "Canal, murky green"}, {"ocean_coastal", "Coast, turquoise"}, {"pool_clear", "Clear"}};
const char* const BIOME[4][2] = {{"glades_marsh", "Glades marsh"}, {"coastal_isla", "Coast"}, {"city_suburb", "City and suburb"}, {"observatory_hill", "Hills"}};
MapEdits::Water asEdit(const builder::WaterRow& w) { MapEdits::Water o{w.id, w.preset, w.spline, w.channel, w.over, w.carve, w.bank, {}}; for (auto& n : w.nodes) o.nodes.push_back({{n[0], n[1]}, n[2], n[3], n[4], n[5]}); return o; }
}

builder::WaterRow* Editor::water() { for (auto& w : layer.waters) if (w.id == waterPicked) return &w; return nullptr; }

void Editor::waterDraw(const builder::WaterRow& w, uint32_t col, bool closed, bool boats) {
    if (w.nodes.size() < 2 || (!w.spline && closed && w.nodes.size() < 3)) return; const auto b = waterBody(asEdit(w)); const auto& N = b.nodes; const size_t n = N.size();
    if (!w.spline) { for (size_t i = 0; i + (closed ? 0 : 1) < n; i++) { const auto &p = N[i], &q = N[(i + 1) % n]; line({p.p.x, p.y + .12f, p.p.z}, {q.p.x, q.y + .12f, q.p.z}, col, 2.5f); } return; }
    auto side = [&](size_t i) { const auto &a = N[i ? i - 1 : 0], &c = N[std::min(i + 1, n - 1)]; const vec2 d = glm::normalize(vec2(c.p.x - a.p.x, c.p.z - a.p.z) + vec2(1e-5f, 0)); return vec2(-d.y, d.x); };
    for (size_t i = 0; i + 1 < n; i++) { const vec2 s0 = side(i), s1 = side(i + 1); const auto &p = N[i], &q = N[i + 1];
        for (float k : {-.5f, .5f}) line({p.p.x + s0.x * p.width * k, p.y + .12f, p.p.z + s0.y * p.width * k}, {q.p.x + s1.x * q.width * k, q.y + .12f, q.p.z + s1.y * q.width * k}, col, 2.5f);
        if (i % 6 == 3 && p.speed > .02f) { const vec2 f(s0.y, -s0.x), at(p.p.x, p.p.z), t = at + f * 2.2f; for (float k : {-1.f, 1.f}) line({t.x, p.y + .2f, t.y}, {at.x + s0.x * k * 1.2f, p.y + .2f, at.y + s0.y * k * 1.2f}, WHITE, 2); } // the way it flows
        if (!boats) continue; // the part a boat keeps to, and whatever hangs or narrows over it
        const float beam = 3.f, open = std::min(p.width, q.width) * .6f; float high = 99; const vec3 from(p.p.x, p.y + .2f, p.p.z); for (float k : {-.25f, 0.f, .25f}) { const RayHit h = game.physics.castRay(from + vec3(s0.x, 0, s0.y) * (open * k), vec3(0, 1, 0), 40, true); if (h.hit) high = std::min(high, h.fraction * 40.f + .2f); }
        const bool shut = high < 3.5f || open < beam + 1 || std::min(p.depth, q.depth) < 1.5f, tight = high < 5.5f || open < beam + 2.5f; const uint32_t c = shut ? RED : tight ? AMBER : TEAL;
        for (float k : {-.3f, .3f}) line({p.p.x + s0.x * p.width * k, p.y + .3f, p.p.z + s0.y * p.width * k}, {q.p.x + s1.x * q.width * k, q.y + .3f, q.p.z + s1.y * q.width * k}, c, shut || tight ? 4.f : 2.f);
        if (shut && i % 5 == 0) line({p.p.x - s0.x * p.width * .3f, p.y + .3f, p.p.z - s0.y * p.width * .3f}, {p.p.x + s0.x * p.width * .3f, p.y + .3f, p.p.z + s0.y * p.width * .3f}, RED, 3); }
}

void Editor::waterDone() {
    builder::WaterRow w = pond; w.spline = waterShape == 1; if (!w.spline) w.channel = false; if (w.nodes.size() < (w.spline ? 2u : 3u)) { say(w.spline ? "A creek needs two points" : "A lake needs three corners"); return; }
    if (!w.spline) for (auto& n : w.nodes) { n[3] = w.nodes[0][3]; n[4] = w.nodes[0][4]; } w.id = newId("w"); remember(); layer.waters.push_back(w); pond.nodes.clear(); waterPicked = w.id; changed(); say("Digging. Ctrl+Z fills it in again");
}

void Editor::waterTool() {
    ImGuiIO& io = ImGui::GetIO(); const vec2 m(io.MousePos.x, io.MousePos.y); const bool over = !io.WantCaptureMouse; const Hit g = over ? ground(ray(m)) : Hit{}; const auto& D = game.world.data; auto* d = ImGui::GetBackgroundDrawList();
    for (auto& w : layer.waters) waterDraw(w, w.id == waterPicked ? TEAL : BLUE, true, w.channel);
    if (builder::WaterRow* w = water(); w && pond.nodes.empty()) { // its points, to be pulled about; the first also up and down
        for (size_t i = 0; i < w->nodes.size(); i++) { vec2 q; if (!onScreen({w->nodes[i][0], w->nodes[i][4] + .2f, w->nodes[i][1]}, q)) continue; const bool hot = waterNode == (int)i || (waterNode < 0 && over && glm::length(q - m) < 12 * ui); d->AddCircleFilled({q.x, q.y}, (hot ? 9 : 7) * ui, IM_COL32(10, 14, 20, 230)); d->AddCircleFilled({q.x, q.y}, (hot ? 7 : 5) * ui, hot ? WHITE : TEAL); if (hot && waterNode < 0 && ImGui::IsMouseClicked(0)) { if (io.KeyAlt && w->nodes.size() > (w->spline ? 2u : 3u)) { remember(); w->nodes.erase(w->nodes.begin() + i); changed(); return; } waterNode = (int)i; waterBefore = layer; } }
        if (waterNode < 0) { vec2 c(0); for (auto& n : w->nodes) c += vec2(n[0], n[1]) / (float)w->nodes.size(); vec2 q, foot; const float y = w->nodes[0][4]; if (onScreen({c.x, y + 4, c.y}, q) && onScreen({c.x, y, c.y}, foot)) { const bool hot = over && glm::length(q - m) < 13 * ui; d->AddLine({foot.x, foot.y}, {q.x, q.y}, AMBER, 2 * ui); d->AddCircleFilled({q.x, q.y}, 9 * ui, IM_COL32(10, 14, 20, 230)); d->AddTriangleFilled({q.x, q.y - 7 * ui}, {q.x + 5 * ui, q.y - ui}, {q.x - 5 * ui, q.y - ui}, hot ? WHITE : AMBER); d->AddTriangleFilled({q.x, q.y + 7 * ui}, {q.x - 5 * ui, q.y + ui}, {q.x + 5 * ui, q.y + ui}, hot ? WHITE : AMBER); if (hot) ImGui::SetTooltip("The surface, %.1f m. Pull it up or down", y); if (hot && ImGui::IsMouseClicked(0)) { waterNode = 1000; waterBefore = layer; } } }
        if (waterNode >= 0) { if (waterNode == 1000) { vec2 a, b; const vec3 at(w->nodes[0][0], w->nodes[0][4], w->nodes[0][1]); if (onScreen(at, a) && onScreen(at + vec3(0, 1, 0), b)) { const float dy = -io.MouseDelta.y / std::max(2.f, std::fabs(a.y - b.y)); for (auto& n : w->nodes) n[4] = clampf(n[4] + dy, -1.5f, 55.f); } ImGui::SetTooltip("Surface at %.1f m", w->nodes[0][4]); } else if (g.on) { w->nodes[waterNode][0] = g.at.x; w->nodes[waterNode][1] = g.at.z; }
            if (ImGui::IsMouseReleased(0)) { waterNode = -1; past.push_back(waterBefore); ahead.clear(); changed(); } return; }
        if (over) for (size_t i = 0; i < w->nodes.size(); i++) { vec2 q; if (onScreen({w->nodes[i][0], w->nodes[i][4] + .2f, w->nodes[i][1]}, q) && glm::length(q - m) < 12 * ui) return; } }
    if (!over) return; const float land = g.on ? D.heightAt(g.at.x, g.at.z) : 0; const float level = pond.nodes.empty() ? (waterAuto ? std::max(land - .15f, .15f) : pond.nodes.empty() ? surfaceWish : 0) : pond.nodes[0][4];
    if (waterShape == 2) { builder::WaterRow s = pond; s.spline = s.channel = false; s.nodes.clear(); if (!g.on) return; const uint32_t seed = (uint32_t)layer.waters.size() * 7919u + 13; for (int i = 0; i < 9; i++) { const float a = i * 2 * PI / 9, r = stampR * (.68f + .5f * (((seed >> i) * 37 + i * 53) % 17) / 17.f); s.nodes.push_back({g.at.x + std::cos(a) * r * 1.25f, g.at.z + std::sin(a) * r, 0, .55f, level, 0}); } waterDraw(s, TEAL, true, false); if (ImGui::IsMouseClicked(0)) { s.id = newId("w"); remember(); layer.waters.push_back(s); changed(); } return; }
    builder::WaterRow show = pond; show.spline = waterShape == 1; if (g.on) show.nodes.push_back({g.at.x, g.at.z, wish[0], wish[1], show.spline ? std::min(level, pond.nodes.empty() ? level : pond.nodes.back()[4]) : level, show.spline ? wish[2] : 0.f}); waterDraw(show, TEAL, show.nodes.size() > 3, show.spline && pond.channel);
    vec2 first; const bool close = waterShape == 0 && pond.nodes.size() >= 3 && onScreen({pond.nodes[0][0], pond.nodes[0][4] + .2f, pond.nodes[0][1]}, first) && glm::length(first - m) < 13 * ui; if (!pond.nodes.empty() && onScreen({pond.nodes[0][0], pond.nodes[0][4] + .2f, pond.nodes[0][1]}, first)) { d->AddCircle({first.x, first.y}, 9 * ui, close ? WHITE : TEAL, 0, 2.5f * ui); }
    if (ImGui::IsKeyPressed(ImGuiKey_Backspace, false) && !pond.nodes.empty()) pond.nodes.pop_back(); if (ImGui::IsKeyPressed(ImGuiKey_Enter, false) || (close && ImGui::IsMouseClicked(0))) { waterDone(); return; } if (ImGui::IsMouseClicked(1) && !pond.nodes.empty()) { waterDone(); return; }
    if (g.on && ImGui::IsMouseClicked(0)) { if (pond.nodes.empty()) for (auto& w : layer.waters) if (builder::nature::shape(waterBody(asEdit(w)), {g.at.x, g.at.z}).inset > 0) { waterPicked = w.id; return; } pond.nodes.push_back(show.nodes.back()); waterPicked.clear(); }
}

void Editor::waterPanel() {
    if (mode != Mode::Water) return; const ImVec2 at = ImGui::GetMainViewport()->Pos; ImGui::SetNextWindowPos({at.x + ImGui::GetIO().DisplaySize.x * 0.19f + 14 * ui, at.y + 62 * ui}, ImGuiCond_FirstUseEver); ImGui::SetNextWindowSize({290 * ui, 0}); ImGui::Begin("Water", nullptr, ImGuiWindowFlags_NoDocking | ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoResize);
    builder::WaterRow* w = pond.nodes.empty() ? water() : nullptr; const float wide = ImGui::GetContentRegionAvail().x;
    if (!w) for (int i = 0; i < 3; i++) { if (pressed(KIND[i][0], waterShape == i, {wide, 0})) { waterShape = i; pond.nodes.clear(); } tip(KIND[i][1]); } else { ImGui::TextUnformatted(w->spline ? "This creek" : "This lake"); ImGui::SameLine(wide - 90 * ui); if (ImGui::SmallButton("New one")) waterPicked.clear(); }
    ImGui::Separator(); builder::WaterRow& e = w ? *w : pond; const builder::Layer was = layer; bool touched = false; static bool editing = false; static builder::Layer before; ImGui::PushItemWidth(-96 * ui);
    const char* name = ""; for (auto& p : PRESET) if (e.preset == p[0]) name = p[1]; if (ImGui::BeginCombo("Kind", name)) { for (auto& p : PRESET) if (ImGui::Selectable(p[1], e.preset == p[0])) { e.preset = p[0]; touched = true; } ImGui::EndCombo(); }
    auto slide = [&](const char* label, int k, float lo, float hi, const char* fmt, float& own) { float v = w ? w->nodes[0][k] : own; const float from = v; const bool hit = ImGui::SliderFloat(label, &v, lo, hi, fmt); if (hit && v != from) { if (w) { if (!editing) { before = was; editing = true; } for (auto& n : w->nodes) n[k] = k == 4 ? n[k] + (v - from) : v; } else { own = v; for (auto& n : pond.nodes) n[k] = k == 4 ? n[k] + (v - from) : v; } } };
    const bool line_ = w ? w->spline : waterShape == 1; if (waterShape != 2 || w) slide("Depth", 3, .3f, 12, "%.1f m", wish[1]); if (line_) { slide("Width", 2, 3, 80, "%.0f m", wish[0]); slide("Flow", 5, 0, 3, "%.1f m/s", wish[2]); } if (!w && waterShape == 2) ImGui::SliderFloat("Size", &stampR, 6, 45, "%.0f m");
    if (!w) { ImGui::Checkbox("Level with the ground", &waterAuto); tip("The surface lies just under the ground where you begin"); } if (w || !waterAuto) slide("Surface", 4, -1, 50, "%.1f m", surfaceWish);
    if (float v = e.bank; ImGui::SliderFloat("Banks", &v, .08f, 1.5f, v < .25f ? "gentle" : v < .7f ? "natural" : "steep")) { if (w && !editing) { before = was; editing = true; } e.bank = v; }
    ImGui::PopItemWidth(); auto box = [&](const char* label, bool& v, const char* say_) { if (ImGui::Checkbox(label, &v)) touched = true; tip(say_); }; box("Dig the basin", e.carve, "Shapes the ground to hold it. Off: only the surface, over whatever is there"); bool keep = !e.over; if (ImGui::Checkbox("Protect roads, buildings, tunnels", &keep)) { e.over = !keep; touched = true; } tip("They stay dry, and the ground under them stays"); if (line_) box("Boats can use it", e.channel, "Shows the lane they keep to: red where a bridge is too low, or it is too narrow or too shallow. Boats want 1.5 m of water, 7 m of width and 3.5 m of air");
    if (w && touched) { past.push_back(was); past.back().waters = was.waters; ahead.clear(); changed(); } if (editing && !ImGui::IsAnyItemActive()) { editing = false; past.push_back(before); ahead.clear(); changed(); }
    if (w) { ImGui::Separator(); soft("Pull its points. Alt+click takes one out. The amber arrows lift the surface."); if (ImGui::Button("Take it away")) { remember(); const std::string id = w->id; std::erase_if(layer.waters, [&](auto& a) { return a.id == id; }); waterPicked.clear(); changed(); } }
    else { ImGui::Separator(); soft(KIND[waterShape][1]); if (pond.nodes.size() > 1 && ImGui::Button("Finish")) waterDone(); if (!layer.waters.empty()) soft("Click one that is there to change it."); } ImGui::End();
}

void Editor::foliageTool() {
    ImGuiIO& io = ImGui::GetIO(); const vec2 m(io.MousePos.x, io.MousePos.y); const bool over = !io.WantCaptureMouse; const Hit g = over ? ground(ray(m)) : Hit{}; const auto& D = game.world.data; const bool thin = plants.erase || io.KeyShift || ImGui::IsMouseDown(1); float& R = plants.radius;
    if (over && ImGui::IsKeyPressed(ImGuiKey_LeftBracket)) R = std::max(3.f, R * .87f); if (over && ImGui::IsKeyPressed(ImGuiKey_RightBracket)) R = std::min(120.f, R * 1.15f);
    if (g.on) { vec3 last(0); for (int i = 0; i <= 48; i++) { const float a = i * PI / 24; const vec2 p(g.at.x + std::cos(a) * R, g.at.z + std::sin(a) * R); const vec3 q(p.x, std::max(D.heightAt(p.x, p.y), 0.f) + .4f, p.y); if (i) line(last, q, thin ? RED : TEAL, 2.5f); last = q; } }
    if (!brushing.empty()) for (size_t i = 0; i + 1 < brushing.size(); i++) line({brushing[i].x, D.heightAt(brushing[i].x, brushing[i].y) + .6f, brushing[i].y}, {brushing[i + 1].x, D.heightAt(brushing[i + 1].x, brushing[i + 1].y) + .6f, brushing[i + 1].y}, thin ? RED : TEAL, 3);
    static int button = 0; for (int b : {0, 1}) if (g.on && ImGui::IsMouseClicked(b) && brushing.empty()) { button = b; brushing = {{g.at.x, g.at.z}}; } if (brushing.empty()) return; if (ImGui::IsKeyPressed(ImGuiKey_Escape, false)) { brushing.clear(); return; }
    if (g.on && ImGui::IsMouseDown(button) && glm::length(brushing.back() - vec2(g.at.x, g.at.z)) > std::max(2.f, R * .25f)) brushing.push_back({g.at.x, g.at.z});
    if (ImGui::IsMouseReleased(button)) { builder::FoliageRow f = plants; f.id = newId("f"); f.erase = plants.erase || io.KeyShift || button == 1; f.path.clear(); for (auto& p : brushing) f.path.push_back({p.x, p.y}); brushing.clear(); remember(); layer.foliage.push_back(f); changed(); say(f.erase ? "Thinned out. Ctrl+Z brings them back" : "Planted. Ctrl+Z takes them out"); }
}

void Editor::foliagePanel() {
    if (mode != Mode::Foliage) return; const ImVec2 at = ImGui::GetMainViewport()->Pos; ImGui::SetNextWindowPos({at.x + ImGui::GetIO().DisplaySize.x * 0.19f + 14 * ui, at.y + 62 * ui}, ImGuiCond_FirstUseEver); ImGui::SetNextWindowSize({290 * ui, 0}); ImGui::Begin("Plants", nullptr, ImGuiWindowFlags_NoDocking | ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoResize); const float half = (ImGui::GetContentRegionAvail().x - 6 * ui) * .5f;
    if (pressed("Plant", !plants.erase, {half, 0})) plants.erase = false; ImGui::SameLine(0, 6 * ui); if (pressed("Thin out", plants.erase, {half, 0})) plants.erase = true; tip("Or hold Shift, or use the right button. Takes the city's own trees as well"); ImGui::Separator(); ImGui::PushItemWidth(-96 * ui);
    const char* name = ""; for (auto& b : BIOME) if (plants.biome == b[0]) name = b[1]; if (ImGui::BeginCombo("Where", name)) { for (auto& b : BIOME) if (ImGui::Selectable(b[1], plants.biome == b[0])) plants.biome = b[0]; ImGui::EndCombo(); } { std::string s; for (auto& q : builder::nature::biomes.at(plants.biome)) { std::string k = q; std::replace(k.begin(), k.end(), '_', ' '); s += (s.empty() ? "" : ", ") + k; } soft(s.c_str()); }
    ImGui::SliderFloat("Brush", &plants.radius, 3, 120, "%.0f m"); tip("The keys [ and ] do it too"); float pc = plants.density * 100; if (ImGui::SliderFloat("Density", &pc, 5, 100, "%.0f%%")) plants.density = pc / 100; ImGui::SliderFloat("Apart", &plants.spacing, 1, 20, "%.1f m"); tip("No two closer together than this"); ImGui::DragFloatRange2("Size", &plants.smallest, &plants.biggest, .01f, .3f, 2.5f, "%.2f", "%.2f"); ImGui::SliderFloat("Slope", &plants.slope, 5, 70, "up to %.0f deg"); ImGui::PopItemWidth();
    ImGui::Checkbox("Only along the water", &plants.hug); tip("Reeds, mangroves and cypress within a few steps of a bank, never in a boat lane"); ImGui::Separator(); soft("Hold and drag. Roads, driveways, buildings and deep water are left free."); if (!layer.foliage.empty() && ImGui::Button("Take back the last stroke")) { remember(); layer.foliage.pop_back(); changed(); } ImGui::End();
}
