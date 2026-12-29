#pragma once
// Motion capture under the procedural animation: the clips in data/anim/moves.bin, picked frame by frame (motion matching) for
// where a body is, where it is going and what its feet are doing, and joined so that nothing pops (inertialization).
#include "game/human.h"
#include <vector>

namespace mocap {
enum Joint : uint8_t { J_PELVIS, J_SPINE, J_CHEST, J_NECK, J_HEAD, J_CLAV_L, J_UARM_L, J_FARM_L, J_HAND_L, J_CLAV_R, J_UARM_R, J_FARM_R, J_HAND_R,
                       J_THIGH_L, J_SHIN_L, J_FOOT_L, J_TOE_L, J_THIGH_R, J_SHIN_R, J_FOOT_R, J_TOE_R };
enum Style : uint8_t { Street, LimpL, LimpR, Phone, Pockets, Rushed, Strut, STYLES };

bool load();        // once at start-up; without the file everybody moves as they did before it
bool loaded();
int frames();

struct Sample { quat q[MOCAP_JOINTS]; vec3 hip{0}; vec2 go{0}; float turn = 0; uint8_t down = 0; }; // go: m/s, turn: rad/s

// One body's place in the clips.
class Mover {
public:
    // After HumanPose::advance(): moves on by dt and fills in pose.mo. want: where it is trying to go, m/s in the body's frame.
    // k: how much of the capture shows (0 fades back to the procedural gait). hz: searches a second.
    void step(HumanPose& pose, vec2 want, float turnRate, Style style, float k, float dt, float hz = 10.f);
    void reset() { live = false; }
    float cost = 0;      // of the last pick
    int jumps = 0;       // since the start
    int take() const { return steady ? -2 : at < 0 ? -1 : takeNow; } // -2: in the even stride
    float frame() const { return at; }
private:
    void jump(int to, HumanPose& pose);
    void carryOver(const Sample& s, const Sample& next, float dt); // what the change leaves over, to be worked off
    void show(const Sample& s, HumanPose& pose, float speed, float wantRate, float wantReach, float dt);
    bool steady = false; float stride = 0, goes = 0; // going along evenly: how far through the stride (0..1), at what speed
    bool live = false; float at = -1; int takeNow = -1; float wait = 0, since = 0; Style was = Street;
    vec3 x[MOCAP_JOINTS]{}, v[MOCAP_JOINTS]{}, hx{0}, hv{0}; // what is still left of where the last clip had each joint, and how fast
    Sample last, before; bool history = false; float lastDt = 0;
    float rate = 1, reach = 1, side = 0;
};
}
