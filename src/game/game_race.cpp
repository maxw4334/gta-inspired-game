// Street races. Drive into a blue ring and stop to enter: the road is closed, five rivals with cars about as quick as
// yours line up, and the brakes are given real stopping distances until it is over. Rivals drive ordinary cars through the
// same physics as the player: a line round the course (race_line.h), the speed their car can carry at each point, and
// room for whoever is beside them.
#include "game/game.h"
#include "render/ui.h"
#include <algorithm>
#include <cstdlib>

namespace {
constexpr float START_AT = 62.f;       // the start line, from the first point of the course: room for the grid behind it
constexpr float RUN_OFF = 125.f;       // after the finish of a sprint, to stop in
constexpr float RACE_BRAKES = 0.56f;
constexpr float GATE = 170.f;          // between the lights that show the way
const vec3 BLUE(0.15f, 0.85f, 1.f);
const char* NAMES[] = {"Mako", "Ines", "Deuce", "Paloma", "Ghost", "Tariq", "Lola V", "Switch", "Renzo", "Nadia", "Boone", "Kit"};
bool tracing() { static const bool t = getenv("BK_RACE_LOG") != nullptr; return t; }

std::string clockText(double t) {
    const int cs = race_timing::hundredths(t);
    char b[24]; snprintf(b, sizeof b, "%d:%02d.%02d", cs / 6000, cs / 100 % 60, cs % 100);
    return b;
}
const char* ordinal(int n) { static const char* o[] = {"", "1ST", "2ND", "3RD", "4TH", "5TH", "6TH", "7TH", "8TH"}; return o[std::clamp(n, 0, 8)]; }
// What a car's engine can still add at a speed, once the air has had its share (m/s2).
float pullAt(const VehicleDef& d, float v) {
    float p = Vehicle::peakPower(d), drag = p / (d.topSpeed * d.topSpeed * d.topSpeed) * 0.93f * v * v;
    return std::min(d.grip * 9.81f * 0.55f, (0.80f * p / std::max(v, 4.f) - drag) / d.mass - 0.13f);
}
// How quick a car is round a course: the pace it settles to, near enough.
float pace(const VehicleDef& d) { return std::sqrt(d.grip) * std::pow(Vehicle::peakPower(d) / d.mass, 0.22f) * std::pow(d.topSpeed, 0.35f); }
}

void Game::initRaces() {
    raceEvents = {
        {"Starlite Circuit", {{-336, -771}, {71, -771}, {-281, -386}, {-471, -386}, {-471, -771}}, true, 2, 1500},
        {"Neon Causeway", {{1190, -1300}, {1190, -406}, {1102, -406}, {602, -386}, {256, -386}}, false, 1, 1800},
        {"Coral Way", {{481, -1215}, {-595, -31}}, false, 1, 1200},
        {"Keys Run", {{27, 517}, {27, 902}, {1736, 1050}, {1736, 640}}, false, 1, 3000},
        {"Brava Hill Climb", {{-700, 1200}, {-1194, 1148}}, false, 1, 2200},
    };
    const auto& N = world.data.nodes; const auto& E = world.data.edges;
    if (const char* f = getenv("BK_ROAD_DUMP")) if (FILE* o = fopen(f, "w")) { // debug: the road map, for choosing courses
        for (auto& e : E) fprintf(o, "%g %g %g %g %g %d %d\n", N[e.a].pos.x, N[e.a].pos.y, N[e.b].pos.x, N[e.b].pos.y, e.width, (int)e.type, (int)e.bridge + 2 * e.boulevard + 4 * e.tunnel);
        fclose(o);
    }
    for (auto& ev : raceEvents) {
        // the junctions on the way from one named point to the next
        std::vector<int> path;
        for (size_t i = 0; i < ev.via.size(); i++) {
            int n = nearestNode(ev.via[i]);
            if (n < 0) continue;
            if (path.empty()) { path.push_back(n); continue; }
            for (vec2 q : findRoute(N[path.back()].pos, N[n].pos)) { int m = nearestNode(q); if (m >= 0 && m != path.back()) path.push_back(m); }
        }
        if (ev.loop) {
            for (vec2 q : findRoute(N[path.back()].pos, N[path.front()].pos)) { int m = nearestNode(q); if (m >= 0 && m != path.back()) path.push_back(m); }
            while (path.size() > 2 && path.back() == path.front()) path.pop_back();
        }
        std::vector<bool> sides; const size_t legs = path.size() - (ev.loop ? 0 : 1);
        for (size_t i = 0; i < path.size(); i++) {
            ev.knots.push_back(N[path[i]].pos);
            if (i >= legs) break;
            int a = path[i], b = path[(i + 1) % path.size()]; float w = 0;
            for (int ei : world.data.nodeEdges[a]) if ((E[ei].a == a ? E[ei].b : E[ei].a) == b) w = std::max(w, E[ei].width);
            if (w <= 0) { LOGE("race %s: no road from %.0f,%.0f to %.0f,%.0f", ev.name.c_str(), N[a].pos.x, N[a].pos.y, N[b].pos.x, N[b].pos.y); w = 10.f; }
            bool split = false; for (int ei : world.data.nodeEdges[a]) if (E[ei].median && (E[ei].a == a ? E[ei].b : E[ei].a) == b) split = true; // planted down the middle: the race keeps to the half on its right
            sides.push_back(split); ev.widths.push_back(split ? 3.0f : std::max(1.5f, w * 0.5f - 1.7f));
        }
        { const std::vector<vec2> was = ev.knots; const size_t K = was.size(); for (size_t i = 0; i < K; i++) { vec2 by(0); int n = 0; for (int k = 0; k < 2; k++) { const size_t leg = k ? i : (i + K - 1) % K; if (leg >= sides.size() || !sides[leg] || (!ev.loop && !k && i == 0)) continue; const vec2 d = glm::normalize(was[(leg + 1) % K] - was[leg]); by += vec2(-d.y, d.x); n++; } if (n) ev.knots[i] += glm::normalize(by) * 5.4f; } }
        if (ev.widths.empty()) continue;
        // the ring stands at the kerb by the start line
        float left = START_AT; size_t i = 0;
        while (i + 1 < ev.widths.size() && left > glm::length(ev.knots[i + 1] - ev.knots[i])) { left -= glm::length(ev.knots[i + 1] - ev.knots[i]); i++; }
        vec2 d = glm::normalize(ev.knots[(i + 1) % ev.knots.size()] - ev.knots[i]), at = ev.knots[i] + d * left + vec2(-d.y, d.x) * (ev.widths[i] - 0.6f);
        float y = N[path[i]].y;
        RayHit h = physics.castRay(vec3(at.x, y + 3.5f, at.y), vec3(0, -1, 0), 10.f, true);
        ev.pos = vec3(at.x, h.hit ? h.point.y : y, at.y);
        if (tracing()) {
            double t0 = nowMs(); RaceLine l; bool ok = l.build(ev.knots, ev.widths, ev.loop);
            LOGI("RACE %s: %d ok, %.0f m, %zu junctions, start %.0f,%.0f, line in %.1f ms", ev.name.c_str(), ok, l.length, ev.knots.size(), ev.pos.x, ev.pos.z, nowMs() - t0);
            if (const char* f = getenv("BK_LINE_DUMP")) if (FILE* o = fopen(f, &ev == &raceEvents[0] ? "w" : "a")) { for (int k = 0; k < l.size(); k++) fprintf(o, "%d %g %g %g %g %g\n", (int)(&ev - &raceEvents[0]), l.centre[k].x, l.centre[k].y, l.line[k].x, l.line[k].y, l.bend[k]); fclose(o); }
        }
    }
}

