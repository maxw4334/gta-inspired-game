#pragma once
#include "game/traffic_policy.h"
#include "game/stop_debug.h"
#include "game/dispatch.h"
#include "game/car_security.h"
#include "game/auto_drive.h"
// AI drivers for traffic cars: follow lanes along the road graph (drive on the right), pick a new road at each
// intersection, keep their distance to whatever is ahead, stop for lights and stop signs and give way as they should.
// How they take what the player does on the road is in game_road.cpp.
#include "world/worldgen.h"
#include "core/common.h"
#include <algorithm>

class Vehicle;

struct DriverAI {
    std::string trip_purpose,destination_name;
    int destination=-1;
    unsigned tripId=0;
    autoDriveState escape;
    bool reversingNow=false;
    float retryRoute=0;
    std::vector<int> routeEdges;
    int from = -1, to = -1;   // current edge, travelling from node `from` to node `to`
    int edge = -1;
    int nextEdge = -1, nextTo = -1;
    bool cautiousStop = false;
    float cruise = 12.f;      // personal speed preference multiplier applied to the road limit
    float wallTime = 0, stuck = 0, wait = 0;
    bool panic = false;       // floor it (after being shot at / crashed into)
    float panicTimer = 0;
    bool enabled = true;
    int bay = -1;
    float bayScan = 4.f, bayTime = 0;
    float behind = 0; // seconds held up by somebody slower in this lane
    float pinned = 0, chosen = 0, knot = 0, yieldTime = 0, stalledFor = 0;
    const void* stalled = nullptr;
    float blocked = 0;        // seconds held up by something in the way
    float hold = 0;           // seconds to stand on the brakes whatever else
    float pass = 0;           // seconds left pulling out round a parked car
    float turned = 0; // which way it came round the last corner
    float pocket = 0; // out in the turning lane, metres to the left
    float skirt = 0, skirtTo = 0; // easing over round something that stands in the lane, metres to the left: now, and wanted
    float passBy = 3.3f;      // how far over, to the left
    int tries = 0;            // times they have had to back out in one go
    float backing = 0;        // seconds left reversing out of a knot
    int lane = 1, nextLane = 1; // on a wide road: 0 at the left, increasing rightwards (single lane uses 1)
    int wantLane = -1;        // to be changed to at the last moment
    // who is at the wheel
    enum Temper : uint8_t { Calm, Timid, Hothead, Hurried } temper = Calm; // Hurried: runs ambers, cuts across for a turn
    float react = 0.5f;       // seconds before they move or respond
    float fear = 0, anger = 0; // of the player's driving, fading; past 1 they do something about it
    float caution = 0;        // seconds of driving slowly after a fright
    float swerve = 0, side = 0; // seconds left of steering clear, and to which side (1 right)
    float shaken = 0;         // seconds left stopped with the hazards on
    float quiet = 0;          // seconds before they can be startled again
    float honk = 0, honkIn = -1; // horn: seconds left, and seconds until they lean on it
    float greenFor = 0;       // how long whoever is in front has kept them from a green light
    // at a junction
    float lineTime = 0;       // seconds stood at the line
    commute::StopTicket ticket; // its place in the order of arrival
    bool go = false;          // has decided to go
    bool waiting = false;     // held by a light, a sign or right of way (not stuck)
    bool blockedByPlayer = false;
    traffic_debug::Reason stop_reason{};
    float stopped_seconds=0;
    vec2 heldAt{0}; float limit = 0; // debug: what holds them up
};

// Something the AI must not drive into.
// dir: which way it points (zero for people); halfW: half its width. parked: standing with nobody about to move it.
struct TrafficBody { vec3 pos; vec3 vel; float radius; const void* id; vec2 dir{0}; float halfW = 0.4f; bool parked = false; int signal = 0; bool player = false; uint32_t serial = 0; bool queued = false;
    bool kerb = false; }; // somebody on the pavement, not in the road. Last: the rest is filled in by position

struct TrafficLane { vec2 a, b; float y0, y1; };

