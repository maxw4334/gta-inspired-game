#pragma once
#include <nlohmann/json.hpp>
#include <algorithm>
#include <cmath>
#include <map>
#include <random>
#include <stdexcept>
#include <vector>
namespace builder::nature {
using J=nlohmann::json;
struct P {
    float x,z;
    P operator-(P b)const{return {x-b.x,z-b.z};}
    P operator+(P b)const{return {x+b.x,z+b.z};}
    P operator*(float t)const{return {x*t,z*t};}
    float dot(P b)const{return x*b.x+z*b.z;}
    float len()const{return std::hypot(x,z);}
};
struct Node {P p;float width,depth,y,speed;};
struct Body {
    std::string id,preset;
    bool spline,channel,overrideDry;
    std::vector<Node> nodes;
};
inline Body parse(const J& j){
    auto type=j.at("type").get<std::string>();
    bool spline=type=="spline";
    Body b{j.at("id"),j.at("preset"),spline,j.value("boat_channel",false),j.value("override_exclusions",false),{}};
    if((!spline&&type!="polygon")||(!spline&&b.channel)||b.id.empty()||
       (b.preset!="ocean_coastal"&&b.preset!="marsh_tannic"&&b.preset!="canal_murky"&&b.preset!="pool_clear"))
        throw std::invalid_argument("water attributes");
    for(auto& n:j.at("nodes")){
        Node a=spline?Node{{n.at("x"),n.at("z")},n.at("width"),n.at("depth"),n.at("surface_y"),n.at("flow_speed")}:
                      Node{{n.at(0),n.at(1)},0,j.at("max_depth"),j.at("surface_y"),0};
        if(!(a.depth>0)|| (spline&&a.width<=0)||(!b.nodes.empty()&&(a.p-b.nodes.back().p).len()<.001f))
            throw std::invalid_argument("water geometry");
        b.nodes.push_back(a);
    }
    if(!spline&&b.nodes.size()>1&&(b.nodes.front().p-b.nodes.back().p).len()<.001f)b.nodes.pop_back();
    if(b.nodes.size()<(spline?2u:3u))throw std::invalid_argument("water node count");
    return b;
}
struct Sample {
    float surface=0,depth=0,inset=-1e9f;
    P flow{};
    std::string preset;
    bool channel=false;
    bool wade()const{return depth>0&&depth<.8f;}
    bool swim()const{return depth>=.8f;}
    bool boat()const{return depth>=1.5f;}
};
inline Sample shape(const Body& b,P p){
    Sample s;bool inside=false;
    for(size_t i=b.spline?1:0;i<b.nodes.size();++i){
        auto a=b.nodes[i?i-1:b.nodes.size()-1],c=b.nodes[i];
        P d=c.p-a.p,r=p-a.p;
        float t=std::clamp(r.dot(d)/d.dot(d),0.f,1.f);
        float dist=(r-d*t).len();
        if(!b.spline&&(a.p.z>p.z)!=(c.p.z>p.z)&&r.x<d.x*r.z/d.z)inside=!inside;
        float width=std::lerp(a.width,c.width,t);
        float inset=width*.5f-dist;
        if(inset>s.inset)s={std::lerp(a.y,c.y,t),std::lerp(a.depth,c.depth,t),inset,
            d*(std::lerp(a.speed,c.speed,t)/d.len()),b.preset,b.channel&&dist<=width*.30f};
    }
    if(!b.spline&&inside)s.inset=-s.inset;
    return s;
}
struct Vessel {float beam=3,turnRadius=6,height=3,depth=1.5f;};
template<class Ceiling>
bool navigable(const Body& b,Vessel v,Ceiling clearance){
    if(!b.channel||!b.spline)return false;
    for(size_t i=1;i<b.nodes.size();++i){
        auto a=b.nodes[i-1],c=b.nodes[i];P u=c.p-a.p;
        if(std::min(a.width,c.width)*.6f<v.beam+1||std::min(a.depth,c.depth)<v.depth)return false;
        if(i+1<b.nodes.size()){
            P w=b.nodes[i+1].p-c.p;
            float cos=std::clamp(u.dot(w)/(u.len()*w.len()),-1.f,1.f);
            if(cos<=-.999f||v.turnRadius*std::sqrt((1-cos)/(1+cos))>.5f*std::min(u.len(),w.len()))return false;
        }
        int steps=int(std::ceil(u.len()));
        for(int j=0;j<=steps;j++){
            float t=float(j)/steps;
            if(clearance(a.p+u*t,v.beam+1)-std::lerp(a.y,c.y,t)<v.height+.5f)return false;
        }
    }
    return true;
}
enum Mask:unsigned {Road=1,Apron=2,Driveway=4,Walk=8,Building=16,Tunnel=32};
struct World {
    float water_level=0;
    std::vector<Body> bodies;
    explicit World(const J& j):water_level(j.at("water_level")){
        if(j.at("version")!=1||!j.at("bodies").is_array())throw std::invalid_argument("water format");
        for(auto& row:j.at("bodies")){
            auto b=parse(row);
            for(auto& old:bodies)if(old.id==b.id)throw std::invalid_argument("duplicate water id");
            bodies.push_back(b);
        }
    }
    // mask(xz, query elevation, surface elevation) tests local dry volumes.
    template<class MaskAt>
    Sample GetWaterSurfaceAt(float x,float y,float z,float ground,MaskAt mask)const{
        P p{x,z};Sample s;
        if(ground<water_level&&!mask(p,y,water_level))s={water_level,water_level-ground,0,{},"ocean_coastal"};
        for(auto& b:bodies){
            auto a=shape(b,p);
            if(a.inset<0||a.surface<=ground||(s.depth&&s.surface>a.surface)||(!b.overrideDry&&mask(p,y,a.surface)))continue;
            a.depth=std::min(a.depth,a.surface-ground);s=a;
        }
        return s;
    }
};
struct Plant {float x,y,z,yaw,tilt,scale;unsigned stroke_id;};
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE(Plant,x,y,z,yaw,tilt,scale,stroke_id)
using Forest=std::map<std::string,std::map<std::string,std::vector<Plant>>>;
inline J encode(const Forest& f){return J{{"version",1},{"chunk_m",64},{"chunks",f}};}
inline Forest decode(const J& j){
    if(j.at("version")!=1||j.at("chunk_m")!=64)throw std::invalid_argument("foliage format");
    return j.at("chunks").get<Forest>();
}
inline const std::map<std::string,std::vector<std::string>> biomes{
    {"glades_marsh",{"cypress","sawgrass","reeds","mangrove"}},
    {"coastal_isla",{"palm","sea_oats","mangrove","low_scrub"}},
    {"city_suburb",{"palm","oak","low_scrub"}},
    {"observatory_hill",{"pine","oak","low_scrub"}}};
inline const char* collision(const std::string& s){
    return s=="sawgrass"||s=="reeds"||s=="sea_oats"||s=="low_scrub"?"non_colliding":"trunk_solid";
}
template<class Ground,class Exclude,class Water>
Forest scatter(std::string biome,unsigned stroke,P center,float radius,int count,bool hug,Ground ground,Exclude exclude,Water water){
    Forest f;std::mt19937 rng(stroke);auto& list=biomes.at(biome);
    auto rand01=[&]{return float(rng()>>8)/16777216.f;};
    for(int i=0;i<count;i++){
        float a=rand01()*6.2831853f,r=radius*std::sqrt(rand01());
        P p=center+P{std::cos(a),std::sin(a)}*r;
        auto& s=list[rng()%list.size()];
        if(exclude(p))continue;
        auto w=water(p);
        bool wetland=s=="mangrove"||s=="reeds"||s=="cypress";
        if(w.channel||w.depth>.4f||(w.depth>0&&!wetland)||(hug&&(!wetland||w.depth<=0)))continue;
        auto key=std::to_string(int(std::floor(p.x/64)))+","+std::to_string(int(std::floor(p.z/64)));
        f[key][s].push_back({p.x,ground(p),p.z,rand01()*6.2831853f,(rand01()-.5f)*.16f,.8f+.5f*rand01(),stroke});
    }
    return f;
}
inline void stroke(Forest& f,const Forest& delta,bool redo){
    for(auto& [k,group]:delta)for(auto& [s,items]:group){
        if(items.empty())continue;
        auto& dest=f[k][s];
        std::erase_if(dest,[&](auto& p){return p.stroke_id==items.front().stroke_id;});
        if(redo)dest.insert(dest.end(),items.begin(),items.end());
        if(dest.empty())f[k].erase(s);
        if(f[k].empty())f.erase(k);
    }
}
struct Cell {int index;uint16_t before,after;std::array<uint8_t,3> oldRGB,rgb;};
struct Patch {
    int x0=4096,z0=4096,x1=-1,z1=-1;
    std::vector<Cell> cells;
    template<class Doc,class Height>
    void apply(Doc& d,Forest& f,bool redo,Height height)const{
        for(auto& c:cells){
            d.height.at(c.index)=redo?c.after:c.before;
            auto rgb=redo?c.rgb:c.oldRGB;
            std::copy(rgb.begin(),rgb.end(),d.rgba.begin()+4*c.index);
        }
        for(auto& [k,g]:f)for(auto& [s,items]:g)for(auto& p:items)
            if(p.x>=4*x0-2052&&p.x<=4*x1-2044&&p.z>=4*z0-2052&&p.z<=4*z1-2044)p.y=height(P{p.x,p.z});
    }
};
template<class Doc,class MaskAt>
Patch carve(const Doc& d,const Body& b,MaskAt mask){
    Patch delta;
    float minX=1e9f,minZ=minX,maxX=-minX,maxZ=-minX;
    for(auto& n:b.nodes){
        float r=n.width*.5f+4;
        minX=std::min(minX,n.p.x-r);maxX=std::max(maxX,n.p.x+r);
        minZ=std::min(minZ,n.p.z-r);maxZ=std::max(maxZ,n.p.z+r);
    }
    for(int z=std::max(0,int((minZ+2048)/4));z<d.side&&4*z-2048<=maxZ;z++)
    for(int x=std::max(0,int((minX+2048)/4));x<d.side&&4*x-2048<=maxX;x++){
        int i=z*d.side+x;P p{4.f*x-2048,4.f*z-2048};
        auto a=shape(b,p);float h=(int(d.height.at(i))-32768)*.01f;
        if(a.inset< -4||(!b.overrideDry&&mask(p,h,a.surface)))continue;
        float bed=a.surface-a.depth*std::clamp(a.inset/4.f,0.f,1.f);
        float y=std::min(h,std::lerp(bed,h,std::clamp(-a.inset/4.f,0.f,1.f)));
        Cell c{i,d.height[i],uint16_t(std::clamp(std::lround(y*100)+32768,0l,65535l)),{},{}};
        std::copy_n(d.rgba.begin()+4*i,3,c.oldRGB.begin());
        c.rgb=a.inset>0?std::array<uint8_t,3>{0,0,255}:b.preset=="ocean_coastal"?std::array<uint8_t,3>{0,255,0}:std::array<uint8_t,3>{255,0,0};
        if(c.before==c.after&&c.rgb==c.oldRGB)continue;
        delta.cells.push_back(c);delta.x0=std::min(delta.x0,x);delta.x1=std::max(delta.x1,x);
        delta.z0=std::min(delta.z0,z);delta.z1=std::max(delta.z1,z);
    }
    return delta;
}
}
