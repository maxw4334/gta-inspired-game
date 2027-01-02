#include "editor/editor.h"
#include "game/traffic_hover.h"
#include "builder/port.h"
#include "core/settings.h"
#include "render/ui.h"
#include <SDL3/SDL.h>
#include <imgui.h>
#include <imgui_internal.h>
#include <ImGuizmo.h>
#include <imgui_impl_sdl3.h>
#include <imgui_impl_vulkan.h>
#include <algorithm>
#include <cstring>
#include <set>

using builder::Object; using builder::Note; using builder::V3; using builder::Layer;
namespace {
vec3 v3(const V3& a) { return {a[0], a[1], a[2]}; }
V3 a3(vec3 a) { return {a.x, a.y, a.z}; }
quat turnOf(const V3& r) { return quat(glm::radians(v3(r))); }
const char* const TIERS[] = {"", "Highway", "Avenue", "Collector", "Side street"};
constexpr uint32_t TEAL = IM_COL32(92, 240, 218, 255), PINK = IM_COL32(255, 107, 178, 255), GOLD = IM_COL32(255, 200, 80, 255), GREY = IM_COL32(190, 200, 215, 200), RED = IM_COL32(255, 90, 80, 255);
}

const char* Editor::nameOf(const std::string& m) { if (auto* i = prefabs::find(m)) return i->name; static std::string s; s = m; return s.c_str(); }

// ------------------------------------------------------------------ start and end
bool Editor::init(Renderer* r, Input* in, SDL_Window* w, GameStartOptions o) {
    renderer = r; input = in; window = w; o.editor = o.noSave = true; input->handsOff = true;
    IMGUI_CHECKVERSION(); ImGui::CreateContext(); ImGuiIO& io = ImGui::GetIO(); static const std::string ini = userDataPath("editor.ini"); io.IniFilename = getenv("BK_CAPTURE_DIR") || !script.empty() ? nullptr : ini.c_str(); io.ConfigFlags |= ImGuiConfigFlags_DockingEnable | ImGuiConfigFlags_NavEnableKeyboard;
    ui = std::clamp(SDL_GetWindowDisplayScale(window), 1.f, 3.f); if (const char* e = getenv("BK_UI")) ui = (float)atof(e);
    std::string font; if (loadGameFile("data/fonts/Roboto-Medium.ttf", font)) { void* p = ImGui::MemAlloc(font.size()); memcpy(p, font.data(), font.size()); io.Fonts->AddFontFromMemoryTTF(p, (int)font.size(), std::round(17.f * ui)); }
    ImGui::StyleColorsDark(); ImGuiStyle& s = ImGui::GetStyle(); s.WindowRounding = 6; s.FrameRounding = 5; s.GrabRounding = 5; s.TabRounding = 5; s.PopupRounding = 6; s.FramePadding = {9, 6}; s.ItemSpacing = {8, 7}; s.WindowPadding = {12, 10}; s.ScrollbarSize = 15;
    auto col = [&](int i, float R, float G, float B, float A) { s.Colors[i] = ImVec4(R, G, B, A); };
    col(ImGuiCol_WindowBg, 0.07f, 0.08f, 0.11f, 0.96f); col(ImGuiCol_PopupBg, 0.08f, 0.09f, 0.13f, 0.98f); col(ImGuiCol_TitleBg, 0.05f, 0.06f, 0.09f, 1); col(ImGuiCol_TitleBgActive, 0.07f, 0.10f, 0.14f, 1); col(ImGuiCol_FrameBg, 0.15f, 0.17f, 0.22f, 1); col(ImGuiCol_FrameBgHovered, 0.20f, 0.24f, 0.30f, 1); col(ImGuiCol_FrameBgActive, 0.20f, 0.30f, 0.34f, 1);
    for (int i : {ImGuiCol_Button, ImGuiCol_Header}) col(i, 0.17f, 0.21f, 0.27f, 1); for (int i : {ImGuiCol_ButtonHovered, ImGuiCol_HeaderHovered}) col(i, 0.20f, 0.38f, 0.40f, 1); for (int i : {ImGuiCol_ButtonActive, ImGuiCol_HeaderActive}) col(i, 0.16f, 0.50f, 0.48f, 1);
    col(ImGuiCol_CheckMark, 0.36f, 0.95f, 0.86f, 1); col(ImGuiCol_SliderGrab, 0.30f, 0.78f, 0.72f, 1); col(ImGuiCol_SliderGrabActive, 0.36f, 0.95f, 0.86f, 1); col(ImGuiCol_Tab, 0.11f, 0.13f, 0.18f, 1); col(ImGuiCol_TabSelected, 0.17f, 0.32f, 0.35f, 1); col(ImGuiCol_TabHovered, 0.20f, 0.42f, 0.44f, 1); col(ImGuiCol_DockingEmptyBg, 0, 0, 0, 0);
    s.ScaleAllSizes(ui);
    VkContext* c = r->context(); if (!ImGui_ImplSDL3_InitForVulkan(window)) return false;
    ImGui_ImplVulkan_LoadFunctions(VK_API_VERSION_1_3, [](const char* n, void* u) { return vkGetInstanceProcAddr((VkInstance)u, n); }, c->instance);
    ImGui_ImplVulkan_InitInfo vi{}; vi.Instance = c->instance; vi.PhysicalDevice = c->gpu; vi.Device = c->device; vi.QueueFamily = c->queueFamily; vi.Queue = c->queue; vi.ApiVersion = VK_API_VERSION_1_3; vi.DescriptorPoolSize = 64; vi.MinImageCount = 2; vi.ImageCount = std::max(2u, (uint32_t)c->swapImages.size()); vi.UseDynamicRendering = true;
    static VkFormat format; format = c->swapFormat; vi.PipelineInfoMain.PipelineRenderingCreateInfo = {VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO_KHR}; vi.PipelineInfoMain.PipelineRenderingCreateInfo.colorAttachmentCount = 1; vi.PipelineInfoMain.PipelineRenderingCreateInfo.pColorAttachmentFormats = &format;
    if (!ImGui_ImplVulkan_Init(&vi)) return false;
    if (!game.init(renderer, input, window, o)) return false;
    renderer->overlay = [](VkCommandBuffer cmd) { if (ImDrawData* d = ImGui::GetDrawData()) ImGui_ImplVulkan_RenderDrawData(d, cmd); };
    layer = saved = standing = builder::current(); makeSheet(); g_settings.perfOverlay = 0;
    target = game.world.data.spawnPos; game.dev.god = game.dev.quiet = true; game.audio.pause(true); return true;
}

