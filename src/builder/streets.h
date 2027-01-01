#pragma once
#include "document.h"
#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <cstdio>
#include <nlohmann/json.hpp>
namespace builder {
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE(Street,id,root_name,suffix,display_name,route_code,district_id,tts_clip_id,is_user_locked)

inline const Street& streetFor(const Document& d,const Road& r){
    auto i=d.streets.find(r.street_id);
    if(i!=d.streets.end())return i->second;
    auto msg="Missing street_id '"+r.street_id+"' on "+r.id;
    std::fprintf(stderr,"%s\n",msg.c_str());
    throw std::invalid_argument(msg);
}
inline void classifyStreet(Street& s,const Road& r){
    if(s.is_user_locked)return;
    s.suffix=r.kind=="ramp"?"Ramp":r.tier==1?"Expressway":
        r.tier==2?(r.bridge?"Causeway":"Boulevard"):r.tier==3?"Avenue":"Street";
    s.route_code=r.tier==1?"PS-"+s.id.substr(1):"";
    s.display_name=s.root_name+" "+s.suffix;
    s.tts_clip_id=s.id+"_"+s.suffix;
}
inline void repairStreets(Document& d,const Document* old=nullptr){
    std::map<Id,const Node*> nodes;
    std::map<Id,std::vector<Road*>> arms;
    std::map<Id,const Road*> prior;
    if(old)for(auto& r:old->roads)prior[r.id]=&r;
    for(auto& n:d.nodes)nodes[n.id]=&n;
    std::set<Id> used,roots;
    for(auto& [id,s]:d.streets)roots.insert(s.root_name);
    for(auto& r:d.roads){
        if(!nodes.count(r.a)||!nodes.count(r.b))throw std::invalid_argument("Unknown endpoint "+r.id);
        arms[r.a].push_back(&r);arms[r.b].push_back(&r);
        if(auto p=prior.find(r.id);p!=prior.end()){
            if(r.street_id.empty())r.street_id=p->second->street_id;
            if(!r.street_id.empty()&&r.tier!=p->second->tier&&d.streets.count(r.street_id))
                classifyStreet(d.streets.at(r.street_id),r);
        }
        if(!r.street_id.empty())streetFor(d,r);
    }
    auto dir=[&](const Road& r,const Id& end){
        auto p=nodes.at(end)->position,q=end==r.a?r.c1:r.c2;
        return std::atan2(q[2]-p[2],q[0]-p[0]);
    };
    // Recover a split even when the editor replaced both child IDs.
    std::set<Id> split;
    if(old)for(auto& parent:old->roads){
        if(parent.street_id.empty()||!arms.count(parent.a)||!arms.count(parent.b))continue;
        for(auto left:arms.at(parent.a)){
            Id mid=left->a==parent.a?left->b:left->a;
            if(mid==parent.b||nodes.at(mid)->junction=="Roundabout")continue;
            for(auto right:arms.at(mid)){
                if((right->a==mid?right->b:right->a)!=parent.b)continue;
                if(!left->street_id.empty()&&left->street_id!=parent.street_id)continue;
                if(!right->street_id.empty()&&right->street_id!=parent.street_id)continue;
                if(std::cos(dir(*left,mid)-dir(*right,mid))>-.81915f)continue;
                left->street_id=right->street_id=parent.street_id;
                split.insert(parent.id);
            }
        }
    }
    unsigned seq=0;
    auto allocate=[&](Road& r){
        static const char* first[]={"Coral","Egret","Heron","Pelican","Banyan","Marlin","Cedar","Gull","Cypress","Mango","Sunset","Dolphin","Seabird","Tarpon","Orchid","Royal","Windward","Ibis","Coconut","Turtle"};
        static const char* last[]={""," Bay"," Point"," Ridge"," Palm"," Cove"," Creek"," Harbor"," Grove"," Lake"," Landing"," Hill"," Bluff"," Park"," Sands"," Key"," Sound"," Isle"," Beach"," Oaks"};
        Street s;
        do{
            unsigned i=seq++;
            s.id="s"+std::to_string(seq);
            s.root_name=Id(first[i%20])+last[i/20%20]+(i>=400?" "+std::to_string(i/400+1):"");
        }while(d.streets.count(s.id)||roots.count(s.root_name)||(old&&old->streets.count(s.id)));
        roots.insert(s.root_name);
        classifyStreet(s,r);
        d.streets[s.id]=s;
        return s.id;
    };
    // Seed from named roads first. Follow only the straightest compatible arm.
    std::vector<Road*> work;
    for(auto& r:d.roads)if(!r.street_id.empty())work.push_back(&r);
    size_t cursor=0;
    for(size_t seed=0;seed<=d.roads.size();++seed){
        if(seed&&d.roads[seed-1].street_id.empty()){
            auto& r=d.roads[seed-1];r.street_id=allocate(r);work.push_back(&r);
        }
        while(cursor<work.size()){
            auto& r=*work[cursor++];
            used.insert(r.street_id);
            auto& s=d.streets.at(r.street_id);
            if(s.district_id.empty()&&d.side>0&&d.rgba.size()==size_t(d.side)*d.side*4){
                auto cell=[&](int axis){return std::clamp(int(((r.c1[axis]+r.c2[axis])*.5f+2048)*d.side/4096),0,d.side-1);};
                int index=d.rgba[4*(cell(2)*d.side+cell(0))+3];
                for(auto& row:d.districts)if(row.index==index)s.district_id=row.id;
            }
            for(auto& end:{r.a,r.b}){
                if(nodes.at(end)->junction=="Roundabout")continue;
                Road* best=nullptr;float score=.819151f;
                for(auto q:arms[end]){
                    if(q==&r||(q->kind=="ramp")!=(r.kind=="ramp"))continue;
                    if(!old&&(r.tier==1)!=(q->tier==1))continue;
                    float fit=-std::cos(dir(r,end)-dir(*q,end));
                    if(fit>score){best=q;score=fit;}
                }
                if(best&&best->street_id.empty()){
                    best->street_id=r.street_id;work.push_back(best);
                }
            }
        }
    }
    if(!d.psia.empty()){
        auto airport=nlohmann::json::parse(d.psia);
        if(airport.contains("street_ids")){
            auto& ids=airport.at("street_ids");
            if(ids.size()!=airport.at("edges").size())throw std::invalid_argument("Airport street count");
            for(auto& value:ids){
                auto id=value.get<Id>();
                if(!d.streets.count(id))throw std::invalid_argument("Unknown airport street "+id);
                used.insert(id);
            }
        }
    }
    std::erase_if(d.streets,[&](auto& p){return !used.count(p.first);});
    d.streetGaps.clear();
    for(auto& [id,group]:arms)for(auto a:group)for(auto b:group)
        if(a->id<b->id&&a->street_id!=b->street_id&&nodes.at(id)->junction.empty()&&
           a->kind!="ramp"&&b->kind!="ramp"&&std::cos(dir(*a,id)-dir(*b,id))<-.81915f)
            d.streetGaps.push_back(id);
    if(old)for(auto& r:old->roads){
        if(!arms.count(r.a)||!arms.count(r.b))continue;
        auto has=[&](Id end){return std::any_of(arms[end].begin(),arms[end].end(),[&](auto p){return p->street_id==r.street_id;});};
        if(!split.count(r.id)&&has(r.a)&&has(r.b)&&std::none_of(d.roads.begin(),d.roads.end(),[&](auto& q){return q.id==r.id;}))
            d.streetGaps.push_back(r.id);
    }
}
}

