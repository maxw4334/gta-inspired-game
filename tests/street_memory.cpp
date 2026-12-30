#include "../src/game/ped_social.h"
#include <cassert>
int main() {
    for (int hz : {30,60,120,240}) {
        ped_social::Routine a, b;
        auto& m = a.memory;
        assert(!m.friendly(0) && m.canBump(0));
        m.remember(1, 0);
        assert(m.friendly(60) && !m.friendly(61));
        assert(m.bump(5)==1 && !m.friendly(6));
        for (int i=0; i<4*hz; ++i) assert(!m.canBump(5.+double(i)/hz));
        assert(m.canBump(9) && m.bump(9)==2);
        assert(b.memory.heat(9)==0 && b.memory.canBump(9));
        assert(m.bump(13)==3 && m.bump(17)==3);
        assert(m.heat(37)==2 && m.heat(57)==1 && m.heat(77)==0);
        m.remember(18,0);
        assert(m.friendly(19) && !m.heat(19) && !m.friendly(0));
    }
}