void Editor::shutdown() {
    if (building.valid()) building.wait();
    vkDeviceWaitIdle(renderer->context()->device); renderer->overlay = nullptr; ImGui_ImplVulkan_Shutdown(); ImGui_ImplSDL3_Shutdown(); ImGui::DestroyContext(); renderer->context()->destroyImage(img); vkDestroySampler(renderer->context()->device, smp, nullptr); game.shutdown();
}

void Editor::askQuit() {
    if (playing) { stop(); return; } if (!dirty()) { wantsQuit = true; return; }
    const SDL_MessageBoxButtonData b[] = {{SDL_MESSAGEBOX_BUTTON_RETURNKEY_DEFAULT, 1, "Save"}, {0, 2, "Don't save"}, {SDL_MESSAGEBOX_BUTTON_ESCAPEKEY_DEFAULT, 0, "Keep editing"}};
    const SDL_MessageBoxData d{SDL_MESSAGEBOX_WARNING, window, "World Builder", "There are changes that have not been saved.", 3, b, nullptr}; int k = 0; if (!SDL_ShowMessageBox(&d, &k)) k = 1; if (k == 2 || (k == 1 && save())) wantsQuit = true;
}

// ------------------------------------------------------------------ changes
bool Editor::dirty() const {
    if (layer.objects.size() != saved.objects.size() || layer.notes.size() != saved.notes.size() || cityDiffers(layer, saved)) return true;
    for (size_t i = 0; i < layer.objects.size(); i++) if (!builder::same(layer.objects[i], saved.objects[i])) return true; for (size_t i = 0; i < layer.notes.size(); i++) if (!builder::same(layer.notes[i], saved.notes[i])) return true; return false;
}
void Editor::remember() { past.push_back(layer); if (past.size() > 200) past.erase(past.begin()); ahead.clear(); }
void Editor::changed() { const double t = nowMs(); game.setLayout(builder::placedOf(layer)); warnedFor.clear(); rebuild(); if (!script.empty()) LOGI("layout set in %.1f ms", nowMs() - t); }
void Editor::undo() { if (past.empty()) return; ahead.push_back(layer); layer = past.back(); past.pop_back(); changed(); say("Undone"); }
void Editor::redo() { if (ahead.empty()) return; past.push_back(layer); layer = ahead.back(); ahead.pop_back(); changed(); say("Done again"); }
bool Editor::save() { std::string why; if (builder::saveEdits(layer, why)) { saved = layer; say("Saved. The game shows it the next time it starts"); return true; } say("Could not save: " + why); LOGE("Save: %s", why.c_str()); return false; }
std::string Editor::newId(const char* kind) const { static uint32_t n = 0; for (;;) { char b[64]; snprintf(b, sizeof b, "%s-%08x", kind, hash2i((int)SDL_GetTicksNS(), (int)(SDL_GetPerformanceCounter() >> 8), 7 + ++n)); bool used = false; for (auto& o : layer.objects) used |= o.id == b; for (auto& o : layer.notes) used |= o.id == b; if (!used) return b; } }
Object* Editor::chosen() { if (pick == Pick::Placed) for (auto& o : layer.objects) if (o.id == picked) return &o; return nullptr; }
Note* Editor::chosenNote() { if (pick == Pick::Note) for (auto& n : layer.notes) if (n.id == picked) return &n; return nullptr; }
void Editor::remove() {
    if (pick == Pick::Building && pickedAt >= 0) { raze({{std::string(game.world.data.lots[pickedAt].what) == "Container yard" ? 1 : 0, pickedAt, "", game.world.data.lots[pickedAt].center}}); pick = Pick::None; return; }
    if (pick == Pick::Drawn) { raze({{2, -1, picked, vec3(0)}}); pick = Pick::None; return; }
    if (pick == Pick::Road) { const auto& e = game.world.data.edges[pickedAt]; const vec2 m = (game.world.data.nodes[e.a].pos + game.world.data.nodes[e.b].pos) * 0.5f; const auto& S = game.world.data.streets; int best = -1; float bd = 20; for (size_t i = 0; i < S.size(); i++) { const vec2 d = S[i].b - S[i].a; const float t = saturate(glm::dot(m - S[i].a, d) / std::max(glm::dot(d, d), 0.01f)), l = glm::length(S[i].a + d * t - m); if (l < bd) { bd = l; best = (int)i; } } if (best >= 0) raze({{2, best, "", vec3(0)}}); pick = Pick::None; return; }
    if (Object* o = chosen()) { remember(); const std::string id = o->id; std::erase_if(layer.objects, [&](auto& a) { return a.id == id; }); pick = Pick::None; changed(); say("Removed. Ctrl+Z brings it back"); }
    else if (Note* n = chosenNote()) { remember(); const std::string id = n->id; std::erase_if(layer.notes, [&](auto& a) { return a.id == id; }); pick = Pick::None; say("Note removed"); }
}
void Editor::twin() { if (Object* o = chosen()) { Object c = *o; const prefabs::Model* m = prefabs::model(c.prefab); remember(); c.id = newId("p"); c.tag.clear(); const vec3 s = turnOf(c.rotation) * vec3((m ? m->mx.x - m->mn.x : 4) * c.scale[0] + 1.f, 0, 0); for (int i = 0; i < 3; i++) c.position[i] += s[i]; layer.objects.push_back(c); picked = c.id; changed(); } }
void Editor::drop() { // onto whatever is under it, but not onto itself
    Object* o = chosen(); if (!o) return; Layer without = layer; std::erase_if(without.objects, [&](auto& a) { return a.id == o->id; }); game.world.setPlaced(*renderer, game.physics, builder::placedOf(without)); const RayHit h = game.physics.castRay(vec3(o->position[0], std::max(o->position[1] + 40.f, 260.f), o->position[2]), vec3(0, -1, 0), 700, true); remember(); o = chosen(); if (h.hit) o->position[1] = h.point.y; changed(); }

