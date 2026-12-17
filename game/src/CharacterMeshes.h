#pragma once
// The look of a person: one smooth mesh per body part, at real-world size,
// built around each bone's joint so it can be moved with the skeleton (and
// the ragdoll). Placeholder art until characters come from model files.

#include <redline/Mesh.h>
#include <redline/physics/Humanoid.h>

#include <array>
#include <glm/vec3.hpp>

namespace sandbox {

struct CharacterLook {
    glm::vec3 skin{0.80f, 0.60f, 0.47f};
    glm::vec3 hair{0.13f, 0.09f, 0.06f};
    glm::vec3 shirt{0.86f, 0.86f, 0.83f};  // white tee
    glm::vec3 jacket{0.12f, 0.13f, 0.15f}; // dark bomber jacket
    glm::vec3 pants{0.17f, 0.23f, 0.36f};  // jeans
    glm::vec3 shoes{0.92f, 0.92f, 0.90f};  // white trainers
    glm::vec3 soles{0.20f, 0.20f, 0.21f};
};

std::array<redline::MeshData, redline::physics::BoneCount> buildCharacterMeshes(const redline::physics::HumanoidRig& rig,
                                                                                const CharacterLook& look);

} // namespace sandbox
