#pragma once
// The crash structure of one car model: a node-and-beam lattice built from
// the model's own shape (CarModels.h: CarShape), at true size.
//
//   - The body shell: a ring of six nodes (sill, belt and roof or hood line,
//     left and right) every ~40 cm from tail to nose, tied together
//     lengthwise, around each ring and across each face. The front and rear
//     are crumple zones (rails that fold progressively, softest at the
//     bumper); the cabin is a much stronger safety cell; the pillars and roof
//     rails give way in a rollover.
//   - The engine (two heavy nodes on breakable mounts behind the radiator)
//     and the fuel tank (ahead of the rear axle).
//   - Each wheel: a hub and a knuckle on breakable suspension mounts. Bend
//     them and the wheel is knocked out of line (toe and camber), tear them
//     and the wheel comes off.
//   - Opening and loose panels: hood, trunk lid, every door and both bumpers,
//     each a small lattice of its own on hinge pins, latches and a check
//     strap. A latch that pops lets the panel swing; a hinge that tears lets
//     it fall off.

#include "../../CarModels.h"
#include "NodeBeam.h"
#include "Skin.h"

#include <array>
#include <string>
#include <vector>

namespace sandbox::softbody {

enum class PartKind : uint8_t { Hood, Trunk, DoorFrontLeft, DoorFrontRight, DoorRearLeft, DoorRearRight, BumperFront, BumperRear };
const char* partName(PartKind kind);

struct PartDef {
    PartKind kind = PartKind::Hood;
    std::vector<uint16_t> nodes;
    std::vector<size_t> hinges, latches, supports; // beam indices
    int strap = -1;                                // the check strap (Limit beam), -1 = none
    std::vector<size_t> stops;                     // Lattice::stops indices (switched on when it swings free)
    float mass = 0.0f;
    glm::vec3 halfExtents{0.1f};                   // of its nodes' box (for the piece that falls off)
    float aeroArea = 0.0f;                         // m²: how much air catches it when open
    int side = 0;                                  // doors: +1 left, -1 right
    float zMin = 0.0f, zMax = 0.0f;                // where its panel is (for sorting the mesh into parts)
};

struct WheelDef {
    uint16_t hub = 0;      // the wheel's centre
    uint16_t knuckle = 0;  // inboard end of the axle
    std::vector<size_t> mounts; // beams holding hub and knuckle to the body
    glm::vec3 axle{1.0f, 0.0f, 0.0f}; // rest direction knuckle -> hub
};

struct CarStructure {
    Lattice lattice;                 // as built (copied into every car that gets damaged)
    std::vector<PartDef> parts;
    std::array<WheelDef, 4> wheels{}; // front left, front right, rear left, rear right
    uint16_t engineFront = 0, engineBack = 0, tank = 0;
    std::vector<size_t> engineMounts, tankBeams;
    std::vector<uint16_t> radiator;  // the nose ring in front of the engine
    float radiatorGap = 0.5f;        // rest distance radiator -> engine (m)
    std::vector<uint16_t> cabin;     // the safety cell's ring nodes (how far they move in = cabin intrusion)
    std::vector<uint16_t> core;      // cabin floor nodes: they define "the car" when lining the lattice up with the rigid body
    std::vector<uint16_t> skinBody;  // body nodes the body's mesh follows
    std::vector<std::vector<uint16_t>> neighbours; // per node: nodes it has beams to (same part / body)
    float zNose = 2.4f, zTail = -2.4f;
    float bodyMass = 0.0f;
    int ringCount = 0;               // stations
    std::vector<glm::vec3> hull;     // the model's collision hull points (car frame)
    std::vector<SkinWeights> hullSkin;
    std::string model;

    // Which part a triangle of the body or glass mesh belongs to (-1 = the body shell).
    int partOf(const CarShape& shape, const glm::vec3& centroid, const glm::vec3& normal, bool glass) const;
};

// Builds the structure for a model. Pure function of the model data.
CarStructure buildCarStructure(const CarDesign& design, const CarModelData& model);

} // namespace sandbox::softbody