bool Editor::cityDiffers(const Layer& a, const Layer& b) const { if (a.roads.size() != b.roads.size() || a.gone.size() != b.gone.size()) return true; for (size_t i = 0; i < a.roads.size(); i++) if (!builder::same(a.roads[i], b.roads[i])) return true; for (size_t i = 0; i < a.gone.size(); i++) if (!builder::same(a.gone[i], b.gone[i])) return true; if (a.names.size() != b.names.size()) return true; for (size_t i = 0; i < a.names.size(); i++) if (!builder::same(a.names[i], b.names[i])) return true; if (a.ground.size() != b.ground.size()) return true; for (size_t i = 0; i < a.ground.size(); i++) if (!builder::same(a.ground[i], b.ground[i])) return true; if (a.waters.size() != b.waters.size() || a.foliage.size() != b.foliage.size()) return true; for (size_t i = 0; i < a.waters.size(); i++) if (!builder::same(a.waters[i], b.waters[i])) return true; for (size_t i = 0; i < a.foliage.size(); i++) if (!builder::same(a.foliage[i], b.foliage[i])) return true; return false; }
void Editor::rebuild() { // starts one if the city that stands is not the one asked for, and none is on its way
    if (building.valid() || !cityDiffers(layer, standing)) return; inWork = layer; workFrom = nowMs(); building = std::async(std::launch::async, [e = builder::editsOf(layer)] { return World::build(1337, e); });
}
void Editor::settle() { // done? Then swap it in, and go on if there have been more changes meanwhile
    if (!building.valid()) return; if (building.wait_for(std::chrono::seconds(0)) != std::future_status::ready) return; auto next = building.get(); if (dragging) return; const auto& W = game.world.data; const vec2 held = pick == Pick::Junction && pickedAt < (int)W.nodes.size() ? W.nodes[pickedAt].pos : pick == Pick::Road && pickedAt >= 0 && pickedAt < (int)W.edges.size() ? (W.nodes[W.edges[pickedAt].a].pos + W.nodes[W.edges[pickedAt].b].pos) * 0.5f : vec2(1e9f); const bool road = pick == Pick::Road; liftNode = -1; game.setWorld(*next); standing = inWork; if (pick == Pick::Junction) { pick = Pick::None; const auto& N = game.world.data.nodes; for (size_t i = 0; i < N.size(); i++) if (N[i].degree > 2 && glm::length(N[i].pos - held) < 6) { pick = Pick::Junction; pickedAt = (int)i; } } game.setLayout(builder::placedOf(layer)); if (pick == Pick::Building || road) pick = Pick::None; if (road) for (size_t i = 0; i < W.edges.size(); i++) if (glm::length((W.nodes[W.edges[i].a].pos + W.nodes[W.edges[i].b].pos) * 0.5f - held) < 1.f) { pick = Pick::Road; pickedAt = (int)i; } LOGI("city rebuilt in %.0f ms", nowMs() - workFrom); rebuild();
}

std::vector<std::string> Editor::roles() const { std::vector<std::string> v{"safehouse"}; for (auto& l : game.world.data.landmarks) if (l.name.rfind("Fence - ", 0) == 0) v.push_back(l.name); return v; }

