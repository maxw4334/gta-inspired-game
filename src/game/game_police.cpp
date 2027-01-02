// Police and the wanted level.
//
// Crimes that someone sees raise "heat"; heat sets the star level (1-5). Police cars are sent in from out of view,
// route over the road graph toward where the player was last seen, chase directly when close, and drop their
// officers, who run in and shoot (from 3 stars, or whenever the player is armed and shooting) or try to cuff the
// player at 1-2 stars. Breaking line of sight with every officer for long enough loses the cops, as does a
// Fresh Coat they didn't see you enter.
#include "game/police_spawn.h"
#include "game/game.h"
#include "builder/streets.h"
#include "game/dispatch.h"
#include "game/district_life.h"
#include "game/pace.h"
#include "game/injury_ai.h"
#include "game/stop_rules.h"
#include "game/police_search.h"
#include "render/ui.h"
#include <algorithm>
#include <queue>
#include <cmath>
#include <cstdio>

namespace {
const float STAR_HEAT[6] = {0, 1, 120, 300, 600, 1000};
float searchLimit(int stars, bool spotted) {
    return police_spawn::searchSeconds(stars, spotted);
}
}

// ------------------------------------------------------------------ helpers
builder::StreetIndex& Game::streetIndex(){
    if(!streetNames){
        streetNames=std::make_shared<builder::StreetIndex>();
        std::string data;
        try{
            if(!loadGameFile("data/streets.json",data))throw std::runtime_error("missing data/streets.json");
            streetNames->load(nlohmann::json::parse(data));
        }catch(const std::exception& e){LOGE("Street index: %s",e.what());}
    }
    return *streetNames;
}
int Game::roadAt(vec3 p) const { // the road he is on, or the nearest one
    int best = -1; float bd = 40.f; const auto& w = world.data; const vec2 q(p.x, p.z);
    for (size_t i = 0; i < w.edges.size(); i++) { const auto& e = w.edges[i]; if (e.type == RoadType::Dirt) continue; const vec2 a = w.nodes[e.a].pos, d = w.nodes[e.b].pos - a; const float t = clampf(glm::dot(q - a, d) / std::max(glm::dot(d, d), 1.f), 0.f, 1.f), y = lerpf(w.nodes[e.a].y, w.nodes[e.b].y, t), off = glm::length(a + d * t - q) + 2.f * std::max(0.f, std::fabs(y - p.y) - 3.f); if (off < bd) { bd = off; best = (int)i; } }
    return best;
}
bool Game::fastRoad(int i) const { if (i < 0 || i >= (int)world.data.edges.size()) return false; const auto& e = world.data.edges[i]; return e.type == RoadType::Highway || e.rural || e.bridge || (e.tier > 0 && e.tier <= 2); }
float Game::searchFor(int stars, bool spotted) const { return searchLimit(stars, spotted) + (stars == 2 && spotted && fastRoad(lastSeenEdge) ? 10.f : 0.f); } // the open country is big, and two cars take a while to get round it
std::string Game::dispatchStreet(vec3 at){
    auto s=streetIndex().nearest({at.x,at.y,at.z});
    return s?s->id:"";
}
int Game::dispatchGround(vec3 at){ // whose it is: by district, but the airport's roads are the airport's to their last metre, also where they come ashore in Neon Beach
    return dispatchStreet(at).rfind("psia",0)==0?int(District::Port):int(world.data.districtAt(at.x,at.z));
}
const dispatch::Call* Game::beginDispatch(){
    return policeRadio.begin([&]{
        if(!wantedStars)return false;
        vec3 pp=playerTargetPos(),chest=pp+vec3(0,current?.8f:1.2f,0);
        for(auto& c:peds.peds){
            if(!c.cop||!c.alive())continue;
            bool down=c.state==Ped::Down;
            if(glm::length(c.pos-pp)<(down?14.f:dispatch::foot)&&
               lineOfSight(c.pos+vec3(0,down?.5f:1.6f-.6f*c.pose.crouch,0),chest))return true;
        }
        for(auto& u:units)
            if(u.car&&u.inCar>0&&glm::length(u.car->position()-pp)<dispatch::cruiser&&
               lineOfSight(u.car->position()+vec3(0,1.3f,0),chest))return true;
        return false;
    });
}

bool Game::lineOfSight(vec3 a, vec3 b) {
    vec3 d = b - a;
    float len = glm::length(d);
    if (len < 0.5f) return true;
    RayHit h = physics.castRay(a, d / len, len, true);
    return !h.hit || h.fraction * len > len - 0.6f;
}

bool Game::coverSight(vec3 a, vec3 b) {
    vec3 d = b - a;
    float len = glm::length(d);
    if (len < 0.5f) return true;
    RayHit h = physics.castRay(a, d / len, len, false, player.innerBody());
    return !h.hit || h.fraction * len > len - (current ? 2.5f : 0.6f);
}

// Cover for an officer in a gunfight: behind a parked car (crouch, stand up to fire over it) or at a building
// corner (crouch, step out to fire). A spot counts if the player can't see a crouched officer there but the officer
// can see the player from where he'll shoot. Prefers spots 10-20 m from the player, close to the officer, not
// already taken, and - when leapfrogging - nearer the player than he is now.
bool Game::findCover(Ped& c, vec3 pp) {
    struct Cand { vec2 q; float score; };
    static std::vector<Cand> cands;
    cands.clear(); c.atDoor = false;
    vec2 p2(pp.x, pp.z), c2(c.pos.x, c.pos.z);
    float curDp = glm::length(c2 - p2);
    const bool hot = !c.gang && shotAgo < 5.f; // being shot at: whatever is nearest him, and no closer to the gun
    bool advance = c.coverCycles > 0 && !hot;
    const float reachOut = c.gang ? 34.f : std::max(34.f, std::min(curDp + 6.f, 58.f));
    auto add = [&](vec2 q) {
        float dp = glm::length(q - p2), dc = glm::length(q - c2);
        if (dp < (c.gang ? 5.5f : 8.f) || dp > reachOut || dc > (hot ? 18.f : 30.f)) return;
        if (hot && dp < curDp - 7.f) return;
        if (advance && dp > curDp - 2.f) return;
        // don't run past the player to get there
        vec2 seg = q - c2;
        float t = glm::dot(p2 - c2, seg) / std::max(glm::dot(seg, seg), 1e-3f);
        if (glm::length(c2 + seg * clampf(t, 0.f, 1.f) - p2) < 5.f) return;
        float score = c.gang ? dc + std::fabs(dp - 15.f) * 0.6f + dp * 0.2f
                             : dc * (hot ? 2.2f : 1.2f) + std::max(0.f, 11.f - dp) * 1.5f + (hot ? std::max(0.f, curDp - dp) * 1.6f : std::fabs(dp - 18.f) * 0.4f);
        if (c.flank) { // round to one side, rather than straight at them
            const vec2 now = (c2 - p2) / std::max(curDp, 0.1f), then = (q - p2) / dp;
            const float turn = std::atan2(now.x * then.y - now.y * then.x, glm::dot(now, then)) * c.flank;
            score -= 14.f * clampf(turn, -0.3f, 1.2f);
        }
        for (auto& o : peds.peds)
            if ((o.cop || o.gang) && &o != &c && o.alive()) {
                float od = glm::length((o.tactic != TacNone ? vec2(o.cover.x, o.cover.z) : vec2(o.pos.x, o.pos.z)) - q);
                if (od < 1.3f) return; // taken
                if (od < 3.f) score += 25.f;
            }
        cands.push_back({q, score});
    };
    auto behind = [&](vec3 center, quat rot, vec3 h) {
        vec3 away = center - pp; away.y = 0;
        if (glm::length(away) < 0.1f) return;
        away = glm::normalize(away);
        vec3 ax = rot * vec3(1, 0, 0), az = rot * vec3(0, 0, 1);
        float ext = std::fabs(glm::dot(ax, away)) * h.x + std::fabs(glm::dot(az, away)) * h.z;
        vec3 q = center + away * (ext + 0.75f), side(-away.z, 0, away.x);
        add(vec2(q.x, q.z));
        if (std::max(h.x, h.z) > 1.8f)
            for (float sgn : {-1.f, 1.f}) { vec3 q2 = q + side * sgn * 1.5f; add(vec2(q2.x, q2.z)); }
    };
    for (auto& e : vehicles) {
        Vehicle* v = e.v.get();
        if (v == current || v->speed() > 1.5f || v->burnTimer >= 0) continue;
        if (glm::length(v->position() - c.pos) > 32.f) continue;
        behind(v->position(), v->rotation(), v->def.size * 0.5f);
    }
    const ChunkData* seen[5] = {};
    int nSeen = 0;
    for (vec2 o : {vec2(0), vec2(35, 35), vec2(-35, 35), vec2(35, -35), vec2(-35, -35)}) {
        vec2 q = c2 + o;
        if (std::fabs(q.x) >= WORLD_HALF || std::fabs(q.y) >= WORLD_HALF) continue;
        const ChunkData* ch = &world.data.chunkAt(q.x, q.y);
        bool dup = false;
        for (int i = 0; i < nSeen; i++) dup |= seen[i] == ch;
        if (dup) continue;
        seen[nSeen++] = ch;
        for (const CollisionBox& b : ch->boxes) {
            if (b.center.y + b.half.y < c.pos.y + 1.1f || b.center.y - b.half.y > c.pos.y + 0.6f) continue;
            float reach = std::max(b.half.x, b.half.z);
            if (glm::length(vec2(b.center.x, b.center.z) - c2) > 40.f + reach) continue;
            if (reach < 4.f) { behind(b.center, b.rot, b.half); continue; }
            vec3 ax = b.rot * vec3(1, 0, 0), az = b.rot * vec3(0, 0, 1);
            for (float sx : {-1.f, 1.f})
                for (float sz : {-1.f, 1.f}) {
                    vec3 q = b.center + ax * (sx * (b.half.x + 0.6f)) + az * (sz * (b.half.z + 0.6f));
                    add(vec2(q.x, q.z));
                }
        }
    }
    if (hot) { // his own car door stands open: down behind that, if it is between them and nobody has it
        const CollisionBox* best = nullptr; float bd = 4.5f; vec3 spot(0);
        for (auto& b : openDoors) {
            vec3 out = b.rot * vec3(1, 0, 0); out.y = 0; out = glm::normalize(out); const vec3 to = pp - b.center;
            if (std::fabs(glm::dot(out, glm::normalize(vec3(to.x, 0, to.z)))) < 0.45f || curDp < 7.f) continue; // edge on
            if (glm::dot(out, to) > 0) out = -out;
            const vec3 q = b.center + out * 0.62f; const float dq = glm::length(vec2(q.x, q.z) - c2); bool taken = false;
            for (auto& o : peds.peds) if (o.cop && &o != &c && o.alive() && o.state != Ped::Down && glm::length(vec2(o.pos.x - q.x, o.pos.z - q.z)) < 0.9f) taken = true;
            for (auto& car : peds.cars) if (car.half.x > 0.3f) { const vec3 l = glm::conjugate(car.rot) * (q - car.center); if (std::fabs(l.x) < car.half.x + 0.22f && std::fabs(l.z) < car.half.z) taken = true; }
            if (!taken && dq < bd) { bd = dq; best = &b; spot = q; }
        }
        if (best && coverSight(vec3(spot.x, c.pos.y + 1.45f, spot.z), pp + vec3(0, current ? 1.0f : 1.45f, 0))) { c.cover = c.peek = vec3(spot.x, c.pos.y, spot.z); c.peekLow = 0.25f; c.atDoor = true; return true; }
    }
    if (cands.empty()) return false;
    std::sort(cands.begin(), cands.end(), [](const Cand& a, const Cand& b) { return a.score < b.score; });
    vec3 eye = pp + vec3(0, current ? 1.0f : 1.45f, 0);
    int tested = 0;
    for (auto& cd : cands) {
        if (tested++ >= 8) break;
        vec3 q(cd.q.x, c.pos.y, cd.q.y);
        // standing room (not inside a building, a car or a wall)
        RayHit down = physics.castRay(q + vec3(0, 2.5f, 0), vec3(0, -1, 0), 3.2f, false, player.innerBody());
        if (down.hit && down.point.y > c.pos.y + 0.4f) continue;
        if (down.hit) q.y = down.point.y;
        if (coverSight(eye, q + vec3(0, 0.95f, 0))) continue; // the player would see him crouching there
        vec3 peek(0); bool ok = false;
        if (coverSight(q + vec3(0, 1.6f, 0), eye)) { peek = q; ok = true; } // fire over it
        else {
            vec3 toP = pp - q; toP.y = 0; toP = glm::normalize(toP);
            vec3 side(-toP.z, 0, toP.x);
            for (float off : {1.2f, 2.1f}) {
                for (float sgn : {1.f, -1.f}) {
                    vec3 p = q + side * (sgn * off) + toP * 0.3f;
                    if (coverSight(p + vec3(0, 1.5f, 0), eye) && lineOfSight(q + vec3(0, 1.f, 0), p + vec3(0, 1.f, 0))) { peek = p; ok = true; break; }
                }
                if (ok) break;
            }
        }
        if (!ok) continue;
        c.cover = q; c.peek = peek; c.peekLow = 0;
        if (!c.gang) for (float low : {0.45f, 0.25f}) if (coverSight(peek + vec3(0, 1.58f - 0.62f * low, 0), eye)) { c.peekLow = low; break; } // no taller than he has to be
        return true;
    }
    return false;
}

