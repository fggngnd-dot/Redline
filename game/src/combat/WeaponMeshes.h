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
    // Bows: where the string leaves the cams, and where it sits at rest.
    glm::vec3 stringTop{0.0f}, stringBottom{0.0f}, stringRest{0.0f};
};

// Fists have no model (an empty mesh).
WeaponModel buildWeaponModel(WeaponId id);
// A point on the weapon's sight line, weapon space: just over the top of its centre line, the highest point along
// it between the grip and the muzzle (the rear sight, the carry rail, the launcher's tube). Made once per weapon.
glm::vec3 sightLine(WeaponId id);

enum class CaseKind { Pistol, Rifle, Shell };
redline::MeshData buildCasingMesh(CaseKind kind);
CaseKind casingFor(WeaponId id);

// An arrow 76 cm long: its origin at the broadhead's tip, the shaft back along -Z.
redline::MeshData buildArrowMesh();
constexpr float kArrowLength = 0.76f;

// The RPG's rocket (warhead, motor, fins): origin at the warhead's base, +Z its nose.
redline::MeshData buildRocketMesh();

// A star of crossed glowing petals around +Z (its origin at the muzzle).
redline::MeshData buildMuzzleFlashMesh(bool big);

} // namespace sandbox::combat
