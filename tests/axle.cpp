#include "../src/game/axle.h"
#include <cassert>
int main(){
    for(int b : {30,45,75}) for(int f=0;f<=100;f+=5) for(int r=0;r<=100;r+=5) {
        auto p=axle::split(100,f,r,b*.01f,.35f);
        assert(p.front>=0 && p.rear>=0 && p.front<=f && p.rear<=r && p.front+p.rear<=100.001f);
    }
    assert(axle::split(100,100,100,.75f,.35f).front==75);
    assert(axle::split(100,0,100,.75f,.35f).rear==60);
    assert(axle::split(100,100,0,.30f,.35f).front==65);
    assert(axle::flex(.24f,35)<axle::flex(.24f,65));
    assert(axle::intervention(0,0,.1f)==0);
    assert(axle::intervention(-1,0,.1f)==1);
    assert(axle::intervention(0,.22f,.1f)>axle::intervention(0,.22f,.2f));
    // the clutch: open at a steady cruise, closed within a quarter of a second of wheelspin, slower to let go
    float k=0; for(int i=0;i<60;i++) k=axle::couple(k,0,.3f,30,1/60.f); assert(k<.01f);
    for(int i=0;i<15;i++) k=axle::couple(k,.5f,1,30,1/60.f); assert(k>.85f);
    float o=k; for(int i=0;i<15;i++) o=axle::couple(o,0,0,30,1/60.f); assert(o>.35f && o<k);
    using namespace axle; const float dt=1/60.f; // the kinds of centre, a wheel starting to spin at a steady throttle
    assert(centre(Torsen,0,.2f,1,10,false,dt)==1.f && centre(Torsen,1,0,1,10,false,dt)==0.f);
    float h=0,y=.45f; for(int i=0;i<3;i++){ h=centre(ClutchPack,h,.2f,1,20,false,dt); y=centre(Symmetrical,y,.2f,1,20,false,dt); }
    assert(h<.45f && y>.65f); for(int i=0;i<40;i++) y=centre(Symmetrical,y,0,0,20,false,dt); assert(y>.44f && y<.47f);
    float l=0; for(int i=0;i<60;i++) l=centre(Locked,l,0,.3f,5,false,dt); assert(l<.6f); for(int i=0;i<60;i++) l=centre(Locked,l,0,.3f,5,true,dt); assert(l>.98f);
    assert(scrub(.55f,.5f,5,1)>.3f && scrub(.55f,.5f,5,.55f)==0.f && scrub(.55f,.05f,5,1)==0.f && scrub(.55f,.5f,20,1)==0.f);
}