bool Game::doorRay(vec3 from, vec3 dir, float far_, vec3& at, vec3& n) const {
    bool any = false;
    for (auto& b : openDoors) {
        const quat inv = glm::conjugate(b.rot); const vec3 o = inv * (from - b.center), d = inv * dir; float t0 = 0, t1 = far_; int ax = 0; bool miss = false;
        for (int i = 0; i < 3 && !miss; i++) {
            if (std::fabs(d[i]) < 1e-6f) { miss = std::fabs(o[i]) > b.half[i]; continue; }
            float u = (-b.half[i] - o[i]) / d[i], v = (b.half[i] - o[i]) / d[i]; if (u > v) std::swap(u, v);
            if (u > t0) { t0 = u; ax = i; } t1 = std::min(t1, v); miss = t0 > t1;
        }
        if (miss || t0 <= 0) continue;
        vec3 l(0); l[ax] = d[ax] > 0 ? -1.f : 1.f; far_ = t0; at = from + dir * t0; n = b.rot * l; any = true;
    }
    return any;
}

// Is the player shooting his way: within a metre and a half of him, or into what he is behind?
bool Game::underFire(const Ped& c) const {
    const vec3 rel = c.pos + vec3(0, 1.1f, 0) - vec3(cam.pos), f = glm::normalize(cam.forward); const float along = glm::dot(rel, f);
    return along > 2.f && glm::length(rel - f * along) < 1.5f;
}

// One officer in a gunfight: get to cover, crouch, pop up (or step out) to fire a few shots, duck again; after a
// few volleys move up to cover closer in. Up close or with nothing to hide behind he just stands and shoots.
void Game::copCombat(Ped& c, float d, vec3 pp, float dt) {
    c.aimYaw = std::atan2(pp.x - c.pos.x, pp.z - c.pos.z);
    c.tacticTimer -= dt; c.coverSearch -= dt;
    auto standAndShoot = [&] {
        c.tactic = TacNone; c.crouch = 0;
        c.copMove = d > (c.gang ? 18.f : 30.f) ? 2 : 0;
        c.goal = pp;
        if (!c.gang && !current && d > 9.f && d <= 30.f) c.crouch = 0.55f; // a smaller target
        c.aiming = true;
        if ((c.gang || c.cop) && d <= 18.f && !current) { // nothing to hide behind: at least don't stand still, and back off when it gets close
            const vec3 to = (pp - c.pos) / std::max(d, 0.1f), side(-to.z, 0, to.x);
            const float sway = std::sin((float)gameTime * 1.1f + c.id * 2.4f) > 0 ? 1.f : -1.f;
            c.goal = c.pos + side * sway * 4.f - to * (d < 6.f ? 3.f : 0.f); c.copMove = 2;
        }
        copShoot(c, d, dt);
    };
    if ((c.gang || c.cop) && c.pose.reload >= 0) { // changing magazines: down, or away
        c.aiming = false; c.crouch = 1;
        c.copMove = 0;
        if (c.tactic != TacNone) { c.goal = c.cover; c.copMove = glm::length(vec2(c.pos.x - c.cover.x, c.pos.z - c.cover.z)) > 0.5f ? 1 : 0; }
        else if (d < 20.f) { c.crouch = 0; c.goal = c.pos + (c.pos - pp) / std::max(d, 0.1f) * 5.f; c.copMove = 1; }
        return;
    }
    if (d < 5.f || (current && current->speed() > 3.f)) { standAndShoot(); return; }
    if (c.tactic != TacNone) {
        float dp = glm::length(vec2(c.cover.x - pp.x, c.cover.z - pp.z));
        if (dp < 6.f || dp > (c.gang ? 40.f : 64.f)) { c.tactic = TacNone; c.coverSearch = 0; }
    }
    if (c.tactic == TacNone) {
        if (c.coverSearch <= 0) {
            c.coverSearch = aiRng.range(1.2f, 2.f);
            if (findCover(c, pp)) { c.tactic = TacMove; c.tacticTimer = 7.f; c.coverCycles = 0; }
        }
        if (c.tactic == TacNone) { standAndShoot(); return; }
    }
    float dc = glm::length(vec2(c.pos.x - c.cover.x, c.pos.z - c.cover.z));
    switch (c.tactic) {
    case TacMove:
        c.goal = c.cover;
        c.copMove = dc > 3.f ? 3 : 1;
        c.crouch = dc < 2.5f ? 0.6f : 0.f; // dip as he slides in
        c.aiming = false;
        if (!c.gang) { // a few steps: gun up and firing on the way. Further: head down and run for it
            c.crouch = dc < 2.5f ? 0.6f : 0.3f;
            if (dc < 5.5f && dc > 1.4f && c.seenTimer > 0) { c.copMove = 4; c.aiming = true; copShoot(c, d, dt); }
        }
        if (dc < 0.7f) { c.tactic = TacHide; c.tacticTimer = aiRng.range(0.9f, 1.9f); c.coverSearch = 0.4f; }
        else if (c.tacticTimer <= 0) { c.tactic = TacNone; c.coverSearch = 0.5f; }
        break;
    case TacHide:
        c.goal = c.cover;
        c.copMove = dc > 0.5f ? 2 : 0;
        c.crouch = 1;
        c.aiming = true; // gun ready, facing the player, not firing
        if (c.coverSearch <= 0) {
            // flanked: the player can see him behind it, so find somewhere else
            c.coverSearch = 0.5f;
            if (c.atDoor) { vec3 a2, n2; const vec3 from = pp + vec3(0, 1.45f, 0), to = c.cover + vec3(0, 0.6f, 0); if (!doorRay(from, glm::normalize(to - from), glm::length(to - from), a2, n2)) { c.tactic = TacNone; c.coverSearch = 0; break; } }
            else if (coverSight(pp + vec3(0, 1.45f, 0), c.cover + vec3(0, 0.95f, 0))) { c.tactic = TacNone; c.coverSearch = 0; break; }
        }
        if (c.tacticTimer <= 0) { c.tactic = TacPeek; c.tacticTimer = c.gang ? aiRng.range(2.2f, 3.6f) : aiRng.range(1.5f, 2.4f); c.fireTimer = std::min(c.fireTimer, 0.15f); }
        break;
    case TacPeek: {
        float dk = glm::length(vec2(c.pos.x - c.peek.x, c.pos.z - c.peek.z));
        c.goal = c.peek;
        c.copMove = dk > 0.4f ? 1 : 0;
        c.crouch = c.gang || dk > 0.6f ? 0.f : c.peekLow;
        if (!c.gang && shotAgo < 0.05f && underFire(c)) c.tacticTimer = std::min(c.tacticTimer, aiRng.range(0.12f, 0.35f)); // that one was close: down
        c.aiming = true;
        if (dk < 0.6f) copShoot(c, d, dt);
        if (c.tacticTimer <= 0) {
            c.coverCycles++;
            c.tactic = TacHide; c.tacticTimer = aiRng.range(1.2f, 2.3f);
            // after a few volleys, leapfrog to cover nearer the player
            if (c.coverCycles >= 2 + (int)(c.id % 3)) { c.tactic = TacNone; c.coverSearch = 0; }
        }
        break;
    }
    default: break;
    }
}

int Game::nearestNode(vec2 p) const {
    int best = -1; float bd = 1e18f;
    const auto& N = world.data.nodes;
    for (size_t i = 0; i < N.size(); i++) {
        if (world.data.nodeEdges[i].empty()) continue;
        vec2 d = N[i].pos - p;
        float dd = glm::dot(d, d);
        if (dd < bd) { bd = dd; best = (int)i; }
    }
    return best;
}

// Dijkstra over the road graph (a few hundred nodes). Returns node positions from the start node to the goal node.
// Ends on the closest point of the closest road to `to` (not just the closest junction), so a car
// never tries to cut through a block to reach a target that sits mid-block.
std::vector<vec2> Game::findRoute(vec2 from, vec2 to) const {
    std::vector<vec2> out;
    const auto& N = world.data.nodes;
    const auto& E = world.data.edges;
    int s = nearestNode(from);
    if (s < 0) return out;
    // closest edge to the target
    int ge = -1; float gd = 1e30f; vec2 gp = to;
    for (size_t i = 0; i < E.size(); i++) {
        vec2 a = N[E[i].a].pos, b = N[E[i].b].pos, ab = b - a;
        float t = clampf(glm::dot(to - a, ab) / std::max(glm::dot(ab, ab), 1e-3f), 0.f, 1.f);
        vec2 q = a + ab * t;
        float d = glm::length(q - to);
        if (d < gd) { gd = d; ge = (int)i; gp = q; }
    }
    int g = ge >= 0 ? E[ge].a : nearestNode(to);
    int g2 = ge >= 0 ? E[ge].b : g;
    if (g < 0) return out;
    std::vector<float> dist(N.size(), 1e30f);
    std::vector<int> prev(N.size(), -1);
    using QE = std::pair<float, int>;
    std::priority_queue<QE, std::vector<QE>, std::greater<QE>> q;
    dist[s] = 0; q.push({0, s});
    while (!q.empty()) {
        auto [d, n] = q.top(); q.pop();
        if (d > dist[n]) continue;
        if ((n == g || n == g2) && dist[g] < 1e29f && dist[g2] < 1e29f) break;
        for (int ei : world.data.nodeEdges[n]) {
            if (E[ei].oneWay && E[ei].a != n) continue;
            int m = E[ei].a == n ? E[ei].b : E[ei].a;
            float nd = d + glm::length(N[m].pos - N[n].pos) * (E[ei].type == RoadType::Dirt ? 1.6f : 1.f);
            if (nd < dist[m]) { dist[m] = nd; prev[m] = n; q.push({nd, m}); }
        }
    }
    // enter the goal edge from whichever end is cheaper overall
    float c1 = dist[g] + glm::length(N[g].pos - gp), c2 = dist[g2] + glm::length(N[g2].pos - gp);
    int end = c2 < c1 ? g2 : g;
    if (prev[end] < 0 && end != s) return out;
    for (int n = end; n >= 0; n = prev[n]) out.push_back(N[n].pos);
    std::reverse(out.begin(), out.end());
    // already driving along the goal edge: drop the junction we would otherwise turn back to
    if (out.size() == 1 && ge >= 0) {
        vec2 a = N[E[ge].a].pos, ab = N[E[ge].b].pos - a;
        float t = clampf(glm::dot(from - a, ab) / std::max(glm::dot(ab, ab), 1e-3f), 0.f, 1.f);
        if (glm::length(a + ab * t - from) < 10.f) out.clear();
    }
    if (glm::length(gp - (out.empty() ? from : out.back())) > 4.f) out.push_back(gp);
    return out;
}

void Game::eraseVehicle(Vehicle* v) {
    if (v == current) return;
    if (!traffic.reports.drivers.empty()) traffic.reports.retire(v->bodyId().GetIndexAndSequenceNumber());
    for (auto& u : units) if (u.car == v) u.car = nullptr;
    for (size_t i = 0; i < vehicles.size(); i++)
        if (vehicles[i].v.get() == v) {
            if (vehicles[i].slot >= 0) slots[vehicles[i].slot].spawned = false;
            vehicles.erase(vehicles.begin() + i);
            return;
        }
}

// ------------------------------------------------------------------ wanted level

