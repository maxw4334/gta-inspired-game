// Debug: BK_CHASE="stars,speed,seed" drives the player's car round the city at that pace with the police after it, and says how they did.
#include "game/game.h"
#include <algorithm>

// Debug: BK_ROLL="speed,g": up to that speed on open ground, then round a corner at that many g; says how far the body leans.
static void rollTest(Game&, Vehicle& v, Actions& a, float t, float dt) {
    static float want = 10, g = 0.45f, most = 0, held = 0, sum = 0, from = -1, phys = 0, gs = 0, gm = 0, steer = 0; static bool got = false, told = false; if (!got) { got = true; sscanf(getenv("BK_ROLL"), "%f,%f", &want, &g); }
    const float fs = v.forwardSpeed(); a.throttle = fs < want ? saturate((want - fs) * 0.6f) : 0; a.brake = 0; a.steer = 0; if (from < 0 && (fs > want - 0.4f || t > 14)) from = t; if (from < 0) return;
    const float now = t - from, lat = std::fabs(v.yawRate() * fs) / 9.81f; if (now > 1.f) { steer = clampf(steer + (g - lat) * 1.8f * dt, 0.f, 1.f); a.steer = steer; }
    auto lean = [](const mat4& m) { return std::asin(clampf(m[0][1] / glm::length(vec3(m[0])), -1.f, 1.f)) * 57.3f; };
    static float rest = 0; const float seen = lean(v.bodyMatrix(1.f)), body = lean(glm::mat4_cast(v.rotation())); if (now < 0.9f) rest = seen;
    if (now > 1.f && now < 4.5f) { most = std::max(most, std::fabs(seen - rest)); gm = std::max(gm, lat); if (now > 3.f) { sum += std::fabs(seen - rest) * dt; phys += std::fabs(body - rest) * dt; gs += lat * dt; held += dt; } }
    if (now > 4.6f && !told) { told = true; LOGI("roll %-10s at %4.1f m/s %.2f g: held %4.1f deg (springs %4.1f), most %4.1f", v.def.id.c_str(), fs, gs / held, sum / held, phys / held, most); }
}

