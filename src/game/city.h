#pragma once
#include "game/neighborhood.h"
#include <algorithm>
#include <cmath>
#include <string>
#include <array>
#include <vector>
namespace city {
constexpr float fiveMph=2.2352f;
struct Visit {
    bool seen=false,noisy=false,loaded=false;
    float progress=0;
    std::string shipment;
    int clean(int base)const{return seen?0:base/10;}
    int quiet(int base)const{return noisy?0:base/20;}
};
enum class Beat { Brief,Load,Travel,Deliver,Done };
struct Run {
    Beat beat=Beat::Brief;
    float elapsed=0;
    bool advance(float dt,bool ready,float duration,Beat next){
        elapsed=ready?elapsed+dt:0;
        if(!ready || elapsed<duration)return false;
        elapsed=0;beat=next;return true;
    }
};
inline const char* condition(bool truck,bool safe,float speed,float distance,float height,float radius){
    if(!truck)return "Bring a pickup or SUV";
    if(!safe)return "Repair or replace the damaged vehicle";
    if(std::abs(height)>4 || distance>radius)return "Drive into the marked bay";
    if(!(speed<fiveMph))return "Slow below 5 mph";
    return nullptr;
}
struct Point{float x,z;};
inline float distance(Point a,Point b){return std::hypot(a.x-b.x,a.z-b.z);}
struct Venue {
    static float advance(float t,float dt){
        float stop=t<1?1.f:t<5?5.f:6.f;
        return std::min(stop,t+std::max(0.f,dt)*.18f);
    }
    static bool queueStep(float& t,float& wait,float dt,bool clear){
        if(dt<=0||t<0||t>=6)return false;
        if(wait>0){wait=std::max(0.f,wait-dt);return false;}
        if(!clear)return false;
        t=advance(t,dt);
        if(t==1||t==5)wait=5;
        return true;
    }
    std::array<Point,7> lane{};
    Point cardio{},bag{};
    float radius=3.7f;
    int price=12,healing=45;
    bool enabled=false;
    // Interpolating Catmull-Rom spline. Knots 1 and 5 are the interaction points.
    Point sample(float t)const{
        t=std::clamp(t,0.f,6.f);int k=std::min(5,int(t));t-=k;
        auto a=lane[std::max(k-1,0)],b=lane[k],c=lane[k+1],d=lane[std::min(k+2,6)];
        auto f=[&](float p,float q,float r,float s){
            return q+.5f*t*((r-p)+t*((2*p-5*q+4*r-s)+t*(3*q-p-3*r+s)));
        };
        return {f(a.x,b.x,c.x,d.x),f(a.z,b.z,c.z,d.z)};
    }
};
struct Order {
    float ttl=0;
    void tick(float dt,bool same){ttl=same?std::max(0.f,ttl-dt):0;}
    const char* use(const Venue& v,Point p,float speed,int& money,float& hp){
        bool board=distance(p,v.lane[1])<v.radius;
        if(!board && distance(p,v.lane[5])>=v.radius)return nullptr;
        if(speed>=fiveMph)return "Slow below 5 mph to order";
        if(board){ttl=90;return "Order placed - pay at the pickup window";}
        if(!ttl)return "Order at the board first";
        if(money<v.price)return "Insufficient cash";
        money-=v.price;hp=std::min(100.f,hp+v.healing);ttl=0;
        return "Meal collected";
    }
};
struct Training {
    int cardio=0,boxing=0,station=0;
    float remaining=0,cooldown=0;
    bool tick(float dt,int stationId,bool start){
        cooldown=std::max(0.f,cooldown-dt);
        if(!stationId || stationId!=station){station=stationId;remaining=0;}
        if(!station || cooldown>0)return false;
        if(start && !remaining)remaining=6;
        if(!remaining)return false;
        remaining=std::max(0.f,remaining-dt);
        if(remaining)return false;
        auto& xp=station==1?cardio:boxing;
        xp=std::min(10,xp+1);cooldown=20;return true;
    }
};
struct Weight{std::string id;std::array<int,6> w;};
struct Retail {
    bool clothing=true, tools=true, consumables=true, food=true;
    bool clothesTill=true,storeTill=true,foodTill=true;
};
inline Retail retail;
struct Config{
    neighborhood::Catalog places;
    Venue venue;
    std::vector<Weight> weights;
    const char* choose(int district,unsigned roll)const{
        roll%=100;
        for(auto& r:weights){
            auto n=unsigned(r.w[district]);
            if(roll<n)return r.id.c_str();
            roll-=n;
        }
        return nullptr;
    }
};
inline bool notice(float distance,float facing,float approach,bool light,bool horn,bool rev){
    return (horn && distance<13) || (rev && distance<7) ||
        (facing>.65f && ((light && distance<10 && approach>.1f) || (distance<5 && approach>.3f)));
}
}