void Game::reportCrime(float heat, int minStars, vec3 at, bool copMustSee, float hearing) {
    if (wastedTimer >= 0 || bustedTimer >= 0) return;
    bool witnessed = wantedStars > 0 && copsSeePlayer;
    // an officer who can see it
    if (!witnessed)
        for (auto& p : peds.peds)
            if (p.cop && p.alive() && p.state != Ped::Down && glm::length(p.pos - at) < std::min(hearing,float(dispatch::foot)) && lineOfSight(p.pos + vec3(0, 1.6f, 0), at + vec3(0, 1.2f, 0))) { witnessed = true; break; }
    if (!witnessed)
        for (auto& u : units)
            if (u.car && u.inCar > 0 && glm::length(u.car->position() - at) < std::min(hearing,float(dispatch::cruiser)) && lineOfSight(u.car->position() + vec3(0, 1.2f, 0), at + vec3(0, 1.2f, 0))) { witnessed = true; break; }
    auto& reports = traffic.reports;
    if (!wantedStars && !witnessed) {
        if (copMustSee) return;
        if (reports.pending.stars) {
            // A further loud event in the same reported scene can upgrade the
            // call, provided someone actually sees it. Keep the original delay.
            if (minStars>reports.pending.stars && glm::length(at-reports.scene)<std::min(hearing,float(dispatch::witness)))
                for (auto& p : peds.peds) {
                    if (p.cop || p.gang || p.hostile || p.actor || !p.alive() || p.state==Ped::Down ||
                        glm::length(p.pos-at)>=std::min(hearing,float(dispatch::witness)) ||
                        !lineOfSight(p.pos+vec3(0,1.6f,0),at+vec3(0,1.2f,0))) continue;
                    reports.pending.add(minStars,heat);
                    break;
                }
            return;
        }
        // Nominate one real civilian. Street update starts the phone pose
        // after the firing code has applied this frame's panic reactions.
        if (!reports.caller) {
            for (auto& p : peds.peds) {
                if (p.cop || p.gang || p.hostile || p.actor || p.transfer.remaining > 0 || !p.alive() || p.state == Ped::Down ||
                    glm::length(p.pos - at) >= std::min(hearing,float(dispatch::witness)) ||
                    !lineOfSight(p.pos + vec3(0,1.6f,0), at + vec3(0,1.2f,0))) continue;
                // Stable willingness for repeat reports of the same event. Do not reroll every frame.
                const auto area = district_life::area(world.data.districtAt(at.x,at.z),at.x,at.z);
                if ((p.id*2654435761u >> 16) % 100 >= 100.f*district_life::at(area,hour).calls) continue;
                reports.caller = p.id;
                reports.incident = at;
                break;
            }
        }
        if (reports.caller) {
            reports.stars = std::max(reports.stars, minStars);
            reports.heat = std::max(reports.heat, heat);
        }
        return;
    }
    // Direct attacks on officers still trigger an emergency response.
    if (!wantedStars && witnessed && heat < 60.f && mission.active && mission.stage > 0) {
        reports.record(at, minStars, heat);
        return;
    }
    int before = wantedStars;
    wantedHeat += heat;
    int stars = std::max(wantedStars, minStars);
    for (int s = 5; s >= 1; s--) if (wantedHeat >= STAR_HEAT[s]) { stars = std::max(stars, s); break; }
    // From the second star on they come one at a time, some seconds apart, however much he does at once.
    starsDue = std::max(starsDue, std::min(stars, 5));
    if (before == 0) { wantedStars = starsDue; starGap = pace::STAR_GAP; }
    else if (starsDue > before && starGap <= 0) { wantedStars = before + 1; starGap = pace::STAR_GAP; }
    if (wantedStars > 0 && before == 0) { lastSeenPos = at; unseenTime = 0; unitSpawnTimer = district_life::at(district_life::area(world.data.districtAt(at.x,at.z),at.x,at.z),hour).dispatch; wantedSpotted = false; }
    if (wantedStars > before) wantedHeat = std::max(wantedHeat, STAR_HEAT[wantedStars]);
    if (witnessed) {
        if (!copsSeePlayer)
            for (auto& u : units) if (u.mode == PoliceUnit::Chase) {
                u.searchTimer = -1.f;
                u.routeTimer = 0.f;
            }
        lastSeenPos = copsSeePlayer ? playerTargetPos() : at;
        unseenTime = std::min(unseenTime, 2.f);
    }
}

// Stars that don't depend on anyone seeing it (a hold-up's alarm, a car alarm).
void Game::forceWanted(int stars, vec3 at) {
    int before = wantedStars;
    wantedStars = std::max(wantedStars, std::min(stars, 5));
    wantedHeat = std::max(wantedHeat, STAR_HEAT[wantedStars]);
    if (before == 0 && wantedStars > 0) { lastSeenPos = at; unseenTime = 0; unitSpawnTimer = district_life::at(district_life::area(world.data.districtAt(at.x,at.z),at.x,at.z),hour).dispatch; wantedSpotted = false; }
}

void Game::clearWanted(const char* msg) {
    traffic.reportedLender = -1;
    if (getenv("BK_POLICE_TRACE") && wantedStars) LOGI("cleared after %.1f s, spotted %d", unseenTime, wantedSpotted);
    if (wantedStars > 0 && msg) showToast(msg, 3.f);
    traffic.reports.drivers.clear();
    wantedStars = 0; starsDue = 0; wantedHeat = 0; unseenTime = 0; bustTimer = 0;
    for (auto& u : units) if (u.mode == PoliceUnit::Chase) u.mode = PoliceUnit::Leave;
}

void Game::policeCarTaken(Vehicle* v) {
    for (auto& u : units) {
        if (u.car != v) continue;
        // anyone still inside jumps out
        for (int k = 0; k < u.seats; k++)
            if (u.inCar > 0 && u.cops[k] == 0) {
                vec3 side = v->rotation() * vec3((k & 1 ? -1.f : 1.f) * (v->def.size.x * 0.5f + 0.8f), 0, k < 2 ? 0.3f : -1.6f);
                u.cops[k] = peds.spawnCop(v->position() + side + vec3(0, -0.4f, 0), player.yaw, u.weapon, (int)(&u - units.data()), u.swat);
                u.inCar--;
            }
        u.inCar = 0;
        u.car = nullptr;
        u.mode = PoliceUnit::OnFoot;
    }
    for (auto& e : vehicles) if (e.v.get() == v) e.police = false;
    reportCrime(60.f, 2, v->position(), true);
}

// ------------------------------------------------------------------ units

// What the police have to go on when they send somebody.
police_spawn::Ask Game::policeAsk(vec3 pp) const {
    const vec3 v = current ? current->velocity() : player.velocity; police_spawn::Ask a;
    a.px = pp.x; a.pz = pp.z; a.vx = v.x; a.vz = v.z; a.lx = lastSeenPos.x; a.lz = lastSeenPos.z; a.stars = wantedStars;
    a.seen = copsSeePlayer; a.spotted = wantedSpotted; a.unseen = unseenTime; a.limit = searchFor(wantedStars, wantedSpotted);
    return a;
}

bool Game::spawnPoliceUnit(vec3 pp, bool swat, bool patrol) {
    vec3 pos; float yaw; DriverAI dummy;
    vec3 goal = pp;
    auto freeSpot = [&] {
        for (const auto& e : vehicles)
            if (glm::length(e.v->position()-pos)<10.f) return false;
        return true;
    };
    const police_spawn::Ask ask=policeAsk(pp);
    if (!patrol && !ask.seen) goal=lastSeenPos;
    bool found=false, turned=false;
    // Out on the open road there are few places to come from, and the ones behind never catch up: one car comes from further along, the next from behind.
    if (!patrol && wantedStars >= 2 && lastSeenEdge >= 0 && (fastRoad(lastSeenEdge) || lastSeenSpeed > 18.f)) {
        auto sample = [&](int metres, police_spawn::Intercept& p) { return police_spawn::trace(world.data, lastSeenEdge, vec2(lastSeenPos.x, lastSeenPos.z), lastSeenWay, metres, [&](int e, int from) { return traffic.lane(e, from, traffic.lanes(e, from) == 1 ? 1 : 0); }, p); };
        auto visible = [&](const police_spawn::Intercept& p) { const vec3 d = vec3(p.x, p.y + 1.f, p.z) - vec3(cam.pos); const float l = glm::length(d); return l < 260.f && glm::dot(d / std::max(l, 1.f), cam.forward) > 0.55f && (l < 150.f || !physics.castRay(vec3(cam.pos), d / l, l - 2.f, true).hit) && l < 200.f; };
        auto clear = [&](const police_spawn::Intercept& p) { pos = vec3(p.x, p.y, p.z); return freeSpot(); };
        for (int side = 0; side < 2 && !found; side++) { police_spawn::Intercept p; if (!police_spawn::corridor(ask, interceptAhead != (side == 1), sample, visible, clear, p)) continue;
            found = turned = true; pos = vec3(p.x, p.y, p.z); yaw = p.yaw; if (getenv("BK_POLICE_TRACE")) LOGI("dispatch: from %s, %.0f m", interceptAhead != (side == 1) ? "ahead" : "behind", glm::length(pos - pp)); }
        interceptAhead = !interceptAhead;
    }
    for (int i=0; i<20 && !found; ++i) {
        const float minDist=patrol || ask.seen ? 70.f : 20.f;
        const float maxDist=i<10 ? 170.f : 240.f;
        found=traffic.pickSpawn(goal,vec3(cam.pos),cam.forward,minDist,maxDist,aiRng,pos,yaw,dummy,false) &&
            (patrol || police_spawn::fits(ask,pos.x,pos.z)) && freeSpot();
    }
    if (!found) {
        if (!patrol && getenv("BK_POLICE_TRACE")) LOGI("dispatch: no clear spawn near known position %.0f,%.0f stars %d seen %d",goal.x,goal.z,wantedStars,ask.seen);
        return false;
    }
    // face the way that leads to the player (the lane direction may point away; a cop car doesn't care)
    if (!turned) {
        std::vector<vec2> r = findRoute(vec2(pos.x, pos.z), vec2(goal.x, goal.z));
        vec2 p2(pos.x, pos.z), to(goal.x, goal.z);
        if (r.size() >= 2) {
            vec2 a = r[0], ab = r[1] - a;
            float t = glm::dot(p2 - a, ab) / std::max(glm::dot(ab, ab), 1e-3f);
            to = (t > 0.f && t < 1.f && glm::length(a + ab * t - p2) < 12.f) ? r[1] : r[0]; // on the first leg: head along it
        } else if (r.size() == 1) to = r[0];
        vec2 dir = to - p2;
        if (glm::dot(dir, vec2(std::sin(yaw), std::cos(yaw))) < 0) yaw += PI;
    }
    for (auto& e : vehicles) if (glm::length(e.v->position() - pos) < 10.f) return false;
    RayHit g = physics.castRay(pos + vec3(0, 3.5f, 0), vec3(0, -1, 0), 10, true);
    if (g.hit) pos.y = g.point.y;
    const VehicleDef* d = vehicleLib.get(swat ? "swat" : "police");
    Vehicle* v = spawnVehicle(*d, pos + vec3(0, 0.15f, 0), yaw, d->colors[0], -1);
    if (swat) v->health = 3200.f;
    v->occupied = true;
    vehicles.back().police = true;
    PoliceUnit u;
    u.car = v;
    u.weapon = wantedStars >= 4 ? W_SMG : W_PISTOL;
    if (swat) { u.swat = true; u.seats = u.inCar = 4; u.weapon = W_RIFLE; }
    if (patrol) {
        const auto area = district_life::area(world.data.districtAt(pp.x,pp.z),pp.x,pp.z);
        u.patrol = true; u.mode = PoliceUnit::Leave;
        u.cruise = area == district_life::Area::Core ? 13.f : area == district_life::Area::Marsh ? 8.f : 11.f;
    }
    if (swat) LOGI("SWAT van sent from %.0f,%.0f", pos.x, pos.z);
    if (!patrol && getenv("BK_POLICE_TRACE")) LOGI("dispatch: stars %d cruiser %.0f,%.0f known %.0f,%.0f seen %d",wantedStars,pos.x,pos.z,goal.x,goal.z,ask.seen);
    units.push_back(std::move(u));
    return true;
}

// Officers out and about while nobody is wanted: a patrol car cruising the neighbourhood now and then, and beat
// cops among the pedestrians (PedSystem spawns those). When the player is wanted and a beat cop sees them, he joins
// the chase as a one-man unit; when it's over, officers without a car go back to walking the beat.
void Game::updateBeat(float dt) {
    vec3 pp = playerTargetPos();
    static const bool none = getenv("BK_NOBEAT") != nullptr; // debug: nobody on patrol
    if (none) patrolTimer = 8.f;
    patrolTimer -= dt;
    if (patrolTimer <= 0) {
        patrolTimer = 8.f;
        bool any = false;
        for (auto& u : units) any |= u.patrol && u.car;
        const auto area = district_life::area(world.data.districtAt(pp.x,pp.z),pp.x,pp.z);
        if (!any && wantedStars == 0 && aiRng.chance(district_life::at(area,hour).patrol)) spawnPoliceUnit(pp, false, true);
    }
    for (auto& c : peds.peds) {
        if (!c.cop || !c.alive() || c.state == Ped::Down || c.state == Ped::Flee) continue;
        PoliceUnit* mine = nullptr; int slot = -1;
        for (auto& u : units) for (int k = 0; k < 4; k++) if (u.cops[k] == c.id) { mine = &u; slot = k; }
        if (wantedStars > 0) {
            if (!mine && (c.state == Ped::Police || c.seenTimer > 0)) {
                PoliceUnit u;
                u.foot = true; u.seats = 1; u.inCar = 0; u.cops[0] = c.id; u.mode = PoliceUnit::OnFoot; u.weapon = c.weapon;
                c.state = Ped::Police; c.goal = c.pos;
                units.push_back(std::move(u));
            }
        } else if (c.state == Ped::Police && c.diveT < 0 && (!mine || !mine->car) && !c.swat) {
            if (mine) mine->cops[slot] = 0;
            c.unit = -1;
            peds.resumeWalk(c);
        }
    }
}