// What is wrong with where it stands.
std::vector<std::string> Editor::check(const Object& o) const {
    std::vector<std::string> w; const prefabs::Model* m = prefabs::model(o.prefab); if (!m) return w; const quat q = turnOf(o.rotation); const vec3 c = v3(o.position), s = v3(o.scale); const auto& D = game.world.data; float lo = 1e9f, hi = -1e9f; bool road = false, wet = false; std::set<const CollisionBox*> in; const bool big = m->mx.x - m->mn.x > 5;
    for (int i = 0; i <= 8; i++) for (int k = 0; k <= 8; k++) {
        const vec3 p = c + q * (glm::mix(m->mn, m->mx, vec3(i / 8.f, 0, k / 8.f)) * s * vec3(1, 0, 1)); const float y = D.heightAt(p.x, p.z); lo = std::min(lo, y); hi = std::max(hi, y); wet |= y < WATER_LEVEL && c.y < 2;
        for (auto& e : D.edges) if (!e.tunnel) { const vec2 a = D.nodes[e.a].pos, d = D.nodes[e.b].pos - a, r = vec2(p.x, p.z) - a; const float t = saturate(glm::dot(r, d) / std::max(glm::dot(d, d), 0.01f)), ry = lerpf(D.nodes[e.a].y, D.nodes[e.b].y, t); if (glm::length(r - d * t) < e.width * 0.5f && std::fabs(ry - c.y) < 3) road = true; }
        if (big) for (int z = -1; z <= 1; z += 2) for (int x = -1; x <= 1; x += 2) for (auto& b : const_cast<WorldData&>(D).chunkAt(p.x + x * 40.f, p.z + z * 40.f).boxes) { if (b.placed || std::min(b.half.x, b.half.z) < 0.6f || b.center.y + b.half.y < c.y + 0.6f) continue; const vec3 l = glm::conjugate(b.rot) * (p + vec3(0, 1.f, 0) - b.center); if (std::fabs(l.x) < b.half.x - 0.1f && std::fabs(l.y) < b.half.y && std::fabs(l.z) < b.half.z - 0.1f) in.insert(&b); } }
    if (road) w.push_back("Stands on a road"); if (!in.empty()) w.push_back("Runs into " + std::to_string(in.size()) + (in.size() > 1 ? " things that were there" : " thing that was there")); if (wet) w.push_back("Partly over water");
    if (big && hi - lo > 1.2f) { char b[80]; snprintf(b, sizeof b, "The ground under it rises %.1f m", hi - lo); w.push_back(b); } if (big && std::fabs(c.y - (lo + hi) * 0.5f) > 2.5f) w.push_back("Not on the ground"); return w;
}

// ------------------------------------------------------------------ the view
void Editor::go(vec3 to, float d) { target = to; if (d > 0) dist = d; }
void Editor::camera(float dt) {
    ImGuiIO& io = ImGui::GetIO(); const bool keys = !io.WantTextInput && !io.KeyCtrl; const vec3 f0(std::sin(yaw), 0, std::cos(yaw)), r0 = glm::cross(f0, vec3(0, 1, 0)); vec2 mv(0);
    if (keys) { if (ImGui::IsKeyDown(ImGuiKey_W)) mv.y += 1; if (ImGui::IsKeyDown(ImGuiKey_S)) mv.y -= 1; if (ImGui::IsKeyDown(ImGuiKey_D)) mv.x += 1; if (ImGui::IsKeyDown(ImGuiKey_A)) mv.x -= 1; const bool mine = holding.empty() && !chosen(); if (mine && ImGui::IsKeyDown(ImGuiKey_Q)) yaw += 1.4f * dt; if (mine && ImGui::IsKeyDown(ImGuiKey_E)) yaw -= 1.4f * dt; }
    if (glm::length(mv) > 0) { mv = glm::normalize(mv) * std::max(dist, 12.f) * 0.75f * dt * (io.KeyShift ? 3.f : 1.f); target += f0 * mv.y + r0 * mv.x; }
    const bool over = !io.WantCaptureMouse; static bool orbit = false, pan = false; if (over && ImGui::IsMouseClicked(ImGuiMouseButton_Right)) orbit = true; if (over && ImGui::IsMouseClicked(ImGuiMouseButton_Middle)) pan = true; if (!ImGui::IsMouseDown(ImGuiMouseButton_Right)) orbit = false; if (!ImGui::IsMouseDown(ImGuiMouseButton_Middle)) pan = false;
    if (orbit) { yaw -= io.MouseDelta.x * 0.0045f / ui * 1.2f; pitch = std::clamp(pitch - io.MouseDelta.y * 0.0040f / ui * 1.2f, -1.55f, -0.03f); }
    if (pan) { const float k = dist * 2 * std::tan(fov * 0.5f) / io.DisplaySize.y; target += (r0 * -io.MouseDelta.x + f0 * io.MouseDelta.y / std::max(0.35f, -std::sin(pitch))) * k; }
    if (over && io.KeyShift && (io.MouseWheel != 0 || io.MouseWheelH != 0) && (!holding.empty() || chosen())) spin((io.MouseWheel + io.MouseWheelH) * 3); else if (over && io.MouseWheel != 0 && !io.KeyCtrl && !io.KeyAlt) dist = std::clamp(dist * std::pow(0.86f, io.MouseWheel), 4.f, 1900.f);
    target.x = std::clamp(target.x, -2000.f, 2000.f); target.z = std::clamp(target.z, -2000.f, 2000.f); const float gy = std::max(game.world.data.heightAt(target.x, target.z), WATER_LEVEL); target.y += (gy - target.y) * std::min(1.f, dt * 6); if (dt <= 0) target.y = gy;
    const vec3 f(std::sin(yaw) * std::cos(pitch), std::sin(pitch), std::cos(yaw) * std::cos(pitch)); eye = target + vec3(0, 1.5f, 0) - f * dist; eye.y = std::max(eye.y, std::max(game.world.data.heightAt(eye.x, eye.z), WATER_LEVEL) + 1.2f);
    const vec3 look = glm::normalize(target + vec3(0, 1.5f, 0) - eye); game.cam.pos = dvec3(eye); game.cam.forward = look; game.cam.up = vec3(0, 1, 0); fov = clampf(1.0f + g_settings.fovOffset * PI / 180.f, 0.5f, 2.2f); game.cam.fovY = 1.0f;
    view = glm::lookAt(eye, eye + look, vec3(0, 1, 0)); proj = glm::perspectiveRH_NO(fov, io.DisplaySize.x / std::max(1.f, io.DisplaySize.y), 0.3f, 6000.f);
}
Editor::Ray Editor::ray(vec2 at) const { const ImVec2 s = ImGui::GetIO().DisplaySize; const mat3 R = glm::transpose(mat3(view)); const float t = std::tan(fov * 0.5f); return {eye, glm::normalize(R * vec3((at.x / s.x * 2 - 1) * t * s.x / s.y, (1 - at.y / s.y * 2) * t, -1))}; }
Editor::Hit Editor::ground(const Ray& r) {
    const RayHit h = game.physics.castRay(r.from, r.dir, 5000, true); Hit o; float sea = r.dir.y < -1e-4f ? (WATER_LEVEL - r.from.y) / r.dir.y : 1e9f; if (h.hit && glm::length(h.point - r.from) < sea + 0.5f) return {true, h.point, h.normal}; if (sea < 5000) return {true, r.from + r.dir * sea, vec3(0, 1, 0)}; return o; }
