#include "game/ped_social.h"
#include <cassert>
#include <initializer_list>

struct Walker {
    enum State { Walk, Cross, Down, Flee, Cower, Police, Dead };
    State state = Walk;
    bool cop = false, gang = false, hostile = false, witness = false, rise = false;
    float wallK = 0, unsteady = 0;
    struct { float wound = 0; } pose;
    float calling = -1, spook = -1, gunSeen = 0;
    int companion = 2, id = 1, loop = 0, dir = 1, corner = 2;
};

int main() {
    using namespace ped_social;
    Walker a, b;
    b.companion = 1;
    b.id = 2;
    assert(together(a,b) && together(b,a));
    for (auto state : {Walker::Cross, Walker::Down, Walker::Flee, Walker::Cower, Walker::Police, Walker::Dead}) {
        Walker w = b;
        w.state = state;
        assert(!together(a,w) && !together(w,a));
    }
    for (auto field : {&Walker::cop, &Walker::gang, &Walker::hostile, &Walker::witness, &Walker::rise}) {
        Walker w = b;
        w.*field = true;
        assert(!together(a,w));
    }
    for (auto field : {&Walker::calling, &Walker::spook, &Walker::gunSeen, &Walker::wallK, &Walker::unsteady}) {
        Walker w = b;
        w.*field = 0.1f;
        assert(!together(a,w));
    }
    Walker hurt = b;
    hurt.pose.wound = 1;
    assert(!together(a,hurt));
    for (auto field : {&Walker::companion, &Walker::id, &Walker::loop, &Walker::dir, &Walker::corner}) {
        Walker w = b;
        ++(w.*field);
        assert(!together(a,w));
    }
    assert(room(5, 10, 0) && !room(4, 10, 0) && !room(6, 10, 0));
    assert(!room(10, 20, -0.5f) && !room(10, 20, 0.5f));
    for (int i = -90; i <= 90; ++i) {
        float lane = i / 100.f;
        assert(std::fabs(secondLane(lane)) <= 0.9f);
        assert(std::fabs(secondLane(lane) - lane) >= 0.89f);
    }
    for (int fps : {30, 60, 90, 120, 144, 240}) {
        float dt = 1.f / fps, gap = 1.5f;
        Routine pair, solo;
        pair.phoneUser = solo.phoneUser = true;
        int chats = 0, checks = 0;
        for (int i = 0; i < 46 * fps; ++i) {
            bool chat = pair.tick(dt, true, true);
            assert(!pair.phone);
            chats += chat;
            assert(!solo.tick(dt, false, true));
            checks += solo.phone;
            if (!chat) gap += (pace(1.3f, -gap) - pace(1.3f, gap)) * dt;
        }
        assert(std::fabs(gap) < 0.001f);
        assert(std::fabs(chats * dt - 7.2f) < 3 * dt);
        assert(std::fabs(checks * dt - 5.6f) < 3 * dt);
        solo.phase = pair.phase = 1.f;
        assert(!pair.tick(dt, true, false));
        solo.tick(dt, false, false);
        assert(!solo.phone);
    }
}
