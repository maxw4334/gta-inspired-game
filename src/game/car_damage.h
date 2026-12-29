#pragma once
// Crash damage of one car: dents pressed into its own copy of the body, crumpled bonnets, scrapes down to bare metal,
// broken lamps and glass, parts that come off, and what a hard hit does to the engine and steering.
// Hits are noted when they happen; the meshes are only made and bent once the car is close enough to be seen.
#include "game/car_mesh.h"
#include "render/renderer.h"

struct Dent {
    vec3 a, b;           // the stretch of the car that was hit, body space
    vec3 dir;            // the way the metal is pushed, body space
    float depth = 0;     // metres
    float radius = 0.5f;
    float scrape = 0;    // paint taken off, 0..1
    float seed = 0;
};

struct DamageEvent { enum Kind { Glass, Lamp, Part } kind; vec3 at; int part = 0; bool cracked = false; }; // body space

class CarDamage {
public:
    explicit CarDamage(const VehicleDef& d) : def(d) {}
    ~CarDamage();
    // speed: what the hit was worth, as metres per second into a solid wall
    void hit(const vec3* points, int n, vec3 dir, float speed, std::vector<DamageEvent>& out);
    void scrape(vec3 at, vec3 dir, float amount);
    bool bullet(vec3 from, vec3 dir, std::vector<DamageEvent>& out); // true if it went through a window
    void smashWindow(int side, std::vector<DamageEvent>& out); // the front door's: 0 the driver's side
    void blast(std::vector<DamageEvent>& out);
    // Brings the bent meshes up to date. budget: how many dents may be worked in this frame, shared by all cars.
    void update(Renderer& r, int& budget);

    GpuMesh* mesh(int i) const { return gpu[i]; } // CarMeshes order: paint, trim, glass, then the distant paint and trim, then the detailed cabin
    bool ready() const { return gpu[0] != nullptr; }
    int lampsBroken() const { return lamp[0] + lamp[1]; } // headlamps
    float engineWear = 0; // 0..1: lost power, steam. Only hits hard enough to reach it count
    float bodyWear = 0;   // 0..1: bent and scraped panels. Looks and price, nothing else
    float steerPull = 0;  // radians at the front wheels, + = right
    float bent[4]{};      // wheels knocked out of true, radians

private:
    static constexpr int MESHES = 6;
    const VehicleDef& def;
    Renderer* owner = nullptr;
    std::vector<Dent> dents;
    size_t applied = 0;
    bool dirty = false;
    bool lamp[4]{};                      // front left, front right, rear left, rear right
    bool part[(int)CarPart::COUNT]{};    // gone
    struct Pane { uint8_t state = 0; vec3 at{0}; };
    std::vector<Pane> panes;             // one per glass part and side; state 1 cracked, 2 gone
    std::vector<Vertex> verts[MESHES];
    GpuMesh* gpu[MESHES]{};
    void bend(int m, const Dent& d);
    void applyState(int m);
    void breakPane(size_t i, vec3 at, bool whole, std::vector<DamageEvent>& out);
    void around(vec3 p, float depth, float radius, std::vector<DamageEvent>& out);
};
