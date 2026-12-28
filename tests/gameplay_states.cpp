// c++ -std=c++20 -Isrc tests/gameplay_states.cpp && ./a.out
#include "game/car_security.h"
#include "game/auto_drive.h"
#include "game/injury_ai.h"
#include <cassert>
struct LegacyPed {
    float lame[2]{}, numb[2]{}, pain=0, health=100;
    int copMove=3;
    bool aiming=true;
    struct {float reload=0;} pose;
};
struct NewPed : LegacyPed {};
struct State { bool canSprint, injuredLeg, downed, bothLegs, injuredGunArm; float aimSway; };
State injuryState(const NewPed&) { return {false,true,false,true,true,0.7f}; }
int main() {
    using namespace theft;
    Attempt a;
    a.begin(7,Level::Tracker,true);
    assert(!a.door(8,false,false,true) && a.stage==theftStage::Door);
    assert(!a.door(1,true,false,true));
    assert(!a.door(2,false,false,false) && a.stage==theftStage::Cancelled);
    a.begin(7,Level::Tracker,true);
    assert(a.door(0.5f,false,true,true) && a.loud);
    a.cabin(10,false,true); assert(a.active);
    a.cabin(0,true,true); assert(a.stage==theftStage::Done);
    a.begin(8,Level::Locked,false);
    assert(a.door(3,true,false,true) && !a.loud);
    a.cabin(1,true,true); assert(a.active);
    a.cabin(1,true,false); assert(!a.active);
    Security sec;
    sec.devices.push_back(Device{8});
    auto& d=sec.devices.back();
    d.arm(false); d.tick(8,true,0.f);
    assert(!d.ping && sec.tracked(8));
    d.arm(true); d.tick(4.95f,true,0.f); assert(!d.ping);
    d.tick(0.1f,true,11.f); assert(!d.ping && d.progress==0);
    d.tick(5,true,3.f); assert(d.ping && sec.tracked(8));
    d.tick(4,true,0.f); d.tick(2,false,0.f); assert(!d.ping && !d.progress);
    assert(sec.strip(8) && !sec.strip(8)); d.tick(6,true,0.f); assert(!d.ping);
    autoDriveState gps;
    gps.start(1); assert(gps.cruise()<1);
    gps.start(2); assert(gps.cruise()==1);
    gps.start(3); assert(gps.cruise()>1);
    assert(!gps.takeControl(0,0.1f,0,false));
    gps.start(1); assert(!gps.takeControl(0,0,0.1f,false));
    gps.start(1); assert(!gps.takeControl(1,0,0,false));
    assert(gps.approach(3)==0 && gps.approach(10)>0);
    LegacyPed p; p.pain=.2f;
    { injury_ai::Movement<LegacyPed> guard{p,injury_ai::read(p)}; }
    assert(p.copMove==1);
    p.lame[0]=1; p.numb[1]=2;
    { injury_ai::Movement<LegacyPed> guard{p,injury_ai::read(p)}; }
    assert(p.copMove==2 && !p.aiming && p.pose.reload<0);
    NewPed q; assert(injury_ai::read(q).down && injury_ai::read(q).sway==0.7f);
}
