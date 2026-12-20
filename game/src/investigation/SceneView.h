#pragma once
// Drawing crime scenes (living city L6, investigation/Cases.h CrimeScene): the yellow
// "POLICE LINE DO NOT CROSS" tape strung round the scene at waist height between posts
// (sagging between them and fluttering in the wind), and numbered yellow evidence tents
// on the ground where the casings fell and where someone lay.
#include <redline/Mesh.h>
#include <redline/Renderer.h>

#include <memory>
#include <vector>

namespace sandbox {
class Simulation;
}

namespace sandbox::investigation {

class SceneView {
public:
    SceneView();
    ~SceneView();
    void draw(const Simulation& sim, const glm::vec3& viewPos, float time, std::vector<redline::MeshInstance>& out);
    float drawDistance = 160.0f;

private:
    std::unique_ptr<redline::Mesh> m_tape;      // a unit length of tape along +Z
    std::unique_ptr<redline::Mesh> m_post;      // a stake the tape's tied to
    std::unique_ptr<redline::Mesh> m_tents[9];  // evidence tents numbered 1..9
};

} // namespace sandbox::investigation
