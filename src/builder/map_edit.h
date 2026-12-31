#pragma once
#include "builder/document.h"
#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace builder {
// Resolve before emitting geometry, colliders and parking for this owner.
inline std::optional<Object> resolved(const Document& d,Object o){
    if(o.baked){
        if(d.overlay.deleted.count(o.id))return {};
        auto it=d.overlay.transforms.find(o.id);
        if(it!=d.overlay.transforms.end()){
            o.position=it->second.position;
            o.rotation=it->second.rotation;
        }
    }
    return o;
}
enum Filter : unsigned { Structures=1, Containers=2, Props=4, Everything=7 };
inline unsigned category(const Object& o){
    if(o.prefab=="port.structure")return Structures;
    if(o.prefab=="port.container"||o.prefab=="port.crate")return Containers;
    return Props;
}

struct Entry {
    Id approach;
    V3 position;
    size_t next; // only legal circulating successor
    bool mayEnter(float secondsToCirculatingCar,bool space,float gap=3.f)const{
        return space && gap>0 && secondsToCirculatingCar>=gap;
    }
};
// One arc per approach. Descending XZ angle is counterclockwise seen from +Y.
inline std::vector<Entry> ring(const Document& d,const Node& n){
    if(n.junction!="Roundabout")return {};
    if(!(n.radius>=6 && n.radius<=100))throw std::invalid_argument("Invalid ring radius");
    std::vector<std::pair<float,Id>> angles;
    for(auto& r:d.roads){
        if(r.a!=n.id && r.b!=n.id)continue;
        auto p=r.a==n.id?r.c1:r.c2;
        float x=p[0]-n.position[0],z=p[2]-n.position[2];
        if(!(std::hypot(x,z)>0.001f))throw std::invalid_argument("Missing approach tangent");
        angles.emplace_back(std::atan2(z,x),r.id);
    }
    if(angles.size()<3)throw std::invalid_argument("Roundabout needs three approaches");
    std::sort(angles.rbegin(),angles.rend());
    std::vector<Entry> out;
    for(auto& [a,id]:angles){
        size_t next=(out.size()+1)%angles.size();
        float arc=a-angles[next].first+(next?0.f:6.2831853f);
        if(arc*n.radius<4)throw std::invalid_argument("Overlapping entries");
        out.push_back({id,{n.position[0]+n.radius*std::cos(a),n.position[1],
                          n.position[2]+n.radius*std::sin(a)},next});
    }
    return out;
}
}
