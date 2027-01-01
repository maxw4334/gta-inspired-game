#pragma once
#include "render/mesh.h"
// The guns of data/weapons.json, by save ID (weapons.h), and what can be fitted to them. +z along the barrel, +y up, the origin where the
// right hand holds it. The left hand is where the pose puts it (WeaponDef::proxy), so every long gun has something to hold there.
struct GunFit { vec3 muzzle{0}, sight{0}, mag{0}; float bore = 0.01f; }; // the end of the barrel, the top of the receiver, the foot of the magazine
GunFit gunFit(int id);
void buildGun(int id, MeshBuilder& m);
void buildGunPart(int id, unsigned bit, MeshBuilder& m); // armory::Suppressor, Extended or Optic, where it sits on this one
void buildShell(int id, MeshBuilder& m);                 // what it throws: a grenade, a bottle, a 40 mm round, a rocket. The nose along +z
