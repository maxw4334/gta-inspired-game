#pragma once
#include "world/worldgen.h"
// Ships that come and go, and the cranes that work them. Everything is a plain function of the clock and of where the berth is, so
// nothing has to be kept or saved, and every ship is where it should be whenever the player gets there.
namespace harbor {
constexpr float MOORED = 240, SAIL = 130, ROUND = MOORED + 2 * SAIL, WORK = 60; // seconds; a crane takes a container ashore in one spell of WORK, and puts one aboard in the next
constexpr float AWAY = 1000;                                                     // metres along the coast to where they come out of the haze
constexpr float SIDE = 16.7f;                                                    // from the middle of the crane to the middle of the ship
bool berth(const std::string& model);                                            // is this a place where ships lie?
struct Ship { vec3 pos{0}; int which = 0; bool moored = false; float since = 0; int visit = 0; }; // which of the two ships; since it tied up
Ship ship(const Placed& berth, double clock);
// The boats of guests (boat_moorings in the map's rows): one calls every so many minutes, stays a while, and goes. -z of the slip is the water.
struct Boat { vec3 pos{0}; float yaw = 0; int which = 0; bool here = false, tied = false; };
Boat boat(const Placed& owner, const Slip& s, float minute);
struct Crane { float out = 0, low = 0; bool loaded = false; bool onQuay = false; int color = 0; }; // trolley toward the ship; the hook below it; what hangs there; what stands between its legs
Crane crane(const std::vector<Placed>& all, const Placed& crane, double clock);
}
