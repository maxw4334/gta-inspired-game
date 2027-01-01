#pragma once
#include <memory>
#include <string>
// What every street is called: GPT's table (data/streets.json, builder/streets.h) with the names people gave in the World Builder over
// it, and the roads they drew. Made once with the city; signs, GPS, police radio and editor all ask this one.
namespace builder { struct StreetIndex; struct Street; }
struct MapEdits; struct WorldData; struct RoadEdge;
std::shared_ptr<builder::StreetIndex> nameStreets(const MapEdits* edits);
void dropGone(builder::StreetIndex& names, const WorldData& w);         // the roads that are not there any more
const builder::Street* streetOf(const WorldData& w, const RoadEdge& e); // nullptr: it has no name
std::string shortName(const builder::Street& s);                        // as on a sign: MANGO ST
