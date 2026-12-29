#include "platform/driving_input.h"
#include <cassert>
using namespace driving_input;
int main() {
    assert(keyboardSteer(true,false) == -1);
    assert(keyboardSteer(false,true) == 1);
    assert(keyboardSteer(true,true) == 0);
    assert(keyboardSteer(false,false) == 0);
    assert(stick(0) == 0 && stick(0.079f) == 0 && stick(-0.08f) == 0);
    assert(stick(0.10f) > 0 && stick(0.25f) < 0.25f);
    assert(stick(1) == 1 && stick(-32768.f/32767.f) == -1);
    assert(trigger(-1) == 0 && trigger(0.03f) == 0 && trigger(0.04f) > 0 && trigger(1.01f) == 1);
    for (int i = 0; i < 32767; ++i) {
        const float a = i / 32767.f, b = (i+1) / 32767.f;
        assert(stick(a) == -stick(-a));
        assert(stick(b) >= stick(a));
        assert(trigger(b) >= trigger(a));
        assert(trigger(a) >= 0 && trigger(a) <= 1);
    }
}
