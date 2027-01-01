#pragma once
#include "render/mesh.h"
#include <vector>

struct VehicleDef;
enum class CarPart : uint8_t { MirrorL, MirrorR, PlateF, PlateR, Wing, SillL, SillR, ArchFL, ArchFR, ArchRL, ArchRR, COUNT }; // what can come off
struct CarMeshes {
    MeshBuilder paint, trim, glass;
    MeshBuilder cabin, fine;          // the cabin as seen from a distance, and up close
    MeshBuilder screen; int look = 0; vec2 wide{0}, dial{0}, strip{0}; // glass that shows the live picture (Game::drawCarScreens): which pages, and how large in it
    MeshBuilder steering, needle;     // the parts that move: centred on themselves
    vec3 dialAt[3]{}, dialX{0}, dialU{0}, dialN{0}; // speed and revs: middle of the dials; right, up and toward the driver
    // for crash damage: which vertices belong to what
    struct Tag { CarPart part; int mesh; uint32_t v0, v1; bool sided; };  // sided: the +x half is this part, the other half the next
    struct Pane { uint32_t v0, v1, i0, i1; vec3 center{0}, lo{0}, hi{0}; bool windscreen; };
    std::vector<Tag> tags;
    std::vector<Pane> panes;
    uint32_t lamp0 = 0, lamp1 = 0;    // range in trim
    vec3 capAt{0};                    // the fuel flap, on the left; there is one on each side
    vec3 lampAt[4]{};                 // front left, front right, rear left, rear right
    // The front doors: their triangles are the last ones of each mesh, left then right, so they can be drawn swung open.
    struct Door { vec3 hinge{0}; uint32_t first[4]{}, count[4]{}; int pane = -1; float z0 = 0, z1 = 0, handleY = 0; } door[2]; // paint, trim, cabin, fine
    vec3 spoilerAt{0}; float spoilerHalf = 0; uint32_t wingEnd = 0; // see VehicleDef
    float cabinF = 0, cabinR = 0;     // where the cabin starts and ends, body space z
};
enum class WheelStyle : uint8_t { Alloy, Sport, Muscle, Truck, Steel, Blade, COUNT };
// Full detail and a cheap version for the distance. seat: where the driver's hips are, in body space (left side, +x); seatDrop: their height above the floor.
void buildCar(const VehicleDef& d, CarMeshes& near_, CarMeshes& far_, vec3& seat, float& seatDrop, vec3& lightBar, vec3& eye);
void buildWheel(MeshBuilder& mb, WheelStyle style, bool lowDetail, int wall = 1);
