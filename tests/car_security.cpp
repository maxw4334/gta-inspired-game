#include "../src/game/car_security.h"
#include <cassert>
using namespace theft;
// The stages of a theft and the trackers are in gameplay_states.cpp.
int main() {
    int counts[4]{};
    for(unsigned i=0;i<1000;i++) {
        ++counts[int(level(i,false))];
        assert(level(i,true)>=Level::Alarm);
    }
    for(int n:counts) assert(n>0);
}