bool Editor::onScreen(vec3 p, vec2& at) const { const vec4 c = proj * view * vec4(p, 1); if (c.w < 0.3f) return false; const ImVec2 s = ImGui::GetIO().DisplaySize; at = vec2((c.x / c.w * 0.5f + 0.5f) * s.x, (0.5f - c.y / c.w * 0.5f) * s.y); return at.x > -200 && at.y > -200 && at.x < s.x + 200 && at.y < s.y + 200; }
void Editor::line(vec3 a, vec3 b, uint32_t col, float w) const {
    vec4 p = proj * view * vec4(a, 1), q = proj * view * vec4(b, 1); const float n = 0.3f; if (p.w < n && q.w < n) return; if (p.w < n) p = glm::mix(p, q, (n - p.w) / (q.w - p.w)); else if (q.w < n) q = glm::mix(q, p, (n - q.w) / (p.w - q.w));
    const ImVec2 s = ImGui::GetIO().DisplaySize; const auto to = [&](vec4 c) { return ImVec2((c.x / c.w * 0.5f + 0.5f) * s.x, (0.5f - c.y / c.w * 0.5f) * s.y); }; const ImVec2 A = to(p), B = to(q); if (std::max(A.x, B.x) < 0 || std::max(A.y, B.y) < 0 || std::min(A.x, B.x) > s.x || std::min(A.y, B.y) > s.y) return; ImGui::GetBackgroundDrawList()->AddLine(A, B, col, w * ui); }
void Editor::frameBox(vec3 c, vec3 h, quat q, uint32_t col, float w) const { vec3 v[8]; for (int i = 0; i < 8; i++) v[i] = c + q * (h * vec3(i & 1 ? 1 : -1, i & 2 ? 1 : -1, i & 4 ? 1 : -1)); for (int i = 0; i < 8; i++) for (int b : {1, 2, 4}) if (!(i & b)) line(v[i], v[i | b], col, w); }

// ------------------------------------------------------------------ choosing and placing
// Turns its front square to the nearest street, by so much more as it was turned by hand; and, if it is close enough, stands it just
// behind the sidewalk. The side that is then toward the street is the one that is measured.
bool Editor::toRoad(Placed& p, float by, bool move) const {
    const auto& D = game.world.data; const prefabs::Model* m = prefabs::model(p.model); if (!m) return false; float best = 90; vec2 at(0); float half = 0; const vec2 me(p.pos.x, p.pos.z);
    for (auto& e : D.edges) { if (e.bridge || e.tunnel) continue; const vec2 a = D.nodes[e.a].pos, d = D.nodes[e.b].pos - a; const vec2 c = a + d * saturate(glm::dot(me - a, d) / std::max(glm::dot(d, d), 0.01f)); const float l = glm::length(me - c) - e.width * 0.5f; if (l < best - 0.05f) { best = l; at = c; half = e.width * 0.5f; } }
    vec2 n = me - at; if (best >= 90 || glm::length(n) < 0.3f) return false; n = glm::normalize(n); p.rot = glm::angleAxis(std::atan2(-n.x, -n.y) - prefabs::frontOf(p.model) + by, vec3(0, 1, 0)); if (!move) return true;
    float out = 0; for (float x : {m->mn.x, m->mx.x}) for (float z : {m->mn.z, m->mx.z}) { const vec3 k = p.rot * (vec3(x, 0, z) * p.scale); out = std::max(out, -(k.x * n.x + k.z * n.y)); } const float back = half + ((m->mx.x - m->mn.x) > 5 ? 4.2f : 1.6f) + out; if (glm::length(me - at) > back + 14) return true;
    p.pos.x = at.x + n.x * back; p.pos.z = at.y + n.y * back; return true;
}
void Editor::facing(const Placed& p, uint32_t col) const { // an arrow on the ground out of its front
    const prefabs::Model* m = prefabs::model(p.model); if (!m) return; const quat q = p.rot * glm::angleAxis(prefabs::frontOf(p.model), vec3(0, 1, 0)); const vec3 f = q * vec3(0, 0, 1), s = q * vec3(1, 0, 0), mid = p.pos + p.rot * ((m->mn + m->mx) * 0.5f * p.scale * vec3(1, 0, 1)); float out = 0; for (float x : {m->mn.x, m->mx.x}) for (float z : {m->mn.z, m->mx.z}) out = std::max(out, glm::dot(p.pos + p.rot * (vec3(x, 0, z) * p.scale) - mid, f));
    const float l = clampf(out * 0.55f, 1.2f, 9.f), w = l * 0.32f; const vec3 a = mid + f * out + vec3(0, 0.35f, 0), b = a + f * l; for (float k : {-0.5f, 0.5f}) line(a + s * (w * k), b - f * (l * 0.42f) + s * (w * k), col, 2.5f); line(a - s * (w * 0.5f), a + s * (w * 0.5f), col, 2.5f); for (float k : {-1.f, 1.f}) { line(b, b - f * (l * 0.42f) + s * (w * 1.25f * k), col, 2.5f); line(b - f * (l * 0.42f) + s * (w * 0.5f * k), b - f * (l * 0.42f) + s * (w * 1.25f * k), col, 2.5f); }
    if (vec2 t; onScreen(b + f * (l * 0.25f), t)) { const char* n = "FRONT"; const ImVec2 z = ImGui::CalcTextSize(n); auto* d = ImGui::GetBackgroundDrawList(); d->AddRectFilled({t.x - z.x * 0.5f - 5 * ui, t.y - z.y * 0.5f - 2 * ui}, {t.x + z.x * 0.5f + 5 * ui, t.y + z.y * 0.5f + 2 * ui}, IM_COL32(10, 14, 20, 190), 4 * ui); d->AddText({t.x - z.x * 0.5f, t.y - z.y * 0.5f}, col, n); }
}
void Editor::spin(float degrees) { // what is in the hand, or what is chosen
    if (!holding.empty()) { turn = wrapAngle(turn + degrees * PI / 180); return; } if (!chosen()) return; static double last = -9; static std::string whose; const double now = ImGui::GetTime(); if (now - last > 0.8 || whose != picked) remember(); last = now; whose = picked; Object* o = chosen(); o->rotation[1] = std::remainder(o->rotation[1] + degrees, 360.f); changed(); } // a run of small turns is one step to undo
