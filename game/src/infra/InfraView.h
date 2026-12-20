#pragma once
// Draws the moving parts of Shy Town's bascule bridges (BridgeSystem): the
// two leaves with their steel-grate roadway, plate girders, floor beams,
// railings and counterweight tails; the gate arms with their flashing red
// lamps; and the traffic signal heads at each end. The fixed parts (approach
// decks, heel piers, the tender's house) are in the static world meshes
// (GroundMeshes bascule()).

#include "infra/Bridges.h"

#include <memory>
#include <redline/Mesh.h>
#include <redline/Renderer.h>
#include <unordered_map>
#include <vector>

namespace sandbox::infra {

class InfraView {
public:
    InfraView();
    ~InfraView();

    // time: seconds (the lamps flash with it).
    void draw(const BridgeSystem& bridges, const glm::vec3& viewPos, float time, std::vector<redline::MeshInstance>& out);

    // Drawing ranges (metres from the viewer, flat).
    static constexpr float kDetailRange = 450.0f;
    static constexpr float kFarRange = 3500.0f;
    static constexpr float kGateRange = 300.0f;

private:
    struct LeafMeshes {
        std::unique_ptr<redline::Mesh> near, far;
    };
    const LeafMeshes& leafFor(float length, float halfWidth);

    std::unordered_map<int, LeafMeshes> m_leaves; // by length and width in decimetres
    std::unique_ptr<redline::Mesh> m_gateArm, m_gatePost, m_signalHead, m_lampRed, m_lampYellow, m_lampGreen, m_armLampOn;
};

} // namespace sandbox::infra