namespace builder {
// Read-only lookup for GPS, map labels and voice. Rebind after an editor transaction.
struct StreetIndex {
    struct Span { Id id; V3 a,b; };
    Streets names;
    std::vector<Span> spans;
    void load(const nlohmann::json& table){
        StreetIndex next;
        for(auto& row:table.at("streets")){
            auto s=row.get<Street>();
            if(s.id.empty()||!next.names.emplace(s.id,s).second)
                throw std::invalid_argument("Bad street "+s.id);
        }
        for(auto& e:table.at("edges")){
            Id id=e.at(0);
            if(!next.names.count(id))throw std::invalid_argument("Missing street "+id);
            next.spans.push_back({id,e.at(1).get<V3>(),e.at(2).get<V3>()});
        }
        *this=std::move(next);
    }
    void bind(const Document& d){
        StreetIndex next;
        next.names=d.streets;
        std::map<Id,V3> points;
        for(auto& n:d.nodes)points[n.id]=n.position;
        for(auto& r:d.roads){
            auto a=points.at(r.a),b=points.at(r.b),last=a;
            for(int k=1;k<=12;++k){
                float t=k/12.f,u=1-t;
                V3 p;
                for(int i=0;i<3;++i)p[i]=u*u*u*a[i]+3*u*u*t*r.c1[i]+3*u*t*t*r.c2[i]+t*t*t*b[i];
                next.spans.push_back({streetFor(d,r).id,last,p});last=p;
            }
        }
        if(!d.psia.empty()){
            auto airport=nlohmann::json::parse(d.psia);
            if(airport.contains("street_ids")){
                auto point=[&](size_t i){
                    auto& p=airport.at("nodes").at(i);
                    return V3{p.at(0).get<float>(),airport.at("ground").get<float>(),p.at(1).get<float>()};
                };
                size_t i=0;
                for(auto& e:airport.at("edges"))
                    next.spans.push_back({airport.at("street_ids").at(i++).get<Id>(),point(e.at(0)),point(e.at(1))});
            }
        }
        *this=std::move(next);
    }
    const Street* nearest(V3 p,float radius=45)const{
        const Street* found=nullptr;
        float best=radius*radius;
        for(auto& e:spans){
            float dot=0,len=0,dist=0;
            for(int i=0;i<3;++i){
                float v=e.b[i]-e.a[i];dot+=v*(p[i]-e.a[i]);len+=v*v;
            }
            float t=len?std::clamp(dot/len,0.f,1.f):0.f;
            for(int i=0;i<3;++i){
                float x=p[i]-std::lerp(e.a[i],e.b[i],t);dist+=x*x;
            }
            if(dist<best){found=&names.at(e.id);best=dist;}
        }
        return found;
    }
};
}
