#include "game/district_life.h"
#include <cassert>
#include <cstring>
using namespace district_life;
enum class D { Downtown, Residential, Glades, Brava, Port };
int main() {
    assert(area(D::Residential,-1150,-330)==Area::Marsh);
    assert(area(D::Residential,0,0)==Area::Suburb);
    assert(area(D::Downtown,0,0)==Area::Core);
    assert(area(D::Brava,0,0)==Area::Island);
    assert(area(D::Port,0,0)==Area::Other);
    for (auto a : {Area::Other,Area::Core,Area::Suburb,Area::Marsh,Area::Island})
        for (int minute=0;minute<1440;++minute) {
            auto p = at(a,minute/60.f);
            for(float v : {p.traffic,p.pairs,p.foot,p.phone,p.jog,p.beat,p.calls,p.patrol,p.calm+p.timid+p.angry})
                assert(v>=0 && v<=1);
        }
    assert(at(Area::Island,1).pairs > at(Area::Island,12).pairs);
    assert(at(Area::Island,23).traffic > at(Area::Island,9).traffic);
    assert(at(Area::Suburb,7).jog > at(Area::Suburb,14).jog);
    assert(at(Area::Core,8).phone > at(Area::Core,22).phone);
    assert(at(Area::Marsh,9).dispatch > at(Area::Core,9).dispatch);
    assert(at(Area::Marsh,9).calls < at(Area::Core,9).calls);
    assert(nightlife(0)==nightlife(24) && nightlife(12)==0);
    assert(!strcmp(model(Area::Core,0),"taxi") && !strcmp(model(Area::Marsh,0),"pickup"));
    assert(!model(Area::Other,1));
}
