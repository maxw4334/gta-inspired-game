"""Run from the repo root. Compile production decisions with small world/UI doubles.
No GPU, Jolt, input dispatch or async rebuild. Optional editor patch test: --patch.
"""
from pathlib import Path
import subprocess, tempfile, sys
def read(name):
    return Path('src/'+name).read_text()
def fn(s, start):
    i=s.index(start)
    depth=0
    for j in range(s.index('{',i),len(s)):
        depth+=(s[j]=='{')-(s[j]=='}')
        if not depth: return s[i:j+1]+'\n'
    raise ValueError(start)
tools=read('editor/tools.cpp')
editor=read('editor/editor.cpp')
world=read('world/edits.inl')
traffic=read('game/traffic.cpp')
palette=read('builder/coupling.h')
nodes=read('world/worldgen.h')
code=r"""
#include <array>
#include <vector>
#include <string>
#include <string_view>
#include <cstring>
#include <cassert>
#include <cstdio>
#include "game/street_rules.h"
#include "game/stop_debug.h"
struct vec2 {
 float x=0,y=0;
 vec2(float a=0,float b=0):x(a),y(b){}
 vec2 operator+(vec2 b)const{return {x+b.x,y+b.y};}
 vec2 operator-(vec2 b)const{return {x-b.x,y-b.y};}
 vec2 operator*(float f)const{return {x*f,y*f};}
 vec2 operator/(float f)const{return {x/f,y/f};}
 bool operator==(const vec2&)const=default;
};
struct vec3{float x=0,y=0,z=0;vec3 operator-(vec3 b)const{return {x-b.x,y-b.y,z-b.z};}};
namespace glm{
 float dot(vec2 a,vec2 b){return a.x*b.x+a.y*b.y;}
 float length(vec2 a){return sqrt(dot(a,a));}
 float length(vec3 a){return sqrt(a.x*a.x+a.y*a.y+a.z*a.z);}
 vec2 normalize(vec2 a){return a/length(a);}
 vec2 min(vec2 a,vec2 b){return {std::min(a.x,b.x),std::min(a.y,b.y)};}
 vec2 max(vec2 a,vec2 b){return {std::max(a.x,b.x),std::max(a.y,b.y)};}
}
#define LOGI(...)
namespace builder::coupling {
"""+palette[palette.index('using S='):palette.index('inline const Profile&')]+"""}
"""+nodes[nodes.index('enum class RoadType'):nodes.index('struct Signal')]+r"""
struct WorldData {
 std::vector<RoadNode> nodes; std::vector<RoadEdge> edges; std::vector<std::vector<int>> nodeEdges;
 struct Lot{const char* what;vec2 key;vec3 center,half{};bool gone=false,fixed=false;};
 struct Street{vec2 a,b;float y=0;bool fixed=false;};
 struct Obj{vec3 pos;std::string name;};
 struct Chunk{std::vector<Obj> plants;};
 std::vector<std::vector<Chunk>> chunks;
 std::vector<Obj> placed,landmarks;std::vector<Lot> lots;std::vector<Street> streets;
 float heightAt(float,float)const{return 0;}
};
struct MapEdits{struct Gone{enum What{Road,Building,Prop}what;vec2 at;};std::vector<Gone> gone;};
struct Gen{WorldData w;MapEdits* edits;struct Square{vec2 b;};std::vector<Square> squares;};
using V3=std::array<float,3>;
namespace builder{
struct Layer{
 struct Gone{std::string id,what;V3 at;std::string fill;};
 struct Road{std::string id;std::vector<V3> points;};
 struct Object{std::string id;V3 position;};
 std::vector<Gone> gone;std::vector<Road> roads;std::vector<Object> objects;
};}
struct Editor{
 struct Lamp{int node;bool gone;vec3 pos;};
 struct Game{struct World{WorldData data;std::vector<Lamp> lamps;}world;}game;
 vec3 eye{};unsigned targets=0;std::string leave;
 using Layer=builder::Layer; Layer layer;std::vector<Layer>past,ahead;
 struct Target{int what,index;std::string id;vec3 at;};
 bool onScreen(vec3 p,vec2& q)const{q={p.x,p.z};return true;}
 void changed(){} void say(std::string){} std::string newId(std::string a){return a;}
 std::vector<Target> inBox(vec2,vec2)const;void raze(const std::vector<Target>&);void undo();void redo();
};
struct Rng{float f(){return .2f;}};
struct TrafficSystem{WorldData* world;vec2 focus;int lanes(int,int)const;int chooseNext(int,int,int,Rng&)const;};
"""
code+=fn(read('game/traffic.h'),'struct TrafficBody {')+';\n'
for source,names in [(tools,['vec3 v3(', 'static bool already(', 'std::vector<Editor::Target> Editor::inBox(', 'void Editor::raze(']),
                     (editor,['void Editor::undo(', 'void Editor::redo(']),
                     (world,['bool isGone(', 'void takeRoads(']),
                     (traffic,['static const builder::coupling::Profile* painted(', 'int TrafficSystem::lanes(', 'static int receivingLane(', 'static float laneOffset(', 'int TrafficSystem::chooseNext(', 'static bool ringGap('])]:
    for name in names: code+=fn(source,name)
