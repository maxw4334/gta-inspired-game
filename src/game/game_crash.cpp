// Cars hitting things: reads the contacts of each physics step, dents the cars, throws glass and parts about.
#include "game/car_damage.h"
#include "game/game.h"
#include <array>
#include <nlohmann/json.hpp>
#include <algorithm>

void Game::crashEvents(Vehicle& v, const std::vector<DamageEvent>& ev) {
    vec3 vel = v.velocity();
    float hear = 0;
    vec3 heard = v.position();
    for (auto& e : ev) {
        vec3 at = v.position() + v.rotation() * e.at, out = v.rotation() * vec3(e.at.x, 0.2f, e.at.z * 0.4f);
        out /= std::max(glm::length(out), 0.1f);
        if (e.kind == DamageEvent::Glass) {
            if (!e.cracked) effects.shards(at, vel, out, 26, vec3(0.55f, 0.62f, 0.62f), 0.022f);
            hear = std::max(hear, e.cracked ? 0.4f : 0.95f); heard = at;
        } else if (e.kind == DamageEvent::Lamp) {
            effects.shards(at, vel, out, 9, e.part < 2 ? vec3(0.75f, 0.77f, 0.8f) : vec3(0.6f, 0.05f, 0.03f), 0.026f);
            hear = std::max(hear, 0.45f); heard = at;
        } else if (v.def.partMesh[e.part]) {
            if (debris.size() >= 40) debris.erase(debris.begin());
            Debris d;
            d.mesh = v.def.partMesh[e.part]; d.color = v.paint; d.pos = at; d.rot = v.rotation();
            d.vel = vel * 0.75f + out * aiRng.range(1.5f, 4.f) + vec3(0, aiRng.range(1.f, 3.5f), 0);
            d.spin = vec3(aiRng.range(-9, 9), aiRng.range(-9, 9), aiRng.range(-9, 9));
            debris.push_back(d);
        }
    }
    if (hear > 0 && audioOk && gameTime - lastGlass > 0.09) { audio.play(Sfx::Glass, heard, hear); lastGlass = gameTime; }
}