bool Game::raceRoad(vec2 p, float margin) const {
    if (race.event < 0) return false;
    const RaceEvent& ev = raceEvents[race.event];
    for (size_t i = 0; i < ev.widths.size(); i++) {
        vec2 a = ev.knots[i], ab = ev.knots[(i + 1) % ev.knots.size()] - a;
        if (glm::length(a + ab * clampf(glm::dot(p - a, ab) / std::max(glm::dot(ab, ab), 1e-3f), 0.f, 1.f) - p) < ev.widths[i] + margin) return true;
    }
    return false;
}

Game::Racer* Game::racerOf(const Vehicle* v) {
    for (auto& r : race.cars) if (r.car == v) return &r;
    return nullptr;
}

// On the road at this distance along, facing the way the race goes; side: metres right of the middle.
void Game::placeRacer(Racer& r, float s, float side) {
    if (!r.car) return;
    const RaceLine& L = race.line;
    vec2 d = L.dir(L.centre, s), q = L.at(L.centre, s) + vec2(-d.y, d.x) * side;
    // the height of the road between the junctions either side, so that a bridge or tunnel roof is not taken for it
    float along = L.loop ? std::fmod(std::fmod(s, L.length) + L.length, L.length) : clampf(s, 0.f, L.length);
    size_t k = 0; while (k + 1 < L.knotAt.size() && L.knotAt[k + 1] <= along) k++;
    size_t k2 = (k + 1) % L.knots.size(); if (!L.loop && k + 1 >= L.knots.size()) k2 = k;
    float leg = std::max(glm::length(L.knots[k2] - L.knots[k]), 1.f), t = clampf((along - L.knotAt[std::min(k, L.knotAt.size() - 1)]) / leg, 0.f, 1.f);
    int na = nearestNode(L.knots[k]), nb = nearestNode(L.knots[k2]);
    float y = lerpf(world.data.nodes[na].y, world.data.nodes[nb].y, t);
    RayHit h = physics.castRay(vec3(q.x, y + 3.5f, q.y), vec3(0, -1, 0), 12.f, true);
    if (h.hit) y = h.point.y;
    r.car->place(vec3(q.x, y + 0.05f, q.y), std::atan2(d.x, d.y));
    r.stuck = r.reverse = r.dodge = 0;
    if (r.me) { race.lost = race.still = 0; camYaw = std::atan2(d.x, d.y); }
}

