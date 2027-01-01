#pragma once
#include "layout.h"
#include <algorithm>
#include <cmath>
#include <array>

namespace psia {
// Nose faces -X. Reverse along +X to the taxi aisle. Heading from +Z, radians.
struct GateAssist {float pushback_heading=1.57079633f, clearX=1775;
    float reverseSpeed(float x,float seconds)const{
        return std::min({3.f,std::max(0.f,seconds*1.5f),std::sqrt(2.f*std::max(0.f,clearX-x))});
    }
};
enum class Alarm { None, Warn, Wanted };
struct Security {
    float exposure=0;
    bool reported=false;
    Alarm tick(float dt,float x,float y,float z,bool cleared,bool service) {
        if(cleared || service || y>16 || y<0 || x<zone[0].x || x>zone[1].x ||
           z<zone[0].z || z>zone[2].z) { *this={}; return Alarm::None; }
        bool first=exposure==0;
        exposure+=std::max(0.f,dt);
        if(!reported && exposure>=8){reported=true;return Alarm::Wanted;}
        return first && dt>0 ? Alarm::Warn : Alarm::None;
    }
};
enum Phase { Off, Final, Landing, Exit, Inbound, Dock, Dwell, Push, Outbound, Hold, LineUp, Roll, Climb };
struct Flight {
    int pad=0;
    Phase phase=Off;
    float x=0,z=0,y=2.1f,yaw=0,wait=0;
    bool boardable() const {return phase>=Landing && phase<=Roll;}
    bool runway() const {return (phase>=Final && phase<=Exit) || phase>=LineUp;}
    void start(int slot){
        *this={}; pad=slot; phase=Final; x=1920; z=-2050; y=40;
    }
    void step(float dt,bool clearance){
        const Pad p=pads[pad];
        const bool heavy=p.kind==4;
        auto go=[&](float X,float Z,float Y,float speed,Phase next){
            float dx=X-x,dz=Z-z,d=std::hypot(dx,dz);
            if(d>.001f && phase!=Push) yaw=std::atan2(dx,dz);
            float t=d<.001f?1.f:std::min(1.f,dt*speed/d);
            x+=dx*t; z+=dz*t; y+=(Y-y)*t;
            if(t==1)phase=next;
        };
        switch(phase){
        case Final:go(1920,-1460,2.1f,heavy?71:52,Landing);break;
        case Landing:go(1920,-315,2.1f,std::sqrt(64+(heavy?4.3f:2.3f)*std::max(0.f,-315-z)),Exit);break;
        case Exit:go(1825,-315,2.1f,8,Inbound);break;
        case Inbound:go(1825,p.z,2.1f,10,Dock);break;
        case Dock:go(p.x,p.z,2.1f,5,Dwell);wait=heavy?65:40;break;
        case Dwell:wait-=dt;if(wait<=0)phase=Push;break;
        case Push:go(1775,p.z,2.1f,3,Outbound);break;
        case Outbound:go(1775,-1565,2.1f,10,Hold);break;
        case Hold:go(hold[0].x,hold[0].z,2.1f,7,clearance?LineUp:Hold);break;
        case LineUp:go(1920,-1565,2.1f,6,Roll);break;
        case Roll:go(1920,heavy?-640:-1220,2.1f,std::sqrt(36+(heavy?5.5f:7.5f)*(z+1565)),Climb);break;
        case Climb:go(1920,100,156,heavy?94:82,Off);break;
        default:break;
        }
    }
};
struct Dispatch {
    // Keep the entire movement area exclusive. Static stands 0,2,3 are outside
    // the moving gate envelopes. One delayed departure delays the next arrival.
    Flight active;
    float due=5;
    int sequence=0;
    void transfer(){active={};due=120;}
    void tick(float dt,bool blocked){
        if(!(dt>0) || !std::isfinite(dt))return;
        if(active.phase==Off){
            due-=dt;
            if(due<=0 && !blocked)active.start(sequence++%2?4:1);
            return;
        }
        if(blocked && active.phase!=Climb){
            if(active.phase==Final)transfer();
            return;
        }
        active.step(dt,!blocked);
        if(active.phase==Off)due=25;
    }
};
enum Role { Cab, Shuttle, Car, Tug, Fuel, Patrol, Traveler };
struct Route {
    Role role;
    std::array<Point,5> path;
    float speed,pause;
};
inline constexpr Route routes[]={
    {Cab,{{{1552,-1047},{1622,-1047},{1622,-920},{1622,-738},{1552,-738}}},9,7},
    {Shuttle,{{{1552,-1047},{1622,-1047},{1622,-855},{1622,-738},{1552,-738}}},8,12},
    {Car,{{{1552,-1047},{1622,-1047},{1622,-790},{1622,-738},{1552,-738}}},10,5},
    {Tug,{{{1695,-1025},{1695,-765},{1701,-765},{1701,-1025}}},4,8},
    {Fuel,{{{1695,-655},{1695,-505},{1701,-505},{1701,-655}}},4,14},
    {Patrol,{{{1955,-1580},{1955,-300},{1963,-300},{1963,-1580}}},10,3},
    {Traveler,{{{1635,-990},{1635,-825},{1639,-825},{1639,-990}}},1.35f,5}
};
struct Mover {
    int next=1;
    Point at;
    float yaw=0,wait=0;
    void tick(const Route& r,float dt){
        if(wait>0){wait-=dt;return;}
        auto b=r.path[next];
        float dx=b.x-at.x,dz=b.z-at.z,d=std::hypot(dx,dz);
        yaw=std::atan2(dx,dz);
        if(d<=r.speed*dt){at=b;if(next==2)wait=r.pause;next=(next+1)%(r.role<=Car?5:4);}
        else {at.x+=dx*r.speed*dt/d;at.z+=dz*r.speed*dt/d;}
    }
};
}
