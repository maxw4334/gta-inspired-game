#include "game/curb.h"
#include "game/pilot.h"
#include <cassert>
#include <iostream>
int main(){
    using glm::vec2;
    curb::Danger d;
    d.consider({0,27},{0,10},1,2,0);
    assert(!d.active()); // exactly 2.5 s
    d.consider({0,-20},{0,10},1,2,0);
    d.consider({0,20},{0,10},1,2,4);
    d.consider({4,20},{0,10},1,2,0);
    assert(!d.active());
    d.consider({4,20},{0,10},1,2,0,{-10,0});
    assert(d.active() && d.time==1.8f);
    d.consider({-10,0},{-10,0},1,2,0);
    assert(d.time==.8f && glm::dot(d.side,vec2(-10,0))==0);
    for(vec2 at:{vec2(0,5),vec2(10,5),vec2(5,0),vec2(5,10)}){
        vec2 n=curb::wall(at,vec2(0),vec2(10));
        assert(glm::dot(curb::dodge(d.side,n),n)>0);
        assert(curb::confine(at-n,at,vec2(0),vec2(10))==at);
    }
    assert(curb::retreat({3,0},{0,0},{10,0}));
    assert(!curb::retreat({6,0},{0,0},{10,0}));
    struct Body{} body;
    pilot::Seat<Body,int> seat;
    bool landed=false;int count=0;
    assert(!seat.board({&body,0},false));
    seat.control=[&](Body&,bool on){count+=on?1:-1;return true;};
    seat.safeExit=[&](Body&,glm::vec3&){return landed;};
    seat.step=[](Body&,const int&,float){};
    glm::vec3 door{};
    for(int k=0;k<4;k++){
        landed=false;
        assert(seat.board({&body,k},true)&&count==1&&seat.cockpit);
        assert(!seat.board({&body,k},false));
        assert(!seat.leave(door)&&seat.active);
        landed=true;assert(seat.leave(door)&&!seat.active&&!seat.cockpit&&count==0);
    }
    std::cout<<"Curb and pilot tests passed\n";
}