void Game::startRace(int ei) {
    if (ei < 0 || ei >= (int)raceEvents.size() || !current || racing()) return;
    RaceEvent& ev = raceEvents[ei];
    Race n;
    if (!n.line.build(ev.knots, ev.widths, ev.loop)) { LOGE("race %s has no course", ev.name.c_str()); return; }
    n.event = ei; n.laps = ev.loop ? ev.laps : 1; n.stage = Race::Countdown; n.timer = 5.f;
    n.startS = START_AT;
    n.total = ev.loop ? n.line.length * n.laps : n.line.length - RUN_OFF - START_AT;
    race = std::move(n);
    if (nav.picked) { nav.picked = false; nav.path.clear(); }
    // clear the course
    for (size_t i = 0; i < vehicles.size();) {
        Vehicle* v = vehicles[i].v.get();
        if (v != current && !vehicles[i].mission && raceRoad(vec2(v->position().x, v->position().z), 2.f)) { size_t before = vehicles.size(); eraseVehicle(v); if (vehicles.size() == before) i++; }
        else i++;
    }
    // rivals in cars about as quick as the player's
    std::vector<const VehicleDef*> pool;
    for (auto& d : vehicleLib.defs) if (d.weight > 0 && d.id != "taxi" && d.id != "police" && d.id != "swat") pool.push_back(&d);
    const float mine = pace(current->stock()); // parts are the player's edge
    std::sort(pool.begin(), pool.end(), [&](auto* a, auto* b) { return std::fabs(pace(*a) - mine) < std::fabs(pace(*b) - mine); });
    size_t fit = 1; while (fit < pool.size() && fit < 4 && pace(*pool[fit]) < mine * 1.05f && pace(*pool[fit]) > mine * 0.90f) fit++;
    if (fit == 1) for (size_t i = 1; i < pool.size(); i++) if (pace(*pool[i]) < mine) { std::swap(pool[1], pool[i]); fit = 2; break; } // nothing else is close: the next one down
    pool.resize(fit);
    std::vector<int> who; for (int i = 0; i < (int)std::size(NAMES); i++) who.push_back(i);
    for (int i = (int)who.size() - 1; i > 0; i--) std::swap(who[i], who[aiRng.next() % (i + 1)]);
    Racer me; me.name = "You"; me.car = current; me.me = true; me.skill = 0.93f;
    race.cars.push_back(me);
    const int rivals = 5;
    for (int i = 0; i < rivals; i++) {
        const VehicleDef& d = *pool[i % pool.size()];
        vec3 col = VehicleLibrary::randomPaint(d, aiRng);
        Vehicle* v = spawnVehicle(d, ev.pos + vec3(0, 40.f + 4.f * i, 0), 0, col, -1); // put in its place below
        v->dress(aiRng); v->load = -1;
        v->occupied = true;
        vehicles.back().mission = true; // not to be tidied away when it is far off
        Racer r; r.name = NAMES[who[i]]; r.car = v;
        r.skill = 0.975f - 0.022f * (float)i + aiRng.range(-0.012f, 0.012f) - 0.45f * std::max(0.f, pace(d) / mine - 1.f); // whoever has the better car drives it a little worse
        race.cars.push_back(r);
    }
    for (int i = 0; i < (int)race.cars.size(); i++) {
        Racer& r = race.cars[i];
        const int slot = r.me ? rivals : i - 1; // the player starts from the back
        r.grid = slot; r.splits.prepare(race.total);
        const float side = std::min(2.3f, ev.widths[0] * 0.6f);
        r.s = START_AT - 5.f - (float)(slot / 2) * 10.f - (slot % 2) * 5.f;
        placeRacer(r, r.s, slot % 2 ? side : -side);
        r.car->raceBrakes = RACE_BRAKES;
        const VehicleDef& d = r.car->def;
        const float side_ = d.grip * 9.81f * 1.02f * r.skill * r.skill, slow = d.grip * d.brakes * RACE_BRAKES * 9.81f * 0.80f * r.skill;
        r.speeds = race.line.speeds(side_, slow, d.topSpeed, [&](float v) { return pullAt(d, v); });
    }
    raceNear = -1; raceHold = 0;
    briefTimer = -1; nav.fresh();
    showToast(ev.name, 3.f);
    LOGI("race: %s, %.0f m, %d laps", ev.name.c_str(), race.total, race.laps);
}

// why: null when it was finished
void Game::endRace(const char* why) {
    if (!racing()) return;
    if (why) { LOGI("race over: %s", why); bannerPassed = false; bannerTimer = 5.f; bannerSub = why; bannerTitle = "RACE LOST"; missionsFailed += opts.bot; }
    for (auto& r : race.cars) {
        if (!r.car) continue;
        r.car->raceBrakes = 1.f;
        if (r.me) continue;
        for (auto& e : vehicles)
            if (e.v.get() == r.car) { // home by the ordinary way
                e.mission = false;
                if (r.car->wrecked || r.out) { r.car->occupied = false; continue; }
                DriverAI ai; TrafficSystem::character(ai, aiRng); traffic.join(*r.car, ai);
                e.ai = std::make_unique<DriverAI>(ai);
            }
    }
    if (tracing()) for (auto& r : race.cars) if (r.car && !r.me) LOGI("RACE after: %s drives home from %.0f,%.0f", r.name.c_str(), r.car->position().x, r.car->position().z);
    race = Race{};
    raceQuiet = 6.f; raceNear = -1; raceHold = 0;
    nav.path.clear(); nav.turns.clear(); nav.at = 0; nav.plannedTo = vec2(1e9f); nav.fresh();
}

