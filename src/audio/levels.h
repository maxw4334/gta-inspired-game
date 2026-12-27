#pragma once
#include <algorithm>

struct AudioLevels {
    int sfx = 100, music = 85, cars = 85;
    int& slider(int i) { return i == 0 ? sfx : i == 1 ? music : cars; }
    void set(int i, int value) { slider(i) = std::clamp(value, 0, 100); }
    static float gain(int value) { return std::clamp(value, 0, 100) * 0.01f; }
};
