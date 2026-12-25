#pragma once
// Local pathfinding for people on foot: A* over a 1 m grid rasterised on demand from the world's collision boxes
// and any parked cars. Only used when the straight line is blocked.
#include "world/worldgen.h"

namespace footnav {
// Straight line a->b clear of the given boxes (2D, with a body's width)?
bool clearOf(const std::vector<CollisionBox>& boxes, vec2 a, vec2 b, float y);
// Waypoints from `from` to `to` (or the closest reachable spot to it), start excluded. False if there is no way.
bool path(const WorldData& w, const std::vector<CollisionBox>& cars, vec3 from, vec3 to, std::vector<vec2>& out,
          float body = 0.42f, bool* reached = nullptr);
}
