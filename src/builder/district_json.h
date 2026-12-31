#pragma once
#include "builder/district.h"
#include <nlohmann/json.hpp>
namespace builder {
inline void from_json(const nlohmann::json& j,DistrictRow& r){
    r={};j.at("id").get_to(r.id);j.at("name").get_to(r.name);j.at("index").get_to(r.index);
    r.style=j.value("style",std::string{});
    r.prefab_weights=j.value("prefab_weights",r.prefab_weights);
    r.exclude=j.value("exclude",r.exclude);
    r.sand_day=j.value("sand_day",1.f);r.sand_evening=j.value("sand_evening",1.f);
    r.sand_night=j.value("sand_night",1.f);checkDistrict(r);
}
inline void to_json(nlohmann::json& j,const DistrictRow& r){
    j={{"id",r.id},{"index",r.index},{"name",r.name}};
    if(!r.style.empty())j["style"]=r.style;
    if(!r.prefab_weights.empty())j["prefab_weights"]=r.prefab_weights;
    if(!r.exclude.empty())j["exclude"]=r.exclude;
    if(r.sand_day!=1)j["sand_day"]=r.sand_day;
    if(r.sand_evening!=1)j["sand_evening"]=r.sand_evening;
    if(r.sand_night!=1)j["sand_night"]=r.sand_night;
}
inline Features readFeatures(const nlohmann::json& j){
    Features f;
    f.interior_type=j.value("interior_type",f.interior_type);
    f.roof_features=j.value("roof_features",f.roof_features);
    if(j.contains("boat_moorings")){
        auto& rows=j.at("boat_moorings");
        if(!rows.is_array())throw std::runtime_error("Expected mooring array");
        for(auto& row:rows){
            Mooring b;row.at("id").get_to(b.id);auto& xyz=row.at("offset");
            if(!xyz.is_array() || xyz.size()!=3)throw std::runtime_error("Expected local XYZ");
            xyz.get_to(b.offset);b.yaw=row.value("yaw",0.f);
            if(row.contains("arrivals")){
                auto& a=row.at("arrivals");
                for(auto k:{"start_minute","end_minute","interval_minutes"})
                    if(!a.at(k).is_number_integer() || a.at(k)<0 || a.at(k)>1440)
                        throw std::runtime_error("Expected integer schedule minutes");
                b.arrivals=ArrivalWindow{a.at("start_minute").get<int>(),a.at("end_minute").get<int>(),a.at("interval_minutes").get<int>()};
            }
            f.boat_moorings.push_back(b);
        }
    }
    checkFeatures(f);return f;
}
inline void writeFeatures(nlohmann::json& j,const Features& f){
    checkFeatures(f);
    if(f.interior_type!="none")j["interior_type"]=f.interior_type;
    if(!f.roof_features.empty())j["roof_features"]=f.roof_features;
    for(auto& b:f.boat_moorings){
        nlohmann::json row={{"id",b.id},{"offset",b.offset},{"yaw",b.yaw}};
        if(b.arrivals){
            auto [a,z,dt]=*b.arrivals;
            row["arrivals"]={{"start_minute",a},{"end_minute",z},{"interval_minutes",dt}};
        }
        j["boat_moorings"].push_back(row);
    }
}
}
