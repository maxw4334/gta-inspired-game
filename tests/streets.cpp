#include "builder/streets.h"
#include "game/dispatch_radio.h"
#include <cassert>
#include <fstream>
#include <iostream>
using namespace builder;
int main(){
    Document d;Catalog c;
    d.side=1;d.height={0};d.rgba={0,0,0,0};
    DistrictRow district{};district.name="Test";district.id="test";d.districts={district};
    d.nodes={{"a",{0,0,0}},{"b",{150,0,0}},{"c",{300,0,0}},{"d",{450,0,0}}};
    Road ab{"ab","a","b",{50,0,0},{100,0,0}};
    Road bc{"bc","b","c",{200,0,0},{250,0,0}};
    Road cd{"cd","c","d",{350,0,0},{400,0,0}};
    d.roads={ab};repairStreets(d);
    auto id=d.roads.front().street_id;
    History h(d,c,{});
    assert(h.edit({{},Record(bc)}));
    assert(h.edit({{},Record(cd)}));
    assert(d.streets.size()==1);
    assert(h.ReplaceRoadSegment("ab","highway"));
    assert(!d.streets.at(id).route_code.empty());
    assert(h.undo());
    assert(h.renameStreet(id,"Ocean","Drive"));
    assert(h.ReplaceRoadSegment("ab","parking4"));
    assert(d.streets.at(id).display_name=="Ocean Drive");
    assert(h.edit({Record(d.roads[1]),{}}));
    assert(!d.streetGaps.empty());
    assert(h.undo()&&d.roads.at(1).street_id==id);
    auto split=d;
    split.nodes.push_back({"m",{225,0,0}});
    split.roads[1]={"bm","b","m",{175,0,0},{200,0,0}};
    split.roads.push_back({"mc","m","c",{250,0,0},{275,0,0}});
    repairStreets(split,&d);
    assert(split.roads.back().street_id==id&&split.streetGaps.empty());
    StreetIndex index;index.bind(split);
    assert(index.nearest({229,0,0})->display_name=="Ocean Drive");
    nlohmann::json j;std::ifstream("data/streets.json")>>j;index.load(j);
    for(auto& e:index.spans)assert(index.nearest(e.a));
    assert(index.nearest({1625,2,-640})->display_name=="Executive Aviation Drive");
    dispatch::Radio q;
    using dispatch::Cue;
    auto street=[](){return "s5";};
    auto yes=[](){return true;};
    auto finish=[&]{q.lineEnded();assert(!q.replyDue(.2f));assert(q.replyDue(.13f));q.lineEnded();};
    q.observe(true,true,64,.1,1,street);
    assert(q.begin(yes)->cue==Cue::Sight);
    q.observe(true,false,0,4,1,street);
    q.observe(false,false,0,.1,1,street);
    q.roadblock(5,"s8");
    assert(!q.allowBullhorn()&&!q.begin(yes));
    finish();
    assert(q.begin(yes)->cue==Cue::Lost);finish();
    assert(q.begin(yes)->agency=="county_sheriff");finish();
    assert(!q.begin(yes)&&q.allowBullhorn());
    q.observe(true,true,62,.1,1,street);
    assert(!q.begin([]{return false;}));
    q.observe(true,true,65,.1,1,street);
    assert(!q.begin(yes));
    q.observe(true,true,88,.1,1,street);
    assert(q.begin(yes)->mph==80);finish();
    std::cout<<"Streets and dispatch OK\n";
}