int Game::racePlace(const Racer& r) const {
    if (r.finish >= 0) return r.order + 1;
    int p = 1;
    for (auto& o : race.cars) {
        if (&o == &r || (o.out && o.finish < 0)) continue;
        if (o.finish >= 0 || o.s > r.s || (o.s == r.s && o.grid < r.grid)) p++;
    }
    return p;
}

// One physics step of a racer's driving.
void Game::raceDrive(Racer& r, float dt, VehicleInput& vi) {
    Vehicle& v = *r.car; const RaceLine& L = race.line;
    vi = {};
    const vec3 p3 = v.position(), f3 = v.forward(); const vec2 p(p3.x, p3.z), fwd = glm::normalize(vec2(f3.x, f3.z) + vec2(1e-4f, 0)), right(-fwd.y, fwd.x);
    const float spd = v.speed(), along = v.forwardSpeed();
    // nearest point of the racing line
    int at = (int)std::floor(r.s / L.step); float best = 1e30f;
    for (int i = at - 4, e = at + 8; i <= e; i++) { float d = glm::length(L.line[L.wrap(i)] - p); if (d < best) { best = d; at = i; } }
    auto ahead = [&](float m) { float i = (float)at + m / L.step; return i * L.step; };
    const float look = 5.f + 0.36f * spd;
    vec2 td = L.dir(L.line, ahead(look)), tn(-td.y, td.x);
    // ---- who is in the way: try the line itself and either side of it, take the clearest
    const float myHalf = v.def.size.x * 0.5f, myLen = v.def.size.z * 0.5f;
    float slowTo = 1e9f;
    {
        const float room = L.half[L.wrap((int)(ahead(look) / L.step))];
        const vec2 lineAt = L.at(L.line, ahead(look)), mid = L.at(L.centre, ahead(look)), here = L.at(L.line, ahead(0));
        const vec2 hd = L.dir(L.line, ahead(0)), hn(-hd.y, hd.x);
        const float mineNow = glm::dot(p - here, hn), lineOff = glm::dot(lineAt - mid, tn);
        float bestCost = 1e30f, want = 0, held = 1e9f;
        for (float o : {0.f, -1.6f, 1.6f, -3.0f, 3.0f, -4.6f, 4.6f}) {
            float cost = std::fabs(o) * 0.22f + std::fabs(o - r.dodge) * 0.30f, block = 1e9f;
            if (std::fabs(lineOff + o) > room + 0.3f) cost += 4.f + 3.f * (std::fabs(lineOff + o) - room);
            for (auto& b : trafficBodies) {
                if (b.id == &v || std::fabs(b.pos.y - p3.y) > 4.f) continue;
                vec2 rel = vec2(b.pos.x, b.pos.z) - p; float dist = glm::length(rel);
                if (dist > 60.f) continue;
                // where it is against the line at its own distance along
                float ds = glm::dot(rel, dist > 14.f ? glm::normalize(lineAt - p + fwd * 0.1f) : hd);
                if (ds < -myLen - b.radius) continue;
                vec2 bv(b.vel.x, b.vel.z); float s2 = ahead(std::max(ds, 0.f)); vec2 bd = L.dir(L.line, s2), bn(-bd.y, bd.x);
                float closing = spd - glm::dot(bv, bd), gap = std::max(0.f, ds - myLen - b.radius);
                float when = closing > 0.5f ? gap / closing : 99.f;
                if (gap > 6.f && when > 2.4f) continue;
                float lat = glm::dot(vec2(b.pos.x, b.pos.z) + bv * std::min(when, 1.5f) - L.at(L.line, s2), bn) - (when < 90.f ? glm::dot(bv, bd) * 0.f : 0.f);
                float need = myHalf + (b.dir == vec2(0) ? b.radius + 0.5f : b.halfW + 0.45f);
                float over = need - std::fabs(lat - o);
                if (over > 0) { cost += (over + 1.f) * (gap < 6.f ? 5.f : 3.2f); block = std::min(block, std::max(0.f, glm::dot(bv, bd)) + std::max(0.f, gap - 1.5f) * 0.9f); }
                // do not cut across someone alongside
                if (gap < 1.f && (lat - mineNow) * (lat - o) < 0) cost += 6.f;
            }
            if (cost < bestCost) { bestCost = cost; want = o; held = block; }
        }
        slowTo = held;
        if (r.finish >= 0 && !L.loop) want = clampf((r.order % 2 ? -1.f : 1.f) * std::min(room, 2.6f) - lineOff, -6.f, 6.f); // pull up side by side, first home farthest on
        r.dodge += clampf(want - r.dodge, -4.5f * dt, 4.5f * dt);
    }
    vec2 target = L.at(L.line, ahead(look)) + tn * r.dodge, to = target - p;
    float side = glm::dot(to, right), front = glm::dot(to, fwd), ang = std::atan2(side, front), dist = std::max(glm::length(to), 2.f);
    vi.steer = v.steerFor(std::atan(2.f * v.def.wheelbase * std::sin(clampf(ang, -1.4f, 1.4f)) / dist) * 1.12f);
    // ---- how fast
    auto speedAt = [&](float m) { float f = ahead(m) / L.step; int i = (int)std::floor(f); return lerpf(r.speeds[L.wrap(i)], r.speeds[L.wrap(i + 1)], f - i); };
    float grip = v.gripScale, limit = std::min(speedAt(spd * 0.10f), speedAt(spd * 0.28f));
    limit *= std::sqrt(lerpf(1.f, grip, 0.9f)); // wet roads
    if (!r.me && race.stage == Race::Running) { // keep it a race: a little less from whoever is far ahead of the player, a little more from behind
        float d = r.s - race.cars[0].s; limit *= 1.f - 0.07f * clampf((d - 50.f) / 150.f, 0.f, 1.f) + 0.035f * clampf((-d - 40.f) / 120.f, 0.f, 1.f);
    }
    if (std::fabs(r.dodge) > 1.f) limit *= 0.96f;
    limit = std::min(limit, std::max(slowTo, 3.f));
    limit = std::min(limit, std::max(6.f, 60.f - std::max(0.f, std::fabs(ang) - 0.15f) * 95.f)); // pointing the wrong way
    if (r.finish >= 0) limit = std::min(limit, L.loop ? 15.f : std::sqrt(2.f * 6.5f * std::max(0.f, L.length - 12.f - 9.f * (float)(r.order / 2) - r.s)));
    float err = limit - along;
    vi.throttle = err > 0 ? clampf(0.25f + err * 0.5f, 0.f, 1.f) : 0.f;
    vi.brake = err < -0.6f ? clampf(-err * 0.28f, 0.f, 1.f) : 0.f;
    if (limit < 0.5f && spd < 1.5f) vi = {0, 0, 0, true};
    // ---- stuck: back off, and in the end be put back on the road
    if (race.stage == Race::Running && r.finish < 0) {
        r.stuck = spd < 1.5f ? r.stuck + dt : std::max(0.f, r.stuck - dt * 0.5f);
        if (r.reverse > 0) { r.reverse -= dt; vi = {0, 0.8f, -vi.steer, false}; }
        else if (r.stuck > 1.6f && (int)(r.stuck * 10.f) % 25 == 17) r.reverse = 1.1f;
        bool seen = glm::length(p3 - vec3(cam.pos)) < 90.f && glm::dot(p3 - vec3(cam.pos), cam.forward) > 0;
        if (r.stuck > (seen ? 6.5f : 3.f) || (r.off > 25.f && !seen)) { if (tracing()) LOGI("RACE %s put back at %.0f (%.0f,%.0f)", r.name.c_str(), r.s, p.x, p.y); placeRacer(r, r.s, 0.f); }
    }
}

