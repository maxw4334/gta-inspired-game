// How deep the arms go into the trunk through a whole stride, at every speed, in every fit of clothes. Links src/game/human_anim.cpp.
#include "game/human.h"
#include <cassert>
#include <cstdio>
int main() {
    float worst = 0;
    for (int fem = 0; fem < 2; fem++) for (float girth : {0.018f, 0.034f, 0.055f}) for (float v : {0.f, 0.8f, 1.35f, 2.2f, 3.5f, 4.5f, 6.f, 7.6f}) {
        float deep = 0;
        for (int k = 0; k < 48; k++) {
            HumanPose p; p.move = {0, v}; p.speed = v; p.phase = k * 2 * PI / 48; p.seed = 0.5f; p.girth = girth;
            BonePose b; solveHuman(skeleton(fem), p, b);
            const Xf &pe = b.b[B_PELVIS], &ch = b.b[B_CHEST];
            for (int i = 0; i < 2; i++) { // along the forearm to the knuckles
                vec3 el = b.b[i ? B_FARM_R : B_FARM_L].p, w = b.b[i ? B_HAND_R : B_HAND_L].p;
                for (float t : {0.f, 0.25f, 0.5f, 0.75f, 1.f, 1.25f}) {
                    vec3 q = glm::mix(el, w, t), a = pe.p - pe.q * vec3(0, 0.06f, 0), up = ch.p + ch.q * vec3(0, 0.10f, 0) - a;
                    float s = saturate(glm::dot(q - a, up) / glm::dot(up, up));
                    vec3 l = glm::conjugate(glm::slerp(pe.q, ch.q, s)) * (q - a - up * s);
                    float hx = lerpf(0.172f, 0.160f, s) + girth, hz = lerpf(0.112f, 0.118f, s) + girth, d = 1.f - std::sqrt(l.x * l.x / (hx * hx) + l.z * l.z / (hz * hz));
                    if (glm::dot(q - a, up) < 0) continue; // below the hem
                    deep = std::max(deep, d * std::min(hx, hz));
                }
            }
        }
        printf("%s girth %.3f speed %.1f: arm centre %.0f mm inside\n", fem ? "f" : "m", girth, v, deep * 1000);
        worst = std::max(worst, deep);
    }
    printf("worst %.0f mm\n", worst * 1000);
    assert(worst < 0.005f);
}
