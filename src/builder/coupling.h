#pragma once
#include <glm/glm.hpp>
#include <algorithm>
#include <array>
#include <cmath>
#include <stdexcept>
#include <string_view>
#include <vector>

// XZ metres. All directions point away from the junction. Right-hand traffic.
namespace builder::coupling {
using P=glm::vec2;
using S=std::string_view;
struct Profile {
    S tab,id,name;
    int forward,reverse,mph;
    float width,median;
    bool walk;
    bool freeway()const{return tab=="Highways";}
};
inline constexpr Profile palette[]={
    {"2-Lane","street","Street",1,1,25,14,0,true},
    {"2-Lane","main","Main street",1,1,35,14,0,true},
    {"2-Lane","alley","Alley",1,1,15,8,0,true},
    {"2-Lane","dirt","Dirt road",1,1,25,9,0,false},
    {"2-Lane","oneway","One-way street",2,0,25,14,0,true},
    {"3-Lane","asym21","Asymmetric 2+1",2,1,35,15,0,true},
    {"3-Lane","asym12","Asymmetric 1+2",1,2,35,15,0,true},
    {"3-Lane","avenue","4-Lane avenue",2,2,35,20,0,true},
    {"3-Lane","boulevard","4-Lane divided",2,2,35,20,3,true},
    {"Large","large6","6-Lane divided",3,3,40,28,3,true},
    {"Highways","ramp","1-Lane ramp",1,0,40,7,0,false},
    {"Highways","hwy2","2-Lane one-way",2,0,65,12,0,false},
    {"Highways","hwy3","3-Lane one-way",3,0,65,16,0,false},
    {"Highways","hwy4","4-Lane one-way",4,0,65,20,0,false},
    {"Highways","highway","Divided 2+2",2,2,65,18,2,false},
    {"3-Lane","parking4","4-Lane perpendicular parking",2,2,25,26,0,true},
};
inline const Profile& profile(S id){
    for(auto& p:palette)if(p.id==id)return p;
    throw std::invalid_argument("Unknown road kind");
}
enum class Control { Free,Stop,Yield,Light };
enum class Sign { Stop,Yield,OneWay,DoNotEnter,Speed,Signal,Gantry };
struct Arm {
    int edge;
    P dir;
    float available; // straight length available for this end after opposite trim
    S kind;
    bool atA;
    Control control=Control::Free;
    bool speedChange=false;
    float width=0; // existing built width wins
};
struct Mount { Sign type; int edge; P at,facing; int mph=0; };
struct Line { P a,b; };
struct End {
    Arm arm;
    float back=0,half=0;
    Line seam{},crosswalk{},stopBar{};
    bool crossing=false,bar=false;
    std::vector<P> incoming,outgoing;
};
struct Plan {
    std::vector<End> ends;
    std::vector<Mount> signs;
    std::vector<P> apron; // ordered boundary, each seam used once
    std::vector<std::array<P,3>> triangles;
    std::vector<std::vector<P>> curbs,shoulders,markings;
    std::vector<std::array<P,3>> gores,gorePaving;
};
inline P normal(P d){return {-d.y,d.x};}
inline float cross(P a,P b){return a.x*b.y-a.y*b.x;}
inline void triangulate(Plan& plan){
    auto v=plan.apron;
    while(v.size()>2){
        bool cut=false;
        for(size_t i=0;i<v.size();++i){
            size_t j=(i+1)%v.size(),k=(i+2)%v.size();
            P a=v[i],b=v[j],c=v[k];
            if(cross(b-a,c-a)<=1e-6f)continue;
            bool clear=true;
            for(size_t l=0;l<v.size();++l)if(l!=i&&l!=j&&l!=k){
                P p=v[l];
                if(cross(b-a,p-a)>=0&&cross(c-b,p-b)>=0&&cross(a-c,p-c)>=0){clear=false;break;}
            }
            if(clear){
                plan.triangles.push_back({a,b,c});
                v.erase(v.begin()+j);cut=true;break;
            }
        }
        if(!cut)throw std::invalid_argument("Invalid apron boundary");
    }
}
inline Plan build(P center,std::vector<Arm> arms){
    if(arms.size()<2)throw std::invalid_argument("Need adjoining roads");
    for(auto& a:arms){
        float len=glm::length(a.dir);
        if(!(len>0.001f&&std::isfinite(len)))throw std::invalid_argument("Bad direction");
        a.dir/=len;
    }
    auto angle=[](const Arm& a){return std::atan2(a.dir.y,a.dir.x);};
    std::sort(arms.begin(),arms.end(),[&](auto a,auto b){return angle(a)<angle(b);});
    Plan out;
    const size_t n=arms.size();
    out.ends.resize(n);
    for(size_t i=0;i<n;i++){
        auto& e=out.ends[i];e.arm=arms[i];
        auto& p=profile(e.arm.kind);
        e.half=(e.arm.width?e.arm.width:p.width)*.5f;
        if(!(2*e.half>=2.6f*(p.forward+p.reverse)+p.median))throw std::invalid_argument("Road too narrow");
        e.back=2.f;
    }
    bool transition=n==2&&glm::dot(arms[0].dir,arms[1].dir)<-.95f;
    if(transition){
        auto& a=profile(arms[0].kind);auto& b=profile(arms[1].kind);
        float change=std::max(std::abs(out.ends[0].half-out.ends[1].half),
            1.75f*std::abs(a.forward+a.reverse-b.forward-b.reverse));
        for(auto& e:out.ends)e.back=std::max(2.f,change*(a.freeway()||b.freeway()?10.f:5.f));
    }
    std::vector<float> gap(n);
    for(size_t i=0;i<n;i++){
        auto& a=out.ends[i];auto& b=out.ends[(i+1)%n];
        float g=gap[i]=angle(b.arm)-angle(a.arm)+(i+1==n?6.28318531f:0.f);
        if(g<.035f)throw std::invalid_argument("Snap near-parallel branches together");
        if(transition||g>=3.13f)continue;
        float c=std::cos(g),s=std::sin(g);
        // Intersect the two pavement edges, then allow space for the return.
        float extra=std::min(6.f,3.f/std::tan(g*.5f));
        a.back=std::max(a.back,(b.half+a.half*c)/s+extra);
        b.back=std::max(b.back,(a.half+b.half*c)/s+extra);
    }
    for(auto& e:out.ends){
        auto a=e.arm;auto& p=profile(a.kind);
        if(!(e.back<=a.available))throw std::invalid_argument("Extend approach before joining");
        P d=a.dir,r=normal(d),base=center+d*e.back;
        e.seam={base-r*e.half,base+r*e.half};
        int in=a.atA?p.reverse:p.forward,away=a.atA?p.forward:p.reverse;
        float w=p.freeway()?3.6f:3.25f;
        w=std::min(w,(2*e.half-p.median)/(in+away));
        float split=(in-away)*w*.5f;
        for(int k=0;k<in;k++)e.incoming.push_back(base+r*(split-p.median*.5f-(k+.5f)*w));
        for(int k=0;k<away;k++)e.outgoing.push_back(base+r*(split+p.median*.5f+(k+.5f)*w));
        e.crossing=n>=3&&p.walk;
        if(e.crossing)e.crosswalk=e.seam;
        float stop=e.crossing?3.5f:0.f;
        P post=base+d*stop-r*(e.half+1);
        auto sign=[&](Sign s,P at,P facing,int mph=0){out.signs.push_back({s,a.edge,at,facing,mph});};
        if(in&&a.control!=Control::Free&&(!p.freeway()||p.id=="ramp")){
            e.bar=true;
            e.stopBar={base+d*stop+r*(split-in*w-p.median*.5f),base+d*stop+r*(split-p.median*.5f)};
            if(a.control==Control::Light){
                for(auto lane:e.incoming)sign(Sign::Signal,lane+d*stop,d);
            }else sign(a.control==Control::Stop?Sign::Stop:Sign::Yield,post,d);
        }
        if(!in&&n>=3&&!p.freeway())sign(Sign::OneWay,base+r*(e.half+1),-d);
        if(!away&&n>=3)sign(Sign::DoNotEnter,base+r*(e.half+1),-d);
        if(away&&a.speedChange&&a.available>=e.back+10)
            sign(Sign::Speed,base+d*10.f+r*(e.half+1),-d,p.mph);
        if(in&&p.freeway()&&n>=3&&p.id!="ramp"&&a.available>=e.back+18)
            sign(Sign::Gantry,(e.incoming.front()+e.incoming.back())*.5f+d*18.f,d);
    }
    for(size_t i=0;i<n;i++){
        auto& a=out.ends[i];auto& b=out.ends[(i+1)%n];
        auto& pa=profile(a.arm.kind);auto& pb=profile(b.arm.kind);
        P p=a.seam.b,q=b.seam.a;
        bool terminal=(pa.id=="ramp"&&pb.walk)||(pb.id=="ramp"&&pa.walk);
        bool highway=!terminal&&(pa.freeway()||pb.freeway());
        bool gore=highway&&gap[i]<.8f&&(pa.id=="ramp"||pb.id=="ramp");
        float len=glm::length(q-p);
        float h=transition?len/3:std::min({len*.35f,a.back*.5f,b.back*.5f});
        P u=p-a.arm.dir*h,v=q-b.arm.dir*h;
        std::vector<P> curve;
        for(int k=0;k<=12;k++){
            float t=k/12.f,s=1-t;
            curve.push_back(p*(s*s*s)+u*(3*s*s*t)+v*(3*s*t*t)+q*(t*t*t));
        }
        if(gore){
            P tip=curve[6];
            P left=p+a.arm.dir*6.f,right=q+b.arm.dir*6.f;
            if(a.back+6>a.arm.available||b.back+6>b.arm.available)
                throw std::invalid_argument("Ramp needs a longer merge");
            // Fill only the wedge outside the apron, bounded by shoulder edges.
            Plan wedge;
            wedge.apron={p,left,right};
            for(size_t k=curve.size()-1;k>0;--k)wedge.apron.push_back(curve[k]);
            triangulate(wedge);
            out.gorePaving.insert(out.gorePaving.end(),wedge.triangles.begin(),wedge.triangles.end());
            out.gores.push_back({tip,left,right});
            for(int k=1;k<=5;k++){
                float t=k/6.f;
                out.markings.push_back({tip+(left-tip)*t,tip+(right-tip)*t});
            }
        }
        if(gore)out.shoulders.push_back({out.gores.back()[1],out.gores.back()[2]});
        else if(highway)out.shoulders.push_back(curve);
        else if(terminal||(pa.walk&&pb.walk))out.curbs.push_back(curve);
        out.apron.push_back(a.seam.a);
        if(std::abs(cross(q-p,a.arm.dir))<.0001f&&std::abs(cross(q-p,b.arm.dir))<.0001f)curve={p,q};
        out.apron.insert(out.apron.end(),curve.begin(),curve.end()-1);
        if(transition){
            // Align the inner dividers. Extra lanes fade into the outside edge.
            auto& from=a.incoming;auto& to=b.outgoing;
            if(from.empty()||to.empty()){
                if(from.empty()!=to.empty())throw std::invalid_argument("Incompatible one-way ends");
                continue;
            }
            P start=(a.seam.a+a.seam.b)*.5f,finish=(b.seam.a+b.seam.b)*.5f;
            auto taper=[&](P x,P y){
                std::vector<P> line;
                for(int k=0;k<=16;k++){
                    float t=k/16.f,f=t*t*(3-2*t);
                    line.push_back(start*(1-t)+finish*t+(x-start)*(1-f)+(y-finish)*f);
                }
                out.markings.push_back(line);
            };
            if(i==0&&!a.outgoing.empty()&&!b.incoming.empty()&&!pa.median&&!pb.median)
                taper((from.front()+a.outgoing.front())*.5f,(to.front()+b.incoming.front())*.5f);
            for(size_t k=1;k<std::max(from.size(),to.size());k++)
                taper(k<from.size()?(from[k-1]+from[k])*.5f:a.seam.a,
                      k<to.size()?(to[k-1]+to[k])*.5f:b.seam.b);
        }
    }
    triangulate(out);
    return out;
}
}