// Two cruisers parked nose-to-nose across the road the player is speeding along, 130-200 m ahead, officers out
// behind them; from 4 stars a spike strip in front. Returns false if no straight stretch of road fits.
bool Game::spawnRoadblock(vec3 pp, vec3 vel) {
    vec2 v2(vel.x, vel.z);
    float sp = glm::length(v2);
    if (sp < 10.f) return false;
    vec2 dir = v2 / sp, p2(pp.x, pp.z);
    vec2 want = p2 + dir * clampf(sp * 6.f, 130.f, 200.f);
    const auto& N = world.data.nodes;
    int best = -1; float bestD = 70.f, bestT = 0;
    for (size_t i = 0; i < world.data.edges.size(); i++) {
        const RoadEdge& e = world.data.edges[i];
        if (e.bridge || e.type == RoadType::Dirt) continue;
        vec2 A = N[e.a].pos, AB = N[e.b].pos - A;
        float len = glm::length(AB);
        if (len < 45.f) continue;
        vec2 ad = AB / len;
        if (std::fabs(glm::dot(ad, dir)) < 0.8f) continue;
        float t = clampf(glm::dot(want - A, ad), 20.f, len - 20.f);
        vec2 q = A + ad * t;
        if (glm::dot(q - p2, dir) < 110.f) continue;
        float d = glm::length(q - want);
        if (d < bestD) { bestD = d; best = (int)i; bestT = t; }
    }
    if (best < 0) return false;
    const RoadEdge& e = world.data.edges[best];
    vec2 A = N[e.a].pos, ad = glm::normalize(N[e.b].pos - A);
    if (glm::dot(ad, dir) < 0) ad = -ad;   // the way the player is coming from
    vec2 q2 = A + glm::normalize(N[e.b].pos - A) * bestT;
    vec2 right(-ad.y, ad.x);
    RayHit g = physics.castRay(vec3(q2.x, 200.f, q2.y), vec3(0, -1, 0), 400.f, true);
    if (!g.hit) return false;
    vec3 q(q2.x, g.point.y, q2.y);
    // clear the spot of traffic
    for (size_t i = 0; i < vehicles.size();) {
        Vehicle* v = vehicles[i].v.get();
        if (v != current && !vehicles[i].police && !vehicles[i].mission && glm::length(vec2(v->position().x, v->position().z) - q2) < e.width * 0.5f + 6.f) eraseVehicle(v);
        else i++;
    }
    const VehicleDef* d = vehicleLib.get("police");
    float roadYaw = std::atan2(ad.x, ad.y);
    vec3 fwd(ad.x, 0, ad.y), rt(right.x, 0, right.y);
    for (int k = 0; k < 2; k++) {
        float sgn = k ? 1.f : -1.f;
        vec3 pos = q + rt * (sgn * e.width * 0.2f);
        // angled across the road, noses toward the middle
        float yaw = roadYaw + sgn * (PI * 0.5f - 0.45f);
        Vehicle* v = spawnVehicle(*d, pos + vec3(0, 0.15f, 0), yaw, d->colors[0], -1);
        vehicles.back().police = true;
        PoliceUnit u;
        u.car = v;
        u.inCar = 0;
        u.mode = PoliceUnit::OnFoot;
        u.weapon = wantedStars >= 4 ? W_SMG : W_PISTOL;
        u.block = true; u.blockPos = q; u.blockDir = ad;
        units.push_back(std::move(u));
        PoliceUnit& pu = units.back();
        for (int c = 0; c < 2; c++) {
            vec3 post = pos + fwd * 2.6f + rt * ((c ? 1.f : -1.f) * 1.4f);
            pu.cops[c] = peds.spawnCop(post, roadYaw + PI, pu.weapon, (int)units.size() - 1);
        }
    }
    if (wantedStars >= 4) {
        // spike strip 9 m in front, across most of the road (a gap on one side for the brave)
        float off = aiRng.chance(0.5f) ? 0.15f : -0.15f;
        vec3 c = q - fwd * 9.f + rt * (off * e.width);
        spikes.push_back({c - rt * (e.width * 0.36f), c + rt * (e.width * 0.36f), 90.f});
    }
    policeRadio.roadblock(dispatchGround(q),dispatchStreet(q));
    LOGI("roadblock at %.0f,%.0f (%.0f m ahead)", q.x, q.z, glm::length(q2 - p2));
    return true;
}

