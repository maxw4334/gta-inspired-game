// Run in an empty test directory.
#include "game/drive_trace.h"
#include <cassert>
struct Pair { float x=0,y=0; };
struct Controls {
    Pair move,lookDelta,lookStick,pointerPos;
    float throttle=0,brake=0,steer=0;
    int weaponSlot=-1;
    bool sprint=false,
        handbrake=false,
        horn=false,
        fire=false,
        aim=false,
        radioPressed=false,
        radioHeld=false,
        signalLeft=false,
        signalRight=false,
        lookBehind=false,
        jumpPressed=false,
        enterExitPressed=false,
        cameraPressed=false,
        pausePressed=false,
        mapPressed=false,
        fpsTogglePressed=false,
        timeSkip=false,
        resetVehiclePressed=false,
        anyPressed=false,
        menuUp=false,
        menuDown=false,
        menuLeft=false,
        menuRight=false,
        confirm=false,
        back=false,
        pointerPressed=false,
        coverPressed=false,
        firePressed=false,
        weaponNext=false,
        weaponPrev=false,
        reloadPressed=false,
        choiceA=false,
        choiceB=false;
};
int main(){
    for(int run=0;run<3;run++){
        DriveTrace t;
        assert(t.open(run?nullptr:"trip",run?"trip":nullptr));
        for(int i=0;i<60;i++){
            Controls a;
            int dev=0;
            float dt=0;
            if(!run){
                dev=2; dt=.01666f; a.throttle=i*.01f; a.choiceB=true;
                a.handbrake=i==10; a.move.x=-.98f;
            }
            assert(t.frame(a,dev,dt));
            assert(dev==2 && dt==.01666f && a.throttle==i*.01f && a.move.x==-.98f);
            assert(a.choiceB && a.handbrake==(i==10) && !a.fire);
            for(int k=0;k<i%3;k++) {
                t.beginTick(); t.sample(a.throttle);
                t.mix(run==2 && t.ticks==17); t.endTick();
            }
        }
        if(run) { Controls a; int d=0; float dt=0; assert(!t.frame(a,d,dt)); }
        t.finish();
        assert(!t.failed && t.ticks==60 && t.drift==(run==2?17:0));
    }
    DriveTrace clash;
    assert(!clash.open("trip",nullptr));
    std::ofstream("bad.bkr")<<"BREAKAWAY1\nF -1";
    DriveTrace bad;
    assert(bad.open(nullptr,"bad"));
    Controls a; int d=0; float dt=0;
    assert(!bad.frame(a,d,dt) && bad.failed);
}
