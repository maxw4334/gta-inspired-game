#include "builder/lot_access.h"
#include "game/traffic_policy.h"
#include "game/stop_debug.h"
#include "game/police_search.h"
#include "game/police_spawn.h"
#include "game/pursuit_drive.h"
#include "game/dispatch_radio.h"
#include <cassert>
#include <iostream>
using glm::vec2;
struct Node {vec2 pos; float y=0,size=8;};
enum class Kind {Street,Highway};
struct Edge {int a,b;float width=12;bool oneWay=false,bridge=false,tunnel=false,ring=false;int tier=3;Kind type=Kind::Street;};
struct Map {
    std::vector<Node> nodes{{{0,0}},{{160,0}},{{-160,0}}};
    std::vector<Edge> edges{{0,1},{0,2}};
    std::vector<std::vector<int>> nodeEdges{{0,1},{0},{1}};
};
int main(){
    Map m;
    auto free=[](auto){return false;};
    assert(police_search::target(m,0,vec2(0),vec2(0),free,vec2(-1,0))==2);
    m.edges[1].oneWay=true;
    assert(police_search::target(m,2,vec2(-160,0),vec2(0),free)==-1);
    using namespace police_spawn;
    Ask a{};a.stars=3;a.spotted=true;a.limit=searchSeconds(3,true);a.unseen=20;
    assert(a.limit==40&&allowed(a));
    Intercept out{};
    struct Lane {vec2 a,b;float y0,y1;};
    auto lane=[&](int id,int from){auto e=m.edges[id];return Lane{m.nodes[from].pos,m.nodes[e.a+e.b-from].pos,2,2};};
    m.edges[1].oneWay=false;
    assert(trace(m,0,vec2(95,0),vec2(1,0),-120,lane,out)&&out.edge==1&&out.x==-25&&out.y==2);
    m.edges[1].oneWay=true;
    assert(!trace(m,1,vec2(-60,0),vec2(-1,0),50,lane,out));
    auto sample=[](int s,Intercept& p){p={float(s),0,0,0};return true;};
    assert(corridor(a,true,sample,[](auto p){return p.x<170;},[](auto p){return p.x>180;},out)&&out.x==195);
    assert(corridor(a,false,sample,free,[](auto){return true;},out)&&out.x==-95);
    a.unseen=30;assert(!allowed(a));
    assert(pursuit::interceptSpeed(32,3,true,true,120,0,1,55)==48);
    assert(pursuit::interceptSpeed(32,3,true,true,120,1.5f,1,55)<10);
    assert(!pursuit::requestTurnaround(-1,15,3,false));
    dispatch::Radio r;
    assert(!r.allowExitOrder(25,0,8)&&!r.allowExitOrder(-12,0,8)&&r.allowExitOrder(0,0,8));
    auto street=[](){return "s";};auto yes=[](){return true;};
    r.observe(true,true,0,.1f,0,street);assert(r.begin(yes));r.lineEnded();r.replyDue(1);r.lineEnded();
    r.observe(true,false,0,3,0,street);assert(!r.begin(yes));
    r.observe(true,false,0,1,0,street);assert(r.begin(yes)->cue==dispatch::Cue::Lost);
    using namespace commute;
    StopTicket t;
    for(int i=0;i<49;i++){
        t.update(7,i,1,.6f,0);
        assert(!t.eligible(false,true,true,true)&&!t.eligible(true,false,true,true)&&!t.eligible(true,true,false,true));
        if(i>=2)assert(winner({{float(i),{0,1},1},{t.arrival,{1,0},4}},i)==4);
    }
    assert(t.eligible(true,true,true,true));
    t.update(8,50,.1f,.5f,0);assert(!t.eligible(true,true,true,true));
    assert(std::string_view(traffic_debug::code({"Exit blocked"},true))=="BOX_BLOCKED");
    auto yesCut=[](auto){return true;};
    auto cuts=builder::access::generate(m,{{9,{60,15},0,12},{1,{80,-15},0,4}},yesCut);
    assert(cuts.size()==2&&cuts[0].width==5&&cuts[1].width==8&&cuts[1].excludes({60,6},0));
    m.edges[0].bridge=true;assert(builder::access::generate(m,{{9,{60,15},0}},yesCut).empty());
    std::cout<<"Corridor, stop queue, radio and lot checks passed\n";
}
