#pragma once
#include "game/city.h"
#include "game/weapons.h"
#include <nlohmann/json.hpp>
#include <stdexcept>
namespace city {
inline Config load(const std::string& vehicles,const std::string& venues,const std::string& guns){
    using nlohmann::json;
    Config c;
    auto fleet=json::parse(vehicles);
    int totals[6]={};
    for(const auto& v:fleet.at("vehicles"))if(v.contains("district_weights")){
        Weight r{v.at("id").get<std::string>(),{}};
        int k=0;
        for(auto name:{"city","beach","residential","industrial","rural","other"}){
            int n=v.at("district_weights").at(name).get<int>();
            if(n<0 || n>100 || (totals[k]+=n)>100)throw std::invalid_argument("district weights");
            r.w[k++]=n;
        }
        c.weights.push_back(r);
    }
    auto doc=json::parse(venues);
    Retail shops{};
    for(auto& location:doc.at("retail")){
        auto stock=location.at("inventory").get<std::vector<std::string>>();
        auto has=[&](const char* category){return std::find(stock.begin(),stock.end(),category)!=stock.end();};
        bool till=location.at("register").get<bool>();
        auto type=location.at("type").get<std::string>();
        if(type=="Clothes"){shops.clothing=has("outfits");shops.clothesTill=till;}
        if(type=="Store"){shops.tools=has("tools");shops.consumables=has("consumables");shops.storeTill=till;}
        if(type=="Burger"){shops.food=has("food");shops.foodTill=till;}
    }
    const auto& d=doc.at("drive_thru");
    auto& v=c.venue;
    auto point=[](const json& xy){return Point{xy.at(0).get<float>(),xy.at(1).get<float>()};};
    if(doc.at("version")!=1 || d.at("spline").size()!=7 || d.at("board")!=1 || d.at("window")!=5)throw std::invalid_argument("lane");
    for(int i=0;i<7;i++)v.lane[i]=point(d.at("spline").at(i));
    v.cardio=point(doc.at("gym").at("cardio"));v.bag=point(doc.at("gym").at("bag"));
    v.price=d.at("price");v.healing=d.at("healing");v.radius=d.at("radius");
    if(v.price<=0 || v.healing<=0 || v.healing>100 || !(v.radius>0 && v.radius<7))throw std::invalid_argument("venue");
    v.enabled=true;
    auto table=json::parse(guns);
    auto& rows=table.at("weapons");
    if(table.at("version")!=1 || rows.size()!=W_COUNT)throw std::invalid_argument("weapon count");
    WeaponDef pending[W_COUNT];
    for(int i=0;i<W_COUNT;i++){
        auto& r=rows.at(i);
        if(r.at("id")!=i || r.at("name")!=WEAPONS[i].name || r.at("slot").get<std::string>().empty())throw std::invalid_argument("weapon id");
        auto& w=pending[i];w=WEAPONS[i];
        w.damage=r.at("damage");w.interval=r.at("interval");w.spread=r.at("spread");
        w.pellets=r.at("pellets");w.range=r.at("range");w.mag=r.at("mag");
        w.reload=r.at("reload");w.automatic=r.at("automatic");w.price=r.at("price");
        w.ammoPrice=r.at("ammoPrice");w.ammoPack=r.at("ammoPack");w.impulse=r.at("impulse");
        if(w.interval<.01f || w.interval>60 || w.pellets<1 || w.pellets>32 || w.mag<(i?1:0) || w.mag>1000 ||
           w.damage<0 || w.damage>10000 || w.price<0 || w.ammoPrice<0 || w.ammoPack<0 || w.range<=0 || w.range>2000 ||
           w.spread<0 || w.spread>1 || w.reload<0 || w.reload>60 || w.impulse<0 || w.impulse>100)throw std::invalid_argument("weapon values");
    }
    retail=shops;
    std::copy(pending,pending+W_COUNT,WEAPONS);
    return c;
}
}