void Game::updateCrashes(float dt) {
    physics.takeContacts(touches);
    // one hit per car per step: the hardest
    struct Hit { Vehicle* v; const Touch* c; bool first; float speed; };
    std::vector<Hit> hits;
    for (auto& c : touches)
        for (int s = 0; s < 2; s++) {
            Vehicle* v = vehicleForBody(s ? c.b : c.a);
            if (!v || v->wrecked) continue;
            // two cars share a blow by weight; a wall takes none of it
            Vehicle* o = vehicleForBody(s ? c.a : c.b);
            float worth = c.fresh ? c.speed * (o ? o->def.mass / (o->def.mass + v->def.mass) : 1.f) : 0.f;
            Hit h{v, &c, s == 0, worth};
            auto it = std::find_if(hits.begin(), hits.end(), [&](const Hit& x) { return x.v == v; });
            if (it == hits.end()) hits.push_back(h);
            else if (worth > it->speed || (it->speed < 1.2f && worth <= it->speed && c.slide > it->c->slide)) *it = h;
        }
    if (current)
        for (auto& c : touches) {
            if (!c.fresh) continue;
            Vehicle *a = vehicleForBody(c.a), *b = vehicleForBody(c.b);
            if (!a || !b || a == b || (a != current && b != current)) continue;
            VehicleEntry *me = nullptr, *it = nullptr;
            for (auto& e : vehicles) { if (e.v.get() == current) me = &e; else if (e.v.get() == a || e.v.get() == b) it = &e; }
            if (!me || !it) continue;
            // whoever was driving into the other, going by a moment before they touched
            vec3 to = it->v->position() - me->v->position(); to /= std::max(glm::length(to), 0.1f);
            float mine = glm::dot(me->was, to), theirs = -glm::dot(it->was, to);
            rammed(*it, c.speed, mine > 0.8f && mine > theirs);
        }
    for (auto& e : vehicles) e.v->scraping = std::max(0.f, e.v->scraping - dt * 5.f);
    std::vector<DamageEvent> ev;
    for (auto& h : hits) {
        Vehicle& v = *h.v;
        vec3 at = v.position(); quat inv = glm::conjugate(v.rotation());
        vec3 p[8]; vec3 mid(0);
        for (int i = 0; i < h.c->n; i++) { p[i] = inv * (h.c->p[i] - at); mid += h.c->p[i] / (float)h.c->n; }
        vec3 dir = inv * (h.first ? -h.c->normal : h.c->normal), out = h.first ? h.c->normal : -h.c->normal;
        float away = glm::length(mid - vec3(cam.pos));
        if (h.speed > 1.2f) {
            ev.clear();
            v.damage().hit(p, h.c->n, dir, h.speed, ev);
            static const bool trace = getenv("BK_CRASH_TRACE") != nullptr;
            if (trace) LOGI("  dent t=%.1f %s%s %.1f m/s toward %.1f %.1f %.1f, %zu broken", gameTime, v.def.id.c_str(), &v == current ? " (player)" : "", h.speed, dir.x, dir.y, dir.z, ev.size());
            if (away < 160.f) {
                crashEvents(v, ev);
                if (h.speed > 4.f) effects.crash(mid, -out, v.velocity(), v.paint, saturate((h.speed - 4.f) / 14.f));
            }
        } else if (h.c->slide > 2.f && dir.y < 0.6f && away < 90.f) {
            // dragged along something: sparks and bare metal
            v.scraping = std::max(v.scraping, saturate(0.25f + h.c->slide * 0.05f));
            if (aiRng.chance(dt * 22.f)) {
                vec3 q = p[aiRng.irange(0, h.c->n - 1)];
                q.y = clampf(q.y + aiRng.range(0.f, 0.35f), v.def.deckLow, 0.25f);
                v.damage().scrape(q, dir, saturate(0.35f + h.c->slide * 0.03f));
                effects.impact(at + v.rotation() * q, -out, true);
            }
        }
    }
    for (auto& e : vehicles) { e.was = e.v->velocity(); e.ramQuiet = std::max(0.f, e.ramQuiet - dt); }
    updateSoft(dt);
    // steam from a stove-in radiator
    for (auto& e : vehicles) {
        Vehicle& v = *e.v;
        const CarDamage* d = v.damaged();
        if (!d || d->engineWear < 0.25f || v.wrecked || v.burnTimer >= 0 || glm::length(v.position() - vec3(cam.pos)) > 120.f) continue;
        const float still = 1.f - 0.85f * saturate(v.speed() / 18.f); // on the move the wind thins it out, and nobody should have to drive blind
        if (aiRng.chance(dt * (2.f + 14.f * d->engineWear) * still))
            effects.steam(engineSpot(v) + v.rotation() * vec3(aiRng.range(-0.4f, 0.4f), 0, 0), v.velocity(), d->engineWear * still);
    }
    for (auto& h : peds.helmets) { // shot off somebody's head
        if (debris.size() >= 40) debris.erase(debris.begin());
        Debris d; d.mesh = helmetMesh; d.color = vec3(0.13f, 0.14f, 0.15f); d.pos = h.at + vec3(0, 0.08f, 0); d.vel = h.vel; d.spin = vec3(aiRng.range(-12, 12), aiRng.range(-6, 6), aiRng.range(-12, 12));
        debris.push_back(d); if (audioOk) audio.play(Sfx::HitMetal, h.at, 0.7f, 1.3f); effects.shards(h.at, d.vel, vec3(0, 1, 0), 5, vec3(0.2f), 0.02f);
    }
    peds.helmets.clear();
    for (auto& d : debris) {
        d.age += dt;
        if (d.still) continue;
        d.vel.y -= 9.81f * dt;
        vec3 step = d.vel * dt; float len = glm::length(step);
        RayHit h = physics.castRay(d.pos, step / std::max(len, 1e-4f), len + 0.06f, true);
        if (h.hit) {
            float into = glm::dot(d.vel, h.normal);
            vec3 along = d.vel - h.normal * into;
            d.vel = along * 0.55f - h.normal * into * 0.28f; d.spin *= 0.5f;
            d.pos = h.point + h.normal * 0.07f;
            if (into < -2.f && audioOk) audio.play(Sfx::Bump, d.pos, 0.15f, 1.7f);
            if (glm::length(d.vel) < 0.5f && h.normal.y > 0.6f) d.still = true;
        } else d.pos += step;
        float w = glm::length(d.spin);
        if (w > 0.01f) d.rot = glm::normalize(glm::angleAxis(w * dt, d.spin / w) * d.rot);
    }
    debris.erase(std::remove_if(debris.begin(), debris.end(), [&](const Debris& d) { return d.age > 90.f || glm::length(d.pos - vec3(cam.pos)) > 180.f; }), debris.end());
}

