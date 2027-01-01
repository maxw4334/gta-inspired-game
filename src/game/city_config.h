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
    if(table.at("version")!=2 || rows.size()!=W_COUNT)throw std::invalid_argument("weapon count");
    WeaponDef pending[W_COUNT];
    for(int i=0;i<W_COUNT;i++){
        const auto& r=rows.at(i);
        auto& w=pending[i]; w=WEAPONS[i];
        constexpr const char* slots[]={"sidearm","longarm","heavy","throwable"};
        constexpr const char* paths[]={"contact","hitscan","bounce","fire","impact","rocket"};
        if(r.at("id")!=i || r.at("name")!=w.name || r.at("mesh_id")!=w.mesh || r.at("proxy")!=w.proxy ||
           r.at("slot")!=slots[int(w.slot)] || r.at("family")!=w.family || r.at("trajectory")!=paths[int(w.projectile.path)] ||
           r.at("caliber")!=w.caliber || r.at("fire_style")!=w.style || r.at("drive_by")!=w.driveBy ||
           r.at("twoHanded")!=w.twoHanded || r.at("sound")!=w.sound)throw std::invalid_argument("weapon identity");
        auto number=[](const json& value,double lo,double hi,bool integer=false){
            if(!value.is_number() || (integer && !value.is_number_integer()))throw std::invalid_argument("weapon field type");
            double n=value.get<double>();
            if(!(lo<=n && n<=hi))throw std::invalid_argument("weapon value");
            return n;
        };
        auto whole=[&](const char* k,int lo,int hi){return int(number(r.at(k),lo,hi,true));};
        w.tier=whole("tier",0,5);w.exclusive=r.at("shop_exclusive").get<bool>();
        w.damage=float(number(r.at("damage"),0,10000));w.interval=float(number(r.at("interval"),.01,60));
        w.accuracy=whole("accuracy",0,100);w.handling=whole("handling",0,100);
        w.spread=(100-w.accuracy)*.001f;
        w.pellets=whole("pellets",1,32);w.range=float(number(r.at("range"),.1,2000));
        w.mag=whole("mag_size",i?1:0,i?200:0);w.maxReserve=whole("reserve_ammo",0,2000);
        w.reload=float(number(r.at("reload"),i?.05:0,60));
        w.price=whole("price",0,1000000);w.ammoPrice=whole("ammoPrice",i?1:0,20000);
        w.ammoPack=whole("ammoPack",i?1:0,1000);w.impulse=float(number(r.at("impulse"),0,100));
        const auto& a=r.at("attachments");
        w.suppressor=a.at("suppressor").get<bool>();
        w.extended=int(number(a.at("extended_mag"),0,300,true));
        w.zoom=float(number(a.at("zoom"),1,8));
        if((w.extended && w.extended<=w.mag) || (w.projectile.path!=armory::Path::Hitscan && w.compatible()) ||
           a.at("optic")!=(w.zoom>2?"scope":w.zoom>1?"red_dot":"none"))throw std::invalid_argument("attachment");
        auto& f=w.projectile;
        const auto& j=r.at("projectile");
        const bool live=f.path!=armory::Path::Contact && f.path!=armory::Path::Hitscan;
        f.speed=float(number(j.at("speed"),live?1:0,200));
        f.fuse=float(number(j.at("fuse"),live?.05:0,12));
        f.power=float(number(j.at("blast_power"),live?.05:0,4));
        f.gravity=float(number(j.at("gravity"),0,50));
        f.acceleration=float(number(j.at("acceleration"),0,100));
        if((f.path==armory::Path::Rocket && (f.gravity || f.acceleration<=0)) ||
           (live && f.path!=armory::Path::Rocket && (f.acceleration || f.gravity<=0)))
            throw std::invalid_argument("projectile motion");
    }
    retail=shops;
    std::copy(pending,pending+W_COUNT,WEAPONS);
    return c;
}
}
