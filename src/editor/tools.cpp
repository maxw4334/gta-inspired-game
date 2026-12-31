// The World Builder's tools for the city itself: the bulldozer and the roads. What they change goes into builder::Layer; the
// generator builds the city round it (world/edits.inl).
#include "editor/editor.h"
#include <SDL3/SDL.h>
#include <imgui.h>
#include <algorithm>
#include <cstring>

using builder::V3;
namespace {
constexpr uint32_t TEAL = IM_COL32(92, 240, 218, 255), RED = IM_COL32(255, 80, 70, 255), AMBER = IM_COL32(255, 196, 80, 255), WHITE = IM_COL32(240, 246, 250, 255);
const char* const WHAT[] = {"Buildings", "Container yards", "Roads", "Trees, lamps, signs", "Placed by hand"};
vec3 v3(const V3& a) { return {a[0], a[1], a[2]}; }
quat turnOf(const V3& r) { return quat(glm::radians(v3(r))); }
float toLine(vec2 p, vec2 a, vec2 b) { const vec2 d = b - a; return glm::length(a + d * saturate(glm::dot(p - a, d) / std::max(glm::dot(d, d), 0.01f)) - p); }
bool pressed(const char* s, bool on, ImVec2 size = {0, 0}) { if (on) ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.13f, 0.46f, 0.45f, 1)); const bool b = ImGui::Button(s, size); if (on) ImGui::PopStyleColor(); return b; }
void soft(const char* s) { ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.66f, 0.72f, 0.80f, 1)); ImGui::TextWrapped("%s", s); ImGui::PopStyleColor(); }
}

void Editor::setMode(Mode m) { mode = m; holding.clear(); noting = false; bends.clear(); boxing = false; aimed.clear(); if (m != Mode::Select) pick = Pick::None; }
float Editor::groundAt(vec2 p) { const RayHit h = game.physics.castRay(vec3(p.x, 90, p.y), vec3(0, -1, 0), 140, true); return std::max(h.hit ? h.point.y : 0.f, WATER_LEVEL); }

// ------------------------------------------------------------------ the bulldozer
static bool already(const builder::Layer& l, const char* what, vec2 at) { for (auto& g : l.gone) if (g.what == what && glm::length(vec2(g.at[0], g.at[2]) - at) < (g.what == "prop" ? 0.4f : 1.f)) return true; return false; }

