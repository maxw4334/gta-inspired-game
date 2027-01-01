#include "game/passability.h"
#include "game/auto_drive.h"
#include <cassert>
#include <iostream>
int main(){
 static WorldData w;
 w.nodes={{{0,0},0},{{100,0},0},{{100,100},0},{{0,100},0}};
 w.edges={{0,1,10,RoadType::Street,false},{1,2,10,RoadType::Street,false},{2,3,10,RoadType::Street,false},{3,0,10,RoadType::Street,false}};
 w.nodeEdges={{0,3},{0,1},{1,2},{2,3}};
 routing::Graph g(w);
 routing::Profile car{1.9f,1.5f,4.6f,4.7f},truck{2.6f,3.7f,12,13};
 auto back=[&]{return g.route({70,0,0},{1,0},{10,0},car);};
 auto loop=back();
 assert(loop.edges.size()==5&&loop.recovery<0&&loop.points[1]==vec2(100,0));
 g.mask[1].clearance=2.6f;
 assert(g.CanVehiclePassEdge(1,car)&&!g.CanVehiclePassEdge(1,truck));
 assert(!g.turn(0,2,truck)&&!g.turn(0,1,car));
 g.mask[1].blocked=true;w.edges[0].median=true;
 assert(back().points.empty());
 w.edges[0].median=false;
 assert(back().recovery==0);
 g.solid.insert(0);assert(back().points.empty());g.solid.clear();
 w.edges[0].tier=3;assert(back().points.empty());w.edges[0].tier=4;
 w.edges[0].oneWay=true;
 assert(back().points.empty());
 g.mask.clear();w.edges[0].width=6;g.obstacle({50,0,0},1,false);
 assert(!g.CanVehiclePassEdge(0,car));
 autoDriveState a;a.start(3);
 for(int i=0;i<30;i++)assert(a.takeControl(0,.06f,.02f,false,.02f));
 a.setCard(true);
 for(int i=0;i<40;i++)assert(a.takeControl(0,0,1,true,.02f,1));
 a.setCard(false);
 for(int i=0;i<20;i++)assert(a.takeControl(0,0,.4f,false,.02f));
 for(int i=0;i<15;i++)a.takeControl(0,.4f,0,false,.02f);
 assert(!a.active);
 std::cout<<"Passability, recovery selection and takeover passed\n";
}
