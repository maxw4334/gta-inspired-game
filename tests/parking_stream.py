"""Run the real parking loop with deterministic fixtures, without Jolt or Vulkan."""
import os
import pathlib
import subprocess
import tempfile

ROOT = pathlib.Path(__file__).resolve().parents[1]
GLM = pathlib.Path(os.environ.get("GLM", "/home/user/deps/glm"))
source = (ROOT / "src/game/game.cpp").read_text()
start = source.index("void Game::streamVehicles() {")
loop = source[start:source.index("\n}", start)+2]

fixture = r"""
#include <algorithm>
#include <cmath>
#include <memory>
#include <vector>
#include <cstdio>
#include <cstdlib>
using std::size_t;
#include <glm/glm.hpp>
#include "game/road_guidance.h"
using glm::vec2; using glm::vec3;
struct Rng { explicit Rng(size_t){} bool chance(float){return true;} };
struct VehicleDef { int id=0; vec3 size{1.8f,1.4f,4.6f}; std::vector<int> colors{1,2}; };
struct VehicleLibrary {
    VehicleDef d;
    const VehicleDef* randomCivilian(Rng&){return &d;}
    const VehicleDef* get(const char*){return &d;}
    static vec3 randomPaint(const VehicleDef&,Rng&){return {};}
};
enum class District { Downtown };
struct Parking { vec3 pos; float yaw=0; District district{}; bool lot=false; float aisle=0; };
struct Vehicle {
    vec3 p, paint{};
    bool driven=false; int kept=0; bool occupied=false;
    VehicleDef def;
    vec3 position() const {return p;}
    vec3 forward() const {return {0,0,1};}
    void dress(Rng&){}
};
struct DriverAI { bool enabled=true; float blocked=0; int bay=-1; };
struct Entry {
    std::unique_ptr<Vehicle> v;
    int slot;
    std::unique_ptr<DriverAI> ai{};
    bool police=false,mission=false,stolen=false;
};
struct Slot { bool spawned=false, shut=false; };
struct Game {
    struct { struct { std::vector<Parking> parking; } data; } world;
    struct { vec3 pos{0},forward{0}; } cam;
    int wantedStars=0; struct { struct P { vec3 pos; }; std::vector<P> peds; } peds;
    struct Renderer { struct { int streets=0; } quality; } rendererStub, *renderer=&rendererStub;
    struct { int maxCars=0; } traffic;
    VehicleLibrary vehicleLib;
    Vehicle player{vec3(0)}, *current=nullptr;
    std::vector<Entry> vehicles;
    std::vector<Slot> slots;
    int evictions=0;
    void fillTraffic(vec3){}
    bool racing(){return false;}
    bool raceRoad(vec2,float){return false;}
    Vehicle* spawnVehicle(const VehicleDef&,vec3 p,float,vec3,int slot){
        vehicles.push_back({std::make_unique<Vehicle>(Vehicle{p}),slot,nullptr});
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
        g.world.data.parking.push_back({vec3(0)});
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
        auto refilled=[&]{return std::count_if(g.vehicles.begin(),g.vehicles.end(),[](auto& e){return e.slot==0;});};
        // Driving off must not reveal an identical car behind the player.
        restored->p.x=12;
        g.streamVehicles();
        if(refilled()!=0){std::fprintf(stderr,"twin appeared behind the departing car\n");++errors;}
        // Once the player has been away the place is used again.
        restored->p.x=600; g.player.p.x=600; g.streamVehicles();
        restored->paint={1,0,0}; g.player.p.x=0; if(g.current) g.current=nullptr;
        for(int tick=0;tick<8;tick++) g.streamVehicles();
        if(refilled()!=1){std::fprintf(stderr,"place not used again after being away\n");++errors;}
    }
    { // Loaded a few streets from where the car was taken: its old place must not make it a second time.
        Game g; g.world.data.parking.push_back({{40,0,0}}); g.slots.resize(1);
        auto car=g.spawnVehicle({}, {0,0,0},0,{},-1); car->driven=true; g.current=car;
        for(int tick=0;tick<8;tick++) g.streamVehicles();
        if(g.vehicles.size()!=1){std::fprintf(stderr,"the driven car was made a second time\n");++errors;}
    }
    return errors!=0;
}
"""
with tempfile.TemporaryDirectory() as directory:
    exe = pathlib.Path(directory) / "parking"
    subprocess.run(["g++", "-std=c++20", f"-I{ROOT / 'src'}", *(f"-I{d}" for d in (GLM,) if d.exists()), "-x", "c++", "-", "-o", exe],
                   input=fixture + loop + cases, text=True, check=True)
    raise SystemExit(subprocess.run([exe]).returncode)