Editor::Target Editor::aim(const Ray& r, bool) const {
    Target best; float t = 1e9f; const auto& D = game.world.data; auto take = [&](float d, int what, int index, const std::string& id, vec3 at) { if (d >= 0 && d < t && (targets >> what & 1)) { t = d; best = {what, index, id, at}; } };
    for (auto& o : layer.objects) if (const auto* m = prefabs::model(o.prefab)) { const quat q = turnOf(o.rotation); const vec3 s = v3(o.scale), p = v3(o.position); if (m->boxes.empty()) take(rayBox(r.from, r.dir, p + q * ((m->mn + m->mx) * 0.5f * s), (m->mx - m->mn) * 0.5f * s, q), 4, -1, o.id, p); for (auto& b : m->boxes) take(rayBox(r.from, r.dir, p + q * (b.center * s), b.half * s, q * b.rot), 4, -1, o.id, p); }
    for (size_t i = 0; i < D.lots.size(); i++) { auto& l = D.lots[i]; if (l.gone || !l.what[0] || already(layer, "building", l.key)) continue; take(rayBox(r.from, r.dir, l.center, l.half, quat(1, 0, 0, 0)), strcmp(l.what, "Container yard") ? 0 : 1, (int)i, "", l.center); }
    if (targets & 8) { const float wide = std::max(0.25f, dist * 0.004f); for (auto& row : D.chunks) for (auto& c : row) for (auto& p : c.plants) { if (glm::length(p.pos - target) > 500) continue; bool own = false; for (auto& o : D.placed) own |= glm::length(o.pos - p.pos) < 0.5f; if (own || already(layer, "prop", {p.pos.x, p.pos.z})) continue; const float h = p.height * 0.5f, w = std::max(wide, p.height * 0.14f); take(rayBox(r.from, r.dir, p.pos + vec3(0, h, 0), vec3(w, h, w), quat(1, 0, 0, 0)) - 2.f, 3, 0, "", p.pos); }
        for (auto& l : game.world.lamps) { if (l.node >= 0 || l.gone || glm::length(l.pos - target) > 500 || already(layer, "prop", {l.pos.x, l.pos.z})) continue; const float h = l.height() * 0.5f; take(rayBox(r.from, r.dir, l.pos + vec3(0, h, 0), vec3(wide, h, wide), quat(1, 0, 0, 0)) - 2.f, 3, 1, "", l.pos); } }
    if (targets & 4 && r.dir.y < -0.01f) {
        auto over = [&](float y) { const float k = (y - r.from.y) / r.dir.y; return vec2(r.from.x + r.dir.x * k, r.from.z + r.dir.z * k); }; auto far_ = [&](float y) { return (y - r.from.y) / r.dir.y; };
        for (auto& q : layer.roads) { const RoadKind* K = roadKind(q.kind); const float w = K ? K->width * 0.5f : 5.f; for (size_t k = 0; k < q.points.size(); k++) { const vec2 a(q.points[k][0], q.points[k][2]), b = k + 1 < q.points.size() ? vec2(q.points[k + 1][0], q.points[k + 1][2]) : a; const float y = std::max(D.heightAt(a.x, a.y), 0.f) + q.points[k][1]; if (toLine(over(y), a, b) < (q.radius > 0 ? q.radius + 5.f : w)) take(far_(y) - 3.f, 2, -1, q.id, vec3(a.x, y, a.y)); } }
        for (size_t i = 0; i < D.streets.size(); i++) { auto& s = D.streets[i]; if (already(layer, "road", (s.a + s.b) * 0.5f)) continue; if (toLine(over(s.y), s.a, s.b) < s.width * 0.5f) take(far_(s.y), 2, (int)i, "", vec3((s.a.x + s.b.x) * 0.5f, s.y, (s.a.y + s.b.y) * 0.5f)); }
    }
    return best;
}
std::vector<Editor::Target> Editor::inBox(vec2 a, vec2 b) const {
    std::vector<Target> v; const vec2 lo = glm::min(a, b), hi = glm::max(a, b); const auto& D = game.world.data; auto in = [&](vec3 p) { vec2 q; return onScreen(p, q) && q.x >= lo.x && q.y >= lo.y && q.x <= hi.x && q.y <= hi.y; };
    if (targets & 16) for (auto& o : layer.objects) if (in(v3(o.position))) v.push_back({4, -1, o.id, v3(o.position)});
    if (targets & 3) for (size_t i = 0; i < D.lots.size(); i++) { auto& l = D.lots[i]; const int w = strcmp(l.what, "Container yard") ? 0 : 1; if (l.gone || l.fixed || !l.what[0] || !(targets >> w & 1) || already(layer, "building", l.key) || !in({l.center.x, l.center.y - l.half.y, l.center.z})) continue; v.push_back({w, (int)i, "", l.center}); }
    if (targets & 4) { for (auto& q : layer.roads) {
        // The halfway point by length is independent of sampling density.
        // Never use a shared endpoint to select a whole two-point road.
        if (q.points.empty()) continue;
        auto lengthAt = [&](size_t i) {
            vec3 d = v3(q.points[i]) - v3(q.points[i-1]);
            return glm::length(vec2(d.x,d.z));
        };
        float left = 0;
        for (size_t i=1; i<q.points.size(); ++i) left += lengthAt(i)*.5f;
        V3 m = q.points.front();
        for (size_t i=1; i<q.points.size(); ++i) {
            float span = lengthAt(i);
            if (left>span) { left-=span; continue; }
            const float t = span>0 ? left/span : 0;
            for (int j=0;j<3;++j)
                m[j]=q.points[i-1][j]+t*(q.points[i][j]-q.points[i-1][j]);
            break;
        }
        const vec3 p(m[0], std::max(D.heightAt(m[0],m[2]),0.f)+m[1], m[2]);
        if (in(p)) v.push_back({2,-1,q.id,p});
    }
    for (size_t i = 0; i < D.streets.size(); i++) { auto& s = D.streets[i]; const vec2 m = (s.a + s.b) * 0.5f; if (!s.fixed && !already(layer, "road", m) && in({m.x, s.y, m.y})) v.push_back({2, (int)i, "", vec3(m.x, s.y, m.y)}); } }
    if (targets & 8) { for (auto& row : D.chunks) for (auto& c : row) for (auto& p : c.plants) if (glm::length(p.pos - eye) < 1500 && in(p.pos) && !already(layer, "prop", {p.pos.x, p.pos.z})) { bool own = false; for (auto& o : D.placed) own |= glm::length(o.pos - p.pos) < 0.5f; if (!own) v.push_back({3, 0, "", p.pos}); } for (auto& l : game.world.lamps) if (l.node < 0 && !l.gone && glm::length(l.pos - eye) < 1500 && in(l.pos) && !already(layer, "prop", {l.pos.x, l.pos.z})) v.push_back({3, 1, "", l.pos}); }
    return v;
}
void Editor::outline(const Target& t, uint32_t col) const {
    const auto& D = game.world.data; auto strip = [&](vec3 a, vec3 b, float w) { const vec2 d = glm::normalize(vec2(b.x - a.x, b.z - a.z) + vec2(1e-4f, 0)); const vec3 s(-d.y * w, 0.4f, d.x * w), n(d.y * w, 0.4f, -d.x * w); line(a + s, b + s, col, 2.5f); line(a + n, b + n, col, 2.5f); };
    if (t.what <= 1 && t.index >= 0) { frameBox(D.lots[t.index].center, D.lots[t.index].half, quat(1, 0, 0, 0), col, 2.5f); return; }
    if (t.what == 2 && t.index >= 0) { auto& s = D.streets[t.index]; strip({s.a.x, s.y, s.a.y}, {s.b.x, s.y, s.b.y}, s.width * 0.5f); const vec2 d = glm::normalize(s.b - s.a), n = vec2(-d.y, d.x) * s.width * 0.5f; for (vec2 e : {s.a, s.b}) line({e.x + n.x, s.y + 0.4f, e.y + n.y}, {e.x - n.x, s.y + 0.4f, e.y - n.y}, col, 2.5f); return; }
    if (t.what == 2) { for (auto& q : layer.roads) if (q.id == t.id) { auto at = [&](const V3& p) { return vec3(p[0], std::max(D.heightAt(p[0], p[2]), 0.f) + p[1], p[2]); }; if (q.radius > 0) { const vec3 c(t.at.x, t.at.y + 0.5f, t.at.z); for (int k = 0; k < 40; k++) line(c + vec3(std::cos(k * PI / 20), 0, std::sin(k * PI / 20)) * (q.radius + 5), c + vec3(std::cos((k + 1) * PI / 20), 0, std::sin((k + 1) * PI / 20)) * (q.radius + 5), col, 2.5f); } else { const RoadKind* K = roadKind(q.kind); for (size_t k = 0; k + 1 < q.points.size(); k++) strip(at(q.points[k]), at(q.points[k + 1]), K ? K->width * 0.5f : 5); } } return; }
    if (t.what == 3) { frameBox(t.at + vec3(0, 2, 0), vec3(0.8f, 2, 0.8f), quat(1, 0, 0, 0), col, 2.f); return; }
    for (auto& o : layer.objects) if (o.id == t.id) if (const auto* m = prefabs::model(o.prefab)) { const quat q = turnOf(o.rotation); frameBox(v3(o.position) + q * ((m->mn + m->mx) * 0.5f * v3(o.scale)), (m->mx - m->mn) * 0.5f * v3(o.scale), q, col, 2.5f); }
}
void Editor::raze(const std::vector<Target>& t) {
    const auto& D = game.world.data; int n = 0; std::string no; const builder::Layer was = layer;
    for (auto& q : t) {
        if (q.what <= 1) { auto& l = D.lots[q.index]; if (l.fixed) { float d = 60; for (auto& a : D.landmarks) if (float k = glm::length(vec2(a.pos.x - l.center.x, a.pos.z - l.center.z)); k < d) { d = k; no = a.name + " stays: the game needs it"; } continue; } layer.gone.push_back({newId("g"), "building", {l.key.x, l.center.y, l.key.y}}); n++; }
        else if (q.what == 2 && q.index >= 0) { auto& s = D.streets[q.index]; if (s.fixed) { no = "The tunnel and the big bridges stay for now"; continue; } layer.gone.push_back({newId("g"), "road", {(s.a.x + s.b.x) * 0.5f, s.y, (s.a.y + s.b.y) * 0.5f}}); n++; }
        else if (q.what == 2) n += (int)std::erase_if(layer.roads, [&](auto& a) { return a.id == q.id; });
        else if (q.what == 3) { layer.gone.push_back({newId("g"), "prop", {q.at.x, q.at.y, q.at.z}}); n++; }
        else if (q.what == 4) n += (int)std::erase_if(layer.objects, [&](auto& a) { return a.id == q.id; });
    }
    if (n) { past.push_back(was); if (past.size() > 200) past.erase(past.begin()); ahead.clear(); changed(); } if (!no.empty()) say(no); else if (n) say(std::to_string(n) + (n == 1 ? " thing" : " things") + " bulldozed. Ctrl+Z brings them back");
}
void Editor::bulldozer() {
    ImGuiIO& io = ImGui::GetIO(); const vec2 m(io.MousePos.x, io.MousePos.y); const bool over = !io.WantCaptureMouse; auto* d = ImGui::GetBackgroundDrawList(); static bool down = false;
    if (over && ImGui::IsMouseClicked(0)) { down = true; boxFrom = m; boxing = false; } if (down && glm::length(m - boxFrom) > 8 * ui) boxing = true;
    if (boxing) { static vec2 last(-1); if (glm::length(m - last) > 2 || aimed.empty()) { aimed = inBox(boxFrom, m); last = m; } d->AddRectFilled({std::min(m.x, boxFrom.x), std::min(m.y, boxFrom.y)}, {std::max(m.x, boxFrom.x), std::max(m.y, boxFrom.y)}, IM_COL32(255, 70, 60, 40)); d->AddRect({std::min(m.x, boxFrom.x), std::min(m.y, boxFrom.y)}, {std::max(m.x, boxFrom.x), std::max(m.y, boxFrom.y)}, RED, 0, 0, 2 * ui); size_t k = 0; for (auto& t : aimed) if (k++ < 600) outline(t, RED); int many[5] = {}; for (auto& t : aimed) many[t.what]++; std::string s; for (int i = 0; i < 5; i++) if (many[i]) s += (s.empty() ? "" : "\n") + std::string(WHAT[i]) + ": " + std::to_string(many[i]); if (!s.empty()) ImGui::SetTooltip("%s", s.c_str());
        if (ImGui::IsKeyPressed(ImGuiKey_Escape, false)) { down = boxing = false; aimed.clear(); return; } }
    else if (over) { const Target t = aim(ray(m)); if (t.what >= 0) { const bool fixed = (t.what <= 1 && game.world.data.lots[t.index].fixed) || (t.what == 2 && t.index >= 0 && game.world.data.streets[t.index].fixed); outline(t, fixed ? AMBER : RED); std::string s = t.what <= 1 ? game.world.data.lots[t.index].what : t.what == 2 ? "Road" : t.what == 3 ? (t.index ? "Lamp or sign" : "Plant") : "Placed by hand"; ImGui::SetTooltip(fixed ? "%s: the game needs it" : "%s", s.c_str()); if (down && ImGui::IsMouseReleased(0)) raze({t}); } }
    if (down && !ImGui::IsMouseDown(0)) { if (boxing && !aimed.empty()) raze(aimed); down = boxing = false; aimed.clear(); }
}

