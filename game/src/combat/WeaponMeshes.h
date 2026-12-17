#pragma once
// The weapons' 3D models, built in code at real-world size (a pistol is
// 19 cm long, the rifle 88 cm), plus the little things a fight leaves
// behind: muzzle flashes, spent cases, bullet holes.
//
// Every weapon model: origin at the grip (where the palm closes), +Z out
// of the muzzle, +Y up, +X to the holder's left.

#include "Weapons.h"

#include <redline/Mesh.h>

#include <glm/vec3.hpp>

namespace sandbox::combat {

struct WeaponModel {
    redline::MeshData mesh;
    glm::vec3 muzzle{0.0f};   // where the bullet leaves (and the flash is)
    glm::vec3 ejection{0.0f}; // where spent cases fly out
};

// Fists have no model (an empty mesh).
WeaponModel buildWeaponModel(WeaponId id);

enum class CaseKind { Pistol, Rifle, Shell };
redline::MeshData buildCasingMesh(CaseKind kind);
CaseKind casingFor(WeaponId id);

// A star of crossed glowing petals around +Z (its origin at the muzzle).
redline::MeshData buildMuzzleFlashMesh(bool big);

} // namespace sandbox::combat
