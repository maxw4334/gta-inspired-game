#include "game/city_config.h"
#include <cassert>
#include <fstream>
#include <iostream>
std::string data(const char* path){std::ifstream f(path);return {std::istreambuf_iterator<char>(f),{}};}
int main(){
    using namespace city;
    auto fleet=data("data/vehicles.json"),sites=data("data/venues.json"),guns=data("data/weapons.json");
    Config c=load(fleet,sites,guns);
    assert(c.weights.size()==6 && c.choose(0,0) && !c.choose(0,99));
    auto invalid=nlohmann::json::parse(guns);
    invalid["weapons"][1]["damage"]=9; invalid["weapons"][8]["interval"]=0;
    try{load(fleet,sites,invalid.dump());assert(false);}catch(const std::invalid_argument&){}
    assert(WEAPONS[1].damage==47);
    assert(!condition(true,true,2.2f,8,1,9));
    assert(condition(true,true,fiveMph,0,0,9) && condition(false,true,0,0,0,9) && condition(true,false,0,0,0,9));
    Run r;assert(!r.advance(1,true,2,Beat::Travel));r.advance(1,false,2,Beat::Travel);
    assert(r.elapsed==0 && r.advance(2,true,2,Beat::Travel));
    int money=50;float hp=10;
    auto v=c.venue;Order order;
    order.use(v,v.sample(5),0,money,hp);assert(money==50);
    order.use(v,v.sample(1),0,money,hp);order.tick(1,false);assert(!order.ttl);
    order.use(v,v.sample(1),0,money,hp);order.use(v,v.sample(5),0,money,hp);
    order.use(v,v.sample(5),0,money,hp);assert(money==38 && hp==55);
    Training t;t.tick(3,1,true);t.tick(3,0,false);assert(!t.cardio);
    assert(t.tick(6,2,true) && t.boxing==1 && !t.tick(6,2,true));
    assert(notice(11,0,0,false,true,false) && !notice(11,0,0,false,false,false));
    assert(notice(8,1,.5f,true,false,false) && notice(4,0,0,false,false,true));
    std::cout<<"City tests passed\n";
}
