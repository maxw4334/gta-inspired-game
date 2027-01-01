#pragma once
#include <algorithm>
#include <cmath>
#include <array>
#include <map>
#include <set>
#include <string>
#include <vector>
#include <optional>
namespace neighborhood {
using Id=std::string;
enum class State { Browse,Defuse,Warn,Escort,Report,BackOff,Confront,Fight };
enum class Reply { None,Defuse,Warn };
struct Social {
    State state=State::Browse;
    float elapsed=0;
    bool driver=false;
    State enter(State s){elapsed=0;return state=s;}
    // Invoke once per incident after the car has stopped and the door is clear.
    bool collision(float impact,bool hot,bool nearExit,float speed,unsigned percentile){
        if(state!=State::Browse||!hot||speed>.8f||impact<4||impact>13||
           percentile%100>=(nearExit?45u:20u))return false;
        driver=true;enter(State::Confront);return true;
    }
    State tick(float dt,bool minor,bool outside,bool threat,Reply reply=Reply::None){
        elapsed+=std::max(0.f,dt);
        if(state==State::Report||state==State::Fight||state==State::BackOff)return state;
        if(outside)return enter(driver?State::BackOff:State::Browse);
        if(threat)return enter(driver?State::Fight:State::Report);
        if(state==State::Browse)return minor?enter(State::Defuse):state;
        if(reply==Reply::Defuse)return enter(driver?State::BackOff:State::Browse);
        if(driver){
            if(state==State::Confront&&reply==Reply::Warn)return enter(State::Warn);
            if(state==State::Warn&&elapsed>=3)return enter(minor?State::Fight:State::BackOff);
            if(state==State::Confront&&elapsed>=6)return enter(State::BackOff);
        }else{
            if(state==State::Defuse&&(elapsed>=3||reply==Reply::Warn))return enter(State::Warn);
            if(state==State::Warn&&elapsed>=4)return enter(State::Escort);
            if(state==State::Escort&&elapsed>=10)return enter(State::Report);
        }
        return state;
    }
    const char* customerLine()const{
        return state==State::Defuse?"Hey, take it easy.":state==State::Escort?"Let them through.":nullptr;
    }
};
struct Patch { int fee; float health,wear; };
inline Patch roadside(float hp,float wear){
    hp=std::clamp(hp,0.f,1.f);wear=std::clamp(wear,0.f,1.f);
    float target=std::max(hp,std::min(.8f,hp+.35f)),body=std::max(0.f,wear-.25f);
    return {target==hp&&body==wear?0:240+int(900*(1-hp)+300*wear),target,body};
}
inline int warning(float t,float dt,float speed,bool driving){
    if(!driving||speed<1)return 0;
    return t>=8&&t-dt<8?2:t>=4&&t-dt<4?1:0;
}
struct Buff {Id stat;int amount=0;float seconds=0;};
struct Item { Id prop,action;int price=0,refill=0;Buff buff; };
struct Flyer { Id title,body,contact,pinKind,pin; };
struct Target { Id tool,loot;std::map<Id,int> objectives; };
struct Activity {Buff buff;int wager;};
struct Catalog {
    std::map<Id,Item> items;
    std::map<Id,Flyer> flyers;
    std::map<Id,Target> targets;
    std::map<Id,Activity> activities;
    std::map<Id,std::set<Id>> services;
    std::map<Id,std::vector<int>> weapons;
    std::vector<Id> itemGroups,chatter;
    std::map<Id,bool> lanes;
    std::map<Id,Id> bays,servicePois,bankPois,shelves;
    std::map<Id,std::vector<Id>> menus;
    std::map<Id,std::array<float,3>> seatPositions;
    std::array<float,3> berth{};
    std::optional<Id> conversation(int minute,int seated,unsigned seed)const{
        if(seated<2||minute<start||minute>=end||chatter.empty())return {};
        return chatter[(seed+minute/5)%chatter.size()];
    }
    std::set<Id> seats;
    int start=0,end=0,interval=0;
    bool arrival(int minute)const{
        return interval>0&&minute>=start&&minute<end&&(minute-start)%interval==0;
    }
    bool allows(const Id& site,const Id& action,bool stolen=false,bool standard=false,bool low=false)const{
        auto it=services.find(site);
        return it!=services.end()&&it->second.count(action)&&(action!="quick_sale"||(stolen&&standard&&low));
    }
    float smokeZ(const Id& vehicle,float length)const{
        auto b=bays.at(vehicle);return length*(b=="rear"?-.35f:b=="mid"?-.12f:.35f);
    }
};
struct Player {
    std::set<Id> tools,read,looted,toggles;
    std::map<Id,int> proceeds,bag;
    std::map<Id,Buff> buffs;
    std::array<Id,2> quick{};
    Id hand,seat;
    bool cup=false;
    bool reveal(const Catalog& c,const Id& id){
        return c.flyers.count(id)&&read.insert(id).second;
    }
    bool take(const Catalog& c,const Id& target,const Id& objective){
        if(!c.targets.count(target))return false;
        auto& t=c.targets.at(target);
        if((!t.tool.empty()&&!tools.count(t.tool))||!t.objectives.count(objective)||
           !looted.insert(target+"/"+objective).second)return false;
        proceeds[t.loot]+=t.objectives.at(objective);return true;
    }
    bool buy(const Catalog& c,const Id& id,int& cash,bool refill=false){
        if(!hand.empty()||!c.items.count(id))return false;
        auto& item=c.items.at(id);
        if(refill&&(!cup||!item.refill))return false;
        int price=refill?item.refill:item.price;
        if(cash<price)return false;
        cash-=price;hand=id;if(item.refill)cup=false;return true;
    }
    void tick(float dt){
        for(auto it=buffs.begin();it!=buffs.end();)
            if((it->second.seconds-=std::max(dt,0.f))<=0)it=buffs.erase(it);else ++it;
    }
    // Return the prop for animation or world placement. A dropped item remains paid.
    std::optional<Id> use(const Catalog& c,const Id& action){
        if(hand.empty())return {};
        auto& i=c.items.at(hand);
        if(action==i.action){buffs[i.buff.stat]=i.buff;if(i.refill)cup=true;}
        else if(action=="STOW")++bag[hand];
        else if(action!="PUT DOWN"&&action!="THROW")return {};
        hand.clear();return i.prop;
    }
    bool quickUse(const Catalog& c,size_t slot){
        if(slot>=quick.size()||!hand.empty()||!c.items.count(quick[slot])||bag[quick[slot]]<=0)return false;
        hand=quick[slot];--bag[hand];return use(c,c.items.at(hand).action).has_value();
    }
    bool toggle(const Catalog& c,const Id& id){
        if(id=="consumables"||std::find(c.itemGroups.begin(),c.itemGroups.end(),id)==c.itemGroups.end())return false;
        if(!toggles.erase(id))toggles.insert(id);
        return true;
    }
    bool sit(const Catalog& c,const Id& anchor,bool occupied){
        if(!anchor.empty()&&(occupied||!c.seats.count(anchor)))return false;
        seat=anchor;return true;
    }
    bool play(const Catalog& c,const Id& id,int& cash,bool wager=false){
        if(!c.activities.count(id))return false;
        auto& a=c.activities.at(id);
        if(wager&&(!a.wager||cash<a.wager))return false;
        if(wager)cash-=a.wager;
        buffs[a.buff.stat]=a.buff;return true;
    }
};
}
