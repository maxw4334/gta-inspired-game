#pragma once
// How fast people go about things. The owner wants the world deliberate: weight before speed, a moment before a reaction,
// nothing that starts or stops within a frame. Change it here and everybody follows. Metres, seconds, radians.
#include <algorithm>
#include <cmath>

namespace pace {
// the player on foot
constexpr float WALK = 1.6f, JOG = 3.2f, SPRINT = 5.5f, HURT = 3.1f, STRAFE = 1.7f;
constexpr float OFF = 6.5f, ROUND = 9.f, STOP_SLOW = 3.8f, STOP_FAST = 6.8f; // m/s2: setting off, changing direction, pulling up
constexpr float TURN_SLOW = 8.5f, TURN_FAST = 5.f, FACE = 5.8f;              // rad/s: on the move, and round to where a gun points
// stick (0..1) to speed and back again
inline float speedFor(float stick) { return stick < 0.5f ? stick * 2.f * WALK : WALK + (JOG - WALK) * (stick - 0.5f) * 2.f; }
inline float stickFor(float speed) { return speed < WALK ? speed / (2.f * WALK) : 0.5f + (speed - WALK) / (2.f * (JOG - WALK)); }
// officers, crews and everyone else
constexpr float COP_RUN = 3.8f, COP_WALK = 1.3f, COP_PRESS = 2.3f, COP_SPRINT = 5.1f, COP_OFF = 3.8f, COP_STOP = 7.f, COP_TURN = 5.f, DIVE = 7.4f;
constexpr float FLEE_LOW = 3.6f, FLEE_HIGH = 4.8f, FLEE_OFF = 3.6f, BODY_TURN = 6.f;
// getting in and out of cars (1 is the old, hurried time)
constexpr float SEAT = 1.35f, SEAT_HURRY = 1.05f, SEAT_COP = 1.10f, TO_DOOR = 3.3f;
constexpr float STAR_GAP = 7.f, UNIT_GAP = 6.f; // between one more star and the next, one patrol car and the next

// Eases from rest and into rest, without passing the goal: x after dt, v its speed. w: about 4 / the time it takes.
inline void ease(float& x, float& v, float goal, float w, float dt) {
    const float e = std::exp(-w * dt), d = x - goal, t = (v + w * d) * dt;
    v = (v - w * t) * e; x = goal + (d + t) * e;
}
}
