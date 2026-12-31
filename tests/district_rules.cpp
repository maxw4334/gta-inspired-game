// From the repo root, C++20 with src, nlohmann and stb include directories.
// Link with builder/document.cpp and builder/district_runtime.cpp.
#include "builder/district_json.h"
#include <cassert>
#include <chrono>
#include <fstream>
#include <iostream>
using namespace builder;
std::string userDataPath(const char*){return "unused-test-path";}
bool loadGameFile(const char*,std::string&){return false;}
int main(){
    auto table=nlohmann::json::parse(std::ifstream("maps/port_solace/districts.json"));
    assert(table==nlohmann::json::parse(std::ifstream("data/map/port_solace/districts.json")));
    auto beach=districtRules(6);
    assert(beach.style=="Beachfront" && sandWeight(beach,12)==4 && sandWeight(beach,19)==2.5f && sandWeight(beach,1)<1);
    auto harbor=districtRules(4);int boxes=0;
    auto any=[](const Id&){return true;};
    for(int i=0;i<10000;i++){
        float t=(i+.5f)/10000;
        boxes+=chooseFill(harbor,t,any)=="containers";
        assert(chooseFill(harbor,t,[](auto& s){return s!="quay";})!="quay");
    }
    assert(boxes==800);
    beach.prefab_weights={{"tower",100},{"resort",1}};
    assert(chooseFill(beach,0,any)=="resort" && chooseFill(beach,.99f,any)=="resort");
    beach.exclude.insert("resort");assert(chooseFill(beach,.5f,any).empty());
    Document d; d.side=1;d.height={100};d.rgba={0,0,0,6};d.districts=table.get<std::vector<DistrictRow>>();
    Catalog c;c["dining"].placeable=true;
    Object o;o.id="pier";o.prefab="dining";o.position={7,1,3};
    o.features=readFeatures(nlohmann::json::parse(R"({"interior_type":"walkable_hero","roof_features":["terrace"],"boat_moorings":[{"id":"slip1","offset":[3,0,4],"yaw":90,"arrivals":{"start_minute":1080,"end_minute":60,"interval_minutes":30}},{"id":"visitors","offset":[0,0,2]}]})"));
    d.objects.push_back(o);
    Poi p{"p1","restaurant","Tide",{1,2,3}};p.features=o.features;d.pois.push_back(p);
    d.pois.push_back({"p2","mall","Arcade",{4,5,6}});
    auto root=std::filesystem::temp_directory_path()/("port-test-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    save(root,d,c);auto copy=load(root,c);
    assert(copy.objects[0].features==o.features && copy.pois[0].features==o.features && copy.pois[1].features.interior_type=="none");
    assert(copy.districts[4].prefab_weights==harbor.prefab_weights && copy.districts[4].exclude==harbor.exclude);
    int hits=0;visitSites(copy,"walkable_hero",[&](auto&,auto&,auto&){++hits;});assert(hits==2);
    std::vector<int> visits;
    auto record=[&](auto& berth,int64_t t){assert(berth.id=="slip1");visits.push_back(int(t));};
    arrivals(o.features,1079,1110,record);arrivals(o.features,1110,1500,record);
    assert(visits.size()==14 && visits.front()==1080 && visits.back()==1470);
    int calls=0;
    auto event=[&](const Id& id,const Transform& pose,const V3&,const Mooring&,int64_t minute){
        ++calls; assert(minute==1080);
        if(id=="pier")assert(pose.position[0]==12);
    };
    copy.overlay.transforms["pier"]={{12,0,0},{0,90,0}};
    diningArrivals(copy,1079,1080,event);assert(calls==2);
    copy.overlay.deleted.insert("pier");
    diningArrivals(copy,1079,1080,event);assert(calls==3);
    copy.objects[0].position[0]=12;
    placedArrivals(copy,1079,1080,event);assert(calls==4);
    auto reject=[](const char* s){try{readFeatures(nlohmann::json::parse(s));return false;}catch(const std::exception&){return true;}};
    assert(reject(R"({"interior_type":"invalid"})"));
    assert(reject(R"({"boat_moorings":[{"id":"a","offset":[1,2,3],"arrivals":{"start_minute":1,"end_minute":2,"interval_minutes":0}}]})"));
    assert(reject(R"({"boat_moorings":[{"id":"a","offset":[1,2,3]},{"id":"a","offset":[1,2,3]}]})"));
    std::filesystem::remove_all(root);
    std::cout<<"District, metadata and arrival tests passed\n";
}
