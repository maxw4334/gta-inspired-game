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
    bool corridor=false;
    float leaderSpeed=0,rearSpeed=0;
};
// Corridor distances in metres from player. Use travel heading, not camera yaw.
struct CorridorRange {
    static constexpr float spawn_ahead=650, spawn_behind=450;
    static constexpr float despawn_ahead=750, despawn_behind=550;
    static constexpr float promote=350, demote=375;
    static constexpr float protection_s=2, hidden_s=1;
    static constexpr float radius(float dot,float behind,float ahead){
        return behind+(ahead-behind)*(.5f+.5f*std::clamp(dot,-1.f,1.f));
    }
    static constexpr float spawn(float dot){return radius(dot,spawn_behind,spawn_ahead);}
    static constexpr float despawn(float dot){return radius(dot,despawn_behind,despawn_ahead);}
};
static_assert(CorridorRange::demote<CorridorRange::spawn_behind);
static_assert(CorridorRange::despawn_ahead>CorridorRange::spawn_ahead &&
              CorridorRange::despawn_behind>CorridorRange::spawn_behind);
enum class Reject {Accepted,Range,Visible,Blocked,Pressure,Spacing};
inline Reject check(const Candidate& c,bool extend,bool tune){
    float dot=std::clamp(c.forwardDot,-1.f,1.f);
    float reach=extend&&c.corridor?CorridorRange::spawn(dot):250+100*dot;
    if(c.distance<25||c.distance>reach)return Reject::Range;
    if(c.visible)return Reject::Visible;
    if(c.blocked)return Reject::Blocked;
    if(c.occupancy>.60f||c.flow<.30f||c.limit<=0)return Reject::Pressure;
    float front=3+1.5f*c.limit,rear=3+c.limit;
    if(tune&&c.corridor){
        // Match speed before inserting. Include differential stopping distance
        // on both sides at 5 m/s², never shorten approach to a stationary stop.
        float v=c.limit*std::clamp(c.flow,.55f,1.f);
        front=4+1.25f*v+std::max(0.f,v*v-c.leaderSpeed*c.leaderSpeed)/10;
        rear=4+1.25f*c.rearSpeed+std::max(0.f,c.rearSpeed*c.rearSpeed-v*v)/10;
    }
    return c.headway<front||c.rearGap<rear?Reject::Spacing:Reject::Accepted;
}
struct Audit {
    unsigned counts[6]={};
    unsigned batches=0,empty=0;

};
struct Bubble {
    float multiplier=1;
    bool extend=false,tune=false;
    int attempts(int active,float laneKm)const{
        if(laneKm>=12||active>=target())return 2;
        return std::clamp(2+(target()-active)/10,2,16);
    }
    int target()const{return int(std::round(80*std::clamp(multiplier,1.f,3.f)));}
    // Input includes projected segment occupancy after this spawn and measured speed fraction
    // (empty = 1). Supply adjacent roads in the same batch, including offscreen at load.
    int choose(const std::vector<Candidate>& candidates,int active,Audit* audit=nullptr)const{
        if(active>=target())return -1;
        int chosen=-1;
        float best=-std::numeric_limits<float>::infinity();
        for(int i=0;i<int(candidates.size());i++){
            auto& c=candidates[i];
            float dot=std::clamp(c.forwardDot,-1.f,1.f);
            auto reason=check(c,extend,tune);
            if(audit)++audit->counts[int(reason)];
            if(reason!=Reject::Accepted)continue;
            float score=dot+.8f*c.flow-2*c.occupancy-.001f*c.distance;
            if(score>best){best=score;chosen=i;}
        }
        if(audit){++audit->batches;audit->empty+=chosen<0;}
        return chosen;
    }
    Transform spawn(const Candidate& c,float along)const{
        auto level=tier(c.distance,false,false,false);
        if(extend&&c.corridor&&level==Tier::Dormant)level=Tier::Virtual;
        return {along,c.limit*std::clamp(c.flow,.55f,1.f),level};
    }
};
// Opt-in ONLY for accepted extended corridor candidates. Never run the legacy
// 380 m erase, generic tier(), or a second integration pass on a managed ID.
// One owner updates the same route cursor, transform and longitudinal speed.
// Active -> Outer is an ownership transfer, not a new spawn or new trip.
enum class Pool {Active,Outer,Released};
enum class Lamps {None,HeadPair,TailPair};
struct CorridorTrack {
    std::uint64_t id;
    Follower motion;
    Pool pool;
    float age=0,outsideHidden=0;

    // Precondition: Bubble::choose accepted c with extend && c.corridor.
    static CorridorTrack begin(std::uint64_t key,const Bubble& b,const Candidate& c,float along){
        return {key,{b.spawn(c,along)},c.distance<=CorridorRange::promote?Pool::Active:Pool::Outer};
    }
    // Call once per simulation tick BEFORE culling. Visibility includes lamps
    // and trailing rig. Keep a held/mission vehicle in full simulation.
    Pool update(float dt,float distance,float forwardDot,bool visible,bool pinned=false){
        if(pool==Pool::Released)return pool;
        float elapsed=std::max(0.f,dt);
        age+=elapsed;
        if(pinned||distance<=CorridorRange::promote)pool=Pool::Active;
        else if(distance>=CorridorRange::demote)pool=Pool::Outer;
        bool outside=pool==Pool::Outer&&!visible&&distance>CorridorRange::despawn(forwardDot);
        outsideHidden=outside?outsideHidden+elapsed:0;
        if(age>=CorridorRange::protection_s&&outsideHidden>=CorridorRange::hidden_s){
            pool=Pool::Released;
            motion.pose.level=Tier::Dormant;
        }else{
            motion.pose.level=pool==Pool::Outer?Tier::Virtual:
                tier(std::min(distance,CorridorRange::promote),visible,pinned,false,motion.pose.level);
        }
        return pool;
    }
    // One continuous lane-distance cursor across all bridge spans. Sample
    // geometry at pose.along. Gap includes downstream stop/queue, not tile seams.
    void advanceOuter(float dt,float limit,float gap){
        if(pool==Pool::Outer)motion.step(dt,limit,gap);
    }
    // Pass dot(vehicle forward, unit vector toward eye). Renderer anchors
    // rear pair at the last trailer axle/tail and suppresses duplicate lamps.
    Lamps bridgeLights(bool trial,bool night,bool onSpan,bool inView,bool occluded,float facingEye)const{
        if(pool!=Pool::Outer||!trial||!night||!onSpan||!inView||occluded)return Lamps::None;
        return facingEye>=0?Lamps::HeadPair:Lamps::TailPair;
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
enum class Activity {Sit,Lean,DockFish,GasPump,GarageWrench,PatioTable,Porch,PhoneCheckWalk,PhoneCallWalk,PhoneCallLean,LoiterPanhandle,GroundSleep,StoopHangout};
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