// Sample only after all vehicles have their new physics poses. A rendered
// frame can contain zero or several steps, including two close finishers.
void Game::stepRaceClock(float dt) {
    const double start = double(race.ticks) * dt;
    race.clock = float(double(++race.ticks) * dt);
    bool crossed = false;
    for (auto& r : race.cars) {
        if (!r.car || r.out) continue;
        // The frame update removes stale references after vehicle streaming.
        if (std::none_of(vehicles.begin(), vehicles.end(), [&](auto& e) { return e.v.get() == r.car; })) continue;
        if (r.car->wrecked || r.car->burnTimer >= 0) continue;
        const float previous = r.s;
        vec3 p = r.car->position();
        float s = race.line.nearest(vec2(p.x, p.z), previous - 25.f, previous + 70.f, &r.off);
        const float w = race.line.half[race.line.wrap((int)(s / race.line.step))];
        if (r.off < w + 14.f) r.s = s;
        if (r.finish >= 0) continue;
        r.finish = r.splits.advance(previous - race.startS, r.s - race.startS, race.total, start, dt);
        if (r.finish >= 0) {
            crossed = true;
            LOGI("RACE %s finishes in %s (%s, condition %.0f)", r.name.c_str(), clockText(r.finish).c_str(), r.car->def.id.c_str(), r.car->health / Vehicle::HEALTH * 100.f);
        }
    }
    if (crossed) race_timing::classify(race.cars);
}

