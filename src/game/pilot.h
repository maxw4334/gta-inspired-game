#pragma once
#include <functional>
#include <array>
#include <glm/glm.hpp>
namespace pilot {
inline constexpr std::array<const char*,5> names={"Single prop","Twin","Seaplane","Jet","Airliner"};
template<class Body,class Input> struct Seat {
    struct Candidate { Body* body=nullptr; int kind=-1; };
    // Only return ground-ready aircraft with a clear door and a live body.
    std::function<Candidate(glm::vec3,float)> nearby;
    std::function<Body*(int,glm::vec3,float)> spawn;
    std::function<bool(Body&,bool)> control;
    std::function<void(Body&,const Input&,float)> step;
    std::function<bool(Body&,glm::vec3&)> safeExit;
    Body* active=nullptr;
    int kind=-1;
    bool cockpit=false;
    bool ready() const {return control && step && safeExit;}
    bool board(Candidate c,bool fp){
        if(active||!ready()||!c.body||c.kind<0||c.kind>=int(names.size())||!control(*c.body,true))return false;
        active=c.body;kind=c.kind;cockpit=fp;return true;
    }
    bool leave(glm::vec3& at){
        if(!active||!safeExit(*active,at)||!control(*active,false))return false;
        clear();return true;
    }
    void clear(){active=nullptr;kind=-1;cockpit=false;}
};
}
