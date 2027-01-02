#pragma once
#include "builder/document.h"
#include "world/edits.h"
// What people have put on the map by hand: the placed models and the notes pinned to it. The game and the World Builder read the
// same thing: data/map/port_solace.json, which comes with the game, and over it the player's own changes, kept apart in the user
// folder (maps/port_solace/edits.json) so that a new version never writes over them. Rows are builder::Object, by id.
struct WorldData; struct Placed;
namespace builder {
struct Note { Id id; V3 position{}; std::string text; bool done=false; };
// Roads drawn, roundabouts, and things of the city's taken away go into the generator: world/edits.h.
struct RoadRow { Id id,kind; std::vector<V3> points; float radius=0; };   // a kind of GROUND_KINDS: two opposite corners
//   // kind "roundabout": one point and a radius
struct GoneRow { Id id,what; V3 at{}; std::string fill; };                                   // what: building, road, prop; at: where it stood. what "junction": who goes first there, fill one of RULE_KINDS; "height": the road over this spot runs at at[1]
struct GroundRow { Id id,kind; std::vector<V3> path; float radius=24,value=2; }; // a stroke over the ground: world/terrain_edit.h
struct NameRow { Id id,root,suffix; bool locked=true; }; // a street named by hand; id: of data/streets.json, or "c-" and that of a drawn road
struct WaterRow { Id id,preset="marsh_tannic"; bool spline=false,channel=false,over=false,carve=true; float bank=.35f; std::vector<std::array<float,6>> nodes; }; // x,z,width,depth,surface_y,flow_speed
struct FoliageRow { Id id,biome="glades_marsh"; std::vector<std::array<float,2>> path; float radius=20,density=.6f,smallest=.85f,biggest=1.15f,spacing=3,slope=30; bool hug=false,erase=false; };
bool same(const WaterRow&,const WaterRow&); bool same(const FoliageRow&,const FoliageRow&);
struct Layer { std::vector<Object> objects; std::vector<Note> notes; std::vector<RoadRow> roads; std::vector<GoneRow> gone; std::vector<GroundRow> ground; std::vector<NameRow> names; std::vector<WaterRow> waters; std::vector<FoliageRow> foliage; };
MapEdits editsOf(const Layer&);
bool same(const NameRow&,const NameRow&); bool same(const RoadRow&,const RoadRow&); bool same(const GoneRow&,const GoneRow&); bool same(const GroundRow&,const GroundRow&);
bool same(const Object&,const Object&); bool same(const Note&,const Note&);
Layer shipped();                              // what comes with the game
Layer current();                              // and with the player's changes over it
std::string editsPath();
bool saveEdits(const Layer&,std::string& why);// only what differs from shipped()
std::string changesJson(const Layer&);        // the same as text
std::string describe(const Layer&);           // in words, to send to somebody
const Catalog& models();                      // everything that can be put down: the city's own and data/prefabs
std::vector<Placed> placedOf(const Layer&);
}
