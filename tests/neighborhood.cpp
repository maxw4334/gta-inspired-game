#include "game/city_config.h"
#include "airport/operations.h"
#include <cassert>
#include <fstream>
#include <iostream>
using namespace neighborhood;
std::string data(const char* name){
    std::ifstream f(name);return {std::istreambuf_iterator<char>(f),{}};
}
int main(){
    auto doc=data("data/venues.json");
    auto config=city::load(data("data/vehicles.json"),doc,data("data/weapons.json"));
    auto& v=config.venue;
    auto loop=nlohmann::json::parse(doc).at("drive_thru");
    assert(v.cardio.x==1603&&v.bag.x==1607&&v.cardio.z==-1082&&v.bag.z==-1082);
    assert(v.sample(0).x==1570&&v.sample(6).x==1540);
    for(int i:{1,5}){
        auto p=v.sample(i),q=v.sample(i+.01f);
        auto mark=loop.at(i==1?"speaker":"pickup");
        float x=mark[0],z=mark[1];
        assert(x==(i==1?1565.4f:1546.f)&&z==-1085);
        assert((q.x-p.x)*(z-p.z)-(q.z-p.z)*(x-p.x)<0);
    }
    for(float dt:{1.f/60,1.f/12,10.f}){
        float t=0;int stops=0;
        while(t<6){float next=v.advance(t,dt);assert(next>t);
            if(next==1||next==5)assert(next==(++stops==1?1:5));
            t=next;
        }
        assert(stops==2);
    }
    float t=0,wait=0;
    assert(!v.queueStep(t,wait,.25f,false)&&t==0);
    for(float target:{1.f,5.f}){
        while(t<target)assert(v.queueStep(t,wait,.25f,true));
        assert(t==target&&wait==5);
        for(int i=0;i<20;i++)assert(!v.queueStep(t,wait,.25f,true));
        assert(t==target&&wait==0&&!v.queueStep(t,wait,.25f,false));
    }
    auto& c=config.places;
    assert(c.lanes.at("redeye")&&!c.lanes.at("gas_mart_diner"));
    assert(c.bays.size()==52&&c.smokeZ("mid",4)<0&&c.smokeZ("sedan",4)>0);
    assert(c.weapons.at("melee").at(0)==0&&c.weapons.at("heavy").size()==2);
    assert(c.allows(c.servicePois.at("poi10"),"quick_sale",true,true,true));
    assert(!c.allows("pay_n_spray","quick_sale",true,false,true)&&!c.allows("garage","repair"));
    auto bank=c.bankPois.at("poi24");
    Player p;
    assert(!p.take(c,bank,"safe"));p.tools.insert("dye_pack_jammer");
    assert(p.take(c,bank,"safe")&&!p.take(c,bank,"safe")&&p.take(c,bank,"cash_drawer"));
    assert(p.proceeds["marked_bills"]==1400);
    int money=40;
    assert(p.reveal(c,"scrap")&&!p.reveal(c,"scrap"));
    assert(p.toggle(c,"hat")&&p.toggle(c,"hat")&&p.toggles.empty());
    assert(!p.buy(c,"coffee",money,true)&&p.buy(c,"coffee",money));
    assert(!p.use(c,"EAT")&&p.use(c,"DRINK")&&p.buy(c,"coffee",money,true)&&money==34);
    assert(p.use(c,"PUT DOWN")&&p.buy(c,"chips",money)&&p.use(c,"THROW"));
    assert(p.buy(c,"candy",money)&&p.use(c,"STOW"));p.quick[1]="candy";
    assert(p.quickUse(c,1)&&!p.quickUse(c,1)&&!p.quickUse(c,2));
    assert(p.sit(c,"stool_1",false)&&p.play(c,"pool_table",money,true));
    assert(c.arrival(1080)&&!c.arrival(1380)&&c.conversation(1110,2,0)&&!c.conversation(600,2,0));
    p.tick(100);assert(p.buffs.empty());
    Social s;
    assert(s.tick(0,true,false,false)==State::Defuse&&s.customerLine());
    assert(s.tick(3,true,false,false)==State::Warn&&s.tick(4,true,false,false)==State::Escort);
    assert(s.tick(5,false,true,false)==State::Browse);
    for(float dt:{0,3,4,10})s.tick(dt,true,false,false);
    assert(s.state==State::Report);
    Social driver;assert(!driver.collision(7,true,true,8,1)&&driver.collision(7,true,true,0,1));
    assert(driver.tick(1,false,false,false,Reply::Defuse)==State::BackOff);
    assert(warning(4,0.1f,3,true)==1&&warning(8,.1f,4,true)==2&&!warning(8,.1f,0,true));
    auto patch=roadside(.6f,.4f);
    assert(patch.health==.8f&&patch.wear<.2f&&patch.fee>240&&!roadside(.85f,0).fee);
    psia::GateAssist g;
    assert(g.reverseSpeed(1711.8f,0)==0&&g.reverseSpeed(1715,3)==3&&g.reverseSpeed(1775,20)==0);
    std::cout<<"Neighborhood OK\n";
}
