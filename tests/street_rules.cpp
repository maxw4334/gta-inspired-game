#include "game/street_rules.h"
#include <cassert>
int main() {
    using namespace street;
    assert(blocksExit(4,0,2,1,5,1));
    assert(blocksExit(7,2,1,2,5,1));
    assert(!blocksExit(9,0,2,1,5,1));
    assert(!blocksExit(4,3,2,1,5,1));
    assert(!clearToPass(35,0,5,2,-15));
    assert(!clearToPass(-10,0,5,2,8));
    assert(clearToPass(12,3.4f,5,2,0));
    assert(yields(true,true,13,12) && !yields(true,true,12,13));
    assert(!yields(false,false,13,12));
    assert(yields(true,false,12,13));
    // Two cars nose to nose, whatever room each has and whichever asks: never both back, and one does if either can.
    for(int r=0;r<4;r++) for(uint32_t a=1;a<40;a++) for(uint32_t b=1;b<40;b++) if(a!=b) {
        const bool ra=r&1, rb=r&2, first=yields(ra,rb,a,b), second=yields(rb,ra,b,a);
        assert(!(first&&second)); assert((first||second)==(ra||rb)); assert(!first||ra); assert(!second||rb);
    }
    int cling=0, accelerated=0;
    for(int i=0;i<1000;i++){
        float roll=(i+.5f)/1000.f;
        assert(reaction(roll,true,true)==Intent::Surrender);
        cling+=reaction(roll,false,false)==Intent::Clinging;
        accelerated+=reaction(roll,false,true)==Intent::Clinging;
    }
    assert(cling==270 && accelerated==350);
    assert(reaction(.1f,false,false)==Intent::Fight);
    assert(reaction(.8f,false,true)==Intent::Flee);
}
