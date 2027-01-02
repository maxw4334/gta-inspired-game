#include "game/density.h"
#include "game/traffic_policy.h"
#include <cassert>
using namespace density;
void simulate(float,int);
int main(int argc,char** argv){
    if(argc==3){simulate(std::stof(argv[1]),std::stoi(argv[2]));return 0;}
    commute::Stats s;
    for(int i=0;i<6;i++)s.sample(3,10,10,"Red light");
    assert(s.is_bottleneck);
    for(int i=0;i<8;i++)s.sample(10,10,0,"");
    assert(!s.is_bottleneck);
    assert(capacity(40,60,2,15,38.2f).oversaturated());
    assert(!canEnter(10,5,true,1)&&canEnter(10,5,true,2));
    assert(!admit(true,5,12,8,1,1)&&admit(true,1,12,8,1,1));
    assert(walker(1,0,3,true).offset<0&&walker(2,0,3,false).offset>0);
    assert(!recycle(30,10,250,true,true,false,false)&&recycle(30,10,250,true,false,false,false));
    assert(tier(800,false,false,false)==Tier::Dormant&&tier(800,true,false,false)==Tier::Virtual);
    Bubble b;
    std::vector<Candidate> lanes={{1,0,120,.8f,.61f,.85f,13,50,50,false,false},
        {2,0,220,.4f,.15f,.95f,14,55,50,false,false}};
    assert(b.choose(lanes,64)==1&&b.choose(lanes,80)==-1);
    lanes[0].occupancy=.2f;lanes[0].flow=.29f;assert(b.choose(lanes,0)==1);
    lanes[1].visible=true;assert(b.choose(lanes,0)==-1);
    assert(tier(40,false,false,false)==Tier::Full&&tier(130,false,false,false)==Tier::Follower);
    Follower car{b.spawn(lanes[0],0)};
    car.step(.5f,12,2);assert(car.pose.along==0);
    Slot dock{Activity::DockFish,0,0,0,0};assert(dock.reserve(1,0,20)&&!dock.reserve(2,3,10)&&dock.reserve(2,21,10));
    Parked p;p.seed(74,false,false);assert(p.occupied&&!p.awake);p.disturb();assert(p.awake);
}
#include <nlohmann/json.hpp>
#include <fstream>
#include <random>
#include <chrono>
#include <iostream>
using J=nlohmann::json;
struct Lane {
    float x,z,dx,dz,len,limit;
    std::vector<Follower> cars;
    float stopped=0,turnWait=0;int control=0;float release=0;int walkers=0;float walkUntil=0;
};
void simulate(float mult,int seed){
    J d,ds;std::ifstream("maps/port_solace/roads.json")>>d;std::ifstream("maps/port_solace/districts.json")>>ds;
    std::map<std::string,std::array<float,3>> pos;
    std::map<std::string,std::string> district;
    for(auto& n:d["nodes"])pos[n.at("id")]=n.at("position").get<std::array<float,3>>();
    for(auto& s:d["streets"])district[s.at("id")]=s.at("district_id");
    for(auto& area:ds){
        std::vector<Lane> links;
        auto add=[&](float x,float z,float u,float v,int count,float speed,int control=0){
            float len=std::hypot(u-x,v-z);if(len<12)return;
            for(int k=0;k<count;k++)links.push_back({x,z,(u-x)/len,(v-z)/len,len,speed,{},0,0,control});
        };
        std::vector<int> origins;
        for(auto& e:d["edges"]){
            if(district[e.at("street_id")]==area.at("id").get<std::string>())origins.push_back(int(links.size()));
            auto a=pos[e.at("a")],b=pos[e.at("b")];int count=e.at("width")>=15?2:1;
            float speed=e.at("tier")==1?23:12;
            add(a[0],a[2],b[0],b[2],count,speed,e.at("b")=="n273"?1:int(d["nodes"].at(std::stoi(e.at("b").get<std::string>().substr(1))).at("control")));
            if(!e.value("oneWay",false))add(b[0],b[2],a[0],a[2],count,speed,e.at("a")=="n273"?1:int(d["nodes"].at(std::stoi(e.at("a").get<std::string>().substr(1))).at("control")));
        }
        {
            J plan;std::ifstream("maps/port_solace/traffic_plan.json")>>plan;
            for(auto& link:plan["psia"]["one_way"]){
                auto& pts=link["points"];
                if(area.at("id")=="d11")origins.push_back(int(links.size()));
                for(unsigned i=1;i<pts.size();i++)add(pts[i-1][0],pts[i-1][1],pts[i][0],pts[i][1],link["lanes"],10);
            }
        }
        if(origins.empty())continue;
        std::mt19937 rng(seed);
        auto center=links.at(origins[rng()%origins.size()]);
        float px=center.x+center.dx*center.len*.5f,pz=center.z+center.dz*center.len*.5f;
        std::erase_if(links,[&](auto& l){return std::hypot(l.x-px,l.z-pz)>350+l.len;});
        Bubble bubble{mult};
        int dead=0,starved=0,total=0,peak=0,early=0,late=0,full=0;
        double flow=0;
        auto start=std::chrono::steady_clock::now();
        for(int step=0;step<960;step++){
            float t=step*.25f;
            int active=0,q=0;
            for(auto& l:links)active+=int(l.cars.size());
            for(int attempt=0;attempt<(step?2:300)&&active<bubble.target();++attempt){
                std::vector<Candidate> batch;
                std::vector<float> spots;
                for(int i=0;i<12;i++){
                    int k=rng()%links.size();auto& l=links[k];
                    float along=(px-l.x)*l.dx+(pz-l.z)*l.dz;
                    float lo=std::max(0.f,along-350),hi=std::min(l.len,along+350);
                    if(hi<=lo)continue;
                    float a=lo+(hi-lo)*(rng()%1000)/1000.f;
                    float x=l.x+a*l.dx-px,z=l.z+a*l.dz-pz;
                    float dist=std::max(1.f,std::hypot(x,z));
                    float dot=(x*center.dx+z*center.dz)/dist;
                    float front=l.len-a,back=1e4f,sum=0;
                    for(auto& c:l.cars){
                        float diff=c.pose.along-a;
                        if(diff>=0)front=std::min(front,diff-5);else back=std::min(back,-diff-5);
                        sum+=c.pose.speed;
                    }
                    batch.push_back({k,0,dist,dot,(l.cars.size()+1)*7.5f/l.len,l.cars.empty()?1.f:sum/(l.limit*l.cars.size()),l.limit,front,back,dot>.55f,false});
                    spots.push_back(a);
                }
                int i=bubble.choose(batch,active);if(i<0)continue;
                auto& l=links[batch[i].edge];
                l.cars.push_back({bubble.spawn(batch[i],spots[i])});
                std::sort(l.cars.begin(),l.cars.end(),[](auto a,auto b){return a.pose.along>b.pose.along;});
                active++;
            }
            peak=std::max(peak,active);
            for(auto& l:links){
                float phase=std::fmod(t+3800-(l.x*l.dx+l.z*l.dz+l.len)/11.5f,38.2f);
                bool green=l.control!=1||phase<17;
                if(l.control==3&&t<l.release)green=false;
                bool turning=int(l.len)%3==0;
                if(l.control==1 && rng()%10000<200*mult)l.walkers++;
                if(phase>=.4f&&phase<.65f&&l.walkers){
                    int group=std::min(5,l.walkers);
                    for(int j=0;j<group;j++){
                        auto w=walker(seed+step+j,j,3.6f,j%2);
                        if(admit(true,.4f+.55f*j,16-.55f*j,9,w.speed,j)){
                            l.walkUntil=std::max(l.walkUntil,t+.55f*j+9/w.speed);l.walkers--;
                        }
                    }
                }
                bool ped=turning&&t<l.walkUntil;
                float leader=green&&!ped?1e5f:l.len;
                for(auto& c:l.cars){
                    auto& p=c.pose;
                    float dist=std::hypot(l.x+p.along*l.dx-px,l.z+p.along*l.dz-pz);
                    auto level=tier(dist,false,false,false,p.level);
                    // Full bodies use the same kinematic proxy in this headless test.
                    p.level=Tier::Follower;c.step(.25f,l.limit,leader-p.along);p.level=level;
                    leader=p.along-5;total++;flow+=p.speed/l.limit;full+=level==Tier::Full;
                    q+=p.speed<.4f;
                }
                bool stopped=!l.cars.empty()&&l.cars.front().pose.speed<.4f&&green;
                l.stopped=stopped&&!ped?l.stopped+.25f:0;dead+=l.stopped==10.25f;
                l.turnWait=turning&&stopped&&!ped?l.turnWait+.25f:0;starved+=l.turnWait==10.25f;
                if(l.control==3&&!l.cars.empty()&&l.cars.front().pose.along>=l.len)l.release=t+2;
                std::erase_if(l.cars,[&](auto& c){return c.pose.along>=l.len||c.pose.level==Tier::Dormant;});
            }
            if(step>=720)late+=q;else if(step>=480)early+=q;
        }
        double ms=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count()/960;
        std::cout<<J{{"district",area["name"]},{"mult",mult},{"seed",seed},{"peak",peak},{"avg",total/960.},
            {"full",full/960.},{"blocked",dead},{"starved",starved},{"delta",(late-early)/240.},
            {"flow",100*flow/std::max(1,total)},{"ms",ms}}.dump()<<"\n";
    }
}
