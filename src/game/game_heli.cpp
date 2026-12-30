// Police helicopter (4+ stars) and the props of a roadblock (spike strips).
// The helicopter isn't a physics body: it flies a smoothed orbit around where the police think the player is,
// clears rooftops, lights the player up at night, and a marksman in the door takes slow, careful shots.
// Bullets and blasts can bring it down; it then spins in and explodes where it lands.
#include "game/game.h"

namespace {
// highest surface (roof, terrain) under a point
float topAt(Physics& phys, vec2 p) {
    RayHit h = phys.castRay(vec3(p.x, 420.f, p.y), vec3(0, -1, 0), 520.f, true);
    return h.hit ? h.point.y : 0.f;
}
}

bool Game::heliRaycast(vec3 from, vec3 dir, float maxDist, float& dist) const {
    if (!heli.active) return false;
    // body as two spheres along its length
    vec3 f(std::sin(heli.yaw), 0, std::cos(heli.yaw));
    bool hit = false;
    dist = maxDist;
    for (float o : {1.2f, -1.0f}) {
        vec3 c = heli.pos + f * o;
        vec3 oc = from - c;
        float b = glm::dot(oc, dir), cc = glm::dot(oc, oc) - 1.6f * 1.6f;
        float disc = b * b - cc;
        if (disc < 0) continue;
        float t = -b - std::sqrt(disc);
        if (t > 0 && t < dist) { dist = t; hit = true; }
    }
    return hit;
}

void Game::damageHeli(float dmg) {
    if (!heli.active || heli.crash >= 0) return;
    heli.health -= dmg;
    if (heli.health <= 0) {
        heli.crash = 0;
        heli.spin = 2.f;
        effects.explosion(heli.pos, 0.6f);
        reportCrime(200.f, 4, playerTargetPos());
        showToast("Police chopper down!", 3.f);
    }
}

