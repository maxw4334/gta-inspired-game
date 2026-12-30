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
}
