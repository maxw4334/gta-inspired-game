// Names of streets with the map that ships, and whose dispatcher speaks where. Run from the repository's root, with data beside the program.
#include "builder/layer.h"
#include "builder/streets.h"
#include "game/dispatch_radio.h"
#include "world/street_names.h"
#include "world/worldgen.h"
#include <cstdio>
#include <cstdlib>
#include <filesystem>
int main() {
    namespace fs = std::filesystem; const fs::path dir = fs::temp_directory_path() / "breakaway_street_names"; fs::create_directories(dir / "maps/port_solace"); fs::copy_file("data/map/port_solace.json", dir / "maps/port_solace/edits.json", fs::copy_options::overwrite_existing); setenv("BK_CAPTURE_DIR", dir.c_str(), 1);
    int bad = 0; auto need = [&](bool ok, const char* what) { if (!ok) { printf("FAIL %s\n", what); bad++; } };
    builder::Layer layer = builder::current(); layer.names.push_back({"s1", "Coral Test", "Way", true}); for (auto& r : layer.roads) if (r.id == "r-daecbcb4") layer.names.push_back({"c-" + r.id, "Runway", "Road", true});
    const MapEdits edits = builder::editsOf(layer); static WorldData w; generateWorld(w, 1337, &edits); need(w.streetNames != nullptr, "the city has names"); const auto& N = *w.streetNames;
    int named = 0, drawn = 0, drawnNamed = 0, all = 0; for (auto& e : w.edges) { if (e.ring) continue; all++; const auto* s = streetOf(w, e); named += s != nullptr; if (e.drawn) { drawn++; drawnNamed += s != nullptr; } } printf("%d of %d roads have a name, %d of %d drawn ones, %zu streets\n", named, all, drawnNamed, drawn, N.names.size()); need(named > all * 0.85f, "nearly every road has a name"); need(drawnNamed == drawn, "every drawn road has one");
    need(N.names.at("s1").display_name == "Coral Test Way" && N.names.at("s1").is_user_locked, "a name given by hand holds"); need(N.names.count("c-r-daecbcb4") && N.names.at("c-r-daecbcb4").display_name == "Runway Road", "a drawn road can be named");
    { builder::Layer other; other.names = layer.names; need(!builder::editsOf(other).empty(), "names alone are a change to the city"); need(builder::changesJson(layer).find("Coral Test") != std::string::npos, "and are saved"); }
    // no dispatcher speaks for somebody else's ground
    std::map<std::string, std::map<std::string, int>> who; for (auto& e : w.edges) { const vec2 m = (w.nodes[e.a].pos + w.nodes[e.b].pos) * 0.5f; who[dispatch::agency((int)w.districtAt(m.x, m.y))][districtName(w.districtAt(m.x, m.y))]++; } for (auto& [a, ds] : who) { printf("  %s:", a.c_str()); for (auto& [d, n] : ds) printf(" %s %d,", d.c_str(), n); puts(""); }
    need(std::string(dispatch::agency((int)w.districtAt(1660, -1150))) == "port_authority", "the airport is the Port Authority's"); need(std::string(dispatch::agency((int)w.districtAt(0, -600))) == "solace_pd", "downtown is the city's");
    std::map<std::string, int> coral; for (auto& s : N.spans) if (s.id == "s1") coral[dispatch::agency((int)w.districtAt((s.a[0] + s.b[0]) / 2, (s.a[2] + s.b[2]) / 2))]++; for (auto& [a, n] : coral) printf("  Coral Boulevard: %s %d pieces\n", a.c_str(), n);
    dispatch::Radio r; auto at = [] { return std::string("s1"); }; r.observe(true, true, 90, 0.1f, (int)District::Port, at); const auto* c = r.begin([] { return true; }); need(c && c->agency == "port_authority" && !r.allowBullhorn(), "the one who calls is fixed, and the bullhorn waits");
    r.observe(true, true, 130, 0.1f, (int)District::Downtown, at); need(r.playing() && r.playing()->agency == "port_authority", "driving into town does not change who is speaking"); need(r.begin([] { return true; }) == nullptr, "nobody cuts in"); r.lineEnded(); need(!r.replyDue(0.1f) && r.replyDue(0.5f) && r.playing()->agency == "port_authority", "the same dispatcher answers"); r.lineEnded(); need(r.allowBullhorn(), "then the channel is free");
    puts(bad ? "Street name tests FAILED" : "Street name tests passed"); return bad != 0;
}
