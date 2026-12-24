#pragma once
// AI drivers for traffic cars: follow lanes along the road graph (drive on the right), pick a new road at each
// intersection, keep their distance to whatever is ahead and give way inside intersections.
#include "world/worldgen.h"
#include "core/common.h"

class Vehicle;

struct DriverAI {
    int from = -1, to = -1;   // current edge, travelling from node `from` to node `to`
    int edge = -1;
    int nextEdge = -1, nextTo = -1;
    float cruise = 12.f;      // personal speed preference multiplier applied to the road limit
    float stuck = 0, wait = 0;
    bool panic = false;       // floor it (after being shot at / crashed into)
    float panicTimer = 0;
    bool enabled = true;
    float blocked = 0;        // seconds held up by something in the way
    float hold = 0;           // seconds to stand on the brakes whatever else
    float pass = 0;           // seconds left pulling out round a parked car
};

// Something the AI must not drive into.
// dir: which way it points (zero for people); halfW: half its width. parked: standing with nobody about to move it.
struct TrafficBody { vec3 pos; vec3 vel; float radius; const void* id; vec2 dir{0}; float halfW = 0.4f; bool parked = false; };

struct TrafficLane { vec2 a, b; float y0, y1; };

class TrafficSystem {
public:
    void init(const WorldData* w, bool lowEnd) { world = w; maxCars = lowEnd ? 10 : 20; }
    int turnSignal(const DriverAI& ai, vec2 at) const; // 1 left, -1 right, 0 straight on
    // Lane geometry of edge e travelled from node `from`.
    TrafficLane lane(int e, int from) const;
    // Choose a spawn spot: an edge + direction on a lane between rMin..rMax from p and out of view. Returns false if none.
    bool pickSpawn(vec3 p, vec3 camPos, vec3 camFwd, float rMin, float rMax, Rng& rng, vec3& pos, float& yaw, DriverAI& ai) const;
    // One fixed step of driving; writes throttle/brake/steer.
    void drive(DriverAI& ai, Vehicle& v, const std::vector<TrafficBody>& bodies, float dt, Rng& rng, float& throttle, float& brake, float& steer) const;
    // Take up the lane closest to where the car is, going the way it points.
    void join(const Vehicle& v, DriverAI& ai) const;
    int maxCars = 20;
    // police cars running with sirens this frame (traffic pulls over for them)
    std::vector<TrafficBody> sirens;

private:
    const WorldData* world = nullptr;
    int chooseNext(int edge, int atNode, Rng& rng) const;
    float roadSpeed(const RoadEdge& e) const;
};
