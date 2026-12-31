#pragma once
#include "core/common.h"
#include <string>
#include <vector>

// Changes somebody made to the city itself: roads drawn, and things of the generator's taken away. They go into generateWorld(),
// which builds everything else round them: levelling, junctions, lights, signs, sidewalks, parking, the map. Everything is found
// again by where it is, never by its number, so that a change to the generator does not spoil them.
struct RoadKind { const char* id; const char* name; float width; uint8_t tier; bool dirt, median, walk; const char* say; };
inline constexpr RoadKind ROAD_KINDS[] = {
    {"alley", "Alley", 8, 4, false, false, false, "Narrow, no sidewalks, no parking"},
    {"street", "Street", 14, 4, false, false, true, "Two lanes, cars parked here and there"},
    {"main", "Main street", 14, 3, false, false, true, "Two lanes, marked parking, more traffic"},
    {"avenue", "Avenue", 20, 2, false, false, true, "Four lanes and a turning lane"},
    {"boulevard", "Divided boulevard", 20, 2, false, true, true, "Four lanes with a planted strip between"},
    {"highway", "Highway", 16, 1, false, false, false, "Fast, no sidewalks"},
    {"dirt", "Dirt road", 9, 4, true, false, false, "For the country"},
};
inline const RoadKind* roadKind(const std::string& id) { for (auto& k : ROAD_KINDS) if (id == k.id) return &k; return nullptr; }

struct MapEdits {
    struct Road { std::string id, kind; std::vector<vec3> points; }; // x, z along the middle; y: metres above the ground (over water a bridge comes by itself)
    struct Ring { std::string id; vec2 at{0}; float radius = 18; };   // a roundabout: takes the place of the junction it is put on
    struct Gone { enum What : uint8_t { Building, Road, Prop } what = Building; vec2 at{0}; }; // the middle of the lot, of the stretch of road, the foot of the thing
    std::vector<Road> roads; std::vector<Ring> rings; std::vector<Gone> gone;
    bool empty() const { return roads.empty() && rings.empty() && gone.empty(); }
};
