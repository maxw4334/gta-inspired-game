#pragma once
#include "game/neighborhood.h"
#include <nlohmann/json.hpp>
#include <stdexcept>
namespace payday_rules {
enum class Source { OfficeNote,Teller };
enum class Method { EnterCode,PlantExplosive };
struct Rules {
    float code,charge,radius,delay;
    int bonus,capacity;
    std::vector<int> cuts;
    std::string cabinet,desk;
    explicit Rules(const nlohmann::json& j){
        auto& b=j.at("backend");
        code=b.at("enter_code").at("seconds");
        charge=b.at("plant_explosive").at("seconds");
        radius=b.at("plant_explosive").at("alert_radius");
        delay=b.at("clean_delay");bonus=b.at("bonus");capacity=b.at("bag_count");
        b.at("fence_cut_percent").get_to(cuts);
        cabinet=b.value("med_cabinet","");desk=b.value("desk_bonus_item","");
        if(capacity<1||capacity>2||charge<=0||code<=charge||radius<=0||delay<=0||bonus<0||
            cuts.empty()||std::any_of(cuts.begin(),cuts.end(),[](int c){return c<0||c>100;}))
            throw std::invalid_argument("Invalid payday backend");
    }
};
struct Bag { int marked_bills=0,key_valuables=0; };
struct Run {
    bool known=false,opened=false,loud=false,dyed=false;
    bool suspect_recognized=false,vehicle_recognized=false,clean_getaway=false;
    bool usedCabinet=false,usedDesk=false;
    int cash_take=0;
    float breach=0,hidden=0,beep=0;
    std::vector<Bag> bags;
    void learn(Source){known=true;}
    bool start(const Rules& r,Method mode,int& charges){
        if(opened||breach>0)return false;
        if(mode==Method::EnterCode){if(!known)return false;breach=r.code;}
        else{if(charges<=0)return false;--charges;loud=true;breach=r.charge;}
        return true;
    }
    // One-shot alert event for the simulation, zero for quiet or unfinished.
    float tick(const Rules& r,float dt){
        dt=std::max(dt,0.f);beep=std::max(0.f,beep-dt);
        if(breach<=0)return 0;
        breach=std::max(0.f,breach-dt);
        if(breach>0)return 0;
        opened=true;return loud?r.radius:0;
    }
    bool collect(const Rules& r,Bag b,bool jammer){
        if(!opened||bags.size()>=size_t(r.capacity)||b.marked_bills<0||b.key_valuables<0||
           (!b.marked_bills&&!b.key_valuables))return false;
        bags.push_back(b);
        if(b.marked_bills&&!jammer){dyed=suspect_recognized=true;beep=1.5f;}
        return true;
    }
    std::optional<Bag> drop(){
        if(bags.empty())return {};
        auto last=bags.back();bags.pop_back();return last;
    }
    float sprint()const{return bags.size()==2?.92f:1.f;}
    float recognition()const{return dyed?1.5f:1.f;}
    void disguise(){dyed=suspect_recognized=false;}
    void respray(){vehicle_recognized=false;}
    int fence(const Rules& r,size_t tier){
        if(tier>=r.cuts.size())return 0;
        int64_t marked=0;
        for(auto& b:bags){marked+=b.marked_bills;b.marked_bills=0;}
        std::erase_if(bags,[](auto b){return !b.key_valuables;});
        return int(marked*(100-r.cuts[tier])/100);
    }
    int escape(const Rules& r,float dt,bool inSight,bool leftSite){
        if(clean_getaway)return 0;
        if(inSight)suspect_recognized=true;
        if(!leftSite||inSight||(!cash_take&&bags.empty()))hidden=0;
        else hidden+=std::max(0.f,dt);
        if(hidden<r.delay)return 0;
        clean_getaway=true;return r.bonus;
    }
    bool pickup(const Rules& r,neighborhood::Player& p,bool desk){
        if(desk){
            if(usedDesk||r.desk.empty())return false;
            p.tools.insert(r.desk);usedDesk=true;
        }else{
            if(usedCabinet||r.cabinet.empty())return false;
            for(auto& slot:p.quick)slot="sandwich";
            p.bag["sandwich"]=std::max(2,p.bag["sandwich"]);usedCabinet=true;
        }
        return true;
    }
};
}
