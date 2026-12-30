// Draws somebody going along from the side and from behind, one stride in eight pictures a speed, and measures what makes a gait read as it does.
// Built like tools/legs_check.cpp:  ./gait_view out.svg [female]
#include "game/mocap.h"
#include "game/weapons.h"
#include <cstdarg>
#include <cstdio>
#include <fstream>
#include <sstream>
void logInfo(const char*, ...) {} void logError(const char* f, ...) { va_list a; va_start(a, f); vprintf(f, a); va_end(a); puts(""); }
bool loadGameFile(const char* p, std::string& out) { std::ifstream f(p, std::ios::binary); if (!f) return false; std::stringstream s; s << f.rdbuf(); out = s.str(); return true; }
int main(int argc, char** argv) {
    mocap::load(); const bool fem = argc > 2; const Skeleton& sk = skeleton(fem); std::ofstream o(argc > 1 ? argv[1] : "gait.svg");
    const float V[] = {0.f, 1.6f, 2.4f, 3.2f, 5.5f}; const int N = 8; const float PX = 105;
    o << "<svg xmlns='http://www.w3.org/2000/svg' width='" << N * 2 * PX << "' height='" << 5 * 215 << "'><rect width='100%' height='100%' fill='#f4f4f4'/>\n";
    for (int r = 0; r < 5; r++) {
        HumanPose p; p.seed = 0.5f; FootPlanter feet; mocap::Mover mv; vec3 pos(0); const float dt = 1 / 60.f; vec2 v(0); int pic = 0; float t = 0, start = -1, ph0 = 0;
        struct R { float lo = 1e9f, hi = -1e9f, sum = 0; int n = 0; void add(float x) { lo = std::min(lo, x); hi = std::max(hi, x); sum += x; n++; } } ankle, pelYaw, pelRoll, chest, trunk, elbow, wristY, wristZ, wristX, knee, armOut, head;
        for (; t < 14; t += dt) {
            v += (vec2(0, V[r]) - v) * (1 - std::exp(-6 * dt)); pos += vec3(0, 0, v.y) * dt; p.advance(dt, vec3(0, 0, v.y), 0); p.time += dt;
            mv.step(p, vec2(0, V[r]), 0, mocap::Street, 1.f, dt, 12); feet.step(sk, p, pos, 0, dt); BonePose b; solveHuman(sk, p, b); const Xf* B = b.b;
            if (t < 6) continue;
            const float D = 57.3f; auto yaw = [&](quat q) { vec3 x = q * vec3(1, 0, 0); return D * std::atan2(-x.z, x.x); };
            pelYaw.add(yaw(B[B_PELVIS].q)); pelRoll.add(D * std::asin((B[B_PELVIS].q * vec3(1, 0, 0)).y)); chest.add(yaw(B[B_CHEST].q)); vec3 up = B[B_NECK].p - B[B_PELVIS].p; trunk.add(D * std::atan2(up.z, up.y)); head.add(D * std::asin(-(B[B_HEAD].q * vec3(0, 0, 1)).y));
            for (int i = 0; i < 2; i++) { const float s = i ? -1.f : 1.f; const Xf &u = B[i ? B_UARM_R : B_UARM_L], &f = B[i ? B_FARM_R : B_FARM_L], &h = B[i ? B_HAND_R : B_HAND_L], &th = B[i ? B_THIGH_R : B_THIGH_L], &sh = B[i ? B_SHIN_R : B_SHIN_L], &an = B[i ? B_FOOT_R : B_FOOT_L];
                elbow.add(D * std::acos(clampf(glm::dot(glm::normalize(f.p - u.p), glm::normalize(h.p - f.p)), -1.f, 1.f))); wristY.add(h.p.y); wristZ.add(h.p.z - B[B_CHEST].p.z); wristX.add(s * h.p.x); armOut.add(s * (f.p.x - u.p.x) * 100);
                if (p.mo.down >> i & 1) { ankle.add(s * (an.p.x) * 100); knee.add(D * std::acos(clampf(glm::dot(glm::normalize(sh.p - th.p), glm::normalize(an.p - sh.p)), -1.f, 1.f))); } }
            const float T = r ? strideLength(V[r]) / V[r] : 1.f; if (start < 0) { if (r && std::fabs(std::sin(p.phase * 0.5f)) > 0.06f && t < 9) continue; start = t; ph0 = p.phase; }
            if (pic < N && t - start >= pic * T / N) {
                for (int view = 0; view < 2; view++) {
                    const float X = (view * N + pic + 0.5f) * PX, Y = r * 215 + 205; auto P = [&](vec3 q) { return vec2(X + (view ? -q.x * -1.f : q.z) * 100.f, Y - q.y * 100.f); };
                    auto seg = [&](vec3 a, vec3 c, float w, const char* col) { vec2 A = P(a), C = P(c); o << "<line x1='" << A.x << "' y1='" << A.y << "' x2='" << C.x << "' y2='" << C.y << "' stroke='" << col << "' stroke-width='" << w << "' stroke-linecap='round'/>\n"; };
                    for (int k = 1; k >= 0; k--) { const int i = view ? k : 1 - (1 - k); const char* col = i ? "#c04030" : "#3050b0"; const int U = i ? B_UARM_R : B_UARM_L, L = i ? B_THIGH_R : B_THIGH_L;
                        seg(B[L].p, B[L + 1].p, 13, col); seg(B[L + 1].p, B[L + 2].p, 9, col); seg(B[L + 2].p - vec3(0, 0.05f, 0), B[L + 2].p + B[L + 2].q * vec3(0, -0.06f, 0.15f), 7, col);
                        if (k == 1) { seg(B[B_PELVIS].p, B[B_CHEST].p, 20, "#555"); seg(B[B_CHEST].p, B[B_NECK].p, 22, "#555"); seg(B[B_UARM_L].p, B[B_UARM_R].p, 12, "#555"); seg(B[B_THIGH_L].p, B[B_THIGH_R].p, 13, "#555"); seg(B[B_HEAD].p + B[B_HEAD].q * vec3(0, 0.06f, 0), B[B_HEAD].p + B[B_HEAD].q * vec3(0, 0.12f, 0.02f), 18, "#a07050"); }
                        seg(B[U].p, B[U + 1].p, 9, col); seg(B[U + 1].p, B[U + 2].p, 7, col); seg(B[U + 2].p, B[U + 2].p + B[U + 2].q * vec3(0, -0.09f, 0), 8, "#a07050"); }
                }
                pic++;
            }
        }
        auto s = [](const R& x) { static char q[8][40]; static int i = 0; i = (i + 1) % 8; snprintf(q[i], 40, "%.0f..%.0f (%.1f)", x.lo, x.hi, x.sum / x.n); return q[i]; };
        printf("%.1f m/s  foot beside middle %s cm | stance knee %s | hips yaw %s roll %s\n", V[r], s(ankle), s(knee), s(pelYaw), s(pelRoll));
        printf("         chest yaw %s | trunk %s | head down %s | elbow %s | elbow out %s cm\n", s(chest), s(trunk), s(head), s(elbow), s(armOut));
        printf("         wrist height %.2f..%.2f fore-aft %.2f..%.2f side %.2f..%.2f\n", wristY.lo, wristY.hi, wristZ.lo, wristZ.hi, wristX.lo, wristX.hi);
    }
    o << "</svg>\n";
}
