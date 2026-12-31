#include "game/game.h"
#include <sstream>
#include <algorithm>
#include <cmath>

std::vector<Game::DevRow> Game::devRows() const {
    std::vector<DevRow> rows;
    for(int i=0;i<int(pilot::names.size());++i)
        rows.push_back({"Planes",pilot::names[i],"plane "+std::to_string(i)});
    for(const auto& v:vehicleLib.defs) {
        const auto type=v.style+" "+v.body+" "+v.id;
        const char* group=type.find("police")!=std::string::npos || v.id=="swat" ? "Police" :
            type.find("boat")!=std::string::npos ? "Boats" :
            type.find("plane")!=std::string::npos ? "Planes" :
            type.find("truck")!=std::string::npos || type.find("pickup")!=std::string::npos ? "Trucks" : "Cars";
        rows.push_back({group,v.name,"spawn "+v.id});
    }
    for(int i=1;i<W_COUNT;i++) rows.push_back({"Weapons",WEAPONS[i].name,"weapon "+std::to_string(i)});
    for(auto cmd:{"repair","fill","maxmods","enter","belt"}) rows.push_back({"Vehicle",cmd,cmd});
    for(auto cmd:{"weapons","ammo","god","bandana","cash 1000","cash 50000","cash 1000000","goods","bills","cloner","scanner","laser","jammers","kit","tag","armor"})
        rows.push_back({"Player",cmd,cmd});
    for(auto cmd:{"home","airfield","sawgrass","docks","fence","mods","waypoint"})
        rows.push_back({"Travel",cmd,std::string("go ")+cmd});
    for(auto d:{District::Downtown,District::Midtown,District::Residential,District::Glades,District::Beach,District::Keys,District::Brava,District::Port,District::Industrial}) {
        for(int i=0;i<int(world.data.landmarks.size());++i) {
            auto p=world.data.landmarks[i].pos;
            if(world.data.districtAt(p.x,p.z)==d) {
                rows.push_back({"Districts",districtName(d),"place "+std::to_string(i)}); break;
            }
        }
    }
    for(int i=0;i<int(world.data.landmarks.size());++i)
        rows.push_back({"Places",world.data.landmarks[i].name,"place "+std::to_string(i)});
    for(auto cmd:{"never","freeze","cleartraffic","reset"}) rows.push_back({"World",cmd,cmd});
    for(int i=0;i<=5;i++) rows.push_back({"Police","Stars "+std::to_string(i),"wanted "+std::to_string(i)});
    for(int i=0;i<=3;i++) rows.push_back({"Auto Drive","Speed "+std::to_string(i),"drive "+std::to_string(i)});
    return rows;
}
std::string Game::devCommand(std::string command) {
    std::istringstream in(command);
    std::string k,arg,extra; in>>k; in>>arg;
    if(in>>extra) return "Too many arguments";
    float x=0; std::istringstream number(arg);
    bool numeric=bool(number>>x)&&std::isfinite(x)&&!(number>>extra);
    auto integer=[&](int hi){return numeric && x>=0 && x<=hi && x==std::floor(x);};
    if(k=="plane"){
        if(!integer(3))return "plane 0..3";
        if(!flight.spawn||!flight.ready())return "Flight controller unavailable";
        if(current||transfer.remaining>0||tumble.down||garage.open||rollOut.car||wastedTimer>=0||bustedTimer>=0)
            return "Stand on foot in a clear area";
        auto* body=flight.spawn(int(x),player.position(),player.yaw);
        if(!body)return "No clear aircraft spawn";
        if(dev.drive&&!boardPlane(body,int(x)))return "Plane spawned, boarding unavailable";
        return pilot::names[int(x)];
    }
    if(k=="spawn" && flight.active)return "Leave the aircraft first";
    if(k=="spawn") {
        if(transfer.remaining>0 || garage.open || rollOut.car) return "Finish vehicle transfer first";
        for(auto& d:vehicleLib.defs) if(d.id==arg) {devSpawn(d,dev.drive); return d.name;}
        return "Unknown vehicle";
    }
    if(k=="place" && integer(int(world.data.landmarks.size())-1)) devGo(world.data.landmarks[int(x)].pos);
    else if(k=="go") {
        if(arg=="waypoint") {vec2 q; if(!navTarget(q)) return "No destination"; devGo(vec3(q.x,world.data.heightAt(q.x,q.y),q.y));}
        else {
            const Landmark* best=nullptr; float dist=1e9f;
            for(auto& l:world.data.landmarks) {
                if(!((arg=="home"&&l.type==LandmarkType::Safehouse)||(arg=="airfield"&&l.type==LandmarkType::Airstrip)||
                    (arg=="sawgrass"&&l.name.find("Sawgrass")!=std::string::npos)||(arg=="docks"&&l.type==LandmarkType::Docks)||
                    (arg=="mods"&&garageGroup(l)==2)||(arg=="fence"&&shop_loot::buyer(l.name)!=shop_loot::Buyer::None))) continue;
                float d=glm::length(l.pos-playerTargetPos()); if(d<dist){dist=d;best=&l;}
            }
            if(!best) return "Location unavailable";
            devGo(best->pos);
        }
    }
    else if(k=="drive" && integer(3)) {
        if(!x) traffic.autoDrive.stop("Cancelled");
        else if(!current||!nav.picked||wantedStars||racing()) return "Set GPS while driving without heat";
        else traffic.autoDrive.start(int(x));
    }
    else if(k=="wanted" && integer(5)) {
        dev.quiet=false; dev.fixedStars=int(x); clearWanted(nullptr);
        traffic.reports.pending={}; traffic.reports.cancelCall();
        if(x) forceWanted(int(x),playerTargetPos());
    }
    else if(k=="freeze") {dev.fixedStars=wantedStars; dev.freezeWanted=!dev.freezeWanted; dev.quiet=false;}
    else if(k=="never") {dev.quiet=!dev.quiet;dev.freezeWanted=false;if(dev.quiet)clearWanted(nullptr);}
    else if(k=="cleartraffic") {
        for(size_t i=vehicles.size();i-->0;) {
            auto& e=vehicles[i];
            if(e.ai && !e.mission && !e.police && e.v.get()!=current && !e.v->kept) eraseVehicle(e.v.get());
        }
    }
    else if(k=="density"&&numeric) dev.density=std::clamp(x,0.f,200.f);
    else if(k=="sim"&&numeric) dev.pace=std::clamp(x,.25f,2.f);
    else if(k=="rear"&&numeric) dev.rear=std::clamp(x,.5f,2.5f);
    else if(k=="esc"&&integer(1)) g_settings.esc=x?2:0;
    else if(k=="reset") {dev.pace=dev.power=dev.grip=dev.rear=1;dev.density=100;g_settings.esc=2;if(current) current->consoleBrakeScale=1;}
    else if(k=="god") dev.god=!dev.god;
    else if(k=="ammo") dev.ammo=!dev.ammo;
    else if(k=="belt") dev.belt=!dev.belt;
    else if(k=="enter") dev.drive=!dev.drive;
    else if(k=="bandana") player.outfit.mask=!player.outfit.mask;
    else if(k=="cloner") traffic.security.keyCloner=true;
    else if(k=="scanner") gadgets.scanner=storeScanner=true;
    else if(k=="laser") gadgets.laser=true;
    else if(k=="tag") gadgets.tag=true;
    else if(k=="jammers") gadgets.jammers=3;
    else if(k=="kit") circuitKit=true;
    else if(k=="armor") playerArmor=100;
    else if(k=="cash" && integer(1000000)) money=std::min(money,2000000000-int(x))+int(x);
    else if(k=="goods") {if(!fenceBag.take(5000,shop_loot::Kind::Cargo)) return "Bag full";}
    else if(k=="bills") marked=std::min(marked,1999990000)+10000;
    else if(k=="weapon"&&integer(W_COUNT-1)&&x>0) arsenal.give(int(x),int(x)==W_GRENADE?10:200);
    else if(k=="weapons") {for(int i=1;i<W_COUNT;i++) arsenal.give(i,i==W_GRENADE?10:200);}
    else if(!current) return "Unknown command or no vehicle";
    else if(k=="brake"&&numeric) current->consoleBrakeScale=std::clamp(x,.5f,2.5f);
    else if(k=="repair") current->repair();
    else if(k=="fill") current->fuel=1;
    else if(k=="maxmods") {
        if(current->speed()>1) return "Stop first";
        auto m=current->mods; m.engine=m.brakes=m.springs=3; m.turbo=current->def.ev?0:2; m.tyres=3; m.clamp(); current->fit(m);
    } else return "Unknown command";
    return command+" applied";
}

