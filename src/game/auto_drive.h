#pragma once
#include <algorithm>
#include <cmath>
#include <string>

struct autoDriveState {
    bool active = false, joining = false;
    int speed = 2;
    std::string reason;
    float steering = 0, strayed = 0; // strayed: seconds away from the route
    float grace=0, overrideAge=0, launch=0, speedGoal=0;
    bool card=false;
    int recovery=-1, legs=0;
    float settle=0, stuck=0;       // stuck: seconds stood before something in the middle of turning round
    bool back=false, replan=false; float backX=0, backZ=0; // turning round at a dead end, and which way it has to face in the end
    void setCard(bool open){
        if(open||card) { grace=.5f; overrideAge=0; }
        card=open;
    }
    void start(int tier) {
        joining = joining || !active;
        if (!active) steering = strayed = 0;
        if(!active){launch=overrideAge=0;speedGoal=-1;legs=0;settle=0;}
        grace=.5f;
        active = true;
        speed = std::clamp(tier, 1, 3);
        reason.clear();
    }
    void stop(const char* why) { active = joining = false; reason = why; }
    float cruise() const { return speed == 1 ? 0.72f : speed == 2 ? 1.f : 1.18f; }
    bool takeControl(int stars, float steer, float brake, bool handbrake,float dt=1.f,float throttle=0) {
        if (active && stars) stop("Wanted");
        grace=std::max(0.f,grace-dt);
        const bool intent=std::abs(steer)>.19f||(!card&&(brake>.15f||throttle>.20f||handbrake));
        overrideAge=intent&&grace<=0?overrideAge+dt:0;
        if(active&&(overrideAge>=.10f||(!card&&grace<=0&&brake>.8f)))stop("Manual control");
        return active;
    }
    float approach(float remaining) const {
        // 3.5 m/s^2 comfortable braking, stop short of the destination.
        return std::sqrt(7.f * std::max(0.f, remaining - 3.f));
    }
};
