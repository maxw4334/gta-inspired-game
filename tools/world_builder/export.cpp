#include "builder/port.h"
#include "world/worldgen.h"
#include <iostream>
int main(int argc,char** argv)try{
    builder::Path path=argc>1?argv[1]:"maps/port_solace";
    if(std::filesystem::exists(path))throw std::runtime_error("Choose a new output path");
    auto c=builder::catalog("assets/prefabs");
    static WorldData world;
    generateWorld(world,1337);
    auto d=builder::snapshot(world,1337);
    builder::save(path,d,c);
    auto check=builder::load(path,c);
    if(check.height!=d.height||check.rgba!=d.rgba)throw std::runtime_error("Terrain round trip failed");
    builder::applyLayout(world,check,c,true);
    std::cout<<d.nodes.size()<<" nodes, "<<d.roads.size()<<" roads, "<<d.pois.size()<<" POIs, "<<d.parcels.size()<<" parcels, "<<d.objects.size()<<" shells\n";
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
