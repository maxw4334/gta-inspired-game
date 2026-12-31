#pragma once
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <string>
#include <vector>
#include <algorithm>

// Editor and runtime share one versioned sidecar. No generated node or landmark
// indices survive a rebuild. A renamed/missing target disables that job.
std::string userDataPath(const char* file);
namespace map_authoring {
struct Point {
    float x=0,y=0,z=0;
    bool valid() const { return std::abs(x)<100000 && std::abs(y)<10000 && std::abs(z)<100000; }
    bool within(Point b,float r) const {
        return std::abs(y-b.y)<2 && (x-b.x)*(x-b.x)+(z-b.z)*(z-b.z)<r*r;
    }
};
struct Site { std::string name; Point pos; };
struct Job {
    Point start;
    int type=3, pay=1500;
    std::string contact="Contact", title="New job", brief;
    Site source,dest;
    bool delivery() const { return type==1 || type==3; }
    bool valid() const {
        return start.valid() && type>=0 && type<6 && pay>=0 && pay<=10000000 &&
            !contact.empty() && contact.size()<=64 && !title.empty() && title.size()<=120 &&
            brief.size()<=1500 && source.pos.valid() && !source.name.empty() &&
            dest.pos.valid() && (!delivery() || (!dest.name.empty() && !source.pos.within(dest.pos,3)));
    }
};
struct Junction { Point pos; int mode=1; }; // 1 lights, 2 all-way stop
struct Plan {
    std::vector<Junction> controls;
    std::vector<Job> jobs;
    int modeAt(Point at) const {
        for (auto& j:controls) if (j.pos.within(at,1.f)) return j.mode;
        return 0;
    }
    void set(Point at,int mode) {
        std::erase_if(controls,[&](const auto& j){return j.pos.within(at,1.f);});
        if (mode) controls.push_back({at,mode});
    }
    bool valid() const {
        if (controls.size()>4096 || jobs.size()>128) return false;
        for (auto& j:controls) if (!j.pos.valid() || j.mode<1 || j.mode>2) return false;
        for (size_t i=0;i<jobs.size();++i) {
            if (!jobs[i].valid()) return false;
            for (size_t k=0;k<i;++k) if (jobs[k].start.within(jobs[i].start,4.f)) return false;
        }
        return true;
    }
};
inline std::ostream& operator<<(std::ostream& f, Point p) {return f<<p.x<<' '<<p.y<<' '<<p.z;}
inline std::istream& operator>>(std::istream& f, Point& p) {return f>>p.x>>p.y>>p.z;}
inline std::filesystem::path file() { return userDataPath("maps/port_solace/authoring.v1"); }
inline bool read(Plan& out) {
    std::error_code ec;
    auto path=file();
    if (!std::filesystem::exists(path,ec)) { if(ec)return false; out={}; return true; }
    if (std::filesystem::file_size(path,ec)>4*1024*1024 || ec) return false;
    std::ifstream f(path);
    std::string version; size_t n,m;
    if (!(f>>version>>n>>m) || version!="BA1" || n>4096 || m>128) return false;
    Plan p; p.controls.resize(n);p.jobs.resize(m);
    for(auto& j:p.controls) if(!(f>>j.pos>>j.mode)) return false;
    for(auto& j:p.jobs)
        if(!(f>>j.start>>j.type>>j.pay>>std::quoted(j.contact)>>std::quoted(j.title)>>std::quoted(j.brief)
             >>std::quoted(j.source.name)>>j.source.pos>>std::quoted(j.dest.name)>>j.dest.pos))return false;
    if(!(f>>std::ws).eof() || !p.valid()) return false;
    out=std::move(p);return true;
}
inline bool save(const Plan& p) {
    if(!p.valid()) return false;
    auto path=file(),tmp=path; tmp+=".tmp";
    std::error_code ec;
    std::filesystem::create_directories(path.parent_path(),ec);
    if(ec) return false;
    std::ofstream f(tmp);
    f<<std::setprecision(9)<<"BA1 "<<p.controls.size()<<' '<<p.jobs.size()<<'\n';
    for(auto& j:p.controls) f<<j.pos<<' '<<j.mode<<'\n';
    for(auto& j:p.jobs)
        f<<j.start<<' '<<j.type<<' '<<j.pay<<' '<<std::quoted(j.contact)<<' '<<std::quoted(j.title)
         <<' '<<std::quoted(j.brief)<<' '<<std::quoted(j.source.name)<<' '<<j.source.pos<<' '
         <<std::quoted(j.dest.name)<<' '<<j.dest.pos<<'\n';
    f.close(); if(!f)return false;
    std::filesystem::rename(tmp,path,ec);
    return !ec;
}
template<class V> Point point(const V& p){return {p.x,p.y,p.z};}
template<class L> Site site(const L& l){return {l.name,point(l.pos)};}
template<class List> int resolve(const List& list,const Site& s){
    int match=-1;
    for(size_t i=0;i<list.size();i++) if(list[i].name==s.name && s.pos.within(point(list[i].pos),3.f)){
        if(match>=0)return -1;
        match=int(i);
    }
    return match;
}
template<class T> bool eligible(int type,T t,bool dest=false) {
    const bool diner=t==T::Diner, club=t==T::Nightclub, bank=t==T::Bank, gas=t==T::GasStation;
    const bool yard=t==T::Construction || t==T::Docks || t==T::Motel || t==T::Mansion;
    const bool air=t==T::Airstrip;
    if (dest && type==1) return t==T::Docks || t==T::Garage || air;
    switch(type){
        case 0:return yard || gas || air || diner || club;
        case 1:return yard || gas || air || club;
        case 2:return diner || club || bank || gas;
        case 3:return yard || gas || air || diner || club || bank || (dest && t==T::Garage);
        case 4:return yard || gas || diner || club || bank;
        case 5:return yard || gas || air;
        default:return false;
    }
}
}
