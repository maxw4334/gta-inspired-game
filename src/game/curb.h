#pragma once
#include <glm/glm.hpp>
#include <cmath>
#include <algorithm>

namespace curb {
using glm::vec2;
struct Danger {
    float time=2.5f;
    vec2 side{0};
    bool active() const {return time<2.5f;}
    // Test the whole remaining path through a crossing, not just the current feet.
    void consider(vec2 rel,vec2 velocity,float width,float length,float dy,vec2 path={0,0}){
        float vv=glm::dot(velocity,velocity);
        if(vv<6.25f || std::abs(dy)>2.5f)return;
        float speed=std::sqrt(vv);
        vec2 dir=velocity/speed,n(dir.y,-dir.x);
        float lat=glm::dot(rel,n),delta=glm::dot(path,n);
        float u=std::abs(delta)>.001f?std::clamp(-lat/delta,0.f,1.f):0.f;
        if(std::abs(lat+u*delta)>width+.85f)return;
        float gap=glm::dot(rel+path*u,dir)-length;
        if(gap<-.35f || gap>=time*speed)return;
        time=std::max(0.f,gap/speed);
        side=lat<0?-n:n;
    }
};
inline vec2 wall(vec2 at,vec2 lo,vec2 hi){
    vec2 inside=glm::min(at-lo,hi-at);
    int axis=inside.x<inside.y?0:1;
    vec2 n(0);n[axis]=at[axis]<(lo[axis]+hi[axis])*.5f?1.f:-1.f;
    return n;
}
inline vec2 dodge(vec2 side,vec2 inward){
    if(glm::dot(side,inward)<0)side=-side;
    if(glm::dot(side,inward)>.2f)return side;
    return glm::normalize(side+inward*.65f);
}
inline vec2 confine(vec2 next,vec2 at,vec2 lo,vec2 hi){
    return glm::clamp(next,glm::min(at,lo),glm::max(at,hi));
}
inline bool retreat(vec2 at,vec2 start,vec2 finish){
    vec2 a=start-at,b=finish-at;
    return glm::dot(a,a)<glm::dot(b,b);
}
}
