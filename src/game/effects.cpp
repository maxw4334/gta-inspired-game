#include "game/effects.h"
#include "game/vehicle.h"
#include <algorithm>

void Effects::init(Renderer& r) {
    MeshBuilder mb;
    mb.addSphere(vec3(0), 0.5f, 8, vec3(1), MatParams());
    sphereMesh = r.createMesh(mb);
}

void Effects::destroy(Renderer& r) { r.destroyMesh(sphereMesh); sphereMesh = nullptr; }

void Effects::muzzle(vec3 pos, vec3 dir, float size) {
    for (int i = 0; i < 3; i++)
        add({pos + dir * (0.08f * i * size), dir * 2.f, vec3(1.f, 0.75f, 0.3f), 0.05f, 0.05f, 0.16f * size * (1.f - 0.25f * i), 0, 6.f, 0, 0, true});
    lights.push_back({pos + dir * 0.3f, vec3(2.2f, 1.5f, 0.7f) * size, 7.f * size, 0.06f, 0.06f});
    add({pos + dir * 0.2f, dir * 0.6f + vec3(0, 0.3f, 0), vec3(0.6f), 0.6f, 0.6f, 0.08f, 0.35f, 0, -0.2f, 1.5f, true});
}

void Effects::tracer(vec3 a, vec3 b) { tracers.push_back({a, b, 0.05f}); }

void Effects::impact(vec3 pos, vec3 n, bool metal) {
    int k = metal ? 7 : 4;
    for (int i = 0; i < k; i++) {
        vec3 v = n * rng.range(1.5f, 5.f) + vec3(rng.range(-2, 2), rng.range(0, 3), rng.range(-2, 2));
        add({pos, v, vec3(1.f, 0.8f, 0.4f), rng.range(0.15f, 0.35f), 0.35f, 0.035f, 0, 5.f, 9.8f, 1.f, false});
    }
    for (int i = 0; i < 3; i++) {
        vec3 v = n * rng.range(0.5f, 1.5f) + vec3(rng.range(-0.5f, 0.5f), rng.range(0, 0.6f), rng.range(-0.5f, 0.5f));
        add({pos + n * 0.05f, v, metal ? vec3(0.45f) : vec3(0.62f, 0.58f, 0.52f), 0.8f, 0.8f, 0.08f, 0.45f, 0, 0.5f, 2.5f, true});
    }
}

void Effects::blood(vec3 pos, vec3 dir) {
    for (int i = 0; i < 7; i++) {
        vec3 v = dir * rng.range(1.f, 3.f) + vec3(rng.range(-1, 1), rng.range(0, 2), rng.range(-1, 1));
        add({pos, v, vec3(0.45f, 0.02f, 0.02f), 0.5f, 0.5f, rng.range(0.04f, 0.08f), 0, 0, 9.8f, 1.f, true});
    }
}

void Effects::smoke(vec3 pos, float size) {
    vec3 v(rng.range(-0.5f, 0.5f), rng.range(1.0f, 2.2f), rng.range(-0.5f, 0.5f));
    float g = rng.range(0.28f, 0.42f); // sRGB grey: ~0.06-0.15 linear, sooty but not a black hole
    add({pos, v, vec3(g), 3.f, 3.f, 0.5f * size, 0.7f * size, 0, -0.3f, 0.6f, true});
}

void Effects::explosion(vec3 pos, float s) {
    // fireball: bright core spheres growing fast, then smoke
    for (int i = 0; i < 10; i++) {
        vec3 v(rng.range(-1, 1), rng.range(0.2f, 1.2f), rng.range(-1, 1));
        v = glm::normalize(v) * rng.range(3.f, 9.f) * s;
        vec3 c = glm::mix(vec3(1.f, 0.85f, 0.4f), vec3(1.f, 0.35f, 0.08f), rng.f());
        add({pos + v * 0.05f, v, c, 0.55f, 0.55f, rng.range(1.2f, 2.2f) * s, 5.f * s, 5.f, -1.f, 3.5f, true});
    }
    for (int i = 0; i < 14; i++) {
        vec3 v(rng.range(-1, 1), rng.range(0.4f, 1.5f), rng.range(-1, 1));
        v = glm::normalize(v) * rng.range(2.f, 6.f) * s;
        float g = rng.range(0.24f, 0.38f);
        add({pos + v * 0.2f, v, vec3(g), rng.range(2.f, 3.5f), 3.5f, rng.range(0.8f, 1.6f) * s, 1.3f * s, 0, -0.5f, 1.2f, true});
    }
    for (int i = 0; i < 24; i++) {
        vec3 v(rng.range(-1, 1), rng.range(0.3f, 1.6f), rng.range(-1, 1));
        v = glm::normalize(v) * rng.range(8.f, 20.f) * s;
        add({pos, v, vec3(1.f, 0.6f, 0.2f), rng.range(0.6f, 1.4f), 1.4f, 0.08f, 0, 4.f, 9.8f, 0.4f, false}); // embers
    }
    for (int i = 0; i < 8; i++) {
        vec3 v(rng.range(-1, 1), rng.range(0.5f, 1.5f), rng.range(-1, 1));
        v = glm::normalize(v) * rng.range(6.f, 14.f) * s;
        add({pos, v, vec3(0.15f), rng.range(1.5f, 2.5f), 2.5f, rng.range(0.15f, 0.3f), 0, 0, 9.8f, 0.2f, false}); // debris
    }
    lights.push_back({pos + vec3(0, 1.5f, 0), vec3(7.f, 3.6f, 1.1f) * s, 32.f * s, 0.9f, 0.9f});
}

