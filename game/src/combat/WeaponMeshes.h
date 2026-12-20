#pragma once
// The weapons' 3D models, built in code at real-world size (a pistol is
// 19 cm long, the rifle 88 cm), plus the little things a fight leaves
// behind: muzzle flashes, spent cases, bullet holes.
//
// Every weapon model: origin at the grip (where the palm closes), +Z out
// of the muzzle, +Y up, +X to the holder's left.

#include "Attachments.h"
#include "GunRoster.h"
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
    // Where attachments go (Attachments.h): the top of the receiver or slide, under the
    // fore-end or dust cover, and its left side. Found from the mesh (findMounts).
    glm::vec3 topRail{0.0f}, underRail{0.0f}, sideRail{0.0f};
};
// Works out the mount points from the model's own shape.
void findMounts(WeaponModel& m);
// An attachment's model (assets/models/guns/att_*.glb), built at its mount point;
// empty when it has none (the extended magazine is drawn as the gun's own).
redline::MeshData buildAttachmentMesh(Attachment a);
// How far a muzzle attachment moves the muzzle forward (m).
float muzzleExtension(Attachment a);

// Fists have no model (an empty mesh). Guns come from Blender (assets/models/guns,
// tools/blender/make_guns.py) when the file is there, else from code.
WeaponModel buildWeaponModel(WeaponId id);
// A roster gun (GunRoster.h): its own Blender model when it's been made, else its slot's,
// with the muzzle moved to the model's length.
WeaponModel buildWeaponModel(GunModel m);
WeaponModel buildCodeModel(WeaponId id);
// The Blender model's file name (without .glb), or null.
const char* blenderGunFile(WeaponId id);
// REDLINE_CODE_GUNS=1: the old code-built guns (comparison shots).
bool gunModelsOff();

// Spent cases (GunEffects.h picks which and how big): brass pistol and rifle cases,
// a plastic shotshell hull, lacquered steel (the cheap 7.62x39), nickel, a stun gun's ID confetti.
enum class CaseKind { Pistol, Rifle, Shell, SteelRifle, Nickel, Confetti, Count };
// The length (m) the mesh is built at: scale it to the case's own.
float caseMeshLength(CaseKind kind);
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
