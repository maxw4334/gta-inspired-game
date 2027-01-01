#pragma once
#include "world/worldgen.h"
#include <string>
#include <vector>
namespace builder { struct Prefab; }

// Everything that can be put down in the World Builder. Each is made by the same code that builds the city, for one lot round the
// origin: y = 0 is the ground, the street side looks along +z.
namespace prefabs {
// Where a thing belongs: what the World Builder's shelf can be narrowed down to.
enum Tag : unsigned { Beachfront = 1, Canal = 2, Industrial = 4, Suburb = 8, DowntownTag = 16, Hero = 32 };
inline constexpr struct { unsigned bit; const char* name; } TAGS[] = {{Beachfront, "Beachfront"}, {Canal, "Canal"}, {Industrial, "Industrial"}, {Suburb, "Suburb"}, {DowntownTag, "Downtown"}, {Hero, "Hero POI"}};
struct Info { const char *id, *category, *name; unsigned tags = 0; int front = 0; }; // front: which way its door or driveway looks, in degrees from +z (0, 90 is +x, 180, 270)
struct Model {
    MeshBuilder near_, far_;           // all of it; what is left of it in the distance
    MeshBuilder fence[2]; std::vector<FenceBay> fences; // as in ChunkData: each that stands on the map has its own
    std::vector<CollisionBox> boxes;
    std::vector<Plant> plants;
    std::vector<vec3> bays;            // where a car can be kept, or where somebody stands: the place's own marks
    std::vector<vec4> parks;           // parked cars: where, and which way they face
    std::vector<vec4> spots;           // floodlights: where on the ground, how strong
    vec3 mn{0}, mx{0};
    vec2 gate{0};                      // the way in for cars, along x on the street side: kept free of trees and lamps
};
const std::vector<Info>& all();
const Info* find(const std::string& id);
float frontOf(const std::string& id);        // the same in radians; 0 for what is not in the list
const Model* model(const std::string& id);   // made the first time it is asked for; null if there is none
void learn(const builder::Prefab& p);        // one that comes from a file (data/prefabs), or from one of the simple recipes
void settle(WorldData& w, const Placed& p);  // onto the map: its solid parts, its plants, no parked cars or trees inside it. Drawn by World::submit
bool blocks(const Placed& p, vec3 q, float pad, bool any = false); // would something standing at q be inside it, or in its way in?
vec3 bay(const Placed& p, int i);            // a mark of its own, on the map
}
