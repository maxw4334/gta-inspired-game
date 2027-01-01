#include "builder/planning.h"
#include "streets.h"
#include "builder/district_json.h"
#include <nlohmann/json.hpp>
#include <fstream>
#include <set>
#include <cmath>
#include <algorithm>
#include <memory>
#define STB_IMAGE_WRITE_STATIC
#define STB_IMAGE_WRITE_IMPLEMENTATION
#include <stb_image_write.h>
#define STB_IMAGE_STATIC
#define STBI_ONLY_PNG
#define STB_IMAGE_IMPLEMENTATION
#include <stb_image.h>

namespace builder {
using J=nlohmann::json;
namespace fs=std::filesystem;
void to_json(J& j,const Node& n){
    j=J{{"id",n.id},{"position",n.position},{"control",n.control}};
    if(!n.junction.empty()){j["junction"]=n.junction;j["radius"]=n.radius;}
}
void from_json(const J& j,Node& n){
    j.at("id").get_to(n.id);
    j.at("position").get_to(n.position);
    j.at("control").get_to(n.control);
    n.junction=j.value("junction",std::string{});
    n.radius=j.value("radius",16.f);
}
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE(Transform,position,rotation)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE(Overlay,deleted,transforms)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE(Entrance,segment,t)
void to_json(J& j,const PolygonArea& a){
    j=J{{"id",a.id},{"kind",a.kind},{"entrance",a.entrance},{"boundary",a.boundary},{"surface",a.surface}};
}
void from_json(const J& j,PolygonArea& a){
    j.at("id").get_to(a.id);j.at("kind").get_to(a.kind);
    j.at("entrance").get_to(a.entrance);j.at("boundary").get_to(a.boundary);a.surface=j.value("surface","");
}
void to_json(J& j,const Road& r){
    j=J{{"id",r.id},{"a",r.a},{"b",r.b},{"c1",r.c1},{"c2",r.c2},{"tier",r.tier},{"surface",r.surface},{"width",r.width},{"bridge",r.bridge},{"tunnel",r.tunnel}};
    j["street_id"]=r.street_id;
    if(r.toll>=0)j["plaza"]=J{{"fee",r.toll},{"gate",r.gate},{"divider_offset",r.divider}};
    if(!r.kind.empty())j["kind"]=r.kind;
}
void from_json(const J& j,Road& r){
    r.street_id=j.value("street_id","");
    j.at("id").get_to(r.id);
    j.at("a").get_to(r.a);
    j.at("b").get_to(r.b);
    j.at("c1").get_to(r.c1);
    j.at("c2").get_to(r.c2);
    j.at("tier").get_to(r.tier);
    j.at("surface").get_to(r.surface);
    j.at("width").get_to(r.width);
    j.at("bridge").get_to(r.bridge);
    j.at("tunnel").get_to(r.tunnel);
    r.kind=j.value("kind",Id{});
    if(j.contains("plaza")){
        auto& t=j.at("plaza");r.toll=t.value("fee",0);r.gate=t.value("gate",false);r.divider=t.value("divider_offset",4.6f);
    }
}

NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE(Parcel,id,bounds,frontYard,backYard)
void to_json(J& j,const Object& o){
    j={{"id",o.id},{"prefab",o.prefab},{"position",o.position},{"rotation",o.rotation},{"scale",o.scale},{"baked",o.baked},{"tag",o.tag}};
    writeFeatures(j,o.features);
}
void from_json(const J& j,Object& o){
    o={}; j.at("id").get_to(o.id); j.at("prefab").get_to(o.prefab);
    o.position=j.value("position",o.position);o.rotation=j.value("rotation",o.rotation);
    o.scale=j.value("scale",o.scale);o.baked=j.value("baked",false);o.tag=j.value("tag",o.tag);
    o.features=readFeatures(j);
}
void to_json(J& j,const Poi& p){
    j={{"id",p.id},{"kind",p.kind},{"name",p.name},{"position",p.position},{"subtype",p.subtype},{"robbable",p.robbable},{"missions",p.missions}};
    writeFeatures(j,p.features);
}
void from_json(const J& j,Poi& p){
    j.at("id").get_to(p.id); j.at("kind").get_to(p.kind);j.at("name").get_to(p.name);
    j.at("position").get_to(p.position);j.at("subtype").get_to(p.subtype);
    j.at("robbable").get_to(p.robbable);j.at("missions").get_to(p.missions);
    p.features=readFeatures(j);
}
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE(Prefab,id,category,recipe,mesh,collision,min,max,placeable)
static void require(bool ok,const std::string& why){if(!ok) throw std::runtime_error(why);}
static J read(const Path& p){
    require(fs::file_size(p)<=64000000,"Oversized "+p.string());
    std::ifstream f(p); return J::parse(f);
}
Catalog catalog(const Path& root){
    Catalog c;
    for(auto& entry:fs::directory_iterator(root)) if(entry.path().extension()==".json"){
        auto list=read(entry.path()).get<std::vector<Prefab>>();
        for(auto& p:list){
            require(!p.id.empty() && !c.count(p.id),"Duplicate prefab "+p.id);
            require(p.mesh.empty()!=p.recipe.empty(),"Expected recipe or mesh");
            require(p.collision=="existing"||p.collision=="box"||p.collision=="none","Invalid collision");
            if(!p.mesh.empty()){
                Path file(p.mesh);
                require(file==file.filename()&&file.extension()==".bmesh"&&!fs::is_symlink(root/file),"Invalid mesh path");
                auto mesh=read(root/file);
                mesh.at("vertices").get_to(p.vertices);
                mesh.at("faces").get_to(p.faces);
                require(!p.faces.empty() && p.faces.size()<=100000,"Bad triangle count");
                for(auto& v:p.vertices)for(int i=0;i<3;i++)require(v[i]>=p.min[i]&&v[i]<=p.max[i],"Mesh outside declared bounds");
                for(auto& f:p.faces){
                    for(int i=0;i<3;i++)require(f[i]<p.vertices.size(),"Invalid vertex index");
                    require(f[3]<=0xffffff,"Invalid triangle color");
                }
            }
            c.emplace(p.id,p);
            for(int i=0;i<3;++i) require(p.min[i]<p.max[i],"Invalid bounds "+p.id);
        }
    }
    return c;
}
void validate(const Document& d,const Catalog& c){
    require(d.side>0 && d.side<=4096 && d.height.size()==size_t(d.side)*d.side && d.rgba.size()==4*d.height.size(),"Invalid terrain dimensions");
    std::set<Id> ids,nodes;
    auto add=[&](const Id& id){require(!id.empty() && ids.insert(id).second,"Bad or duplicate id "+id);};
    auto point=[](const V3& v){for(float f:v)require(std::isfinite(f)&&std::abs(f)<100000,"Invalid coordinate");};
    for(auto& n:d.nodes){add(n.id);point(n.position);nodes.insert(n.id);require(n.control>=0&&n.control<=3,"Bad junction");}
    for(auto& a:d.polygon_areas){add(a.id);planning::check(d,a);}
    for(auto& r:d.roads){
        if(r.toll>=0&&(r.kind!="highway"||r.toll>100||!(r.divider>=4&&r.divider<=5)))throw std::invalid_argument("Bad toll");
        if(!r.kind.empty())coupling::profile(r.kind);
        add(r.id);point(r.c1);point(r.c2);
        require(nodes.count(r.a)&&nodes.count(r.b)&&r.a!=r.b&&r.tier>=1&&r.tier<=4&&r.surface>=0&&r.surface<=3&&r.width>0&&r.width<200,"Invalid road "+r.id);
    }
    for(auto& n:d.nodes){
        require(n.junction.empty()||n.junction=="Roundabout","Unknown junction");
        if(!n.junction.empty())ring(d,n);
    }
    std::array<bool,256> seen{};
    for(auto& a:d.districts){checkDistrict(a);add(a.id);require(a.index>=0 && a.index<256 && !seen[a.index],"Invalid district");seen[a.index]=true;}
    for(size_t i=3;i<d.rgba.size();i+=4) if(!seen[d.rgba[i]]) throw std::runtime_error("Unknown district in splatmap");
    for(auto& a:d.parcels){
        add(a.id);
        auto b=a.bounds;
        for(auto r:{b,a.frontYard,a.backYard}) for(int i=0;i<2;i++)
            require(b[i]<=r[i]&&r[i]<=r[i+2]&&r[i+2]<=b[i+2],"Invalid yard "+a.id);
    }
    std::set<Id> baked;
    for(auto& o:d.objects){
        if(o.baked)baked.insert(o.id);
        checkFeatures(o.features);add(o.id);point(o.position);point(o.rotation);point(o.scale);
        require(c.count(o.prefab)&&(o.baked||c.at(o.prefab).placeable),"Unknown or unavailable prefab "+o.prefab);
        for(float s:o.scale) require(s>0 && (o.baked||s<=100),"Invalid scale");
    }
    for(auto& id:d.overlay.deleted)require(baked.count(id),"Missing deleted object "+id);
    for(auto& [id,t]:d.overlay.transforms){
        require(baked.count(id)&&!d.overlay.deleted.count(id),"Invalid override "+id);
        point(t.position);point(t.rotation);
    }
    for(auto& p:d.pois){checkFeatures(p.features);add(p.id);point(p.position);require(!p.kind.empty()&&!p.name.empty(),"Invalid POI "+p.id);}
}
Document load(const Path& p,const Catalog& c){
    Document d;
    auto m=read(p/"manifest.json");
    require(m.at("version")==1,"Unsupported map version");
    m.at("name").get_to(d.name);m.at("seed").get_to(d.seed);m.at("side").get_to(d.side);
    require(d.side>0&&d.side<=4096,"Invalid map size");
    auto roads=read(p/"roads.json");
    if(roads.contains("psia"))d.psia=roads.at("psia").dump();
    roads.at("nodes").get_to(d.nodes);roads.at("edges").get_to(d.roads);
    read(p/"districts.json").get_to(d.districts);
    auto objects=read(p/"objects.json");
    if(objects.is_array())objects.get_to(d.objects);
    else {
        if(objects.contains("polygon_areas"))objects.at("polygon_areas").get_to(d.polygon_areas);
        objects.at("objects").get_to(d.objects);
        objects.at("deleted_procedural_ids").get_to(d.overlay.deleted);
        objects.at("procedural_overrides").get_to(d.overlay.transforms);
    }
    read(p/"pois.json").get_to(d.pois);
    read(p/"parcels.json").get_to(d.parcels);
    size_t n=size_t(d.side)*d.side;
    auto raw=p/"terrain.r16";
    require(fs::file_size(raw)==2*n,"Wrong terrain size");
    std::ifstream in(raw,std::ios::binary);
    d.height.resize(n);
    for(auto& h:d.height){int lo=in.get(),hi=in.get(); require(hi>=0,"Short terrain"); h=uint16_t(lo+256*hi);}
    auto png=p/"splatmap.png";
    require(fs::file_size(png)<80000000,"Oversized splatmap");
    std::ifstream stream(png,std::ios::binary);
    std::vector<unsigned char> buf(std::istreambuf_iterator<char>{stream},{});
    int w,h,ch;
    require(stbi_info_from_memory(buf.data(),int(buf.size()),&w,&h,&ch)&&w==d.side&&h==w&&ch==4,"Bad splatmap dimensions or channels");
    std::unique_ptr<unsigned char,decltype(&stbi_image_free)> image(stbi_load_from_memory(buf.data(),int(buf.size()),&w,&h,&ch,4),stbi_image_free);
    require(bool(image),"Invalid PNG");d.rgba.assign(image.get(),image.get()+4*n);
    validate(d,c);
    if(roads.contains("streets")){
        for(auto& row:roads.at("streets")){
            auto s=row.get<Street>();
            require(!s.id.empty()&&!s.display_name.empty()&&d.streets.emplace(s.id,s).second,"Invalid street "+s.id);
        }
        for(auto& r:d.roads)streetFor(d,r);
    }
    repairStreets(d);
    return d;
}
static std::ofstream output(const Path& file){
    std::ofstream f; f.exceptions(std::ios::badbit|std::ios::failbit); f.open(file,std::ios::binary);return f;
}
static void rows(std::ostream& f,const auto& v){
    f<<"[\n";bool comma=false;
    for(auto& r:v){if(comma) f<<",\n";f<<"  "<<J(r).dump();comma=true;}
    f<<"\n]\n";
}
void save(const Path& root,const Document& source,const Catalog& c){
    validate(source,c);
    Document d=source;repairStreets(d);
    Path p=root; p+=".writing";
    Path backup=root;backup+=".previous";
    fs::create_directories(root.parent_path().empty()?Path("."):root.parent_path());
    require(!fs::exists(backup)&&fs::create_directory(p),"Unfinished save or concurrent writer");
    try {
        if(fs::exists(root)){
            require(fs::exists(root/"manifest.json"),"Refusing to replace an unrelated folder");
            for(auto& entry:fs::directory_iterator(root)){
                require(!entry.is_symlink(),"Symlink in map folder");
                fs::copy(entry.path(),p/entry.path().filename(),fs::copy_options::recursive|fs::copy_options::skip_symlinks);
            }
        }
        auto file=[&](const char* name,const auto& v){auto f=output(p/name);rows(f,v);f.close();};
        file("districts.json",d.districts);file("parcels.json",d.parcels);
        {
            auto f=output(p/"objects.json");
            f<<J{{"polygon_areas",d.polygon_areas},{"objects",d.objects},{"deleted_procedural_ids",d.overlay.deleted},
                 {"procedural_overrides",d.overlay.transforms}}.dump();
            f.close();
        }
        file("pois.json",d.pois);
        auto r=output(p/"roads.json");r<<"{\"nodes\":";rows(r,d.nodes);r<<",\"edges\":";rows(r,d.roads);
        std::vector<Street> names;
        for(auto& [id,name]:d.streets)names.push_back(name);
        r<<",\"streets\":";rows(r,names);
        if(!d.psia.empty())r<<",\"psia\":"<<d.psia;r<<"}\n";r.close();
        auto raw=output(p/"terrain.r16");
        for(auto h:d.height){raw.put(char(h&255));raw.put(char(h>>8));}raw.close();
        auto png=output(p/"splatmap.png");
        auto write=[](void* out,void* data,int size){static_cast<std::ostream*>(out)->write(static_cast<char*>(data),size);};
        require(stbi_write_png_to_func(write,static_cast<std::ostream*>(&png),d.side,d.side,4,d.rgba.data(),4*d.side),"PNG write failed");png.close();
        auto m=output(p/"manifest.json");
        m<<J{{"version",1},{"name",d.name},{"seed",d.seed},{"side",d.side},{"stepMeters",4},{"originXZ",{-2048,-2048}}}.dump(2)<<"\n";m.close();
        if(fs::exists(root))fs::rename(root,backup);
        try{fs::rename(p,root);}catch(...){if(fs::exists(backup))fs::rename(backup,root);throw;}
    }catch(...){fs::remove_all(p);throw;}
    std::error_code ec;fs::remove_all(backup,ec);
}
static auto& list(Document& d,const auto& item){
    using T=std::decay_t<decltype(item)>;
    if constexpr(std::is_same_v<T,Node>)return d.nodes;
    else if constexpr(std::is_same_v<T,PolygonArea>)return d.polygon_areas;
    else if constexpr(std::is_same_v<T,Road>)return d.roads;
    else if constexpr(std::is_same_v<T,DistrictRow>)return d.districts;
    else if constexpr(std::is_same_v<T,Parcel>)return d.parcels;
    else if constexpr(std::is_same_v<T,Object>)return d.objects;
    else return d.pois;
}
bool History::run(const Change& c){
    if(!c.before&&!c.after)return false;
    Document next=doc;
    unsigned dirty=Visual|Gameplay;
    bool ok=std::visit([&](auto& item){
        using T=std::decay_t<decltype(item)>;
        if constexpr(std::is_same_v<T,Network>){
            if(!c.before||!c.after)return false;
            auto old=std::get_if<Network>(&*c.before);
            if(!old||old->nodes!=doc.nodes||old->roads!=doc.roads)return false;
            next.nodes=item.nodes;next.roads=item.roads;
            if(item.names)next.streets=*item.names;
            dirty|=Collision|Parking|Navigation|Traffic;
            return true;
        }else if constexpr(std::is_same_v<T,Overlay>){
            if(!c.before||!c.after||!std::holds_alternative<Overlay>(*c.before)
               ||J(doc.overlay)!=J(std::get<Overlay>(*c.before)))return false;
            next.overlay=item;
            dirty|=Collision|Parking|Navigation|Traffic;
            return true;
        }else{
        auto& v=list(next,item);
        auto it=std::find_if(v.begin(),v.end(),[&](auto& a){return a.id==item.id;});
        if(c.before && (it==v.end()||!std::holds_alternative<T>(*c.before)||J(*it)!=J(std::get<T>(*c.before))))return false;
        if(!c.before && it!=v.end())return false;
        if constexpr(!std::is_same_v<T,Poi>)dirty|=Collision|Parking|Navigation|Traffic;
        if(c.after){if(it==v.end())v.insert(v.begin()+std::min(c.index,v.size()),item);else *it=item;}
        else v.erase(it);
        return true;
        }
    },c.after?*c.after:*c.before);
    if(!ok)return false;
    try{
        validate(next,assets);
        auto& change=c.after?*c.after:*c.before;
        if(std::holds_alternative<Road>(change)||std::holds_alternative<Network>(change)||std::holds_alternative<Node>(change)){
            auto net=std::get_if<Network>(&change);
            if(!net||!net->names)repairStreets(next,&doc);
            else if(!next.streets.empty())repairStreets(next);
        }
    }catch(const std::invalid_argument&){return false;}
    std::shared_ptr<const planning::Bake> plan;
    auto& rec=c.after?*c.after:*c.before;
    if(std::holds_alternative<Road>(rec)||std::holds_alternative<Node>(rec)||
       std::holds_alternative<Network>(rec)||std::holds_alternative<PolygonArea>(rec)){
        try{plan=std::make_shared<planning::Bake>(planning::bake(next,&doc));}
        catch(const std::invalid_argument&){return false;}
    }
    if(apply&&!apply(next,{dirty,c,plan}))return false;
    doc=std::move(next);return true;
}
bool History::edit(Change c){
    if(c.before&&!c.after)std::visit([&](auto& item){
        if constexpr(requires{item.id;}){
        auto& v=list(doc,item);
        c.index=std::find_if(v.begin(),v.end(),[&](auto& a){return a.id==item.id;})-v.begin();
        }
    },*c.before);
    if(!c.before&&!c.after)return false;
    auto& change=c.after?*c.after:*c.before;
    bool network=std::holds_alternative<Road>(change)||std::holds_alternative<Network>(change);
    Network before;
    if(network)before={doc.nodes,doc.roads,doc.streets};
    if(!run(c))return false;
    if(network)c={Record(std::move(before)),Record(Network{doc.nodes,doc.roads,doc.streets})};
    commands.resize(cursor);commands.push_back(std::move(c));++cursor;return true;
}
bool History::DeleteObject(const Id& id){
    for(auto& o:doc.objects)if(o.id==id){
        if(!o.baked)return edit({Record{o},{}});
        Overlay next=doc.overlay;
        if(!next.deleted.insert(id).second)return false;
        next.transforms.erase(id);
        return edit({Record{doc.overlay},Record{next}});
    }
    return false;
}
bool History::MoveObject(const Id& id,V3 position,V3 rotation){
    for(auto& o:doc.objects)if(o.id==id){
        if(!o.baked){
            Object moved=o;
            moved.position=position;moved.rotation=rotation;
            return edit({Record{o},Record{moved}});
        }
        if(doc.overlay.deleted.count(id))return false;
        Overlay next=doc.overlay;
        next.transforms[id]={position,rotation};
        return edit({Record{doc.overlay},Record{next}});
    }
    return false;
}
bool History::BulldozeRegion(Rect b,unsigned mask){
    Overlay next=doc.overlay;
    for(auto& original:doc.objects){
        if(!original.baked||!(category(original)&mask))continue;
        auto o=resolved(doc,original);
        if(!o)continue;
        auto p=o->position;
        if(p[0]>=b[0]&&p[0]<=b[2]&&p[2]>=b[1]&&p[2]<=b[3]){
            next.deleted.insert(o->id);
            next.transforms.erase(o->id);
        }
    }
    return next.deleted.size()!=doc.overlay.deleted.size()&&edit({Record{doc.overlay},Record{next}});
}
bool History::undo(){
    if(!cursor)return false;
    auto& c=commands[cursor-1];if(!run({c.after,c.before,c.index}))return false;
    --cursor;return true;
}
bool History::redo(){if(cursor==commands.size()||!run(commands[cursor]))return false;++cursor;return true;}
}

