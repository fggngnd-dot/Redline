#pragma once
// Loose objects you can knock around: crates, barrels, traffic cones...
// propShape() is for the physics (simulation), propMesh() for drawing.

#include <redline/Mesh.h>
#include <redline/physics/PhysicsWorld.h>

namespace sandbox {

enum class PropKind { Crate, Barrel, TrafficCone, Basketball, TrashCan, CardboardBox, Count };

struct PropInfo {
    const char* name;
    float mass;        // kg
    float friction;
    float restitution; // bounciness
    float height;      // metres, for placing it on the ground
};

const PropInfo& propInfo(PropKind kind);
// Shared collision shape (centred on the prop's middle).
const JPH::Shape* propShape(PropKind kind);
// Geometry around the same centre, real-world size.
redline::MeshData propMesh(PropKind kind);

} // namespace sandbox
