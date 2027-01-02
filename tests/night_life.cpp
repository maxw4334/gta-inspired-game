#include "game/night_life.h"
#include "game/density.h"
#include <cassert>
#include <string_view>
using namespace nightlife;
int main(){
    using S=std::string_view;
    Hours overnight{1260,300},day{480,1080},always{0,0,true};
    assert(!overnight.open(1259)&&overnight.open(1260)&&overnight.open(0)&&!overnight.open(300));
    assert(clerk(day,195,0).shuttered&&!clerk(day,195,0).greeting);
    assert(clerk(overnight,195,0).armsCrossed&&!clerk(always,316,0).armsCrossed);
    assert(soft(1.7f)&&soft(2.8f)&&!soft(2.81f)&&!soft(-1));
    assert(closePass(10,.4f,.7f,0)&&!closePass(10,.4f,.15f,0)&&!closePass(10,.2f,.6f,3));
    Voice v;
    assert(v.react(1,Zone::Harbor,Incident::ClosePass));
    auto prior=S(v.line);
    assert(!v.react(2,Zone::Coast,Incident::Brush));
    v.cooldown=0;assert(v.react(1,Zone::Harbor,Incident::ClosePass)&&prior!=v.line);
    Voice local,tourist;
    local.react(1,Zone::Coast,Incident::ClosePass);
    tourist.react(2,Zone::Coast,Incident::ClosePass);
    assert(S(local.who)=="Local"&&S(tourist.who)=="Tourist"&&S(local.line)!=tourist.line);
    assert(S(model(Zone::Harbor,true,5.27f,false,20))=="boxtruck");
    assert(S(model(Zone::Town,true,3.25f,false,29))=="boxtruck");
    assert(!model(Zone::Town,true,12,false,29));
    assert(!model(Zone::Coast,false,5,false,1,true,true,true));
    assert(S(model(Zone::Coast,false,5,true,1,true))=="golf_cart");
    assert(S(model(Zone::Coast,false,5,true,9))=="pickup");
    assert(S(model(Zone::Coast,false,5,true,9,false,false,true))=="pickup_boat_trailer");
    assert(S(model(Zone::Town,true,3,true,6,false,true))=="scooter");
    density::Slot seat{density::Activity::StoopHangout,0,0,0,0};
    assert(seat.reserve(1,5,30)&&!seat.reserve(2,10,30));
    assert(S(anchors[4].tag)=="VAGRANT");
}
