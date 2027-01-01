#pragma once
#include <glm/glm.hpp>
#include <algorithm>
#include <array>
#include <optional>
#include <vector>

namespace builder::access {
using glm::vec2;
struct Lot { unsigned id; vec2 aisle; float elevation,width=6; };
struct Cut {
    unsigned lot;
    int edge;
    float width;
    vec2 left,right;
    std::array<vec2,4> spline; // cubic, outer lane to aisle
    bool excludes(vec2 point,float radius) const {
        vec2 d=right-left;
        float t=std::clamp(glm::dot(point-left,d)/glm::dot(d,d),0.f,1.f);
        return glm::distance(point,left+t*d)<=radius+2.f;
    }
};
// Use the aisle mouth, never the building centre. Check the whole swept
// driveway against structures and existing access before removing any curb.
template<class World,class Clear>
std::vector<Cut> generate(const World& w,std::vector<Lot> lots,Clear clear){
    std::sort(lots.begin(),lots.end(),[](auto a,auto b){return a.id<b.id;});
    std::vector<Cut> result;
    for(auto l:lots){
        float best=36.f, width=std::clamp(l.width,5.f,8.f);
        std::optional<Cut> choice;
        for(int i=0;i<int(w.edges.size());++i){
            auto& e=w.edges[i];
            if(e.bridge||e.tunnel||e.ring||e.tier==1||e.type==decltype(e.type)::Highway)continue;
            auto& a=w.nodes[e.a];auto& b=w.nodes[e.b];
            float len=glm::distance(a.pos,b.pos);
            float lo=a.size*.5f+width*.5f+3,hi=len-b.size*.5f-width*.5f-3;
            if(hi<=lo)continue;
            vec2 d=(b.pos-a.pos)/len,n(-d.y,d.x);
            float t=std::clamp(glm::dot(l.aisle-a.pos,d),lo,hi);
            vec2 center=a.pos+d*t;
            if(glm::dot(l.aisle-center,n)<0)n=-n;
            vec2 curb=center+n*(e.width*.5f);
            float span=glm::dot(l.aisle-curb,n),dist=glm::distance(l.aisle,curb);
            if(span<3||dist>=best||dist>span*1.25f||std::abs(l.elevation-(a.y+(b.y-a.y)*t/len))>.12f*span)continue;
            vec2 half=d*(width*.5f);
            Cut c{l.id,i,width,curb-half,curb+half,{curb-n*1.6f,curb,curb+n*(span*.6f),l.aisle}};
            if(!clear(c))continue;
            choice=c;best=dist;
        }
        if(choice)result.push_back(*choice);
    }
    return result;
}
}
