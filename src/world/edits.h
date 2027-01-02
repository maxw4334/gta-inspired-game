#pragma once
#include "core/common.h"
#include <string>
#include <vector>

// Changes somebody made to the city itself: roads drawn, and things of the generator's taken away. They go into generateWorld(),
// which builds everything else round them: levelling, junctions, lights, signs, sidewalks, parking, the map. Everything is found
// again by where it is, never by its number, so that a change to the generator does not spoil them.
struct RoadKind { const char* id; const char* name; float width; uint8_t tier; bool dirt, median, walk; const char* say; uint8_t oneWay = 0; }; // oneWay: how many lanes, all of them the way it was drawn; 0: both ways. The ids are those of builder/coupling.h
inline constexpr RoadKind ROAD_KINDS[] = {
    {"alley", "Alley", 8, 4, false, false, true, "Narrow and slow, no parking"},
    {"street", "Street", 14, 4, false, false, true, "Two lanes, cars parked here and there"},
    {"oneway", "One-way street", 14, 3, false, false, true, "Two lanes, both the way you draw it", 2},
    {"main", "Main street", 14, 3, false, false, true, "Two lanes, marked parking, more traffic"},
    {"avenue", "Avenue", 20, 2, false, false, true, "Four lanes and a turning lane"},
    {"boulevard", "Divided boulevard", 20, 2, false, true, true, "Four lanes with a planted strip between"},
    {"highway", "Highway", 16, 1, false, false, false, "Fast, no sidewalks"},
    {"hwy2", "One-way highway", 12, 1, false, false, false, "Two lanes, both the way you draw it", 2},
    {"ramp", "Ramp", 7, 1, false, false, false, "One lane on or off a highway, the way you draw it", 1},
    {"dirt", "Dirt road", 9, 4, true, false, false, "For the country"},
};
inline const RoadKind* roadKind(const std::string& id) { for (auto& k : ROAD_KINDS) if (id == k.id) return &k; return nullptr; }

// What a piece of ground can be laid out as: a lot that was cleared, or one drawn on open ground.
struct GroundKind { const char* id; const char* name; const char* say; };
inline constexpr GroundKind GROUND_KINDS[] = {{"parking", "Parking lot", "Marked bays with cars in them, lamps, and a driveway to the nearest road"}, {"park", "Park", "Grass, palms and bushes"}, {"plaza", "Plaza", "Paving, planters and benches"}, {"lawn", "Lawn", "Just grass"}, {"yard", "Dock yard", "Containers in stacks behind a fence"}, {"beach", "Beach", "Sand, parasols and palms"}, {"apron", "Airport apron", "Bare concrete with taxi lines and lamps"}};
inline constexpr int GROUND_LOTS = 4; // as many of them suit a cleared lot in town; the rest are for areas drawn by hand
inline int groundKind(const std::string& id) { for (int i = 0; i < (int)(sizeof(GROUND_KINDS) / sizeof(GROUND_KINDS[0])); i++) if (id == GROUND_KINDS[i].id) return i; return -1; }

// Who goes first where roads meet, when somebody has decided it by hand. The numbers are RoadNode::Control.
struct RuleKind { const char* id; const char* name; const char* say; int control; };
inline constexpr RuleKind RULE_KINDS[] = {{"lights", "Traffic lights", "Signals on every approach, with crosswalks in town", 1}, {"stop", "Smaller road stops", "Stop signs on the smaller road; the bigger one runs through", 2}, {"allway", "All-way stop", "Stop signs everywhere: whoever came first goes first", 3}};
inline const RuleKind* ruleKind(const std::string& id) { for (auto& k : RULE_KINDS) if (id == k.id) return &k; return nullptr; }

struct MapEdits {
    struct Name { std::string id, root, suffix; bool locked = true; }; std::vector<Name> names; // streets named by hand: id as in street_names.h
    struct Road { std::string id, kind; std::vector<vec3> points; }; // x, z along the middle; y: metres above the ground (over water a bridge comes by itself)
    struct Ring { std::string id; vec2 at{0}; float radius = 18; };   // a roundabout: takes the place of the junction it is put on
    struct Gone { enum What : uint8_t { Building, Road, Prop } what = Building; vec2 at{0}; int fill = -1; }; // fill: GROUND_KINDS, for a lot
    struct Area { int kind = 0; vec2 mn{0}, mx{0}; std::vector<vec2> ring; }; struct Upgrade { vec2 at{0}; std::string kind; bool back = false; }; std::vector<Upgrade> upgrades; /* ring: its corners, if it is not a rectangle. Upgrade: the city's own road over this spot becomes another kind */ // the middle of the lot, of the stretch of road, the foot of the thing
    std::vector<Road> roads; std::vector<Ring> rings; std::vector<Gone> gone; std::vector<Area> areas; struct Level { vec2 at; float y; }; std::vector<Level> levels; /* how high the road runs over this spot, set by hand */ struct Rule { vec2 at; int control; }; std::vector<Rule> rules; struct Stroke { std::string id, kind; std::vector<vec2> path; float radius, value; }; std::vector<Stroke> ground; // world/terrain_edit.h
    struct WaterNode { vec2 p{0}; float width = 12, depth = 1.5f, y = 0, speed = 0; };
    struct Water { std::string id, preset; bool spline = false, channel = false, over = false, carve = true; float bank = 0.35f; std::vector<WaterNode> nodes; }; std::vector<Water> waters; // a polygon takes depth and height from its first node. over: also through roads and lots. bank: how steep, rise over run
    struct Foliage { std::string id, biome; std::vector<vec2> path; float radius = 20, density = 0.6f, small_ = 0.85f, big = 1.15f, spacing = 3, slope = 30; bool hug = false, erase = false; }; std::vector<Foliage> foliage; // a stroke of the brush
    bool empty() const { return waters.empty() && foliage.empty() && names.empty() && upgrades.empty() && roads.empty() && rings.empty() && gone.empty() && areas.empty() && ground.empty() && rules.empty() && levels.empty(); }
};