void Game::policeDrive(PoliceUnit& u, float dt, VehicleInput& vi) {
    Vehicle& v = *u.car;
    vec3 p = v.position();
    vec2 p2(p.x, p.z);
    bool chasing = u.mode == PoliceUnit::Chase && wantedStars > 0;
    vec3 tgt3 = chasing ? (copsSeePlayer ? playerTargetPos() + (current ? current->velocity() * 0.5f : vec3(0)) : lastSeenPos) : u.wander;
    vec2 tgt(tgt3.x, tgt3.z);
    float dist = glm::length(tgt - p2);
    bool direct = chasing && dist < 55.f && copsSeePlayer;
    Vehicle* prey = preyOf(u);
    if (prey) { vec3 q = prey->position() + prey->velocity() * 0.4f; tgt = vec2(q.x, q.z); dist = glm::length(tgt - p2); direct = dist < 40.f && lineOfSight(p + vec3(0, 1.2f, 0), prey->position() + vec3(0, 1.f, 0)); }
    else if (u.pulling) { // close up behind the player, over to the kerb side
        tgt3 = playerTargetPos(); tgt = vec2(tgt3.x, tgt3.z); dist = glm::length(tgt - p2); direct = dist < 60.f;
        if (current && direct) { vec3 b = current->position() - current->forward() * std::min(9.5f, dist); tgt = vec2(b.x, b.z); }
    }

    const bool pursuitCar = chasing && &u != &botUnit && !prey && !u.pulling && !u.block;
    auto& radio = traffic.reports;
    auto sees = [&](const Vehicle& car) {
        auto id = car.bodyId().GetIndexAndSequenceNumber();
        return std::find(radio.seeingCars.begin(),radio.seeingCars.end(),id) != radio.seeingCars.end();
    };
    pursuit::Driver local;
    auto& driver = pursuitCar ? radio.driver(v.bodyId().GetIndexAndSequenceNumber()) : local;
    driver.step(dt);
    // Radio contact supplies a destination. Only the unit with its own sight line cuts across open ground.
    const bool live = pursuitCar && current && copsSeePlayer && current->speed() >= 4.f;
    if (pursuitCar && direct && !sees(v)) direct = false;
    if (live) {
        const vec3 q = current->position(), velocity = current->velocity();
        const float range = glm::length(q-p);
        const float lead = clampf((range-5.f)*.014f,.06f,.58f) / (1.f+std::fabs(current->yawRate()));
        tgt3 = q + velocity*lead;
        tgt = vec2(tgt3.x,tgt3.z);
        dist = range;
        direct = range < 55.f && std::fabs(q.y-p.y) < 4.f && sees(v);
    }
    if (!direct || !live) driver.cancel();
    if (pursuitCar && direct) u.routeTimer = 0.f;


    // One cruiser covers the reported entrance. Backup can sweep the nearby roads.
    bool responder = pursuitCar && traffic.reportedLender >= 0 && !wantedSpotted && !copsSeePlayer;
    if (responder) for (const auto& unit : units) {
        if (&unit == &u) break;
        if (unit.car && !unit.block && (unit.mode == PoliceUnit::Chase || unit.mode == PoliceUnit::OnFoot)) { responder = false; break; }
    }
    // lost them: once at the last-seen spot (or as close as the roads go), sweep nearby streets
    if (chasing && !copsSeePlayer && !responder) {
        bool routeDone = !u.route.empty() && u.routeAt + 1 >= u.route.size();
        if (u.searchTimer < 0 && (dist < 22.f || (routeDone && dist < 90.f))) u.searchTimer = 0.f;
        if (u.searchTimer >= 0) {
            u.searchTimer -= dt;
            if (u.searchTimer <= 0 || (u.searchTimer < 13.f && glm::length(vec2(u.search.x, u.search.z) - p2) < 15.f)) {
                vec2 ls(lastSeenPos.x, lastSeenPos.z), pick = ls;
                int node = police_search::target(world.data, nearestNode(p2), p2, ls, [&](vec2 street) {
                    for (const auto& other : units)
                        if (&other != &u && other.mode == PoliceUnit::Chase && other.searchTimer > 0 &&
                            glm::length(vec2(other.search.x, other.search.z) - street) < 35.f) return true;
                    return false;
                }, lastSeenWay);
                if (node >= 0) pick = world.data.nodes[node].pos;
                u.search = vec3(pick.x, 0, pick.y);
                u.searchTimer = 14.f;
                u.routeTimer = 0;
            }
            tgt3 = u.search; tgt = vec2(tgt3.x, tgt3.z); dist = glm::length(tgt - p2);
        }
    } else u.searchTimer = -1.f;

    // waypoint along the road graph
    vec2 aim = tgt;
    if (!direct) {
        u.routeTimer -= dt;
        if (u.routeTimer <= 0 || u.route.empty()) {
            u.route = findRoute(p2, tgt);
            // already nearer than the road network gets, with nothing in between (an airfield, a beach): don't turn back for the road
            if (!u.route.empty() && glm::length(u.route.back() - tgt) > dist - 6.f) {
                bool open = dist < 1.f || !physics.castRay(p + vec3(0, 0.6f, 0), vec3(tgt.x - p2.x, 0, tgt.y - p2.y) / dist, dist, true).hit;
                if (open) u.route.clear();
            }
            u.route.push_back(tgt);
            u.routeAt = 0;
            u.routeTimer = live ? .85f : 2.f;
            // skip nodes behind us
            // already past the start junction, on the first leg: skip it
            if (u.route.size() >= 2) {
                vec2 a = u.route[0], ab = u.route[1] - a;
                float t = glm::dot(p2 - a, ab) / std::max(glm::dot(ab, ab), 1e-3f);
                if (t > 0.f && t < 1.f && glm::length(a + ab * t - p2) < 12.f) u.routeAt = 1;
            }
        }
        while (u.routeAt + 1 < u.route.size() && glm::length(u.route[u.routeAt] - p2) < 9.f + v.speed() * 0.35f) u.routeAt++;
        aim = u.route[std::min(u.routeAt, u.route.size() - 1)];
    }
    vec3 f3 = v.forward();
    vec2 fwd = glm::normalize(vec2(f3.x, f3.z) + vec2(1e-5f, 0));
    vec2 right(-fwd.y, fwd.x);
    const float fs = v.forwardSpeed();
    float chaseSpeed = 0;
    if (live && direct) {
        const vec3 q = current->position(), velocity = current->velocity();
        vec2 travel(velocity.x,velocity.z);
        const float speed = glm::length(travel);
        travel /= std::max(speed,.01f);
        const vec2 across(-travel.y,travel.x), delta(q.x-p.x,q.z-p.z);
        const float back = glm::dot(delta,travel), lateral = -glm::dot(delta,across);
        int rank = 0;
        // Stable unit order, skipping cruisers on the wrong street or facing away.
        for (auto& other : units) {
            if (&other == &u) break;
            if (!other.car || other.mode != PoliceUnit::Chase || other.block || other.inCar != other.seats ||
                !sees(*other.car) || glm::length(other.car->position()-q) > 52.f) continue;
            vec3 dir = other.car->forward();
            if (glm::dot(vec2(dir.x,dir.z),travel) > .5f) ++rank;
        }
        const bool aligned = glm::dot(fwd,travel) > .82f && back > 0 && std::fabs(lateral) < 7.f;
        const float width = (current->def.size.x+v.def.size.x)*.5f+.32f;
        bool eligible = aligned && std::fabs(fs-speed)<7.f && !rank && wantedStars >= 3 && speed > 12.f && speed < 32.f &&
            v.gripScale > .8f && std::fabs(current->yawRate()) < .22f && back < 24.f && driver.rest <= 0;
        if (!eligible) driver.probe = 0;
        if (eligible && driver.probe <= 0) {
            driver.probe = .15f;
            const float lane = driver.side ? driver.side : (lateral >= 0 ? 1.f : -1.f);
            vec2 edge = across*(lane*(width+v.def.size.x*.5f));
            vec3 end = q + vec3(edge.x,0,edge.y) + velocity*.32f;
            vec3 ray = end-p;
            const float len = glm::length(ray);
            driver.room = len > 1.f && !physics.castRay(p+vec3(0,.55f,0),ray/len,len,true).hit &&
                !physics.castRay(q+vec3(0,.55f,0),glm::normalize(vec3(edge.x,0,edge.y)),glm::length(edge),true).hit;
            for (const auto& b : trafficBodies) {
                if (b.id == current || b.id == &v || std::fabs(b.pos.y-p.y)>3.f) continue;
                vec2 rel(b.pos.x-p.x,b.pos.z-p.z);
                float along = glm::dot(rel,travel);
                if (along > -4.f && along < back+12.f && std::fabs(glm::dot(rel,across)+lateral) < width+2.f)
                    driver.room = false;
            }
        }
        float offset = driver.offset(eligible,lateral,back,fs-speed,width,dt);
        aim += across*offset;
        chaseSpeed = aligned ? pursuit::targetSpeed(speed,back,rank,offset != 0)
                             : std::min(speed+5.f, 10.f+dist*.65f);
    }
    vec2 tr = aim - p2;
    float ang = std::atan2(glm::dot(tr, right), glm::dot(tr, fwd));
    float steer = v.steerFor(clampf(ang, -1.5f, 1.5f) * 1.1f);

    if (pursuitCar) {
        float leftRoom = 0, rightRoom = 0;
        if (std::fabs(ang) > 2.55f && !driver.turn) {
            auto room = [&](float sign) {
                vec3 ray(right.x*sign,0,right.y*sign);
                return physics.castRay(p+vec3(0,.55f,0),ray,12.f,true).fraction*12.f;
            };
            leftRoom = room(-1); rightRoom = room(1);
        }
        ang = driver.heading(ang,leftRoom,rightRoom);
        // Small wheel corrections on fast straights. Unwind as the nose comes round.
        const float gain = lerpf(1.08f,.42f,saturate((fs-6.f)/23.f));
        steer = v.steerFor(clampf(ang*gain + v.yawRate()*.10f,-1.f,1.f));
    }
    // speed
    float want;
    if (prey) want = direct ? prey->speed() + clampf((dist - 9.f) * 0.5f, -4.f, 9.f) : 25.f;
    else if (u.pulling) want = direct ? clampf((current ? current->speed() : 0.f) + (dist - 11.f) * 0.7f, 0.f, 30.f) : 24.f;
    else if (!chasing) want = u.cruise;
    else if (live) want = direct ? chaseSpeed : 42.f;
    else if (direct) {
        if (current && current->speed() >= 4.f) want = current->speed() + 8.f + (dist > 20.f ? 10.f : 0.f); // run them down
        else want = clampf((dist - 14.f) * 0.75f, 0.f, 21.f);   // pull up near a stopped car / someone on foot
    } else want = u.searchTimer >= 0 ? 15.f : 31.f; // cruise while searching
    if (pursuitCar && chasing) want = pursuit::interceptSpeed(want, wantedStars, copsSeePlayer, fastRoad(lastSeenEdge), dist, ang, v.gripScale, v.def.topSpeed);
    if (responder && std::fabs(lastSeenPos.y-p.y)<3.f) want = std::min(want, std::sqrt(9.f * std::max(0.f, dist - 16.f)));
    if (live) want = std::min(want,pursuit::cornerLimit(ang,v.gripScale,wantedStars >= 3 ? 48.f : 42.f));
    else want = std::min(want, std::max(6.f, (pursuitCar && chasing && fastRoad(lastSeenEdge) ? 48.f : 33.f) - std::fabs(ang) * 32.f));         // slow for corners
    if (std::fabs(ang) > 1.6f && !direct) want = std::min(want, 6.f);
    // brake in time for the turns coming up on the route
    if (!direct) {
        vec2 at = p2, in = fwd;
        float gone = 0;
        for (size_t k = u.routeAt; k + 1 < u.route.size() && gone < 90.f; k++) {
            vec2 leg = u.route[k] - at, next = u.route[k + 1] - u.route[k];
            float l = glm::length(leg), ln = glm::length(next);
            gone += l;
            if (l > 6.f) in = leg / l;
            if (ln > 6.f) {
                float turn = std::acos(clampf(glm::dot(in, next / ln), -1.f, 1.f));
                float corner = lerpf(30.f, 8.f, saturate(turn / 1.4f)) * std::sqrt(v.def.grip * v.gripScale / 1.2f);
                want = std::min(want, std::sqrt(corner * corner + 2.f * 6.f * std::max(0.f, gone - 12.f)));
            }
            at = u.route[k];
        }
    }
    bool waiting = false;
    if (pursuitCar) {
        // Read closing distance, including oncoming traffic, before committing to a pass.
        float nearest = 1e6f, side = 0;
        bool left = true, rightFree = true, convoy = false;
        for (const auto& b : trafficBodies) {
            if (b.id == &v || b.id == current || std::fabs(b.pos.y-p.y)>3.f) continue;
            vec2 rel(b.pos.x-p.x,b.pos.z-p.z);
            float ahead = glm::dot(rel,fwd), lat = glm::dot(rel,right);
            float along = glm::dot(vec2(b.vel.x,b.vel.z),fwd);
            if (ahead < -6.f || ahead > std::max(18.f,(fs-along)*1.35f)) continue;
            const float clearance = b.halfW+v.def.size.x*.5f+.4f;
            if (std::fabs(lat+3.5f)<clearance) left = false;
            if (std::fabs(lat-3.5f)<clearance) rightFree = false;
            if (ahead < 0 || std::fabs(lat)>clearance) continue;
            const float limit = pursuit::followLimit(std::max(0.f,along),ahead,b.radius+v.def.size.z*.5f,v.gripScale);
            want = std::min(want, limit);
            if (ahead < nearest) {
                nearest = ahead; side = lat > 0 ? -1.f : 1.f;
                convoy = along > 3.f && std::any_of(units.begin(),units.end(),[&](const auto& other) {
                    return other.car == b.id && other.mode == PoliceUnit::Chase;
                });
            }
        }
        const float half = v.def.size.z*.5f, seen_ = clampf(12.f + fs*1.7f, 26.f, 50.f);
        if (!convoy && nearest < seen_ && std::fabs(ang) < .6f && !driver.press) {
            // Something is in the way: look for the best way past across the whole street, the far lanes and the sidewalk included.
            struct Way { float off, room, worth; } ways[10]; int n = 0;
            for (float off : {-2.7f, 2.7f, -3.7f, 3.7f, -5.2f, 5.2f, -7.f, 7.f, -8.8f, 8.8f}) {
                const float ramp = 3.f + std::fabs(off)*1.5f + std::max(0.f, fs)*.35f; float room = seen_;
                for (const auto& b : trafficBodies) {
                    if (b.id == &v || b.id == current || std::fabs(b.pos.y-p.y)>3.f) continue;
                    const vec2 rel(b.pos.x-p.x,b.pos.z-p.z); const float along = glm::dot(vec2(b.vel.x,b.vel.z),fwd); float ahead = glm::dot(rel,fwd);
                    if (ahead < -half-b.radius || ahead > seen_+12.f) continue;
                    if (std::fabs(glm::dot(rel,right) - off*smoothstepf(0.f,ramp,std::max(0.f,ahead))) > b.halfW+v.def.size.x*.5f+.25f) continue;
                    if (along < -2.f) ahead += along*1.3f; // coming this way
                    room = std::min(room, std::max(0.f, ahead-b.radius-half));
                }
                ways[n++] = {off, room, room - std::fabs(off)*1.1f};
            }
            std::sort(ways, ways+n, [](const Way& a, const Way& b) { return a.worth > b.worth; });
            const float own = std::max(0.f, nearest-half-2.4f); bool found = false;
            for (int k = 0; k < 3 && !found; k++) {
                const Way& w = ways[k]; if (w.room < own+4.f) break;
                const float ramp = 3.f + std::fabs(w.off)*1.5f + std::max(0.f, fs)*.35f;
                const vec2 out = fwd*ramp + right*w.off; const float len = glm::length(out), on = clampf(w.room-ramp, 2.f, 14.f);
                if (physics.castRay(p+vec3(0,.65f,0),vec3(out.x,0,out.y)/len,len,true).hit || physics.castRay(p+vec3(out.x,.65f,out.y),vec3(fwd.x,0,fwd.y),on,true).hit) continue;
                found = true; steer = v.steerFor(clampf(std::atan2(w.off,ramp)*1.15f, -.8f, .8f));
                want = std::max(want, std::min(std::fabs(w.off) > 4.5f ? 11.f : 17.f, pursuit::followLimit(0.f, w.room+half+2.f, half, v.gripScale)));
                want = std::max(want, 3.5f);
            }
            left = left || found; if (!found && !left && !rightFree && want < 1.f) waiting = true;
        }
        (void)side;
        const bool boxed = nearest < 12.f && !left && !rightFree;
        if (driver.nudge((boxed || waiting) && dist > 20.f, fs, dt)) { waiting = false; want = std::max(want, 3.6f); }
    } else {
        // don't plough through traffic at full speed (push past slowly instead)
        for (auto& b : trafficBodies) {
            if (b.id == &v || (current && b.id == current)) continue;
            vec2 rel(b.pos.x - p.x, b.pos.z - p.z);
            float ahead = glm::dot(rel, fwd);
            if (ahead < 0 || ahead > 16.f) continue;
            if (std::fabs(glm::dot(rel, right)) > 2.1f + b.radius * 0.15f) continue; // radius is a half-length: lateral needs ~ the widths
            float theirs = std::max(0.f, glm::dot(vec2(b.vel.x, b.vel.z), fwd));
            if (direct && b.id == current) continue; // that's the one we're after
            // pass it: aim for a point beside it, on whichever side has more room (usually the oncoming lane)
            float latSide = glm::dot(rel, right) > 0 ? -1.f : 1.f;
            vec2 pass = p2 + fwd * std::max(ahead + 6.f, 10.f) + right * (latSide * 3.6f);
            vec2 tp = pass - p2;
            float pang = std::atan2(glm::dot(tp, right), glm::dot(tp, fwd));
            steer = v.steerFor(clampf(pang, -1.5f, 1.5f) * 1.1f);
            want = std::min(want, std::max(8.f, theirs + 6.f));
        }
    }
    if (responder && dist < 17.f && std::fabs(lastSeenPos.y-p.y)<3.f) { u.stuck = u.reverse = 0; vi = {0, fs > 1.5f ? 1.f : 0.f, 0, fs <= 1.5f}; return; }
    // Commit to stopping even if the suspect runs past the front bumper.
    if (direct && dist < 17.f && (!current || current->speed() < 4.f)) {
        u.stuck = u.reverse = 0;
        vi = {0, fs > 1.5f ? 1.f : 0.f, 0, fs <= 1.5f};
        return;
    }
    if (const int n = v.flatCount()) want = std::min(want, n >= 3 ? 9.f : n == 2 ? 15.f : 23.f); // on the rims
    // stuck against something: back up and turn
    if (pursuitCar && u.reverse > 0 && std::fabs(ang)<.55f && u.reverse < .65f) u.reverse = 0;
    if (u.reverse > 0) {
        u.reverse -= dt;
        const float lock = pursuitCar && std::fabs(steer)<.25f ? .65f : -steer;
        vi = {0, 0.8f, lock, false};
        return;
    }
    if ((want > 3.f || (pursuitCar && !waiting && want < 1.f && dist > 20.f)) && std::fabs(fs) < 1.f) u.stuck += dt; else u.stuck = std::max(0.f, u.stuck - dt * 2.f);
    if (pursuitCar && u.stuck > .85f && !waiting) {
        u.stuck = u.routeTimer = 0;
        bool clear = !physics.castRay(p+vec3(0,.55f,0),vec3(-fwd.x,0,-fwd.y),6.f,true).hit;
        for (const auto& b : trafficBodies) {
            if (b.id == &v || std::fabs(b.pos.y-p.y)>3.f) continue;
            vec2 rel(b.pos.x-p.x,b.pos.z-p.z);
            float d = glm::dot(rel,fwd);
            if (d < 0 && d > -6.f-b.radius && std::fabs(glm::dot(rel,right)) < 2.4f) clear = false;
        }
        if (clear) u.reverse = 1.05f;
    } else if (!pursuitCar && u.stuck > 1.6f) { u.stuck = 0; u.reverse = 1.3f; }
    if (static const bool log = getenv("BK_CHASELOG") != nullptr; log && pursuitCar && std::fmod(gameTime, 1.0) < dt) LOGI("unit %d t %.0f: %.0f m, v %.1f want %.1f ang %.2f direct %d live %d wait %d stuck %.1f leg %d/%d age %.0f at %.0f %.0f", (int)(&u - units.data()), gameTime, dist, fs, want, ang, direct, live, waiting, u.stuck, (int)u.routeAt, (int)u.route.size(), u.age, p.x, p.z);
    float err = want - fs;
    vi.steer = steer;
    vi.throttle = err > 0 ? clampf(err * 0.4f, 0.f, 1.f) : 0.f;
    vi.brake = err < -1.f ? clampf(-err * 0.3f, 0.f, 1.f) : 0.f;
    vi.handbrake = false;
    if (want < 0.5f && std::fabs(fs) < 1.f) { vi.throttle = 0; vi.brake = 0; vi.handbrake = true; }
}

