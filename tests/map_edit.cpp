// Run from repository root, linked with src/builder/document.cpp
#include "builder/map_edit.h"
#include <cassert>
#include <fstream>
#include <nlohmann/json.hpp>
using namespace builder;
int main(){
    Document d;
    d.side=1;d.height={0};d.rgba={0,0,0,0};
    d.districts.push_back({"district","Test",0});
    Catalog c;
    for(auto name:{"port.structure","port.crate","port.prop"}){
        c[name].id=name;
        Object o{name,name};o.baked=true;
        d.objects.push_back(o);
    }
    auto roads=nlohmann::json::parse(std::ifstream("maps/port_solace/roads.json"));
    for(auto& n:roads["nodes"])d.nodes.push_back({n.at("id"),n.at("position"),n.at("control")});
    for(auto& e:roads["edges"])d.roads.push_back({e.at("id"),e.at("a"),e.at("b"),e.at("c1"),e.at("c2")});
    auto node=[&](Id id){
        for(auto& n:d.nodes)if(n.id==id)return n;
        throw std::runtime_error(id);
    };
    auto bridge=node("n343");
    auto round=bridge;round.junction="Roundabout";
    auto entries=ring(d,round);
    assert(entries.size()==3);
    for(size_t i=0;i<3;i++){
        auto e=entries[i];
        assert(e.next==(i+1)%3 && e.position[1]==7);
        assert(!e.mayEnter(1,true)&&!e.mayEnter(4,false)&&e.mayEnter(4,true));
    }
    auto beach=node("n290");beach.junction="Roundabout";
    try{ring(d,beach);assert(false);}catch(const std::invalid_argument&){}
    bool accept=false;
    History h(d,c,[&](auto&,const Rebuild& r){
        assert((r.dirty&(Parking|Collision|Visual))==(Parking|Collision|Visual));
        return accept;
    });
    assert(!h.DeleteObject("port.prop")&&d.overlay.deleted.empty());
    accept=true;
    assert(h.edit({Record{bridge},Record{round}}));
    assert(h.MoveObject("port.structure",{10,0,10},{0,90,0}));
    assert(h.BulldozeRegion({-1,-1,1,1},Containers|Structures));
    assert(d.overlay.deleted.size()==1&&!resolved(d,d.objects[1]));
    assert(h.undo()&&d.overlay.deleted.empty()&&h.redo());
    assert(h.DeleteObject("port.structure")&&h.undo());
    assert(resolved(d,d.objects[0])->rotation[1]==90);
    auto path=std::filesystem::temp_directory_path()/"breakaway-map-edit-test";
    if(!std::filesystem::create_directory(path))throw std::runtime_error("Test path exists");
    save(path/"map",d,c);
    auto copy=load(path/"map",c);
    assert(copy.overlay.deleted==d.overlay.deleted);
    assert(resolved(copy,copy.objects[0])->position[0]==10);
    assert(copy.nodes.at(343).junction=="Roundabout");
    std::filesystem::remove_all(path);
}
