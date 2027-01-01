#pragma once
#include "world/worldgen.h"
// The small pictures on the maps. Colour says what sort of place it is: teal what is his, coral shops, gold business after dark,
// blue the city's services, slate the rest.
namespace mapicon {
vec4 family(const Landmark& l);
void draw(const Landmark& l, float x, float y, float r, bool chosen = false);
enum Service { ModShop, PayNSpray, Gas, EvCharger, Storage, DropOff, CarWash, SERVICES }; // what is done to cars, each with a picture and a color of its own (the legend in data/venues.json)
int service(const Landmark& l); const char* serviceName(int k); void service(int k, float x, float y, float r, bool chosen = false); // service(l): -1 when it is none of them
void car(float x, float y, float r);                             // one of his own
void pin(float x, float y, float r, bool mainJob, bool ready);    // a contact: its point is at x, y
}
