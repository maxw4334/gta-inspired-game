// Standalone layout test. Compile with -std=c++20 -Isrc.
// Stand-ins record the graph and lots without linking the renderer.
#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstdint>
#include <map>
#include <random>
#include <vector>
struct vec2 {
    float x,y;
    vec2(float x,float y):x(x),y(y){}
    explicit vec2(float f):x(f),y(f){}
    vec2 operator+(vec2 v)const{return {x+v.x,y+v.y};}
    vec2 operator-(vec2 v)const{return {x-v.x,y-v.y};}
    vec2 operator*(float f)const{return {x*f,y*f};}
};
struct vec3 {
    float x,y,z;
    vec3(float x,float y,float z):x(x),y(y),z(z){}
    vec3 operator+(vec3 v)const{return {x+v.x,y+v.y,z+v.z};}
};
constexpr int HM_N=1024, HM_ORIGIN=-2048, HM_STEP=4;
constexpr float PI=3.141593f;
float lerpf(float a,float b,float k){return a+(b-a)*k;}
float smoothstepf(float a,float b,float x){float t=std::clamp((x-a)/(b-a),0.f,1.f);return t*t*(3-2*t);}
enum class District{Residential};
enum class RoadType{Street};
struct Rng {
    std::mt19937 rng;
    explicit Rng(uint32_t seed):rng(seed){}
    float range(float a,float b){return std::uniform_real_distribution<float>(a,b)(rng);}
    bool chance(float x){return range(0,1)<x;}
};
struct MatParams { explicit MatParams(int=0){} };
constexpr int MAT_TERRAIN=0,MAT_SIDEWALK=1,PAL_PASTEL=0;
vec3 rgb(int){return {0,0,0};}
vec3 pick(Rng&,int){return rgb(0);}
struct MeshBuilder{void addBox(vec3,vec3,vec3,MatParams){}};
struct Rect {vec2 mn,mx;float y;District d=District::Residential;};
struct Parking {vec3 p;float yaw;District d;};
struct ChunkData{MeshBuilder main,detail,farMesh,trim;std::vector<Rect> lawns;};
struct Gen {
    struct Foot{vec2 c,half;vec3 col;};
    struct World{std::vector<Rect> sidewalks;std::vector<Parking> parking;} w;
    std::vector<Foot> footprints;
    ChunkData ch;
    std::map<std::pair<int,int>,int> ids;
    std::map<int,int> degree;
    float y=0;
    float& H(int,int){return y;}
    int node(vec2 p,float){return ids.emplace(std::make_pair(int(p.x),int(p.y)),int(ids.size())).first->second;}
    void edge(int a,int b,float,RoadType,bool){assert(a!=b);degree[a]++;degree[b]++;}
    ChunkData& chunk(vec2){return ch;}
};
struct BuildCtx{Gen& g;ChunkData& c;float y;District d;Rng& r;vec2 mn,mx;};
void buildHouse(BuildCtx& b,vec2 a,vec2 z){
    b.g.footprints.push_back({(a+z)*0.5f+vec2(b.r.range(-1,1),b.r.range(-1,1)),{8,7},rgb(0)});
}
void addCollisionBox(ChunkData&,vec3,vec3){}
void addPalm(ChunkData&,vec3,float,Rng&){}
#include "world/glades_homes.inl"
int main(){
    for(unsigned seed=0;seed<64;++seed){
        Gen g;
        for(int x=-1200;x<=-960;x+=120) g.node({float(x),-540},1.3f);
        glades_homes::roads(g);
        assert(g.ids.size()==12);
        for(auto& n:g.ids) assert(g.degree[n.second]>=(n.first.second==-540?1:2));
        glades_homes::lots(g,seed);
        assert(g.footprints.size()==52 && g.w.sidewalks.size()==6 && g.ch.lawns.size()==20);
        for(auto& f:g.footprints){
            assert(glades_homes::reserved(f.c));
            for(auto& p:g.w.parking)
                assert(std::abs(f.c.x-p.p.x)>f.half.x+1.2f || std::abs(f.c.y-p.p.z)>f.half.y+3);
            for(auto& other:g.footprints) if (&other!=&f)
                assert(std::abs(f.c.x-other.c.x)>f.half.x+other.half.x ||
                       std::abs(f.c.y-other.c.y)>f.half.y+other.half.y);
        }
    }
}