float Game::devGet(const std::string& key) const {
    if(key=="brake") return current?current->consoleBrakeScale:1.f;
    if(key=="rear") return dev.rear;
    if(key=="density") return dev.density;
    if(key=="esc") return g_settings.esc!=0;
    if(key=="sim") return dev.pace;
    if(key=="wanted") return wantedStars;
    if(key=="drive") return traffic.autoDrive.speed;
    return 0;
}

bool Game::boardPlane(Vehicle* body,int kind){
    if(current||traffic.security.attempt.active||!body||body->occupied||body->wrecked||!flight.board({body,kind},firstPerson))return false;
    traffic.autoDrive.stop("Boarded plane");
    current=body;body->occupied=body->playerDriving=body->driven=true;
    player.velocity=vec3(0);player.setEnabled(false);
    camDist=body->def.size.z*1.25f+2.8f;
    return true;
}

bool Game::pilotInput(){
    if(flight.active && current!=flight.active)flight.clear();
    if(!input->a.enterExitPressed||paused||showMap||shopOpen>=0||garage.open||transfer.remaining>0||
       tumble.down||wastedTimer>=0||bustedTimer>=0)return false;
    if(flight.active){
        vec3 door;
        if(!flight.leave(door)){showToast("Land and stop with room to exit");return true;}
        float yaw=std::atan2(current->forward().x,current->forward().z);
        current->occupied=current->playerDriving=false;
        current=nullptr;player.setEnabled(true);player.teleport(door,yaw);
        player.velocity=vec3(0);camDist=4.2f;
        return true;
    }
    if(current||!flight.nearby||!flight.ready()||traffic.security.attempt.active)return false;
    auto c=flight.nearby(player.position(),4.5f);
    if(!c.body)return false;
    if(!boardPlane(c.body,c.kind))showToast("Cannot board this aircraft");
    return true;
}
