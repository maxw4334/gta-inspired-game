#include "game/traffic_hover.h"
#include <cassert>
#include <vector>
struct AI {
    traffic_debug::Reason stop_reason{};
    float stopped_seconds=0;
    bool enabled=true;
    int edge=0;
};
struct Car {
    unsigned id;
    float distance;
    Car bodyId()const{return *this;}
    unsigned GetIndexAndSequenceNumber()const{return id;}
};
struct Entry {Car* v;AI* ai;};
int main(){
    using namespace traffic_debug;
    AI a,b;
    Car first{7,4},second{19,9};
    std::vector<Entry> cars{{&second,&b},{&first,&a}};
    auto pick=[&](float depth){
        return hover(cars,[](Car c){return c.distance;},[=](float t){return t<=depth;});
    };
    for(int rate:{1,2,5}){
        a=AI{};
        for(int frame=0;frame<552/rate;frame++)
            for(int tick=0;tick<rate;tick++)sample(a,0,1.f/30,{"Yielding to Car",19});
        assert(pick(10).find(rate==5?"18.3s":"18.4s")!=std::string::npos);
    }
    auto line=pick(10);
    assert(line.find("Yielding to Car #19 | Car #7")!=std::string::npos);
    sample(a,0,0,{"Paused"});
    assert(line==pick(10)&&pick(3).empty());
    sample(a,0,.1f,{"Red light"});
    assert(pick(10).find("#19")==std::string::npos);
    sample(a,1,.01f,{});
    assert(pick(10)=="MOVING | Car #7");
    cars.back().ai=nullptr;
    assert(pick(10).empty());
}
