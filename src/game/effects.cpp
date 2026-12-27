#include "game/effects.h"
#include "game/vehicle.h"
#include <algorithm>

void Effects::init(Renderer& r) {
    MeshBuilder mb;
    mb.addSphere(vec3(0), 0.5f, 8, vec3(1), MatParams());
    sphereMesh = r.createMesh(mb);
    auto quad = [&](MatParams m, vec3 n, vec3 a, vec3 b) { // spans +-a, +-b with uv -1..1
        MeshBuilder q;
        uint32_t v[4];
        const vec2 c[4] = {{-1, -1}, {1, -1}, {1, 1}, {-1, 1}};
        for (int i = 0; i < 4; i++) v[i] = q.vertex(a * c[i].x + b * c[i].y, n, vec3(1), c[i], m);
        q.quad(v[0], v[1], v[2], v[3]);
        return r.createMesh(q);
    };
    puffMesh = quad(MatParams(MAT_PUFF), vec3(0, 0, 1), vec3(0.5f, 0, 0), vec3(0, 0.5f, 0));
    markMesh = quad(MatParams(MAT_SKID), vec3(0, 1, 0), vec3(0.5f, 0, 0), vec3(0, 0, -0.5f));
}

void Effects::destroy(Renderer& r) {
    r.destroyMesh(sphereMesh); r.destroyMesh(puffMesh); r.destroyMesh(markMesh);
    sphereMesh = puffMesh = markMesh = nullptr;
}

