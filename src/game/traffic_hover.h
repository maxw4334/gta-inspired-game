#pragma once
#include "game/stop_debug.h"

// Use the viewport's oriented-box test. Check scenery only after hitting a car.
namespace traffic_debug {
template<class Entries,class Distance,class Visible>
std::string hover(const Entries& cars,Distance distance,Visible visible){
    float best=5000.f;
    const typename Entries::value_type* hit=nullptr;
    for(auto& e:cars){
        if(!e.v)continue;
        float t=distance(*e.v);
        if(t>=0 && t<best){best=t;hit=&e;}
    }
    if(!hit || !hit->ai || !hit->ai->enabled || hit->ai->edge<0 || !visible(best))return {};
    return tooltip(*hit->ai,hit->v->bodyId().GetIndexAndSequenceNumber());
}
}
