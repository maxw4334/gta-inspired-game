#include "game/hit_feedback.h"
#include <cassert>
using namespace hit_feedback;
int main(){
    History a,b;
    Impact hit{{0,0,2},{0,0,-2},{0,0,1}};
    glm::quat q=glm::angleAxis(1.2f,glm::vec3(0,1,0));
    glm::vec3 joint{1,2,3},pt{1.1f,2,3};
    hit.bind(4,joint,q,pt,{0,0,-1});
    assert(glm::length(joint+q*hit.bonePos-pt)<1e-5f);
    assert(a.record(hit,100,70,false));
    auto h=a.newest();
    assert(h->hitBone==4&&h->damage==30&&!h->isLethal&&h->shotDir.z==-1);
    assert(!h->blood(0)&&h->blood(1)&&!h->decal(1)&&h->decal(2));
    assert(!b.newest()&&!a.newest(1));
    assert(a.record(hit,70,70,true)&&!a.newest()->blood(2));
    assert(a.record(hit,70,65,true)&&a.newest()->isArmorHit&&!a.newest()->decal(2));
    for(int i=0;i<12;++i)assert(a.record(hit,65,64,false));
    assert(a.size()==8&&a.newest(7)->sequence==8&&!a.newest(8));
    assert(a.record(hit,10,-300,false)&&a.newest()->damage==10&&a.newest()->isLethal);
    assert(!a.record(hit,0,-1,false)&&!a.record({},10,0,false));
    a.clear();assert(!a.newest());
    hit.hitBone=-1;
    assert(a.record(hit,100,99,false)&&!a.newest()->decal(2)&&a.newest()->sequence==17);
}
