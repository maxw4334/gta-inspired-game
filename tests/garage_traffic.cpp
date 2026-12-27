#include "game/garage_catalog.h"
#include "game/stop_rules.h"
#include "game/car_security.h"
#include <fstream>
#include <cassert>
#include <iterator>
bool loadGameFile(const char* path, std::string& data) {
    std::ifstream in(path);
    if (!in) return false;
    data.assign(std::istreambuf_iterator<char>(in),{});
    return true;
}
int main() {
    using namespace garage_catalog;
    std::string data;
    assert(loadGameFile("data/garages.json",data));
    auto rows=nlohmann::json::parse(data);
    assert(rows.size()==4);
    for (int i=0;i<4;i++) {
        assert(get(i).name==rows[i]["name"].get<std::string>());
        assert(get(i).allows("ROOT") && get(i).price(0)==0);
    }
    assert(get(-1).name==get(0).name && get(6).name==get(0).name);
    assert(get(1).price(1200)==1020 && !get(1).allows("STITCHING"));
    assert(get(2).allows("UNDERGLOW") && !get(2).allows("TURBO"));
    assert(get(3).stripsTrackers && get(3).trackerPrice==150);
    assert(get(3).hotPrice(24000,1)==2880 && get(3).hotPrice(24000,0)==720);
    assert(get(0).hotPrice(24000,1)==0);
    assert(parse("bad")[1].price(1200)==1020);
    assert(parse(R"([{"kind":1,"priceFactor":-1}])")[1].price(1200)==1020);
    theft::Security s;
    s.devices.push_back({33});
    s.devices.back().pulses=2;
    s.devices.back().alarm=3;
    assert(s.tracked(33) && !s.strip(77) && s.strip(33) && !s.strip(33));
    s.devices.back().tick(20,true,false);
    assert(!s.devices.back().ping && s.devices.back().beep);
    assert(loadGameFile("data/police.json",data));
    auto config=nlohmann::json::parse(data);
    auto rule=stop_rules::parseEnforcement(config);
    assert(rule.redMph==65 && rule.redChance==0.04f && rule.speedChance==0.12f);
    for(int hz : {30,60,120,240}) {
        float timer=0, dt=1.f/hz;
        for(int i=0;i<60*hz;i++) assert(!rule.burst(100,dt,timer));
        int rolls=0;
        for(int i=0;i<60*hz;i++) {
            if(rule.burst(120,dt,timer)) { ++rolls; assert(i>=4*hz-1 && i<=4*hz+1); }
        }
        assert(rolls==1);
        assert(!rule.burst(50,dt,timer) && timer==0);
    }
    config["trafficStops"]["speedChance"]=0;
    assert(stop_rules::parseEnforcement(config).speedChance==0);
}
