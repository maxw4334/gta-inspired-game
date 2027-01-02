#pragma once
// Trees, palms and grass. A few shapes of each, built once at three levels of detail and drawn as instances.
#include "render/mesh.h"

enum class PlantKind : uint8_t { Palm, Tree, Cypress, Street, Banana, Flame, Bush, Reed, Mangrove, Pine, COUNT };
struct Plant { vec3 pos; float height, yaw; PlantKind kind; uint8_t shape; vec3 tint; };

constexpr int PLANT_SHAPES = 3, PLANT_LODS = 3;
constexpr float PLANT_H = 8.f;  // the height the shapes are built at; instances are scaled
MeshBuilder buildPlant(PlantKind k, int shape, int lod);
MeshBuilder buildGrassPatch(int shape); // blades over a square of GRASS_CELL metres
constexpr float GRASS_CELL = 1.f;
constexpr int GRASS_SHAPES = 4;
