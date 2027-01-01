#pragma once
#include <string_view>
#include <cstdint>
#include <cstdio>
#include <string>

namespace traffic_debug {
constexpr std::uint32_t none=UINT32_MAX;
struct Reason {
    const char* label="No active brake command";
    std::uint32_t car=none;
};
template<class AI>
void sample(AI& ai,float speed,float dt,Reason reason){
    if(dt<=0)return;
    if(speed<0.4f){
        ai.stopped_seconds+=dt;
        ai.stop_reason=reason;
    }else{
        ai.stopped_seconds=0;
        ai.stop_reason={};
    }
}
template<class AI>
std::string tooltip(const AI& ai,std::uint32_t id){
    char line[192];
    if(ai.stopped_seconds<=0)
        std::snprintf(line,sizeof line,"MOVING | Car #%u",unsigned(id));
    else{
        const auto& why=ai.stop_reason;
        std::snprintf(line,sizeof line,"STOPPED %.1fs \xe2\x80\x94 %s",ai.stopped_seconds,why.label);
        std::string result=line;
        if(why.car!=none)result+=" #"+std::to_string(why.car);
        return result+" | Car #"+std::to_string(id);
    }
    return line;
}
}

namespace traffic_debug {
inline const char* code(Reason why,bool lanePending=false){
    std::string_view s=why.label;
    if(s=="Red light")return "WAITING_RED";
    if(s=="Amber light")return "WAITING_AMBER";
    if(s=="Signal reaction")return "SIGNAL_REACTION";
    if(s=="Stop sign")return "STOP_SIGN_FIFO";
    if(s=="Pedestrian")return "YIELD_PED";
    if(s=="Exit blocked")return "BOX_BLOCKED";
    if(s=="Emergency vehicle")return "YIELD_EMERGENCY";
    if(s=="No legal exit")return "NO_LEGAL_EXIT";
    if(lanePending)return "LANE_CHANGE";
    return why.car!=none?"YIELD_CAR":"OTHER";
}
}