class TrafficSystem {
public:
    theft::Security security;
    std::set<int> blockedRoads,solidLines;
    std::map<int,float> overhead;
    autoDriveState autoDrive;
    DriverAI gpsDriver;
    std::vector<int> gpsEdges,gpsLanes;
    void pilot(Vehicle&, const std::vector<TrafficBody>&, float, Rng&, const std::vector<vec2>&,
               size_t, int, float&, float&, float&, bool&);
    dispatch::State<vec3> reports;
    int reportedLender = -1; // only the address dispatch actually received
    vec2 focus{0}; bool filling = false; // where the player is; true: just arrived, so cars may stand anywhere
    mutable std::vector<int> nearEdges; mutable vec2 nearFrom{1e9f};
    void init(const WorldData* w, bool lowEnd) { gpsEdges.clear();gpsLanes.clear();solidLines.clear();blockedRoads.clear();overhead.clear();view={};collect={};remote.clear();recovery.clear();turns.clear();exits.clear();world = w; maxCars = lowEnd ? 23 : 64; }
    int turnSignal(const DriverAI& ai, vec2 at) const; // 1 left, -1 right, 0 straight on
    int turnSide(const DriverAI& ai) const;            // the turn planned at the next junction, however far
    // Lane geometry of edge e travelled from node `from`; k: 0 at the left, increasing rightwards (single lane uses 1) (the same on narrow roads).
    TrafficLane lane(int e, int from, int k = 1) const;
    int lanes(int edge, int from = -1) const;
    // Choose a spawn spot: an edge + direction on a lane between rMin..rMax from p and out of view. Returns false if none.
    bool pickSpawn(vec3 p, vec3 camPos, vec3 camFwd, float rMin, float rMax, Rng& rng, vec3& pos, float& yaw, DriverAI& ai, bool civilian = true) const;
    // One fixed step of driving; writes throttle/brake/steer.
    void drive(DriverAI& ai, Vehicle& v, const std::vector<TrafficBody>& bodies, float dt, Rng& rng, float& throttle, float& brake, float& steer, const std::vector<vec2>* path = nullptr, size_t at = 0);
    // Take up the lane closest to where the car is, going the way it points.
    void join(const Vehicle& v, DriverAI& ai) const;
    float localHour = 18.2f;
    int maxCars = 20; int busy = 0; // busy: Settings::busy, or BK_BUSY
    float more() const { static constexpr float PC[] = {1, 1.25f, 1.6f, 2}, PHONE[] = {1, 1.1f, 1.25f, 1.4f}; return (maxCars < 24 ? PHONE : PC)[busy]; }
    static bool openRoad(const RoadEdge& e) { return e.type == RoadType::Highway || e.bridge || e.rural || e.tunnel; }
    // police cars running with sirens this frame (traffic pulls over for them)
    std::vector<TrafficBody> sirens;
    commute::View view,collect;
    std::vector<commute::RemoteTrip> remote;
    unsigned completedTrips=0;
    bool surveyStep=false;
    float surveyTime=0;
    struct Recovery {unsigned serial; vec2 position; float ttl;};
    std::vector<Recovery> recovery;
    void assignTrip(DriverAI&,unsigned) const;
    int routed(DriverAI&,const Vehicle* car=nullptr) const;
    struct ExitClaim { int node, edge, lane; const void* car; float ttl; uint32_t serial = traffic_debug::none; commute::XY start{},finish{}; };
    std::vector<ExitClaim> exits;
    void newStep(float dt) {
        for(auto& t:remote)t.remaining-=dt;
        completedTrips+=unsigned(std::erase_if(remote,[](const auto& t){return t.remaining<=0;}));
        surveyStep=(surveyTime-=dt)<=0;
        if(surveyStep){view=std::move(collect);collect={};surveyTime=.5f;}
        for(auto& r:recovery)r.ttl-=dt;
        std::erase_if(recovery,[](const auto& r){return r.ttl<=0;});
        for (auto& x : exits) x.ttl -= dt;
        exits.erase(std::remove_if(exits.begin(), exits.end(), [](const ExitClaim& x) { return x.ttl <= 0; }), exits.end());
        clock += dt; for (auto& t : turns) t.left -= dt; turns.erase(std::remove_if(turns.begin(), turns.end(), [](const Turn& t) { return t.left <= 0; }), turns.end()); }
    float clock = 0;                                 // as World::clock: the lights go by it
    static void character(DriverAI& ai, Rng& rng, District district = District::Ocean, float hour = 12.f, float x = 0, float z = 0);   // makes up a driver
    float roadSpeed(const RoadEdge& e) const;        // what people do on it

private:
    const WorldData* world = nullptr;
    int chooseNext(int edge, int atNode, int lane, Rng& rng) const;
    void bendLanes(TrafficLane& l, TrafficLane& n, int node) const;
    struct Turn { int node; const void* who; float left; commute::Arrival arrival{}; bool granted=false; }; // whose turn it is where everyone stops
    std::vector<Turn> turns;
    // Would going now cut someone off? within: seconds they are away; mine: my way in; turn: where I am going (1 left, -1 right)
    bool crossingClear(const Vehicle& v, int node, vec2 mine, int turn, const std::vector<TrafficBody>& bodies, float within, bool oncomingOnly, uint32_t* blocker=nullptr) const;
};

