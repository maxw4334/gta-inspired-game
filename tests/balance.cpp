#include "game/balance.h"
#include <cassert>
#include <cstdio>
#include <initializer_list>
struct Run { Balance::Result r; int steps; float time, dist; };
static Run run(float shove, float legs, float tire, float fps) {
    Balance b; b.legs = legs; b.shove({shove, 0}); Run o{Balance::Reeling, 0, 0, 0};
    while (o.r == Balance::Reeling && o.time < 9.f) { glm::vec2 m; o.r = b.update(1 / fps, (b.steps & 1) ? 0.5f : -0.5f, tire, m); o.dist += m.x; o.time += 1 / fps; o.steps = std::max(o.steps, b.steps); }
    return o;
}
int main() {
    for (float s : {0.5f, 1.f, 1.4f, 1.8f, 2.4f}) for (float l : {1.f, 0.7f, 0.5f, 0.3f}) {
        Run a = run(s, l, 0.05f, 60), d = run(s, l, 0.16f, 60);
        printf("shove %.1f legs %.1f: living %s %d steps %.1fs %.1fm | dying %s %d steps %.1fs\n", s, l, a.r == Balance::Lost ? "falls" : "stands", a.steps, a.time, a.dist, d.r == Balance::Lost ? "falls" : "stands", d.steps, d.time);
        assert(a.time < 5.f && std::isfinite(a.dist));
        for (float fps : {30.f, 90.f, 144.f, 240.f}) { Run b = run(s, l, 0.05f, fps); assert(b.r == a.r && b.steps == a.steps && std::fabs(b.dist - a.dist) < 0.08f); }
    }
    assert(run(1.f, 1.f, 0.05f, 60).r == Balance::Steady && run(1.f, 1.f, 0.05f, 60).steps <= 4); // a shove costs a healthy person a step or two
    assert(run(2.4f, 1.f, 0.05f, 60).r == Balance::Lost);                                        // a hard one puts anyone down
}
