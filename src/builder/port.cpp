#include "builder/port.h"
#include "world/worldgen.h"
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <stdexcept>
namespace builder {
static V3 xyz(vec3 p){return {p.x,p.y,p.z};}
static vec3 v(V3 p){return {p[0],p[1],p[2]};}
static Id id(const char* prefix,size_t i){return prefix+std::to_string(i);}
static std::string kind(const Landmark& l){
    using L=LandmarkType;
    if(l.type==L::Safehouse)return "safehouse";
    if(l.type==L::Garage)return l.garage==4?"garage":l.garage==3?"chop":"mod";
    if(l.name.rfind("Fence - ",0)==0)return "fence";
    if(l.type==L::Airstrip)return "airfield";
    if(l.type==L::Docks)return "dock";
    if(l.type==L::Bank)return "bank";
    return l.enterable?"store":"landmark";
}
// Recover lot envelopes from lawns still paired with a house shell in the same chunk.
static void lot(Document& d,const ChunkData::Lawn& lawn,const CollisionBox& b){
    vec2 lo=lawn.mn,hi=lawn.mx,c(b.center.x,b.center.z),h(b.half.x,b.half.z);
    vec2 a=c-h,z=c+h;
    if(a.x<lo.x||a.y<lo.y||z.x>hi.x||z.y>hi.y)return;
    Rect r{lo.x,lo.y,hi.x,hi.y};
    float gap[]={a.x-lo.x,a.y-lo.y,hi.x-z.x,hi.y-z.y};
    int i=int(std::min_element(gap,gap+4)-gap);
    Rect front=r,back=r;int axis=i%2;
    (i<2?front:back)[axis+2]=a[axis];
    (i<2?back:front)[axis]=z[axis];
    d.parcels.push_back({id("lot",d.parcels.size()),r,front,back});
}
Document snapshot(const WorldData& w,uint32_t seed){
    Document d;d.seed=seed;d.side=HM_N;
    for(int i=0;i<=int(District::Rock);++i)d.districts.push_back({id("d",i),districtName(District(i)),i});
    for(size_t i=0;i<w.nodes.size();++i){
        auto& n=w.nodes[i];d.nodes.push_back({id("n",i),{n.pos.x,n.y,n.pos.y},n.control});
    }
    for(auto& e:w.edges){
        auto a=v(d.nodes.at(e.a).position),b=v(d.nodes.at(e.b).position);
        int tier=e.tier?int(e.tier):e.type==RoadType::Highway?1:e.type==RoadType::Avenue?2:4;
        d.roads.push_back({id("r",d.roads.size()),id("n",e.a),id("n",e.b),xyz(a+(b-a)/3.f),xyz(b+(a-b)/3.f),tier,int(e.type),e.width,e.bridge,e.tunnel});
    }
    for(auto& l:w.landmarks){
        auto k=kind(l);
        d.pois.push_back({id("poi",d.pois.size()),k,l.name,xyz(l.pos),l.garage,
            k=="bank"||!l.shop.empty()||!l.pay.empty()||(k!="fence"&&(l.type==LandmarkType::Store||l.type==LandmarkType::Sneakers||l.type==LandmarkType::Electronics)),{}});
    }
    for(auto& row:w.chunks)for(auto& chunk:row){
        for(auto& b:chunk.boxes){
            if(b.post||b.half.x<2||b.half.z<2||b.half.y<1.4f)continue;
            d.objects.push_back({id("shell",d.objects.size()),"port.structure",xyz(b.center),xyz(glm::degrees(glm::eulerAngles(b.rot))),xyz(b.half*2.f),true});
        }
        for(auto& lawn:chunk.lawns)for(auto& box:chunk.boxes){
            if(box.half.x<3 || box.half.z<3 || std::abs(box.center.y-box.half.y-lawn.y)>.08f)continue;
            size_t count=d.parcels.size();lot(d,lawn,box);if(count!=d.parcels.size())break;
        }
    }
    d.height.reserve(w.height.size());d.rgba.reserve(w.height.size()*4);
    for(size_t i=0;i<w.height.size();i++){
        float h=w.height[i];uint8_t k=w.district.at(i);
        d.height.push_back(uint16_t(std::clamp(std::lround(h*100)+32768,0L,65535L)));
        bool beach=k==int(District::Beach)&&h>0;
        d.rgba.push_back(h>0&&!beach?255:0);d.rgba.push_back(beach?255:0);
        d.rgba.push_back(h<=0?255:0);d.rgba.push_back(k);
    }
    return d;
}
static void place(WorldData& w,const Object& o,const Prefab& p){
    vec3 pos=v(o.position),scale=v(o.scale);
    quat q(glm::radians(v(o.rotation)));
    auto& chunk=w.chunkAt(pos.x,pos.z);
    vec3 half=(v(p.max)-v(p.min))*scale*.5f;
    vec3 center=pos+q*((v(p.max)+v(p.min))*scale*.5f);
    auto box=[&](vec3 offset,vec3 h,vec3 color){
        chunk.main.addOrientedBox(center+q*offset,h,glm::mat3_cast(q),color,MatParams());
    };
    bool shop=p.recipe=="workshop";
    if(!p.mesh.empty()){
        for(auto& f:p.faces){
            auto at=[&](int i){return pos+q*(scale*v(p.vertices[f[i]]));};
            auto a=at(0),b=at(1),c=at(2),normal=glm::cross(b-a,c-a);
            if(glm::length(normal)<1e-7f)continue;
            auto first=uint32_t(chunk.main.verts.size());
            for(auto point:{a,b,c})chunk.main.vertex(point,glm::normalize(normal),rgb(f[3]),vec2(0),MatParams());
            chunk.main.tri(first,first+1,first+2);
        }
    } else box(vec3(0),half,shop?vec3(.74,.69,.57):vec3(.58,.37,.2));
    if(shop){
        box(vec3(0,half.y,0),half*vec3(1.04,.055,1.04),vec3(.26,.32,.38));
        box(vec3(0,-.2f*half.y,half.z),half*vec3(.44,.8,.01),vec3(.31,.37,.41));
    }
    if(p.collision=="box"){
        chunk.boxes.push_back({center,half,q});
        std::erase_if(w.parking,[&](auto& stall){
            vec3 a=glm::abs(glm::conjugate(q)*(stall.pos-center));
            return a.x<half.x+2.6f && a.z<half.z+2.6f && a.y<half.y+2;
        });
    }
}
void applyLayout(WorldData& w,const Document& d,const Catalog& c,bool beforeUpload){
    validate(d,c);
    if(d.side!=HM_N||d.nodes.size()!=w.nodes.size()||d.roads.size()!=w.edges.size()||d.pois.size()<w.landmarks.size())
        throw std::runtime_error("Layout differs from generator. Export to a new folder.");
    for(size_t i=0;i<w.nodes.size();i++){
        auto& n=w.nodes[i];auto& a=d.nodes[i];
        if(a.id!=id("n",i)||glm::distance(v(a.position),vec3(n.pos.x,n.y,n.pos.y))>.05f)
            throw std::runtime_error("Road geometry requires rebake");
    }
    for(size_t i=0;i<w.edges.size();++i){
        auto& e=w.edges[i];auto& r=d.roads[i];
        if(r.a!=id("n",e.a)||r.b!=id("n",e.b)||r.width!=e.width||r.bridge!=e.bridge||r.tunnel!=e.tunnel)
            throw std::runtime_error("Road mismatch at "+r.id);
    }
    for(size_t i=0;i<w.landmarks.size();++i){
        auto& p=d.pois[i];auto& l=w.landmarks[i];
        if(p.id!=id("poi",i)||p.kind!=kind(l)||glm::distance(v(p.position),l.pos)>.1f)
            throw std::runtime_error("Incompatible landmark "+p.id);
    }
    for(size_t i=w.landmarks.size();i<d.pois.size();++i){
        auto& p=d.pois[i];
        if(p.kind!="fence" || p.name.rfind("Fence - ",0)!=0)
            throw std::runtime_error("Expected a named street fence: "+p.id);
    }
    for(size_t i=3;i<d.rgba.size();i+=4)if(d.rgba[i]>int(District::Rock))throw std::runtime_error("Unsupported district index");
    for(auto& o:d.objects)if(!o.baked){
        auto& p=c.at(o.prefab);
        if(!beforeUpload || (p.mesh.empty()&&p.recipe!="crate"&&p.recipe!="workshop"))
            throw std::runtime_error("Placement needs pre-upload recipe support for "+o.prefab);
    }
    for(size_t i=0;i<d.nodes.size();++i)w.nodes[i].control=uint8_t(d.nodes[i].control);
    for(size_t i=0;i<d.roads.size();++i)w.edges[i].tier=uint8_t(d.roads[i].tier);
    for(size_t i=0;i<w.landmarks.size();++i)w.landmarks[i].name=d.pois[i].name;
    for(size_t i=w.landmarks.size();i<d.pois.size();++i){
        auto& p=d.pois[i];
        Landmark l{};l.type=LandmarkType::Bar;l.enterable=true;l.name=p.name;
        l.pos=l.counter=v(p.position);l.floorY=l.pos.y;l.clerk=l.pos+vec3(1,0,0);
        l.inMn=l.inMx=vec2(l.pos.x,l.pos.z);l.color=vec3(.95f,.66f,.2f);
        w.landmarks.push_back(l);
    }
    for(size_t i=0;i<w.district.size();++i)w.district[i]=d.rgba[4*i+3];
    for(auto& o:d.objects)if(!o.baked)place(w,o,c.at(o.prefab));
}
static thread_local WorldData* prepared=nullptr;
static void open(WorldData& w,uint32_t seed,bool early){
#ifndef __ANDROID__
    try{
        const char* base=std::getenv("BK_MAP");
        Path root=base?Path(base):Path("maps/port_solace");
        Catalog c;
        if(std::filesystem::exists("assets/prefabs"))c=catalog("assets/prefabs");
        c.try_emplace("port.structure",Prefab{"port.structure","Survey","baked","","existing",{-.5f,-.5f,-.5f},{.5f,.5f,.5f},false});
        if(!std::filesystem::exists(root)){
            if(base)throw std::runtime_error("BK_MAP does not exist");
            save(root,snapshot(w,seed),c);
            LOGI("Exported Port Solace");return;
        }
        auto d=load(root,c);
        if(d.seed!=seed)throw std::runtime_error("Incorrect map seed");
        applyLayout(w,d,c,early);
        LOGI("Loaded %s",d.name.c_str());
    }catch(const std::exception& e){LOGI("Map fallback: %s",e.what());}
#endif
}
void prepare(WorldData& w,uint32_t seed){open(w,seed,true);prepared=&w;}
void afterInit(WorldData& w,uint32_t seed){if(prepared!=&w)open(w,seed,false);prepared=nullptr;}
}
