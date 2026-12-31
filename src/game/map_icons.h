#pragma once
#include "world/worldgen.h"
// The small pictures on the maps. Colour says what sort of place it is: teal what is his, coral shops, gold business after dark,
// blue the city's services, slate the rest.
namespace mapicon {
vec4 family(const Landmark& l);
void draw(const Landmark& l, float x, float y, float r, bool chosen = false);
void car(float x, float y, float r);                             // one of his own
void pin(float x, float y, float r, bool mainJob, bool ready);    // a contact: its point is at x, y
}
