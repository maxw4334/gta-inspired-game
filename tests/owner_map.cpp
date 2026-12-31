// The owner's own map (tests/maps/owner_dec31.json, 31 December) through the real generator: everything they drew has to join.
// Needs the game's objects, like tests/builder.cpp. Run it from the repository's root.
#include "builder/layer.h"
#include "world/worldgen.h"
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <queue>
int main() {
    namespace fs = std::filesystem; const fs::path dir = fs::temp_directory_path() / "breakaway_owner_map"; fs::create_directories(dir / "maps/port_solace"); fs::copy_file("tests/maps/owner_dec31.json", dir / "maps/port_solace/edits.json", fs::copy_options::overwrite_existing);
    setenv("BK_CAPTURE_DIR", dir.c_str(), 1); const builder::Layer layer = builder::current(); const MapEdits edits = builder::editsOf(layer); static WorldData w; generateWorld(w, 1337, &edits); int bad = 0; auto need = [&](bool ok, const char* what) { if (!ok) { printf("FAIL %s\n", what); bad++; } };
    need(edits.roads.size() == 25 && edits.rings.size() == 2, "all roads and rings are read");
    for (auto& r : edits.rings) { int arms = 0; for (auto& n : w.nodes) if (n.ring && n.degree > 2 && std::fabs(glm::length(n.pos - r.at) - r.radius) < 1.f) arms++; printf("ring at %.0f, %.0f: %d roads come in\n", r.at.x, r.at.y, arms); need(arms > 0, "a roundabout has a road to it"); }
    // from Palm Isle one can drive to downtown, and back
    std::vector<std::vector<int>> out(w.nodes.size()), in(w.nodes.size()); for (auto& e : w.edges) { out[e.a].push_back(e.b); in[e.b].push_back(e.a); if (!e.oneWay) { out[e.b].push_back(e.a); in[e.a].push_back(e.b); } }
    auto near_ = [&](vec2 p) { int b = -1; float d = 1e9f; for (size_t i = 0; i < w.nodes.size(); i++) if (w.nodes[i].degree > 0 && glm::length(w.nodes[i].pos - p) < d) { d = glm::length(w.nodes[i].pos - p); b = (int)i; } return b; };
    auto reach = [&](int a, int b, auto& way) { std::vector<uint8_t> seen(w.nodes.size()); std::queue<int> q; q.push(a); seen[a] = 1; while (!q.empty()) { const int n = q.front(); q.pop(); if (n == b) return true; for (int o : way[n]) if (!seen[o]) { seen[o] = 1; q.push(o); } } return false; };
    const int isle = near_({841, -607}), town = near_({-288, -529}); need(reach(isle, town, out), "Palm Isle leads to downtown"); need(reach(isle, town, in), "downtown leads to Palm Isle");
    float steep = 0; for (auto& e : w.edges) if (e.drawn && !e.ring) steep = std::max(steep, std::fabs(w.nodes[e.a].y - w.nodes[e.b].y) / std::max(1.f, glm::length(w.nodes[e.a].pos - w.nodes[e.b].pos))); printf("steepest drawn road: %.1f%%\n", steep * 100); need(steep < 0.13f, "nothing is steeper than one in eight");
    puts(bad ? "Owner map tests FAILED" : "Owner map tests passed"); return bad != 0;
}
