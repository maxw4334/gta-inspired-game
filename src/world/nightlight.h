#pragma once
#include "world/worldgen.h"

constexpr int NIGHT_N = 2048;        // 2 m to a dot over the whole map
constexpr float NIGHT_MAX = 3.f;     // brightest value it can hold (nightLight() in common.glsl)
std::vector<uint32_t> bakeNightLight(const WorldData& w); // needs the chunks' meshes: call before they are freed
void lightPlaced(std::vector<uint32_t>& rgba, const WorldData& w); // and what the things put down by hand add to it