// A street lamp is made to give way: at any real speed it shears off at the foot and the car carries on, a little slower.
vec3 Game::engineSpot(const Vehicle& v) const {
    const auto& P = cityData.places; const float L = v.def.size.z, z = P.bays.count(v.def.id) ? P.smokeZ(v.def.id, L) : L * 0.36f; // GPT's table says front, mid or rear
    const float up = z > L * 0.2f ? 0.15f : 0.15f + v.def.size.y * 0.16f; return v.position() + v.rotation() * vec3(0, up, z); // behind the seats the lid lies higher
}
void Game::hitLamps(float dt) {
    for (auto& e : vehicles) {
        Vehicle& v = *e.v;
        vec3 vel = v.velocity(); float s = glm::length(vec2(vel.x, vel.z));
        if (s < 5.f) continue; // gentle nudges: it stands firm
        int i = world.lampHit(v.position(), v.rotation(), v.def.size * 0.5f, vel * dt);
        if (i < 0) continue;
        vec3 foot = world.lamps[i].pos, d(vel.x / s, 0, vel.z / s);
        world.knockLamp(physics, i, vel);
        const bool sign = world.lamps[i].thin(); // a thin post: more noise than harm
        float lost = std::min((sign ? 300.f : 2200.f) / v.def.mass, s * 0.25f);
        v.applyImpulse(-d * lost * v.def.mass, vec3(foot.x, v.position().y, foot.z) * 0.35f + v.position() * 0.65f);
        quat inv = glm::conjugate(v.rotation());
        vec3 p = inv * (vec3(foot.x, v.position().y - 0.05f, foot.z) - v.position()), half = v.def.size * 0.5f;
        p.x = clampf(p.x, -half.x, half.x); p.z = clampf(p.z, -half.z, half.z);
        std::vector<DamageEvent> ev;
        v.damage().hit(&p, 1, inv * -d, std::min(2.f + s * 0.16f, 7.5f) * (sign ? 0.35f : 1.f), ev);
        vec3 at = v.position() + v.rotation() * p;
        if (glm::length(at - vec3(cam.pos)) < 160.f) { crashEvents(v, ev); effects.crash(at, -d, vel, v.paint, saturate(s / 40.f) * 0.7f); }
        if (audioOk) audio.play(Sfx::Crash, at, 0.45f + 0.4f * saturate(s / 30.f), 1.15f);
        if (&v == current) { shake = std::max(shake, 0.35f + 0.4f * saturate(s / 40.f)); input->rumble(0.6f, 0.7f, 160); }
        static const bool trace = getenv("BK_CRASH_TRACE") != nullptr;
        if (trace) LOGI("  lamp t=%.1f %s at %.0f m/s, lost %.1f", gameTime, v.def.id.c_str(), s, lost);
    }
}
// What each sort stands and costs: data/fence_materials.json. What is not in there does not break.
struct FenceRule { bool breaks = false; float holds = 1e9f, bleed = 0, harm = 1; };
static const FenceRule& fenceRule(FenceBay::Kind k) {
    static const std::array<FenceRule, 4> all = [] { std::array<FenceRule, 4> out; static const char* NAME[4] = {"picket_wood", "ranch_rail", "chain_link", "picket_wood"}; // wood, iron railings, chain link, site boards
        std::string text; if (loadGameFile("data/fence_materials.json", text)) try { const auto j = nlohmann::json::parse(text); for (int i = 0; i < 4; i++) if (auto& m = j.at("materials"); m.contains(NAME[i])) { auto& o = m[NAME[i]]; out[i].breaks = o.value("breakable", false); if (out[i].breaks) out[i] = {true, o.value("break_mps", 4.f), o.value("speed_bleed_pct", 12.f) * 0.01f, o.value("damage_scale", 0.25f)}; } } catch (const std::exception& e) { LOGE("fence_materials.json: %s", e.what()); } return out; }();
    return all[k];
}
// A fence holds a car that leans on it. Driven at, it goes down, for a dent and some of the speed: wire and boards are no wall.
void Game::hitFences(float dt) {
    for (auto& e : vehicles) {
        Vehicle& v = *e.v; const vec3 vel = v.velocity(); const float s = glm::length(vec2(vel.x, vel.z)); if (s < 3.f) continue;
        float lost = 0, loud = 0; vec3 at(0), way(vel.x / s, 0, vel.z / s); int n = 0; FenceBay::Kind kind = FenceBay::Chain;
        for (; n < 4; n++) { const auto f = world.fenceHit(v.position(), v.rotation(), v.def.size * 0.5f, vel * (dt * 1.5f)); if (!f) break; const FenceBay b = world.fenceAt(f); kind = (FenceBay::Kind)b.kind;
            const vec3 along = glm::normalize(vec3(b.b.x - b.a.x, 0, b.b.z - b.a.z)), across(-along.z, 0, along.x); const float into = std::fabs(glm::dot(vel, across)); const FenceRule& rule = fenceRule(kind);
            if (!rule.breaks || into < rule.holds * std::min(1.f, 1600.f / v.def.mass)) break; at = b.a + along * clampf(glm::dot(v.position() - b.a, along), 0.f, glm::length(b.b - b.a)); at.y = v.position().y;
            world.layFence(*renderer, physics, f, vel, v.position()); if (glm::dot(vel, across) != 0) way = across * (glm::dot(vel, across) > 0 ? 1.f : -1.f); lost += (into - lost) * rule.bleed * std::min(1.4f, 1500.f / v.def.mass); loud = std::max(loud, into); }
        if (!n || loud <= 0) continue;
        lost = std::min(lost, loud * 0.25f); v.applyImpulse(-way * lost * v.def.mass, v.position());
        const quat inv = glm::conjugate(v.rotation()); const vec3 half = v.def.size * 0.5f; vec3 p = inv * (at - v.position()); p = {clampf(p.x, -half.x, half.x), -0.05f, clampf(p.z, -half.z, half.z)};
        std::vector<DamageEvent> ev; v.damage().hit(&p, 1, inv * -way, std::min(2.f + loud * 0.32f, 13.f) * fenceRule(kind).harm, ev); const vec3 on = v.position() + v.rotation() * p;
        if (glm::length(on - vec3(cam.pos)) < 160.f) { crashEvents(v, ev); if (kind == FenceBay::Wood || kind == FenceBay::Hoarding) effects.shards(on + vec3(0, 0.3f, 0), vel * 0.45f, way, 10, kind == FenceBay::Wood ? rgb(0x8a6c4a) : rgb(0x2a5a8a), 0.10f); }
        if (audioOk) { const bool wood = kind == FenceBay::Wood || kind == FenceBay::Hoarding; audio.play(wood ? Sfx::Smash : Sfx::HitMetal, on, 0.45f + 0.35f * saturate(loud / 25.f), wood ? 0.85f : 0.62f); if (!wood) audio.play(Sfx::Crash, on, 0.30f + 0.25f * saturate(loud / 25.f), 1.5f); }
        if (&v == current) { shake = std::max(shake, 0.18f + 0.25f * saturate(loud / 35.f)); input->rumble(0.35f, 0.6f, 120); }
        static const bool trace = getenv("BK_CRASH_TRACE") != nullptr; if (trace) LOGI("  fence t=%.1f %s, %d bays, kind %d, %.0f m/s into it, lost %.1f, condition %.2f", gameTime, v.def.id.c_str(), n, (int)kind, loud, lost, v.condition());
    }
}

void Game::renderDebris() {
    for (auto& d : debris) {
        InstanceData i = makeInstance(glm::translate(mat4(1.f), d.pos) * glm::mat4_cast(d.rot), cam.pos);
        i.color = vec4(glm::pow(d.color, vec3(2.2f)), 1);
        renderer->draw(d.mesh, i, glm::length(d.pos - vec3(cam.pos)) < 25.f);
    }
}