void Game::updateRaces(float dt) {
    raceQuiet -= dt;
    if (tracing() && raceQuiet > 0 && raceQuiet < dt) for (auto& e : vehicles) if (e.v->speed() < 1.f && e.ai) LOGI("RACE after: %s at %.0f,%.0f stands, enabled %d waiting %d blocked %.1f", e.v->def.id.c_str(), e.v->position().x, e.v->position().z, e.ai->enabled, e.ai->waiting, e.ai->blocked);
    if (opts.testRace >= 0 && gameTime > 0.5 && current) { int e = opts.testRace; opts.testRace = -1; startRace(e); return; }
    if (!racing()) { // a ring to stop in
        raceNear = -1;
        if (mission.active || !current || wantedStars > 0 || raceQuiet > 0 || stop.phase || current->wrecked || transfer.remaining > 0) { raceHold = 0; return; }
        for (auto& e : vehicles) if (e.v.get() == current && e.police) return;
        vec3 p = current->position();
        for (size_t i = 0; i < raceEvents.size(); i++)
            if (!raceEvents[i].widths.empty() && glm::length(vec2(raceEvents[i].pos.x - p.x, raceEvents[i].pos.z - p.z)) < 5.f && std::fabs(raceEvents[i].pos.y - p.y) < 4.f) raceNear = (int)i;
        raceHold = raceNear >= 0 && current->speed() < 1.f ? raceHold + dt : 0.f;
        if (raceHold > 1.8f) startRace(raceNear);
        return;
    }
    const RaceEvent& ev = raceEvents[race.event];
    Racer& me = race.cars[0];
    // cars that are gone
    for (auto& r : race.cars) {
        bool there = false; for (auto& e : vehicles) there |= e.v.get() == r.car;
        if (!there) r.car = nullptr;
        if (!r.car || r.car->wrecked || r.car->burnTimer >= 0) r.out = true;
    }
    if (wastedTimer >= 0) { endRace("You died"); return; }
    if (bustedTimer >= 0) { endRace("You got arrested"); return; }
    if (me.out) { endRace("Your car is finished"); return; }
    if (race.stage == Race::Countdown) {
        if (current != me.car) { endRace("You left the race"); return; }
        race.timer -= dt;
        int n = (int)std::ceil(race.timer);
        if (n <= 3 && n >= 1 && race.beeps < 4 - n) { race.beeps = 4 - n; if (audioOk) audio.playUI(Sfx::Chime, 0.9f, 0.8f); }
        if (race.timer <= 0) { race.stage = Race::Running; race.timer = 0; if (audioOk) audio.playUI(Sfx::Chime, 1.f, 1.6f); }
        return;
    }
    const float lastClock = race.timer;
    race.timer = race.clock;
    if (tracing() && (int)(race.clock / 5.f) != (int)(lastClock / 5.f)) {
        std::string t; char b[96];
        for (auto& r : race.cars) { snprintf(b, sizeof b, " %s:%.0f@%.0f%s", r.name.c_str(), r.s - race.startS, r.car ? r.car->speed() * 2.237f : 0.f, r.out ? "x" : ""); t += b; }
        LOGI("RACE t=%.0f%s", race.clock, t.c_str());
    }
    race.place = racePlace(me);
    if (race.stage == Race::Over) { // finished: a moment to watch the others come in
        race.left += dt;
        if (race.left > 6.f || current != me.car) endRace(nullptr);
        return;
    }
    if (me.finish >= 0) {
        RaceEvent& e = raceEvents[race.event];
        const int place = racePlace(me), pay = place == 1 ? ev.prize : place == 2 ? ev.prize / 2 : place == 3 ? ev.prize / 4 : 0;
        const bool record = e.best <= 0 || me.finish < e.best;
        if (record) e.best = me.finish;
        e.place = e.place ? std::min(e.place, place) : place;
        money += pay;
        bannerPassed = place <= 3; bannerTimer = 5.f; bannerTitle = place == 1 ? "YOU WIN" : std::string(ordinal(place)) + " PLACE";
        bannerSub = clockText(me.finish) + (record ? "  best time" : "") + (pay ? "   +$" + std::to_string(pay) : "");
        if (audioOk) audio.playUI(Sfx::Cash);
        race.stage = Race::Over; race.left = 0;
        LOGI("race finished: %s, %s, $%d", ordinal(place), clockText(me.finish).c_str(), pay);
        missionsPassed += opts.bot; // lets the test bot stop
        saveProgress();
        return;
    }
    // left behind, lost or stood still
    if (current != me.car) { race.left += dt; if (race.left > 10.f) { endRace("You left the race"); return; } } else race.left = 0;
    double won = -1; for (auto& r : race.cars) if (r.finish >= 0 && (won < 0 || r.finish < won)) won = r.finish;
    if (won >= 0 && race.clock - won > 60.f) { endRace("Too far behind"); return; }
    vec3 mv = me.car->velocity(); vec2 way = race.line.dir(race.line.centre, me.s);
    race.wrong = glm::dot(vec2(mv.x, mv.z), way) < -4.f ? race.wrong + dt : 0.f;
    race.lost = me.off > 32.f ? race.lost + dt : 0.f;
    if (current == me.car && (race.lost > 7.f || race.wrong > 7.f)) { placeRacer(me, me.s, 0.f); race.wrong = 0; showToast("Back on the course", 2.f); }
}

// The way ahead, for the maps and the turn panel.
void Game::raceNav() {
    const RaceLine& L = race.line; const float s = race.cars[0].s;
    nav.path.clear(); nav.at = 0; nav.here = L.at(L.centre, s); nav.path.push_back(nav.here);
    const float end = race.startS + race.total; const int legs = (int)L.knotAt.size();
    int lap = L.loop ? (int)std::floor(s / L.length) : 0;
    for (int i = 0; i < legs * (L.loop ? 2 : 1); i++) {
        float at = L.knotAt[i % legs] + (float)(lap + i / legs) * (L.loop ? L.length : 0.f);
        if (at <= s + 1.f) continue;
        if (at >= end || at > s + 1400.f) break;
        nav.path.push_back(L.knots[i % legs]);
    }
    nav.path.push_back(L.at(L.centre, std::min(end, s + 1400.f)));
    findTurns();
}

