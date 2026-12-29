#include "game/car_security.h"
#include <cassert>
#include <climits>
using namespace shop_loot;

int main() {
    for (Tier tier : {Tier::Low, Tier::Medium, Tier::High}) {
        int count[4]{};
        for (int i=0;i<100;++i) ++count[int(reaction(i,tier))];
        assert(count[3] == (tier==Tier::Low ? 0 : tier==Tier::Medium ? 5 : 8));
        if (tier==Tier::Medium) assert(count[0]==65 && count[1]==20 && count[2]==10);
    }
    for (int hz : {30,60,120,240}) for (int roll : {0,99}) {
        Incident job;
        Goods goods;
        assert(job.begin(3,Tier::Medium,roll,roll));
        job.securityDisarmed=true;
        job.identify("red shirt",false);
        job.alarm();
        assert(!job.loud);
        assert(job.takeCash()==(roll==0?70:180));
        assert(job.takeCash()==0 && job.takeBackRoom()==250 && job.takeBackRoom()==0);
        assert(job.bag(151,goods) && !job.bag(151,goods));
        assert(!job.tick(120));
        job.exit();
        assert(!job.begin(4,Tier::High,2,2));
        int steps=(roll==0?60:90)*hz;
        for(int i=0;i<steps-6;++i) assert(!job.tick(1.f/hz));
        int fired=0;
        for(int i=0;i<12;++i) fired+=job.tick(1.f/hz);
        assert(fired==1 && job.suspectRecognized && !job.weaponSpotted);
        int wallet=0;
        assert(!goods.sell(wallet,75) && goods.sell(wallet,76) && wallet==76 && !goods.sell(wallet,76));
        assert(job.begin(7,Tier::High,99,roll));
        job.identify("coat",true);
        job.threaten(1);
        job.threaten(8);
        job.securityDisarmed=true;
        job.footageDestroyed=true;
        job.spotVehicle(42,"blue coupe");
        assert(!job.tick(2) && job.staff==Staff::Rush);
        assert(job.description()=="No suspect description / armed / blue coupe");
        job.respray(43); assert(job.vehicleRecognized);
        job.respray(42); assert(!job.vehicleRecognized && job.weaponSpotted);
        assert(!job.tick(roll==0?12:22) && job.tick(1) && !job.tick(1));
    }
    Incident a;
    a.begin(0,Tier::Medium,99,50); a.threaten(4); a.tick(2);
    assert(a.staff==Staff::Draw);
    Incident b;
    b.begin(0,Tier::Medium,71,0); b.threaten(1); b.tick(1);
    assert(b.staff==Staff::Hesitate); b.defuse(); b.tick(2); assert(b.staff==Staff::Defuse);
    b.identify("bandana",true); b.removeDisguise(); assert(!b.suspectRecognized && b.weaponSpotted);
    Incident c;
    c.begin(2,Tier::Low,0,0); c.identify("Suspect wearing a hat",false);
    c.noticeOutfit(true,false); assert(c.suspectRecognized);
    c.noticeOutfit(false,false); assert(!c.suspectRecognized);
    c.takeCash(); c.exit(); assert(c.loud && !c.weaponSpotted);
    theft::Security sec;
    sec.goods.restore(-1); assert(!sec.goods.value());
    assert(sec.goods.take(INT_MAX) && !sec.goods.take(1));
    int wallet=INT_MAX;
    assert(!sec.goods.sell(wallet,sec.goods.quote()));
    sec={}; assert(!sec.goods.value());
}
