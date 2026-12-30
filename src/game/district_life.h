#pragma once
#include <algorithm>

namespace district_life {
enum class Area { Other, Core, Suburb, Marsh, Island };
// Glades homes reuse Residential for their sidewalks. Match the bounds of
// glades_homes.inl before falling back to the district painted on the terrain.
template<class D>
Area area(D d, float x, float z) {
    if (x >= -1214 && x <= -946 && z >= -552 && z <= -274) return Area::Marsh;
    if (d == D::Downtown) return Area::Core;
    if (d == D::Residential) return Area::Suburb;
    if (d == D::Glades) return Area::Marsh;
    if (d == D::Brava) return Area::Island;
    return Area::Other;
}
struct Profile {
    float traffic = 1, foot = 1, phone = .14f, pairs = .26f, jog = 0;
    float calm = .46f, timid = .20f, angry = .18f, cruise = 1;
    float patrol = .45f, beat = .09f, dispatch = 1, calls = 1;
};
inline Profile at(Area a, float h) {
    const bool day = h >= 7 && h < 19;
    const bool rush = (h >= 7 && h < 10) || (h >= 16 && h < 19);
    const bool outside = (h >= 6 && h < 10) || (h >= 16 && h < 20);
    const bool clubs = h >= 20 || h < 3;
    switch(a) {
    case Area::Core:
        return {rush ? 1.f : day ? .91f : .7f, day ? 1.f : .66f, day ? .36f : .17f,
            day ? .16f : .3f, .01f, .34f,.11f,.29f,1.f, .62f,.12f,.9f,1.f};
    case Area::Suburb:
        return {rush ? .86f : day ? .68f : .42f, outside ? .62f : day ? .36f : .16f,
            .09f,.31f,outside ? .25f : day ? .06f : 0.f, .58f,.34f,.05f,.93f, .36f,.06f,1.15f,1.f};
    case Area::Marsh:
        return {day ? .54f : .36f, outside ? .34f : day ? .26f : .13f,
            .05f,.43f,0.f, .62f,.16f,.16f,.9f, .17f,.024f,1.7f,.56f};
    case Area::Island:
        return {clubs ? 1.f : day ? .76f : .49f, clubs ? .95f : day ? .6f : .32f,
            .12f,clubs ? .54f : .36f,.03f, .52f,.16f,.18f,.96f, .43f,.08f,1.f,1.f};
    default: return {};
    }
}
// nullptr keeps the ordinary civilian catalogue in the rotation.
inline const char* model(Area a, unsigned roll) {
    constexpr const char* pool[][12] = {
        {nullptr,nullptr,nullptr,nullptr,nullptr,nullptr,nullptr,nullptr,nullptr,nullptr,nullptr,nullptr},
        {"taxi","taxi","exec","lift","sedan","regal","grand","quat","ix",nullptr,nullptr,nullptr},
        {"pickup","ridge","pickup","hybrid","three","long","boxer","minivan","sweep","tower",nullptr,nullptr}, // a truck in every third drive
        {"pickup","ridge","pickup","dune","ridge","barge","tower","muscle","van","boxer","pickup",nullptr},
        {"classic","coupe","sports","boxy","slope","pony","mid","rover","rally",nullptr,nullptr,nullptr}
    };
    return pool[static_cast<unsigned>(a)][roll%12];
}
inline float nightlife(float h) { return std::clamp(std::max(h-19.f,4.f-h),0.f,1.f); }
}
