// Walks a body through paces with the motion capture and measures what the eye would catch: feet sliding while they are down,
// joints that jump, soles in the ground. Run from the repository's root.
#include "game/mocap.h"
#include <cstdarg>
#include <cstdio>
#include <chrono>
#include <fstream>
#include <sstream>
void logInfo(const char* f, ...) { va_list a; va_start(a, f); vprintf(f, a); va_end(a); puts(""); }
void logError(const char* f, ...) { va_list a; va_start(a, f); vprintf(f, a); va_end(a); puts(""); }
bool loadGameFile(const char* p, std::string& out) { std::ifstream f(p, std::ios::binary); if (!f) return false; std::stringstream s; s << f.rdbuf(); out = s.str(); return true; }

struct Leg { float secs; vec2 vel; float faceRate; }; // velocity in the world; NaN-free facing: < -90 follow the velocity, else turn by that rate
int main(int argc, char** argv) {
    const bool trace = argc > 2;
    const bool on = argc < 2 || argv[1][0] != '0';
    const auto t0 = std::chrono::steady_clock::now();
    if (on && !mocap::load()) return 1;
    printf("loaded in %.0f ms\n", std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count());
    struct Run { const char* name; mocap::Style style; std::vector<Leg> legs; } runs[] = {
        {"stand", mocap::Street, {{8, {0, 0}, 0}}}, {"stroll 1.4", mocap::Street, {{1, {0, 0}, 0}, {8, {0, 1.4f}, -99}}}, {"walk 2.2", mocap::Street, {{8, {0, 2.2f}, -99}}},
        {"jog 4.5", mocap::Street, {{1, {0, 0}, 0}, {8, {0, 4.5f}, -99}}}, {"sprint 7.6", mocap::Street, {{8, {0, 7.6f}, -99}}},
        {"start stop", mocap::Street, {{2, {0, 4.5f}, -99}, {1.5f, {0, 0}, 0}, {2, {0, 7.6f}, -99}, {2, {0, 0}, 0}, {2, {0, 1.4f}, -99}, {2, {0, 0}, 0}}},
        {"zigzag 4.5", mocap::Street, {{1.5f, {0, 4.5f}, -99}, {1.5f, {4.5f, 0}, -99}, {1.5f, {0, 4.5f}, -99}, {1.5f, {-4.5f, 0}, -99}, {1.5f, {0, -4.5f}, -99}}},
        {"turn on the spot", mocap::Street, {{1, {0, 0}, 0}, {2, {0, 0}, 1.5f}, {1, {0, 0}, 0}, {2, {0, 0}, -2.5f}}},
        {"strafe left 2.4", mocap::Street, {{6, {2.4f, 0}, 0}}}, {"strafe right 1.5", mocap::Street, {{6, {-1.5f, 0}, 0}}}, {"backwards 2.0", mocap::Street, {{6, {0, -2.0f}, 0}}}, {"diagonal 2.4", mocap::Street, {{6, {1.7f, 1.7f}, 0}}},
        {"limp 1.0", mocap::LimpL, {{6, {0, 1.0f}, -99}}}, {"limp 1.7", mocap::LimpR, {{6, {0, 1.7f}, -99}}}, {"phone 1.3", mocap::Phone, {{6, {0, 1.3f}, -99}}}, {"pockets 1.3", mocap::Pockets, {{6, {0, 1.3f}, -99}}}, {"rushed 1.7", mocap::Rushed, {{6, {0, 1.7f}, -99}}}};
    int bad = 0; double spent = 0; int steps = 0;
    printf("%-18s %6s %6s %6s | %6s %6s | %6s %5s %5s %5s %6s\n", "", "slide", "p95", "worst", "snap", "worst", "sunk", "air", "jumps", "reach", "steps/m");
    for (auto& r : runs) {
        const Skeleton& sk = skeleton(false); HumanPose p; FootPlanter feet; mocap::Mover mv; vec3 pos(0), vel(0); float yaw = 0; const float dt = 1.f / 60.f;
        std::vector<float> slide, snap; float sunk = 0, reach = 0; int strikes = 0, n = 0, air = 0; vec3 solePrev[2]{}, heelPrev[2]{}; bool downPrev[2] = {true, true}; quat q1[BONE_COUNT], q2[BONE_COUNT]; int hist = 0;
        for (auto& l : r.legs) for (float t = 0; t < l.secs; t += dt) {
            const vec3 want(l.vel.x, 0, l.vel.y); vec3 push = want - vel; const float most = 10.f * dt; if (glm::length(push) > most) push *= most / glm::length(push);
            vel += push; pos += vel * dt; const float was = yaw;
            if (l.faceRate > -90) yaw += l.faceRate * dt; else if (glm::length(l.vel) > 0.1f) yaw += clampf(wrapAngle(std::atan2(l.vel.x, l.vel.y) - yaw) * expDecay(12.f, dt), -6.f * dt, 6.f * dt);
            p.advance(dt, vel, yaw); p.time += dt;
            const vec2 lf(std::cos(yaw), -std::sin(yaw)), fw(std::sin(yaw), std::cos(yaw));
            const auto a = std::chrono::steady_clock::now();
            if (on) mv.step(p, vec2(glm::dot(l.vel, lf), glm::dot(l.vel, fw)), wrapAngle(yaw - was) / dt, r.style, 1.f, dt, 12.f);
            spent += std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - a).count(); steps++;
            feet.step(sk, p, pos, yaw, dt);
            BonePose b; solveHuman(sk, p, b); const quat face = glm::angleAxis(yaw, vec3(0, 1, 0)); n++; bool any = false;
            for (int i = 0; i < 2; i++) {
                const Xf& f = b.b[i ? B_FOOT_R : B_FOOT_L]; const float dip = std::asin(clampf(-(f.q * vec3(0, 0, 1)).y, -1.f, 1.f));
                const vec3 sole = pos + face * (f.p + f.q * vec3(0, -sk.ankleH, 0.13f)), heel = pos + face * (f.p + f.q * vec3(0, -sk.ankleH, -0.06f)); (void)dip; // it may turn about either
                sunk = std::min({sunk, sole.y, heel.y});
                const bool down = on ? p.mo.down >> i & 1 : std::min(sole.y, heel.y) < 0.012f; any |= down;
                if (down && downPrev[i] && hist > 1) { vec3 d = sole - solePrev[i], e = heel - heelPrev[i]; d.y = e.y = 0; slide.push_back(std::min(glm::length(d), glm::length(e)) / dt); }
                if (down && !downPrev[i]) strikes++;
                downPrev[i] = down; solePrev[i] = sole; heelPrev[i] = heel;
            }
            if (!any) air++;
            if (hist > 1) for (int j : {B_PELVIS, B_CHEST, B_HEAD, B_UARM_L, B_FARM_L, B_UARM_R, B_FARM_R, B_THIGH_L, B_SHIN_L, B_THIGH_R, B_SHIN_R}) { // change of angular velocity from one frame to the next
                auto turn = [](quat a, quat c) { quat d = c * glm::conjugate(a); if (d.w < 0) d = -d; return vec3(d.x, d.y, d.z) * 2.f; };
                snap.push_back(glm::length(turn(q1[j], b.b[j].q) - turn(q2[j], q1[j])) * 57.3f);
                if (trace && snap.back() > 14.f) printf("  %.2f s: bone %d by %.0f deg, take %d frame %.1f, %d jumps, down %d\n", n * dt, j, snap.back(), mv.take(), mv.frame(), mv.jumps, p.mo.down);
            }
            for (int j = 0; j < BONE_COUNT; j++) { q2[j] = q1[j]; q1[j] = b.b[j].q; }
            hist++; reach = std::max(reach, p.mo.reach);
        }
        auto pc = [](std::vector<float>& v, float k) { if (v.empty()) return 0.f; std::sort(v.begin(), v.end()); return v[(size_t)((v.size() - 1) * k)]; };
        float mean = 0; for (float s : slide) mean += s; mean /= std::max<size_t>(1, slide.size());
        printf("%-18s %6.2f %6.2f %6.2f | %6.2f %6.2f | %6.3f %5.2f %5d %5.2f %6.0f\n", r.name, mean, pc(slide, 0.95f), pc(slide, 1), pc(snap, 0.99f), pc(snap, 1), sunk, (float)air / n, mv.jumps, reach, strikes / (n * dt) * 60);
        if (on && (mean > 0.65f || pc(snap, 1) > 30.f || sunk < -0.05f)) bad++;
    }
    printf("%.1f us a step\n%s\n", spent / steps, bad ? "FAILED" : "ok");
    return bad ? 1 : 0;
}