void Game::updateHeli(float dt) {
    heliCooldown -= dt;
    Heli& h = heli;
    vec3 pp = playerTargetPos();
    if (!h.active) {
        if (wantedStars >= 4 && heliCooldown <= 0 && bustedTimer < 0 && wastedTimer < 0) {
            float a = aiRng.range(0.f, 2 * PI);
            h = Heli{};
            h.active = true;
            h.pos = pp + vec3(std::sin(a) * 320.f, 0, std::cos(a) * 320.f);
            h.pos.y = topAt(physics, vec2(h.pos.x, h.pos.z)) + 70.f;
            h.yaw = std::atan2(pp.x - h.pos.x, pp.z - h.pos.z);
            h.orbit = a;
            h.lightAt = pp;
            LOGI("police helicopter inbound from %.0f,%.0f", h.pos.x, h.pos.z);
        }
        return;
    }
    h.rotor += dt * (h.crash >= 0 ? 16.f : 27.f);

    if (h.crash >= 0) {
        // shot down: smoke trail, spinning, falling
        h.crash += dt;
        h.vel.y -= 9.81f * dt;
        h.vel.x *= std::exp(-0.4f * dt); h.vel.z *= std::exp(-0.4f * dt);
        h.spin += dt * 2.5f;
        h.yaw += h.spin * dt;
        vec3 step = h.vel * dt;
        RayHit g = physics.castRay(h.pos, glm::length(step) > 1e-3f ? glm::normalize(step) : vec3(0, -1, 0), glm::length(step) + 1.2f, true);
        if (std::fmod(h.crash, 0.08f) < dt) effects.smoke(h.pos + vec3(0, 0.5f, 0), 1.4f);
        if (g.hit || h.pos.y < WATER_LEVEL + 0.5f || h.crash > 12.f) {
            vec3 at = g.hit ? g.point : h.pos;
            explode(at + vec3(0, 1, 0), 2.2f, nullptr);
            effects.fire(at, 8.f, 2.f);
            h.active = false;
            heliCooldown = 45.f;
            return;
        }
        h.pos += step;
        return;
    }

    bool hunting = wantedStars >= 4 && bustedTimer < 0;
    if (!hunting) {
        // heat's off: climb away and leave
        if (h.leave < 0) h.leave = 0;
        h.leave += dt;
        vec3 away = h.pos - pp; away.y = 0;
        away = glm::length(away) > 1.f ? glm::normalize(away) : vec3(1, 0, 0);
        h.vel += (away * 40.f + vec3(0, 6.f, 0) - h.vel) * (1.f - std::exp(-0.8f * dt));
        h.pos += h.vel * dt;
        h.sees = false;
        if (h.leave > 20.f) { h.active = false; heliCooldown = 20.f; }
        return;
    }
    h.leave = -1;

    // circle where the player is (or was last seen), high enough to clear the roofs around
    vec3 focus = (copsSeePlayer || !wantedSpotted) ? pp : lastSeenPos;
    h.orbit += dt * 0.2f;
    // a wide circle while it has the player in sight; closes in overhead when buildings block the view
    h.radius += ((h.sees ? 30.f : 6.f) - h.radius) * (1.f - std::exp(-(h.sees ? 0.3f : 0.6f) * dt));
    vec3 tgt = focus + vec3(std::sin(h.orbit) * h.radius, 0, std::cos(h.orbit) * h.radius);
    vec3 ahead = h.pos + h.vel * 2.5f;
    float roof = std::max({topAt(physics, vec2(tgt.x, tgt.z)), topAt(physics, vec2(ahead.x, ahead.z)), topAt(physics, vec2(h.pos.x, h.pos.z))});
    tgt.y = std::max(roof + 28.f, focus.y + 46.f);
    vec3 want = (tgt - h.pos) * 0.7f;
    if (current) want += current->velocity() * 0.8f;
    if (glm::length(want) > 38.f) want = glm::normalize(want) * 38.f;
    h.vel += (want - h.vel) * (1.f - std::exp(-1.1f * dt));
    h.pos += h.vel * dt;
    if (h.pos.y < roof + 12.f) h.pos.y += (roof + 12.f - h.pos.y) * std::min(1.f, dt * 4.f);
    float fy = std::atan2(focus.x - h.pos.x, focus.z - h.pos.z);
    h.yaw += wrapAngle(fy - h.yaw) * (1.f - std::exp(-1.5f * dt));

    // spotting from above: walls don't hide you, roofs, bridges and tunnels do
    heliLos -= dt;
    float dist = glm::length(pp - h.pos);
    if (heliLos <= 0) {
        heliLos = 0.25f;
        vec3 eye = h.pos - vec3(0, 1.8f, 0);
        h.sees = dist < 170.f && (lineOfSight(eye, pp + vec3(0, current ? 0.8f : 1.2f, 0)) || lineOfSight(eye, pp + vec3(0, current ? 1.6f : 1.8f, 0)));
        h.seenTimer = h.sees ? h.seenTimer + 0.25f : 0.f;
    }
    // searchlight: locks onto the player when seen, sweeps around the last-seen spot when not
    float t = (float)gameTime;
    vec3 lt = h.sees ? pp : lastSeenPos + vec3(std::sin(t * 0.7f) * 14.f, 0, std::cos(t * 0.53f) * 14.f);
    h.lightAt += (lt - h.lightAt) * (1.f - std::exp(-(h.sees ? 4.f : 1.2f) * dt));

    // marksman in the door
    if (h.sees && dist < 130.f && wastedTimer < 0) {
        h.fireTimer -= dt;
        if (h.fireTimer <= 0) {
            h.fireTimer = aiRng.range(1.3f, 2.3f);
            vec3 f(std::sin(h.yaw), 0, std::cos(h.yaw)), side(-f.z, 0, f.x);
            vec3 muzzle = h.pos + side * 1.3f - vec3(0, 0.6f, 0);
            vec3 target = pp + vec3(0, current ? 0.6f : playerBodyHeight(), 0);
            float pspd = current ? current->speed() : glm::length(vec2(player.velocity.x, player.velocity.z));
            float settle = clampf(h.seenTimer / 3.f, 0.3f, 1.f);
            float chance = clampf(0.34f - dist * 0.0016f, 0.12f, 0.34f) * (pspd > 4.f ? 0.6f : 1.f) * settle;
            bool hit = aiRng.chance(chance);
            vec3 point = target;
            if (hit && !current && shotBlocked(muzzle, target)) hit = false;
            else if (!hit) point += vec3(aiRng.range(-2.f, 2.f), aiRng.range(-0.5f, 1.f), aiRng.range(-2.f, 2.f));
            vec3 dir = glm::normalize(point - muzzle);
            if (hit) {
                if (current) { damageVehicle(current, 40.f, point, dir); if (aiRng.chance(0.25f)) hurtPlayer(8.f); }
                else hurtPlayer(aiRng.range(9.f, 14.f), dir * 2.5f);
            } else {
                RayHit rh = physics.castRay(muzzle, dir, glm::length(point - muzzle) + 30.f, false, player.innerBody());
                if (rh.hit) { point = rh.point; bulletHit(point, rh.normal, vehicleForBody(rh.body) != nullptr); }
            }
            effects.muzzle(muzzle, dir, 1.f);
            effects.tracer(muzzle, point);
            shotSound(4, muzzle);
            bulletPass(muzzle, point);
        }
    }
}

