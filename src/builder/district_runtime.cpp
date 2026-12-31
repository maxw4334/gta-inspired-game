#include "builder/district_json.h"
#include <cstdlib>
#include <fstream>
#include <cstdio>

bool loadGameFile(const char*,std::string&);
std::string userDataPath(const char*);

namespace builder {
static std::map<int,DistrictRow> readDistricts(){
    std::map<int,DistrictRow> out;
    try{
        nlohmann::json data;
        auto fromDisk=[&](const Path& path){
            std::ifstream f(path);
            if(!f)return false;
            if(std::filesystem::file_size(path)>1024*1024)throw std::runtime_error("Oversized districts.json");
            f>>data;return true;
        };
        if(const char* root=std::getenv("BK_MAP")){
            if(!fromDisk(Path(root)/"districts.json"))return {};
        }else if(!fromDisk(userDataPath("maps/port_solace/districts.json")) &&
                  !fromDisk("maps/port_solace/districts.json")){
            std::string text;
            if(!loadGameFile("data/map/port_solace/districts.json",text))return {};
            data=nlohmann::json::parse(text);
        }
        for(auto& r:data.get<std::vector<DistrictRow>>()){
            if(!out.emplace(r.index,r).second)throw std::runtime_error("Duplicate district index");
        }
    }catch(const std::exception& e){
        std::fprintf(stderr,"Ignoring district rules: %s\n",e.what());return {};
    }
    return out;
}
const DistrictRow& districtRules(int index){
    static const auto rows=readDistricts();
    static const DistrictRow empty{};
    auto it=rows.find(index);
    return it==rows.end()?empty:it->second;
}
}