void Game::renderRaces() {
    auto post = [&](vec3 p, vec3 col, float h, float w) {
        mat4 m = glm::translate(mat4(1.f), p + vec3(0, h, 0)) * glm::scale(mat4(1.f), vec3(w, h, w));
        InstanceData i = makeInstance(m, cam.pos); i.color = vec4(col, 1); i.params.x = 4.f;
        renderer->draw(cube, i, false);
    };
    if (!racing()) {
        if (mission.active || wantedStars > 0) return;
        for (auto& e : raceEvents) {
            float d = glm::length(e.pos - vec3(cam.pos));
            if (d > 500.f || e.widths.empty()) continue;
            for (int i = 0; i < 20; i++) {
                float a = i * PI / 10.f - (float)gameTime * 0.5f;
                mat4 m = glm::translate(mat4(1.f), e.pos + vec3(std::sin(a) * 3.2f, 0.08f, std::cos(a) * 3.2f)) * glm::rotate(mat4(1.f), a, vec3(0, 1, 0)) * glm::scale(mat4(1.f), vec3(i % 2 ? 0.42f : 0.2f, 0.05f, 0.14f));
                InstanceData q = makeInstance(m, cam.pos); q.color = vec4(BLUE, 1); q.params.x = 4.f; renderer->draw(cube, q, false);
            }
            post(e.pos, BLUE, 14.f, 0.12f + d * 0.0012f);
        }
        return;
    }
    const RaceLine& L = race.line; const float s = race.cars[0].s, end = race.startS + race.total;
    // a row of arrows across the far side of every corner ahead: seen from well back, so there is time to brake for it
    const int kn = (int)L.knots.size();
    for (int k = 0; k < kn && k < (int)L.knotAt.size() && race.cars[0].car; k++) {
        if (!L.loop && (k == 0 || k == kn - 1)) continue;
        float ahead = L.knotAt[k] - s;
        if (L.loop) { ahead = std::fmod(ahead, L.length); if (ahead < -12.f) ahead += L.length; }
        if (ahead < -4.f || ahead > 260.f || s + ahead > end) continue;
        const vec2 at = L.knots[k], in = glm::normalize(at - L.knots[(k + kn - 1) % kn]), out = glm::normalize(L.knots[(k + 1) % kn] - at), rt(-in.y, in.x);
        if (glm::dot(in, out) > 0.88f) continue; // under 28 degrees: no more than a kink
        const float side = glm::dot(out, rt) > 0 ? 1.f : -1.f, w = L.half[L.wrap((int)((L.knotAt[k] + 18.f) / L.step))];
        const vec2 mid = at + in * (w + 3.f);
        RayHit h = physics.castRay(vec3(at.x, race.cars[0].car->position().y + 14.f, at.y), vec3(0, -1, 0), 60.f, true);
        const float y = (h.hit && std::fabs(h.point.y - race.cars[0].car->position().y) < 13.f ? h.point.y : race.cars[0].car->position().y);
        const float big = 1.25f + saturate((ahead - 25.f) / 150.f) * 1.35f; // larger the farther off, or they are lost in the street
        const mat4 board = glm::translate(mat4(1.f), vec3(mid.x, y + 1.6f + big * 1.15f, mid.y)) * glm::rotate(mat4(1.f), std::atan2(in.x, in.y), vec3(0, 1, 0)) * glm::scale(mat4(1.f), vec3(big)); // +z on, -x right
        for (int i = 0; i < 6; i++) {
            const float x = (i - 2.5f) * 2.5f, wave = 0.5f + 0.5f * std::sin((float)gameTime * 7.f - i * 1.1f); // runs the way to go
            for (float half : {-1.f, 1.f}) {
                mat4 m = board * glm::translate(mat4(1.f), vec3(-side * x, half * 0.52f, 0)) * glm::rotate(mat4(1.f), -side * half * 0.85f, vec3(0, 0, 1)) * glm::scale(mat4(1.f), vec3(0.42f, 1.70f, 0.10f));
                InstanceData q = makeInstance(m, cam.pos); q.color = vec4(1.f, 0.30f, 0.03f, 1); q.params.x = 1.3f + 1.6f * wave; renderer->draw(cube, q, false);
            }
        }
    }
    // a pair of lights either side of the road at every gate ahead, and at the line
    float y0 = race.cars[0].car ? race.cars[0].car->position().y : 0.f;
    int shown = 0;
    for (float g = race.startS + std::ceil(std::max(0.f, s - race.startS + 3.f) / GATE) * GATE; shown < 3; g += GATE, shown++) {
        const bool last = g >= end; float at = std::min(g, end);
        if (at - s > 420.f) break;
        vec2 c = L.at(L.centre, at), d = L.dir(L.centre, at), n(-d.y, d.x); float w = L.half[L.wrap((int)(at / L.step))] + 1.4f;
        for (float side : {-1.f, 1.f}) {
            vec2 q = c + n * (side * w);
            RayHit h = physics.castRay(vec3(q.x, y0 + 14.f, q.y), vec3(0, -1, 0), 60.f, true);
            float y = h.hit && std::fabs(h.point.y - y0) < 13.f ? h.point.y : y0;
            post(vec3(q.x, y, q.y), last ? vec3(1.f, 0.85f, 0.2f) : BLUE, last ? 3.4f : 2.6f, 0.16f + (at - s) * 0.0008f);
            if (last && side > 0) { // a bar across the road, from one post to the other
                mat4 m = glm::translate(mat4(1.f), vec3(c.x, y + 6.6f, c.y)) * glm::rotate(mat4(1.f), std::atan2(d.x, d.y), vec3(0, 1, 0)) * glm::scale(mat4(1.f), vec3(w, 0.35f, 0.12f));
                InstanceData i = makeInstance(m, cam.pos); i.color = vec4(1.f, 0.85f, 0.2f, 1); i.params.x = 3.f; renderer->draw(cube, i, false);
            }
        }
        if (last) break;
    }
}

