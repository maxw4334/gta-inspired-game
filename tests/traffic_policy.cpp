#include "game/traffic_policy.h"
#include "game/interaction.h"
#include <cassert>
using namespace commute;
int main(){
    assert(precedes({1,{0,-1},7},{1,{1,0},5}));
    assert(!precedes({1,{1,0},5},{1,{0,-1},7}));
    assert(precedes({1,{1,0},5},{2,{0,-1},7}));
    assert(control("all_way_stop")==3&&control("minor_stop")==2);
    assert(conflict({0,1},{5,1},{2,0},{2,3}));
    assert(!conflict({0,1},{5,1},{0,2},{5,2}));
    assert(swept(4,1,2,1,.4f,.4f,4));
    assert(!swept(8,0,2,1,.5f,.5f,4));
    assert(reversePedal(-1.34f)==0&&reversePedal(0)<=.18f);
    assert(schedule(0,8).site==Trip::Work&&schedule(0,18).site==Trip::Home);
    View v;
    v.add(1,2,3,0,0,10,8,"Exit blocked");
    v.add(1,2,3,1,0,10,12,"Exit blocked");
    v.add(1,3,2,0,10,10,0,"");
    auto& s=v.segments.at({1,2});
    assert(s.volume==2&&s.queued==2&&s.avg_wait==10&&s.flow_ratio==0);
    assert(v.segments.at({1,3}).flow_ratio==1&&v.delay(1,2)>v.delay(1,3));
    assert(v.junctions.at(3).top_reason=="Exit blocked");
    interaction::TapHold tap;
    using A=interaction::Action;
    assert(tap.tick(true,true,true,.01f)==A::Idle);
    assert(tap.tick(false,false,true,.1f)==A::Door);
    assert(tap.tick(true,true,true,.1f)==A::Idle);
    assert(tap.tick(false,true,true,.3f)==A::Use);
    assert(tap.tick(false,false,true,.1f)==A::Idle);
    assert(tap.tick(true,true,false,.1f)==A::Use);
    assert(tap.tick(true,true,true,.05f)==A::Idle);
    assert(tap.tick(false,true,false,.4f)==A::Idle);
    assert(tap.tick(false,false,true,.01f)==A::Idle);
    for(auto verb:{"order","shop","run on treadmill","train on heavy bag"}){
        assert(interaction::prompt("Y",verb,false,true)==std::string("Tap Y to drive / Hold Y to ")+verb);
        assert(interaction::prompt("Y",verb,false,false)==std::string("Press Y to ")+verb);
    }
    assert(interaction::prompt("Triangle","order",false,false)=="Press Triangle to order");
    assert(interaction::prompt("ENTER","order",true,false)=="Tap ENTER to order");
}
