#include "builder/coupling.h"
#include <cassert>
using namespace builder::coupling;
void check(const Plan& p){
    assert(p.triangles.size()+2==p.apron.size());
    double area=0;
    for(auto t:p.triangles){
        float a=cross(t[1]-t[0],t[2]-t[0]);
        assert(a>0);area+=a;
    }
    for(size_t i=0;i<p.apron.size();i++)
        area-=cross(p.apron[i]-p.apron.front(),p.apron[(i+1)%p.apron.size()]-p.apron.front());
    assert(std::abs(area)<.1f);
}
int main(){
    auto j=build({0,0},{{1,{1,0},100,"street",true,Control::Stop},
        {2,{0,1},100,"avenue",true,Control::Light},{3,{-1,0},100,"street",false,Control::Yield}});
    check(j);
    assert(j.curbs.size()==3&&j.signs.size()==4);
    for(auto& e:j.ends)assert(e.crossing&&e.bar);
    for(auto p:palette){
        auto r=build({834,-395},{{1,{-1,0},150,p.id,false},{2,{1,0},150,p.id,true}});
        check(r);
    }
    for(int degrees=30;degrees<=150;degrees+=5){
        float a=degrees*.01745329252f;
        P d{std::cos(a),std::sin(a)};
        auto x=build({1190,-406},{{0,{1,0},150,"large6",true},
            {1,d,150,"street",true},{2,{-1,0},150,"large6",false},
            {3,-d,150,"street",false}});
        check(x);
    }
    auto t=build({0,0},{{1,{-1,0},100,"street",false},{2,{1,0},100,"asym21",true}});
    check(t);assert(t.markings.size()==2);
    auto ramp=build({0,0},{{1,{-1,0},150,"hwy3",false},
        {2,{1,0},150,"hwy2",true},{3,{1,.3f},150,"ramp",true}});
    check(ramp);
    assert(ramp.gores.size()==1&&!ramp.gorePaving.empty()&&ramp.markings.size()==5&&ramp.curbs.empty());
    for(auto& e:ramp.ends)assert(!e.crossing&&!e.bar);
    try{build({0,0},{{1,{-1,0},2,"street",false},{2,{1,0},2,"asym21",true}});assert(false);}
    catch(const std::invalid_argument&){}
}
