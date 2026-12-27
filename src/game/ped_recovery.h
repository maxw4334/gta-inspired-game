#pragma once
#include <cmath>

namespace ped_recovery {
inline bool needsBody(bool hasBody, bool rising, bool dead, float downTime) {
    return !hasBody && (!rising || dead || downTime <= 0.f);
}
inline bool sameLevel(float feet, float otherFeet) {
    return std::abs(feet - otherFeet) < 1.2f;
}
}