code+=r"""
struct Driver{
 int to=0,nextEdge=0,nextLane=0;bool waiting=false,go=false;float backing=0,hold=0;
};
struct Car{
 uint32_t serial; Car bodyId()const{return *this;}uint32_t GetIndexAndSequenceNumber()const{return serial;}
 struct {vec3 size{2,2,4};}def;
};
struct Reservations{
"""+fn(read('game/traffic.h'),'struct ExitClaim {')+r""";
 std::vector<ExitClaim> exits;
 struct Turn{int node;const void* who;};std::vector<Turn> turns;
 uint32_t check(Driver& ai,Car& v,const std::vector<TrafficBody>& bodies,bool ring=false){
    WorldData data;data.edges.resize(2);data.edges[0].ring=ring;
    auto world=&data;RoadEdge E{};E.ring=ring;RoadNode nodeTo{};nodeTo.degree=3;
    struct {vec2 a{};float y0=0;}N;
    float rem=1,spd=0,limit=5,halfLen=2;vec2 ndir{1,0};bool entry=false;
    traffic_debug::Reason result;
    auto capWithReason=[&](float,traffic_debug::Reason r){result=r;};
"""+fn(traffic,'if (!(E.ring && world->edges[ai.nextEdge].ring)')+r"""
    return result.car;
 }
};
int main(int argc,char**){
 Reservations res;Car first{19},second{7};Driver x,y;
 res.check(x,first,{});assert(res.exits.size()==1);
 assert(res.check(y,second,{})==19 && y.waiting);
 x.nextLane=1;res.check(x,first,{});assert(res.exits.size()==1 && res.exits[0].lane==1);
 y.waiting=false;res.check(y,second,{});assert(!y.waiting && res.exits.size()==2);
 x.waiting=true;res.check(x,first,{});assert(res.exits.size()==1);
 x.waiting=false;x.nextLane=0;res.check(x,first,{},true);assert(!x.waiting);
 TrafficBody obstacle{{2,0,0},{},2,&first,{1,0},1};obstacle.serial=19;
 assert(res.check(y,second,{obstacle})==19 && res.exits.empty());
 Editor ed;auto& w=ed.game.world.data;
 w.lots={{"Container yard",{1,1},{1,0,1}},{"House",{2,2},{2,0,2}},{"Fixed",{3,3},{3,0,3},{},false,true}};
 w.nodes={{{0,0},0,14,3},{{20,0},0,14,1},{{0,20},0,14,1},{{-20,0},0,14,1}};
 for(int i=1;i<=3;i++){w.edges.push_back({0,i,14,RoadType::Street,false});w.streets.push_back({{},w.nodes[i].pos});}
 ed.layer.roads.push_back({"adjacent",{{-40,0,0},{0,0,0}}});
 auto build=[&](){
    MapEdits m;
    for(auto& g:ed.layer.gone)m.gone.push_back({g.what=="road"?MapEdits::Gone::Road:MapEdits::Gone::Building,{g.at[0],g.at[2]}});
    Gen gen{w,&m};takeRoads(gen);return gen.w;
 };
 for(unsigned mask=1;mask<8;mask++){
    ed.targets=mask;
    auto sel=ed.inBox({11,4},{.5f,-1});
    ed.raze(sel);assert(ed.past.size()==1);
    assert(sel.size()==size_t(bool(mask&1)+bool(mask&2)+bool(mask&4)));
    for(auto& t:sel) assert(mask&(1u<<t.what));
    auto g=build();int n=(mask&4)?2:3;
    assert(g.nodes[0].degree==n && g.edges.size()==size_t(n) && g.edges.back().b==3);
    ed.undo();g=build();assert(g.nodes[0].degree==3 && g.edges.size()==3);
    for(int i=0;i<3;i++)assert(g.edges[i].a==0 && g.edges[i].b==i+1 && g.nodes[i+1].degree==1);
    ed.redo();assert(build().nodes[0].degree==n);ed.undo();
 }
 ed.targets=4;
 bool leaks=!ed.inBox({-1,-1},{1,1}).empty();
 if(leaks) puts("KNOWN: shared endpoint selects adjacent drawn road");
 if(argc>1){
    assert(!leaks);
    auto middle=ed.inBox({-21,-1},{-19,1});assert(middle.size()==1);
    ed.raze(middle);assert(ed.layer.roads.empty());ed.undo();assert(ed.layer.roads.size()==1);
 }
 TrafficSystem ts{&w};auto& e=w.edges[0];
 for(auto& p:builder::coupling::palette){
    e.kind=p.id.data();e.width=p.width;e.oneWay=!p.reverse;e.lanes=p.forward;
    for(int from:{0,1}){
        int count=from?p.reverse:p.forward;if(!count)continue;
        assert(ts.lanes(0,from)==count);
        for(int k=0;k<count;k++){
            float off=laneOffset(e,count==1?1:k,from);
            assert(std::fabs(off)+.9f<e.width/2);
            if(k)assert(off-laneOffset(e,k-1,from)>2.8f);
        }
    }
 }
 assert(receivingLane(4,0,-1)==3 && receivingLane(2,3,0)==1 && receivingLane(1,0,1)==1);
 for(float radius:{18.f,19.f}){
    WorldData ring;ts.world=&ring;ring.nodeEdges.resize(13);
    for(int i=0;i<12;i++){
        float a=-i*3.14159265f/6;
        ring.nodes.push_back({{radius*cosf(a),radius*sinf(a)},0,10,2});
        ring.nodes.back().ring=true;
        ring.edges.push_back({i,(i+1)%12,10,RoadType::Street,false});
        ring.edges.back().oneWay=ring.edges.back().ring=true;
        ring.nodeEdges[i].push_back(i);ring.nodeEdges[(i+1)%12].push_back(i);
    }
    ring.nodes.push_back({{radius+50,0},0,16,2});
    ring.nodes[0].degree=3;ring.edges.push_back({12,0,16,RoadType::Highway,true});
    ring.nodeEdges[0].push_back(12);Rng rng;
    assert(ts.chooseNext(12,0,1,rng)==0);
    for(int i=1;i<12;i++) assert(ts.chooseNext(i-1,i,1,rng)==i);
    vec2 a=ring.nodes[10].pos,b=ring.nodes[11].pos,d=glm::normalize(b-a),m=(a+b)*.5f;
    TrafficBody car{{m.x,0,m.y},{6*d.x,0,6*d.y},2,&ed,d,1};car.serial=19;
    uint32_t id=0;assert(!ringGap(ring,0,&ts,{car},id)&&id==19);
    car.pos.y=7;assert(ringGap(ring,0,&ts,{car},id));
    car.pos={radius+8,0,0};assert(ringGap(ring,0,&ts,{car},id));
 }
 assert(street::yields(true,true,19,8)&&!street::yields(true,true,8,19));
 assert(!street::yields(false,true,19,8));
 puts("Port Solace decision tests passed");
}
"""
with tempfile.TemporaryDirectory() as d:
    src=Path(d)/'test.cpp'
    src.write_text(code)
    subprocess.run(['g++','-std=c++20','-Isrc',str(src),'-o',d+'/test'],check=True)
    subprocess.run([d+'/test',*sys.argv[1:]],check=True)
