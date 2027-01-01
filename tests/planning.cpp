#include "builder/planning.h"
#include <cassert>
#include <iostream>
#include <chrono>
using namespace builder;
using namespace builder::planning;
int main(){
    Document d;Catalog c;
    d.side=1;d.height={0};d.rgba={0,0,0,0};
    DistrictRow district{};district.name="Test";district.id="test";d.districts={district};
    d.psia=R"({"test":1})";
    std::shared_ptr<const Bake> plan;
    bool accept=true;
    History h(d,c,[&](auto&,const Rebuild& r){
        assert(r.plan&&(r.dirty&Traffic)&&(r.dirty&Parking));
        if(accept)plan=r.plan;
        return accept;
    });
    Path table="data/intersections.json";
    for(Id type:{"diamond","highway_t","roundabout_s","roundabout_m","roundabout_l"}){
        std::cout<<type<<std::endl;
        assert(h.Stamp(table,type,"x",{0,0,0},{},1,23));
        if(type.starts_with("round")){
            auto& ring=plan->rings.at("x.hub");
            assert(ring.size()==4&&ring[3].next==0&&!ring[0].mayEnter(2,true));
        }else{
            assert(d.roads.size()==(type=="diamond"?10:9));
            int barrels=0,gantries=0,posts=0;
            for(auto& x:plan->roadside.at("x.west")){
                barrels+=x.kind=="yellow_barrel"&&x.smashable;
                posts+=x.kind=="orange_delineator"&&x.smashable;
                gantries+=x.kind=="exit_gantry";
            }
            assert(barrels>=3&&posts>=4&&gantries==1);
            assert(!plan->whiteStopBars.at("x.south").empty());
            int yield=0;
            for(auto& t:plan->turns.at("x.west"))yield+=t.rule==coupling::Control::Yield;
            assert(yield==1);
            for(auto& t:plan->turns.at("x.south"))assert(t.rule==coupling::Control::Light);
            assert(!plan->junctions.at("x.south").curbs.empty());
        }
        assert(h.undo()&&d.roads.empty()&&d.nodes.empty());
        assert(h.redo()&&h.undo());
    }
    assert(h.Stamp(table,"causeway_toll","p",{}));
    assert(plan->tolls.size()==1);
    auto lanes=plan->tolls.begin()->second;int wallet=8;
    assert(lanes.size()==4&&lanes[0].enter(wallet,false)==TollLane::Through);
    assert(lanes[1].enter(wallet,false)==TollLane::GateStrike&&wallet==8);
    assert(lanes[1].enter(wallet,true)==TollLane::Paid&&wallet==5);
    assert(h.undo()&&h.redo()&&h.undo());
    d.nodes={{"a",{0,0,0}},{"b",{150,0,0}},{"c",{150,0,100}}};
    d.roads={{"ab","a","b",{50,0,0},{100,0,0}},{"bc","b","c",{150,0,33},{150,0,66}}};
    History g(d,c,[&](auto&,const Rebuild& r){plan=r.plan;return accept;});
    assert(g.Stamp(table,"roundabout_m","q",{},"b")&&plan->rings.at("b").size()==3&&g.undo());
    assert(g.Stamp(table,"diamond","i",{},"a")&&g.undo());
    assert(!g.Stamp(table,"diamond","crossing",{50,0,30}));
    assert(!g.Stamp(table,"diamond","bad",{},"missing"));
    assert(!g.ReplaceRoadSegment("ab","unknown"));
    assert(!g.ReplaceRoadSegment("absent","street"));
    assert(!g.Stamp(table,"roundabout_l","bad",{},"a",.1f));
    auto before=d.roads;
    accept=false;assert(!g.ReplaceRoadSegment("ab","parking4")&&d.roads==before);
    accept=true;assert(g.ReplaceRoadSegment("ab","parking4"));
    auto& section=plan->sections.at("ab");
    assert(section.end>0&&!section.stalls.empty());
    for(auto& s:section.stalls)assert(s.at.x<150-section.end);
    assert(g.undo()&&d.roads==before&&g.redo());
    assert(g.ReplaceRoadSegment("ab","asym21")&&plan->sections.at("ab").reverse==1);
    assert(plan->sections.at("ab").stalls.empty());
    PolygonArea a{"lot","parking",snapEntrance(d,"ab",{25,9}),{{0,10},{50,10},{50,30},{30,30},{30,60},{0,60}}};
    assert(g.edit({{},Record(a)}));
    auto& lot=plan->lots.at("lot");
    assert(std::abs(lot.entrance[0]-25)<.01&&!lot.items.empty());
    for(auto& p:lot.items)assert(contains(a,p.at,2.95f));
    for(Id kind:{"salvage","container","beach","park","plaza","apron"}){
        auto b=a;b.kind=kind;
        assert(g.edit({Record(a),Record(b)})&&g.undo());
    }
    auto shell=a;shell.surface="unpaved_shell_lot";
    auto coastal=generate(d,shell);bool tracks=false,unmarked=false;
    for(auto& x:coastal.items){
        assert(x.kind!="stall");tracks|=x.kind=="tire_track_apron";unmarked|=x.kind=="unmarked_stall";
    }
    assert(tracks&&unmarked);
    auto bad=a;std::swap(bad.boundary[1],bad.boundary[2]);
    assert(!g.edit({Record(a),Record(bad)}));
    try{check(d,bad);assert(false);}catch(const std::invalid_argument&){}
    auto path=std::filesystem::temp_directory_path()/("planning-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    save(path,d,c);auto copy=load(path,c);
    assert(copy.psia==d.psia&&copy.roads==d.roads&&copy.polygon_areas.at(0).boundary==a.boundary);
    std::filesystem::remove_all(path);
    auto m=preview({},{3,12,4},10,crossing({0,4,0},{10,4,0},{5,0,-5},{5,0,5}));
    assert(m.length==13&&m.run==5&&m.deltaY==12&&m.grade==240&&m.gradeWarning&&m.clearanceWarning);
    assert(preview({},{}).gradeWarning&&!preview({},{0,-1,10}).gradeWarning);
    std::cout<<"Planning OK\n";
}
