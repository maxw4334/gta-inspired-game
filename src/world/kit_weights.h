#pragma once
#include <array>
// How often each district builds from the kit instead of its plain blocks, and which shapes it favors. GPT's to tune (districts.json says
// what kind of thing a lot gets, this says in which shape); the shapes are those of kit.inl, in this order. A lot keeps its shape as long as these numbers stay.
namespace kit_weights {
//                                Setback Podium Twins Chamfer Curve Terrace Court Ell Deco Slab Round Loft Strip Vault Tanks
struct Row { float share; std::array<float, 15> w; };
inline constexpr Row DOWNTOWN    {0.60f, {5, 4, 2, 4, 0, 0, 0, 1, 0, 1, 3, 0, 0}};
inline constexpr Row MIDTOWN     {0.60f, {3, 2, 1, 1, 0, 1, 2, 3, 2, 3, 1, 3, 1}};
inline constexpr Row MERIDIAN    {0.60f, {2, 4, 3, 4, 2, 0, 0, 1, 0, 2, 3, 0, 0}};
inline constexpr Row BEACH       {0.65f, {1, 1, 1, 0, 4, 4, 3, 1, 3, 2, 1, 0, 0}}; // blocks behind the front
inline constexpr Row OCEAN_DRIVE {0.60f, {0, 0, 0, 0, 3, 3, 2, 0, 6, 0, 0, 0, 0}};
inline constexpr Row BRAVA       {0.55f, {0, 0, 0, 0, 1, 3, 3, 2, 3, 1, 0, 0, 1}};
inline constexpr Row SUBURB      {0.70f, {0, 0, 0, 0, 0, 1, 3, 1, 2, 0, 0, 0, 4}}; // of the few lots that are not houses
inline constexpr Row INDUSTRY    {0.65f, {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 2, 0, 4, 1}}; // of the warehouses
inline constexpr Row TERMINAL    {0.55f, {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 0, 4, 0}}; // the shed behind a loading yard
inline constexpr Row PROMENADE   {0.75f, {0, 0, 0, 0, 1, 2, 0, 2, 4, 0, 0, 0, 2}}; // the next three follow the kinds in districts.json
inline constexpr Row GARDEN      {0.75f, {0, 0, 0, 0, 0, 1, 5, 1, 1, 1, 0, 0, 2}};
inline constexpr Row BEACH_GARDEN{0.75f, {0, 0, 0, 0, 1, 3, 4, 0, 1, 1, 0, 0, 0}};
inline constexpr float TALL_RESORTS = 0.18f;
template <class R> int choose(const Row& r, R& q) { float all = 0; for (float x : r.w) all += x; float t = q.f() * all; for (int i = 0; i < 15; i++) if ((t -= r.w[i]) < 0) return i; return 0; }
}
