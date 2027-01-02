#include "game/street_rules.h"
#include "game/road_guidance.h"
#include "game/street_awareness.h"
#include "game/traffic.h"
#include "game/passability.h"
#include "game/district_life.h"
#include "game/vehicle.h"
#include <cstring>
#include <map>
#include <queue>
#include "builder/coupling.h"

// Avenues (20 m) have two lanes a side and one in the middle to turn left from, streets (14 m) one lane with a metre to spare beside the parked cars.
// Map paint and drivers share the same directional counts, including asymmetric roads.
static const builder::coupling::Profile* painted(const RoadEdge& e) {
    if (e.kind) for (const auto& p : builder::coupling::palette) if (p.id == e.kind) return &p;
    return nullptr;
}

int TrafficSystem::lanes(int edge, int from) const {
    const auto& e = world->edges[edge];
    if (e.ring) return 1;
    if (auto p = painted(e)) return from == e.b && p->reverse ? p->reverse : p->forward;
    if (e.oneWay) return std::max(1, int(e.lanes));
    return e.width >= 16.f && e.type != RoadType::Dirt ? 2 : 1;
}

static int receivingLane(int count, int current, int turn) {
    if (count == 1) return 1;
    return turn > 0 ? 0 : turn < 0 ? count-1 : std::clamp(current,0,count-1);
}

static float laneOffset(const RoadEdge& e, int k, int from) {
    if (auto p = painted(e)) {
        if (p->forward + p->reverse == 3 && p->reverse)
            return (from == e.a ? p->forward : p->reverse) == 1 ? 3.5f : 3.5f*k;
        if (p->forward == 3 && p->reverse == 3) return 3.25f + 3.5f*k;
        if (!p->reverse && p->forward > 2) return 3.5f*(k - .5f*(p->forward-1));
    }
    if (e.oneWay) return e.lanes < 2 ? 0.f : (k ? 0.25f : -0.25f) * e.width; // both halves of it go the same way
    if (e.width >= 16.f && e.type != RoadType::Dirt) return e.width == 20.f ? (k ? 7.05f : 3.55f) : e.width * (k ? 0.375f : 0.125f);
    return e.width == 14.f ? 2.35f : std::max(2.6f, e.width * 0.25f);
}

static float nodeTrim(const RoadNode& n) {
    if (n.coupled) return n.degree > 2 ? 1.f : 0.f; // see lane(): by approach
    if (n.bridge || n.degree < 3) return 0.f;
    return n.size * 0.5f + 1.f;
}

TrafficLane TrafficSystem::lane(int ei, int from, int k) const {
    const RoadEdge& e = world->edges[ei];
    int to = e.a == from ? e.b : e.a;
    const RoadNode& A = world->nodes[from];
    const RoadNode& B = world->nodes[to];
    vec2 d = B.pos - A.pos;
    float len = std::max(glm::length(d), 0.01f);
    d /= len;
    vec2 right(-d.y, d.x);
    float off = laneOffset(e, k, from);
    float ta = std::min(A.coupled ? e.end(from).back + (A.degree > 2 ? 0.6f : 0.f) : nodeTrim(A), len * 0.45f), tb = std::min(B.coupled ? e.end(to).back + (B.degree > 2 ? 0.6f : 0.f) : nodeTrim(B), len * 0.45f);
    // Leave a connector between the entry lane and the circulating lane.
    if (A.ring && !e.ring) ta = std::min(5.f, len*.45f);
    if (B.ring && !e.ring) tb = std::min(5.f, len*.45f);
    TrafficLane l;
    l.a = A.pos + d * ta + right * off;
    l.b = B.pos - d * tb + right * off;
    l.y0 = lerpf(A.y, B.y, ta / len);
    l.y1 = lerpf(A.y, B.y, 1.f - tb / len);
    return l;
}

// Where a road bends, one lane runs into the next where their middles meet, not at the node's own mark.
void TrafficSystem::bendLanes(TrafficLane& l, TrafficLane& n, int node) const {
    if (world->nodes[node].ring || nodeTrim(world->nodes[node]) > 0) return;
    vec2 u = l.b - l.a, v = n.b - n.a; float lu = glm::length(u), lv = glm::length(v);
    if (lu < 1.f || lv < 1.f) return;
    u /= lu; v /= lv;
    float c = u.x * v.y - u.y * v.x;
    if (std::fabs(c) < 0.12f) return;
    vec2 r = n.a - l.a; float t = (r.x * v.y - r.y * v.x) / c;
    vec2 at = l.a + u * t;
    if (t < 1.f || glm::length(at - l.b) > 16.f || glm::dot(n.b - at, v) < 1.f) return;
    l.b = n.a = at;
}

float TrafficSystem::roadSpeed(const RoadEdge& e) const {
    if (e.bridge || e.tunnel) return e.type == RoadType::Highway ? 25.f : 19.f; // nothing crosses it: people get on with it
    switch (e.type) {
    case RoadType::Street: return e.tier == 4 ? 10.f : 14.5f;
    case RoadType::Avenue: return 20.f;
    case RoadType::Highway: return 25.f;
    case RoadType::Dirt: return 8.f;
    }
    return 11.f;
}

int TrafficSystem::chooseNext(int ei, int node, int lane, Rng& rng) const {
    const RoadEdge& cur = world->edges[ei];
    int from = cur.a == node ? cur.b : cur.a;
    vec2 din = glm::normalize(world->nodes[node].pos - world->nodes[from].pos);
    std::vector<std::pair<int, float>> cands;
    float total = 0;
    for (int e : world->nodeEdges[node]) {
        if (e == ei) continue;
        const RoadEdge& E = world->edges[e];
        if (world->nodes[node].ring && !cur.ring && !E.ring) continue;
        if (E.oneWay && E.a != node) continue; // the wrong way
        if (E.type == RoadType::Dirt && cur.type != RoadType::Dirt) continue;
        int other = E.a == node ? E.b : E.a;
        vec2 dout = world->nodes[other].pos - world->nodes[node].pos;
        if (glm::length(dout) < 0.1f || world->nodes[other].degree == 1) continue; // only those who live there turn into a dead end
        float c = glm::dot(din, glm::normalize(dout));
        if (c < -0.5f) continue; // no sharp hairpins
        float wgt = c > 0.7f ? 2.2f : 1.f;
        if (E.tier == 4 && cur.tier < 4) wgt *= 0.35f; // through traffic keeps to the bigger roads
        if (const vec2 to = focus - world->nodes[node].pos; glm::length(to) > 60.f) wgt *= glm::dot(glm::normalize(to), glm::normalize(dout)) > 0.3f ? 2.0f : 0.8f; // the streets round the player are the busy ones
        if (c <= 0.7f && lane >= 0 && lanes(ei,from) >= 2) { // turn left from the middle, right from the kerb
            vec2 o = glm::normalize(dout); bool left = din.y * o.x - din.x * o.y > 0;
            if (lane != (left ? 0 : lanes(ei,from)-1)) wgt = 0.02f;
        }
        if (cur.first) wgt *= E.first ? 1.f : E.oneWay ? 0.08f : E.tier <= 2 ? 6.f : 1.f; // round the airport's loop once and out again: few want another round
        cands.push_back({e, wgt});
        total += wgt;
    }
    if (cands.empty()) return ei; // dead end: turn around
    float r = rng.f() * total;
    for (auto& [e, wgt] : cands) { r -= wgt; if (r <= 0) return e; }
    return cands.back().first;
}

