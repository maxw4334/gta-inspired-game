#include "game/street_awareness.h"
#include <cassert>
int main() {
    using namespace street_awareness;
    assert(hint(0,0,.5f,-1));
    assert(hint(2,0,1,1));
    assert(!hint(5,0,1,1));
    assert(!hint(0,3,1,1));
    assert(!hint(2,0,1,-1));
    assert(!hint(0,0,3,1));
    assert(visible(30,29) && !visible(30,-10) && !visible(95,94));
    for (float sign : {-1.f,1.f}) {
        // Cross the lane between the old 0.7 and 1.4 second samples.
        float cap = crossing(10,sign*5.25f,0,-sign*5,10,1.65f);
        assert(cap > 0 && cap < 10);
        assert(crossing(4,sign*2,0,-sign*2,10,1.65f) < cap);
        assert(crossing(10,sign*5,0,sign*2,10,1.65f) > 100);
        assert(crossing(10,sign*2,1,0,10,1.65f) > 100);
        assert(crossing(30,sign*3,0,-sign*5,10,1.65f) > 100);
        assert(crossing(4,sign*8,0,-sign*4,15,1.65f) > 100);
    }
}
