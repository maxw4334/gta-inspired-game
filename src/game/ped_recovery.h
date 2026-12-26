#pragma once
#include <cmath>

namespace ped_recovery {
inline bool needsBody(bool hasBody, bool rising, bool dead, float downTime) {
    return !hasBody && (!rising || dead || downTime <= 0.f);
}
inline bool sameLevel(float feet, float otherFeet) {
    return std::abs(feet - otherFeet) < 1.2f;
}
// Exact displacement per unit initial speed for velocity decaying as exp(-3t).
inline float travel(float decay) { return (1.f - decay) / 3.f; }
}