Placed Editor::ghost(vec3 at) {
    if (turnedFor != holding) { turnedFor = holding; turn = 0; } Placed p; p.id = "ghost"; p.model = holding; if (snapGrid) { at.x = std::round(at.x); at.z = std::round(at.z); } p.pos = at; p.rot = glm::angleAxis(turn, vec3(0, 1, 0)); if (const auto* q = prefabs::model(p.model); snapRoad && q && q->mx.x - q->mn.x > 5) { const vec3 was = p.pos; toRoad(p, turn, true); if (was.x != p.pos.x) { const RayHit h = game.physics.castRay(p.pos + vec3(0, 6, 0), vec3(0, -1, 0), 14, true); if (h.hit) p.pos.y = h.point.y; } }
    return p;
}
void Editor::put(vec3 at) {
    remember(); Placed p = ghost(at); Object o; o.id = newId("p"); o.prefab = holding; o.position = a3(p.pos); const vec3 f = p.rot * vec3(0, 0, 1); o.rotation = {0, glm::degrees(std::atan2(f.x, f.z)), 0}; layer.objects.push_back(o); pick = Pick::Placed; picked = o.id; changed(); auto w = check(o); say(w.empty() ? std::string(nameOf(holding)) + " placed" : w[0]);
    if (!ImGui::GetIO().KeyShift) holding.clear(); // Shift: another one straight after
}
void Editor::click(vec2 at) {
    if (showTraffic && holding.empty() && !noting && !(author.open && author.picking) && trafficPick()) return; // a lane or a car under the mouse
    const Ray r = ray(at); const Hit g = ground(r);
    if (author.open && author.picking) { if (!g.on || building.valid()) { say("Wait for the city, then click the map"); return; } if (g.at.y <= WATER_LEVEL + 0.02f || g.normal.y < 0.8f) { say("Pick dry, level ground"); return; } author.pick(game.world.data, map_authoring::point(g.at)); return; }
    if (noting) { if (g.on) { remember(); Note n; n.id = newId("n"); n.position = a3(g.at); layer.notes.push_back(n); pick = Pick::Note; picked = n.id; noting = false; typing = true; } return; }
    if (!holding.empty()) { if (g.on) put(g.at); return; }
    for (auto& n : layer.notes) { vec2 p; if (onScreen(v3(n.position) + vec3(0, 3, 0), p) && glm::length(p - at - vec2(0, 0)) < 17 * ui) { pick = Pick::Note; picked = n.id; return; } }
    float best = 1e9f; pick = Pick::None; if (g.on) best = glm::length(g.at - eye) + 0.6f; const float reach = best; bool any = false;
    for (auto& o : layer.objects) { const prefabs::Model* m = prefabs::model(o.prefab); if (!m) continue; const quat q = turnOf(o.rotation); const vec3 s = v3(o.scale), p = v3(o.position); auto test = [&](vec3 c, vec3 h, quat k) { const float t = rayBox(r.from, r.dir, p + q * (c * s), h * s, q * k); if (t >= 0 && t < best + (any ? 0 : 0.3f)) { best = t; any = true; pick = Pick::Placed; picked = o.id; } }; if (m->boxes.empty()) test((m->mn + m->mx) * 0.5f, (m->mx - m->mn) * 0.5f, quat(1, 0, 0, 0)); for (auto& b : m->boxes) test(b.center, b.half, b.rot); for (auto& b : m->plants) test(b.pos + vec3(0, b.height * 0.5f, 0), vec3(b.height * 0.18f, b.height * 0.5f, b.height * 0.18f), quat(1, 0, 0, 0)); }
    if (pick == Pick::Placed) return; best = reach;
    { const auto& L = game.world.data.lots; for (size_t i = 0; i < L.size(); i++) { if (!L[i].what[0]) continue; const float t = rayBox(r.from, r.dir, L[i].center, L[i].half + vec3(0.1f), quat(1, 0, 0, 0)); if (t >= 0 && t < best) { best = t; pick = Pick::Building; pickedAt = (int)i; } } }
    if (pick != Pick::None || !g.on) return; { const auto& N = game.world.data.nodes; for (size_t i = 0; i < N.size(); i++) if (N[i].degree > 2 && !N[i].ring && glm::length(N[i].pos - vec2(g.at.x, g.at.z)) < std::max(5.f, N[i].size * 0.5f) && std::fabs(N[i].y - g.at.y) < 3) { pick = Pick::Junction; pickedAt = (int)i; return; } }
    { const unsigned was = targets; targets = 4; const Target t = aim(ray(at)); targets = was; if (t.what == 2 && t.index < 0) for (auto& q : layer.roads) if (q.id == t.id && groundKind(q.kind) >= 0) { pick = Pick::Drawn; picked = q.id; return; } } // ground laid out: anywhere on it
    for (auto& q : layer.roads) for (size_t k = 0; k < q.points.size(); k++) { const vec2 at2(g.at.x, g.at.z), a(q.points[k][0], q.points[k][2]), d2 = k + 1 < q.points.size() ? vec2(q.points[k + 1][0], q.points[k + 1][2]) - a : vec2(0); const float t = saturate(glm::dot(at2 - a, d2) / std::max(glm::dot(d2, d2), 0.01f)); const RoadKind* K = roadKind(q.kind); if (glm::length(a + d2 * t - at2) < (q.radius > 0 ? q.radius + 5.f : K ? K->width * 0.5f : 5.f)) { pick = Pick::Drawn; picked = q.id; return; } }
    const auto& D = game.world.data; float near_ = 1e9f;
    for (size_t i = 0; i < D.edges.size(); i++) { auto& e = D.edges[i]; const vec2 a = D.nodes[e.a].pos, d = D.nodes[e.b].pos - a, q = vec2(g.at.x, g.at.z) - a; const float t = saturate(glm::dot(q, d) / std::max(glm::dot(d, d), 0.01f)), l = glm::length(q - d * t); if (l < e.width * 0.5f + 0.5f && l < near_ && std::fabs(lerpf(D.nodes[e.a].y, D.nodes[e.b].y, t) - g.at.y) < 3) { near_ = l; pick = Pick::Road; pickedAt = (int)i; } }
}