void Game::renderHeli(Lighting& L) {
    // spike strips: a row of dark spiked blocks across the road
    renderBlasts();
    for (auto& sk : spikes) {
        vec3 ab = sk.b - sk.a;
        float len = glm::length(ab);
        if (len < 0.1f) continue;
        float yaw = std::atan2(ab.x, ab.z);
        int n = (int)(len / 0.5f);
        for (int i = 0; i <= n; i++) {
            vec3 p = sk.a + ab * ((float)i / std::max(n, 1));
            mat4 m = glm::translate(mat4(1.f), p + vec3(0, 0.05f, 0)) * glm::rotate(mat4(1.f), yaw, vec3(0, 1, 0)) *
                     glm::scale(mat4(1.f), vec3(0.42f, 0.09f, 0.4f));
            InstanceData inst = makeInstance(m, cam.pos);
            inst.color = vec4(glm::pow(rgb(i % 2 ? 0x1c1c1e : 0x3a3a3e), vec3(2.2f)), 1);
            renderer->draw(cube, inst);
        }
    }
    if (!heli.active) return;
    const Heli& h = heli;
    mat4 root = glm::translate(mat4(1.f), h.pos) * glm::rotate(mat4(1.f), h.yaw, vec3(0, 1, 0));
    // nose down when moving forward, bank into turns
    vec3 f(std::sin(h.yaw), 0, std::cos(h.yaw)), rt(-f.z, 0, f.x);
    float pitch = clampf(glm::dot(h.vel, f) * 0.012f, -0.25f, 0.3f), roll = clampf(glm::dot(h.vel, rt) * 0.01f, -0.3f, 0.3f);
    root = root * glm::rotate(mat4(1.f), pitch, vec3(1, 0, 0)) * glm::rotate(mat4(1.f), -roll, vec3(0, 0, 1));
    auto box = [&](vec3 at, vec3 size, uint32_t col, float emissive = 0.f, float rotY = 0.f) {
        mat4 m = root * glm::translate(mat4(1.f), at) * glm::rotate(mat4(1.f), rotY, vec3(0, 1, 0)) * glm::scale(mat4(1.f), size);
        InstanceData inst = makeInstance(m, cam.pos);
        inst.color = vec4(glm::pow(rgb(col), vec3(2.2f)), 1);
        inst.params.x = emissive;
        renderer->draw(cube, inst);
    };
    bool dead = h.crash >= 0;
    renderer->mover(&heli);
    uint32_t body = dead ? 0x2a2a2a : 0x1e2c4a, white = dead ? 0x3a3a3a : 0xe8e8ea;
    box(vec3(0, 0, 0.2f), vec3(1.9f, 1.7f, 3.6f), body);                 // cabin
    box(vec3(0, -0.35f, 0.25f), vec3(1.95f, 0.5f, 3.4f), white);        // white belly band
    box(vec3(0, 0.15f, 2.05f), vec3(1.6f, 1.2f, 0.6f), 0x8ab4d8);       // windscreen
    box(vec3(0, 0.95f, -0.2f), vec3(1.1f, 0.4f, 1.6f), body);           // engine hump
    box(vec3(0, 0.35f, -3.6f), vec3(0.4f, 0.45f, 4.2f), body);          // tail boom
    box(vec3(0, 0.95f, -5.5f), vec3(0.12f, 1.3f, 0.8f), body);          // fin
    box(vec3(0, 0.3f, -5.4f), vec3(1.4f, 0.08f, 0.5f), body);           // stabiliser
    for (float s : {-1.f, 1.f}) {
        box(vec3(s * 0.95f, -1.25f, 0.2f), vec3(0.1f, 0.08f, 3.8f), 0x202020); // skids
        box(vec3(s * 0.95f, -1.0f, 1.0f), vec3(0.08f, 0.5f, 0.08f), 0x202020);
        box(vec3(s * 0.95f, -1.0f, -0.7f), vec3(0.08f, 0.5f, 0.08f), 0x202020);
    }
    // main rotor (two long blades) and the tail rotor
    box(vec3(0, 1.32f, -0.2f), vec3(0.25f, 0.25f, 0.25f), 0x202020);
    for (int b = 0; b < 2; b++) box(vec3(0, 1.42f, -0.2f), vec3(10.4f, 0.05f, 0.28f), 0x18181a, 0.f, h.rotor + b * PI * 0.5f);
    {
        mat4 m = root * glm::translate(mat4(1.f), vec3(0.18f, 0.95f, -5.6f)) * glm::rotate(mat4(1.f), h.rotor * 2.3f, vec3(1, 0, 0)) * glm::scale(mat4(1.f), vec3(0.05f, 1.5f, 0.16f));
        InstanceData inst = makeInstance(m, cam.pos);
        inst.color = vec4(0.02f, 0.02f, 0.02f, 1);
        renderer->draw(cube, inst);
    }
    renderer->mover(nullptr);
    if (dead) return;
    renderer->mover(&heli);
    // strobe and nav lights
    float t = (float)gameTime;
    box(vec3(0, -0.2f, -5.8f), vec3(0.15f), 0xff2020, std::fmod(t, 1.1f) < 0.12f ? 14.f : 0.3f);
    box(vec3(-1.0f, -0.4f, 1.6f), vec3(0.12f), 0xff3030, 6.f);
    box(vec3(1.0f, -0.4f, 1.6f), vec3(0.12f), 0x30ff40, 6.f);
    // searchlight at night
    float night = saturate(L.cityLights);
    vec3 lamp = vec3(root * vec4(0, -1.05f, 1.6f, 1));
    box(vec3(0, -1.05f, 1.6f), vec3(0.35f, 0.3f, 0.35f), 0xfff6e0, night > 0.05f ? 10.f : 0.5f);
    renderer->mover(nullptr);
    if (night > 0.05f) {
        vec3 dir = h.lightAt - lamp;
        if (glm::length(dir) > 1.f) {
            L.spotPos = lamp;
            L.spotDir = glm::normalize(dir);
            L.spotCos = std::cos(0.13f);
            L.spotIntensity = 36.f * night;
        }
    }
}