void Game::chaseBot(float dt) {
    if (static const bool roll = getenv("BK_ROLL") != nullptr; roll && current && gameTime > 1.5) { rollTest(*this, *current, input->a, (float)gameTime, dt); return; }
    static const char* how = getenv("BK_CHASE"); if (!how || !current || gameTime < 2.5) return;
    static int stars = 3, seed = 1; static float pace_ = 24; static bool got = false; if (!got) { got = true; sscanf(how, "%d,%f,%d", &stars, &pace_, &seed); }
    static Rng rng((uint32_t)seed * 7919u + 3u); static std::vector<vec2> way; static size_t at = 0; static bool set = false; static float dbg = 0; static int tries = 0; static float stuck = 0, back = 0, next = 0, clock = 0;
    Vehicle& v = *current; const vec3 p = v.position(); const vec2 p2(p.x, p.z), fwd = glm::normalize(vec2(v.forward().x, v.forward().z) + vec2(1e-5f, 0)), right(-fwd.y, fwd.x);
    if (stars > 0) { if (wantedStars < stars) forceWanted(stars, p); wantedStars = stars; }
    static float say_ = 0; if (getenv("BK_CHASELOG") && (say_ += dt) > 1) { say_ = 0; LOGI("fugitive %.0f: %.0f %.0f v %.1f steer %.2f thr %.1f brk %.1f leg %d/%d aim %.0f %.0f ang %.2f", gameTime, p.x, p.z, v.forwardSpeed(), input->a.steer, input->a.throttle, input->a.brake, (int)at, (int)way.size(), at < way.size() ? way[at].x : 0.f, at < way.size() ? way[at].y : 0.f, dbg); }
    if (at >= way.size()) { for (int i = 0; i < 40; i++) { const vec2 n = world.data.nodes[rng.irange(0, (int)world.data.nodes.size() - 1)].pos; const float d = glm::length(n - p2); if (d > 250 && d < 900) { way = findRoute(p2, n); at = 0; if (!set && way.size() > 1) { set = true; const vec2 d = glm::normalize(way[1] - way[0]), q = way[0] + d * 16.f + vec2(-d.y, d.x) * 2.6f; const int k = nearestNode(way[0]); v.place(vec3(q.x, world.data.nodes[k].y + 1.2f, q.y), std::atan2(d.x, d.y)); at = 1; return; } break; } } if (at >= way.size()) return; }
    while (at < way.size() && glm::length(way[at] - p2) < 9.f + v.speed() * 0.35f) at++;
    if (at >= way.size()) return;
    const vec2 to = way[at] - p2; const float ang = std::atan2(glm::dot(to, right), glm::dot(to, fwd)), fs = v.forwardSpeed(); dbg = ang;
    float want = std::min(pace_, std::max(6.f, pace_ - std::fabs(ang) * 26.f));
    if (at + 1 < way.size()) { const float turn = std::acos(clampf(glm::dot(glm::normalize(to + vec2(1e-4f)), glm::normalize(way[at + 1] - way[at] + vec2(1e-4f))), -1.f, 1.f)), c = lerpf(pace_, 9.f, saturate(turn / 1.4f)); want = std::min(want, std::sqrt(c * c + 12.f * std::max(0.f, glm::length(to) - 12.f))); }
    float side = 0; for (auto& b : trafficBodies) if (b.id != &v) { // round whatever is in the road
        const vec2 rel(b.pos.x - p.x, b.pos.z - p.z); const float ahead = glm::dot(rel, fwd), lat = glm::dot(rel, right); if (ahead < 0 || ahead > 10.f + v.speed() * 1.1f || std::fabs(lat) > 2.4f + b.radius * 0.15f) continue;
        const float theirs = glm::dot(vec2(b.vel.x, b.vel.z), fwd); side = lat > 0 ? -1.f : 1.f; const vec2 tp = fwd * std::max(ahead + 4.f, 10.f) + right * (lat + side * 3.6f); side = std::atan2(glm::dot(tp, right), glm::dot(tp, fwd)); want = std::min(want, std::max(9.f, theirs + 9.f)); break; }
    const float steerTo = side != 0 ? side : ang;
    Actions& a = input->a; a.steer = v.steerFor(clampf(steerTo, -1.5f, 1.5f) * 1.1f); a.throttle = a.brake = 0; a.handbrake = false;
    if (back > 0) { back -= dt; a.brake = 1; a.steer = -a.steer; } else { if (fs < want) a.throttle = saturate((want - fs) * 0.4f); else if (fs > want + 1) a.brake = saturate((fs - want) * 0.3f); if (std::fabs(fs) < 1) stuck += dt; else stuck = 0; if (stuck > 2) { stuck = 0; back = 1.6f; if (++tries % 3 == 0) { way.clear(); set = false; } } }
    // ---- how it is going
    static float near_ = 0, within = 0, pinned = 0, roll = 0, unitTime = 0, minePrev = 1, mineLost = 0, theirs = 0, still = 0; static int hits = 0; static std::map<uint32_t, float> was; clock += dt;
    float best = 200; for (auto& u : units) if (u.car && u.mode == PoliceUnit::Chase && !u.block) { const float d = glm::length(u.car->position() - p); best = std::min(best, d); unitTime += dt; if (u.car->speed() < 1.f && d > 18.f) pinned += dt; if ((u.car->rotation() * vec3(0, 1, 0)).y < 0.4f) roll += dt;
        auto& w = was.try_emplace(u.car->bodyId().GetIndexAndSequenceNumber(), u.car->condition()).first->second; if (u.car->condition() < w - 0.002f) { theirs += w - u.car->condition(); } w = u.car->condition(); }
    if (getenv("BK_CHASELOG")) for (auto& u : units) if (u.car && u.mode == PoliceUnit::Chase && !u.block) { // what holds a cruiser that stands still
        static std::map<Vehicle*, float> held; float& h = held[u.car]; h = u.car->speed() < 1.f && glm::length(u.car->position() - p) > 18.f ? h + dt : 0; if (h < 3.f || h - dt >= 3.f) continue;
        const vec3 q = u.car->position(), f = u.car->forward(); std::string what; for (auto& b : trafficBodies) if (b.id != u.car) { const vec3 r = b.pos - q; const float al = glm::dot(r, f), la = glm::length(vec2(r.x - f.x * al, r.z - f.z * al)); if (std::fabs(al) < 9 && la < 4) { bool cop = false; for (auto& o : units) cop |= o.car == b.id; char t[64]; snprintf(t, sizeof t, " %s(%.0f,%.0f v%.0f)", cop ? "cop" : "car", al, la, glm::length(b.vel)); what += t; } }
        const RayHit w = physics.castRay(q + vec3(0, 0.5f, 0), f, 8.f, true); const vec2 aim = u.route.empty() ? vec2(0) : u.route[std::min(u.routeAt, u.route.size() - 1)];
        LOGI("held %.0f: at %.0f %.0f, me %.0f m, crew %d/%d, stuck %.1f back %.1f, wall %.1f, route %d/%d next %.0f m, search %.0f, sees %d, last seen %.0f m:%s", clock, q.x, q.z, glm::length(q - p), u.inCar, u.seats, u.stuck, u.reverse, w.hit ? w.fraction * 8.f : 99.f, (int)u.routeAt, (int)u.route.size(), glm::length(aim - vec2(q.x, q.z)), u.searchTimer, copsSeePlayer, glm::length(lastSeenPos - q), what.c_str()); }
    near_ += best * dt; if (best < 25) within += dt; if (v.speed() < 1.5f) still += dt; if (v.condition() < minePrev - 0.002f) { hits++; mineLost += minePrev - v.condition(); } minePrev = v.condition(); if (v.condition() < 0.8f) { v.repair(); minePrev = v.condition(); }
    if (clock > next) { next += 20; LOGI("chase %.0f: near %.0f m, within 25 m %.0f%%, cops stuck %.1f%%, on their roof %.1f%%, hits on me %d (%.2f), their damage %.2f, me stopped %.0f%%, units %d, my speed %.0f", clock, near_ / clock, 100 * within / clock, 100 * pinned / std::max(1.f, unitTime), 100 * roll / std::max(1.f, unitTime), hits, mineLost, theirs, 100 * still / clock, (int)units.size(), v.speed()); }
}
