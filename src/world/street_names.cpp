#include "world/street_names.h"
#include "world/worldgen.h"
#include "world/edits.h"
#include "builder/streets.h"
#include "core/common.h"

std::shared_ptr<builder::StreetIndex> nameStreets(const MapEdits* edits) {
    auto all = std::make_shared<builder::StreetIndex>(); std::string text;
    try { if (!loadGameFile("data/streets.json", text)) throw std::runtime_error("data/streets.json is missing"); all->load(nlohmann::json::parse(text)); } catch (const std::exception& e) { LOGE("Street names: %s", e.what()); }
    if (!edits) return all;
    static const char* ROOTS[] = {"Anhinga", "Banyan", "Calusa", "Driftwood", "Egret Bay", "Frangipani", "Gumbo Limbo", "Heronwood", "Ibis Point", "Jacaranda", "Kingfisher", "Lantana", "Manatee", "Nightjar", "Osprey Bay", "Poinciana", "Quarry", "Royal Palm", "Sandpiper", "Tamarind", "Unity", "Verbena", "Waterlily", "Yellowtail", "Zephyr", "Buttonwood", "Cormorant", "Mahogany", "Spoonbill", "Tarpon", "Seagrape", "Coontie"};
    std::set<std::string> taken; for (auto& [id, s] : all->names) taken.insert(s.root_name);
    auto own = [&](const std::string& id) -> const MapEdits::Name* { for (auto& n : edits->names) if (n.id == id) return &n; return nullptr; };
    for (auto& r : edits->roads) { // a road that carries on from another keeps its name; any other gets one of its own
        if (r.points.size() < 2) continue; const std::string mine = "c-" + r.id; std::string id;
        if (!own(mine) && r.kind != "ramp") { float best = 0.819f;
            for (int end = 0; end < 2; end++) { const vec3 a = end ? r.points.back() : r.points.front(), b = end ? r.points[r.points.size() - 2] : r.points[1]; const vec2 out = glm::normalize(vec2(a.x - b.x, a.z - b.z) + vec2(1e-5f, 0));
                for (auto& e : all->spans) { const vec2 p(e.a[0], e.a[2]), q(e.b[0], e.b[2]), at(a.x, a.z); const float dp = glm::length(p - at), dq = glm::length(q - at); if (std::min(dp, dq) > 14.f || glm::length(q - p) < 1.f) continue; const vec2 on = glm::normalize(dp < dq ? q - p : p - q); if (const float fit = glm::dot(out, on); fit > best) { best = fit; id = e.id; } } } }
        if (id.empty()) { id = mine; builder::Street s; s.id = id; uint32_t h = 2166136261u; for (char c : r.id) h = (h ^ (uint8_t)c) * 16777619u; for (size_t k = 0; k < std::size(ROOTS); k++) { s.root_name = ROOTS[(h + k) % std::size(ROOTS)]; if (!taken.count(s.root_name)) break; } taken.insert(s.root_name);
            s.suffix = r.kind == "alley" ? "Alley" : r.kind == "main" ? "Avenue" : r.kind == "avenue" || r.kind == "boulevard" ? "Boulevard" : r.kind == "highway" || r.kind == "hwy2" ? "Expressway" : r.kind == "ramp" ? "Ramp" : r.kind == "dirt" ? "Trail" : "Street"; s.display_name = s.root_name + " " + s.suffix; s.tts_clip_id = s.id + "_custom"; all->names[id] = s; }
        for (size_t i = 0; i + 1 < r.points.size(); i++) { const vec3 &a = r.points[i], &b = r.points[i + 1]; all->spans.push_back({id, {a.x, a.y + 1.8f, a.z}, {b.x, b.y + 1.8f, b.z}}); }
    }
    for (auto& n : edits->names) if (auto it = all->names.find(n.id); it != all->names.end()) { auto& s = it->second; if (!n.root.empty()) { s.root_name = n.root; s.suffix = n.suffix; s.display_name = n.suffix.empty() ? n.root : n.root + " " + n.suffix; s.tts_clip_id = s.id + "_custom"; } s.is_user_locked = n.locked; }
    if (const char* out = getenv("BK_STREETS")) { nlohmann::json j; j["streets"] = nlohmann::json::array(); for (auto& [id, s] : all->names) if (s.tts_clip_id == id + "_custom") j["streets"].push_back({{"id", id}, {"root", s.root_name}, {"suffix", s.suffix}}); if (FILE* f = fopen(out, "wb")) { const std::string t = j.dump(1); fwrite(t.data(), 1, t.size(), f); fclose(f); } } // for tools/bake_dispatch.py --layer: names that are not in the survey
    return all;
}
static float beside(vec2 p, vec2 a, vec2 b) { const vec2 d = b - a; const float t = saturate(glm::dot(p - a, d) / std::max(glm::dot(d, d), 0.01f)); return glm::length(a + d * t - p); }
void dropGone(builder::StreetIndex& names, const WorldData& w) {
    std::erase_if(names.spans, [&](auto& s) { const vec2 a(s.a[0], s.a[2]), b(s.b[0], s.b[2]), m = (a + b) * 0.5f; for (auto& e : w.edges) { const vec2 p = w.nodes[e.a].pos, q = w.nodes[e.b].pos; if (beside(m, p, q) < 14.f) return false; } return true; });
}
const builder::Street* streetOf(const WorldData& w, const RoadEdge& e) {
    if (!w.streetNames || e.ring) return nullptr; const vec2 a = w.nodes[e.a].pos, b = w.nodes[e.b].pos, m = (a + b) * 0.5f, d = glm::normalize(b - a + vec2(1e-5f, 0)); const builder::Street* found = nullptr; float best = 16.f;
    for (auto& s : w.streetNames->spans) { const vec2 p(s.a[0], s.a[2]), q(s.b[0], s.b[2]); if (const float far_ = beside(m, p, q); far_ < best && std::fabs(glm::dot(glm::normalize(q - p + vec2(1e-5f, 0)), d)) > 0.8f) { best = far_; found = &w.streetNames->names.at(s.id); } } // along it, not across
    return found;
}
std::string shortName(const builder::Street& s) {
    static const char* const S[][2] = {{"Street", "ST"}, {"Avenue", "AVE"}, {"Boulevard", "BLVD"}, {"Expressway", "EXPY"}, {"Causeway", "CSWY"}, {"Drive", "DR"}, {"Road", "RD"}, {"Lane", "LN"}, {"Court", "CT"}, {"Alley", "ALY"}, {"Trail", "TRL"}, {"Ramp", "RAMP"}, {"Way", "WAY"}, {"Highway", "HWY"}, {"Place", "PL"}};
    std::string n = s.root_name; for (char& c : n) c = (char)std::toupper((unsigned char)c); if (s.suffix.empty()) return n; for (auto& k : S) if (s.suffix == k[0]) return n + " " + k[1]; std::string e = s.suffix; for (char& c : e) c = (char)std::toupper((unsigned char)c); return n + " " + e;
}
