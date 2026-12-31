#pragma once
#include <array>
// How often each district builds from the kit instead of its plain blocks, and which shapes it favors. GPT's to tune (district
// weighting); the shapes are those of kit.inl, in this order. A lot keeps its shape as long as these numbers stay.
namespace kit_weights {
//                                Setback Podium Twins Chamfer Curve Terrace Court Ell Deco Slab Round Loft Strip
struct Row { float share; std::array<float, 13> w; };
inline constexpr Row DOWNTOWN    {0.60f, {5, 4, 2, 4, 0, 0, 0, 1, 0, 1, 3, 0, 0}};
inline constexpr Row MIDTOWN     {0.60f, {3, 2, 1, 1, 0, 1, 2, 3, 2, 3, 1, 3, 1}};
inline constexpr Row MERIDIAN    {0.60f, {2, 4, 3, 4, 2, 0, 0, 1, 0, 2, 3, 0, 0}};
inline constexpr Row BEACH       {0.65f, {1, 1, 1, 0, 4, 4, 3, 1, 3, 2, 1, 0, 0}}; // blocks behind the front
inline constexpr Row OCEAN_DRIVE {0.60f, {0, 0, 0, 0, 3, 3, 2, 0, 6, 0, 0, 0, 0}};
inline constexpr Row BRAVA       {0.55f, {0, 0, 0, 0, 1, 3, 3, 2, 3, 1, 0, 0, 1}};
inline constexpr Row SUBURB      {0.70f, {0, 0, 0, 0, 0, 1, 3, 1, 2, 0, 0, 0, 4}}; // of the few lots that are not houses
inline constexpr Row INDUSTRY    {0.40f, {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 0}}; // of the warehouses
inline constexpr float YARDS_BUILT_ON = 0.55f; // of the container yards inland; those of the port stay
template <class R> int choose(const Row& r, R& q) { float all = 0; for (float x : r.w) all += x; float t = q.f() * all; for (int i = 0; i < 13; i++) if ((t -= r.w[i]) < 0) return i; return 0; }
}