void Game::drawRaceHud(float W, float H, float s) {
    const bool touch = input->lastDevice == InputDevice::Touch;
    char b[128];
    if (!racing()) {
        if (raceNear < 0) return;
        const RaceEvent& e = raceEvents[raceNear];
        float len = 0; for (size_t i = 0; i < e.widths.size(); i++) len += glm::length(e.knots[(i + 1) % e.knots.size()] - e.knots[i]);
        const float bw = 560 * s, x = W * 0.5f - bw * 0.5f, y = H * 0.56f;
        ui::rect(x, y, bw, 124 * s, vec4(0, 0, 0, 0.62f));
        ui::rect(x, y, bw, 4 * s, vec4(BLUE, 1));
        ui::text(W * 0.5f, y + 16 * s, e.name.c_str(), 30 * s, vec4(1, 1, 1, 1), 1);
        if (e.loop) snprintf(b, sizeof b, "%d laps, %.1f mi    First prize $%d", e.laps, len * e.laps / 1609.f, e.prize); else snprintf(b, sizeof b, "Sprint, %.1f mi    First prize $%d", len / 1609.f, e.prize);
        ui::text(W * 0.5f, y + 56 * s, b, 18 * s, vec4(0.8f, 0.92f, 1, 1), 1);
        std::string t = raceHold > 0 ? "Hold still to race" : "Stop here to race";
        if (e.place) t += "    Your best: " + std::string(ordinal(e.place)) + ", " + clockText(e.best);
        ui::text(W * 0.5f, y + 88 * s, t.c_str(), 18 * s, vec4(1, 0.85f, 0.35f, 1), 1);
        ui::rect(x, y + 120 * s, bw * saturate(raceHold / 1.8f), 4 * s, vec4(1, 0.85f, 0.35f, 1));
        return;
    }
    if (race.stage == Race::Countdown) {
        int n = (int)std::ceil(race.timer);
        if (n <= 3 && n >= 1) { snprintf(b, sizeof b, "%d", n); ui::text(W * 0.5f, H * 0.30f, b, 130 * s, vec4(1, 0.85f, 0.35f, 1), 1); }
    } else if (race.stage == Race::Running && race.clock < 1.2f) ui::text(W * 0.5f, H * 0.30f, "GO", 130 * s, vec4(0.4f, 1.f, 0.55f, saturate((1.2f - race.clock) * 3.f)), 1);
    // place, lap, time and the gap to the car in front, or to the one behind when leading
    const Racer& me = race.cars[0];
    const int place = race.stage == Race::Countdown ? (int)race.cars.size() : race.place;
    const float x = 40 * s, y = touch ? 150 * s : g_settings.perfOverlay > 1 ? 200 * s : 60 * s;
    ui::text(x, y, ordinal(place), 58 * s, place <= 3 ? vec4(1, 0.85f, 0.35f, 1) : vec4(1, 1, 1, 1));
    snprintf(b, sizeof b, "of %d", (int)race.cars.size());
    ui::text(x + ui::textWidth(ordinal(place), 58 * s) + 12 * s, y + 30 * s, b, 22 * s, vec4(0.85f, 0.9f, 1, 0.9f));
    float done = std::max(0.f, me.s - race.startS);
    if (race.laps > 1) snprintf(b, sizeof b, "Lap %d of %d", std::min(race.laps, 1 + (int)(done / race.line.length)), race.laps); else snprintf(b, sizeof b, "%d%%", (int)(100.f * saturate(done / race.total)));
    ui::text(x, y + 72 * s, b, 24 * s, vec4(1, 1, 1, 0.95f));
    ui::text(x, y + 104 * s, clockText(me.finish >= 0 ? me.finish : race.clock).c_str(), 24 * s, vec4(1, 1, 1, 0.95f));
    const Racer* o = nullptr; const bool lead = place == 1;
    for (auto& r : race.cars) if (!r.me && !r.out && r.finish < 0 && (lead ? r.s < me.s && (!o || r.s > o->s) : r.s > me.s && (!o || r.s < o->s))) o = &r;
    if (o && race.stage == Race::Running && me.car) {
        double gap = 0;
        if (me.splits.gap(o->splits, gap))
            snprintf(b, sizeof b, "%s  split %+.2f s", o->name.c_str(), gap);
        else
            snprintf(b, sizeof b, "%s  %.0f m", o->name.c_str(), std::fabs(o->s - me.s));
        ui::text(x, y + 136 * s, b, 20 * s, vec4(BLUE, 0.95f));
    }
    if (race.stage == Race::Running) {
        const char* t = current != me.car ? "Get back in your car" : race.lost > 0.6f ? "Get back on the course" : race.wrong > 0.8f ? "Wrong way" : nullptr;
        if (t) ui::text(W * 0.5f, H * 0.36f, t, 40 * s, vec4(1, 0.35f, 0.25f, 1), 1);
    }
}
