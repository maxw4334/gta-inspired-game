#include "game/payday_rules.h"
#include <cassert>
#include <fstream>
using namespace payday_rules;
int main(){
    Rules r(nlohmann::json::parse(std::ifstream("data/payday.json")));
    int charges=1;Run quiet;
    assert(!quiet.start(r,Method::EnterCode,charges));
    quiet.learn(Source::OfficeNote);assert(quiet.start(r,Method::EnterCode,charges));
    assert(quiet.tick(r,8)==0&&quiet.opened&&charges==1);
    Run run;assert(run.start(r,Method::PlantExplosive,charges)&&!charges);
    assert(run.tick(r,4)==95&&run.tick(r,1)==0);
    assert(run.collect(r,{100,0},false)&&run.beep>0&&run.recognition()>1);
    assert(run.collect(r,{200,4},true)&&run.sprint()<1&&!run.collect(r,{1,0},true));
    auto dropped=run.drop();assert(dropped&&dropped->key_valuables==4&&run.sprint()==1);
    run.vehicle_recognized=true;
    assert(!run.escape(r,7,false,true)&&!run.escape(r,1,true,true)&&!run.escape(r,5,false,true));
    assert(run.escape(r,5,false,true)==150&&run.escape(r,20,false,true)==0);
    assert(run.vehicle_recognized&&run.suspect_recognized);
    run.disguise();assert(!run.dyed&&run.vehicle_recognized);run.respray();assert(!run.vehicle_recognized);
    assert(run.fence(r,2)==80&&!run.fence(r,2));
    neighborhood::Player p;assert(run.pickup(r,p,false)&&!run.pickup(r,p,false)&&p.bag["sandwich"]==2);
    assert(run.pickup(r,p,true)&&p.tools.count("keycard"));
}
