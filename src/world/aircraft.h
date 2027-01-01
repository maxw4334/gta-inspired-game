#pragma once
#include "render/mesh.h"

// Small aircraft. The nose points along +z, y = 0 is the ground under the wheels (or the water line under the floats).
namespace aircraft {
enum Kind { Prop, Twin, Sea, Jet, Airliner, KINDS };
struct Spec { const char* name; float length, span, height; float rotate, cruise; int props; vec3 prop[2]; float propR; };
const Spec& spec(int kind);
void build(int kind, MeshBuilder& m, vec3 paint, vec3 trim, bool gear = true);
void buildProp(int kind, MeshBuilder& m, bool turning); // about its own hub; turning: smeared into arcs
}
