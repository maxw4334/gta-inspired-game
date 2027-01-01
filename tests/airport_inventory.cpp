#include "game/weapons.h"
#include <cassert>
int main(){
    static_assert(W_GRENADE==5);
    Arsenal a{};
    for(int i=W_REVOLVER;i<W_COUNT;i++){
        auto& d=WEAPONS[i];
        a.give(i,d.mag*2);
        a.select(i);
        assert(a.current==i && a.clip[i]==d.mag);
        a.clip[i]=0;
        a.startReload();
        a.update(10);
        assert(a.clip[i]==d.mag && a.reserve[i]==0);
    }
}
