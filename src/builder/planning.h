#pragma once
#include "builder/map_edit.h"
#include "builder/coupling.h"
#include <limits>
namespace builder::planning {
using P=coupling::P;
inline P xz(V3 a){return {a[0],a[2]};}
struct Preview {
    double length,run,angle,deltaY,grade;
    bool gradeWarning,clearanceWarning;
};
inline Preview preview(V3 a,V3 b,double maxGrade=10,double clearance=INFINITY,double minimum=5){
    double x=double(b[0])-a[0],z=double(b[2])-a[2],dy=double(b[1])-a[1];
    double run=std::hypot(x,z),grade=run?100*dy/run:0;
    return {std::hypot(run,dy),run,std::atan2(z,x)*57.29577951308232,dy,grade,
        !(run>0&&std::isfinite(run)&&std::isfinite(grade)&&std::abs(grade)<=maxGrade),
        !(clearance>=minimum)};
}
// Vertical separation at a plan-view crossing of two straight spans.
inline double crossing(V3 a,V3 b,V3 c,V3 d){
    P u=xz(b)-xz(a),v=xz(d)-xz(c),w=xz(c)-xz(a);
    float den=coupling::cross(u,v);
    if(!den){
        if(coupling::cross(w,u)!=0||glm::dot(u,u)==0||glm::dot(v,v)==0)return INFINITY;
        float p=glm::dot(w,u)/glm::dot(u,u),q=glm::dot(w+v,u)/glm::dot(u,u);
        float lo=std::max(0.f,std::min(p,q)),hi=std::min(1.f,std::max(p,q));
        if(hi<lo||p==q)return INFINITY;
        auto gap=[&](float t){return std::lerp(a[1],b[1],t)-std::lerp(c[1],d[1],(t-p)/(q-p));};
        return gap(lo)*gap(hi)<=0?0:std::min(std::abs(gap(lo)),std::abs(gap(hi)));
    }
    float t=coupling::cross(w,v)/den,s=coupling::cross(w,u)/den;
    if(t<0||t>1||s<0||s>1)return INFINITY;
    return std::abs(std::lerp(a[1],b[1],t)-std::lerp(c[1],d[1],s));
}
struct Curve {
    V3 a,b,c,d;
    V3 operator()(float t)const{
        V3 p;float u=1-t;
        for(int i=0;i<3;i++)p[i]=u*u*u*a[i]+3*u*u*t*b[i]+3*u*t*t*c[i]+t*t*t*d[i];
        return p;
    }
};
inline Curve curve(const Document& d,const Id& id){
    auto node=[&](Id key){for(auto& n:d.nodes)if(n.id==key)return n.position;
        throw std::invalid_argument("Missing endpoint");};
    for(auto& r:d.roads)if(r.id==id)return {node(r.a),r.c1,r.c2,node(r.b)};
    throw std::invalid_argument("Missing entrance road");
}
inline Entrance snapEntrance(const Document& d,const Id& id,P cursor){
    auto c=curve(d,id);
    auto dist=[&](float t){return glm::length(xz(c(t))-cursor);};
    float t=0;
    for(int i=1;i<=128;i++)if(dist(i/128.f)<dist(t))t=i/128.f;
    for(float h=1/256.f;h>1e-7f;h*=.5f){
        if(t>=h&&dist(t-h)<dist(t))t-=h;
        else if(t+h<=1&&dist(t+h)<dist(t))t+=h;
    }
    return {id,t};
}
inline P vertex(const PolygonArea& a,size_t i){
    auto v=a.boundary[i%a.boundary.size()];return {v[0],v[1]};
}
inline float distanceTo(P p,P a,P b){
    P v=b-a;
    return glm::length(p-a-v*std::clamp(glm::dot(p-a,v)/glm::dot(v,v),0.f,1.f));
}
inline bool contains(const PolygonArea& a,P p,float inset=0){
    bool in=false;
    for(size_t i=0;i<a.boundary.size();i++){
        P u=vertex(a,i),v=vertex(a,i+1);
        if(distanceTo(p,u,v)<inset)return false;
        if((u.y>p.y)!=(v.y>p.y)&&p.x<u.x+(v.x-u.x)*(p.y-u.y)/(v.y-u.y))in=!in;
    }
    return in;
}
inline void check(const Document& d,const PolygonArea& a){
    static const std::set<Id> kinds={"parking","salvage","container","beach","park","plaza","apron"};
    if(!a.surface.empty()&&a.surface!="unpaved_shell_lot"&&a.surface!="paved")throw std::invalid_argument("Unknown lot surface");
    size_t n=a.boundary.size();
    if(!kinds.count(a.kind)||n<3||n>256||!(a.entrance.t>=0&&a.entrance.t<=1))
        throw std::invalid_argument("Bad polygon metadata");
    auto anchor=xz(curve(d,a.entrance.segment)(a.entrance.t));
    double area=0;float gap=INFINITY;
    for(size_t i=0;i<n;i++){
        P u=vertex(a,i),v=vertex(a,i+1);
        if(!(glm::length(u-anchor)<2000&&glm::length(v-u)>.05f))
            throw std::invalid_argument("Invalid lot edge");
        gap=std::min(gap,distanceTo(anchor,u,v));
        area+=coupling::cross(u-anchor,v-anchor);
        if(distanceTo(vertex(a,i+2),u,v)<.001f||distanceTo(u,v,vertex(a,i+2))<.001f)
            throw std::invalid_argument("Folded lot edge");
        for(size_t j=i+2;j<n;j++){
            if(i==0&&j==n-1)continue;
            P w=vertex(a,j),q=vertex(a,j+1);
            if(std::max(u.x,v.x)<std::min(w.x,q.x)||std::max(w.x,q.x)<std::min(u.x,v.x)||
               std::max(u.y,v.y)<std::min(w.y,q.y)||std::max(w.y,q.y)<std::min(u.y,v.y))continue;
            if(coupling::cross(v-u,w-u)*coupling::cross(v-u,q-u)<=0&&
               coupling::cross(q-w,u-w)*coupling::cross(q-w,v-w)<=0)
                throw std::invalid_argument("Crossed lot edges");
        }
    }
    if(std::abs(area)<2||gap>40)throw std::invalid_argument("Check lot area and entrance");
}
struct Placement { Id kind; P at; float heading; };
struct Lot { V3 entrance; PolygonArea activity; std::vector<Placement> items; };
inline Lot generate(const Document& d,const PolygonArea& a){
    check(d,a);
    Lot lot{curve(d,a.entrance.segment)(a.entrance.t),a,{}};
    if(a.kind=="beach"||a.kind=="apron")return lot;
    bool parking=a.kind=="parking",yard=a.kind=="container"||a.kind=="salvage";
    float dx=parking?3:yard?9:12,dz=parking?11:dx,rad=parking?2.95f:yard?4:2;
    P lo=vertex(a,0),hi=lo;
    for(auto [x,z]:a.boundary){
        lo.x=std::min(lo.x,x);lo.y=std::min(lo.y,z);
        hi.x=std::max(hi.x,x);hi.y=std::max(hi.y,z);
    }
    if((hi.x-lo.x)*(hi.y-lo.y)>500000)throw std::invalid_argument("Subdivide large lot");
    for(float z=lo.y+rad;z<=hi.y-rad;z+=dz)
        for(float x=lo.x+rad;x<=hi.x-rad;x+=dx){
            P p{x,z};
            if(std::abs(x-lot.entrance[0])<rad+3||!contains(a,p,rad))continue;
            lot.items.push_back({parking?"stall":yard?a.kind:a.kind=="park"?"tree":"bench",p,0});
        }
    if(a.surface=="unpaved_shell_lot"){
        for(auto& item:lot.items)if(item.kind=="stall")item.kind="unmarked_stall";
        int edge=0;
        const char* props[]={"picnic_table","dumpster","utility_pole"};
        for(size_t i=0;i<a.boundary.size()&&edge<3;i++){
            P u=vertex(a,i),v=vertex(a,i+1),dir=(v-u)/glm::length(v-u);
            for(float side:{-1.f,1.f}){
                P p=(u+v)*.5f+coupling::normal(dir)*(side*2.f);
                if(!contains(a,p,1.7f)||glm::length(p-xz(lot.entrance))<7)continue;
                lot.items.erase(std::remove_if(lot.items.begin(),lot.items.end(),[&](auto& x){
                    return glm::length(x.at-p)<5;
                }),lot.items.end());
                lot.items.push_back({props[edge++],p,std::atan2(dir.y,dir.x)});break;
            }
        }
        lot.items.push_back({"tire_track_apron",xz(lot.entrance),0});
    }
    return lot;
}
struct Link { Id from,to; int in,out; coupling::Control rule; };
struct Section { int forward,reverse;float start=0,end=0;std::vector<Placement> stalls; };
struct Anchor { Id kind; P at; float heading; bool smashable=false; };
struct TollLane {
    P at; float heading; bool cash; int fee; bool gate;
    enum Result { Through,Wait,Paid,GateStrike };
    Result enter(int& money,bool stopped)const{
        if(!cash)return Through;
        if(!stopped)return gate?GateStrike:Through;
        if(money<fee)return Wait;
        money-=fee;return Paid;
    }
};
struct Bake {
    std::map<Id,std::vector<Anchor>> roadside;
    std::map<Id,std::vector<TollLane>> tolls;
    std::map<Id,std::vector<coupling::Line>> whiteStopBars,whiteCrosswalks;
    std::map<Id,coupling::Plan> junctions;
    std::map<Id,std::vector<Entry>> rings;
    std::map<Id,std::vector<Link>> turns;
    std::map<Id,Section> sections;
    std::map<Id,Lot> lots;
};
Bake bake(const Document&,const Document* previous=nullptr);
}