// ------------------------------------------------------------------ roads
vec3 Editor::snapRoad_(vec3 p, std::string& say_) const { // takes hold of what is there, as the generator will
    const auto& D = game.world.data; const vec2 q(p.x, p.z); float best = 1e9f; vec2 at = q; const float y = std::max(D.heightAt(q.x, q.y), 0.f) + p.y;
    for (auto& n : D.nodes) if (n.degree > 0) { const float d = glm::length(n.pos - q); if (d < std::max(9.f, n.size * 0.5f + 5.f) && d < best && std::fabs(n.y - y) < 6.f) { best = d; at = n.pos; say_ = n.degree == 1 ? "Carries on this road" : "Joins the junction"; } }
    for (auto& r : layer.roads) for (const V3* e : {&r.points.front(), &r.points.back()}) if (const float d = glm::length(vec2((*e)[0], (*e)[2]) - q); r.radius <= 0 && d < 10 && d < best) { best = d; at = {(*e)[0], (*e)[2]}; say_ = "Carries on this road"; }
    if (best > 1e8f) for (auto& e : D.edges) { if (e.tunnel || e.hung || e.ring) continue; const vec2 a = D.nodes[e.a].pos, d = D.nodes[e.b].pos - a; const float t = saturate(glm::dot(q - a, d) / std::max(glm::dot(d, d), 0.01f)), l = glm::length(a + d * t - q); if (l < e.width * 0.5f + 5.f && l < best && std::fabs(lerpf(D.nodes[e.a].y, D.nodes[e.b].y, t) - y) < 6.f) { best = l; at = a + d * t; say_ = "New junction"; for (int k : {e.a, e.b}) if (glm::length(D.nodes[k].pos - at) < (D.nodes[k].degree > 2 ? 24.f : 14.f)) { at = D.nodes[k].pos; say_ = "Joins the junction"; } } }
    if (best < 1e8f) return {at.x, p.y, at.y};
    if (!bends.empty()) { // straight on, square or at half a right angle to where it comes from
        const vec2 o(bends.back().x, bends.back().z), d = q - o; const float len = glm::length(d); if (len < 4) return p; std::vector<vec2> ways; if (bends.size() > 1) { const vec2 w = o - vec2(bends[bends.size() - 2].x, bends[bends.size() - 2].z); if (glm::length(w) > 1) ways.push_back(glm::normalize(w)); } for (auto& e : D.edges) { const vec2 a = D.nodes[e.a].pos, b = D.nodes[e.b].pos; if (toLine(o, a, b) < 3 && glm::length(b - a) > 1) ways.push_back(glm::normalize(b - a)); } if (ways.empty()) ways.push_back({1, 0});
        for (vec2 w : ways) { const float a = std::atan2(w.x * d.y - w.y * d.x, glm::dot(w, d)), k = std::round(a / (PI / 4)) * (PI / 4); if (std::fabs(a - k) < 0.07f) { const vec2 u(w.x * std::cos(k) - w.y * std::sin(k), w.x * std::sin(k) + w.y * std::cos(k)); const float l = std::round(len); say_ = std::to_string((int)std::lround(std::fabs(std::remainder(k, 2 * PI)) * 57.2958f)) + " degrees"; return {o.x + u.x * l, p.y, o.y + u.y * l}; } }
    }
    return p;
}
std::vector<vec3> Editor::sampled(const std::vector<vec3>& c) const {
    std::vector<vec3> v; if (c.size() < 2) return c; auto flat = [](vec3 a, vec3 b) { return glm::length(vec2(b.x - a.x, b.z - a.z)); };
    if (shape == 1 && c.size() == 3) { const vec3 a = c[0], b = c[1], d = c[2]; const vec2 u = glm::normalize(vec2(b.x - a.x, b.z - a.z) + vec2(1e-4f, 0)), w = glm::normalize(vec2(d.x - b.x, d.z - b.z) + vec2(1e-4f, 0)); const float turn = std::acos(clampf(glm::dot(u, w), -1.f, 1.f)), len = (flat(a, b) + flat(b, d) + flat(a, d)) * 0.5f; const int n = std::clamp((int)std::ceil(std::max(turn / 0.17f, len / 36.f)), 2, 60); for (int i = 0; i <= n; i++) { const float t = (float)i / n; v.push_back(a * (1 - t) * (1 - t) + b * 2.f * t * (1 - t) + d * t * t); } return v; }
    for (size_t i = 0; i + 1 < c.size(); i++) { const vec3 a = c[i], b = c[i + 1]; const bool free_ = shape == 2 && c.size() > 2; const vec3 before = i ? c[i - 1] : a * 2.f - b, after = i + 2 < c.size() ? c[i + 2] : b * 2.f - a; const int n = std::max(1, (int)std::ceil(flat(a, b) / (free_ ? 15.f : 40.f))); if (i == 0) v.push_back(a);
        for (int k = 1; k <= n; k++) { const float t = (float)k / n; v.push_back(free_ ? 0.5f * (2.f * a + (b - before) * t + (2.f * before - 5.f * a + 4.f * b - after) * t * t + (3.f * a - before - 3.f * b + after) * t * t * t) : glm::mix(a, b, t)); } }
    for (auto& p : v) p.y = clampf(p.y, 0, 40); return v;
}
bool Editor::vet(const std::vector<vec3>& p, float width, std::vector<int>& lost, std::string& why) const { // may it run there, and what goes for it
    const auto& D = game.world.data; float len = 0; for (size_t i = 1; i < p.size(); i++) len += glm::length(vec2(p[i].x - p[i - 1].x, p[i].z - p[i - 1].z)); if (len < 12) { why = "Too short"; return false; } if (len > 3000) { why = "Too long: in pieces, please"; return false; }
    for (auto& q : p) if (std::max(std::fabs(q.x), std::fabs(q.z)) > 2000) { why = "Off the map"; return false; }
    auto near_ = [&](vec2 c, vec2 h) { float b = 1e9f; for (size_t i = 0; i + 1 < p.size(); i++) { const vec2 a(p[i].x, p[i].z), d = vec2(p[i + 1].x, p[i + 1].z) - a; const float l = glm::length(d); if (glm::length(a + d * 0.5f - c) > l * 0.5f + glm::length(h) + 20) continue; for (float s = 0; s <= l; s += 2) { const vec2 q = glm::max(glm::abs(a + d * (s / std::max(l, 0.01f)) - c) - h, vec2(0)); b = std::min(b, glm::length(q)); } } return b - width * 0.5f; };
    for (int end = 0; end < 2; end++) { const vec3 a = end ? p.back() : p.front(), z = end ? p[p.size() - 2] : p[1]; const vec2 o(a.x, a.z), u = glm::normalize(vec2(z.x, z.z) - o + vec2(1e-4f, 0)); for (auto& e : D.edges) { const vec2 A = D.nodes[e.a].pos, B = D.nodes[e.b].pos; if (toLine(o, A, B) > 1.f) continue; for (vec2 t : {A, B}) if (glm::length(t - o) > 4 && glm::dot(glm::normalize(t - o), u) > 0.93f) { why = "Too sharp: 22 degrees or more between roads"; return false; } } }
    for (size_t i = 0; i < D.lots.size(); i++) { auto& l = D.lots[i]; if (l.gone || already(layer, "building", l.key)) continue; const float k = near_({l.center.x, l.center.z}, {l.half.x, l.half.z}); if (l.fixed ? k < 0.5f : k < 1.5f) { if (!l.fixed) { lost.push_back((int)i); continue; } why = "Something the game needs is in the way"; float bd = 60; for (auto& a : D.landmarks) if (const float d = glm::length(vec2(a.pos.x - l.center.x, a.pos.z - l.center.z)); d < bd) { bd = d; why = a.name + " is in the way"; } return false; } }
    for (auto& o : layer.objects) if (const auto* m = prefabs::model(o.prefab); m && m->mx.x - m->mn.x > 5) { const quat q = glm::conjugate(turnOf(o.rotation)); for (size_t i = 0; i + 1 < p.size(); i++) for (int k = 0; k <= 20; k++) { const vec3 l = q * (glm::mix(p[i], p[i + 1], k / 20.f) * vec3(1, 0, 1) - v3(o.position) * vec3(1, 0, 1)); if (l.x > m->mn.x * o.scale[0] - width * 0.5f && l.x < m->mx.x * o.scale[0] + width * 0.5f && l.z > m->mn.z * o.scale[2] - width * 0.5f && l.z < m->mx.z * o.scale[2] + width * 0.5f) { why = "Something you placed is in the way"; return false; } } }
    return true;
}
void Editor::commitRoad() {
    std::vector<int> lost; std::string why; const RoadKind* K = roadKind(kind); if (!K) return; const auto p = sampled(bends); if (!vet(p, K->width, lost, why)) { say(why); bends.pop_back(); return; }
    remember(); builder::RoadRow r; r.id = newId("r"); r.kind = kind; for (auto& q : p) r.points.push_back({q.x, q.y, q.z}); layer.roads.push_back(r); changed(); say(std::string(K->name) + " laid" + (lost.empty() ? "" : ", " + std::to_string(lost.size()) + " lots made room")); const vec3 last = bends.back(); bends.clear(); if (shape < 2) bends.push_back(last);
}
void Editor::roadTool() {
    ImGuiIO& io = ImGui::GetIO(); const vec2 m(io.MousePos.x, io.MousePos.y); const bool over = !io.WantCaptureMouse; const auto& D = game.world.data; auto* d = ImGui::GetBackgroundDrawList(); static vec2 right(0); if (ImGui::IsMouseClicked(1)) right = m; if (over && ImGui::IsMouseReleased(1) && glm::length(m - right) < 5 * ui) bends.clear();
    if (over) { if (ImGui::IsKeyPressed(ImGuiKey_PageUp)) lift = std::min(30.f, lift + 2); if (ImGui::IsKeyPressed(ImGuiKey_PageDown)) lift = std::max(0.f, lift - 2); }
    const Hit g = over ? ground(ray(m)) : Hit{}; auto dot = [&](vec3 p, uint32_t col, float r) { vec2 q; if (onScreen(p, q)) { d->AddCircleFilled({q.x, q.y}, r * ui, IM_COL32(10, 14, 20, 200)); d->AddCircleFilled({q.x, q.y}, (r - 2) * ui, col); } }; auto height = [&](vec3 p) { const float land = D.heightAt(p.x, p.z); return land < 0.5f ? std::max(p.y, 5.f) : std::max(land, 1.1f) + p.y; };
    if (shape == 3) { // a roundabout
        if (!g.on) return; vec2 c(g.at.x, g.at.z); float bd = 30; std::string s = "Roundabout"; for (auto& n : D.nodes) if (n.degree > 2 && glm::length(n.pos - c) < bd && !n.ring) { bd = glm::length(n.pos - c); c = n.pos; s = "Takes the place of this junction"; }
        std::vector<vec3> p; for (int i = 0; i <= 24; i++) p.push_back({c.x + std::cos(i * PI / 12) * ringSize, 0, c.y + std::sin(i * PI / 12) * ringSize}); std::vector<int> lost; std::string why; const bool ok = vet(p, 12, lost, why); float y = D.heightAt(c.x, c.y); for (auto& n : D.nodes) if (n.degree > 0 && glm::length(n.pos - c) < 1) y = n.y; y = std::max(y, 0.f) + 0.5f;
        for (float r : {ringSize - 5.f, ringSize + 5.f}) for (int i = 0; i < 48; i++) line({c.x + std::cos(i * PI / 24) * r, y, c.y + std::sin(i * PI / 24) * r}, {c.x + std::cos((i + 1) * PI / 24) * r, y, c.y + std::sin((i + 1) * PI / 24) * r}, ok ? TEAL : RED, 3); for (int i : lost) outline({0, i, "", vec3(0)}, AMBER);
        ImGui::SetTooltip("%s", ok ? (s + (lost.empty() ? "" : "\n" + std::to_string(lost.size()) + " lots make room")).c_str() : why.c_str()); if (ImGui::IsMouseClicked(0)) { if (!ok) { say(why); return; } remember(); std::erase_if(layer.roads, [&](auto& q) { return q.radius > 0 && glm::length(vec2(q.points[0][0], q.points[0][2]) - c) < 20; }); layer.roads.push_back({newId("r"), "roundabout", {{c.x, 0, c.y}}, ringSize}); changed(); say("Roundabout laid"); } return;
    }
    const RoadKind* K = roadKind(kind); if (!K) return; std::string hint; vec3 p(0); bool have = g.on; if (have) { p = snapRoad_({g.at.x, lift, g.at.z}, hint); if (snapGrid && hint.empty()) { p.x = std::round(p.x); p.z = std::round(p.z); } }
    std::vector<vec3> c = bends; if (have && (c.empty() || glm::length(vec2(p.x - c.back().x, p.z - c.back().z)) > 1)) c.push_back(p);
    if (c.size() >= 2) {
        const auto s = sampled(c); std::vector<int> lost; std::string why; const bool ok = vet(s, K->width, lost, why); const uint32_t col = ok ? TEAL : RED, fill = ok ? IM_COL32(92, 240, 218, 70) : IM_COL32(255, 80, 70, 80); bool wet = false; float len = 0; std::vector<vec3> L, R; for (size_t i = 0; i < s.size(); i++) { const vec3 a = s[i ? i - 1 : 0], b = s[std::min(i + 1, s.size() - 1)]; const vec2 u = glm::normalize(vec2(b.x - a.x, b.z - a.z) + vec2(1e-4f, 0)); const float y = height(s[i]) + 0.4f, w = K->width * 0.5f; L.push_back({s[i].x - u.y * w, y, s[i].z + u.x * w}); R.push_back({s[i].x + u.y * w, y, s[i].z - u.x * w}); wet |= D.heightAt(s[i].x, s[i].z) < 0.5f; if (i) len += glm::length(vec2(s[i].x - s[i - 1].x, s[i].z - s[i - 1].z)); }
        for (size_t i = 0; i + 1 < s.size(); i++) { vec2 q[4]; if (onScreen(L[i], q[0]) && onScreen(L[i + 1], q[1]) && onScreen(R[i + 1], q[2]) && onScreen(R[i], q[3])) d->AddQuadFilled({q[0].x, q[0].y}, {q[1].x, q[1].y}, {q[2].x, q[2].y}, {q[3].x, q[3].y}, fill); line(L[i], L[i + 1], col, 2.5f); line(R[i], R[i + 1], col, 2.5f); line((L[i] + R[i]) * 0.5f, (L[i + 1] + R[i + 1]) * 0.5f, WHITE, 1); }
        for (int i : lost) outline({0, i, "", vec3(0)}, AMBER); char b[300]; snprintf(b, sizeof b, "%s, %.0f m%s%s%s%s", K->name, len, hint.empty() ? "" : "\n", hint.c_str(), wet ? "\nBecomes a bridge over the water" : lift > 1.5f ? "\nRaised on piers" : "", lost.empty() ? "" : ("\n" + std::to_string(lost.size()) + " lots make room").c_str()); if (over) ImGui::SetTooltip("%s", ok ? b : why.c_str());
    } else if (over && have) ImGui::SetTooltip("%s", hint.empty() ? "Click where it begins" : ("Begins here: " + hint).c_str());
    for (auto& q : bends) dot({q.x, height(q) + 0.4f, q.z}, TEAL, 7); if (have) dot({p.x, height(p) + 0.4f, p.z}, hint.empty() ? WHITE : AMBER, 7);
    static vec2 down(0); if (over && ImGui::IsMouseClicked(0)) down = m; const bool end = shape == 2 && bends.size() >= 2 && (ImGui::IsKeyPressed(ImGuiKey_Enter, false) || ImGui::IsMouseDoubleClicked(0));
    if (end) { commitRoad(); return; } if (over && have && ImGui::IsMouseReleased(0) && glm::length(m - down) < 6 * ui) { if (bends.empty() || glm::length(vec2(p.x - bends.back().x, p.z - bends.back().z)) > 3) bends.push_back(p); if ((shape == 0 && bends.size() == 2) || (shape == 1 && bends.size() == 3)) commitRoad(); }
}
void Editor::roadPanel() {
    if (mode == Mode::Select) return; const ImVec2 at = ImGui::GetMainViewport()->Pos; ImGui::SetNextWindowPos({at.x + ImGui::GetIO().DisplaySize.x * 0.19f + 14 * ui, at.y + 62 * ui}, ImGuiCond_FirstUseEver); ImGui::SetNextWindowSize({268 * ui, 0}); ImGui::Begin(mode == Mode::Roads ? "Roads" : "Bulldozer", nullptr, ImGuiWindowFlags_NoDocking | ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoResize);
    if (mode == Mode::Bulldoze) { for (int i = 0; i < 5; i++) { bool on = targets >> i & 1; if (ImGui::Checkbox(WHAT[i], &on)) targets ^= 1u << i; } if (ImGui::Button("Everything")) targets = 31; ImGui::SameLine(); if (ImGui::Button("Only yards")) targets = 2; soft("Click one thing, or drag a box over many. What the box holds is outlined first."); ImGui::End(); return; }
    static const char* S[] = {"Straight", "Curve", "Freeform", "Roundabout"}; for (int i = 0; i < 4; i++) { if (i % 2) ImGui::SameLine(); if (pressed(S[i], shape == i, {118 * ui, 0})) { shape = i; bends.clear(); } }
    if (shape == 3) { ImGui::SliderFloat("Radius", &ringSize, 14, 40, "%.0f m"); soft("Click a junction to turn it into a roundabout, or open ground to start one."); }
    else { ImGui::Separator(); for (auto& k : ROAD_KINDS) { if (pressed(k.name, kind == k.id, {244 * ui, 0})) kind = k.id; if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort)) ImGui::SetTooltip("%s\n%.0f m wide", k.say, k.width); } ImGui::Separator(); ImGui::SliderFloat("Height", &lift, 0, 30, "%.0f m"); if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort)) ImGui::SetTooltip("Page Up, Page Down. For bridges and overpasses: 5 m clears a street"); soft(shape == 0 ? "Click where it begins and where it ends. It goes on from there; right-click stops." : shape == 1 ? "Click the beginning, the bend, the end." : "Click as many points as you like. Enter or a double click finishes."); }
    ImGui::End();
}

