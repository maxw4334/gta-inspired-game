#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace street {
enum class Intent { None, Flee, Clinging, Fight, Surrender };
struct Jack {
    uint32_t driver = 0, car = 0;
    Intent intent = Intent::None;
    int side = 0;
    float elapsed = 0, drag = 0, roll = 0;
};
inline Intent reaction(float roll, bool armed, bool accelerated) {
    if (armed) return Intent::Surrender;
    if (roll < .15f) return Intent::Fight;
    if (roll < (accelerated ? .50f : .42f)) return Intent::Clinging;
    return Intent::Flee;
}
// Occupied interval in exit-lane coordinates. Include crosswise vehicles
// whose tails still obstruct the lane, including parked and disabled cars.
inline bool blocksExit(float along, float across, float projectedLength,
                       float projectedWidth, float myLength, float myWidth) {
    return std::fabs(across) < projectedWidth + myWidth + .18f &&
           along + projectedLength > -.25f && along - projectedLength < myLength + 1.8f;
}
inline bool clearToPass(float ahead, float lateral, float length, float width, float speed) {
    if (std::fabs(lateral) > width + .45f) return true;
    return ahead < -length - 3.f - std::max(0.f,speed)*2.f ||
           ahead > length + 15.f + std::max(0.f,-speed)*3.5f;
}
inline bool yields(bool room, bool otherRoom, uint32_t id, uint32_t other) {
    return room && (!otherRoom || id > other);
}
}
