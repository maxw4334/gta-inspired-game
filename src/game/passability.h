#pragma once
#include "world/worldgen.h"
#include "builder/coupling.h"
#include <queue>
#include <map>
#include <set>
#include <algorithm>
#include <cmath>
namespace routing {
struct Profile { float width,height,length,radius; };
template<class Def> Profile profile(const Def& d){
    return {d.size.x,d.size.y,d.size.z,d.wheelbase/std::tan(std::clamp(d.maxSteer,.05f,1.4f))};
}
struct Limits { float clearance=1e5f, left=0,right=0; bool blocked=false; };
struct Plan {
    std::vector<vec2> points;
    std::vector<int> edges,lanes;
    int recovery=-1;
    const char* status="no_passable_route";
};
struct Graph {
    const WorldData& w;
    std::map<int,Limits> mask;
    std::set<int> solid;
    explicit Graph(const WorldData& world):w(world){}
    float width(int i)const{
        auto& e=w.edges[i];
        return e.oneWay?e.width:(e.width-(e.median?2.f:0.f))*.5f;
    }
    int lanes(int s)const{
        auto& e=w.edges[s/2];
        if(e.ring)return 1;
        if(e.kind)for(auto& p:builder::coupling::palette)if(p.id==e.kind)
            return std::clamp((s&1)&&p.reverse?p.reverse:p.forward,1,4);
        return e.oneWay?std::clamp(int(e.lanes),1,4):(e.width>=16&&e.type!=RoadType::Dirt?2:1);
    }
    bool laneFits(int s,int k,Profile v)const{
        auto i=s/2;
        if(!legal(i,s&1,v)||k<0||k>=lanes(s))return false;
        if(lanes(s)==1)return true;
        auto it=mask.find(i);
        auto limit=it==mask.end()?Limits{}:it->second;
        float laneWidth=width(i)/lanes(s);
        float inside=w.edges[i].oneWay?limit.left:0;
        float outside=(s&1)?limit.left:limit.right;
        return std::min((k+1)*laneWidth,width(i)-outside)-std::max(k*laneWidth,inside)>=v.width+.7f;
    }
    bool legal(int i,bool reverse,Profile v)const{
        auto& e=w.edges[i];
        if(reverse&&e.oneWay)return false;
        auto it=mask.find(i);
        auto l=it==mask.end()?Limits{}:it->second;
        return !l.blocked&&l.clearance>=v.height+.25f&&width(i)-(e.oneWay?l.left+l.right:reverse?l.left:l.right)>=v.width+.7f;
    }
    float diameter(Profile v)const{return 2*std::hypot(v.radius+v.width*.5f,v.length*.5f)+.7f;}
    bool fitsEnd(int i,int end,Profile v)const{
        auto& e=w.edges[i];
        return w.nodeEdges[end].size()>1||(!e.oneWay&&!e.median&&e.width>=diameter(v));
    }
    bool CanVehiclePassEdge(int i,Profile v)const{
        if(i<0||size_t(i)>=w.edges.size())return false;
        auto& e=w.edges[i];
        if(!fitsEnd(i,e.a,v)||!fitsEnd(i,e.b,v))return false;
        for(int state:{2*i,2*i+1})for(int k=0;k<lanes(state);++k)
            if(laneFits(state,k,v))return true;
        return false;
    }
    std::vector<int> GetBlockedEdges(Profile v)const{
        std::vector<int> result;
        for(int i=0;i<int(w.edges.size());++i)if(!CanVehiclePassEdge(i,v))result.push_back(i);
        return result;
    }
    vec2 start(int s)const{auto& e=w.edges[s/2];return w.nodes[(s&1)?e.b:e.a].pos;}
    vec2 dir(int s)const{return glm::normalize(start(s^1)-start(s));}
    bool turn(int s,int t,Profile v)const{
        auto& a=w.edges[s/2];auto& b=w.edges[t/2];
        if(a.oneWay&&(s&1))return false;
        if(!legal(t/2,t&1,v))return false;
        float dot=glm::dot(dir(s),dir(t));
        if(dot<-.94f)return !a.median&&!b.median&&!a.oneWay&&!b.oneWay&&
            w.nodeEdges[(s&1)?a.a:a.b].size()==1&&a.width>=diameter(v);
        if(dot>.97f)return true;
        float tangent=v.radius*std::sqrt((1-dot)/std::max(.001f,1+dot));
        float space=std::min(glm::length(start(s)-start(s^1)),glm::length(start(t)-start(t^1)));
        float sweep=std::hypot(v.radius+v.width*.5f,v.length*.5f)-v.radius+v.width*.5f;
        return tangent+v.length*.5f<=space&&sweep+.4f<=std::min(width(s/2),width(t/2))&&
               tangent<=.5f*(a.width+b.width)+std::min(a.end((s&1)?a.a:a.b).back,b.end((t&1)?b.b:b.a).back);
    }
    int nearest(vec2 p,vec2& q,float y=1e6f)const{
        float best=1e30f;int id=-1;
        for(int i=0;i<int(w.edges.size());++i){
            auto& e=w.edges[i];auto a=w.nodes[e.a].pos,d=w.nodes[e.b].pos-a;
            float len=glm::dot(d,d);if(len<.01f)continue;
            float t=std::clamp(glm::dot(p-a,d)/len,0.f,1.f);
            float dist=glm::length(p-a-t*d);
            if(y<1e5f)dist+=std::max(0.f,std::abs(y-std::lerp(w.nodes[e.a].y,w.nodes[e.b].y,t))-1.5f)*2;
            if(dist<best){best=dist;id=i;q=a+d*t;}
        }
        return id;
    }
    void obstacle(vec3 p,float half,bool hard){
        vec2 x(p.x,p.z),q;int i=nearest(x,q,p.y);if(i<0)return;
        auto& e=w.edges[i];vec2 f=dir(2*i);
        float side=glm::dot(x-q,vec2(-f.y,f.x));
        if(glm::length(x-q)>e.width*.5f+half)return;
        float t=glm::length(q-start(i*2))/glm::length(start(i*2+1)-start(i*2));
        if(std::abs(p.y-std::lerp(w.nodes[e.a].y,w.nodes[e.b].y,t))>3)return;
        auto& m=mask[i];
        if(hard){m.blocked=true;return;}
        if(e.oneWay){
            if(side<0)m.left=std::max(m.left,e.width*.5f+side+half);
            else m.right=std::max(m.right,e.width*.5f-side+half);
            return;
        }
        float& loss=side<0?m.left:m.right;
        loss=std::max(loss,e.width*.5f-std::abs(side)+half);
    }
    Plan route(vec3 pos,vec2 forward,vec2 goal,Profile v,bool allowRecovery=true)const{
        vec2 q,g;int first=nearest({pos.x,pos.z},q,pos.y),last=nearest(goal,g);
        if(first<0||last<0)return {};
        int seed=first*2+(glm::dot(forward,dir(first*2))<0);
        auto search=[&](int initial){
            Plan out;
            if(!legal(first,initial&1,v))return out;
            // Four slots per direction. A virtual source keeps a partial edge
            // distinct from that same edge after a complete block loop.
            int source=int(w.edges.size())*8;
            std::vector<float> cost(source,1e30f);
            std::vector<int> prev(source,-1);
            using Pair=std::pair<float,int>;
            std::priority_queue<Pair,std::vector<Pair>,std::greater<Pair>> todo;
            auto expand=[&](int state,int s,int k,float d,float available){
                auto& a=w.edges[s/2];int n=(s&1)?a.a:a.b;
                for(int i:w.nodeEdges[n]){
                    auto& e=w.edges[i];int t=i*2+(e.b==n);
                    if(w.nodes[n].ring&&!a.ring&&!e.ring)continue;
                    if(!turn(s,t,v))continue;
                    if(i!=last&&!fitsEnd(i,(t&1)?e.a:e.b,v))continue;
                    auto u=dir(s),z=dir(t);
                    float cross=u.x*z.y-u.y*z.x;
                    int approach=cross>.45f?lanes(s)-1:cross<-.45f?0:k;
                    int changes=std::abs(approach-k);
                    if(available<changes*std::max(10.f,2*v.length)||!laneFits(s,approach,v))continue;
                    float run=glm::length((i==last?g:start(t^1))-start(t));
                    int lane=cross>.45f?lanes(t)-1:cross<-.45f?0:std::min(k,lanes(t)-1);
                    if(!laneFits(t,lane,v))continue;
                    float next=d+run+5*(1-glm::dot(u,z))+changes*3;
                    int key=t*4+lane;
                    if(next<cost[key]){cost[key]=next;prev[key]=state;todo.push({next,key});}
                }
            };
            vec2 nose=dir(initial);
            float offset=glm::dot(vec2(pos.x,pos.z)-q,vec2(-nose.y,nose.x));
            if(w.edges[first].oneWay)offset+=width(first)*.5f;
            int k=std::clamp(int(offset*lanes(initial)/std::max(.01f,width(first))),0,lanes(initial)-1);
            if(!laneFits(initial,k,v)){
                int candidate=0;
                while(candidate<lanes(initial)&&!laneFits(initial,candidate,v))++candidate;
                if(candidate==lanes(initial)||glm::length(start(initial^1)-q)<2*v.length)return Plan{};
                k=candidate;
            }
            out.points={q};out.edges={initial};out.lanes={k};
            if(first!=last||glm::dot(g-q,dir(initial))<-.01f){
                float left=glm::length(start(initial^1)-q);
                expand(source,initial,k,left,left);
                int end=-1;
                while(!todo.empty()){
                    auto [d,key]=todo.top();todo.pop();if(d>cost[key])continue;
                    int s=key/4;
                    if(s/2==last){end=key;break;}
                    expand(key,s,key%4,d,glm::length(start(s)-start(s^1)));
                }
                if(end<0)return Plan{};
                std::vector<int> chain;
                for(int key=end;key!=source;key=prev[key])chain.push_back(key);
                for(auto it=chain.rbegin();it!=chain.rend();++it){
                    auto p=start(*it/4);if(glm::length(p-out.points.back())>.1f)out.points.push_back(p);
                    out.edges.push_back(*it/4);out.lanes.push_back(*it%4);
                }
            }
            if(glm::length(g-out.points.back())>.1f)out.points.push_back(g);
            out.status="ok";return out;
        };
        auto plan=search(seed);
        auto& e=w.edges[first];
        if(!plan.points.empty()||!allowRecovery||e.oneWay||e.median||e.bridge||e.tunnel||e.ring||
           e.type==RoadType::Highway||e.width<v.length+2.4f||!legal(first,seed&1,v))return plan;
        // Only a trapped start on an undivided local street. Never assume an arterial is unmarked.
        if(solid.count(first)||e.type!=RoadType::Street||(e.tier>=1&&e.tier<=3))return plan;
        plan=search(seed^1);
        if(!plan.points.empty())plan.recovery=first;
        return plan;
    }
};
}
