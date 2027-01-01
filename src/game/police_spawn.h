#pragma once
#include <cmath>

// Where the next patrol car may come from. The police know what somebody has seen and nothing more: while the player is out
// of sight nobody new turns up on the way he is taking, and once he has nearly shaken a small search off nobody new turns up.
namespace police_spawn {
struct Ask {
    float px = 0, pz = 0, vx = 0, vz = 0; // the player
    float lx = 0, lz = 0;                 // where he was last seen or reported
    int stars = 1;
    bool seen = false, spotted = false;   // seen: right now; spotted: by an officer at some point, not only reported
    float unseen = 0, limit = 1;          // seconds out of sight, and how many it takes to be rid of them
};
// May another car be sent at all?
inline bool allowed(const Ask& a) {
    if (a.seen || !a.spotted) return true;
    if (a.stars == 1) return a.unseen < 1.5f;
    return a.unseen < (a.stars >= 3 ? .60f : .35f) * a.limit;
}
// Contact must be renewed by an officer; a fresh report alone does not track the car.
inline float searchSeconds(int stars, bool spotted) {
    return spotted ? (stars >= 3 ? 40.f + 8.f * (stars-3) : 12.f * stars) : 50.f + 10.f * stars;
}
// Is (x, z) a fair place for it to appear?
inline bool fits(const Ask& a, float x, float z) {
    const float dx = x - a.px, dz = z - a.pz, d = std::hypot(dx, dz), speed = std::hypot(a.vx, a.vz);
    const float ahead = speed > 5.f && d > 1.f ? (dx * a.vx + dz * a.vz) / (d * speed) : -1.f; // 1: dead ahead
    if (d < 65.f) return false;
    if (a.seen) return a.stars <= 2 ? ahead < 0.25f : ahead < 0.6f || d > 140.f; // called over the radio: from behind and the sides first
    // After contact breaks, use the reported or last observed location only.
    // Actual player distance is an anti-pop-in exclusion, never a target.
    return std::hypot(x - a.lx, z - a.lz) < 240.f;
}
}

namespace police_spawn {
// Sample the connected corridor by signed road distance from the last fix.
// sample supplies legal lane positions oriented toward the fix, including on bends.
// Reject visible or occupied positions. Caller may try the other side next.
struct Intercept { float x,z,yaw; int edge; float y=0; };
template<class Sample,class Visible,class Clear>
bool corridor(const Ask& a,bool ahead,Sample sample,Visible visible,Clear clear,Intercept& out){
    if(a.stars<2 || !(a.seen||a.spotted) || !allowed(a))return false;
    for(int metres=ahead?155:95;metres<=235;metres+=20){
        Intercept p{};
        if(!sample(ahead?metres:-metres,p) || p.edge<0)continue;
        if(std::hypot(p.x-a.px,p.z-a.pz)<85.f || visible(p) || !clear(p))continue;
        if(!a.seen && std::hypot(p.x-a.lx,p.z-a.lz)>240.f)continue;
        out=p;
        return true;
    }
    return false;
}
}

namespace police_spawn {
// Trace away from the fix, spawning in the reverse direction of traversal.
// lane(edge,from) returns a trimmed TrafficLane, including road elevation.
template<class Map,class P,class Lane>
bool trace(const Map& w,int edge,P fix,P heading,int metres,Lane lane,Intercept& out){
    if(edge<0||edge>=int(w.edges.size())||!metres)return false;
    float left=std::abs(metres);
    if(metres<0)heading=-heading;
    auto dot=[](P a,P b){return a.x*b.x+a.y*b.y;};
    for(int hop=0;hop<32;++hop){
        const auto& e=w.edges[edge];
        P d=w.nodes[e.b].pos-w.nodes[e.a].pos;
        float len=std::sqrt(dot(d,d));
        if(len<.1f||e.ring||std::abs(dot(d,heading))<.01f)return false;
        bool forward=dot(d,heading)>0;
        if(forward&&e.oneWay)return false;
        int beyond=forward?e.b:e.a; // not "far": a macro on Windows
        d*= (forward?1.f:-1.f)/len;
        P end=w.nodes[beyond].pos;
        float span=dot(end-fix,d);
        if(span<0||span>len+.1f)return false;
        if(left<=span){
            auto l=lane(edge,beyond);
            float offset=span-left-dot(end-l.a,d);
            if(offset<6||offset>dot(l.a-l.b,d)-6)return false;
            P p=l.a-d*offset;
            out={p.x,p.y,std::atan2(-d.x,-d.y),edge,l.y0+(l.y1-l.y0)*offset/dot(l.a-l.b,d)};
            return true;
        }
        left-=span;
        float best=.55f;
        int next=-1;
        for(int id:w.nodeEdges[beyond]){
            auto& n=w.edges[id];
            if(id==edge||n.ring||(n.oneWay&&n.a==beyond))continue;
            P v=w.nodes[n.a==beyond?n.b:n.a].pos-end;
            float size=std::sqrt(dot(v,v));
            if(size>.1f&&dot(d,v)>best*size){best=dot(d,v)/size;next=id;}
        }
        if(next<0)return false;
        edge=next;heading=d;fix=end;
    }
    return false;
}
}
