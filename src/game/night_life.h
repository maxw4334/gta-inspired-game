#pragma once
#include <cmath>
#include <cstdint>
namespace nightlife {
enum class Zone {Town,Coast,Harbor};
enum class Incident {Brush,ClosePass};
inline bool visitor(unsigned id,Zone zone){
    return (id*2654435761u>>24)<(zone==Zone::Coast?105u:32u);
}
inline bool soft(float closing){return closing>.35f&&closing<=2.8f;}
inline bool closePass(float speed,float gap,float clearance,float dy){
    return speed>=4 && gap>=-.65f && gap<=1.25f && clearance>=.35f &&
        clearance<(speed>=12?1.75f:1.05f) && std::abs(dy)<1.1f;
}
struct Voice {
    float cooldown=0;
    unsigned count=0;
    const char* line=nullptr;
    const char* who=nullptr;
    bool react(unsigned id,Zone zone,Incident event){
        if(cooldown>0)return false;
        const bool tourist=visitor(id,zone);
        static constexpr const char* bumps[][2]={
            {"Give me a little room.","Hey, watch the shoulder!"},
            {"Oh! Excuse me.","Sorry, is this the line?"}};
        static constexpr const char* passes[][2][2]={
            {{"Easy on that corner!","You see the sidewalk, right?"},{"Is traffic always like this?","We should've taken the bus."}},
            {{"Slow down by the beach!","This isn't the causeway!"},{"I came here to relax!","Let's walk back on the sand."}},
            {{"Watch it by the docks!","Leave room for the trucks!"},{"Is there a safer way to the pier?","That was way too close!"}}};
        unsigned pick=count++%2;
        who=tourist?"Tourist":"Local";
        line=event==Incident::Brush?bumps[tourist][pick]:passes[int(zone)][tourist][pick];
        cooldown=event==Incident::Brush?3.f:5.f;
        return true;
    }
};
struct Hours {
    int openMinute,closeMinute;
    bool allDay=false;
    bool open(int minute)const{
        minute=(minute%1440+1440)%1440;
        return allDay||(openMinute<=closeMinute?minute>=openMinute&&minute<closeMinute:
                          minute>=openMinute||minute<closeMinute);
    }
};
struct Counter {bool shuttered,armsCrossed;const char* greeting;};
inline Counter clerk(Hours hours,int minute,unsigned variant){
    if(!hours.open(minute))return {true,false,nullptr};
    if(minute>=0&&minute<300)return {false,true,variant%2?"Coffee's fresh. I'm not.":"Long night for you too?"};
    return {false,false,variant%2?"What can I get you?":"Morning shift just restocked."};
}
struct Anchor {const char* id;const char* pose;const char* prop;const char* tag;};
inline constexpr Anchor anchors[]={
    {"phone_check_walk","look_down","phone_lit","WALK"},
    {"phone_call_walk","hand_to_ear","phone","WALK"},
    {"phone_call_lean","lean_call","phone","AWNING"},
    {"loiter_panhandle","ask",nullptr,"GREET/TAUNT/LOCAL"},
    {"ground_sleep","lie_side",nullptr,"VAGRANT"},
    {"stoop_hangout","sit",nullptr,"STOOP"},
    {"stoop_hangout","crouch",nullptr,"STOOP"},
    {"stoop_hangout","stand",nullptr,"STOOP"}};
// Keep unregistered models and unarticulated trailers out of the spawn list.
inline const char* model(Zone z,bool commercial,float hour,bool localStreet,unsigned roll,
                         bool cart=false,bool scooter=false,bool rig=false){
    roll%=100;
    if(localStreet&&cart&&z!=Zone::Town&&roll<4)return "golf_cart";
    if(localStreet&&scooter&&commercial&&roll>=4&&roll<8)return "scooter";
    if(z!=Zone::Town&&roll>=8&&roll<18)return rig?"pickup_boat_trailer":"pickup";
    if((z!=Zone::Town&&hour>=4&&hour<8&&roll>=18&&roll<27)||
       (commercial&&(hour<6||hour>=21)&&roll>=27&&roll<31))return "boxtruck";
    return nullptr;
}
}