void Game::copShoot(Ped& c, float dist, float dt) {
    auto wounds = injury_ai::read(c);
    if (wounds.gunArm || wounds.down) { c.pose.reload = -1; c.aiming = false; return; }
    c.fireTimer -= dt;
    if (c.fireTimer > 0 || c.pose.aim < 0.7f) return;
    if (c.gang) {
        if (c.rounds <= 0) { c.pose.reload = 0; return; } // updateCrew sees to the rest
        c.rounds--;
    }
    bool rifle = c.weapon == W_RIFLE, smg = c.weapon == W_SMG || rifle;
    c.fireTimer = rifle ? aiRng.range(0.22f, 0.55f) : (smg ? aiRng.range(0.18f, 0.4f) : aiRng.range(0.95f, 1.8f));
    const bool popped = !c.gang && !smg && c.tactic == TacPeek; // two or three in a row, then down again
    if (popped) c.fireTimer = aiRng.range(0.38f, 0.70f);
    if (c.gang && smg) c.fireTimer = c.rounds % 4 ? aiRng.range(0.09f, 0.13f) : aiRng.range(0.7f, 1.4f); // bursts
    HumanPose hold = c.pose;
    hold.aim = 1; hold.weapon = c.weapon;
    vec3 muzzle = humanMuzzle(glm::scale(glm::rotate(glm::translate(mat4(1.f), c.pos), c.yaw, vec3(0, 1, 0)), vec3(c.scale)), skeleton(c.outfit.female), hold);
    vec3 target = playerTargetPos() + vec3(0, current ? 0.6f : playerBodyHeight(), 0);
    float pspd = current ? current->speed() : glm::length(vec2(player.velocity.x, player.velocity.z));
    // accuracy settles in over the first few seconds an officer has eyes on the player
    float settle = clampf(c.seenTimer / 4.f, 0.25f, 1.f);
    float chance = clampf(0.5f - dist * 0.012f, 0.08f, 0.5f) * (pspd > 4.f ? 0.55f : 1.f) * (wantedStars >= 4 ? 1.2f : 1.f) * settle * (c.gang ? 0.55f : 1.f) * (popped ? 0.6f : c.copMove ? 0.6f : 1.f);
    float drift = std::clamp(wounds.sway * (1.f + dist * 0.15f), 0.f, 3.f);
    bool hit = aiRng.chance(chance / (1.f + drift));
    vec3 point = target;
    if (hit && !current && shotBlocked(muzzle, target)) hit = false; // into whatever they are behind
    else if (!hit) point += vec3(aiRng.range(-1.5f, 1.5f), aiRng.range(-0.8f, 1.2f), aiRng.range(-1.5f, 1.5f)) * (1.f + drift);
    vec3 dir = glm::normalize(point - muzzle);
    if (hit) {
        auto bulletDamage=[&](float amount,vec3 kick){
            const float hpBefore=playerHealth,armorBefore=playerArmor;
            hurtPlayer(amount,kick);
            if(playerHealth<hpBefore)
                player.woundStamps.record({muzzle,dir,point},hpBefore,playerHealth,playerArmor<armorBefore);
        };
        if (current) {
            damageVehicle(current, rifle ? 26.f : (smg ? 18.f : 28.f), point, dir);
            if (aiRng.chance(0.2f)) bulletDamage(smg ? 4.f : 6.f,vec3(0));
        } else {
            bulletDamage(rifle ? aiRng.range(5.f, 9.f) : smg ? aiRng.range(4.f, 7.f) : aiRng.range(6.f, 10.f), dir * 0.85f);
        }
    } else {
        RayHit h = physics.castRay(muzzle, dir, glm::length(point - muzzle) + 25.f, false, player.innerBody());
        if (h.hit) { point = h.point; bulletHit(point, h.normal, vehicleForBody(h.body) != nullptr); }
        else point = muzzle + dir * 60.f;
    }
    if (static const bool tell = getenv("BK_COPS") != nullptr; tell) LOGI("cop %u fires %.1f, tactic %d, crouch %.2f, %.0f m, %s", c.id, gameTime, (int)c.tactic, c.crouch, dist, hit ? "hit" : "miss");
    effects.muzzle(muzzle, dir, 0.8f); c.pose.kick.shoot(c.weapon, aiRng.range(-1.f, 1.f));
    effects.tracer(muzzle, point);
    peds.alarm(c.pos, 30.f);
    shotSound(rifle ? 4 : (smg ? 2 : 1), muzzle);
    bulletPass(muzzle, point);
}

void Game::finishBust() {
    vec3 at = world.data.spawnPos;
    { float best = 1e9f; for (auto& l : world.data.landmarks) if (float d = glm::length(l.pos - player.position()); l.type == LandmarkType::Police && d < best) { best = d; at = l.pos + vec3(0, 0.2f, 2.f); } } // the nearest
    RayHit h = physics.castRay(at + vec3(0, 30, 0), vec3(0, -1, 0), 60, true);
    if (h.hit) at.y = h.point.y + 0.05f;
    player.teleport(at, 0);
    int fine = std::min(money, 100 + 150 * wantedStars);
    money -= fine;
    playerArmor = 0; arsenal.sidearm();
    grenades.clear();
    bustedTimer = -1; bustTackled = false;
    spikes.clear();
    clearWanted(nullptr);
    // the units on scene go home
    for (auto& u : units) u.mode = PoliceUnit::Leave;
    int kept = 0; for (int w = W_FIST + 1; w < W_COUNT; w++) kept += arsenal.owned[w];
    LOGI("Arrested: fined $%d, %d weapons kept", fine, kept);
    showToast("Released from Police HQ. Fine: $" + std::to_string(fine), 5.f);
}

