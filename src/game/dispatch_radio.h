#pragma once
#include <cmath>
#include <deque>
#include <optional>
#include <string>
#include <utility>
namespace dispatch {
enum class Cue { Sight, Lost, BreakOff, Speed, Block };
struct Call {
    Cue cue;
    std::string agency,street_id;
    int mph=0;
};
inline const char* agency(int district){
    switch(district){
        case 0:case 7:case 8:case 9:case 10:case 12:return "keys_sheriff";
        case 4:case 11:return "port_authority";
        case 5:return "county_sheriff";
        default:return "solace_pd";
    }
}
// One instance per game. Mixer acknowledges completion of both utterances on the game thread.
class Radio {
    std::deque<Call> fifo;
    std::optional<Call> active;
    bool pursuit=false,visible=false,loss=false;
    int bracket=0;
    float blind=0;
public:
    enum class Phase { Idle, Officer, Pause, Dispatcher };
private:
    Phase phase=Phase::Idle;
    float gap=0;
public:
    Phase state()const{return phase;}
    static constexpr float sightGrace = 4.f;
    bool allowExitOrder(float suspectMps,float patrolMps,float metres)const{
        return allowBullhorn() && metres>=0 && metres<=18 && std::abs(suspectMps)<5.36f && std::abs(patrolMps)<5.36f;
    }
    bool allowBullhorn()const{return !active;}
    const Call* playing()const{return active?&*active:nullptr;}
    void reset(){*this=Radio{};}
    void roadblock(int district,std::string street){
        fifo.push_back({Cue::Block,agency(district),std::move(street)});
    }
    template<class Locate>
    void observe(bool wanted,bool seen,float mph,float dt,int district,Locate locate){
        auto add=[&](Cue cue,int speed=0){
            if(fifo.size()<32)fifo.push_back({cue,agency(district),locate(),speed});
        };
        if(!wanted){
            if(pursuit&&!loss)add(Cue::BreakOff);
            pursuit=visible=loss=false;bracket=0;blind=0;
            return;
        }
        pursuit=true;
        if(!seen){
            blind+=dt;
            if(visible&&blind>=sightGrace){add(Cue::Lost);visible=false;loss=true;}
            return;
        }
        blind=0;
        if(!visible)add(Cue::Sight);
        visible=true;loss=false;
        int step=mph>=120?120:mph>=100?100:mph>=80?80:mph>=60?60:0;
        if(step>bracket){add(Cue::Speed,step);bracket=step;}
    }
    // Poll only when a voice can start now. LOS is never cached across chains.
    template<class Sight>
    const Call* begin(Sight sight){
        if(active)return nullptr;
        while(!fifo.empty()){
            auto next=std::move(fifo.front());fifo.pop_front();
            if((next.cue==Cue::Sight||next.cue==Cue::Speed)&&(!pursuit||!sight()))continue;
            if(next.cue==Cue::Lost&&visible)continue;
            active=std::move(next);phase=Phase::Officer;return playing();
        }
        return nullptr;
    }
    void lineEnded(){
        if(phase==Phase::Officer){phase=Phase::Pause;gap=.32f;}
        else if(phase==Phase::Dispatcher){active.reset();phase=Phase::Idle;}
    }
    bool replyDue(float dt){
        if(phase!=Phase::Pause||(gap-=dt)>0)return false;
        phase=Phase::Dispatcher;return true;
    }
};
}
