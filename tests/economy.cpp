#include "game/shop_incident.h"
#include <cassert>
using namespace shop_loot;
int main() {
    assert(buyer("Low Tide Salvage")==Buyer::None);
    assert(buyer("Fence - Neon Lounge")==Buyer::Club);
    assert(wash(2000000,Buyer::Club,.6f)==1700000);
    assert(wash(2000000,Buyer::Port,.6f)==1200000);
    assert(buyer("Fence - Watch Repair")==Buyer::Watch);
    assert(buyer("Fence - Import Export")==Buyer::Port);
    assert(buyer("Fence - West Storage")==Buyer::Storage);
    assert(buyer("Fence - Pawn & Electronics")==Buyer::Pawn);
    assert(wash(1000,Buyer::None,.6f)==0);
    Goods bag;
    assert(bag.take(400,Kind::Jewelry));
    assert(bag.take(1200,Kind::Tech));
    assert(bag.take(40000,Kind::Cargo));
    assert(bag.quote(Buyer::Watch)==20900);
    assert(bag.quote(Buyer::Pawn)==21100);
    assert(bag.quote(Buyer::Port)==30800);
    int wallet=0;
    assert(!bag.sell(wallet,bag.quote(),Buyer::None));
    assert(!bag.sell(wallet,bag.quote(Buyer::Pawn),Buyer::Watch));
    assert(bag.sell(wallet,30800,Buyer::Port) && wallet==30800);
    assert(!bag.sell(wallet,30800,Buyer::Port) && !bag.value());
    bag.restore(100,150,200,300);
    assert(bag.part(Kind::Jewelry)==100 && bag.part(Kind::Tech)==0);
    bag.restore(201);
    assert(bag.quote(Buyer::Pawn)==101);
    for(int i=0;i<=99;i++){
        Goods g; Incident job; auto cfg=defaults(Tier::High); cfg.takeRange={3000,9000};
        assert(job.begin(1,cfg,0,i));
        int cash=job.takeCash();
        assert(cash>=3000 && cash<=9000 && !job.takeCash());
        assert(job.bag(12000,g,Kind::Tech) && !job.bag(12000,g));
        assert(job.takeBackRoom(14000)==14000 && job.takeBackRoom(14000)==0);
        assert(job.cashTake+g.value()<=35000);
        job.threaten(1);
        assert(!job.tick(10.f));
        assert(job.tick(16.f) && !job.active());
        Incident small; cfg.takeRange={800,2400};
        assert(small.begin(2,cfg,0,i));
        int till=small.takeCash();
        assert(till+400>=1000 && till+1600<=4000);
    }
}