void Game::updatePolice(float dt) {
    vec3 pp = playerTargetPos();
    crimeCooldown -= dt; ramCooldown -= dt;

    // A shop report is a snapshot. Discovery sends units to the shop, never to the getaway car.
    auto& incident = traffic.security.shop;
    if (incident.active() && incident.store < int(world.data.landmarks.size())) {
        const auto& place = world.data.landmarks[incident.store];
        incident.noticeOutfit(player.outfit.hat != HAT_NONE, player.outfit.shades);
        const bool localCall = incident.loud && traffic.reports.pending.stars &&
            glm::length(traffic.reports.scene - place.pos) < 20.f;
        if (localCall) {
            // A local 911 call shares the robbery delay. Keep unrelated incidents independent.
            traffic.reports.pending.delay = std::max(traffic.reports.pending.delay, incident.remaining);
        }
        if (incident.tick(dt) && wastedTimer < 0 && bustedTimer < 0) {
            if (mission.active && !mission.lesson && dispatch::hold(mission, mission.place == incident.store)) {
                traffic.reports.record(place.pos, 1, 25.f);
            } else {
                const bool lender = place.type == LandmarkType::Payday && !place.pay.empty() && !wantedStars;
                const int response = training() ? 1 : place.type==LandmarkType::Payday || commercial(place) ?
                    (incident.desk ? 3 : 2) : incident.cashTake>2500 ? 2 : 1;
                if (lender) traffic.reportedLender = incident.store;
                forceWanted(localCall ? std::max(response, traffic.reports.pending.stars) : response,
                            lender ? place.pay[Landmark::PFrontOut] : place.pos);
                if (localCall) wantedHeat = std::max(wantedHeat, traffic.reports.pending.heat);
                showToast("Store reported / " + incident.description(), 4.f);
            }
        }
    }
    // ---- crimes noticed this frame
    if (peds.copsRunOver > 0) reportCrime(90.f * peds.copsRunOver, 2, pp);
    else if (peds.runOverKilled > 0) reportCrime(45.f * peds.runOverKilled, 1, pp);
    else if (peds.runOverByPlayer > 0) reportCrime(20.f * peds.runOverByPlayer, 1, pp);

    auto& reports = traffic.reports;
    if (wastedTimer >= 0 || bustedTimer >= 0 || wantedStars) {
        reports.pending = {};
        reports.cancelCall();
    }
    if (reports.pending.stars) {
        bool nearJob = false;
        if (mission.active && mission.stage > 0 && mission.place >= 0) {
            vec3 center = placeCenter(mission.place);
            if (mission.type == MissionType::Takedown) {
                if (mission.stage == 1 && missionCarAlive()) center = mission.car->position();
                else if (Ped* target = peds.find(mission.target)) center = target->pos;
            }
            nearJob = glm::length(pp - center) < 150.f;
        }
        reports.held = dispatch::hold(mission, nearJob);
        if (reports.pending.ready(dt, reports.held)) {
            forceWanted(reports.pending.stars, reports.scene);
            wantedHeat = std::max(wantedHeat, reports.pending.heat);
            reports.pending = {};
            showToast("Police dispatched", 2.f);
        }
    }

    starGap = std::max(0.f, starGap - dt);
    if (wantedStars > 0 && starsDue > wantedStars && starGap <= 0) { wantedStars++; starGap = pace::STAR_GAP; wantedHeat = std::max(wantedHeat, STAR_HEAT[wantedStars]); }
    // ---- can any officer see the player?
    losTimer -= dt;
    const bool freshSight = losTimer <= 0;
    if (freshSight) {
        losTimer = 0.2f;
        officerSees = false;
        reports.seeingCars.clear();
        vec3 chest = pp + vec3(0, current ? 0.8f : 1.2f, 0);
        for (auto& c : peds.peds) {
            if (!c.cop || !c.alive()) continue;
            float d = glm::length(c.pos - pp);
            const bool down = c.state == Ped::Down; // knocked over is not blind: close by they still see who did it
            bool sees = d < (down ? 14.f : dispatch::foot) && lineOfSight(c.pos + vec3(0, down ? 0.5f : 1.6f - 0.6f * c.pose.crouch, 0), chest);
            c.seenTimer = sees ? c.seenTimer + 0.2f : 0.f;
            c.blind = sees ? 0.f : c.blind + 0.2f;
            if (sees) officerSees = true;
            if (down) c.seenTimer = 0; // but not up to shooting
        }
        for (auto& u : units)
            if (u.car && u.inCar > 0 && glm::length(u.car->position() - pp) < dispatch::cruiser && lineOfSight(u.car->position() + vec3(0, 1.3f, 0), chest)) {
                officerSees = true;
                reports.seeingCars.push_back(u.car->bodyId().GetIndexAndSequenceNumber());
            }
    }
    if (static const char* e = getenv("BK_SEEN"); e && gameTime < atof(e) && wantedStars > 0) officerSees = true; // debug: in plain view up to this second
    updateHeli(dt);
    if (freshSight && incident.active() && incident.store < int(world.data.landmarks.size()) && incident.outside && officerSees && current && !incident.vehicleRecognized &&
        glm::length(current->position() - world.data.landmarks[incident.store].pos) < 38.f) {
        const vec3 colour = current->paint;
        const char* shade = std::max({colour.x,colour.y,colour.z}) < .09f ? "dark" :
            std::min({colour.x,colour.y,colour.z}) > .65f ? "light" :
            colour.x > colour.y*1.6f && colour.x > colour.z*1.6f ? "reddish" :
            colour.z > colour.x*1.6f && colour.z > colour.y*1.6f ? "blue" : "";
        incident.spotVehicle(current->bodyId().GetIndexAndSequenceNumber(), std::string(shade) + " " + current->def.name);
    }
    if(bustedTimer>=0||wastedTimer>=0)policeRadio.reset();
    else policeRadio.observe(wantedStars>0,officerSees,current?current->speed()*2.236936f:0.f,dt,
        dispatchGround(pp),[&]{return dispatchStreet(pp);});
    copsSeePlayer = officerSees || (heli.active && heli.crash < 0 && heli.sees && wantedStars > 0);
    const bool seenNow = copsSeePlayer; if (seenNow) { sightHold = dispatch::Radio::sightGrace; lastSeenSpeed = current ? current->speed() : 0.f; if (const vec3 v = current ? current->velocity() : player.velocity; glm::length(vec2(v.x, v.z)) > 2.f) lastSeenWay = glm::normalize(vec2(v.x, v.z)); if ((edgeCheck -= dt) <= 0) { edgeCheck = 0.4f; lastSeenEdge = roadAt(pp); } }
    else if (sightHold > 0) { sightHold -= dt; copsSeePlayer = wantedStars > 0 && wantedSpotted; }
    if (wantedStars > 0) {
        if (static const bool trace = getenv("BK_POLICE_TRACE") != nullptr; trace && copsSeePlayer && unseenTime > 2.f && wantedSpotted) {
            float age = 999; bool foot = false; for (auto& u : units) if (u.car && glm::length(u.car->position() - pp) < 130.f && lineOfSight(u.car->position() + vec3(0, 1.3f, 0), pp + vec3(0, 1, 0))) age = std::min(age, u.age);
            for (auto& c : peds.peds) if (c.cop && c.unit < 0 && c.seenTimer > 0) foot = true;
            LOGI("found again: %.1f s out of sight of %.0f, newest car in view sent %.0f s ago%s", unseenTime, searchFor(wantedStars, true), age, foot ? ", beat cop" : "");
        }
        if (copsSeePlayer) { if (seenNow) lastSeenPos = pp; unseenTime = 0; wantedSpotted = true; } // a few seconds behind a bend are not losing him, but nobody knows better than where he was
        else {
            unseenTime += dt;
            if (!wantedSpotted) {
                // Keep the reported location until another witness or officer updates it.
                if (unseenTime > searchFor(wantedStars, false)) clearWanted("The cops gave up looking");
            } else if (unseenTime > searchFor(wantedStars, true)) clearWanted("You lost the cops");
        }
    }

    if (dev.quiet || dev.freezeWanted) {
        int hold=dev.quiet ? 0 : dev.fixedStars;
        if (!hold) { if(wantedStars) clearWanted(nullptr); reports.pending={}; reports.cancelCall(); }
        else {
            if(!wantedStars) forceWanted(hold,pp);
            wantedStars=starsDue=hold; wantedHeat=STAR_HEAT[hold];
            unseenTime=std::min(unseenTime,searchFor(hold,wantedSpotted)-.5f);
        }
    }
    // ---- send units
    int active=0, assigned=0, swats=0;
    const vec3 known=copsSeePlayer ? pp : lastSeenPos;
    for (auto& u : units) {
        if (u.swat) swats++;
        if (u.block || u.foot) continue;
        bool crewNearby=false, crewAlive=false;
        for (auto id : u.cops) if (id) if (Ped* c=peds.find(id); c && c->alive()) {
            crewAlive=true;
            crewNearby |= glm::length(c->pos-known)<110.f;
        }
        const bool staffed=u.car && !u.car->wrecked && u.car!=current && u.inCar>0;
        const bool ready=u.mode!=PoliceUnit::Leave || (staffed && u.inCar==u.seats);
        if (!ready || (!staffed && !crewAlive)) continue;
        assigned++;
        if ((staffed && glm::length(u.car->position()-known)<210.f && u.wedged<6.f) || crewNearby) active++;
    }
    int want = std::min(wantedStars, traffic.maxCars >= 24 ? 5 : 3);
    if (wantedStars == 1 && traffic.reportedLender >= 0 && incident.loud && !wantedSpotted) want = 2;
    unitSpawnTimer -= dt;
    const bool send = police_spawn::allowed(policeAsk(pp));
    peds.beatHeld = wantedStars > 0 && !copsSeePlayer; // nor does a beat cop stroll into the street he is hiding in
    // Permit one relief unit if existing crews are too distant or stalled.
    // Keep the hard cap bounded, including units still making their way here.
    if (wantedStars > 0 && active < want &&
        assigned < want + (wantedStars>=2 ? 1 : 0) && unitSpawnTimer <= 0 && send) {
        bool swat = wantedStars >= 5 && swats < (traffic.maxCars >= 24 ? 2 : 1); // 5 stars: armoured vans first
        const auto area = district_life::area(world.data.districtAt(lastSeenPos.x,lastSeenPos.z),lastSeenPos.x,lastSeenPos.z);
        unitSpawnTimer = spawnPoliceUnit(pp, swat) ? pace::UNIT_GAP * (lastSeenSpeed > 15.f ? std::min(1.f, district_life::at(area,hour).dispatch) : district_life::at(area,hour).dispatch) : 0.8f; // a chase on the move is answered everywhere alike
    }
    updateBeat(dt);
    // roadblocks from 3 stars when the player is making a run for it in a car
    roadblockTimer -= dt;
    bool anyBlock = false;
    for (auto& u : units) anyBlock |= u.block;
    if (wantedStars >= 3 && current && current->speed() > 14.f && roadblockTimer <= 0 && !anyBlock && copsSeePlayer)
    {
        bool ok = spawnRoadblock(pp, current->velocity());
        roadblockTimer = ok ? 45.f - 5.f * wantedStars : 2.f;
        static const bool trace = getenv("BK_POLICE_TRACE") != nullptr;
        if (trace && !ok) LOGI("roadblock: no straight road ahead of %.0f,%.0f", pp.x, pp.z);
    }
    // spike strips
    crossSpikes(dt);
    for (size_t i = 0; i < spikes.size();) {
        SpikeStrip& sk = spikes[i];
        sk.life -= dt;
        if (sk.life <= 0 || glm::length(sk.a - pp) > 300.f) { spikes[i] = spikes.back(); spikes.pop_back(); } else i++;
    }

    // ---- units
    // a player who points a gun at them gets treated as armed for a while (no flip-flopping between cuffs and guns)
    armedSeen -= dt; shotAgo = fireHold > 0.7f && arsenal.current != W_FIST ? 0.f : shotAgo + dt;
    if (!current && arsenal.current != W_FIST && arsenal.def().slot != armory::Slot::Throwable && (aimingNow() || fireHold > 0)) armedSeen = 6.f;
    updateOrders(dt);
    for (size_t ui_ = 0; ui_ < units.size(); ui_++) {
        PoliceUnit& u = units[ui_];
        u.age += dt;
        if (u.car && (u.car->wrecked || u.car == current)) {
            if (u.car == current) policeCarTaken(u.car);
            else { u.car = nullptr; u.inCar = 0; } // burned with the car
        }
        if (u.mode == PoliceUnit::Leave && wantedStars > 0 && u.car && u.inCar == u.seats) u.mode = PoliceUnit::Chase; // back on duty
        if (u.block) {
            // the roadblock breaks up once the player is past it, on foot close by, gone, or the heat is off
            u.blockTimer += dt;
            float past = glm::dot(vec2(pp.x - u.blockPos.x, pp.z - u.blockPos.z), u.blockDir);
            float bd = glm::length(vec2(pp.x - u.blockPos.x, pp.z - u.blockPos.z));
            if (wantedStars == 0 || past > 25.f || (!current && bd < 30.f) || bd > 240.f || u.blockTimer > 70.f || !u.car) u.block = false;
        }
        auto animateSeat = [&](Ped& officer, int k, bool entering, vec3 door) {
            officer.transfer = SeatTransfer::make(*u.car, k, officer.pos, officer.yaw, entering, pace::SEAT_COP + (k & 1) * 0.22f);
            if (!entering) officer.pos = vec3(officer.transfer.threshold.x, officer.pos.y, officer.transfer.threshold.z);
            officer.copMove = 0;
            officer.aiming = false; officer.settle = aiRng.range(0.45f, 1.1f);
        };
        // doors: open while someone is getting in or out, and left standing open while they are busy
        if (u.car && u.mode != PoliceUnit::Chase)
            for (int k = 0; k < 2; k++) {
                Ped* c = u.cops[k] ? peds.find(u.cops[k]) : nullptr;
                if (!c) continue;
                if (c->transfer.remaining > 0) {
                    u.car->openDoor(k, !c->transfer.entering || c->transfer.doorWanted());
                    c->transfer.handle = u.car->doorHandle(k, alpha); c->transfer.hasHandle = true;
                }
            }
        // officers leave the car near the player
        if (u.mode == PoliceUnit::Chase && u.car && wantedStars > 0) {
            float d = glm::length(u.car->position() - pp);
            bool slowTarget = !current || current->speed() < 4.f;
            const bool attend = traffic.reportedLender >= 0 && !wantedSpotted && !copsSeePlayer &&
                glm::length(u.car->position() - lastSeenPos) < 31.f && u.car->speed() < 1.2f &&
                !std::any_of(units.begin(), units.end(), [](const auto& other) {
                    return other.car && !other.block && other.mode == PoliceUnit::OnFoot;
                });
            // Stuck in the queue with him in plain view, or known to be just up the road: they run the rest.
            const vec3 known = copsSeePlayer ? pp : lastSeenPos; const float far_ = glm::length(vec2(u.car->position().x - known.x, u.car->position().z - known.z));
            if (!u.block && slowTarget && far_ < 60.f && u.car->speed() < 1.2f && (copsSeePlayer || unseenTime < 20.f)) u.mired += dt; else u.mired = std::max(0.f, u.mired - dt * 2.f);
            const bool onFoot = u.mired > 2.5f;
            if (attend || onFoot || street_motion::deploy(d, u.car->speed() - 1.6f, slowTarget, copsSeePlayer)) for (int k = 0; k < std::min(u.seats, 2); k++) u.car->openDoor(k, true); // hand on the door before it has stopped
            if (attend || onFoot || street_motion::deploy(d, u.car->speed(), slowTarget, copsSeePlayer)) u.exitDelay += dt; else u.exitDelay = 0;
            if (u.exitDelay >= 0.45f) {
                u.exitDelay = u.mired = 0;
                for (int k = 0; k < u.seats; k++) {
                    vec3 side = u.car->rotation() * vec3((k & 1 ? -1.f : 1.f) * (u.car->def.size.x * 0.5f + 0.7f), 0, (k < 2 ? 0.3f : -1.6f) * (k & 1 ? 0.8f : 1.f));
                    const vec3 face = attend || onFoot ? known : pp;
                    float yaw = std::atan2(face.x - u.car->position().x, face.z - u.car->position().z);
                    u.cops[k] = peds.spawnCop(u.car->position() + side + vec3(0, -0.45f, 0), yaw, u.weapon, (int)ui_, u.swat);
                    if (Ped* officer = peds.find(u.cops[k])) animateSeat(*officer, k, false, officer->pos);
                }
                u.inCar = 0;
                u.mode = PoliceUnit::OnFoot;
                if (getenv("BK_STREET_TRACE")) LOGI("deploy t=%.2f %s%.0f m off, car %.1f %.1f yaw %.0f player %.1f %.1f", gameTime, onFoot ? "stuck, " : attend ? "to the door, " : "", d, u.car->position().x, u.car->position().z, std::atan2(u.car->forward().x, u.car->forward().z) * 57.3f, pp.x, pp.z);
            }
        }
        // officers on foot
        int alive = 0, boarding = 0;
        for (int k = 0; k < u.seats; k++) {
            if (!u.cops[k]) continue;
            Ped* c = peds.find(u.cops[k]);
            if (!c || c->state == Ped::Dead) { u.cops[k] = 0; continue; }
            alive++;
            if (c->state != Ped::Police) continue; // knocked down
            float d = glm::length(c->pos - pp);
            if (c->transfer.remaining > 0) continue;
            c->tackleCooldown -= dt;
            if (grapple.cop == c->id && (grapple.on || (bustedTimer >= 0 && bustTackled))) continue; // busy: game_grapple.cpp
            if (c->diveT >= 0) {
                // mid-tackle: did he get the player?
                c->aiming = false; c->copMove = 0;
                if (!opts.god && c->diveT > 0.05f && c->diveT < 0.5f && !current && wantedStars > 0 && bustedTimer < 0 && wastedTimer < 0 &&
                    !grapple.on && grapple.grace <= 0 && !tumble.down && tackleLands(*c)) startGrapple(*c);
                continue;
            }
            if (u.pulling) continue; // at a traffic stop: game_road.cpp has them
            if (traffic.reportedLender >= 0 && !wantedSpotted && wantedStars && !u.block && c->seenTimer <= 0 && u.car && u.mode == PoliceUnit::OnFoot) {
                c->goal = lastSeenPos;
                c->goal.x += (k & 1 ? 1.f : -1.f) * 1.35f;
                c->copMove = glm::length(c->pos - c->goal) > 1.6f ? 1 : 0;
                c->aiming = false; c->settle = 0; continue;
            }
            if (shotAgo < 3.f && lethalForce()) c->settle = std::min(c->settle, 0.1f); // no time for that
            if (c->settle > 0 && wantedStars > 0) { // out of the car: a look at what there is, the gun up if it calls for that, and only then off
                c->settle -= dt; c->copMove = 0; c->tactic = TacNone; c->aimYaw = std::atan2(pp.x - c->pos.x, pp.z - c->pos.z); c->aiming = wantedStars >= 3 || armedSeen > 0;
                if (!c->aiming) c->yaw += wrapAngle(c->aimYaw - c->yaw) * expDecay(5.f, dt);
                continue;
            }
            auto wounds = injury_ai::read(*c);
            injury_ai::Movement<Ped> movement{*c, wounds};
            if (injury_ai::disengage(*c, wounds, pp, false)) continue;
            if (u.block && u.car) {
                // hold the line behind the car; fire at the player's car as it comes in
                vec3 fwd(u.blockDir.x, 0, u.blockDir.y), rt(-fwd.z, 0, fwd.x);
                vec3 post = u.car->position() + fwd * 2.6f + rt * ((k ? 1.f : -1.f) * 1.4f);
                c->goal = post;
                c->copMove = glm::length(vec2(c->pos.x - post.x, c->pos.z - post.z)) > 0.6f ? 1 : 0;
                c->tactic = TacNone;
                c->aimYaw = std::atan2(pp.x - c->pos.x, pp.z - c->pos.z);
                c->aiming = true;
                bool fire = c->seenTimer > 0 && d < 55.f && (wantedStars >= 3 || armedSeen > 0);
                c->crouch = fire ? 0.f : 0.5f;
                if (fire) copShoot(*c, d, dt);
                continue;
            }
            vec3 door = u.car ? u.car->position() + u.car->rotation() * vec3((k & 1 ? -1.f : 1.f) * (u.car->def.size.x * 0.5f + 0.7f), -0.4f, k < 2 ? 0.f : -1.6f) : vec3(0);
            bool getBackIn = u.car && (wantedStars == 0 || (current && current->speed() > 5.f && d > 19.f));
            if (getBackIn) {
                c->aiming = false; c->tactic = TacNone; c->crouch = 0;
                c->goal = door;
                c->copMove = wantedStars > 0 || (event.kind == StreetEvent::Stop && event.stage == 1 && u.car == event.other) ? 1 : 2;
                if (c->transfer.entering) {
                    peds.remove(u.cops[k]); u.cops[k] = 0; u.inCar++; alive--;
                } else if (glm::length(c->pos - door) < 1.25f) animateSeat(*c, k, true, door);
                else boarding++;
                continue;
            }
            c->transfer.entering = false;
            if (wantedStars == 0) { c->aiming = false; c->copMove = 0; c->tactic = TacNone; c->crouch = 0; continue; } // no car: just stand there
            bool sees = c->seenTimer > 0;
            // an officer working from cover keeps at it for a while even when he can't see the player from behind it
            bool engaged = sees || (c->tactic != TacNone && c->blind < 5.f);
            // 1 or 2 stars: they only shoot back; 3+: on sight
            bool threat = lethalForce();
            bool shoot = engaged && (d < 34.f || (d < 62.f && shotAgo < 5.f)) && threat && !grapple.on; // nobody runs at a man who is shooting
            if (shoot) {
                copCombat(*c, d, pp, dt);
            } else if (copOrders(*c, d, pp, u.car ? door - glm::normalize(vec3(pp.x - door.x, 0.001f, pp.z - door.z)) * 0.25f : c->pos, u.car != nullptr, sees, dt)) {
            } else {
                // close in (to cuff or tackle at 1-2 stars), or head for where the player was last seen
                c->tactic = TacNone; c->crouch = 0;
                c->aiming = false;
                float pspd = glm::length(vec2(player.velocity.x, player.velocity.z));
                vec3 lead = pp + vec3(player.velocity.x, 0, player.velocity.z) * std::min(0.6f, d / 10.f);
                c->goal = sees ? (current ? pp : lead) : lastSeenPos;
                c->copMove = d > (grapple.on ? 2.2f : 1.1f) ? (sees && !current && d < 30.f ? 3 : 1) : 0;
                if (d < 6.f && !sees) c->copMove = 2;
                // a running player gets tackled
                if (!current && !tumble.down && wantedStars <= 2 && sees && pspd > 2.5f && d < 2.6f && grapple.onFoot > 2.5f && grapple.grace <= 0 && !grapple.on && c->tackleCooldown <= 0 && bustedTimer < 0 && wastedTimer < 0) {
                    vec3 aim = pp + vec3(player.velocity.x, 0, player.velocity.z) * 0.2f - c->pos; aim.y = 0;
                    if (glm::length(aim) > 0.05f) {
                        aim = glm::normalize(aim);
                        c->yaw = std::atan2(aim.x, aim.z);
                        c->vel = aim * pace::DIVE;
                        c->diveT = 0; c->dive = 0;
                        c->tackleCooldown = 3.5f;
                        c->copMove = 0;
                    }
                }
            }
        }
        if (u.mode == PoliceUnit::OnFoot && u.car && alive == 0 && u.inCar > 0 && !u.pulling) u.seats = u.inCar, u.mode = wantedStars > 0 ? PoliceUnit::Chase : PoliceUnit::Leave;
        if (u.mode == PoliceUnit::OnFoot && u.car && u.inCar == u.seats) u.mode = wantedStars > 0 ? PoliceUnit::Chase : PoliceUnit::Leave;
        if (u.mode == PoliceUnit::Leave && u.car && u.inCar > 0) {
            u.wanderTimer -= dt;
            if (u.wanderTimer <= 0 || glm::length(vec2(u.wander.x - u.car->position().x, u.wander.z - u.car->position().z)) < 15.f) {
                // drive off somewhere away from the player
                vec3 away = u.car->position() - pp; away.y = 0;
                if (glm::length(away) < 1.f) away = vec3(1, 0, 0);
                u.wander = u.car->position() + glm::normalize(away) * 300.f + vec3(aiRng.range(-150, 150), 0, aiRng.range(-150, 150));
                if (u.patrol) { // cruise around the player's part of town instead
                    for (int tries = 0; tries < 20; tries++) {
                        const RoadNode& n = world.data.nodes[aiRng.next() % world.data.nodes.size()];
                        float dn = glm::length(n.pos - vec2(pp.x, pp.z));
                        if (dn > 40.f && dn < 190.f) { u.wander = vec3(n.pos.x, 0, n.pos.y); break; }
                    }
                }
                u.wanderTimer = 20.f;
                u.route.clear();
            }
        }
        (void)boarding;
    }
    if (static const bool tell = getenv("BK_COPS") != nullptr; tell) { // debug: what the officers on foot are up to, ten times a second
        static float say = 0; if ((say += dt) > 0.1f) { say = 0; for (auto& c : peds.peds) if (c.cop && c.unit >= 0 && glm::length(c.pos - pp) < 60.f)
            LOGI("cop %u t %.1f state %d seat %.2f settle %.2f d %.1f go %.2f way %d tactic %d aim %.2f hp %.0f stars %d", c.id, gameTime, (int)c.state, c.transfer.remaining, c.settle, glm::length(c.pos - pp), c.going, c.copMove, (int)c.tactic, c.pose.aim, c.health, wantedStars); }
    }
    // despawn units far away (and their officers); forget empty ones
    for (size_t i = 0; i < units.size();) {
        PoliceUnit& u = units[i];
        float d = u.car ? glm::length(u.car->position() - pp) : 0.f;
        // Wedged for good where nobody is looking: that car is out of it, and another one comes by a better street.
        if (u.car && u.mode == PoliceUnit::Chase && !u.block && wantedStars > 0 && u.car->speed() < 1.f && d > 40.f) u.wedged += dt; else u.wedged = std::max(0.f, u.wedged - dt * 3.f);
        bool gaveUp = false;
        if (u.wedged > 6.f && d > 45.f && police_spawn::allowed(policeAsk(pp))) {
            const vec3 eye(cam.pos), r = u.car->position() + vec3(0, 1.f, 0) - eye;
            gaveUp = glm::dot(glm::normalize(r), cam.forward) < 0.45f || !lineOfSight(eye, u.car->position() + vec3(0, 1.f, 0));
            if (gaveUp) unitSpawnTimer = std::min(unitSpawnTimer, 0.4f);
        }
        bool tooFar = gaveUp || u.car && d > (u.mode == PoliceUnit::Leave && !u.patrol ? 170.f : 280.f);
        if (tooFar) {
            for (auto id : u.cops) if (id) peds.remove(id);
            eraseVehicle(u.car);
            u.car = nullptr;
            for (auto& id : u.cops) id = 0;
        }
        bool anyCop = false;
        for (auto id : u.cops) if (id && peds.find(id)) anyCop = true;
        if (!u.car && !anyCop) {
            // leave the officer ids valid for the others: units are only referenced by index on the cops, unused here
            units.erase(units.begin() + i);
        } else i++;
    }

    // ---- busted (1-2 stars: an officer gets hold of you)
    if (wantedStars > 0 && wantedStars <= 2 && wastedTimer < 0 && bustedTimer < 0 && !grapple.on) {
        bool grabbed = false;
        for (auto& c : peds.peds) {
            if (!c.cop || c.state != Ped::Police) continue;
            float d = glm::length(vec2(c.pos.x - pp.x, c.pos.z - pp.z));
            if (!current && !tumble.down && d < 1.5f && glm::length(vec2(player.velocity.x, player.velocity.z)) < 2.5f) grabbed = true;
            if (current && d < 3.2f && current->speed() < 1.f) grabbed = true;
        }
        bustTimer = grabbed ? bustTimer + dt : std::max(0.f, bustTimer - dt * 2.f);
        if (opts.god || grapple.grace > 0) bustTimer = 0;
        if (bustTimer > bustLimit()) {
            if (current) exitVehicle();
            fenceBag = {};
            traffic.security.shop = {};
            bustedTimer = 4.f; bustTackled = false;
            bustTimer = 0;
            if (audioOk) audio.playUI(Sfx::Handbrake, 1.f, 1.35f); // handcuffs
        }
    }
    if (bustedTimer >= 0) {
        bustedTimer -= dt;
        if (bustedTimer < 0) finishBust();
    }
}