void Effects::fire(vec3 pos, float life, float size) { fires.push_back({pos, life, size, 0}); }

void Effects::update(float dt) {
    for (auto& p : parts) {
        p.life -= dt;
        p.vel.y -= p.gravity * dt;
        p.vel *= std::exp(-p.drag * dt);
        p.pos += p.vel * dt;
        p.size += p.grow * dt;
    }
    parts.erase(std::remove_if(parts.begin(), parts.end(), [](const Particle& p) { return p.life <= 0; }), parts.end());
    for (auto& t : tracers) t.life -= dt;
    tracers.erase(std::remove_if(tracers.begin(), tracers.end(), [](const Tracer& t) { return t.life <= 0; }), tracers.end());
    for (auto& l : lights) l.life -= dt;
    lights.erase(std::remove_if(lights.begin(), lights.end(), [](const Light& l) { return l.life <= 0; }), lights.end());
    for (auto& f : fires) {
        f.life -= dt;
        f.emit -= dt;
        if (f.emit <= 0) {
            f.emit = 0.06f;
            vec3 o(rng.range(-0.6f, 0.6f) * f.size, 0, rng.range(-0.6f, 0.6f) * f.size);
            vec3 c = glm::mix(vec3(1.f, 0.7f, 0.25f), vec3(1.f, 0.3f, 0.05f), rng.f());
            add({f.pos + o, vec3(rng.range(-0.3f, 0.3f), rng.range(1.5f, 3.f), rng.range(-0.3f, 0.3f)), c, 0.5f, 0.5f, 0.35f * f.size, -0.4f * f.size, 4.f, -1.f, 1.f, true});
            if (rng.chance(0.35f)) smoke(f.pos + o + vec3(0, 1.2f * f.size, 0), f.size);
        }
    }
    fires.erase(std::remove_if(fires.begin(), fires.end(), [](const Fire& f) { return f.life <= 0; }), fires.end());
}

bool Effects::light(vec3& pos, vec3& color, float& radius) const {
    float best = 0;
    for (auto& l : lights) {
        float k = l.life / l.maxLife;
        float v = l.radius * k;
        if (v > best) { best = v; pos = l.pos; color = l.color * k; radius = l.radius; }
    }
    for (auto& f : fires) {
        float v = 6.f * f.size * std::min(1.f, f.life);
        if (v > best) {
            best = v; pos = f.pos + vec3(0, 1, 0);
            float flick = 0.85f + 0.15f * std::sin(f.life * 23.f) * std::sin(f.life * 7.f);
            color = vec3(2.4f, 1.2f, 0.35f) * f.size * flick * std::min(1.f, f.life); radius = 12.f * f.size;
        }
    }
    return best > 0;
}

void Effects::render(Renderer& r, GpuMesh* cube, dvec3 cam) const {
    vec3 c(cam);
    for (auto& p : parts) {
        if (glm::length(p.pos - c) > 300.f) continue;
        float k = saturate(p.life / p.maxLife);
        float sz = std::max(0.01f, p.size * (p.emissive <= 0 && p.grow > 0 ? std::min(1.f, k * 3.f) : 1.f)); // smoke thins out instead of popping
        mat4 m = glm::translate(mat4(1.f), p.pos) * glm::scale(mat4(1.f), vec3(sz));
        InstanceData inst = makeInstance(m, cam);
        float fade = p.emissive > 0 ? k : 1.f;
        vec3 col = p.emissive > 0 ? glm::mix(vec3(0.25f, 0.05f, 0.02f), p.color, k * k) : p.color; // fire cools as it fades
        inst.color = vec4(glm::pow(col, vec3(2.2f)), 1);
        inst.params.x = p.emissive * fade;
        r.draw(p.sphere ? sphereMesh : cube, inst, false);
    }
    for (auto& t : tracers) {
        vec3 d = t.b - t.a;
        float len = glm::length(d);
        if (len < 0.1f) continue;
        vec3 dir = d / len;
        // a short bright streak travelling along the shot path
        float k = 1.f - t.life / 0.05f;
        float segLen = std::min(len, 4.f);
        vec3 mid = t.a + dir * (segLen * 0.5f + (len - segLen) * k);
        quat q(vec3(0, 0, 1), dir);
        mat4 m = glm::translate(mat4(1.f), mid) * glm::mat4_cast(q) * glm::scale(mat4(1.f), vec3(0.03f, 0.03f, segLen));
        InstanceData inst = makeInstance(m, cam);
        inst.color = vec4(1.f, 0.85f, 0.5f, 1);
        inst.params.x = 8.f;
        r.draw(cube, inst, false);
    }
}
