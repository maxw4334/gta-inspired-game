#pragma once
// Stylized combat effects drawn with the shared cube / sphere meshes: muzzle flashes, tracers, sparks,
// dust, blood, smoke, explosions and burning wrecks. Also yields one dynamic point light per frame.
#include "render/renderer.h"

class Effects {
public:
    void init(Renderer& r);
    void destroy(Renderer& r);
    void update(float dt);
    void render(Renderer& r, GpuMesh* cube, dvec3 cam) const;
    // Brightest light this frame (for Lighting::point*). Returns false if none.
    bool light(vec3& pos, vec3& color, float& radius) const;

    void muzzle(vec3 pos, vec3 dir, float size);
    void tracer(vec3 a, vec3 b);
    void impact(vec3 pos, vec3 normal, bool metal);
    void blood(vec3 pos, vec3 dir);
    void explosion(vec3 pos, float size);
    void fire(vec3 pos, float life, float size);
    void smoke(vec3 pos, float size);

private:
    struct Particle {
        vec3 pos, vel, color;
        float life, maxLife, size, grow, emissive, gravity, drag;
        bool sphere;
    };
    struct Tracer { vec3 a, b; float life; };
    struct Light { vec3 pos, color; float radius, life, maxLife; };
    struct Fire { vec3 pos; float life, size, emit; };
    std::vector<Particle> parts;
    std::vector<Tracer> tracers;
    std::vector<Light> lights;
    std::vector<Fire> fires;
    GpuMesh* sphereMesh = nullptr;
    Rng rng{77};
    void add(const Particle& p) { if (parts.size() < 1500) parts.push_back(p); }
};