namespace builder {
namespace planning {
using C=coupling::Control;
static void configure(Road& r,const Id& kind){
    auto& p=coupling::profile(kind);
    r.kind=kind;r.width=p.width;
    r.surface=p.freeway()?2:kind=="dirt"?3:p.forward+p.reverse>=4?1:0;
    r.tier=p.freeway()?1:r.surface==1?2:p.mph>=35?3:4;
}
Bake bake(const Document& d,const Document* previous){
    Bake out;
    std::map<Id,V3> pos;
    std::map<Id,const Road*> old;
    std::map<Id,const Node*> oldNodes;
    std::set<Id> active;
    if(previous){
        for(auto& r:previous->roads)old[r.id]=&r;
        for(auto& n:previous->nodes)oldNodes[n.id]=&n;
    }
    for(auto& n:d.nodes){
        if(!n.junction.empty()||(previous&&(!oldNodes.count(n.id)||*oldNodes[n.id]!=n)))active.insert(n.id);
        pos[n.id]=n.position;
    }
    std::map<Id,std::vector<coupling::Arm>> arms;
    std::map<Id,std::array<float,65>> lengths;
    for(size_t i=0;i<d.roads.size();i++){
        auto& r=d.roads[i];
        if(!r.kind.empty()||(previous&&(!old.count(r.id)||*old.at(r.id)!=r))){
            active.insert(r.a);active.insert(r.b);
        }
        old.erase(r.id);
        auto& p=coupling::profile(!r.kind.empty()?r.kind:r.surface==3?"dirt":
            r.surface==2&&r.width>=12.4?"highway":r.surface==1&&r.width>=10.4?"avenue":"street");
        out.sections[r.id]={p.forward,p.reverse,0,0,{}};
        Curve c{pos.at(r.a),r.c1,r.c2,pos.at(r.b)};
        auto& l=lengths[r.id];
        P last=xz(c.a);
        for(int j=1;j<=64;j++){
            P pt=xz(c(j/64.f));l[j]=l[j-1]+glm::length(pt-last);last=pt;
        }
        arms[r.a].push_back({int(i),xz(c.b)-xz(c.a),l.back(),p.id,true,C::Free,false,r.width});
        arms[r.b].push_back({int(i),xz(c.c)-xz(c.d),l.back(),p.id,false,C::Free,false,r.width});
    }
    for(auto [id,r]:old){active.insert(r->a);active.insert(r->b);}
    // Include the other end of adjacent approaches for the combined trim budget.
    auto touched=active;
    for(auto& r:d.roads)if(touched.count(r.a)||touched.count(r.b)){
        active.insert(r.a);active.insert(r.b);
    }
    for(auto& n:d.nodes){
        if(!active.count(n.id))continue;
        auto& v=arms[n.id];if(v.size()<2)continue;
        auto trim=[&](const coupling::Arm& a,float back){
            auto& s=out.sections.at(d.roads[a.edge].id);
            (a.atA?s.start:s.end)=back;
        };
        if(n.junction=="Roundabout"){
            out.rings[n.id]=ring(d,n);
            for(auto& a:v)trim(a,n.radius);
            continue;
        }
        float widest=0;
        for(auto& a:v)widest=std::max(widest,a.width);
        for(auto& a:v)a.control=n.control==1?C::Light:n.control==3?C::Stop:
            n.control==2&&(a.width<widest||a.kind=="ramp")?C::Yield:C::Free;
        auto& plan=out.junctions[n.id]=coupling::build(xz(n.position),v);
        auto& props=out.roadside[n.id];
        for(auto& g:plan.gores){
            P base=(g[1]+g[2])*.5f,direction=base-g[0];
            float h=std::atan2(direction.y,direction.x);
            for(float t:{.3f,.5f,.7f})props.push_back({"yellow_barrel",g[1]+(g[2]-g[1])*t,h,true});
            for(auto side:{g[1],g[2]})for(float t:{.4f,.75f})
                props.push_back({"orange_delineator",g[0]+(side-g[0])*t,h,true});
        }
        for(auto& e:plan.ends){
            if(e.bar)out.whiteStopBars[n.id].push_back(e.stopBar);
            if(e.crossing)out.whiteCrosswalks[n.id].push_back(e.crosswalk);
            if(e.arm.kind=="ramp"&&e.arm.atA&&!plan.gores.empty()&&!e.outgoing.empty())
                props.push_back({"exit_gantry",e.outgoing.front()+e.arm.dir*9.f,std::atan2(e.arm.dir.y,e.arm.dir.x)});
            trim(e.arm,e.back);
            for(auto& f:plan.ends){
                if(&e==&f||f.outgoing.empty()||e.incoming.empty())continue;
                if(e.arm.kind=="ramp"&&f.arm.kind=="ramp"&&n.control==2)continue;
                bool merge=e.arm.kind=="highway"||f.arm.kind=="highway";
                if(merge&&glm::dot(e.arm.dir,f.arm.dir)>=0)continue;
                int ni=int(e.incoming.size()),no=int(f.outgoing.size());
                bool ramp=merge&&(e.arm.kind=="ramp"||f.arm.kind=="ramp");
                for(int k=0;k<(ramp?1:std::max(ni,no));k++)
                    out.turns[n.id].push_back({d.roads[e.arm.edge].id,d.roads[f.arm.edge].id,
                        ramp?ni-1:std::min(k,ni-1),ramp?no-1:std::min(k,no-1),e.arm.control});
            }
        }
    }
    for(auto& r:d.roads){
        auto& s=out.sections.at(r.id);auto& l=lengths.at(r.id);
        if((s.start+s.end>0||!r.kind.empty())&&l.back()<=s.start+s.end)
            throw std::invalid_argument("Setbacks overlap");
        if(r.toll>=0){
            if(l.back()*.5f<std::max(s.start,s.end)+10)throw std::invalid_argument("Short plaza");
            P delta=xz(pos.at(r.b))-xz(pos.at(r.a));
            if(glm::length(delta)<1)throw std::invalid_argument("Bad toll axis");
            P center=(xz(pos.at(r.a))+xz(pos.at(r.b)))*.5f;
            for(float sign:{1.f,-1.f}){
                P dir=delta*(sign/glm::length(delta)),right=coupling::normal(dir);
                float h=std::atan2(dir.y,dir.x);
                P booth=center+right*r.divider;
                out.roadside[r.id].push_back({"cash_booth",booth,h});
                out.roadside[r.id].push_back({"yellow_attenuator",booth-dir*4.f,h,true});
                out.tolls[r.id].push_back({center+right*2.8f,h,false,0,false});
                out.tolls[r.id].push_back({center+right*6.4f,h,true,r.toll,r.gate});
            }
        }
        if(r.kind!="parking4")continue;
        Curve c{pos.at(r.a),r.c1,r.c2,pos.at(r.b)};
        for(float m=s.start+4;m<l.back()-s.end-4;m+=3){
            int i=int(std::lower_bound(l.begin(),l.end(),m)-l.begin());
            float t=(i-1+(m-l[i-1])/(l[i]-l[i-1]))/64;
            P dir=xz(c(t+.001f))-xz(c(t-.001f));
            if(glm::length(dir)<.0001f)continue;
            P side=coupling::normal(dir)/glm::length(dir);
            for(float sign:{1.f,-1.f})s.stalls.push_back({"stall",xz(c(t))+side*(sign*9.25f),
                std::atan2(side.y*sign,side.x*sign)});
        }
    }
    for(auto& a:d.polygon_areas)out.lots[a.id]=generate(d,a);
    return out;
}
}
bool History::renameStreet(const Id& id,Id root,Id suffix,bool lock){
    if(!doc.streets.count(id)||root.find_first_not_of(" \t\r\n")==Id::npos)return false;
    Network before{doc.nodes,doc.roads,doc.streets},after=before;
    auto& s=after.names->at(id);
    s.root_name=root;s.suffix=suffix;s.is_user_locked=lock;
    s.display_name=suffix.empty()?root:root+" "+suffix;
    s.tts_clip_id.clear(); // custom text requires speech synthesis
    return edit({Record(std::move(before)),Record(std::move(after))});
}
bool History::ReplaceRoadSegment(const Id& id,const Id& kind){
    for(auto& r:doc.roads)if(r.id==id&&r.kind!=kind){
        Road next=r;next.toll=-1;next.gate=false;
        try{planning::configure(next,kind);}catch(const std::invalid_argument&){return false;}
        return edit({Record(r),Record(next)});
    }
    return false;
}
bool History::Stamp(const Path& path,const Id& type,const Id& prefix,V3 center,Id snap,float scale,float degrees){
    for(float v:center)if(!std::isfinite(v)||std::abs(v)>90000)return false;
    if(prefix.empty()||!(scale>=.6f&&scale<=3)||!std::isfinite(degrees))return false;
    auto table=read(path);if(!table.contains(type))return false;
    auto& spec=table.at(type);
    auto conflict=[&](auto& rows){
        return std::any_of(rows.begin(),rows.end(),[&](auto& row){return row.id.starts_with(prefix+".");});
    };
    if(conflict(doc.nodes)||conflict(doc.roads)||conflict(doc.objects)||conflict(doc.pois)||
       conflict(doc.polygon_areas)||conflict(doc.districts)||conflict(doc.parcels))return false;
    Network net{doc.nodes,doc.roads};
    auto find=[&](Id id)->Node*{for(auto& n:net.nodes)if(n.id==id)return &n;return nullptr;};
    bool circle=spec.contains("radius"),plaza=type=="causeway_toll";
    float angle=degrees*.01745329252f;
    auto rotate=[&](float x,float z){return V3{scale*(x*std::cos(angle)-z*std::sin(angle)),0,
        scale*(x*std::sin(angle)+z*std::cos(angle))};};
    if(!snap.empty()){
        auto n=find(snap);if(!n||!n->junction.empty())return false;
        center=n->position;
        if(!circle){
            auto delta=rotate(0,plaza?spec.at("length").get<float>()*.5f:spec.at("offset").get<float>()+spec.at("approach").get<float>());
            center[0]-=delta[0];center[2]-=delta[2];
        }
    }
    auto node=[&](Id name,float x,float z,float y=0,int control=0){
        V3 p=rotate(x,z);for(int i=0;i<3;i++)p[i]+=center[i];p[1]+=y;
        net.nodes.push_back({prefix+"."+name,p,control,{},16});return net.nodes.back().id;
    };
    auto road=[&](Id a,Id b,Id kind,bool raised=false){
        Road r{};r.a=a;r.b=b;r.id=prefix+"."+a+"-"+b;
        auto u=find(a)->position,v=find(b)->position;
        if(planning::preview(u,v).gradeWarning)throw std::invalid_argument("Grade");
        for(int i=0;i<3;i++){r.c1[i]=std::lerp(u[i],v[i],1.f/3);r.c2[i]=std::lerp(u[i],v[i],2.f/3);}
        r.bridge=raised;planning::configure(r,kind);net.roads.push_back(r);
    };
    try{
        if(plaza){
            float half=spec.at("length").get<float>()*.5f;
            auto a=node("north",0,-half);
            road(a,snap.empty()?node("south",0,half):snap,"highway");
            auto& r=net.roads.back();r.toll=spec.value("fee",0);r.gate=spec.value("gate",false);
            r.divider=spec.value("divider_offset",4.6f);
        }else if(circle){
            Id hub=snap.empty()?node("hub",0,0):snap;
            auto n=find(hub);n->junction="Roundabout";n->radius=scale*spec.at("radius").get<float>();n->control=2;
            std::vector<float> dirs;
            for(auto& r:doc.roads)if(r.a==hub||r.b==hub){
                auto p=planning::xz(r.a==hub?r.c1:r.c2)-planning::xz(center);
                dirs.push_back(std::remainder(std::atan2(p.y,p.x)-angle,6.2831853f));
            }
            float span=spec.at("arm");
            int target=dirs.empty()?4:3;
            while(int(dirs.size())<target){
                float theta=0,gap=0;
                std::sort(dirs.begin(),dirs.end());
                for(size_t i=0;i<dirs.size();i++){
                    float g=(i+1==dirs.size()?dirs[0]+6.2831853f:dirs[i+1])-dirs[i];
                    if(g>gap){gap=g;theta=dirs[i]+g*.5f;}
                }
                theta=std::remainder(theta,6.2831853f);
                road(hub,node("leg"+std::to_string(dirs.size()),span*std::cos(theta),span*std::sin(theta)),"street");
                dirs.push_back(theta);
            }
        }else{
            float x=spec.at("span"),z=spec.at("offset"),h=spec.at("deck"),a=spec.at("approach");
            if(h<5||x<=0||z<=0||a<=0)return false;
            auto w=node("west",-x,0,h,2),e=node("east",x,0,h,2);
            auto s=node("south",0,z,0,1),n=node("north",0,-z,0,1);
            road(node("in",-x-a,0),w,"highway",true);
            road(w,e,"highway",true);
            road(e,node("out",x+a,0),"highway",true);
            road(n,s,"avenue");
            road(s,snap.empty()?node("city",0,z+a):snap,"avenue");
            if(spec.at("north").get<bool>())road(node("far",0,-z-a),n,"avenue");
            road(w,s,"ramp",true);road(s,e,"ramp",true);
            road(e,n,"ramp",true);road(n,w,"ramp",true);
        }
        // Existing roads must connect through the snap node or clear the new deck.
        std::map<Id,V3> positions;
        for(auto& n:net.nodes)positions[n.id]=n.position;
        for(size_t i=doc.roads.size();i<net.roads.size();i++){
            auto& row=net.roads[i];
            V3 a=positions.at(row.a),b=positions.at(row.b);
            for(auto& old:doc.roads){
                if(old.a==snap||old.b==snap)continue;
                planning::Curve c{positions.at(old.a),old.c1,old.c2,positions.at(old.b)};
                V3 prev=c.a;
                for(int j=1;j<=32;j++){
                    auto p=c(j/32.f);
                    if(planning::crossing(a,b,prev,p)<5)return false;
                    prev=p;
                }
            }
        }
        return edit({Record(Network{doc.nodes,doc.roads}),Record(std::move(net))});
    }catch(const std::invalid_argument&){return false;}
}
}
