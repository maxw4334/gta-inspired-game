#pragma once
namespace interaction {
enum class Action { Idle,Door,Use };
struct TapHold{
    bool pending=false;
    float elapsed=0;
    Action tick(bool press,bool held,bool overlap,float dt){
        if(press){pending=overlap;elapsed=0;}
        if(!pending)return press?Action::Use:Action::Idle;
        if(!overlap){pending=false;return Action::Idle;}
        elapsed+=dt;
        if(held&&elapsed<.38f)return Action::Idle;
        pending=false;return held?Action::Use:Action::Door;
    }
};
}