// ------------------------------------------------------------------ trying it
void Editor::play() {
    if (playing) return; const auto& D = game.world.data; float best = 1e9f, way = yaw; vec3 lane = target; // the right-hand lane of the nearest street, heading the way we look
    for (auto& e : D.edges) { if (e.tunnel) continue; const vec2 a = D.nodes[e.a].pos, d = D.nodes[e.b].pos - a; const float t = std::clamp(glm::dot(vec2(target.x, target.z) - a, d) / std::max(glm::dot(d, d), 0.01f), 0.2f, 0.8f), l = glm::length(vec2(target.x, target.z) - a - d * t); if (l >= best) continue; best = l; vec2 f = glm::normalize(d); if (glm::dot(f, vec2(std::sin(yaw), std::cos(yaw))) < 0) f = -f; const vec2 c = a + d * t + vec2(-f.y, f.x) * std::min(e.width * 0.22f, 3.6f); lane = vec3(c.x, lerpf(D.nodes[e.a].y, D.nodes[e.b].y, t), c.y); way = std::atan2(f.x, f.y); }
    const RayHit h = game.physics.castRay(vec3(target.x, 400, target.z), vec3(0, -1, 0), 600, true); vec3 at = h.hit ? h.point : target; const float soil = D.heightAt(at.x, at.z); if (at.y > soil + 1.5f || soil < WATER_LEVEL) { at = lane; if (const RayHit k = game.physics.castRay(lane + vec3(0, 4, 0), vec3(0, -1, 0), 12, true); k.hit) at = k.point; } // not on a roof
    playing = true; holding.clear(); noting = false; input->handsOff = false; game.bare = false; game.paused = game.showMap = false; game.dev.god = game.dev.quiet = false; game.playerHealth = 100; game.audio.pause(false);
    if (playCar) at = lane; game.devGo(at); game.player.teleport(at + vec3(0, 0.3f, 0), yaw); game.camYaw = playCar ? way : yaw; game.camPitch = -0.12f; game.streamVehicles();
    if (playCar) { for (size_t i = game.vehicles.size(); i-- > 0;) if (glm::length(game.vehicles[i].v->position() - lane) < 8) game.eraseVehicle(game.vehicles[i].v.get()); if (const VehicleDef* d = game.vehicleLib.get(playModel)) { game.devSpawn(*d, true); if (game.current) game.current->place(lane + vec3(0, 0.6f, 0), way); } }
    SDL_SetWindowRelativeMouseMode(window, true); ImGui::SetWindowFocus(nullptr);
}
void Editor::stop() {
    if (!playing) return; playing = false; const vec3 was = game.playerTargetPos(); if (game.current) { game.current->occupied = false; game.current = nullptr; game.player.teleport(was + vec3(0, 1, 0), game.player.yaw); } for (auto* v : game.dev.made) { bool there = false; for (auto& e : game.vehicles) there |= e.v.get() == v; if (there) game.eraseVehicle(v); } game.dev.made.clear(); game.clearWanted(nullptr); game.paused = game.showMap = false; game.shopOpen = -1; game.menuPage = 0; game.wantsQuit = false; game.dev.god = game.dev.quiet = true; game.dev.open = false;
    input->handsOff = true; SDL_SetWindowRelativeMouseMode(window, false); game.audio.pause(true); target = was; say("Back in the editor");
}

