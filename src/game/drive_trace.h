#pragma once
#include <cmath>
#include <cstdint>
#include <fstream>
#include <iomanip>
#include <locale>
#include <string>

// Developer-only. Replay feeds the same frame intervals into the fixed-step
// accumulator. Compare each physics tick, even on frames with multiple steps.
struct DriveTrace {
    std::ifstream src;
    std::ofstream tape, csv;
    bool active=false, playing=false, failed=false, ended=false;
    uint64_t frames=0, ticks=0, drift=0, signature=0;
    bool open(const char* record, const char* replay) {
        if (!record && !replay) return true;
        if ((record && replay) || !*(record ? record : replay)) return false;
        playing = replay != nullptr;
        std::string base(playing ? replay : record);
        src.imbue(std::locale::classic()); tape.imbue(std::locale::classic()); csv.imbue(std::locale::classic());
        if (playing) {
            src.open(base+".bkr");
            std::string magic;
            if (!(src >> magic) || magic!="BREAKAWAY1") return false;
        } else {
            if (std::ifstream(base+".bkr") || std::ifstream(base+".csv")) return false;
            tape.open(base+".bkr");
            if (!(tape<<"BREAKAWAY1\n"<<std::setprecision(9))) return false;
        }
        csv.open(base+(playing ? ".rerun.csv" : ".csv"));
        csv<<"tick,frame,frame_ms,id,role,x,y,z,fx,fz,vx,vy,vz,mps,gas,brake,steer,handbrake,impact_g,net_Ns,contact_mps,state,edge,to,lane,blocked_s,limit_mps,width,length";
        for(int i=0;i<4;++i) csv<<",contact"<<i<<",slide"<<i<<",compression_m"<<i;
        csv<<'\n'<<std::setprecision(7);
        active=csv.good(); return active;
    }
    template<class A,class D> bool frame(A& a,D& device,float& dt) {
        if (failed) return false;
        int dev=int(device);
        uint64_t mask=0;
        bool* flags[] = {
            &a.sprint,
            &a.handbrake,
            &a.horn,
            &a.fire,
            &a.aim,
            &a.radioPressed,
            &a.radioHeld,
            &a.signalLeft,
            &a.signalRight,
            &a.lookBehind,
            &a.jumpPressed,
            &a.enterExitPressed,
            &a.cameraPressed,
            &a.pausePressed,
            &a.mapPressed,
            &a.fpsTogglePressed,
            &a.timeSkip,
            &a.resetVehiclePressed,
            &a.anyPressed,
            &a.menuUp,
            &a.menuDown,
            &a.menuLeft,
            &a.menuRight,
            &a.confirm,
            &a.back,
            &a.pointerPressed,
            &a.coverPressed,
            &a.firePressed,
            &a.weaponNext,
            &a.weaponPrev,
            &a.reloadPressed,
            &a.choiceA,
            &a.choiceB
        };
        float* values[]={&a.move.x,&a.move.y,&a.lookDelta.x,&a.lookDelta.y,
            &a.lookStick.x,&a.lookStick.y,&a.throttle,&a.brake,&a.steer,&a.pointerPos.x,&a.pointerPos.y};
        if (playing) {
            std::string tag;
            if (!(src>>tag)) { failed=true; return false; }
            if(tag=="END") {
                uint64_t f,t;
                ended=true;
                failed=!(src>>f>>t) || f!=frames || t!=ticks;
                return false;
            }
            if(tag!="F" || !(src>>dt>>dev>>mask>>a.weaponSlot) || !(dt>=0 && dt<=.1f) ||
               dev<0 || dev>2 || a.weaponSlot < -1 || a.weaponSlot>5) { failed=true; return false; }
            for(auto v:values) if (!(src>>*v) || !std::isfinite(*v)) { failed=true; return false; }
            device=D(dev);
            for(auto b:flags) { *b=bool(mask&1); mask>>=1; }
        } else {
            unsigned i=0;
            for(auto b:flags) mask|=uint64_t(*b)<<i++;
            tape<<"F "<<dt<<' '<<dev<<' '<<mask<<' '<<a.weaponSlot;
            for(auto v:values) tape<<' '<<*v;
            tape<<'\n';
        }
        ++frames;
        return true;
    }
    void beginTick() { ++ticks; signature=0; }
    void mix(uint32_t n) { signature=signature*1000003ULL+n; }
    void sample(float n) { mix(uint32_t(std::llround(double(n)*1000))); }
    void endTick() {
        if (playing) {
            char tag; uint64_t ref;
            if (!(src>>tag>>ref) || tag!='T') failed=true;
            else if (!drift && signature!=ref) drift=ticks;
        } else tape<<"T "<<signature<<'\n';
        if(!csv || (!playing && !tape)) failed=true;
    }
    void finish() {
        if(playing && !ended) failed=true;
        if(!playing) { tape<<"END "<<frames<<' '<<ticks<<'\n'; tape.close(); failed|=!tape.good(); }
        csv.close(); failed|=!csv.good();
    }
};
