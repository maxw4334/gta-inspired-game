#pragma once
#include "game/vehicle.h"

struct CarMeshes { MeshBuilder paint, trim, glass; };
enum class WheelStyle : uint8_t { Alloy, Sport, Muscle, Truck, Steel, COUNT };
// Full detail and a cheap version for the distance. seat: where the driver's hips are, in body space (left side, +x); seatDrop: their height above the floor.
void buildCar(const VehicleDef& d, CarMeshes& near_, CarMeshes& far_, vec3& seat, float& seatDrop, vec3& lightBar);
void buildWheel(MeshBuilder& mb, WheelStyle style, bool lowDetail);
