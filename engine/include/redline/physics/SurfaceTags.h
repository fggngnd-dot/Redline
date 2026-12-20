#pragma once
// What the static world's collision triangles are made of, so a bullet can
// tell brick from drywall. Each triangle of a collision mesh carries a small
// tag (0..kSurfaceTags-1): the render Material of the triangle it came from
// (redline::Material, Mesh.h). Tag 0 = unknown / plain.
//
// Jolt stores a material per triangle as an index into the mesh's material
// list, so every mesh shape that wants tags gets the same shared list here.

#include <Jolt/Jolt.h>
#include <Jolt/Physics/Collision/PhysicsMaterial.h>

#include <cstdint>

namespace redline::physics {

constexpr uint32_t kSurfaceTags = 32;

// The shared list: entry i is a material whose tag is i.
const JPH::PhysicsMaterialList& surfaceMaterials();
// The tag of a material from that list (0 for any other material, or none).
uint8_t surfaceTagOf(const JPH::PhysicsMaterial* material);

} // namespace redline::physics
