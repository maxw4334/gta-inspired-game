#include "airport/operations.h"
#include <cassert>
#include <iostream>
#include <set>
using namespace psia;
int main(){
    std::set<int> visited{0};
    for(auto n:nodes){(void)n;for(auto e:edges){
        if(visited.count(e.a))visited.insert(e.b);
        if(visited.count(e.b))visited.insert(e.a);
    }}
    assert(visited.size()==std::size(nodes));
    for(float dt:{.016f,.033f,.083f,.25f}){
        Dispatch d;
        int cycles=0;
        std::set<Phase> seen;
        for(int i=0;i<1400/dt;i++){
            auto prev=d.active.phase;
            d.tick(dt,false);
            auto a=d.active;
            if(prev==Climb && a.phase==Off)cycles++;
            seen.insert(a.phase);
            if(a.boardable()){
                bool paved=false;
                for(auto s:slabs)if(std::abs(a.x-s.x)<=s.w/2 && std::abs(a.z-s.z)<=s.d/2)paved=true;
                assert(paved);
                for(auto b:boxes)assert(std::abs(a.x-b.x)>b.w/2+16 || std::abs(a.z-b.z)>b.d/2+16);
                for(int k:{0,2,3})assert(std::hypot(a.x-pads[k].x,a.z-pads[k].z)>32);
                Dispatch stolen=d;stolen.transfer();stolen.tick(121,true);
                assert(stolen.active.phase==Off);
            }
        }
        assert(cycles>=3 && seen.size()==Climb+1);
    }
    Flight f;f.start(1);assert(!f.boardable());
    f.phase=Hold;f.x=1860;f.z=-1565;
    f.step(.1f,false);assert(f.phase==Hold);f.step(.1f,true);assert(f.phase==LineUp);
    Dispatch d;d.tick(10,false);d.tick(.1f,true);assert(d.active.phase==Off);
    Security s;
    assert(s.tick(1,1660,2,-900,false,false)==Alarm::None);
    assert(s.tick(1,1700,2,-900,false,false)==Alarm::Warn);
    assert(s.tick(7,1700,2,-900,false,false)==Alarm::Wanted);
    assert(s.tick(8,1700,2,-900,false,false)==Alarm::None);
    for(int i=1;i<=3;i++)assert(s.tick(10,1800,2,-800,i&1,i&2)==Alarm::None);
    assert(s.tick(10,1800,90,-800,false,false)==Alarm::None);
    for(auto r:routes){
        Mover m{1,r.path[0]};bool stopped=false,loop=false;
        for(int i=0;i<8000;i++){
            auto old=m.at;m.tick(r,.1f);
            assert(std::hypot(old.x-m.at.x,old.z-m.at.z)<=r.speed*.1f+.001f);
            stopped|=m.wait>0;loop|=stopped && m.next==1;
        }
        assert(loop);
    }
    std::cout<<"PSIA checks passed\n";
}