// Light bars: flashing red / blue on pursuing cars; the nearest one lights the street at night.
void Game::renderSirens(Lighting& L) {
    float t = (float)gameTime;
    float bestD = 1e9f; vec3 bestP(0); bool red = false;
    for (auto& e : vehicles) {
        if (!e.police) continue;
        Vehicle* v = e.v.get();
        bool on = false;
        for (auto& u : units) if (u.car == v && wantedStars > 0 && u.mode != PoliceUnit::Leave) on = true;
        on |= stop.phase > 0 && stop.car == v;
        on |= event.other == v && (event.kind == StreetEvent::Stop || event.kind == StreetEvent::Chase);
        if (!on || v->wrecked) continue;
        vec3 bar = v->def.lightBar;
        int phase = (int)(t * 6.f) % 4; // R R B B pattern with a gap
        bool rOn = phase == 0 || phase == 1, bOn = phase == 2 || phase == 3;
        vec3 p = v->interpPosition(alpha);
        quat q = v->interpRotation(alpha);
        for (int k = 0; k < 2; k++) {
            if (!(k == 0 ? rOn : bOn)) continue; // the lens itself is part of the car
            mat4 m = v->bodyMatrix(alpha) * glm::translate(mat4(1.f), bar + vec3(k == 0 ? -0.32f : 0.32f, 0, 0)) *
                     glm::scale(mat4(1.f), vec3(0.585f, 0.110f, 0.245f));
            InstanceData inst = makeInstance(m, cam.pos);
            inst.color = k == 0 ? vec4(1.f, 0.05f, 0.08f, 1) : vec4(0.1f, 0.25f, 1.f, 1);
            inst.params.x = 3.2f;
            renderer->draw(cube, inst, false);
        }
        float d = glm::length(p - vec3(cam.pos));
        if (d < bestD) { bestD = d; bestP = q * (bar + vec3(0, 0.35f, 0)) + p; red = rOn; }
    }
    // the street-lighting flash, only when no explosion or gunfire is using the light this frame
    if (bestD < 60.f && L.pointRadius <= 0.f) {
        float night = saturate(L.cityLights);
        if (night > 0.05f) {
            L.pointPos = bestP;
            L.pointColor = (red ? vec3(0.85f, 0.10f, 0.10f) : vec3(0.12f, 0.24f, 0.95f)) * night; // tints what is near, doesn't paint it
            L.pointRadius = 15.f;
        }
    }
}

// Five stars under the money; they flash while the cops have lost sight of you.
void Game::drawWantedHud(float x, float y, float s) {
    if (stop.phase && !wantedStars && bustedTimer < 0 && wastedTimer < 0) {
        if (!current) y += 84 * s; // clear the on-foot weapon and ammo lines
        const bool issuing = stop.phase == 2 && stop.still > 0;
        const char* label = issuing ? "CHECKING DETAILS" : stop.phase == 2 ? "WAIT FOR OFFICER" :
                            stop.still > 0 ? "STAY STOPPED" : current ? "PULL OVER" : "STAND STILL";
        float w = ui::textWidth(label, 20 * s) + 24 * s;
        ui::rect(x - w, y, w, 38 * s, vec4(0.02f, 0.04f, 0.08f, 0.85f));
        vec4 tint = issuing ? vec4(0.45f, 0.85f, 1.f, 1.f) : vec4(1.f, 0.82f, 0.35f, 1.f);
        ui::text(x - 12 * s, y + 6 * s, label, 20 * s, tint, 2);
        if (issuing) ui::rect(x - w, y + 34 * s, w * saturate(stop.still / stop_rules::ticketSeconds), 4 * s, tint);
        return;
    }
    if (wantedStars <= 0 && bustedTimer < 0) {
        auto& d = traffic.reports;
        if (!d.pending.stars && !d.caller) return;
        bool pending = d.pending.stars > 0;
        const char* label = !pending ? "CALLING 911" : d.held ? "REPORT FILED" : "DISPATCHING";
        float fraction = pending ? (d.held ? 1.f : saturate(1.f - d.pending.delay/4.f)) : d.progress;
        ui::rect(x-184*s,y,184*s,34*s,vec4(0,0,0,0.8f));
        ui::text(x-8*s,y+5*s,label,19*s,vec4(1,0.8f,0.35f,1),2);
        ui::rect(x-184*s,y+30*s,184*s*saturate(fraction),4*s,vec4(1,0.7f,0.2f,1));
        return;
    }
    float r = 15 * s, gap = 34 * s;
    bool blink = !copsSeePlayer && wantedSpotted && wantedStars > 0;
    float a = blink ? 0.45f + 0.55f * (0.5f + 0.5f * std::sin((float)gameTime * 9.f)) : 1.f;
    for (int i = 0; i < 5; i++) {
        float cx = x - r - (4 - i) * gap, cy = y + r;
        bool filled = i < wantedStars;
        vec4 col = filled && !wantedSpotted ? vec4(0.62f, 0.64f, 0.68f, 0.9f) : filled ? vec4(1.f, 0.92f, 0.55f, a) : vec4(0.f, 0.f, 0.f, 0.35f);
        vec2 pts[10];
        for (int k = 0; k < 10; k++) {
            float ang = -PI * 0.5f + k * PI / 5.f;
            float rr = k % 2 == 0 ? r : r * 0.45f;
            pts[k] = vec2(cx + std::cos(ang) * rr, cy + std::sin(ang) * rr);
        }
        if (filled) // dark outline
            for (int k = 0; k < 10; k++) ui::triangle(vec2(cx, cy), (pts[k] - vec2(cx, cy)) * 1.18f + vec2(cx, cy), (pts[(k + 1) % 10] - vec2(cx, cy)) * 1.18f + vec2(cx, cy), vec4(0, 0, 0, 0.6f * a));
        for (int k = 0; k < 10; k++) ui::triangle(vec2(cx, cy), pts[k], pts[(k + 1) % 10], col);
    }

    if (wantedStars <= 0 || bustedTimer >= 0 || wastedTimer >= 0) return;
    // Losing sight is what matters, even with a cruiser just around the corner.
    char label[40] = "IN SIGHT";
    vec4 tint(1.f, 0.42f, 0.34f, 1.f);
    float remaining = 1.f;
    if (!copsSeePlayer) {
        const float limit = searchFor(wantedStars, wantedSpotted);
        remaining = std::clamp(1.f - unseenTime / limit, 0.f, 1.f);
        const int seconds = std::max(1, int(std::ceil(limit - unseenTime)));
        std::snprintf(label, sizeof(label), "%s  %dS", wantedSpotted ? "OUT OF SIGHT" : "REPORTED", seconds);
        tint = wantedSpotted ? vec4(0.35f, 1.f, 0.83f, 1.f) : vec4(1.f, 0.8f, 0.35f, 1.f);
    }
    const float width = std::max(5 * gap, ui::textWidth(label, 18 * s) + 20 * s);
    const float top = y + 36 * s;
    ui::rect(x - width, top, width, 34 * s, vec4(0.02f, 0.04f, 0.08f, 0.82f));
    ui::text(x - 10 * s, top + 5 * s, label, 18 * s, tint, 2);
    if (!copsSeePlayer && remaining > 0)
        ui::rect(x - width, top + 30 * s, width * remaining, 4 * s, tint);
}
