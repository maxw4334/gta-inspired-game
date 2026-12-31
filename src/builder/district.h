#pragma once
#include "builder/document.h"
#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <string_view>

namespace builder {
inline void checkDistrict(const DistrictRow& r){
    if(r.index<0 || r.index>255)throw std::runtime_error("Invalid district index");
    for(auto& [id,w]:r.prefab_weights)
        if(id.empty() || !std::isfinite(w) || w<0 || w>10000)throw std::runtime_error("Invalid prefab weight in "+r.id);
    for(float v:{r.sand_day,r.sand_evening,r.sand_night})
        if(!std::isfinite(v) || v<0 || v>8)throw std::runtime_error("Invalid sand density in "+r.id);
}
inline void checkFeatures(const Features& f){
    if(f.interior_type!="none" && f.interior_type!="parallax" && f.interior_type!="walkable_hero")
        throw std::runtime_error("Invalid interior_type");
    std::set<Id> keys;
    for(auto& id:f.roof_features)
        if(id.empty() || !keys.insert(id).second)throw std::runtime_error("Bad roof feature");
    keys.clear();
    for(auto& b:f.boat_moorings){
        if(b.id.empty() || !keys.insert(b.id).second || !std::isfinite(b.yaw))throw std::runtime_error("Bad mooring");
        for(float x:b.offset)if(!std::isfinite(x) || std::abs(x)>10000)throw std::runtime_error("Bad mooring offset");
        if(b.arrivals){
            auto [a,z,dt]=*b.arrivals;
            if(a<0 || a>=1440 || z<0 || z>=1440 || a==z || dt<1 || dt>1440)
                throw std::runtime_error("Invalid mooring arrival window");
        }
    }
}
// 'fits' checks recipe availability, shoreline, footprint and other site constraints.
// An empty result means leave the lot vacant. Never reroll into an excluded model.
template<class Fits>
inline Id chooseFill(const DistrictRow& r,float roll,Fits fits){
    double total=0;
    auto ok=[&](const auto& id,float w){return w>0 && !r.exclude.count(id) && fits(id);};
    for(auto& [id,w]:r.prefab_weights)if(ok(id,w))total+=w;
    double at=std::clamp(roll,0.f,.99999994f)*total;
    for(auto& [id,w]:r.prefab_weights)if(ok(id,w) && (at-=w)<0)return id;
    return {};
}
inline float sandWeight(const DistrictRow& r,float hour){
    return hour>=7 && hour<18?r.sand_day:hour>=18 && hour<23?r.sand_evening:r.sand_night;
}
// Absolute simulation minutes. Return one event per berth for each scheduled
// minute in (previous,now], even if the clock skips ticks or crosses midnight.
template<class Emit>
void arrivals(const Features& f,int64_t previous,int64_t now,Emit emit){
    if(now<=previous || now<0)return;
    for(auto& b:f.boat_moorings)if(b.arrivals && b.arrivals->interval_minutes>0){
        auto [a,z,dt]=*b.arrivals;
        int span=(z-a+1440)%1440;
        for(int64_t day=std::max<int64_t>(0,previous)/1440-1;day<=now/1440;++day){
            int64_t start=day*1440+a;
            for(int64_t t=start;t<start+span && t<=now;t+=dt)
                if(t>=0 && t>previous)emit(b,t);
        }
    }
}
template<class Visit>
void visitSites(const Document& d,std::string_view interior,Visit visit){
    auto match=[&](auto& v){return interior.empty() || v.features.interior_type==interior;};
    for(auto& p:d.pois)if(match(p))visit(p.id,p.position,p.features);
    for(auto& o:d.objects)if(match(o) && !d.overlay.deleted.count(o.id)){
        auto it=d.overlay.transforms.find(o.id);
        visit(o.id,it==d.overlay.transforms.end()?o.position:it->second.position,o.features);
    }
}
}

namespace builder {
// Loaded once per game/editor process. World generation and pedestrian spawning
// share the same immutable table, including during a background rebuild.
const DistrictRow& districtRules(int index);
}

namespace builder {
// POIs are fixed world anchors. A placed building supplies its live translation,
// rotation and scale so the dock owner can transform the local offset with
// the same transform used for its mesh. No dependence on the renderer.
template<class Emit>
void diningArrivals(const Document& d,int64_t previous,int64_t now,Emit emit){
    auto send=[&](const auto& row,const Transform& pose,const V3& scale){
        arrivals(row.features,previous,now,[&](const Mooring& m,int64_t minute){
            emit(row.id,pose,scale,m,minute);
        });
    };
    for(auto& p:d.pois)send(p,{p.position,{}},{1,1,1});
    for(auto& o:d.objects){
        if(o.features.boat_moorings.empty() || d.overlay.deleted.count(o.id))continue;
        auto it=d.overlay.transforms.find(o.id);
        send(o,it==d.overlay.transforms.end()?Transform{o.position,o.rotation}:it->second,o.scale);
    }
}
template<class LayerType,class Emit>
void placedArrivals(const LayerType& layer,int64_t previous,int64_t now,Emit emit){
    for(auto& o:layer.objects)
        arrivals(o.features,previous,now,[&](const Mooring& m,int64_t minute){
            emit(o.id,Transform{o.position,o.rotation},o.scale,m,minute);
        });
}
}