void Editor::event(const SDL_Event& e) {
    if (e.type == SDL_EVENT_KEY_DOWN && e.key.key == SDLK_F7 && !e.key.repeat) { if (playing) stop(); else play(); return; }
    if (playing) { const VkExtent2D s = renderer->screenSize(); input->handleEvent(e, (int)s.width, (int)s.height); if (e.type == SDL_EVENT_WINDOW_FOCUS_LOST) game.onFocusLost(); if (e.type != SDL_EVENT_KEY_UP && e.type != SDL_EVENT_MOUSE_BUTTON_UP) return; }
    ImGui_ImplSDL3_ProcessEvent(&e);
}

void Editor::frame(float dt) {
    game.bare = !playing; ImGui_ImplVulkan_NewFrame(); ImGui_ImplSDL3_NewFrame(); ImGui::NewFrame(); ImGuizmo::BeginFrame(); toastT -= dt;
    if (!script.empty()) order();
    if (playing) {
        game.update(dt); if (game.wantsQuit) stop(); else { auto* d = ImGui::GetForegroundDrawList(); const char* t = "Testing   F7: back to the editor"; const ImVec2 z = ImGui::CalcTextSize(t), s = ImGui::GetIO().DisplaySize; const ImVec2 p((s.x - z.x) * 0.5f, 10 * ui); d->AddRectFilled({p.x - 12 * ui, p.y - 5 * ui}, {p.x + z.x + 12 * ui, p.y + z.y + 5 * ui}, IM_COL32(10, 14, 20, 170), 6 * ui); d->AddText(p, TEAL, t); }
        ImGui::Render(); game.render(); return;
    }
    if (speed) { if (glm::length(vec2(target.x, target.z) - vec2(game.playerTargetPos().x, game.playerTargetPos().z)) > 70 && dist < 700) game.devGo(vec3(target.x, game.world.data.heightAt(target.x, target.z), target.z)); input->a = Actions{}; for (int i = 0; i < speed && !playing; i++) { game.update(std::min(dt, 0.033f)); input->a = Actions{}; } game.wantedStars = 0; }
    else { game.weather.update(dt, game.hour, target); if (game.weather.mapDirty) { renderer->setWeatherMap(game.weather.map.data(), Weather::MAP_N, Weather::MAP_ORIGIN, Weather::MAP_SIZE); game.weather.mapDirty = false; } game.gameTime += dt; }
    if (speed != tried) { tried = speed != 0; game.audio.pause(!tried); }
    camera(dt); ImGuizmo::SetOrthographic(false); ImGuizmo::SetRect(0, 0, ImGui::GetIO().DisplaySize.x, ImGui::GetIO().DisplaySize.y); ImGuizmo::SetDrawlist(ImGui::GetBackgroundDrawList());
    settle(); windows(); shortcuts(); if (playing) { ImGui::Render(); game.render(); return; } overlay();
    auto& io = ImGui::GetIO(); const vec2 m(io.MousePos.x, io.MousePos.y); const bool over = !io.WantCaptureMouse && !ImGuizmo::IsOver() && !ImGuizmo::IsUsing(); static vec2 down(0); if (bridgeHandles() || areaHandles()) { down = vec2(-1e6f); } else if (mode == Mode::Bulldoze && holding.empty() && !noting) bulldozer(); else if (mode == Mode::Roads && holding.empty() && !noting) roadTool(); else if (mode == Mode::Ground && holding.empty() && !noting) groundTool(); else if (mode == Mode::Water && holding.empty() && !noting) waterTool(); else if (mode == Mode::Foliage && holding.empty() && !noting) foliageTool(); else if (over && ImGui::IsMouseClicked(0)) down = m; if (mode == Mode::Select || !holding.empty() || noting) if (over && ImGui::IsMouseReleased(0) && glm::length(m - down) < 6 * ui) click(m);
    if(over && !ImGui::IsAnyMouseDown() && !ImGui::IsPopupOpen(nullptr,ImGuiPopupFlags_AnyPopup)){
        const Ray cursor=ray(m);
        auto label=traffic_debug::hover(game.vehicles,[&](const Vehicle& car){
            return rayBox(cursor.from,cursor.dir,car.position(),car.def.size*0.5f,car.rotation());
        },[&](float t){
            const Hit surface=ground(cursor);
            return !surface.on || t<=glm::length(surface.at-cursor.from)+0.3f;
        });
        if(!label.empty())ImGui::SetTooltip("%s",label.c_str());
    }
    bool shown = false; if (!holding.empty() && !io.WantCaptureMouse) if (const Hit g = ground(ray(m)); g.on) { game.world.shapeOf(*renderer, holding); const Placed p = ghost(g.at); game.world.data.placed.push_back(p); shown = true; if (auto* q = prefabs::model(holding)) frameBox(p.pos + p.rot * ((q->mn + q->mx) * 0.5f), (q->mx - q->mn) * 0.5f, p.rot, TEAL, 1.5f); facing(p, TEAL); }
    ImGui::Render(); game.render(); if (shown) game.world.data.placed.pop_back();
}
