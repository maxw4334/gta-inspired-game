#pragma once
#include "builder/port.h"
#include "world/worldgen.h"
#include <memory>
namespace builder {
// Called on commit (mouse release), never on the drag preview. The host owns GPU,
// Jolt and AI resources. Stage them before publishing the replacement at a safe point.
using Publish=std::function<bool(std::unique_ptr<WorldData>,const Rebuild&)>;
inline Apply live(const Catalog& catalog,Publish publish){
    return [&catalog,publish=std::move(publish)](const Document& d,const Rebuild& request){
        auto world=std::make_unique<WorldData>();
        generateWorld(*world,d.seed);
        applyLayout(*world,d,catalog,true);
        world->nodeEdges.assign(world->nodes.size(),{});
        for(size_t i=0;i<world->edges.size();++i){
            auto& road=world->edges[i];
            world->nodeEdges.at(road.a).push_back(int(i));
            world->nodeEdges.at(road.b).push_back(int(i));
        }
        return publish(std::move(world),request);
    };
}
}
