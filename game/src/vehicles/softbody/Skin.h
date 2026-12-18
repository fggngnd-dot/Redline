#pragma once
// Bending a car's mesh (and its collision hull) to follow its crash lattice.
//
// Every vertex is tied to the four nearest nodes of its own part (or of the
// shell), with weights that fade to zero just before the next-nearest node
// would take over, so the surface stays seamless. Each node carries its local
// deformation (a 3x3 gradient worked out from its beams), so a vertex follows
// the bend and twist around the node, not just its movement, and its normal
// turns with the metal.

#include "NodeBeam.h"

#include <array>
#include <cstdint>
#include <glm/gtc/quaternion.hpp>
#include <vector>

namespace sandbox::softbody {

enum class PartState : uint8_t { Shut, Loose, Gone };

struct WheelDamage {
    glm::vec3 offset{0.0f};                  // the wheel's centre moved (car frame)
    glm::quat tilt{1.0f, 0.0f, 0.0f, 0.0f};  // toe and camber
    bool off = false;
};

// What the rest of the game sees of one car's damage (a copy, made after each
// crash job, so drawing can read it while the next job runs).
struct DamageSnapshot {
    std::vector<glm::vec3> pos;      // node positions (car frame)
    std::vector<glm::mat3> grad;     // node deformation (rest -> now), for bending the mesh
    std::vector<float> crumple;      // 0..1 how folded the metal around each node is
    std::vector<glm::mat3> partRot;  // each part's swing (car frame)
    std::vector<glm::vec3> partPos;
    std::vector<PartState> parts;
    std::array<WheelDamage, 4> wheels{};
    uint32_t shapeVersion = 0;       // bumps when the body's shape changed enough to re-bend the mesh
    uint32_t swingVersion = 0;       // bumps when a loose part moved
};

struct SkinWeights {
    std::array<uint16_t, 4> node{};
    std::array<float, 4> weight{};
};

// Ties a point to the nearest of `candidates` (node indices into `nodes`, by their rest positions).
SkinWeights bindPoint(const std::vector<Node>& nodes, const std::vector<uint16_t>& candidates, const glm::vec3& p);

// Where a rest point is now, and how it's turned (for normals). `rest` = the lattice as built.
inline glm::vec3 deformPoint(const SkinWeights& s, const std::vector<Node>& rest, const DamageSnapshot& now,
                             const glm::vec3& p, glm::mat3* gradient = nullptr)
{
    glm::vec3 out(0.0f);
    glm::mat3 g(0.0f);
    for (int i = 0; i < 4; ++i) {
        const float w = s.weight[size_t(i)];
        if (w <= 0.0f)
            continue;
        const uint16_t n = s.node[size_t(i)];
        const glm::mat3& f = now.grad[n];
        out += w * (now.pos[n] + f * (p - rest[n].rest));
        g += w * f;
    }
    if (gradient)
        *gradient = g;
    return out;
}

} // namespace sandbox::softbody
