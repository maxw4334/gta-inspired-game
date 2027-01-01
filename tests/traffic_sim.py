"""Standalone decision test, no physics. Pass the GLM include directory as argv[1]."""
from pathlib import Path
import subprocess, tempfile, sys

vehicle = r"""#pragma once
#include "core/common.h"
struct Vehicle{
 struct {vec3 size{2,1.5,4};float wheelbase=2.5,maxSteer=.6f;} def;
 struct Id{unsigned GetIndexAndSequenceNumber()const{return 123;}};
 Id bodyId()const{return {};}
 vec3 pos{0},dir{1,0,0};float speedValue=0;
 vec3 position()const{return pos;}vec3 forward()const{return dir;}vec3 velocity()const{return dir*speedValue;}
 float speed()const{return std::abs(speedValue);}float forwardSpeed()const{return speedValue;}
 int flatCount()const{return 0;}int flats=0;float gripScale=1;
 float steerFor(float a)const{return a;}
};
"""
test = r"""#include "game/traffic.h"
#include "game/vehicle.h"
#include <cassert>
#include <iostream>
const char* districtName(District){return "test";}
void logInfo(const char*,...){}
District WorldData::districtAt(float,float)const{return District::Midtown;}
int main(){
 static WorldData map;
 map.nodes={{{-100,0},0,14,2},{{0,0},0,14,4},{{100,0},0,14,2},{{0,100},0,14,2}};
 map.edges={{0,1,14,RoadType::Street,false},{1,2,14,RoadType::Street,false},{1,3,14,RoadType::Street,false}};
 map.nodeEdges={{0},{0,1,2},{1},{2}};
 auto& n=map.nodes[1];n.control=RoadNode::Lights;
 map.edges[0].endB={7,10,true,true};
 Vehicle v;v.pos={-13,0,1.75f};
 TrafficSystem t;t.init(&map,false);Rng rng;
 auto approach=[](){DriverAI ai;ai.from=0;ai.to=1;ai.edge=0;ai.nextEdge=1;ai.nextTo=2;ai.temper=DriverAI::Hurried;return ai;};
 float power,brake,steer;
 std::vector<TrafficBody> bodies;
 auto tick=[&](DriverAI& ai){t.drive(ai,v,bodies,.05f,rng,power,brake,steer);};
 for(float time=0;time<38;time+=.1f){
    auto ai=approach();t.clock=time;
    auto light=map.signalAt(1,{1,0},time);
    tick(ai);if(light.light!=Signal::Green){assert(ai.waiting);assert(!ai.reversingNow);}
 }
 auto turn=approach();turn.nextEdge=2;turn.nextTo=3;
 auto receiving=t.lane(2,1,1);
 t.clock=5;
 bodies.push_back({{receiving.a.x,0,receiving.a.y+1},{},.45f,&t});
 tick(turn);assert(turn.waiting&&!turn.go);
 bodies.clear();
 n.control=RoadNode::AllWay;auto ai=approach();
 for(int i=0;i<22;i++){t.newStep(.05f);tick(ai);assert(!ai.go);}
 for(int i=0;i<6;i++){t.newStep(.05f);tick(ai);}
 assert(ai.go);
 n.control=RoadNode::None;v.pos.x=-50;
 for(int i=0;i<4;i++){
   auto car=approach();car.backing=1;
   bodies.clear();map.chunkAt(-55,0).boxes.clear();
   if(i==0)bodies.push_back({{-55,0,1.75f},{},2,&t,{1,0},1});
   if(i==1)bodies.push_back({{-54,0,1.75f},{},.45f,&t});
   if(i==2)map.chunkAt(-55,0).boxes.push_back({{-54,1,1.75f},{.3f,2,2}});
   tick(car);
   assert(car.reversingNow==(i==3));
   if(i<3)assert(brake==1);else assert(brake<=.18f);
 }
 map.nodes.push_back({{100,100},0,14,2});
 map.edges.push_back({2,4,14,RoadType::Street,false});
 map.edges.push_back({3,4,14,RoadType::Street,false});
 map.nodeEdges={{0},{0,1,2},{1,3},{2,4},{3,4}};
 map.parking.push_back({{100,0,100},0,District::Residential});
 auto route=approach();t.assignTrip(route,0);
 assert(t.routed(route)==1);
 t.view.add(1,1,2,1,0,10,60,"Exit blocked");
 t.assignTrip(route,0);assert(t.routed(route)==2);
 // K-turn commands, including refusal to back into a pedestrian.
 v.pos={-50,0,1.75f};v.dir={1,0,0};v.speedValue=0;
 t.autoDrive.start(2);t.autoDrive.recovery=0;
 std::vector<vec2> behind={{-50,0},{-100,0}};
 bool hold=false;
 auto pilot=[&](){power=brake=steer=0;hold=false;t.pilot(v,bodies,.05f,rng,behind,0,0,power,brake,steer,hold);};
 bodies.clear();map.chunkAt(-55,0).boxes.clear();
 pilot();assert(steer==-1&&power>0&&!hold);
 t.autoDrive.legs=1;bodies.push_back({{-54,0,1.75f},{},.45f,&t});
 pilot();assert(hold&&brake==0);
 bodies.clear();pilot();assert(steer==1&&brake>0&&!hold);
 t.autoDrive.recovery=-1;t.autoDrive.joining=true;
 v.speedValue=8;v.pos={-11,0,1.75f};
 behind={{-50,0},{0,0},{0,100}};
 pilot();assert(power==0&&brake>0);
 std::cout<<"Forward lock, pedestrian veto, reverse lock and corner braking passed\n";
 std::cout<<"Detour and occupied crossing passed\n";
 std::cout<<"Signal sweep, stop dwell, vehicle/ped/wall and open reverse passed\n";
}
"""
src = Path("src/world/worldgen.cpp").read_text()
for signature in ["Signal WorldData::signalAt(", "ChunkData& WorldData::chunkAt("]:
    start = src.index(signature)
    test += src[start:src.index("\n}",start)+2]+"\n"
with tempfile.TemporaryDirectory() as folder:
    tmp = Path(folder)
    (tmp/"game").mkdir()
    (tmp/"game/vehicle.h").write_text(vehicle)
    (tmp/"main.cpp").write_text(test)
    subprocess.run(["c++","-std=c++20","-I"+folder,"-I"+sys.argv[1],"-Isrc",
                    str(tmp/"main.cpp"),"src/game/traffic.cpp","-o",str(tmp/"run")],check=True)
    subprocess.run([str(tmp/"run")],check=True)
