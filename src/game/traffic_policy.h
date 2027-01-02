#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <map>
#include <set>
#include <string>
#include <tuple>
#include <vector>
namespace commute {
struct RemoteTrip {
    unsigned id;
    int destination;
    float remaining;
};
struct Trip {
    const char* purpose;
    enum Site { Home,Work,Shop,Terminal } site;
};
inline Trip schedule(unsigned id,float hour){
    switch(id%4){
    case 0:return {"commuter",hour>=7&&hour<17?Trip::Work:Trip::Home};
    case 1:return {"delivery",hour>=6&&hour<20&&int(hour)%2?Trip::Shop:Trip::Work};
    case 2:return {"leisure",hour>=10&&hour<23?Trip::Shop:Trip::Home};
    default:return {"airport_shuttle",int(hour*2)%2?Trip::Terminal:Trip::Work};
    }
}
inline int control(const std::string& id){
    if(id=="lights")return 1;
    if(id=="minor_stop"||id=="stop")return 2;
    if(id=="all_way_stop"||id=="allway")return 3;
    return -1;
}
inline float reversePedal(float signedSpeed){
    return std::clamp((1.34f+signedSpeed)*.16f,0.f,.18f);
}
inline bool swept(float back,float across,float half,float width,float depth,float span,float clearance){
    return back+depth>0&&back-depth<=half+clearance&&std::abs(across)<width+span+.42f;
}
struct XY {float x,z;};
inline bool conflict(XY a,XY b,XY c,XY d){
    auto side=[](XY p,XY q,XY r){return (q.x-p.x)*(r.z-p.z)-(q.z-p.z)*(r.x-p.x);};
    auto overlaps=[](float a,float b,float c,float d){return std::max(std::min(a,b),std::min(c,d))<=std::min(std::max(a,b),std::max(c,d));};
    return overlaps(a.x,b.x,c.x,d.x)&&overlaps(a.z,b.z,c.z,d.z)&&
        side(a,b,c)*side(a,b,d)<=0&&side(c,d,a)*side(c,d,b)<=0;
}
struct Arrival {float time;XY dir;unsigned serial;};
inline bool precedes(Arrival a,Arrival b){
    if(std::abs(a.time-b.time)>.18f)return a.time<b.time;
    float cross=a.dir.x*b.dir.z-a.dir.z*b.dir.x;
    return std::abs(cross)>.3f?cross>0:a.serial<b.serial;
}
struct Stats {
    bool is_bottleneck=false; // Snapshot vehicle count, not vehicles per hour.
    float flow_ratio=0,avg_wait=0;
    int volume=0,queued=0;
    std::string top_reason;
    std::map<std::string,int> reasons;
    void sample(float speed,float freeSpeed,float wait,const char* reason){
        ++volume;flow_ratio+=(std::clamp(speed/std::max(1.f,freeSpeed),0.f,1.f)-flow_ratio)/volume;
        is_bottleneck=volume>=6&&flow_ratio<.45f;
        if(wait<=0)return;
        ++queued;avg_wait+=(wait-avg_wait)/queued;
        int count=++reasons[reason];
        if(top_reason.empty()||count>reasons[top_reason])top_reason=reason;
    }
    const char* advice()const{
        if(queued<2||avg_wait<5)return "Observe another cycle";
        if(top_reason=="Exit blocked")return "Clear downstream queue or extend receiving lane";
        if(top_reason=="Red light")return "Check green split and downstream signal offset";
        if(top_reason=="Pedestrian")return "Consider a protected pedestrian phase";
        if(top_reason=="Stop sign")return "Compare minor stop and signal control";
        if(top_reason=="Yielding to circulating car")return "Check downstream roundabout exits";
        return "Inspect the lead car and merge clearance";
    }
};
struct View {
    std::map<std::tuple<int,int,int>,Stats> lanes;
    std::map<std::pair<int,int>,Stats> segments;
    std::map<int,Stats> junctions;
    void add(int edge,int from,int to,int lane,float speed,float freeSpeed,float wait,const char* label){
        lanes[{edge,from,lane}].sample(speed,freeSpeed,wait,label);
        segments[{edge,from}].sample(speed,freeSpeed,wait,label);
        junctions[to].sample(speed,freeSpeed,wait,label);
    }
    float delay(int edge,int from)const{
        auto it=segments.find({edge,from});if(it==segments.end())return 0;
        auto& s=it->second;
        return std::min(90.f,s.avg_wait+3.f*s.queued+8.f*(1-s.flow_ratio));
    }
};
}

namespace commute {
// Preserve arrival across brief creep or a blocked exit. Reset on node change.
// Submit only eligible heads. Never preempt a granted movement.
struct StopTicket {
    int node=-1;
    float stopped=0,arrival=0;
    void update(int junction,float now,float dt,float rem,float speed){
        if(node!=junction||rem>2.2f||rem<-.25f||std::abs(speed)>.4f)*this={junction};
        if(rem>1.8f||rem<-.25f||std::abs(speed)>.18f||dt<=0)return;
        if(stopped==0)arrival=now;
        stopped+=dt;
    }
    bool eligible(bool greenOrUncontrolled,bool crosswalkClear,bool exitClear,bool stopRequired)const{
        return greenOrUncontrolled&&crosswalkClear&&exitClear&&(!stopRequired||stopped>=1.2f);
    }
};
inline unsigned winner(const std::vector<Arrival>& eligible,float now){
    if(eligible.empty())return UINT32_MAX;
    auto first=*std::min_element(eligible.begin(),eligible.end(),[](auto a,auto b){
        return std::tie(a.time,a.serial)<std::tie(b.time,b.serial);
    });
    if(now-first.time>=6)return first.serial;
    unsigned best=UINT32_MAX;
    for(auto a:eligible){
        if(a.time-first.time>.18f)continue;
        bool wait=false;
        for(auto b:eligible)if(b.time-first.time<=.18f&&precedes(b,a)){wait=true;break;}
        if(!wait)best=std::min(best,a.serial);
    }
    return best==UINT32_MAX?first.serial:best;
}
}
