#pragma once
// Muzzle flashes, tracers, sparks, dust, blood, smoke, explosions, burning wrecks, tyre smoke and tyre marks.
// Smoke and flames are soft camera-facing puffs. Also yields one dynamic point light per frame.
#include "render/renderer.h"
#include <functional>
#include <unordered_map>

class Effects {
public:
    void init(Renderer& r);
    void destroy(Renderer& r);
    void update(float dt);
    void render(Renderer& r, GpuMesh* cube, dvec3 cam) const;
    // Brightest light this frame (for Lighting::point*). Returns false if none.
    bool light(vec3& pos, vec3& color, float& radius) const;

    void muzzle(vec3 pos, vec3 dir, float size);
    void casing(vec3 at, vec3 out, vec3 vel, bool shell);
    void magazine(vec3 at, vec3 vel); // an empty one, let go of
    void tracer(vec3 a, vec3 b);
    void impact(vec3 pos, vec3 normal, bool metal);
    void blood(vec3 pos, vec3 dir);
    void explosion(vec3 pos, float size);
    void fire(vec3 pos, float life, float size);
    void trail(vec3 pos, vec3 back, float amount, bool flame); // behind a rocket, a burning bottle, a round in the air
    void shockwave(vec3 pos, float size);                      // dust driven out along the ground
    void smoke(vec3 pos, float size);
    void tyreSmoke(vec3 pos, vec3 vel, float amount, bool dust); // from a tyre dragged over tarmac, or dirt thrown up
    // Tyre marks: one call per wheel per step. key tells the wheels apart; amount 0 lifts the pen.
    void shards(vec3 pos, vec3 vel, vec3 out, int n, vec3 color, float size); // broken glass, chips of plastic: they lie about for a while
    void crash(vec3 pos, vec3 out, vec3 vel, vec3 paint, float power);
    void splash(vec3 at, vec3 vel, float amount); // white water thrown up by an arm, a foot or a whole body going in
    void steam(vec3 pos, vec3 vel, float amount);
    void skid(uint64_t key, vec3 at, vec3 normal, float width, float amount);

    std::function<float(vec3)> ground; // height of whatever is under a point

private:
    struct Particle {
        vec3 pos, vel, color;
        float life, maxLife, size, grow, emissive, gravity, drag;
        bool sphere;
        float seed = 0, density = 1;
        bool chip = false; float floor = -1e9f;   // flat bit that bounces on the ground
    };
    struct Tracer { vec3 a, b; float life; };
    struct Flash { vec3 pos, dir; float size, age, roll; };
    std::vector<Flash> flashes;
    struct Light { vec3 pos, color; float radius, life, maxLife; };
    struct Fire { vec3 pos; float life, size, emit; };
    std::vector<Particle> parts;
    std::vector<Tracer> tracers;
    std::vector<Light> lights;
public:
    void glow(vec3 at, vec3 colour, float reach, float life) { lights.push_back({at, colour, reach, life, life}); }
private:
    std::vector<Fire> fires;
    struct Mark { vec3 a, b, n; float w, alpha, age; };
    struct Pen { vec3 last; float alpha; uint32_t tick; };
    std::vector<Mark> marks; size_t markAt = 0;
    std::unordered_map<uint64_t, Pen> pens;
    uint32_t tick = 0;
    GpuMesh *puffMesh = nullptr, *markMesh = nullptr;
    GpuMesh* sphereMesh = nullptr;
    Rng rng{77};
    void add(Particle p) { p.seed = rng.f(); if (parts.size() < 2200) parts.push_back(p); }
};