void Effects::muzzle(vec3 pos, vec3 dir, float size) {
    for (int i = 0; i < 3; i++)
        add({pos + dir * (0.08f * i * size), dir * 2.f, vec3(1.f, 0.75f, 0.3f), 0.05f, 0.05f, 0.16f * size * (1.f - 0.25f * i), 0, 6.f, 0, 0, true});
    lights.push_back({pos + dir * 0.3f, vec3(0.95f, 0.62f, 0.30f) * size, 6.f * size, 0.05f, 0.05f});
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

void Effects::tyreSmoke(vec3 pos, vec3 vel, float amount, bool dust) {
    vec3 v = vel * 0.18f + vec3(rng.range(-0.5f, 0.5f), rng.range(0.25f, 0.8f), rng.range(-0.5f, 0.5f));
    float life = rng.range(0.8f, 1.6f) * (0.5f + 0.5f * amount) * (dust ? 1.3f : 1.f);
    Particle p{pos + vec3(0, 0.12f, 0), v, dust ? vec3(0.66f, 0.57f, 0.44f) : vec3(rng.range(0.80f, 0.90f)), life, life, rng.range(0.35f, 0.6f), 1.6f, 0, -0.12f, 1.6f, true};
    p.density = (dust ? 0.24f : 0.22f) * amount;
    add(p);
}

void Effects::shards(vec3 pos, vec3 vel, vec3 out, int n, vec3 color, float size) {
    for (int i = 0; i < n; i++) {
        vec3 v = vel * rng.range(0.4f, 0.9f) + out * rng.range(0.3f, 3.2f) + vec3(rng.range(-1.6f, 1.6f), rng.range(0.2f, 2.8f), rng.range(-1.6f, 1.6f));
        float life = rng.range(7.f, 14.f);
        Particle p{pos + vec3(rng.range(-0.3f, 0.3f), rng.range(-0.15f, 0.15f), rng.range(-0.3f, 0.3f)), v, color * rng.range(0.7f, 1.25f), life, life, size * rng.range(0.5f, 1.5f), 0, 0, 9.8f, 0.4f, false};
        p.chip = true;
        add(p);
    }
}

void Effects::crash(vec3 pos, vec3 out, vec3 vel, vec3 paint, float power) {
    int k = 6 + (int)(26 * power);
    for (int i = 0; i < k; i++) { // sparks
        vec3 v = out * rng.range(1.f, 6.f) + vel * rng.range(0.f, 0.5f) + vec3(rng.range(-4, 4), rng.range(0, 5), rng.range(-4, 4));
        float life = rng.range(0.2f, 0.65f);
        add({pos + vec3(rng.range(-0.3f, 0.3f), rng.range(-0.2f, 0.2f), rng.range(-0.3f, 0.3f)), v, vec3(1.f, 0.72f, 0.32f), life, life, 0.024f, 0, 6.f, 9.8f, 0.8f, false});
    }
    shards(pos, vel, out, 4 + (int)(12 * power), paint * 0.8f, 0.035f);
    shards(pos, vel, out, 4 + (int)(14 * power), vec3(0.06f), 0.05f); // black plastic
    for (int i = 0; i < 2 + (int)(5 * power); i++) {
        float life = rng.range(0.7f, 1.4f);
        Particle p{pos, out * rng.range(0.4f, 1.6f) + vec3(rng.range(-1, 1), rng.range(0.1f, 0.9f), rng.range(-1, 1)), vec3(0.55f, 0.52f, 0.48f), life, life, 0.3f, 1.1f, 0, 0.1f, 2.f, true};
        p.density = 0.35f; add(p);
    }
}

void Effects::steam(vec3 pos, vec3 vel, float amount) {
    float life = rng.range(0.9f, 1.7f) / (1.f + glm::length(vel) * 0.08f);
    Particle p{pos, vel * 0.55f + vec3(rng.range(-0.3f, 0.3f), rng.range(1.1f, 2.f), rng.range(-0.3f, 0.3f)), vec3(0.88f), life, life, 0.22f, 0.9f, 0, -0.5f, 1.1f, true};
    p.density = 0.10f + 0.36f * amount;
    add(p);
}

void Effects::skid(uint64_t key, vec3 at, vec3 n, float width, float amount) {
    auto it = pens.find(key);
    if (amount <= 0.02f) { if (it != pens.end()) pens.erase(it); return; }
    at += n * 0.022f;
    if (it == pens.end()) { pens[key] = {at, 0.f, tick}; return; } // marks fade in from where the slide starts
    Pen& p = it->second;
    p.tick = tick;
    float d = glm::length(at - p.last);
    if (d < 0.30f) return;
    float alpha = std::min(amount, p.alpha + 0.35f);
    if (d < 4.f) {
        Mark m{p.last, at, n, width, std::min(0.92f, alpha * 1.15f), 0.f};
        if (marks.size() < 900) marks.push_back(m);
        else { marks[markAt] = m; markAt = (markAt + 1) % marks.size(); }
    }
    p.last = at; p.alpha = alpha;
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
    tick++;
    for (auto it = pens.begin(); it != pens.end();) if (tick - it->second.tick > 40) it = pens.erase(it); else ++it;
    for (auto& m : marks) m.age += dt;
    for (auto& p : parts) {
        p.life -= dt;
        p.vel.y -= p.gravity * dt;
        p.vel *= std::exp(-p.drag * dt);
        p.pos += p.vel * dt;
        if (p.chip && ground) {
            if (p.floor < -1e8f) p.floor = ground(p.pos);
            if (p.pos.y < p.floor + 0.012f) { p.pos.y = p.floor + 0.012f; p.vel = std::fabs(p.vel.y) < 0.5f ? vec3(0) : vec3(p.vel.x * 0.55f, -p.vel.y * 0.3f, p.vel.z * 0.55f); }
        }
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
        vec3 to = c - p.pos;
        float away = glm::length(to);
        if (away > 300.f) continue;
        float k = saturate(p.life / p.maxLife);
        float sz = std::max(0.01f, p.size * (p.emissive <= 0 && p.grow > 0 ? std::min(1.f, k * 3.f) : 1.f)); // smoke thins out instead of popping
        if (p.sphere && (p.emissive > 0 || p.grow > 0)) { // smoke and flame: soft puffs
            vec3 z = away > 1e-3f ? to / away : vec3(0, 0, 1), x = glm::cross(vec3(0, 1, 0), z);
            x = glm::length(x) > 1e-3f ? glm::normalize(x) : vec3(1, 0, 0);
            float s2 = std::max(0.02f, p.size) * 1.5f; // the soft edge eats into it
            mat4 b(vec4(x * s2, 0), vec4(glm::cross(z, x) * s2, 0), vec4(z * s2, 0), vec4(p.pos, 1));
            InstanceData pi = makeInstance(b, cam);
            vec3 pc = p.emissive > 0 ? glm::mix(vec3(0.25f, 0.05f, 0.02f), p.color, k * k) : p.color;
            float in = saturate((p.maxLife - p.life) / std::max(0.12f, p.maxLife * 0.08f));
            float fade = p.emissive > 0 ? std::min(1.f, k * 2.5f) : in * std::min(1.f, k * 1.6f) * 0.8f;
            pi.color = vec4(glm::pow(pc, vec3(2.2f)), fade * p.density);
            pi.params = vec4(p.emissive * (p.emissive > 0 ? k : 0.f), 0, 0, p.seed);
            r.drawTrans(puffMesh, pi);
            continue;
        }
        mat4 m = glm::translate(mat4(1.f), p.pos);
        if (p.chip) { // spinning while it flies, flat once it lies
            if (away > 45.f) continue;
            bool lying = p.vel.y == 0.f;
            m = m * glm::mat4_cast(glm::angleAxis(p.seed * 40.f + (lying ? 0.f : p.life * 11.f), lying ? vec3(0, 1, 0) : glm::normalize(vec3(p.seed - 0.5f, 0.4f, std::fmod(p.seed * 7.f, 1.f) - 0.5f)))) * glm::scale(mat4(1.f), vec3(sz * std::min(1.f, p.life), sz * 0.22f, sz * (0.5f + p.seed * 0.8f) * std::min(1.f, p.life)));
        } else m = m * glm::scale(mat4(1.f), vec3(sz));
        InstanceData inst = makeInstance(m, cam);
        float fade = p.emissive > 0 ? k : 1.f;
        vec3 col = p.emissive > 0 ? glm::mix(vec3(0.25f, 0.05f, 0.02f), p.color, k * k) : p.color; // fire cools as it fades
        inst.color = vec4(glm::pow(col, vec3(2.2f)), 1);
        inst.params.x = p.emissive * fade;
        r.draw(p.sphere ? sphereMesh : cube, inst, false);
    }
    for (auto& mk : marks) {
        if (glm::length(mk.b - c) > 110.f) continue;
        vec3 d = mk.b - mk.a;
        float len = glm::length(d);
        vec3 z = d / std::max(len, 1e-3f), x = glm::normalize(glm::cross(mk.n, z));
        mat4 b(vec4(x * mk.w, 0), vec4(mk.n, 0), vec4(z * (len + 0.02f), 0), vec4((mk.a + mk.b) * 0.5f, 1));
        InstanceData mi = makeInstance(b, cam);
        mi.color = vec4(1, 1, 1, mk.alpha * saturate((75.f - mk.age) / 15.f));
        r.drawTrans(markMesh, mi);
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
