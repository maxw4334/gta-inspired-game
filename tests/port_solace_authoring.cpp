// g++ -std=c++20 -Isrc tests/port_solace_authoring.cpp -o /tmp/author && /tmp/author
#include <string>
#include <filesystem>
#include <cassert>
#include <chrono>
static auto root=std::filesystem::temp_directory_path()/("ba-test-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
std::string userDataPath(const char* file){return (root/file).string();}
#include "game/map_authoring.h"
enum class Kind{Diner,Nightclub,Bank,GasStation,Construction,Docks,Motel,Mansion,Airstrip,Garage};
struct Location{std::string name;map_authoring::Point pos;};
int main(){
    using namespace map_authoring;
    Plan p;
    assert(read(p)&&p.jobs.empty());
    Point at{835,7,-396};
    p.set(at,1);
    assert(p.modeAt(at)==1 && !p.modeAt({835,0,-396}));
    p.set(at,2);assert(p.controls.size()==1 && p.modeAt(at)==2);
    p.set(at,0);assert(p.controls.empty());p.set(at,1);
    std::vector<Location> places={{"A",{1,0,10}},{"B",{9,0,10}}};
    for(int i=0;i<6;i++){
        Job j;j.type=i;j.start={float(i*5),2,10};j.title="Job "+std::to_string(i);
        j.brief="Briefing with \"quotes\"\nand a new line";
        j.source=site(places[0]);if(j.delivery())j.dest=site(places[1]);
        p.jobs.push_back(j);
    }
    assert(save(p));
    Plan q;assert(read(q)&&q.jobs.size()==6&&q.modeAt(at)==1);
    std::swap(places[0],places[1]);
    for(auto& j:q.jobs){assert(j.brief==p.jobs[0].brief && resolve(places,j.source)==1);}
    places.push_back(places.back());assert(resolve(places,p.jobs[0].source)==-1);
    places.clear();assert(resolve(places,p.jobs[0].source)==-1);
    assert(eligible(1,Kind::Garage,true)&&!eligible(2,Kind::Garage));
    q.jobs.erase(q.jobs.begin());q.jobs[0].pay=2500;assert(save(q));
    assert(read(p)&&p.jobs.size()==5&&p.jobs[0].pay==2500);
    q.jobs[0].dest=q.jobs[0].source;assert(!save(q));
    assert(read(p)&&p.jobs[0].dest.name=="B");
    q=p;q.jobs[0].start=q.jobs[1].start;assert(!save(q));
    q=p;q.jobs[0].type=6;assert(!save(q));
    std::ofstream(file())<<"BA1 0 3";
    assert(!read(p)&&p.jobs.size()==5);
    std::filesystem::remove_all(root);
}
