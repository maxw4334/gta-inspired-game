// g++ -std=c++17 -Isrc tests/armory.cpp src/game/weapons.cpp -o armory && ./armory
#include "game/city_config.h"
#include <cassert>
#include <fstream>
#include <iostream>
#include <set>

namespace {
struct V {
    float x,y,z;
    V(float a,float b,float c):x(a),y(b),z(c){}
    V operator+(V b)const{return {x+b.x,y+b.y,z+b.z};}
    V operator*(float k)const{return {x*k,y*k,z*k};}
};
std::string read(const char* path){
    std::ifstream f(path);assert(f);
    return {std::istreambuf_iterator<char>(f),{}};
}
void motion(int id,float dt){
    auto p=WEAPONS[id].projectile;
    V v(p.speed,0,0),pos(0,0,0);
    for(float t=0;t<1-.00001f;t+=dt)pos=pos+p.step(v,std::min(dt,1-t));
    float remaining=p.fuse,elapsed=0;
    for(int i=0;i<2000 && remaining>0;i++)elapsed+=p.tick(remaining,dt);
    assert(remaining==0 && std::abs(elapsed-p.fuse)<.0001f && p.tick(remaining,dt)==0);
    if(id==W_RPG){
        assert(std::abs(pos.x-51)<.005f && v.x>p.speed && pos.y==0);
        assert(p.impact() && p.power>WEAPONS[W_GL40].projectile.power);
    }else{
        assert(std::abs(pos.y+4.905f)<.005f && std::abs(pos.x-p.speed)<.005f);
        assert(p.impact()==(id!=W_GRENADE));
    }
}
void chains(){
    using namespace armory;
    assert(blast(0,2)==1 && blast(10,2)==.5f && blast(20,2)==0 && blast(23,2)==0);
    assert(impulseScale(blast(5,2),2,1)>impulseScale(blast(5,1),1,1));
    assert(impulseScale(blast(22,2),2,1)==0);
    assert(!ignite(2,1,true,false) && !ignite(2,1,false,true));
    assert(carDamage(0,2,false,.15f)<1 && carDamage(0,2,false,1)>1);
    // Run the same body-gap and secondary-damage rules as Game::explode.
    // Three closely parked vehicles, then a gap, a mission car and a wreck.
    const float x[]={0,2.4f,4.8f,50,1,2};
    float hp[]={1,1,1,1,1,0};
    bool lit[6]{};
    std::vector<int> queue;
    auto detonate=[&](float centre,float power,bool secondary){
        for(int i=0;i<6;i++){
            if(lit[i] || hp[i]<=0 || i==4)continue;
            float gap=std::max(0.f,std::abs(x[i]-centre)-1.f);
            float damage=carDamage(gap,power,secondary,1);
            if(ignite(damage,hp[i],i==4,hp[i]<=0)){lit[i]=true;queue.push_back(i);}
            else hp[i]-=damage;
        }
    };
    detonate(-2,1,false);
    assert(queue.size()==1);
    for(size_t i=0;i<queue.size();++i)detonate(x[queue[i]],1.3f,true);
    assert(queue.size()==3 && lit[2] && !lit[3] && !lit[4] && !lit[5]);
}
}
int main(){
    using namespace armory;
    static_assert(W_PISTOL==1 && W_GRENADE==5 && W_MARKSMAN==8 && W_COUNT==21);
    auto guns=read("data/weapons.json"),fleet=read("data/vehicles.json"),sites=read("data/venues.json");
    city::load(fleet,sites,guns);
    std::set<std::string> meshes;
    int exclusive=0;
    for(auto row:gunShopStock()){
        auto& w=WEAPONS[row.id];
        assert(meshes.insert(w.mesh).second && row.tier>0 && w.proxy>=1 && w.proxy<=5);
        if(row.exclusive){++exclusive;assert(w.price>=7000);}
        assert(w.mag>0 && w.maxReserve>0 && w.ammoPack>0);
        Arsenal inventory;inventory.give(row.id,99999);
        assert(inventory.clip[row.id]==w.mag && inventory.reserve[row.id]==w.maxReserve);
        assert(inventory.equip(row.id,false));
        for(unsigned bit:{1u,2u,4u}){
            int wallet=10000;
            bool allowed=(w.compatible()&bit)!=0;
            assert(inventory.toggle(row.id,bit,wallet)==allowed);
            if(allowed){
                int spent=wallet;
                assert(inventory.toggle(row.id,bit,wallet) && wallet==spent);
            }
        }
    }
    assert(exclusive==2 && meshes.size()==20);
    for(int id:{W_GRENADE,W_MOLOTOV,W_GL40,W_RPG})
        for(float dt:{1/30.f,1/60.f,1/144.f})motion(id,dt);
    assert(WEAPONS[W_GL40].projectile.fuse<3 && WEAPONS[W_GL40].projectile.fuse>0);
    chains();
    for(int w:{W_SHOTGUN,W_SAWED,W_COMBAT})assert(WEAPONS[w].pellets>1 && carry(w,3)>carry(w,24));
    Arsenal a;int cash=20000;
    for(int w:{W_PISTOL,W_MICRO,W_RIFLE,W_RPG,W_GRENADE})a.give(w,5);
    a.select(W_PISTOL);
    assert(alert(a.suppressed())==45);
    assert(a.toggle(W_PISTOL,Suppressor,cash) && alert(a.suppressed())==9);
    assert(a.toggle(W_PISTOL,Optic,cash) && a.optic()>1);
    assert(a.toggle(W_PISTOL,Extended,cash) && a.capacity(W_PISTOL)==18);
    assert(!a.toggle(W_PISTOL,3,cash) && !a.toggle(W_RPG,Suppressor,cash));
    int cost=a.refillPrice(-1),poor=cost-1;
    assert(!a.refillAll(poor) && poor==cost-1 && a.total(W_MICRO)==5);
    assert(a.refillAll(cash) && a.refillPrice(-1)==0 && a.clip[W_PISTOL]==18);
    assert(!a.toggle(W_PISTOL,Extended,cash)); // reserve already full
    a.reserve[W_PISTOL]-=6;
    int before=a.total(W_PISTOL);
    assert(a.toggle(W_PISTOL,Extended,cash) && a.total(W_PISTOL)==before);
    a.clip[W_PISTOL]--;
    int quote=a.refillPrice(W_PISTOL),wallet=cash;
    assert(a.refill(W_PISTOL,cash) && cash==wallet-quote && !a.refillAll(cash));
    a.select(W_MICRO);a.select(W_RIFLE);a.select(W_RPG);assert(a.shoulder==W_RPG);
    a.enterCar();assert(a.current==W_FIST && a.selectDriveBy() && a.current==W_MICRO);
    assert(!a.equip(W_RIFLE,true) && !a.equip(W_RPG,true) && !a.equip(W_GRENADE,true));
    a.leaveCar();assert(a.current==W_RPG);
    a.holster();assert(a.current==W_FIST);
    std::cout<<"Armory: 20 entries, motion, chain reactions, alerts, carry, mods and transactions passed\n";
}