bool TrafficSystem::pickSpawn(vec3 p, vec3 camPos, vec3 camFwd, float rMin, float rMax, Rng& rng, vec3& pos, float& yaw, DriverAI& ai, bool civilian) const {
    if (world->edges.empty()) return false;
    if (civilian && (nearEdges.empty() || glm::length(vec2(p.x, p.z) - nearFrom) > 15.f)) { // the roads round here, once every fifteen metres
        nearFrom = vec2(p.x, p.z); nearEdges.clear();
        for (int i = 0; i < (int)world->edges.size(); i++) { const vec2 a = world->nodes[world->edges[i].a].pos, ab = world->nodes[world->edges[i].b].pos - a; const float t = clampf(glm::dot(nearFrom - a, ab) / std::max(glm::dot(ab, ab), 1.f), 0.f, 1.f); if (glm::length(a + ab * t - nearFrom) > (busy && openRoad(world->edges[i]) ? rMax * 1.9f : rMax) + 20.f) continue;
            const vec2 u = ab / std::max(glm::length(ab), 1.f), r = nearFrom - a; const float off = std::fabs(r.x * u.y - r.y * u.x); // the streets the player can see down carry most of it
            nearEdges.insert(nearEdges.end(), off < 26.f ? 7 : off < 60.f ? 2 : 1, i); }
    }
    if (civilian && nearEdges.empty()) return false;
    // Police calls use a local candidate pool too, independently of the civilian cache.
    std::vector<int> responseEdges;
    if (!civilian) {
        const vec2 goal(p.x,p.z);
        for (int i=0; i<(int)world->edges.size(); ++i) {
            const auto& e = world->edges[i];
            if (e.type == RoadType::Dirt) continue;
            const vec2 a=world->nodes[e.a].pos, ab=world->nodes[e.b].pos-a;
            const float t=clampf(glm::dot(goal-a,ab)/std::max(1.f,glm::dot(ab,ab)),0.f,1.f);
            if (glm::length(a+ab*t-goal)<=rMax+e.width*.5f) responseEdges.push_back(i);
        }
        if (responseEdges.empty()) return false;
    }
    for (int tries = 0; tries < (civilian ? 24 : 60); tries++) {
        int ei = civilian ? nearEdges[rng.next() % nearEdges.size()] : responseEdges[rng.next() % responseEdges.size()];
        const RoadEdge& e = world->edges[ei];
        if (e.type == RoadType::Dirt && (!civilian || rng.f() > .16f)) continue;
        int from = rng.chance(0.5f) ? e.a : e.b;

        if (world->nodes[e.a].degree == 1) from = e.a; else if (world->nodes[e.b].degree == 1) from = e.b; // out of a dead end, not into it
        if (e.oneWay) from = e.a;
        const int count = lanes(ei,from);
        int k = count == 1 ? 1 : rng.irange(0,count-1);
        TrafficLane l = lane(ei, from, k);
        float len = glm::length(l.b - l.a);
        if (len < 25.f) continue;
        float t;
        if (!civilian) {
            // Long highway links need candidates near the call, not just their midpoint.
            const float center=glm::dot(vec2(p.x,p.z)-l.a,l.b-l.a)/(len*len);
            const float lo=std::max(.08f,center-rMax/len), hi=std::min(.92f,center+rMax/len);
            if (lo>=hi) continue;
            t=rng.range(lo,hi);
        } else if (busy && len > 220.f) { // a long road out of town or a bridge: most of it is out of reach, so aim at the part that is not
            const float reach = openRoad(e) ? rMax * 1.9f : rMax, center = glm::dot(vec2(p.x, p.z) - l.a, l.b - l.a) / (len * len), lo = std::max(.03f, center - reach / len), hi = std::min(.95f, center + reach / len); if (lo >= hi) continue; t = rng.range(lo, hi);
        } else t=rng.range(.10f,.80f);
        vec2 q = glm::mix(l.a, l.b, t);
        vec3 cand(q.x, lerpf(l.y0, l.y1, t), q.y);
        float d = glm::length(vec2(cand.x - p.x, cand.z - p.z));
        const bool open = civilian && busy && openRoad(e); if (d < rMin || d > (open ? rMax * 1.9f : rMax)) continue;
        vec3 rel = cand - camPos;
        float rd = glm::length(rel);
        if (rd < (civilian ? open ? 260.f : 115.f : 130.f) && glm::dot(rel / rd, camFwd) > 0.35f && !(civilian && filling)) continue;
        vec2 dir = glm::normalize(l.b - l.a);
        if (civilian && !filling && glm::dot(dir, vec2(p.x - cand.x, p.z - cand.z)) < 0.f && !rng.chance(0.18f)) continue; // coming this way, most of them
        pos = cand;
        yaw = std::atan2(dir.x, dir.y);
        ai = DriverAI{};
        ai.edge = ei; ai.from = from; ai.to = e.a == from ? e.b : e.a;
        ai.lane = k;
        const auto district = world->district.empty() ? District::Ocean : world->districtAt(q.x,q.y);
        const auto area = district_life::area(district,q.x,q.y);
        if (civilian && area != district_life::Area::Other && rng.f() > district_life::at(area,localHour).traffic) continue;
        character(ai, rng, district, localHour, q.x, q.y);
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
        for (int from : {world->edges[i].a, world->edges[i].b}) for (int count = lanes((int)i,from), k = count == 1 ? 1 : 0; k < std::max(2,count) && !(world->edges[i].oneWay && from == world->edges[i].b); k++) {
            TrafficLane l = lane((int)i, from, k);
            vec2 ab = l.b - l.a, q(p.x, p.z);
            float len = glm::length(ab);
            if (len < 1.f) continue;
            float t = clampf(glm::dot(q - l.a, ab) / (len * len), 0.f, 1.f);
            float d = glm::length(l.a + ab * t - q) + 2.f*std::max(0.f,std::abs(p.y-std::lerp(l.y0,l.y1,t))-1.5f) + (1.f - glm::dot(ab / len, vec2(f.x, f.z))) * 12.f;
            if (d < best) { best = d; ai.lane = k; ai.edge = (int)i; ai.from = from; ai.to = world->edges[i].a == from ? world->edges[i].b : world->edges[i].a; }
        }
}

// Follow incoming chords backwards. A car two chords away may arrive before
// an entrant clears the merge even though it does not point at this node yet.
static bool ringGap(const WorldData& w, int node, const void* self,
                    const std::vector<TrafficBody>& bodies, uint32_t& blocker) {
    int end = node;
    float run = 0;
    for (int hop=0; hop<6 && run<32.f; ++hop) {
        int start = -1;
        for (int i : w.nodeEdges[end]) {
            const auto& edge = w.edges[i];
            if (edge.ring && edge.b == end) { start = edge.a; break; }
        }
        if (start<0 || start==node) break;
        const vec2 a = w.nodes[start].pos, d = w.nodes[end].pos-a;
        const float length = glm::length(d);
        if (length<.01f) break;
        const vec2 tangent = d/length;
        for (const auto& b : bodies) {
            if (b.id==self || b.dir==vec2(0) || std::fabs(b.pos.y-w.nodes[end].y)>3.f) continue;
            const vec2 rel = vec2(b.pos.x,b.pos.z)-a;
            const float along = glm::dot(rel,tangent);
            if (along<-.5f || along>length+.5f ||
                std::fabs(glm::dot(rel,vec2(-tangent.y,tangent.x)))>b.halfW+1.6f) continue;
            const float speed = glm::dot(vec2(b.vel.x,b.vel.z),tangent);
            if (run+length-along-b.radius < 3.f+2.7f*std::max(0.f,speed)) {
                blocker=b.serial;
                return false;
            }
        }
        run += length;
        end = start;
    }
    return true;
}

static bool sweepFree(const WorldData* world,const Vehicle& v,vec3 p,const std::vector<TrafficBody>& bodies,
                      const void* self,vec2 origin,vec2 facing,float half,float extra){
        for (const auto& b : bodies) {
            if (b.id == self || std::fabs(b.pos.y-p.y)>3.f) continue;
            vec2 r(b.pos.x-origin.x,b.pos.z-origin.y);
            const float back = -glm::dot(r,facing);
            float c=std::abs(glm::dot(b.dir,facing)),sn=std::abs(b.dir.x*facing.y-b.dir.y*facing.x);
            float depth=b.dir==vec2(0)?b.radius:c*b.radius+sn*b.halfW;
            float width=b.dir==vec2(0)?b.radius:sn*b.radius+c*b.halfW;
            if(commute::swept(back,r.x*facing.y-r.y*facing.x,half,v.def.size.x*.5f,depth,width,extra))return false;
        }
        auto cell=[](float x){return std::clamp(int((x-HM_ORIGIN)/CHUNK_SIZE),0,CHUNKS-1);};
        for(int z=cell(origin.y-16);z<=cell(origin.y+16);++z)
            for(int x=cell(origin.x-16);x<=cell(origin.x+16);++x)
                for(auto& box:world->chunks[z][x].boxes){
                    if(box.center.y+box.half.y<p.y-.1f||box.center.y-box.half.y>p.y+v.def.size.y)continue;
                    vec3 axis=box.rot*vec3(1,0,0);
                    float c=std::abs(axis.x*facing.x+axis.z*facing.y),sn=std::abs(axis.x*facing.y-axis.z*facing.x);
                    vec2 r(box.center.x-origin.x,box.center.z-origin.y);
                    { // seen along the walls of the box as well: a long house at a slant is not as wide as it is long
                        const vec2 u=-facing,mid=r-u*((half+extra)*.5f);const float reach=(half+extra)*.5f,wide=v.def.size.x*.5f+.42f;bool apart=false;
                        for(vec2 n:{vec2(axis.x,axis.z),vec2(-axis.z,axis.x)}){const float own=std::abs(n.x*axis.x+n.y*axis.z)>.7f?box.half.x:box.half.z;
                            apart|=std::abs(glm::dot(mid,n))>own+reach*std::abs(glm::dot(u,n))+wide*std::abs(u.x*n.y-u.y*n.x);}
                        if(apart)continue;
                    }
                    if(commute::swept(-glm::dot(r,facing),r.x*facing.y-r.y*facing.x,half,v.def.size.x*.5f,
                        c*box.half.x+sn*box.half.z,sn*box.half.x+c*box.half.z,extra))return false;
                }
        return true;
    }

// Is there something low and solid on this strip of road, a planted island, say? Cars, lamps and the sidewalk are looked after elsewhere.
static bool islandOn(const WorldData* world,vec2 a,vec2 u,float len,float half,float road){
    auto cell=[](float x){return std::clamp(int((x-HM_ORIGIN)/CHUNK_SIZE),0,CHUNKS-1);};
    const vec2 m=a+u*(len*.5f),side(-u.y,u.x);const float r=len*.5f+2.f;
    for(int z=cell(m.y-r);z<=cell(m.y+r);++z)for(int x=cell(m.x-r);x<=cell(m.x+r);++x)
        for(auto& b:world->chunks[z][x].boxes){
            if(b.half.y<.1f||b.center.y+b.half.y<road+.1f||b.center.y-b.half.y>road+1.4f)continue;
            const vec2 d(b.center.x-m.x,b.center.z-m.y);if(std::fabs(d.x)+std::fabs(d.y)>r+40.f)continue;
            const vec3 X=b.rot*vec3(b.half.x,0,0),Z=b.rot*vec3(0,0,b.half.z);
            auto reach=[&](vec2 n){return std::fabs(X.x*n.x+X.z*n.y)+std::fabs(Z.x*n.x+Z.z*n.y);};
            if(std::fabs(glm::dot(d,u))<len*.5f+reach(u)&&std::fabs(glm::dot(d,side))<half+reach(side))return true;
        }
    return false;
}

static bool turnaround(const WorldData* world,Vehicle& v,const std::vector<TrafficBody>& bodies,float dt,
                       vec2 direction,autoDriveState& a,float& throttle,float& brake,float& steer,bool& handbrake){
    vec3 pos=v.position();vec2 p(pos.x,pos.z);
    if(a.recovery>=0&&size_t(a.recovery)<world->edges.size()){
        auto& e=world->edges[a.recovery];
        vec2 f=glm::normalize(vec2(v.forward().x,v.forward().z)+vec2(1e-6f,0));
        float speed=v.forwardSpeed();
        if(speed>2.15f){
            throttle=steer=0;brake=std::clamp((speed-1.6f)*.24f,.16f,.8f);
            return true;
        }
        if(glm::dot(f,direction)>.89f&&speed>=-.1f){
            a.recovery=-1;a.joining=true;a.steering=0;
        }else{
            bool reverse=a.legs%2;
            float sign=reverse?-1.f:1.f;
            steer=-sign;
            vec2 axis=glm::normalize(world->nodes[e.b].pos-world->nodes[e.a].pos);
            vec2 side(-axis.y,axis.x);
            float half=v.def.size.z*.5f;
            float room=e.width*.5f-std::abs(glm::dot(p-world->nodes[e.a].pos,side))-
                half*std::abs(glm::dot(f,side))-.5f*v.def.size.x*std::abs(glm::dot(f,axis));
            bool toward=glm::dot(p-world->nodes[e.a].pos,side)*glm::dot(f,side)*sign>.01f;
            float gap=1.25f+speed*speed/6.f;
            bool clear=sweepFree(world,v,pos,bodies,&v,p,-sign*f,half,reverse?3.f:gap);
            float run=glm::dot(p-world->nodes[e.a].pos,axis);
            float along=glm::dot(f,axis)*sign;
            float endRoom=(along>0?glm::length(world->nodes[e.b].pos-world->nodes[e.a].pos)-run:run)
                -half*std::abs(along)-.5f*v.def.size.x*std::abs(glm::dot(f,side));
            bool change=(toward&&room<gap)||(std::abs(along)>.2f&&endRoom<gap)||(reverse&&glm::dot(f,direction)>.85f);
            // Something that does not go away, a wall or a parked car, is as good as the curb: the other gear. Somebody walking by is not.
            a.stuck=!clear&&std::abs(speed)<.1f?a.stuck+dt:0;if(a.stuck>1.4f)change=true;
            if(static const bool tell=getenv("BK_TURNROUND")!=nullptr;tell){static float t=0;if((t+=dt)>.5f){t=0;LOGI("turnround legs %d reverse %d clear %d room %.2f gap %.2f toward %d along %.2f endRoom %.2f speed %.2f facing %.2f",a.legs,reverse,clear,room,gap,toward,along,endRoom,speed,glm::dot(f,direction));}} // debug
            if(!clear||change||speed*sign<-.08f||a.settle>0||speed*sign>(reverse?1.38f:2.1f)){
                handbrake=true;
                if(change&&std::abs(speed)<.08f&&a.settle<=0){
                    if(++a.legs>6){a.stop("no_passable_route");a.recovery=-1;}
                    a.settle=.32f;a.stuck=0;
                }else a.settle=std::max(0.f,a.settle-dt);
            }else if(reverse)brake=commute::reversePedal(speed);
            else throttle=std::clamp((1.8f-speed)*.14f,0.f,.2f);
            return true;
        }
    }
    return false;
}

void TrafficSystem::drive(DriverAI& ai, Vehicle& v, const std::vector<TrafficBody>& bodies, float dt, Rng& rng,
                          float& throttle, float& brake, float& steer, const std::vector<vec2>* path, size_t at) {
    ai.reversingNow=false;
    throttle = 0; brake = 0; steer = 0;
    if (!ai.enabled || ai.edge < 0) { brake = 1; return; }
    vec3 p = v.position();
    vec2 p2(p.x, p.z);
    TrafficLane L, N;
    vec2 d, dn; float len = 1, s = 0;
    for (int guard = 0; guard < 3; guard++) {
        if (ai.nextEdge < 0) {
            int plannedLane=-1;
            const bool late = ai.temper == DriverAI::Hurried && lanes(ai.edge,ai.from) == 2 && rng.chance(0.45f); // remembers the turn when it is nearly too late
            if (!path) {
                ai.nextEdge=routed(ai,&v);
                if(ai.nextEdge<0)ai.nextEdge=chooseNext(ai.edge,ai.to,late?-1:ai.lane,rng);
            }
            else {
                // GPS vertices are junctions, except the start and end projected onto the road.
                const vec2 node = world->nodes[ai.to].pos;
                vec2 aim = path->back() - node;
                for (size_t i = at ? at - 1 : 0; i + 1 < path->size() && i <= at + 3; ++i)
                    if (glm::length((*path)[i] - node) < 1.f) { aim = (*path)[i+1] - node; break; }
                float best = -2.f;
                for (int edge : world->nodeEdges[ai.to]) {
                    const auto& e = world->edges[edge];
                    if ((e.oneWay && e.a != ai.to) ||
                        (world->nodes[ai.to].ring && !world->edges[ai.edge].ring && !e.ring)) continue;
                    vec2 way = world->nodes[e.a == ai.to ? e.b : e.a].pos - node;
                    if (glm::length(way) < 0.1f || edge == ai.edge) continue;
                    float score = glm::dot(glm::normalize(way), aim);
                    if (ai.nextEdge < 0 || score > best) { best = score; ai.nextEdge = edge; }
                }
                // The same junction can have parallel exits. Prefer the exact
                // directed segment and lane selected in the passability query.
                for(size_t j=at?at-1:0;j+1<gpsEdges.size()&&j<=at+2;++j){
                    if(gpsEdges[j]/2!=ai.edge||gpsEdges[j+1]/2==ai.edge)continue;
                    auto& out=world->edges[gpsEdges[j+1]/2];
                    if(((gpsEdges[j+1]&1)?out.b:out.a)!=ai.to)continue;
                    ai.nextEdge=gpsEdges[j+1]/2;
                    if(j+1<gpsLanes.size())plannedLane=gpsLanes[j+1];
                    break;
                }
                // On the final edge this only supplies lane geometry beyond the stop.
                if (ai.nextEdge < 0) ai.nextEdge = ai.edge;
            }
            // A disconnected one-way stub has no legal continuation. Never reverse onto it.
            if (ai.nextEdge == ai.edge && world->edges[ai.edge].oneWay) {
                ai.nextEdge = -1; ai.waiting = true; ai.limit = throttle = steer = 0; brake = 1;
                ai.stop_reason = {"No legal exit"}; ai.stopped_seconds += dt; return;
            }
            const RoadEdge& ne = world->edges[ai.nextEdge];
            ai.nextTo = ne.a == ai.to ? ne.b : ne.a;
            int t = turnSide(ai);
            const auto& current = world->edges[ai.edge];
            const int in = lanes(ai.edge,ai.from), out = lanes(ai.nextEdge,ai.to);
            ai.nextLane = receivingLane(out, ai.lane, t);
            if (current.kind && std::strcmp(current.kind,"ramp")==0 && out>1)
                ai.nextLane = out-1;
            else if (t < 0 && out == 2 && (ne.bridge || current.bridge)) ai.nextLane = 0;
            if(plannedLane>=0&&out>1)ai.nextLane=std::min(out-1,plannedLane);
            ai.wantLane = -1;
            if (t && in > 1 && !ne.ring) {
                const int target = t > 0 ? 0 : in-1;
                if (late || current.bridge || ne.bridge || in>2) {
                    if (target != ai.lane) ai.wantLane = target;
                } else ai.lane = target;
            }
        }
        L = lane(ai.edge, ai.from, ai.lane);
        if (world->edges[ai.edge].ring && !world->edges[ai.nextEdge].ring) ai.nextLane = 0; // off a roundabout into the lane by the middle: the outer one begins behind him
        N = lane(ai.nextEdge, ai.to, ai.nextLane);
        bendLanes(L, N, ai.to);
        d = L.b - L.a;
        len = std::max(glm::length(d), 0.01f);
        dn = d / len;
        s = glm::dot(p2 - L.a, dn);
        if (ai.wantLane >= 0 && s > len - (path ? 48.f : 34.f)) {
            const int step = ai.lane + std::clamp(ai.wantLane-ai.lane,-1,1);
            const TrafficLane wanted=lane(ai.edge,ai.from,step);
            bool room=true;
            for (const auto& b : bodies) {
                if (b.id==&v || std::fabs(b.pos.y-p.y)>3.f) continue;
                const vec2 r=vec2(b.pos.x,b.pos.z)-p2, q=vec2(b.pos.x,b.pos.z)-wanted.a;
                const float c=b.dir==vec2(0) ? 1.f : std::fabs(glm::dot(b.dir,dn));
                const float sn=std::sqrt(std::max(0.f,1.f-c*c));
                const float width=sn*b.radius+c*b.halfW, length=c*b.radius+sn*b.halfW;
                if (std::fabs(q.x*dn.y-q.y*dn.x)>v.def.size.x*.5f+width+.65f) continue;
                if (!guidance::laneGap(glm::dot(r,dn),v.def.size.z*.5f+length,v.speed(),
                    glm::dot(vec2(b.vel.x,b.vel.z),dn))) {room=false; break;}
            }
            if (room) {
                ai.lane=step; if (step==ai.wantLane) ai.wantLane=-1; L=wanted; bendLanes(L,N,ai.to);
                d=L.b-L.a; len=std::max(glm::length(d),.01f); dn=d/len; s=glm::dot(p2-L.a,dn);
            }
        }
        // On and off a roundabout the corner is cut: someone already on the next road is on it, though they never came to the end of this one.
        bool over = false; if (world->nodes[ai.to].ring && world->edges[ai.edge].ring != world->edges[ai.nextEdge].ring) { const vec2 nd = glm::normalize(N.b - N.a + vec2(1e-4f, 0)), r = p2 - N.a; const float along = glm::dot(r, nd); over = along > 0.5f && along < glm::length(N.b - N.a) + 4.f && std::fabs(r.x * nd.y - r.y * nd.x) < 2.6f && glm::dot(vec2(v.forward().x, v.forward().z), nd) > 0.35f; }
        if(!path&&ai.nextEdge==ai.edge&&world->nodeEdges[ai.to].size()==1){
            auto& e=world->edges[ai.edge];
            float left=glm::dot(world->nodes[ai.to].pos-p2,dn);
            if(ai.escape.recovery>=0||left<9.f){
                bool possible=!e.oneWay&&!e.median&&!e.bridge&&!e.tunnel&&e.type==RoadType::Street&&
                    e.width>=v.def.size.z+2.4f&&!solidLines.count(ai.edge);
                if(!possible||ai.escape.legs>6){
                    brake=1;ai.waiting=true;ai.stop_reason={"No legal exit"};return;
                }
                if(ai.escape.recovery<0)ai.escape.recovery=ai.edge;
                bool hold=false;
                if(turnaround(world,v,bodies,dt,-dn,ai.escape,throttle,brake,steer,hold)){
                    ai.reversingNow=!hold&&brake>0;
                    if(hold)brake=1;
                    return;
                }
                std::swap(ai.from,ai.to);ai.nextEdge=-1;ai.escape={};ai.go=false;ai.lineTime=0;
                return;
            }
        }
        if ((s < len - 0.5f && !over) || guard == 2) break;
        // passed the end of this lane: move on to the next road
        ai.turned = (float)turnSide(ai);
        ai.from = ai.to; ai.edge = ai.nextEdge; ai.to = ai.nextTo; ai.nextEdge = -1; ai.wantLane = -1; ai.lane = ai.nextLane;
        ai.wait = 0; ai.lineTime = 0; ai.go = false; ai.greenFor = 0;
    }
    float spd = v.speed();
    float fwdSpd = v.forwardSpeed();
    // a siren closing in from behind: ease over to the curb and let it through
    bool yield = false;
    for (auto& sb : sirens) {
        if (sb.id == &v) continue;
        vec2 rel(sb.pos.x - p.x, sb.pos.z - p.z);
        float behind = -glm::dot(rel, dn);
        if (std::fabs(sb.pos.y - p.y) > 3.f || behind < 2.f || behind > 40.f || std::fabs(rel.x * dn.y - rel.y * dn.x) > 8.f) continue;
        yield = true; break; // anything chasing with its siren on: pull over, whatever the speeds
    }
    // pure pursuit along [lane] -> [connector] -> [next lane]
    const bool corner = len - s < 14.f && turnSide(ai) != 0;
    const bool mouth = world->edges[ai.nextEdge].bridge || world->edges[ai.nextEdge].tunnel;
    const bool onSpan=world->edges[ai.edge].bridge || world->edges[ai.edge].tunnel;
    const bool wall = onSpan || mouth, rightTurn = turnSide(ai) < 0; // a parapet stands on the inside of this corner
    const bool entering = s < 9.f && s > -1.f && ai.turned < 0;
    float look = corner ? (rightTurn ? wall ? 2.5f + 0.22f * spd : 3.1f + 0.28f * spd : 3.8f + 0.35f * spd) : entering ? 3.6f + 0.35f * spd : path ? 10.f + .65f*spd : 5.5f + 0.45f * spd;
    if(path&&corner)look=std::clamp(2.55f+.13f*spd,2.55f,3.5f);
    float want = std::max(s, 0.f) + look;
    vec2 target, ndir0 = glm::normalize(N.b - N.a + vec2(1e-4f, 0));
    float conn = glm::length(N.a - L.b), nlen = glm::length(N.b - N.a);
    if (want <= len) target = L.a + dn * want;
    else if (want <= len + conn) {
        // round the corner on a curve that leaves along one lane and arrives along the other
        float t = conn > 0.01f ? (want - len) / conn : 0.f, c = dn.x * ndir0.y - dn.y * ndir0.x;
        vec2 r = N.a - L.b, bend = (L.b + N.a) * 0.5f;
        if (std::fabs(c) > 0.25f) { float k = (r.x * ndir0.y - r.y * ndir0.x) / c; if (k > 0 && k < conn * 1.5f && glm::dot(N.a - (L.b + dn * k), ndir0) > 0) bend = L.b + dn * k; }
        target = L.b * ((1 - t) * (1 - t)) + bend * (2 * t * (1 - t)) + N.a * (t * t);
    }
    else target = N.a + (N.b - N.a) * std::min(1.f, (want - len - conn) / std::max(nlen, 0.01f));
    if (static const char* tr = getenv("BK_AITRACE"); tr) { float x = 0, z = 0; sscanf(tr, "%f,%f", &x, &z); if (static std::map<const void*, float> last; glm::length(p2 - vec2(x, z)) < 26.f && (last[&v] += dt) > 0.4f) { last[&v] = 0; const vec3 fw = v.forward(); LOGI("ai %x %.1f,%.1f yaw %.0f %.1f m/s edge %d-%d%s lane %d next %d%s lane %d s %.1f of %.1f target %.1f,%.1f", (unsigned)((size_t)&v >> 6 & 0xffff), p.x, p.z, std::atan2(fw.x, fw.z) * 57.3f, spd, ai.from, ai.to, world->edges[ai.edge].ring ? "r" : "", ai.lane, ai.nextTo, world->edges[ai.nextEdge].ring ? "r" : "", ai.nextLane, s, len, target.x, target.y); } } // debug
    // ---- something stands in the lane further on: over to the side with room in good time, back in once past it
    // Only the head of a queue may pass a lone stalled driver. Never pass
    // someone waiting for a signal, a crossing or a second car ahead.
    const void* candidate = nullptr;
    float closest = 15.f, second = 1e5f;
    const vec2 laneLeft(dn.y,-dn.x);
    if (spd < 1.f && !ai.waiting && ai.pass <= 0 && s > 5.f && len-s > 27.f && !yield) {
        for (const auto& b : bodies) {
            if (b.id == &v || std::fabs(b.pos.y-p.y)>3.f) continue;
            const vec2 r(b.pos.x-p.x,b.pos.z-p.z);
            const float ahead = glm::dot(r,dn);
            if (ahead <= 0 || ahead > 32 || std::fabs(glm::dot(r,laneLeft)) > 1.75f) continue;
            if (ahead >= closest) { second = std::min(second,ahead); continue; }
            if (closest < 15.f) second = closest;
            closest = ahead;
            candidate = !b.queued && !b.parked && !b.player && glm::dot(b.dir,dn) > .8f &&
                glm::length(b.vel) < .35f ? b.id : nullptr;
        }
        if (second < closest + 12.f) candidate = nullptr;
    }
    if (ai.pass <= 0) {
        ai.stalledFor = candidate && candidate == ai.stalled ? ai.stalledFor + dt : 0.f;
        ai.stalled = candidate;
    }
    bool skirting = false; float skirtMax = 99.f;
    if (ai.pass <= 0 && ai.backing <= 0 && !wall && !world->nodes[ai.to].ring) {
        const vec2 left(dn.y, -dn.x); const float hw = v.def.size.x * 0.5f, hl = v.def.size.z * 0.5f, me = glm::dot(p2 - L.a, left), reach_ = 11.f + spd * 2.4f;
        const RoadEdge& road = world->edges[ai.edge]; const float kerb = std::max(0.f, road.width * 0.5f - laneOffset(road, ai.lane, ai.from) - hw - 0.15f); // room on the right
        float lo = 0, hi = 0, first = 1e9f; bool any = false;
        for (auto& b : bodies) {
            if (b.id == &v || !b.parked || b.player || std::fabs(b.pos.y - p.y) > 4.f) continue;
            const vec2 rel(b.pos.x - L.a.x, b.pos.z - L.a.y); const float sb = glm::dot(rel, dn), lb = glm::dot(rel, left);
            const float c = b.dir == vec2(0) ? 1.f : std::fabs(glm::dot(b.dir, dn)), sn = std::sqrt(std::max(0.f, 1.f - c * c));
            const float al = b.dir == vec2(0) ? b.radius : c * b.radius + sn * b.halfW, ac = b.dir == vec2(0) ? b.radius : sn * b.radius + c * b.halfW, gap = sb - al - (s + hl);
            if (gap > reach_ || sb + al + hl + 0.6f < s || sb > len + 1.f) continue;
            if (std::fabs(lb) - ac > hw + (path ? .8f : .35f)) continue; // beside the lane, not in it
            lo = any ? std::min(lo, lb - ac) : lb - ac; hi = any ? std::max(hi, lb + ac) : lb + ac; first = std::min(first, gap); any = true;
        }
        if (any) {
            const float clearance = path ? .9f : .6f;
            const float byLeft = hi + hw + clearance, byRight = lo - hw - clearance;
            auto roomAt = [&](float o) { // nobody coming, alongside or standing where that would put us, and no island
                if (o > .5f && islandOn(world, L.a + dn * s + left * o, dn, first + hl * 2.f + 14.f, hw + .2f, lerpf(L.y0, L.y1, saturate(s / std::max(len, 1.f))))) return false;
                for (auto& b : bodies) {
                    if (b.id == &v || std::fabs(b.pos.y - p.y) > 4.f) continue;
                    const vec2 rel(b.pos.x - L.a.x, b.pos.z - L.a.y); const float sb = glm::dot(rel, dn), lb = glm::dot(rel, left), bs = glm::length(vec2(b.vel.x, b.vel.z));
                    if (std::fabs(lb - o) > hw + b.halfW + (bs < 0.5f ? 0.15f : 0.35f)) continue;
                    if (!path && std::fabs(lb - me) < hw + b.halfW && sb > s && b.dir != vec2(0) && glm::dot(b.dir, dn) > 0.5f && !b.parked) continue; // in front of us as it is
                    const float to = sb - s, their = glm::dot(vec2(b.vel.x, b.vel.z), dn);
                    if (b.parked || bs < 0.5f) { if (to > -hl && to < std::min(first + hl + 9.f, reach_)) return false; continue; }
                    if (their < -0.5f ? to > -hl && to < first + 16.f + (spd + 6.f - their) * 2.2f : to > -b.radius - hl - 2.f - std::max(0.f, their - spd) * 2.5f && to < b.radius + hl + 3.f) return false;
                }
                return true;
            };
            float pick = 0; bool ok = false;
            if (byRight >= -kerb && roomAt(byRight)) { pick = byRight; ok = true; }
            if ((!ok || byLeft < -pick) && byLeft < 5.2f && ((ai.skirtTo > 0.5f && first < 2.f) || roomAt(byLeft))) { pick = byLeft; ok = true; } // once out and beside it there is no going back
            if (path && ok && ai.chosen * pick < 0) { const float other = ai.chosen > 0 ? byLeft : byRight; if ((ai.chosen > 0 ? byLeft < 5.2f : byRight >= -kerb) && roomAt(other)) pick = other; } // not one way and then the other
            if (ok) ai.chosen = pick;
            if (static const bool tell = getenv("BK_AUTO") != nullptr; tell && path && std::fmod(clock, 1.f) < dt) LOGI("skirt: me %.1f gap %.1f car %.1f..%.1f right %.1f (kerb %.1f) %d left %.1f %d -> %.1f lane %d of %d width %.1f back %.1f pass %.1f", me, first, lo, hi, byRight, kerb, (int)roomAt(byRight), byLeft, (int)roomAt(byLeft), ok ? pick : 0.f, ai.lane, lanes(ai.edge, ai.from), road.width, ai.backing, ai.pass); // debug
            if (ok) {
                skirting = true; ai.skirtTo = pick;
                const float still = std::max(0.f, (pick > 0 ? pick - me : me - pick) - (path ? .10f : .25f)); // sideways still to go before we are level with it
                skirtMax = first <= 0.3f ? (still > 0.8f ? 1.5f : 7.5f) : clampf(first / (still / 1.7f + 0.35f), still > 0.6f ? 1.6f : 5.f, still > 0.3f ? 12.f : 9.5f);
            }
        }
        if (!any) ai.chosen = 0;
        if (!skirting) ai.skirtTo = 0;
    } else ai.skirtTo = 0;
    ai.skirt += clampf(ai.skirtTo - ai.skirt, -2.4f * dt, 2.4f * dt);
    { // the lane in the middle of an avenue is for those about to turn left
        const RoadEdge& road = world->edges[ai.edge]; const float left_ = len - s;
        const bool in = road.tier == 2 && road.width == 20.f && !road.boulevard && ai.lane == 0 && turnSide(ai) > 0 && left_ < 46.f && world->nodes[ai.to].control == RoadNode::Lights;
        ai.pocket += clampf((in ? 3.4f : 0.f) - ai.pocket, -3.f * dt, std::max(1.2f, spd * 0.22f) * dt * (spd > 0.5f ? 1.f : 0.f));
        if (ai.pocket > 0.02f && want <= len + conn) target += vec2(dn.y, -dn.x) * (ai.pocket * (want <= len ? 1.f : 1.f - (want - len) / std::max(conn, 1.f)));
    }
    if (std::fabs(ai.skirt) > 0.02f && want <= len + conn) target += vec2(dn.y, -dn.x) * ai.skirt;
    if (wall) ai.pass = 0;
    if (ai.pass > 0) { // pulling out round something parked in the lane
        ai.pass -= dt;
        target -= (want <= len ? vec2(-dn.y, dn.x) : vec2(-ndir0.y, ndir0.x)) * ai.passBy;
    }
    // Keep clearing the junction before pulling over.
    yield = yield && !wall && s > 5.f && want < len - 5.f;
    if (yield && want <= len) {
        const auto& road = world->edges[ai.edge];
        const float margin = road.width*.5f - laneOffset(road,ai.lane,ai.from) - v.def.size.x*.5f;
        target += vec2(-dn.y, dn.x) * (clampf(margin - .25f, 0.f, 1.5f));
    }
    if (wall) ai.swerve = 0;
    if (ai.swerve > 0) { ai.swerve -= dt; target += vec2(-dn.y, dn.x) * (ai.side * 2.6f); }
    vec3 f3 = v.forward();
    vec2 fwd = glm::normalize(vec2(f3.x, f3.z));
    vec2 right(-fwd.y, fwd.x);
    // Apply after avoidance offsets, including the first metres after switching edges.
    auto constrain = [&](vec2 origin,vec2 dir) {
        vec2 side(-dir.y,dir.x);
        float offset=glm::dot(target-origin,side);
        float room=std::max(.12f,1.65f-.5f*v.def.size.x-.25f);
        target += side*(clampf(offset,-room,room)-offset);
    };
    if(mouth && want>len && glm::dot(target-N.a,ndir0)>-2.f) constrain(N.a,ndir0);
    else if(onSpan && want<len) constrain(L.a,dn);
    vec2 tr = target - p2;
    float ang = std::atan2(glm::dot(tr, right), std::max(glm::dot(tr, fwd), 0.1f));
    // Wheel angle for an arc through the target, never asking for more than about 0.6 g: drivers don't corner at the car's limit.
    float dist = std::max(glm::length(tr), 2.f), vf = std::max(std::fabs(v.forwardSpeed()), 1.f);
    float wheel = std::atan(2.f * v.def.wheelbase * std::sin(clampf(ang, -1.5f, 1.5f)) / dist) * 1.15f;
    float calm = std::atan(v.def.wheelbase * 6.f * v.gripScale / (vf * vf)) + 0.02f;
    steer = v.steerFor(clampf(wheel, -calm, calm));

    // ---- speed
    const RoadEdge& E = world->edges[ai.edge];
    const float cruiseLimit = path ? guidance::cruise(roadSpeed(E), autoDrive.speed, E.type == RoadType::Highway || E.bridge || E.tunnel)
                                   : roadSpeed(E) * ai.cruise * .82f;
    float limit = E.ring ? std::min(cruiseLimit,6.f) : cruiseLimit;
    if(ai.nextEdge==ai.edge&&!path)limit=std::min(limit,guidance::approach(len-s-9.f,1.8f,3.f));
    if (!E.ring && world->nodes[ai.to].ring)
        limit = std::min(limit, 4.5f + .36f*std::max(0.f,len-s-6.f));
    traffic_debug::Reason reason;
    auto capWithReason = [&](float cap,traffic_debug::Reason why){
        if(cap<limit){limit=cap;reason=why;}
    };
    auto behind = [](const TrafficBody& body){
        if(body.dir==vec2(0))return traffic_debug::Reason{"Pedestrian"};
        return traffic_debug::Reason{body.parked?"Parked car":"Yielding to Car",body.serial};
    };
    if (ai.caution > 0) { ai.caution -= dt; limit *= 0.62f; }
    ai.blockedByPlayer = false;
    float toEnd = len - s;
    vec2 ndir = nlen > 0.01f ? (N.b - N.a) / nlen : dn;
    float turnCos = glm::dot(dn, ndir);
    if (mouth && (turnCos<.95f || !(E.bridge||E.tunnel))) limit=std::min(limit,guidance::approach(toEnd-8.f,8.f,3.6f));
    if (rightTurn && wall && toEnd < 14.f) limit = std::min(limit, 4.2f + std::max(0.f, toEnd - 5.f) * 0.45f);
    if (turnCos < 0.8f) limit = std::min(limit, lerpf(4.5f, 7.5f, saturate(turnCos + 0.5f)) + std::max(0.f, toEnd - 8.f) * 0.45f);
    if (path && turnCos < .95f)
        limit = std::min(limit, guidance::approach(toEnd - 9.f, turnCos < .8f ? 4.4f : 11.f, 3.6f));
    if (ai.nextEdge != ai.edge && world->nodes[ai.to].degree == 2 && world->nodes[ai.to].control == RoadNode::None) { // a last short stretch behind the next bend in the line: its stop line is seen from here
        const auto& after = world->edges[ai.nextEdge]; const int on = after.a == ai.to ? after.b : after.a; const float more = glm::length(world->nodes[on].pos - world->nodes[ai.to].pos);
        if (after.bridge && more < 20.f && after.end(on).halt) limit = std::min(limit, guidance::approach(toEnd + more - after.end(on).stop - v.def.size.z * .5f - .5f, 1.2f, 2.8f));
    }
    // keep the lane: slow down when far off line or pointing the wrong way
    limit = std::min(limit, path ? std::max(skirting ? 1.5f : 0.f, guidance::steeringSpeed(ang, dist, cruiseLimit, v.gripScale)) : std::max(3.f, 14.f - std::fabs(ang) * 18.f));

    // obstacles ahead (along the car's heading and toward the pursuit target)
    vec2 tdir = glm::length(tr) > 0.1f ? glm::normalize(tr) : fwd;
    float halfLen = v.def.size.z * 0.5f;
    float pedestrianLimit = 1000.f;
    bool parkedAhead = false; if (skirting) limit = std::min(limit, skirtMax);
    float patience = 3.f + (float)((size_t)&v / 64 % 7) * 0.7f; // not everyone goes at once
    for (auto& b : bodies) {
        if (b.id == &v) continue;
        vec2 rel(b.pos.x - p.x, b.pos.z - p.z);
        if (std::fabs(b.pos.y - p.y) > 4.f) continue;
        const bool walking = b.dir == vec2(0) && b.radius <= .55f;
        if (walking && std::fabs(b.pos.y - p.y) > 2.4f) continue;
        if (E.ring && !walking) { // on a roundabout only what is on the way itself counts, not who waits to come in
            const vec2 q(b.pos.x, b.pos.z); auto off = [&](vec2 a, vec2 z) { const vec2 w = z - a; const float t = saturate(glm::dot(q - a, w) / std::max(glm::dot(w, w), 0.01f)); return glm::length(a + w * t - q); };
            if (std::min({off(p2, L.b), off(L.b, N.a), off(N.a, N.b)}) > v.def.size.x * 0.5f + b.halfW + 0.5f) continue;
        }
        if (walking && b.kerb) { // waiting at the kerb or walking by: nobody stops for that, unless the wing would brush them
            const float on = glm::dot(rel, fwd), beside_ = std::fabs(rel.x * fwd.y - rel.y * fwd.x);
            if (on > halfLen + 1.3f || beside_ > v.def.size.x * 0.5f + b.radius) continue;
        }
        if (b.dir != vec2(0) && !b.player && !b.parked && (s < 16.f || toEnd < 6.f)) { // coming round a corner one looks across the other lane: whoever stands in it, facing us, is not in the way
            const bool on = s < 16.f && s > -1.f; const vec2 way = on ? dn : ndir, from_ = on ? L.a : N.a, o(b.pos.x - from_.x, b.pos.z - from_.y);
            const float aside = std::fabs(o.x * way.y - o.y * way.x);
            if (glm::dot(b.dir, way) < -0.8f && glm::length(vec2(b.vel.x, b.vel.z)) < 1.5f && aside > b.halfW + v.def.size.x * 0.5f + 0.25f && glm::length(rel) > halfLen + b.halfW + 0.35f) continue;
        }
        for (vec2 dir : {fwd, tdir}) {
            float ahead = glm::dot(rel, dir);
            if (ahead < 0 || ahead > (path ? 145.f : wall ? 110.f : 32.f)) continue;
            if (ahead > 32.f) {
                // At highway speed the normal traffic lookahead isn't enough to stop.
                const float lateral = std::fabs(rel.x*dir.y-rel.y*dir.x);
                if (!walking && lateral < b.halfW + v.def.size.x*.5f + .2f) {
                    const float other = std::max(0.f,glm::dot(vec2(b.vel.x,b.vel.z),dir));
                    capWithReason(guidance::approach(ahead-halfLen-b.radius-5.f,other,3.8f), behind(b));
                }
                continue;
            }
            if (walking && !b.parked) {
                const vec2 vel(b.vel.x, b.vel.z);
                const float side = rel.x * dir.y - rel.y * dir.x;
                const float lateral = vel.x * dir.y - vel.y * dir.x;
                const float cap = street_awareness::crossing(ahead - halfLen, side,
                    glm::dot(vel, dir), lateral, fwdSpd, b.radius + std::max(1.2f, v.def.size.x * .5f));
                pedestrianLimit = std::min(pedestrianLimit, cap);
                if (std::fabs(side) <= 1.2f + b.radius)
                    pedestrianLimit = std::min(pedestrianLimit, std::max(0.f, (ahead - halfLen - b.radius - 2.f) * .7f));
            }
            float lat = std::fabs(rel.x * dir.y - rel.y * dir.x);
            // how far it reaches along and across our way, from the way it points
            float along = b.radius, across = b.radius;
            if (b.dir != vec2(0)) {
                float c = std::fabs(glm::dot(b.dir, dir)), sn = std::sqrt(std::max(0.f, 1.f - c * c));
                along = c * b.radius + sn * b.halfW; across = sn * b.radius + c * b.halfW;
            }
            if (lat > (path ? v.def.size.x*.5f + (b.parked ? .65f : .3f) : b.parked ? 1.0f : 1.2f) + across) continue;
            float gap = ahead - halfLen - along;
            if (ai.pass > 0 && ai.stalled == b.id && glm::length(b.vel) < .6f &&
                (gap > .75f || lat > v.def.size.x*.5f + across)) {
                limit = std::min(limit,3.8f); continue;
            }
            if (skirting && b.parked && !b.player && (path ?
                (gap > 1.5f || lat > v.def.size.x*.5f + across + .55f) :
                (gap > 0.7f || lat > 0.95f + across))) continue; // on the way round it
            if (path && skirting && b.parked && !b.player) { // nearly level with it: at a crawl as long as the sides clear; too close to turn out any more: back first
                const float beside = std::fabs(rel.x * dn.y - rel.y * dn.x), need = v.def.size.x*.5f + across;
                const float past = std::fabs(rel.x * fwd.y - rel.y * fwd.x); // and where it points
                if (beside > need + .12f || (past > need + .06f && ai.chosen * (rel.x * fwd.y - rel.y * fwd.x) < 0)) { ai.pinned = 0; limit = std::min(limit, 1.6f); continue; }
                if (spd < .3f && (ai.pinned += dt * .5f) > 1.6f && ai.backing <= 0) { ai.pinned = 0; ai.backing = 4.2f; }
            }
            bool sameWay = b.dir != vec2(0) && glm::dot(b.dir, dn) > 0.7f;
            // two cars waiting on each other in a junction: after a few seconds one of them noses through
            if (ai.blocked > std::max(6.f,patience) && b.dir != vec2(0) && !sameWay && !b.parked && !b.queued && !b.player && b.serial>v.bodyId().GetIndexAndSequenceNumber()) { if (gap < 0.6f) capWithReason(0.f, behind(b)); else capWithReason(2.5f, behind(b)); continue; }
            if (b.player && gap < 9.f && gap > 0 && glm::length(vec2(b.vel.x, b.vel.z)) < 1.5f) ai.blockedByPlayer = true;
            if (b.parked && ai.pass > 0) { if (gap > 0.8f || lat > 1.0f + across) { limit = std::min(limit, 3.5f); continue; } }
            if (b.parked && gap < 9.f) { // parked in the lane: stop a little short, then go round if the other side is clear
                parkedAhead = true;
                { float off = rel.x * dn.y - rel.y * dn.x; ai.passBy = off > 0.9f ? -1.4f : 3.3f; } // off to the left: squeeze by on the right
                capWithReason(std::max(0.f, (gap - 5.f) * 0.7f), behind(b));
                continue;
            }
            float theirs = std::max(0.f, glm::dot(vec2(b.vel.x, b.vel.z), dir));
            if ((gap - 3.f) * 0.7f + theirs * 0.8f < limit) ai.heldAt = vec2(b.pos.x, b.pos.z);
            capWithReason(std::max(0.f, (gap - 3.f) * 0.7f + theirs * 0.8f), behind(b));
            if (gap < 3.f) capWithReason(0.f,behind(b));
        }
    }
    // Pass queues even from a complete stop on a two-lane road. Look for a
    // real leader in our lane, and never use a pedestrian or a signal as a reason.
    const bool junction = world->nodes[ai.to].degree >= 3 || world->nodes[ai.to].control != RoadNode::None;
    const float passEnd = junction ? (turnSide(ai) ? 65.f : 30.f) : lanes(ai.nextEdge,ai.to)==1 ? 25.f : 9.f;
    bool slowLeader = false;
    for (const auto& b : bodies) {
        if (b.id == &v || b.dir == vec2(0) || std::fabs(b.pos.y-p.y)>3.f ||
            glm::dot(b.dir,dn)<.65f) continue;
        const vec2 rel=vec2(b.pos.x,b.pos.z)-p2, q=vec2(b.pos.x,b.pos.z)-L.a;
        const float ahead=glm::dot(rel,dn), off=std::fabs(glm::dot(q,laneLeft));
        if (ahead>0 && ahead<halfLen+b.radius+28.f &&
            off<v.def.size.x*.5f+b.halfW+.25f &&
            glm::dot(vec2(b.vel.x,b.vel.z),dn)<cruiseLimit*.65f) {slowLeader=true; break;}
    }
    const bool canConsider = !ai.panic && !yield && !skirting && ai.pass<=0 && ai.backing<=0 &&
        !wall && !ai.waiting && !world->nodes[ai.to].ring && lanes(ai.edge,ai.from)==2 &&
        (path ? (!junction || s>6.f) && toEnd>passEnd && slowLeader :
                s>12.f && toEnd>80.f && ai.temper==DriverAI::Hurried && spd>2.f &&
                glm::length(ai.heldAt-p2)<34.f) && limit<cruiseLimit*.72f;
    if (ai.behind<0) ai.behind=std::min(0.f,ai.behind+dt);
    else if (canConsider) ai.behind+=dt;
    else ai.behind=std::max(0.f,ai.behind-dt);
    if (canConsider && ai.behind>1.4f) {
        const int other=1-ai.lane;
        const TrafficLane O=lane(ai.edge,ai.from,other);
        const vec2 od=glm::normalize(O.b-O.a);
        bool room=true;
        for (const auto& b : bodies) {
            if (b.id==&v || std::fabs(b.pos.y-p.y)>3.f) continue;
            const vec2 r=vec2(b.pos.x,b.pos.z)-p2, q=vec2(b.pos.x,b.pos.z)-O.a;
            const float al=glm::dot(r,od), off=std::fabs(q.x*od.y-q.y*od.x);
            const float c=b.dir==vec2(0) ? 1.f : std::fabs(glm::dot(b.dir,od));
            const float sn=std::sqrt(std::max(0.f,1.f-c*c));
            const float width=sn*b.radius+c*b.halfW, length=c*b.radius+sn*b.halfW;
            if (off>v.def.size.x*.5f+width+.65f) continue;
            const float theirs=glm::dot(vec2(b.vel.x,b.vel.z),od);
            if (!guidance::laneGap(al,halfLen+length,spd,theirs)) {room=false; break;}
        }
        if (room) {
            if (turnSide(ai)) ai.wantLane=ai.wantLane<0 ? ai.lane : -1;
            else ai.nextLane=lanes(ai.nextEdge,ai.to)==1 ? 1 : other;
            ai.lane=other; ai.behind=-4.f;
            if (path && getenv("BK_ROAD_STATS")) LOGI("pilot passing at %.1f,%.1f lane %d speed %.1f",p.x,p.z,other,spd);
        } else ai.behind=.6f;
    }
    // ---- the junction ahead
    const RoadNode& nodeTo = world->nodes[ai.to];
    const RoadEdge::End& end = E.end(ai.to);
    const int turn = turnSide(ai);
    float toNode = glm::dot(nodeTo.pos - p2, dn);
    const bool entry = nodeTo.ring && !E.ring;
    const float stopBack = entry ? std::max(end.stop, std::min(5.f, len*.45f)) : end.stop;
    float rem = toNode - stopBack - halfLen - 0.5f; // from the bumper to the line
    ai.waiting = false;
    if (entry && rem >= -.25f && rem < 45.f) {
        uint32_t blocker=traffic_debug::none;
        if (!ringGap(*world,ai.to,&v,bodies,blocker)) {
            ai.go=false; ai.waiting=true;
            capWithReason(std::sqrt(5.f*std::max(0.f,rem-.45f)), {"Yielding to circulating car",blocker});
        }
    } else if (!nodeTo.ring && nodeTo.control != RoadNode::None && rem < (path ? 165.f : 60.f) && rem > -2.5f && !(ai.go && rem < 0.5f && nodeTo.control != RoadNode::Lights)) {
        bool stop = false;
        traffic_debug::Reason junctionReason{"Stop sign"};
        uint32_t blocker=traffic_debug::none;
        ai.ticket.update(ai.to,clock,dt,rem,spd); // kept through a little creeping and while the way out is full
        if (nodeTo.control != RoadNode::Lights) ai.lineTime = ai.ticket.stopped; else if (rem < 1.8f && spd < .18f) ai.lineTime += dt; else ai.lineTime=0;
        const float canStop = spd * spd / (2.f * 3.4f);
        if (nodeTo.control == RoadNode::Lights) {
            // Use the mast's node axis, never the bent lane tangent at a skewed junction.
            vec2 axis=world->nodes[ai.from].pos-nodeTo.pos;
            Signal sg=world->signalAt(ai.to,axis/std::max(.001f,glm::length(axis)),clock);
            junctionReason={sg.light==Signal::Red?"Red light":sg.light==Signal::Amber?"Amber light":"Signal reaction"};
            if (sg.light == Signal::Red) {
                stop=rem>=-.05f;
                if(stop)ai.go=false;
            } else if (sg.light == Signal::Amber) {
                stop=rem>=0 && (spd<1.f||rem>=canStop);
            } else {
                if (rem < 6.f && ai.lineTime > 0.3f && sg.since < ai.react) stop = true; // it takes a moment to notice
                // turning left: oncoming traffic goes first
                if (turn > 0 && rem < 7.f && !ai.go) { if (crossingClear(v, ai.to, dn, turn, bodies, ai.temper == DriverAI::Hurried ? 2.6f : 3.8f, true, &blocker)) { if (rem < 1.5f) ai.go = true; } else stop = true; }
            }
        } else if (end.halt && !ai.go) {
            stop = true;
            const bool all = nodeTo.control == RoadNode::AllWay;
            // the car at the front of the line takes its turn: in order of arrival where everyone stops, else when there is a gap
            if (rem < 2.2f && ai.lineTime>0) {
                bool mine=true;
                if(all){
                    const commute::Arrival me{ai.ticket.arrival,{dn.x,dn.y},v.bodyId().GetIndexAndSequenceNumber()};
                    bool listed=false; std::vector<commute::Arrival> line{me};
                    for(auto& t:turns)if(t.node==ai.to){
                        if(t.who==&v){listed=true;t.left=1.f;t.arrival=me;continue;}
                        if(t.granted)mine=false; else line.push_back(t.arrival);
                    }
                    if(mine)mine=commute::winner(line,clock)==me.serial; // in order of arrival; who has waited six seconds goes before all the rest
                    if(!listed)turns.push_back({ai.to,&v,1.f,me,false});
                }
                mine=mine&&ai.lineTime>=1.2f;
                if (mine && crossingClear(v, ai.to, dn, turn, bodies, all ? 1.6f : ai.wait > 9.f ? 2.6f : 4.2f, false, &blocker)) {
                    ai.go = true; stop = false;
                    for (auto& t : turns) if (t.who == &v) {t.left=2.1f;t.granted=true;} // long enough to be across
                }
                ai.wait += dt;
            }
        } else if (turn > 0 && !E.ring && rem < 7.f && !ai.go) { // off the main road across the oncoming lane
            if (crossingClear(v, ai.to, dn, turn, bodies, 3.8f, true, &blocker)) ai.go = true; else stop = true;
        }
        // a siren coming to the same junction: let it through whatever the lights say
        for (auto& sb : sirens) {
            vec2 r = nodeTo.pos - vec2(sb.pos.x, sb.pos.z), sv(sb.vel.x, sb.vel.z); float sd = glm::length(r);
            if (sb.id != &v && std::fabs(sb.pos.y - p.y) < 3.f && sd < 60.f && sd > 4.f && glm::dot(sv, r / sd) > 4.f && rem > -0.5f && rem > canStop - 3.f) { junctionReason={"Emergency vehicle"}; blocker=traffic_debug::none; stop = true; ai.go = false; break; }
        }
        if (stop) {
            if(blocker!=traffic_debug::none)junctionReason={"Yielding to Car",blocker};
            capWithReason(rem < 0.65f ? 0.f : std::sqrt(2.f * 2.6f * rem) * (rem < 3.f ? 0.75f : 1.f) + 0.25f, junctionReason);
            ai.waiting = rem < 12.f;
        }
    }
    static const bool frontTrace = getenv("BK_FRONT") != nullptr; // debug: what holds the first car of a queue
    if (frontTrace && spd < 0.4f && (rem < 4.f || s < 14.f) && std::fmod(clock, 2.f) < 1.f / 60.f) LOGI("front %.0f,%.0f edge %d-%d turn %d rem %.1f limit %.1f waiting %d go %d light %d ped %.1f held %.1f,%.1f blocked %.1f", p.x, p.z, ai.from, ai.to, turn, rem, limit, ai.waiting, ai.go, nodeTo.control == RoadNode::Lights ? (int)world->signalAt(ai.to, dn, clock).light : -1, pedestrianLimit, ai.heldAt.x, ai.heldAt.y, ai.blocked);
    // This veto is independent of signals, patience and the brisk pilot.
    // Once the front bumper crosses the stop line, keep clearing the box.
    // A through car on the circle already has priority. Never queue it behind
    // an entry reservation. Physical following distances still apply.
    if (!(E.ring && world->edges[ai.nextEdge].ring) && nodeTo.degree >= 3 && rem >= -.25f && rem < std::max(12.f, spd*spd/6.f + 5.f)) {
        bool full = false;
        uint32_t exitCar=traffic_debug::none;
        commute::XY start{L.b.x,L.b.y},finish{N.a.x,N.a.y};
        for (const auto& claim : exits)
            if (claim.car != &v && claim.node == ai.to && ((claim.edge==ai.nextEdge&&claim.lane==ai.nextLane)||
                    (!entry&&commute::conflict(start,finish,claim.start,claim.finish))))
                { full = true; exitCar=claim.serial; break; }
        const vec2 normal(-ndir.y,ndir.x);
        for (const auto& b : bodies) {
            if (full) break;
            if (b.id == &v || b.dir == vec2(0) || std::fabs(b.pos.y - N.y0) > 3.f) continue;
            const vec2 delta = vec2(b.pos.x,b.pos.z) - N.a;
            const float c = std::fabs(glm::dot(b.dir,ndir)), sn = std::fabs(glm::dot(b.dir,normal));
            if (street::blocksExit(glm::dot(delta,ndir),glm::dot(delta,normal),
                    c*b.radius+sn*b.halfW,sn*b.radius+c*b.halfW,2.f*halfLen,v.def.size.x*.5f)) { full = true; exitCar=b.serial; }
        }
        if (full || ai.waiting || limit <= .6f || ai.backing > 0) {
            std::erase_if(exits,[&](const auto& x){ return x.car==&v && x.node==ai.to; });
        }
        if (full) {
            ai.go = false;
            ai.waiting = true;
            capWithReason(rem < .8f ? 0.f : std::sqrt(5.f*(rem-.75f)), {"Exit blocked",exitCar});
            // Don't monopolize an all-way stop when our own exit is blocked.
            turns.erase(std::remove_if(turns.begin(),turns.end(),[&](const auto& t) {
                return t.node == ai.to && t.who == &v;
            }),turns.end());
        } else if (!ai.waiting && limit > .6f && rem < 2.f && ai.backing <= 0 && ai.hold <= 0) {
            bool reserved = false;
            for (auto& claim : exits) if (claim.car == &v && claim.node == ai.to) {
                claim.edge=ai.nextEdge; claim.lane=ai.nextLane;claim.start=start;claim.finish=finish;
                claim.ttl = entry ? 1.6f : 2.8f; reserved = true;
            }
            if (!reserved) exits.push_back({ai.to, ai.nextEdge, ai.nextLane, &v, entry ? 1.6f : 2.8f, v.bodyId().GetIndexAndSequenceNumber(),start,finish});
        }
    }
    // Check the receiving crossing before entry, including stopped walkers.
    if(turn&&rem>=-.25f&&rem<25.f)for(const auto& b:bodies){
        if(b.id==&v||b.dir!=vec2(0)||b.kerb||std::abs(b.pos.y-N.y0)>2.5f)continue;
        vec2 r=vec2(b.pos.x,b.pos.z)-N.a;
        float along=glm::dot(r,ndir);
        if(along>=-2&&along<=5&&std::abs(r.x*ndir.y-r.y*ndir.x)<3.2f){
            ai.waiting=true;ai.go=false;
            capWithReason(std::sqrt(5.f*std::max(0.f,rem-.5f)),{"Pedestrian"});
            std::erase_if(exits,[&](const auto& x){return x.car==&v&&x.node==ai.to;});
        }
    }
    if (static const char* tr = getenv("BK_ROAD_CAR"); tr && nodeTo.control == RoadNode::Lights && rem < 12.f && rem > -3.f && glm::length(vec2(atof(tr), atof(strchr(tr, ',') + 1)) - nodeTo.pos) < 12.f) LOGI("car %p t %.2f rem %.2f spd %.2f limit %.2f light %d go %d turn %d line %.1f", (void*)&v, clock, rem, fwdSpd, limit, world->signalAt(ai.to, dn, clock).light, ai.go, turn, ai.lineTime);
    if (ai.waiting) ai.blocked = std::max(0.f, ai.blocked - dt); // nothing wrong: it is not their turn
    else if (limit < 0.5f && spd < 0.6f) ai.blocked += dt; else if (spd > 1.5f) ai.blocked = std::max(0.f, ai.blocked - dt * 1.5f);
    const bool stalled = ai.stalled && ai.stalledFor >= 3.5f && !parkedAhead;
    if (!wall && !E.ring && !nodeTo.ring && !ai.waiting && !yield && !skirting && ai.pass <= 0 && ai.backing <= 0 &&
        (stalled || (parkedAhead && ai.blocked > 1.5f && toEnd > 12.f))) {
        if (stalled) ai.passBy = std::min(3.3f,laneOffset(E,ai.lane,ai.from)+E.width*.5f-v.def.size.x*.5f-.3f);
        bool clear = stalled ? ai.passBy > v.def.size.x + .35f :
            std::fabs(laneOffset(E,ai.lane,ai.from)-ai.passBy)+v.def.size.x*.5f < E.width*.5f;
        if (clear && islandOn(world, p2 - laneLeft * glm::dot(p2 - L.a, laneLeft) + laneLeft * ai.passBy, dn, 26.f, v.def.size.x*.5f+.2f, lerpf(L.y0, L.y1, saturate(s/std::max(len,1.f))))) clear = false;
        for (const auto& b : bodies) {
            if (b.id == &v || (stalled && b.id == ai.stalled) || std::fabs(b.pos.y-p.y)>3.f) continue;
            const vec2 rel(b.pos.x-p.x,b.pos.z-p.z);
            if (!street::clearToPass(glm::dot(rel,dn),glm::dot(rel,laneLeft)-ai.passBy,
                    b.radius+halfLen,b.halfW+v.def.size.x*.5f,glm::dot(vec2(b.vel.x,b.vel.z),dn))) {
                clear = false; break;
            }
        }
        if (clear) { ai.pass = stalled ? 6.f : 5.f; if (!stalled) ai.stalled = nullptr; }
    }
    if (yield) limit = std::min(limit, 3.f);
    if (ai.panic) {
        if (!yield && !ai.waiting && limit >= cruiseLimit - .01f) limit = std::max(limit, roadSpeed(E) * 1.3f); // hurry, but still drive
        ai.panicTimer -= dt;
        if (ai.panicTimer <= 0) ai.panic = false;
    }

    capWithReason(pedestrianLimit, {"Pedestrian"}); // panic must not undo a crossing stop
    if (v.flats) limit = std::min(limit, v.flatCount() > 1 ? 4.f : 7.f); // limping along
    if (ai.hold > 0) { ai.hold -= dt; limit = 0; reason={"Driver hold"}; }
    ai.limit = limit;
    auto rearFree = [&](const void* self,vec2 origin,vec2 facing,float half,float extra){
        return sweepFree(world,v,p,bodies,self,origin,facing,half,extra);
    };
    // The lane switches to the outbound edge as soon as we enter the box.
    const auto& prev = world->nodes[ai.from];
    const bool inside = (prev.degree >= 3 && glm::length(p2-prev.pos)<prev.size*.5f+halfLen) ||
                        (nodeTo.degree >= 3 && rem < 0 && toNode > -halfLen);
    const bool conflictZone = inside || wall || (nodeTo.degree>=3 && rem<10.f);
    ai.knot = conflictZone && !E.ring && !ai.waiting && ai.backing<=0 && spd<.6f ? ai.knot+dt : 0.f;
    if (ai.knot >= 6.f && ai.yieldTime<=0) {
        const auto id = v.bodyId().GetIndexAndSequenceNumber();
        for (const auto& b : bodies) {
            if (b.id==&v || b.player || b.parked || b.queued || std::fabs(b.pos.y-p.y)>3.f ||
                glm::length(b.vel)>.8f || b.dir==vec2(0) || glm::dot(b.dir,fwd)>.45f) continue;
            vec2 rel(b.pos.x-p.x,b.pos.z-p.z);
            if (glm::dot(rel,fwd)<0 || glm::length(rel)>halfLen+b.radius+3.f || std::fabs(glm::dot(rel,right))>2.6f) continue;
            if (street::yields(rearFree(&v,p2,fwd,halfLen,3.f),rearFree(b.id,p2+rel,b.dir,b.radius,3.f),id,b.serial)) {
                ai.backing = 1.25f; ai.yieldTime = 2.f; ai.stuck = ai.blocked = 0;
                break;
            }
        }
        ai.knot = 0;
    }
    // nose to nose and nobody can move: one of them backs up a little
    if (!conflictZone && !E.ring && ai.blocked > 11.f + (float)((size_t)&v / 64 % 5) * 1.7f && spd < 0.4f && limit < 0.6f && !ai.waiting && ai.backing <= 0) {
        bool room = true;
        for (auto& b : bodies) { vec2 rel(b.pos.x - p.x, b.pos.z - p.z); float bk = -glm::dot(rel, fwd); if (b.id != &v && bk > 0 && bk < halfLen + b.radius + 3.5f && std::fabs(rel.x * fwd.y - rel.y * fwd.x) < 2.2f) room = false; }
        if (room) ai.backing = 2.2f;
        if (getenv("BK_ROAD_STATS")) LOGI("stats: knot at %.1f,%.1f yaw %.0f edge %d-%d next %d lane %d temper %d pass %.1f held by %.1f,%.1f room %d why %s", p.x, p.z, std::atan2(fwd.x, fwd.y) * 57.3f, ai.from, ai.to, ai.nextTo, ai.lane, ai.temper, ai.pass, ai.heldAt.x, ai.heldAt.y, room, ai.stop_reason.label);
        ai.blocked = 5.f;
    }
    const bool offLine=std::fabs(glm::dot(p2-L.a,vec2(-dn.y,dn.x)))>1.f;
    const bool pinned=wall && (toEnd<9.f || s<12.f) && !ai.waiting && ai.backing<=0 &&
                      spd<.45f && (offLine || glm::dot(fwd,dn)<.75f) && limit>1.f;
    ai.wallTime=pinned ? ai.wallTime+dt : 0.f;
    if(ai.wallTime>=6.f && rearFree(&v,p2,fwd,halfLen,3.f)) {
        ai.backing=1.25f; ai.wallTime=ai.stuck=ai.blocked=0; ai.skirt=ai.passBy=0;
    }
    bool rearVeto=false;
    if(ai.backing>0){
        auto serial=v.bodyId().GetIndexAndSequenceNumber();
        auto own=recovery.end();bool other=false;
        for(auto it=recovery.begin();it!=recovery.end();++it){
            if(it->serial==serial)own=it;
            else if(glm::length(it->position-p2)<14)other=true;
        }
        if(other||ai.waiting||!rearFree(&v,p2,fwd,halfLen,own==recovery.end()?4.5f:1.5f)){
            ai.backing=0;ai.yieldTime=1.5f;rearVeto=true;reason={"Rear clearance"};
        }else if(own==recovery.end())recovery.push_back({serial,p2,.6f});
        else {own->ttl=.6f;own->position=p2;}
    }
    if(ai.backing>0)reason={"Reversing"};
    else if(ai.yieldTime>0&&!ai.waiting&&!rearVeto)reason={"Junction recovery"};
    traffic_debug::sample(ai,spd,dt,reason);
    if(surveyStep&&!path)collect.add(ai.edge,ai.from,ai.to,ai.lane,spd,roadSpeed(E),ai.stopped_seconds,ai.stop_reason.label);
    if (ai.backing <= 0 && ai.yieldTime > 0) {
        ai.yieldTime -= dt; throttle = 0; brake = 1; ai.limit = 0; return;
    }
    if(ai.backing>0){
        ai.backing-=dt;steer=0;throttle=0;
        brake=commute::reversePedal(fwdSpd);
        ai.reversingNow=brake>.02f||(path&&fwdSpd<-.3f); // rolling back is going back too
        if(!ai.reversingNow||ai.backing<=0){ai.backing=0;ai.yieldTime=1;ai.reversingNow=false;brake=1;}
        return;
    }
    float err = limit - fwdSpd;
    if (err > 0) {
        // nobody spins their wheels leaving the lights, except the ones who mean to
        const float foot = ai.temper == DriverAI::Hurried ? 0.7f : ai.temper == DriverAI::Hothead ? 0.55f : 0.36f;
        throttle = clampf(err * 0.35f, 0.f, ai.panic ? 0.9f : std::min(0.8f, foot + std::max(0.f, fwdSpd) * 0.05f));
    }
    else brake = clampf(-err * 0.45f, 0.f, 1.f);
    if (limit < 0.3f && fwdSpd < 1.f) { throttle = 0; brake = 1; }

    // stuck (wedged against something): give up after a while and become a parked car
    if (!inside && spd < 0.6f && limit > 3.f) ai.stuck += dt; else ai.stuck = std::max(0.f, ai.stuck - dt);
    if (path && spd < .4f && limit > 1.f && !ai.waiting && throttle > 0) ai.stuck += dt; // Auto Drive sees sooner that it is going nowhere, backs off further each time, and never just gives up
    if (ai.stuck > 7.f) { ai.stuck = 0; if (++ai.tries > 6) { if (path) { ai.tries = 0; autoDrive.replan = true; } else ai.enabled = false; } else ai.backing = path ? 1.4f + .9f * ai.tries : 1.6f; }
    if (spd > 7.f) ai.tries = 0;
}

bool TrafficSystem::crossingClear(const Vehicle& v, int node, vec2 mine, int turn, const std::vector<TrafficBody>& bodies, float within, bool oncomingOnly, uint32_t* blocker) const {
    const RoadNode& n = world->nodes[node];
    for (auto& b : bodies) {
        if (b.id == &v || b.parked || std::fabs(b.pos.y - n.y) > 5.f) continue;
        vec2 bv(b.vel.x, b.vel.z), r = n.pos - vec2(b.pos.x, b.pos.z); float bs = glm::length(bv), d = glm::length(r);
        if (b.dir == vec2(0)) continue; // people on foot are looked out for separately
        vec2 way = bs > 1.f ? bv / bs : b.dir; float facing = glm::dot(way, mine);
        if (oncomingOnly) {
            if (facing > -0.6f || b.signal > 0) continue;       // not oncoming, or turning across as well
            float to = glm::dot(r, way);                        // how far it has to the middle
            if (to < -4.f || std::fabs(r.x * way.y - r.y * way.x) > 11.f) continue;
            if (bs < 1.f ? to < n.size * 0.5f + 1.f : to < n.size * 0.5f + 6.f + bs * within) { if(blocker)*blocker=b.serial; return false; }
            continue;
        }
        if (d < n.size * 0.62f && bs > 0.8f) { if(blocker)*blocker=b.serial; return false; }      // in the middle of it
        if (bs < 2.f || glm::dot(r / std::max(d, 0.1f), way) < 0.75f) continue; // not coming here
        if (facing > 0.7f) continue;                            // the same way as me
        if (facing < -0.7f && turn < 0) continue;               // oncoming, and I turn right
        if ((d - n.size * 0.5f) / bs < within) { if(blocker)*blocker=b.serial; return false; }
    }
    return true;
}

void TrafficSystem::character(DriverAI& ai, Rng& rng, District district, float hour, float x, float z) {
    const auto area = district_life::area(district,x,z);
    const auto profile = district_life::at(area,hour);
    ai.cautiousStop = area == district_life::Area::Suburb;
    float r = rng.f();
    ai.temper = r < profile.calm ? DriverAI::Calm : r < profile.calm+profile.timid ? DriverAI::Timid : r < profile.calm+profile.timid+profile.angry ? DriverAI::Hothead : DriverAI::Hurried;
    switch (ai.temper) {
    case DriverAI::Calm: ai.cruise = rng.range(0.86f, 1.02f); ai.react = rng.range(0.5f, 1.1f); break;
    case DriverAI::Timid: ai.cruise = rng.range(0.74f, 0.88f); ai.react = rng.range(0.9f, 1.8f); break;
    case DriverAI::Hothead: ai.cruise = rng.range(0.98f, 1.14f); ai.react = rng.range(0.15f, 0.4f); break;
    case DriverAI::Hurried: ai.cruise = rng.range(1.08f, 1.26f); ai.react = rng.range(0.1f, 0.3f); break;
    }
    ai.cruise *= profile.cruise;
}

int TrafficSystem::turnSide(const DriverAI& ai) const {
    if (ai.from < 0 || ai.to < 0 || ai.nextTo < 0 || ai.nextEdge < 0) return 0;
    vec2 a = world->nodes[ai.from].pos, b = world->nodes[ai.to].pos, c = world->nodes[ai.nextTo].pos;
    if (glm::length(b - a) < 0.1f || glm::length(c - b) < 0.1f) return 0;
    vec2 u = glm::normalize(b - a), v = glm::normalize(c - b);
    float turn = u.y * v.x - u.x * v.y; // + left (left is +x when facing +z)
    return turn > 0.45f ? 1 : turn < -0.45f ? -1 : 0;
}

int TrafficSystem::turnSignal(const DriverAI& ai, vec2 at) const {
    if (ai.pass > 0 || ai.skirtTo > 1.f) return 1; // pulling out round something
    if (ai.skirtTo < -1.f) return -1;
    if (ai.to < 0 || glm::length(world->nodes[ai.to].pos - at) > 48.f) return 0;
    return turnSide(ai);
}


void TrafficSystem::pilot(Vehicle& v, const std::vector<TrafficBody>& bodies, float dt, Rng& rng,
                          const std::vector<vec2>& path, size_t at, int stars,
                          float& throttle, float& brake, float& steer, bool& handbrake) {
    auto& a = autoDrive;
    if (!a.takeControl(stars, steer, brake, handbrake,dt,throttle)) return;
    handbrake=false;throttle=brake=steer=0;
    if (path.size() < 2 || at >= path.size()-1) { handbrake=true;a.stop("no_passable_route");return; }
    const vec3 pos = v.position();
    vec2 p(pos.x, pos.z);
    vec2 segment = path[at+1] - path[at];
    float len = glm::length(segment);
    if (len < 0.01f) { a.stop("Invalid route"); return; }
    vec2 direction = segment / len;
    float along = glm::dot(p - path[at], direction);
    float off = glm::length(p - path[at] - direction * clampf(along, 0.f, len));
    // Only the planner may authorize a start recovery.
    float endSpeed=100.f;
    const bool away = glm::dot(direction, vec2(v.forward().x, v.forward().z)) < -0.4f;
    // A dead end: the way leads to its end and back. The sweep has to begin while there is road left for it, and may take a few goes,
    // so it is handed to the same hands that turn round at the start.
    if(at+2<path.size()&&at<gpsEdges.size()){
        const vec2 back=path[at+2]-path[at+1];const int road=gpsEdges[at]/2;
        if(glm::length(back)>1.f&&glm::dot(glm::normalize(back),direction)<-.94f&&size_t(road)<world->edges.size()&&
           glm::dot(direction,vec2(v.forward().x,v.forward().z))>.3f){
            const float room=v.def.wheelbase/std::tan(std::max(v.def.maxSteer,.2f))+v.def.size.z*.5f+3.f,left=len-along;
            if(a.recovery<0&&left<room){a.recovery=road;a.legs=0;a.settle=a.stuck=0;a.back=true;a.backX=-direction.x;a.backZ=-direction.y;}
            else if(a.recovery<0&&left<room+22.f)endSpeed=std::sqrt(std::max(2.2f,(left-room)*3.5f)); // and slowly enough to do it
        }
    }
    if(a.recovery<0)a.back=false; else if(a.back)direction=vec2(a.backX,a.backZ);
    if(turnaround(world,v,bodies,dt,direction,a,throttle,brake,steer,handbrake))return;
    if(a.back&&a.recovery<0){a.back=false;a.replan=true;handbrake=true;throttle=brake=0;return;} // it faces out of the dead end: the way from here, not the old line into it
    a.strayed = off > 23.f && !away ? a.strayed + dt : 0.f; // a new route is usually there within a moment; a tunnel or a bridge has to be driven to its end first
    if (a.strayed > 30.f) { a.stop("Off route"); return; }
    if (a.joining) {
        join(v, gpsDriver);
        if(at<gpsEdges.size()&&at<gpsLanes.size()&&size_t(gpsEdges[at]/2)<world->edges.size()){
            int state=gpsEdges[at];
            auto& road=world->edges[state/2];
            gpsDriver.edge=state/2;gpsDriver.from=(state&1)?road.b:road.a;
            gpsDriver.to=(state&1)?road.a:road.b;
            gpsDriver.lane=lanes(state/2,gpsDriver.from)==1?1:gpsLanes[at];
        }
        a.joining = false;
    }
    if (gpsDriver.edge < 0 || !gpsDriver.enabled) { a.stop("Road blocked"); return; }
    gpsDriver.cruise = a.cruise();
    drive(gpsDriver, v, bodies, dt, rng, throttle, brake, steer, &path, at);
    // A velocity envelope follows the GPS polyline beyond the immediate lane.
    float distance=std::max(0.f,len-along),cap=endSpeed;
    for(size_t i=at+1;i+1<path.size()&&distance<175.f;++i){
        auto u=path[i]-path[i-1],w=path[i+1]-path[i];
        if(glm::length(u)<.1f||glm::length(w)<.1f)continue;
        float cosine=glm::dot(glm::normalize(u),glm::normalize(w));
        if(cosine<.97f){
            float corner=cosine<.4f?4.4f:std::sqrt(12.f/std::max(.04f,1.f-cosine));
            cap=std::min(cap,std::sqrt(corner*corner+6.f*std::max(0.f,distance-10.f)));
        }
        distance+=glm::length(w);
    }
    if(!gpsDriver.reversingNow){
        float speed=v.speed();
        if(a.speedGoal<0)a.speedGoal=speed;
        a.speedGoal=std::min(speed+.65f+.7f*std::max(0.f,gpsDriver.stuck-1.f),a.speedGoal+2.3f*dt); // more foot when it does not move: a slope, a curb
        a.launch=std::min(throttle,a.launch+dt*.46f);
        throttle=std::min(a.launch,std::clamp((std::min(cap,a.speedGoal)-speed)*.45f,0.f,1.f));
        if(speed>cap){throttle=0;brake=std::max(brake,std::min(1.f,.16f+(speed-cap)*.3f));}
    }
    if (static const bool tell = getenv("BK_AUTO") != nullptr; tell && v.speed() < .3f && std::fmod(clock, 2.f) < dt) LOGI("pilot: thr %.2f brk %.2f hand %d cap %.1f goal %.2f launch %.2f reversing %d recovery %d stuck %.1f tries %d v %.2f pos %.1f %.1f nearest car %.1f m", throttle, brake, handbrake, cap, a.speedGoal, a.launch, gpsDriver.reversingNow, a.recovery, gpsDriver.stuck, gpsDriver.tries, v.forwardSpeed(), p.x, p.y, [&] { float d = 99; for (auto& b : bodies) if (b.id != &v && b.dir != vec2(0)) d = std::min(d, glm::length(vec2(b.pos.x, b.pos.z) - p)); return d; }()); // debug
    a.steering += clampf(steer - a.steering, -4.f*dt, 4.f*dt);
    steer = a.steering;
    float remaining = len - along;
    for (size_t i = at+1; i+1 < path.size() && remaining < 180.f; ++i)
        remaining += glm::length(path[i+1] - path[i]);
    float excess = away || a.strayed > 0 ? 0.f : v.speed() - a.approach(remaining);
    if (excess > 0 || (remaining <= 3.5f && !away && a.strayed <= 0)) {
        throttle = 0;
        brake = std::max(brake, clampf(0.32f + excess * 0.3f, 0.f, 1.f));
    }
    if (remaining <= 3.5f && !away && a.strayed <= 0 && v.speed() < 0.65f) {
        brake = 0; handbrake = true; a.stop("Arrived");
    } else if (brake > .02f && !gpsDriver.reversingNow && glm::dot(v.velocity(),v.forward())<1.2f && throttle == 0) {
        brake = 0; handbrake = true; // hold at a signal without selecting reverse
    }
}


// Resolve a daily activity to a real stall. Prefer curb bays reachable by the
// existing parking controller. Spread departures over lots using the trip id.
void TrafficSystem::assignTrip(DriverAI& ai,unsigned id)const{
    ai.tripId=id;
    const auto plan=commute::schedule(id,localHour);
    ai.trip_purpose=plan.purpose;
    ai.destination=-1;ai.routeEdges.clear();
    ai.destination_name.clear();
    if(world->parking.empty())return;
    using Site=commute::Trip;
    vec2 target(1580,-940);
    if(plan.site==Site::Shop){
        std::vector<int> shops;
        for(int i=0;i<int(world->landmarks.size());i++){
            auto& l=world->landmarks[i];if(isShop(l.type)||l.type==LandmarkType::Burger)shops.push_back(i);
        }
        if(!shops.empty()){
            auto& l=world->landmarks[shops[(id/4)%shops.size()]];
            target={l.pos.x,l.pos.z};ai.destination_name=l.name;
        }
    }
    float best=1e12f;
    for(int i=0;i<int(world->parking.size());i++){
        auto& b=world->parking[i];if(b.import)continue;
        auto district=b.district;
        float score=glm::length(vec2(b.pos.x,b.pos.z)-target);
        if(plan.site==Site::Home)score=district==District::Residential?0:5000;
        if(plan.site==Site::Work)score=(district==District::Industrial||district==District::Downtown||district==District::Midtown)?0:5000;
        unsigned h=(id*2654435761u)^unsigned(i*7919u);h^=h>>16;h*=0x7feb352du;
        score+=float(h%10000)*.005f+(b.lot?75.f:0.f);
        if(score<best){best=score;ai.destination=i;}
    }
    if(ai.destination<0)return;
    auto& bay=world->parking[ai.destination];
    if(plan.site==Site::Terminal)ai.destination_name="Port Solace International";
    if(ai.destination_name.empty())ai.destination_name=std::string(districtName(bay.district))+(plan.site==Site::Home?" home":" workplace");
}

int TrafficSystem::routed(DriverAI& ai,const Vehicle* car)const{
    if(ai.destination<0||ai.destination>=int(world->parking.size())||ai.panic)return -1;
    if(ai.routeEdges.empty()||clock>=ai.retryRoute){
        ai.routeEdges.clear();
        auto p=world->parking[ai.destination].pos;
        vec2 goal(p.x,p.z);
        int target=-1;float best=1e10f;
        for(int i=0;i<int(world->nodes.size());++i){
            auto& n=world->nodes[i];if(n.degree<2||n.ring)continue;
            float dist=glm::length(n.pos-goal)+4*std::abs(n.y-p.y);
            if(dist<best){best=dist;target=i;}
        }
        if(target<0)return -1;
        if(target==ai.to){
            // Carry on past the destination if no legal bay was available.
            ai.bayScan=0;return -1;
        }
        routing::Graph roads(*world);
        for(int i:blockedRoads)roads.mask[i].blocked=true;
        for(auto [i,h]:overhead)roads.mask[i].clearance=h;
        using Step=std::pair<float,int>;
        std::priority_queue<Step,std::vector<Step>,std::greater<Step>> q;
        std::vector<float> cost(world->nodes.size(),1e10f);
        std::vector<int> via(cost.size(),-1),prev(cost.size(),-1);
        cost[ai.to]=0;via[ai.to]=ai.edge;prev[ai.to]=ai.from;q.push({0,ai.to});
        while(!q.empty()){
            auto [t,u]=q.top();q.pop();if(t>cost[u])continue;
            if(u==target)break;
            auto here=world->nodes[u].pos;
            vec2 in=here-world->nodes[prev[u]].pos;
            for(int e:world->nodeEdges[u]){
                auto& edge=world->edges[e];
                if(e==via[u]||(edge.oneWay&&u!=edge.a))continue;
                if(car&&!roads.turn(2*via[u]+(world->edges[via[u]].a==u),
                        2*e+(edge.b==u),routing::profile(car->def)))continue;
                if(world->nodes[u].ring&&!world->edges[via[u]].ring&&!edge.ring)continue;
                int next=edge.a==u?edge.b:edge.a;
                vec2 out=world->nodes[next].pos-here;
                float len=glm::length(out);
                if(len<.1f)continue;
                float cosTurn=glm::dot(in,out)/(std::max(.1f,glm::length(in))*len);
                if(cosTurn<-.5f)continue;
                float candidate=t+len/std::max(3.f,roadSpeed(edge))+view.delay(e,u)+(1-cosTurn)*4;
                if(candidate>=cost[next])continue;
                cost[next]=candidate;prev[next]=u;via[next]=e;q.push({candidate,next});
            }
        }
        if(prev[target]<0)return -1;
        for(int n=target;n!=ai.to;n=prev[n])ai.routeEdges.push_back(via[n]);
        ai.retryRoute=clock+18.f;
    }
    int e=ai.routeEdges.back();ai.routeEdges.pop_back();
    auto& edge=world->edges[e];
    if(edge.a==ai.to||(!edge.oneWay&&edge.b==ai.to))return e;
    ai.routeEdges.clear();return -1;
}
