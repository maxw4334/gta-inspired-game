#include "game/traffic.h"
#include "game/vehicle.h"

static float laneOffset(const RoadEdge& e) { return std::max(2.6f, e.width * 0.25f); }

static float nodeTrim(const RoadNode& n) {
    if (n.bridge || n.degree < 3) return 0.f;
    return n.size * 0.5f + 1.f;
}

TrafficLane TrafficSystem::lane(int ei, int from) const {
    const RoadEdge& e = world->edges[ei];
    int to = e.a == from ? e.b : e.a;
    const RoadNode& A = world->nodes[from];
    const RoadNode& B = world->nodes[to];
    vec2 d = B.pos - A.pos;
    float len = std::max(glm::length(d), 0.01f);
    d /= len;
    vec2 right(-d.y, d.x);
    float off = laneOffset(e);
    float ta = std::min(nodeTrim(A), len * 0.4f), tb = std::min(nodeTrim(B), len * 0.4f);
    TrafficLane l;
    l.a = A.pos + d * ta + right * off;
    l.b = B.pos - d * tb + right * off;
    l.y0 = lerpf(A.y, B.y, ta / len);
    l.y1 = lerpf(A.y, B.y, 1.f - tb / len);
    return l;
}

float TrafficSystem::roadSpeed(const RoadEdge& e) const {
    switch (e.type) {
    case RoadType::Street: return 11.f;
    case RoadType::Avenue: return e.boulevard ? 16.f : 14.f;
    case RoadType::Highway: return 21.f;
    case RoadType::Dirt: return 8.f;
    }
    return 11.f;
}

int TrafficSystem::chooseNext(int ei, int node, Rng& rng) const {
    const RoadEdge& cur = world->edges[ei];
    int from = cur.a == node ? cur.b : cur.a;
    vec2 din = glm::normalize(world->nodes[node].pos - world->nodes[from].pos);
    std::vector<std::pair<int, float>> cands;
    float total = 0;
    for (int e : world->nodeEdges[node]) {
        if (e == ei) continue;
        const RoadEdge& E = world->edges[e];
        if (E.type == RoadType::Dirt && cur.type != RoadType::Dirt) continue;
        int other = E.a == node ? E.b : E.a;
        vec2 dout = world->nodes[other].pos - world->nodes[node].pos;
        if (glm::length(dout) < 0.1f) continue;
        float c = glm::dot(din, glm::normalize(dout));
        if (c < -0.5f) continue; // no sharp hairpins
        float wgt = c > 0.7f ? 2.2f : 1.f;
        cands.push_back({e, wgt});
        total += wgt;
    }
    if (cands.empty()) return ei; // dead end: turn around
    float r = rng.f() * total;
    for (auto& [e, wgt] : cands) { r -= wgt; if (r <= 0) return e; }
    return cands.back().first;
}

bool TrafficSystem::pickSpawn(vec3 p, vec3 camPos, vec3 camFwd, float rMin, float rMax, Rng& rng, vec3& pos, float& yaw, DriverAI& ai) const {
    if (world->edges.empty()) return false;
    for (int tries = 0; tries < 60; tries++) {
        int ei = (int)(rng.next() % world->edges.size());
        const RoadEdge& e = world->edges[ei];
        if (e.type == RoadType::Dirt) continue;
        int from = rng.chance(0.5f) ? e.a : e.b;
        TrafficLane l = lane(ei, from);
        float len = glm::length(l.b - l.a);
        if (len < 25.f) continue;
        float t = rng.range(0.25f, 0.75f);
        vec2 q = glm::mix(l.a, l.b, t);
        vec3 cand(q.x, lerpf(l.y0, l.y1, t), q.y);
        float d = glm::length(vec2(cand.x - p.x, cand.z - p.z));
        if (d < rMin || d > rMax) continue;
        vec3 rel = cand - camPos;
        float rd = glm::length(rel);
        if (rd < 130.f && glm::dot(rel / rd, camFwd) > 0.35f) continue;
        vec2 dir = glm::normalize(l.b - l.a);
        pos = cand;
        yaw = std::atan2(dir.x, dir.y);
        ai = DriverAI{};
        ai.edge = ei; ai.from = from; ai.to = e.a == from ? e.b : e.a;
        ai.cruise = rng.range(0.82f, 1.08f);
        return true;
    }
    return false;
}

