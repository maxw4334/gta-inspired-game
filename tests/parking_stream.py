"""Run the real parking loop with deterministic fixtures, without Jolt or Vulkan."""
import pathlib
import subprocess
import tempfile

ROOT = pathlib.Path(__file__).resolve().parents[1]
source = (ROOT / "src/game/game.cpp").read_text()
start = source.index("void Game::streamVehicles() {")
loop = source[start:source.index("\n}", start)+2]

fixture = r"""
#include <algorithm>
#include <cmath>
#include <memory>
#include <vector>
#include <cstdio>
using std::size_t;
struct vec2 { float x,z; };
struct vec3 {
    float x=0,y=0,z=0;
    vec3 operator-(vec3 b) const { return {x-b.x,y-b.y,z-b.z}; }
    vec3 operator/(float n) const { return {x/n,y/n,z/n}; }
};
namespace glm {
float dot(vec3 a,vec3 b){return a.x*b.x+a.y*b.y+a.z*b.z;}
float length(vec3 a){return std::sqrt(dot(a,a));}
}
struct Rng { explicit Rng(size_t){} bool chance(float){return true;} };
struct VehicleDef {};
struct VehicleLibrary {
    VehicleDef d;
    const VehicleDef* randomCivilian(Rng&){return &d;}
    const VehicleDef* get(const char*){return &d;}
    static vec3 randomPaint(const VehicleDef&,Rng&){return {};}
};
enum class District { Downtown };
struct Parking { vec3 pos; float yaw=0; District district{}; };
struct Vehicle {
    vec3 p;
    vec3 position() const {return p;}
    void dress(Rng&){}
};
struct AI { bool enabled=true; float blocked=0; };
struct Entry {
    std::unique_ptr<Vehicle> v;
    int slot;
    AI* ai=nullptr;
    bool police=false,mission=false,stolen=false;
};
struct Slot { bool spawned=false; };
struct Game {
    struct { struct { std::vector<Parking> parking; } data; } world;
    struct { vec3 pos,forward; } cam;
    struct Renderer { struct { int streets=0; } quality; } rendererStub, *renderer=&rendererStub;
    struct { int maxCars=0; } traffic;
    VehicleLibrary vehicleLib;
    Vehicle player, *current=nullptr;
    std::vector<Entry> vehicles;
    std::vector<Slot> slots;
    int evictions=0;
    void spawnTraffic(vec3){}
    bool racing(){return false;}
    bool raceRoad(vec2,float){return false;}
    Vehicle* spawnVehicle(const VehicleDef&,vec3 p,float,vec3,int slot){
        vehicles.push_back({std::make_unique<Vehicle>(Vehicle{p}),slot});
        if(slot>=0) slots.at(slot).spawned=true;
        return vehicles.back().v.get();
    }
    void eraseVehicle(Vehicle* v){
        for(auto i=vehicles.begin();i!=vehicles.end();++i) if(i->v.get()==v){
            slots.at(i->slot).spawned=false;
            vehicles.erase(i);
            ++evictions;
            return;
        }
    }
    void streamVehicles();
};
"""
cases = r"""
int main(){
    int errors=0;
    for(bool seated:{false,true}) for(bool full:{false,true}){
        Game g;
        g.world.data.parking.push_back({{}});
        g.slots.resize(1);
        // Model the post-load state after the original parked car was removed.
        auto restored=g.spawnVehicle({}, {0,.05f,0},0,{},-1);
        if(seated) g.current=restored;
        if(full) for(int i=1;i<=25;i++){
            g.world.data.parking.push_back({{float(140+i*5),0,0}});
            g.slots.push_back({});
            g.spawnVehicle({},g.world.data.parking.back().pos,0,{},i);
        }
        for(int tick=0;tick<8;tick++) g.streamVehicles();
        if(g.evictions || g.vehicles.size()!=(full?26:1)){
            std::fprintf(stderr,"occupied slot refilled or another car evicted (seated=%d full=%d)\n",seated,full);
            ++errors;
        }
        restored->p.x=12;
        g.streamVehicles();
        if(std::count_if(g.vehicles.begin(),g.vehicles.end(),[](auto& e){return e.slot==0;})!=1){
            std::fprintf(stderr,"vacated slot did not refill exactly once\n");
            ++errors;
        }
    }
    return errors!=0;
}
"""
with tempfile.TemporaryDirectory() as directory:
    exe = pathlib.Path(directory) / "parking"
    subprocess.run(["g++", "-std=c++20", "-x", "c++", "-", "-o", exe],
                   input=fixture + loop + cases, text=True, check=True)
    raise SystemExit(subprocess.run([exe]).returncode)
