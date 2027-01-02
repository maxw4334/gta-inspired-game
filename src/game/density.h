#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
namespace density {
struct Walker {float offset,speed,radius,delay;};
inline Walker walker(unsigned id,int index,float width,bool reverse){
    auto hash=[](unsigned n){n=(n^(n>>16))*0x7feb352du;n=(n^(n>>15))*0x846ca68bu;return n^(n>>16);};
    auto h=hash(id);
    float r=.4f+.2f*(h%101)/100;
    int lanes=width>=3.6f?3:2;
    float side=reverse?-1.f:1.f;
    float x=lanes==3&&index%3==2?0:side*std::max(0.f,std::min(width*.27f,width*.5f-r));
    return {x,1.f+float((h>>8)%501)*.001f,r,index*.69f+float((h>>18)%300)*.001f};
}
inline bool admit(bool walk,float sinceGreen,float remaining,float width,float speed,int index){
    return walk&&index>=0&&index<5&&sinceGreen>=.4f+index*.55f&&sinceGreen<4.5f&&
        speed>0&&remaining>=width/speed+.75f;
}
inline bool recycle(float stuckSeconds,float hiddenSeconds,float distance,bool deadlock,
                    bool protectedWait,bool involved,bool visible){
    return deadlock&&!protectedWait&&!involved&&!visible&&distance>100&&hiddenSeconds>=3&&stuckSeconds>15;
}
struct Capacity {
    float demand,capacity;
    bool oversaturated()const{return demand>capacity;}
};
inline Capacity capacity(int requestedTrips,float window,int lanes,float green,float cycle,float headway=2){
    return {requestedTrips/std::max(.1f,window),lanes*std::clamp(green/std::max(.1f,cycle),0.f,1.f)/std::max(.1f,headway)};
}
inline bool canEnter(float freeMetres,float length,bool ringEntry,int receivingSlots){
    return freeMetres>=length+3&&(!ringEntry||receivingSlots>=2);
}
}

#include <vector>
#include <array>
#include <string>
#include <limits>
namespace density {
enum class Tier {Full,Follower,Virtual,Dormant};
inline Tier tier(float metres,bool visible,bool mission,bool interacting,Tier prior=Tier::Dormant){
    if(mission||interacting||metres<=50||(prior==Tier::Full&&metres<60))return Tier::Full;
    if(metres<=150||(prior==Tier::Follower&&metres<165))return Tier::Follower;
    if(visible||metres<=350)return Tier::Virtual;
    return Tier::Dormant;
}
struct Transform {float along,speed;Tier level;};
struct Follower {
    Transform pose;
    // Pass distance to closest leader/stop bar as a bumper gap. Caller owns transitions across nodes.
    void step(float dt,float limit,float gap){
        if(dt<=0||pose.level==Tier::Dormant||pose.level==Tier::Full)return;
        float free=std::max(0.f,gap-2);
        float target=std::min(limit,std::sqrt(6.f*free));
        pose.speed=std::clamp(pose.speed+std::clamp(target-pose.speed,-5*dt,2*dt),0.f,free/dt);
        pose.along+=pose.speed*dt;
    }
};
struct Candidate {
    int edge,lane;
    float distance,forwardDot,occupancy,flow,limit,headway,rearGap;
    bool visible,blocked;
};
struct Bubble {
    float multiplier=1;
    int target()const{return int(std::round(80*std::clamp(multiplier,1.f,3.f)));}
    // Input includes projected segment occupancy after this spawn and measured speed fraction
    // (empty = 1). Supply adjacent roads in the same batch, including offscreen at load.
    int choose(const std::vector<Candidate>& candidates,int active)const{
        if(active>=target())return -1;
        int chosen=-1;
        float best=-std::numeric_limits<float>::infinity();
        for(int i=0;i<int(candidates.size());i++){
            auto& c=candidates[i];
            float dot=std::clamp(c.forwardDot,-1.f,1.f);
            if(c.visible||c.blocked||c.distance<25||c.distance>250+100*dot||
               c.occupancy>.60f||c.flow<.30f||c.limit<=0||c.headway<3+1.5f*c.limit||c.rearGap<3+c.limit)continue;
            float score=dot+.8f*c.flow-2*c.occupancy-.001f*c.distance;
            if(score>best){best=score;chosen=i;}
        }
        return chosen;
    }
    Transform spawn(const Candidate& c,float along)const{
        return {along,c.limit*std::clamp(c.flow,.55f,1.f),tier(c.distance,false,false,false)};
    }
};
enum class Mix {Daily,Pickup,BoxTruck,BoatTrailer,Airboat};
inline Mix mix(int district,unsigned roll,bool channel){
    if(channel)return Mix::Airboat; // navigable water candidates only
    roll%=100;
    if(district==5||district==9)return roll<12?Mix::BoatTrailer:roll<52?Mix::Pickup:Mix::Daily;
    if(district==4||district==11)return roll<38?Mix::BoxTruck:roll<65?Mix::Pickup:Mix::Daily;
    return roll<16?Mix::Pickup:Mix::Daily;
}
enum class Activity {Sit,Lean,DockFish,GasPump,GarageWrench,PatioTable,Porch};
struct Slot {
    Activity action;
    float x,y,z,yaw;
    int owner=-1;
    float until=0;
    bool reserve(int id,float now,float duration){
        if(id<0||duration<=0||(owner>=0&&owner!=id&&until>now))return false;
        owner=id;until=now+duration;return true;
    }
    void release(int id){if(owner==id)owner=-1;}
};
struct Parked {
    bool occupied=false,awake=false;
    void seed(unsigned stallHash,bool driveway,bool reserved){
        occupied=!reserved&&stallHash%100<(driveway?68u:83u);awake=false;
    }
    void disturb(){if(occupied)awake=true;}
};
}