void TrafficSystem::join(const Vehicle& v, DriverAI& ai) const {
    vec3 p = v.position(), f = v.forward();
    float best = 1e9f;
    ai = DriverAI{};
    ai.cruise = 0.85f;
    for (size_t i = 0; i < world->edges.size(); i++)
        for (int from : {world->edges[i].a, world->edges[i].b}) {
            TrafficLane l = lane((int)i, from);
            vec2 ab = l.b - l.a, q(p.x, p.z);
            float len = glm::length(ab);
            if (len < 1.f) continue;
            float t = clampf(glm::dot(q - l.a, ab) / (len * len), 0.f, 1.f);
            float d = glm::length(l.a + ab * t - q) + (1.f - glm::dot(ab / len, vec2(f.x, f.z))) * 12.f;
            if (d < best) { best = d; ai.edge = (int)i; ai.from = from; ai.to = world->edges[i].a == from ? world->edges[i].b : world->edges[i].a; }
        }
}

void TrafficSystem::drive(DriverAI& ai, Vehicle& v, const std::vector<TrafficBody>& bodies, float dt, Rng& rng,
                          float& throttle, float& brake, float& steer) const {
    throttle = 0; brake = 0; steer = 0;
    if (!ai.enabled || ai.edge < 0) { brake = 1; return; }
    vec3 p = v.position();
    vec2 p2(p.x, p.z);
    TrafficLane L, N;
    vec2 d, dn; float len = 1, s = 0;
    for (int guard = 0; guard < 3; guard++) {
        if (ai.nextEdge < 0) {
            ai.nextEdge = chooseNext(ai.edge, ai.to, rng);
            const RoadEdge& ne = world->edges[ai.nextEdge];
            ai.nextTo = ne.a == ai.to ? ne.b : ne.a;
        }
        L = lane(ai.edge, ai.from);
        N = lane(ai.nextEdge, ai.to);
        d = L.b - L.a;
        len = std::max(glm::length(d), 0.01f);
        dn = d / len;
        s = glm::dot(p2 - L.a, dn);
        if (s < len - 0.5f) break;
        // passed the end of this lane: move on to the next road
        ai.from = ai.to; ai.edge = ai.nextEdge; ai.to = ai.nextTo; ai.nextEdge = -1;
        ai.wait = 0;
    }
    float spd = v.speed();
    float fwdSpd = v.forwardSpeed();
    // a siren closing in from behind: ease over to the curb and let it through
    bool yield = false;
    for (auto& sb : sirens) {
        if (sb.id == &v) continue;
        vec2 rel(sb.pos.x - p.x, sb.pos.z - p.z);
        float behind = -glm::dot(rel, dn);
        if (behind < 2.f || behind > 40.f || std::fabs(rel.x * dn.y - rel.y * dn.x) > 8.f) continue;
        yield = true; break; // anything chasing with its siren on: pull over, whatever the speeds
    }
    // pure pursuit along [lane] -> [connector] -> [next lane]
    float look = 5.5f + 0.45f * spd;
    float want = std::max(s, 0.f) + look;
    vec2 target;
    float conn = glm::length(N.a - L.b), nlen = glm::length(N.b - N.a);
    if (want <= len) target = L.a + dn * want;
    else if (want <= len + conn) target = conn > 0.01f ? L.b + (N.a - L.b) * ((want - len) / conn) : L.b;
    else target = N.a + (N.b - N.a) * std::min(1.f, (want - len - conn) / std::max(nlen, 0.01f));
    if (ai.pass > 0) { // pulling out round something parked in the lane
        ai.pass -= dt;
        if (want <= len) target -= vec2(-dn.y, dn.x) * 3.3f;
    }
    if (yield && want <= len) target += vec2(-dn.y, dn.x) * 1.5f;
    vec3 f3 = v.forward();
    vec2 fwd = glm::normalize(vec2(f3.x, f3.z));
    vec2 right(-fwd.y, fwd.x);
    vec2 tr = target - p2;
    float ang = std::atan2(glm::dot(tr, right), std::max(glm::dot(tr, fwd), 0.1f));
    // Wheel angle for an arc through the target, never asking for more than about 0.6 g: drivers don't corner at the car's limit.
    float dist = std::max(glm::length(tr), 2.f), vf = std::max(std::fabs(v.forwardSpeed()), 1.f);
    float wheel = std::atan(2.f * v.def.wheelbase * std::sin(clampf(ang, -1.5f, 1.5f)) / dist) * 1.15f;
    float calm = std::atan(v.def.wheelbase * 6.f * v.gripScale / (vf * vf)) + 0.02f;
    steer = v.steerFor(clampf(wheel, -calm, calm));

    // ---- speed
    const RoadEdge& E = world->edges[ai.edge];
    float limit = roadSpeed(E) * ai.cruise;
    float toEnd = len - s;
    vec2 ndir = nlen > 0.01f ? (N.b - N.a) / nlen : dn;
    float turnCos = glm::dot(dn, ndir);
    if (turnCos < 0.8f) limit = std::min(limit, lerpf(4.5f, 7.5f, saturate(turnCos + 0.5f)) + std::max(0.f, toEnd - 8.f) * 0.45f);
    // keep the lane: slow down when far off line or pointing the wrong way
    limit = std::min(limit, std::max(3.f, 14.f - std::fabs(ang) * 18.f));

    // obstacles ahead (along the car's heading and toward the pursuit target)
    vec2 tdir = glm::length(tr) > 0.1f ? glm::normalize(tr) : fwd;
    float halfLen = v.def.size.z * 0.5f;
    bool parkedAhead = false;
    float patience = 3.f + (float)((size_t)&v / 64 % 7) * 0.7f; // not everyone goes at once
    for (auto& b : bodies) {
        if (b.id == &v) continue;
        vec2 rel(b.pos.x - p.x, b.pos.z - p.z);
        if (std::fabs(b.pos.y - p.y) > 4.f) continue;
        if (b.dir == vec2(0) && glm::length(vec2(b.vel.x, b.vel.z)) > 0.4f) {
            // someone on foot heading for our lane: where will they be in a second or so?
            for (float t : {0.7f, 1.4f}) {
                vec2 r = rel + vec2(b.vel.x, b.vel.z) * t;
                float ah = glm::dot(r, fwd), lt = std::fabs(r.x * fwd.y - r.y * fwd.x);
                if (ah > 0 && ah < 26.f && lt < 1.6f) limit = std::min(limit, std::max(0.f, (ah - halfLen - 2.5f) * 0.6f));
            }
        }
        for (vec2 dir : {fwd, tdir}) {
            float ahead = glm::dot(rel, dir);
            if (ahead < 0 || ahead > 32.f) continue;
            float lat = std::fabs(rel.x * dir.y - rel.y * dir.x);
            // how far it reaches along and across our way, from the way it points
            float along = b.radius, across = b.radius;
            if (b.dir != vec2(0)) {
                float c = std::fabs(glm::dot(b.dir, dir)), sn = std::sqrt(std::max(0.f, 1.f - c * c));
                along = c * b.radius + sn * b.halfW; across = sn * b.radius + c * b.halfW;
            }
            if (lat > 1.25f + across) continue;
            float gap = ahead - halfLen - along;
            bool sameWay = b.dir != vec2(0) && glm::dot(b.dir, dn) > 0.7f;
            // two cars waiting on each other in a junction: after a few seconds one of them noses through
            if (ai.blocked > patience && b.dir != vec2(0) && !sameWay && !b.parked) { if (gap < 0.6f) limit = std::min(limit, 0.f); else limit = std::min(limit, 2.5f); continue; }
            if (b.parked && ai.pass > 0) { if (gap > 0.8f || lat > 1.0f + across) { limit = std::min(limit, 3.5f); continue; } }
            if (b.parked && gap < 9.f) { // parked in the lane: stop a little short, then go round if the other side is clear
                parkedAhead = true;
                limit = std::min(limit, std::max(0.f, (gap - 5.f) * 0.7f));
                continue;
            }
            float theirs = std::max(0.f, glm::dot(vec2(b.vel.x, b.vel.z), dir));
            limit = std::min(limit, std::max(0.f, (gap - 3.f) * 0.7f + theirs * 0.8f));
            if (gap < 3.f) limit = 0;
        }
    }
    // give way: don't enter an intersection another car is crossing
    const RoadNode& nodeTo = world->nodes[ai.to];
    float nd = glm::length(nodeTo.pos - p2);
    if (!ai.panic && nodeTo.degree >= 3 && !nodeTo.bridge && nd > nodeTo.size * 0.6f && toEnd < 9.f) {
        bool busy = false;
        for (auto& b : bodies) {
            if (b.id == &v || glm::length(vec2(b.vel.x, b.vel.z)) < 1.f) continue;
            if (glm::length(vec2(b.pos.x, b.pos.z) - nodeTo.pos) < nodeTo.size * 0.6f) { busy = true; break; }
        }
        if (busy && ai.wait < 4.f) { limit = 0; ai.wait += dt; }
    }
    if (limit < 0.5f && spd < 0.6f) ai.blocked += dt; else if (spd > 1.5f) ai.blocked = std::max(0.f, ai.blocked - dt * 1.5f);
    if (parkedAhead && ai.pass <= 0 && ai.blocked > 1.5f && toEnd > 12.f) {
        vec2 left(dn.y, -dn.x);
        bool clear = true;
        for (auto& b : bodies) {
            if (b.id == &v || b.parked || glm::length(vec2(b.vel.x, b.vel.z)) < 0.5f) continue;
            vec2 rel(b.pos.x - p.x, b.pos.z - p.z);
            float ah = glm::dot(rel, dn), lt = glm::dot(rel, left);
            if (ah > -8.f && ah < 32.f && lt > 1.5f && lt < 6.5f) { clear = false; break; }
        }
        if (clear) ai.pass = 5.f;
    }
    if (yield && !ai.panic) limit = std::min(limit, 3.f);
    if (ai.panic) {
        limit = std::max(limit, roadSpeed(E) * 1.3f); // hurry, but still drive
        ai.panicTimer -= dt;
        if (ai.panicTimer <= 0) ai.panic = false;
    }

    if (ai.hold > 0) { ai.hold -= dt; limit = 0; }
    float err = limit - fwdSpd;
    if (err > 0) throttle = clampf(err * 0.35f, 0.f, ai.panic ? 0.9f : 0.8f);
    else brake = clampf(-err * 0.45f, 0.f, 1.f);
    if (limit < 0.3f && fwdSpd < 1.f) { throttle = 0; brake = 1; }

    // stuck (wedged against something): give up after a while and become a parked car
    if (spd < 0.6f && limit > 3.f) ai.stuck += dt; else ai.stuck = std::max(0.f, ai.stuck - dt);
    if (ai.stuck > 10.f) ai.enabled = false;
}

int TrafficSystem::turnSignal(const DriverAI& ai, vec2 at) const {
    if (ai.pass > 0) return 1; // pulling out round something
    if (ai.from < 0 || ai.to < 0 || ai.nextTo < 0 || ai.nextEdge < 0) return 0;
    vec2 a = world->nodes[ai.from].pos, b = world->nodes[ai.to].pos, c = world->nodes[ai.nextTo].pos;
    if (glm::length(b - at) > 42.f || glm::length(b - a) < 0.1f || glm::length(c - b) < 0.1f) return 0;
    vec2 u = glm::normalize(b - a), v = glm::normalize(c - b);
    float turn = u.y * v.x - u.x * v.y; // + left (left is +x when facing +z)
    return turn > 0.45f ? 1 : turn < -0.45f ? -1 : 0;
}
