#include "builder/map_edit.h"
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
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE(Road,id,a,b,c1,c2,tier,surface,width,bridge,tunnel)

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
    for(auto& r:d.roads){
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
    roads.at("nodes").get_to(d.nodes);roads.at("edges").get_to(d.roads);
    read(p/"districts.json").get_to(d.districts);
    auto objects=read(p/"objects.json");
    if(objects.is_array())objects.get_to(d.objects);
    else {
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
    validate(d,c);return d;
}
static std::ofstream output(const Path& file){
    std::ofstream f; f.exceptions(std::ios::badbit|std::ios::failbit); f.open(file,std::ios::binary);return f;
}
static void rows(std::ostream& f,const auto& v){
    f<<"[\n";bool comma=false;
    for(auto& r:v){if(comma) f<<",\n";f<<"  "<<J(r).dump();comma=true;}
    f<<"\n]\n";
}
void save(const Path& root,const Document& d,const Catalog& c){
    validate(d,c);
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
        if(d.overlay.deleted.empty()&&d.overlay.transforms.empty())file("objects.json",d.objects);
        else {
            auto f=output(p/"objects.json");
            f<<J{{"objects",d.objects},{"deleted_procedural_ids",d.overlay.deleted},
                 {"procedural_overrides",d.overlay.transforms}}.dump();
            f.close();
        }
        file("pois.json",d.pois);
        auto r=output(p/"roads.json");r<<"{\"nodes\":";rows(r,d.nodes);r<<",\"edges\":";rows(r,d.roads);r<<"}\n";r.close();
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
        if constexpr(std::is_same_v<T,Overlay>){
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
    validate(next,assets);
    if(apply&&!apply(next,{dirty,c}))return false;
    doc=std::move(next);return true;
}
bool History::edit(Change c){
    if(c.before&&!c.after)std::visit([&](auto& item){
        if constexpr(!std::is_same_v<std::decay_t<decltype(item)>,Overlay>){
        auto& v=list(doc,item);
        c.index=std::find_if(v.begin(),v.end(),[&](auto& a){return a.id==item.id;})-v.begin();
        }
    },*c.before);
    if(!run(c))return false;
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
