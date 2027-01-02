#include "builder/layer.h"
#include "builder/district_json.h"
#include "core/common.h"
#include "world/prefabs.h"
#include "world/terrain_edit.h"
#include "builder/nature.h"
#include <SDL3/SDL.h>
#include <nlohmann/json.hpp>
#include <algorithm>
#include <cmath>

namespace builder {
using J=nlohmann::json;
static J neat(const V3& v){J j=J::array();for(float f:v)j.push_back(std::round(double(f)*1000)/1000);return j;}
static J row(const Object& o){J j{{"id",o.id},{"model",o.prefab},{"position",neat(o.position)},{"rotation",neat(o.rotation)},{"scale",neat(o.scale)}};if(!o.tag.empty())j["tag"]=o.tag;writeFeatures(j,o.features);return j;}
static J row(const Note& n){J j{{"id",n.id},{"position",neat(n.position)},{"text",n.text}};if(n.done)j["done"]=true;return j;}
static J row(const RoadRow& r){J p=J::array();for(auto& a:r.points)p.push_back(neat(a));J j{{"id",r.id},{"kind",r.kind},{"points",p}};if(r.radius>0)j["radius"]=r.radius;return j;}
static J row(const GoneRow& g){J j{{"id",g.id},{"what",g.what},{"at",neat(g.at)}};if(!g.fill.empty())j["fill"]=g.fill;return j;}
static J row(const GroundRow& r){J p=J::array();for(auto& a:r.path)p.push_back(neat(a));return {{"id",r.id},{"kind",r.kind},{"path",p},{"radius",std::round(double(r.radius)*100)/100},{"value",std::round(double(r.value)*1000)/1000}};}
static J row(const WaterRow& w){J n=J::array();for(auto& a:w.nodes){if(w.spline)n.push_back({{"x",a[0]},{"z",a[1]},{"width",a[2]},{"depth",a[3]},{"surface_y",a[4]},{"flow_speed",a[5]}});else n.push_back({a[0],a[1]});}
    J j{{"id",w.id},{"type",w.spline?"spline":"polygon"},{"preset",w.preset},{"carve",w.carve},{"bank",w.bank},{"nodes",n}};if(!w.spline&&!w.nodes.empty()){j["max_depth"]=w.nodes[0][3];j["surface_y"]=w.nodes[0][4];}if(w.channel)j["boat_channel"]=true;if(w.over)j["override_exclusions"]=true;return j;} // a row of GPT's water_bodies.json, and how it was dug
static J row(const FoliageRow& f){return {{"id",f.id},{"biome",f.biome},{"path",f.path},{"radius",f.radius},{"density",f.density},{"scale",{f.smallest,f.biggest}},{"spacing",f.spacing},{"slope",f.slope},{"shoreline_hug",f.hug},{"erase",f.erase}};}
static void get(const J& j,WaterRow& w){const auto b=nature::parse(j);w.id=b.id;w.preset=b.preset;w.spline=b.spline;w.channel=b.channel;w.over=b.overrideDry;w.carve=j.value("carve",true);w.bank=j.value("bank",.35f);for(auto& n:b.nodes)w.nodes.push_back({n.p.x,n.p.z,n.width,n.depth,n.y,n.speed});}
static void get(const J& j,FoliageRow& f){j.at("id").get_to(f.id);j.at("biome").get_to(f.biome);j.at("path").get_to(f.path);j.at("radius").get_to(f.radius);f.density=j.value("density",.6f);if(j.contains("scale")){f.smallest=j["scale"].at(0);f.biggest=j["scale"].at(1);}f.spacing=j.value("spacing",3.f);f.slope=j.value("slope",30.f);f.hug=j.value("shoreline_hug",false);f.erase=j.value("erase",false);}
static bool good(const WaterRow& w){for(auto& n:w.nodes){for(float f:n)if(!std::isfinite(f))return false;if(std::fabs(n[0])>2000||std::fabs(n[1])>2000||n[3]<.2f||n[3]>20||n[4]<-2||n[4]>60||(w.spline&&(n[2]<2||n[2]>120))||std::fabs(n[5])>6)return false;}return !w.id.empty()&&w.nodes.size()>=(w.spline?2u:3u)&&w.nodes.size()<=200&&w.bank>=.05f&&w.bank<=3;}
static bool good(const FoliageRow& f){for(auto& p:f.path)if(!std::isfinite(p[0])||!std::isfinite(p[1])||std::fabs(p[0])>2040||std::fabs(p[1])>2040)return false;return !f.id.empty()&&!f.path.empty()&&f.path.size()<2000&&nature::biomes.count(f.biome)&&f.radius>=2&&f.radius<=150&&f.density>0&&f.density<=1&&f.spacing>=.5f&&f.spacing<=40&&f.slope>0&&f.slope<=80&&f.smallest>=.2f&&f.biggest<=3&&f.smallest<=f.biggest;}
bool same(const WaterRow& a,const WaterRow& b){return a.id==b.id&&a.preset==b.preset&&a.spline==b.spline&&a.channel==b.channel&&a.over==b.over&&a.carve==b.carve&&a.bank==b.bank&&a.nodes==b.nodes;}
bool same(const FoliageRow& a,const FoliageRow& b){return a.id==b.id&&a.biome==b.biome&&a.path==b.path&&a.radius==b.radius&&a.density==b.density&&a.smallest==b.smallest&&a.biggest==b.biggest&&a.spacing==b.spacing&&a.slope==b.slope&&a.hug==b.hug&&a.erase==b.erase;}
static J row(const NameRow& n){return {{"id",n.id},{"root",n.root},{"suffix",n.suffix},{"locked",n.locked}};}
static void get(const J& j,NameRow& n){j.at("id").get_to(n.id);j.at("root").get_to(n.root);n.suffix=j.value("suffix",std::string());n.locked=j.value("locked",true);}
static bool good(const NameRow& n){return !n.id.empty()&&n.root.size()<=40&&n.suffix.size()<=20&&std::none_of(n.root.begin(),n.root.end(),[](char c){return (unsigned char)c<32;});}
static void get(const J& j,GroundRow& r){j.at("id").get_to(r.id);j.at("kind").get_to(r.kind);j.at("path").get_to(r.path);j.at("radius").get_to(r.radius);j.at("value").get_to(r.value);}
static void get(const J& j,RoadRow& r){j.at("id").get_to(r.id);j.at("kind").get_to(r.kind);j.at("points").get_to(r.points);r.radius=j.value("radius",0.f);}
static void get(const J& j,GoneRow& g){j.at("id").get_to(g.id);j.at("what").get_to(g.what);j.at("at").get_to(g.at);g.fill=j.value("fill",std::string());if(g.what!="junction"&&g.what!="kind"&&groundKind(g.fill)<0)g.fill.clear();}
static void get(const J& j,Object& o){j.at("id").get_to(o.id);j.at("model").get_to(o.prefab);j.at("position").get_to(o.position);o.rotation=j.value("rotation",V3{});o.scale=j.value("scale",V3{1,1,1});o.tag=j.value("tag",std::string());o.features=readFeatures(j);}
static void get(const J& j,Note& n){j.at("id").get_to(n.id);j.at("position").get_to(n.position);j.at("text").get_to(n.text);n.done=j.value("done",false);}
static bool sound(const V3& v){for(float f:v)if(!std::isfinite(f)||std::fabs(f)>100000)return false;return true;}
static bool good(const Object& o){return !o.id.empty()&&models().count(o.prefab)&&sound(o.position)&&sound(o.rotation)&&sound(o.scale)&&o.scale[0]>0&&o.scale[1]>0&&o.scale[2]>0;}
static bool good(const RoadRow& r){for(auto& p:r.points)if(!sound(p)||std::fabs(p[0])>2040||std::fabs(p[2])>2040||p[1]<0||p[1]>60)return false;if(r.points.size()>4000||r.id.empty())return false;if(groundKind(r.kind)>=0)return r.points.size()>2?r.points.size()<=256:r.points.size()==2&&std::fabs(r.points[0][0]-r.points[1][0])>5&&std::fabs(r.points[0][2]-r.points[1][2])>5;return r.kind=="roundabout"?r.points.size()==1&&std::isfinite(r.radius):r.points.size()>1&&roadKind(r.kind);}
static bool good(const GoneRow& g){return !g.id.empty()&&sound(g.at)&&(g.what=="building"||g.what=="road"||g.what=="prop"||(g.what=="height"&&g.at[1]>0&&g.at[1]<60)||(g.what=="junction"&&ruleKind(g.fill))||(g.what=="kind"&&roadKind(g.fill)));}
static bool good(const GroundRow& r){for(auto& p:r.path)if(!sound(p)||std::fabs(p[0])>2040||std::fabs(p[2])>2040)return false;return !r.id.empty()&&!r.path.empty()&&r.path.size()<2000&&terrain::kindOf(r.kind)>=0&&r.radius>=4&&r.radius<=160&&std::isfinite(r.value)&&std::fabs(r.value)<=60;}
static bool good(const Note& n){return !n.id.empty()&&sound(n.position);}
bool same(const Object& a,const Object& b){return a.id==b.id&&a.prefab==b.prefab&&a.position==b.position&&a.rotation==b.rotation&&a.scale==b.scale&&a.tag==b.tag&&a.features==b.features;}
bool same(const Note& a,const Note& b){return a.id==b.id&&a.position==b.position&&a.text==b.text&&a.done==b.done;}
bool same(const RoadRow& a,const RoadRow& b){return a.id==b.id&&a.kind==b.kind&&a.points==b.points&&a.radius==b.radius;}
bool same(const NameRow& a,const NameRow& b){return a.id==b.id&&a.root==b.root&&a.suffix==b.suffix&&a.locked==b.locked;}
bool same(const GoneRow& a,const GoneRow& b){return a.id==b.id&&a.what==b.what&&a.at==b.at&&a.fill==b.fill;}
bool same(const GroundRow& a,const GroundRow& b){return a.id==b.id&&a.kind==b.kind&&a.path==b.path&&a.radius==b.radius&&a.value==b.value;}
template<class T> static void over(std::vector<T>& v,const J& j,const char* key,const char* gone){
    if(j.contains(gone))for(auto& id:j[gone])if(id.is_string())std::erase_if(v,[&](auto& a){return a.id==id.get<std::string>();});
    if(j.contains(key))for(auto& e:j[key]){ // one bad row does not cost the rest
        T t;try{get(e,t);}catch(const std::exception& x){LOGE("Map row: %s",x.what());continue;}
        if(!good(t)){LOGE("Map row %s left out",t.id.c_str());continue;}
        auto it=std::find_if(v.begin(),v.end(),[&](auto& a){return a.id==t.id;});if(it==v.end())v.push_back(t);else *it=t;
    }
}
static void read(Layer& l,const std::string& text,const char* what){
    try{J j=J::parse(text);over(l.objects,j,"placed","removed");over(l.notes,j,"notes","removedNotes");over(l.roads,j,"roads","removedRoads");over(l.gone,j,"gone","notGone");over(l.ground,j,"ground","removedGround");over(l.names,j,"streets","unnamedStreets");over(l.waters,j,"water","removedWater");over(l.foliage,j,"foliage","removedFoliage");}catch(const std::exception& e){LOGE("%s: %s",what,e.what());}
}
Layer shipped(){Layer l;std::string s;if(loadGameFile("data/map/port_solace.json",s))read(l,s,"port_solace.json");return l;}
std::string editsPath(){return userDataPath("maps/port_solace/edits.json");}
Layer current(){
    Layer l=shipped();
#ifndef __ANDROID__
    size_t n=0;if(char* d=(char*)SDL_LoadFile(editsPath().c_str(),&n)){read(l,std::string(d,n),"edits.json");SDL_free(d);}
#endif
    return l;
}
template<class T> static void differ(J& j,const std::vector<T>& was,const std::vector<T>& now,const char* key,const char* gone){
    J add=J::array(),del=J::array();
    for(auto& a:now){auto it=std::find_if(was.begin(),was.end(),[&](auto& b){return b.id==a.id;});if(it==was.end()||row(*it)!=row(a))add.push_back(row(a));}
    for(auto& a:was)if(std::none_of(now.begin(),now.end(),[&](auto& b){return b.id==a.id;}))del.push_back(a.id);
    j[key]=add;j[gone]=del;
}
std::string changesJson(const Layer& l){const Layer was=shipped();J j;j["version"]=2;j["map"]="port_solace";differ(j,was.objects,l.objects,"placed","removed");differ(j,was.notes,l.notes,"notes","removedNotes");differ(j,was.roads,l.roads,"roads","removedRoads");differ(j,was.gone,l.gone,"gone","notGone");differ(j,was.ground,l.ground,"ground","removedGround");differ(j,was.names,l.names,"streets","unnamedStreets");differ(j,was.waters,l.waters,"water","removedWater");differ(j,was.foliage,l.foliage,"foliage","removedFoliage");return j.dump(1);}
bool saveEdits(const Layer& l,std::string& why){
    const std::string path=editsPath(),next=path+".new",text=changesJson(l);
    SDL_CreateDirectory(userDataPath("maps").c_str());SDL_CreateDirectory(userDataPath("maps/port_solace").c_str());
    if(!SDL_SaveFile(next.c_str(),text.data(),text.size())){why=SDL_GetError();return false;}
    if(SDL_GetPathInfo(path.c_str(),nullptr))SDL_CopyFile(path.c_str(),(path+".previous").c_str());
    if(!SDL_RenamePath(next.c_str(),path.c_str())){why=SDL_GetError();return false;} // replaces the old one in one step
    return true;
}
std::string describe(const Layer& l){
    const Layer was=shipped();char b[400];std::string s="Breakaway map changes, Port Solace (x, y, z in meters; turn in degrees)\n";
    auto name=[](const Object& o){auto* i=prefabs::find(o.prefab);return i?std::string(i->name):o.prefab;};
    auto old=[&](const Id& id)->const Object*{for(auto& o:was.objects)if(o.id==id)return &o;return nullptr;};
    int n=0;for(auto& o:l.objects){auto* w=old(o.id);if(w&&row(*w)==row(o))continue;n++;snprintf(b,sizeof b,"- %s %s [%s] at %.1f, %.1f, %.1f, turn %.0f%s%s\n",w?"changed":"placed",name(o).c_str(),o.id.c_str(),o.position[0],o.position[1],o.position[2],o.rotation[1],o.tag.empty()?"":", is ",o.tag.c_str());s+=b;}
    for(auto& o:was.objects)if(std::none_of(l.objects.begin(),l.objects.end(),[&](auto& a){return a.id==o.id;})){n++;s+="- removed "+name(o)+" ["+o.id+"]\n";}
    if(!n)s+="- nothing placed or moved\n";
    if(!l.roads.empty()){s+="Roads\n";for(auto& r:l.roads){auto* k=roadKind(r.kind);auto& a=r.points.front();auto& z=r.points.back();if(const int q=groundKind(r.kind);q>=0&&r.points.size()>2)snprintf(b,sizeof b,"- %s with %zu corners, at %.0f, %.0f\n",GROUND_KINDS[q].name,r.points.size(),a[0],a[2]);else if(q>=0)snprintf(b,sizeof b,"- %s, %.0f x %.0f m, at %.0f, %.0f\n",GROUND_KINDS[q].name,std::fabs(a[0]-z[0]),std::fabs(a[2]-z[2]),(a[0]+z[0])/2,(a[2]+z[2])/2);else if(r.kind=="roundabout")snprintf(b,sizeof b,"- roundabout, radius %.0f m, at %.0f, %.0f\n",r.radius,a[0],a[2]);else{float d=0;for(size_t i=1;i<r.points.size();i++)d+=std::hypot(r.points[i][0]-r.points[i-1][0],r.points[i][2]-r.points[i-1][2]);snprintf(b,sizeof b,"- %s, %.0f m, from %.0f, %.0f to %.0f, %.0f\n",k?k->name:r.kind.c_str(),d,a[0],a[2],z[0],z[2]);}s+=b;}}
    if(!l.gone.empty()){int m[3]{};for(auto& g:l.gone)if(g.what=="kind"){snprintf(b,sizeof b,"Road at %.0f, %.0f made into: %s\n",g.at[0],g.at[2],roadKind(g.fill)?roadKind(g.fill)->name:"");s+=b;}else if(g.what=="height"){snprintf(b,sizeof b,"Bridge at %.0f, %.0f: %.1f m high\n",g.at[0],g.at[2],g.at[1]);s+=b;}else if(g.what=="junction"){snprintf(b,sizeof b,"Junction at %.0f, %.0f: %s\n",g.at[0],g.at[2],ruleKind(g.fill)?ruleKind(g.fill)->name:"");s+=b;}else m[g.what=="road"?1:g.what=="prop"?2:0]++;snprintf(b,sizeof b,"Bulldozed: %d buildings and lots, %d stretches of road, %d small things\n",m[0],m[1],m[2]);s+=b;}
    if(!l.waters.empty()){s+="Water\n";for(auto& w:l.waters){snprintf(b,sizeof b,"- %s, %s, %zu points from %.0f, %.0f, surface at %.1f m, %.1f m deep%s\n",w.spline?"creek or canal":"lake",w.preset.c_str(),w.nodes.size(),w.nodes[0][0],w.nodes[0][1],w.nodes[0][4],w.nodes[0][3],w.channel?", for boats":"");s+=b;}}
    if(!l.foliage.empty()){s+="Plants\n";for(auto& f:l.foliage){snprintf(b,sizeof b,"- %s at %.0f, %.0f, brush %.0f m\n",f.erase?"thinned out":f.biome.c_str(),f.path[0][0],f.path[0][1],f.radius);s+=b;}}
    if(!l.ground.empty()){s+="Ground\n";for(auto& g:l.ground){snprintf(b,sizeof b,"- %s at %.0f, %.0f, brush %.0f m, %.1f m\n",terrain::KINDS[std::max(0,terrain::kindOf(g.kind))].name,g.path[0][0],g.path[0][2],g.radius,g.value);s+=b;}}
    if(!l.names.empty()){s+="Street names\n";for(auto& q:l.names){snprintf(b,sizeof b,"- %s: %s %s%s\n",q.id.c_str(),q.root.c_str(),q.suffix.c_str(),q.locked?" (locked)":"");s+=b;}}
    s+="Notes\n";n=0;for(auto& a:l.notes)if(!a.done){n++;snprintf(b,sizeof b,"%d. at %.0f, %.0f: ",n,a.position[0],a.position[2]);s+=b+a.text+"\n";}
    if(!n)s+="none\n";
    return s+"\nedits.json\n"+changesJson(l)+"\n";
}
const Catalog& models(){
    static const Catalog all=[]{
        Catalog c;
#ifndef __ANDROID__
        try{const char* base=SDL_GetBasePath();c=catalog(Path((const char8_t*)(std::string(base?base:"")+"data/prefabs").c_str()));}catch(const std::exception& e){LOGE("Models: %s",e.what());}
#endif
        for(auto& [id,p]:c)if(p.placeable)prefabs::learn(p);
        for(auto& i:prefabs::all()){Prefab p{};p.id=i.id;p.category=i.category;p.recipe="city";p.collision="box";c[p.id]=p;}
        return c;
    }();
    return all;
}
MapEdits editsOf(const Layer& l){
    MapEdits e;for(auto& r:l.roads){if(const int k=groundKind(r.kind);k>=0&&r.points.size()>2){MapEdits::Area o;o.kind=k;o.mn=vec2(1e9f);o.mx=vec2(-1e9f);for(auto& p:r.points){const vec2 q(p[0],p[2]);o.ring.push_back(q);o.mn=glm::min(o.mn,q);o.mx=glm::max(o.mx,q);}e.areas.push_back(o);continue;}if(const int k=groundKind(r.kind);k>=0){const auto &a=r.points[0],&b=r.points[1];e.areas.push_back({k,{std::min(a[0],b[0]),std::min(a[2],b[2])},{std::max(a[0],b[0]),std::max(a[2],b[2])},{}});continue;}if(r.kind=="roundabout")e.rings.push_back({r.id,{r.points[0][0],r.points[0][2]},r.radius});else{MapEdits::Road o{r.id,r.kind,{}};for(auto& p:r.points)o.points.push_back({p[0],p[1],p[2]});e.roads.push_back(o);}}
    for(auto& g:l.gone)if(g.what=="kind")e.upgrades.push_back({{g.at[0],g.at[2]},g.fill,g.at[1]>.5f});else if(g.what=="height")e.levels.push_back({{g.at[0],g.at[2]},g.at[1]});else if(g.what=="junction"){if(auto* k=ruleKind(g.fill))e.rules.push_back({{g.at[0],g.at[2]},k->control});}else e.gone.push_back({g.what=="road"?MapEdits::Gone::Road:g.what=="prop"?MapEdits::Gone::Prop:MapEdits::Gone::Building,{g.at[0],g.at[2]},groundKind(g.fill)});
    for(auto& q:l.names)e.names.push_back({q.id,q.root,q.suffix,q.locked});
    for(auto& g:l.ground){MapEdits::Stroke s{g.id,g.kind,{},g.radius,g.value};for(auto& p:g.path)s.path.push_back({p[0],p[2]});e.ground.push_back(s);}
    for(auto& w:l.waters){MapEdits::Water o{w.id,w.preset,w.spline,w.channel,w.over,w.carve,w.bank,{}};for(auto& n:w.nodes)o.nodes.push_back({{n[0],n[1]},n[2],n[3],n[4],n[5]});e.waters.push_back(o);}
    for(auto& f:l.foliage){MapEdits::Foliage o{f.id,f.biome,{},f.radius,f.density,f.smallest,f.biggest,f.spacing,f.slope,f.hug,f.erase};for(auto& p:f.path)o.path.push_back({p[0],p[1]});e.foliage.push_back(o);}
    return e;
}
std::vector<Placed> placedOf(const Layer& l){
    std::vector<Placed> v;for(auto& o:l.objects){auto t=[](const V3& a){return vec3(a[0],a[1],a[2]);};v.push_back({o.id,o.prefab,t(o.position),quat(glm::radians(t(o.rotation))),t(o.scale),o.tag,{}});for(auto& m:o.features.boat_moorings){Slip k;k.at=t(m.offset);k.yaw=m.yaw;if(m.arrivals){k.from=m.arrivals->start_minute;k.until=m.arrivals->end_minute;k.every=m.arrivals->interval_minutes;}v.back().slips.push_back(k);}}
    return v;
}
}
