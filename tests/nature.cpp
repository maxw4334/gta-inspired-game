#include "builder/nature.h"
#include <cassert>
#include <fstream>
using namespace builder::nature;
int main(){
    J j;std::ifstream("maps/port_solace/water_bodies.json")>>j;
    j["bodies"].push_back(J::parse(R"({"id":"marsh","type":"polygon","preset":"marsh_tannic","surface_y":2,"max_depth":2,"nodes":[[-2044,-2044],[-2020,-2044],[-2020,-2020],[-2044,-2020],[-2044,-2044]]})"));
    World w(j);
    auto dry=[](P,float y,float){return y>4||y< -2;};
    assert(w.GetWaterSurfaceAt(-2032,2,-2032,0,dry).boat());
    assert(w.GetWaterSurfaceAt(-2032,2,-2032,1.5,dry).wade());
    assert(w.GetWaterSurfaceAt(-2032,2,-2032,1,dry).swim());
    assert(!w.GetWaterSurfaceAt(-2032,6,-2032,0,dry).depth);
    assert(!w.GetWaterSurfaceAt(100,-4,100,-6,dry).depth);
    assert(w.GetWaterSurfaceAt(100,0,100,-6,dry).boat());
    auto b=parse(J::parse(R"({"id":"channel","type":"spline","preset":"canal_murky","boat_channel":true,"nodes":[{"x":0,"z":0,"surface_y":2,"depth":2,"width":12,"flow_speed":1},{"x":20,"z":0,"surface_y":1,"depth":1.6,"width":10,"flow_speed":2}]})"));
    auto a=shape(b,{10,0});assert(a.channel&&a.flow.x==1.5f&&a.surface==1.5f);
    assert(navigable(b,{},[](P,float){return 7;}));
    assert(!navigable(b,{},[](P p,float){return p.x==10?4:7;}));
    assert(!navigable(b,{7},[](P,float){return 10;}));
    struct Doc{int side=10;std::vector<uint16_t> height=std::vector<uint16_t>(100,33068);std::vector<uint8_t> rgba=std::vector<uint8_t>(400,9);} d;
    auto old=d;auto delta=carve(d,w.bodies[0],dry);
    auto ground=[&](P p){return (int(d.height.at(int((p.z+2048)/4)*10+int((p.x+2048)/4)))-32768)*.01f;};
    auto brush=[&](bool channel){return scatter("glades_marsh",47,{-2032,-2032},3,100,true,ground,
        [](P p){return p.x< -2032;},[&](P){Sample s;s.depth=.3f;s.channel=channel;return s;});};
    assert(brush(true).empty());Forest f;auto add=brush(false);assert(!add.empty());
    stroke(f,add,true);assert(encode(decode(encode(f)))==encode(f));
    delta.apply(d,f,true,ground);assert(d.height[44]==32768&&d.rgba[179]==9);
    assert(f.begin()->second.begin()->second.front().y==0);
    delta.apply(d,f,false,ground);assert(d.height==old.height&&d.rgba==old.rgba&&encode(f)==encode(add));
    stroke(f,add,false);assert(f.empty());
}
