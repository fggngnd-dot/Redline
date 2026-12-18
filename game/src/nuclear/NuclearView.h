#pragma once
// Draws what changes at Kaskaw Point (the rest of the plant is baked into the
// city, nuclear/Plant.h): Unit 0's building, whole or blown out; the steam
// plumes off the two cooling towers (gone a few minutes after the units trip
// when the grid drops them); the hydrogen explosion's grey-white cloud;
// steam and smoke out of the wrecked building while the core is uncovered;
// and the red aircraft-warning lights on the towers and the vent stack.

#include <memory>
#include <redline/Mesh.h>
#include <redline/Renderer.h>
#include <vector>

namespace sandbox {
class Simulation;
}

namespace sandbox::nuclear {

class NuclearView {
public:
    NuclearView();
    ~NuclearView();
    void draw(const Simulation& sim, const glm::vec3& viewPos, float time, float dt, std::vector<redline::MeshInstance>& out,
              std::vector<redline::LocalLight>* lights);
    // A new world or a loaded save: take the towers' state afresh.
    void clear();

private:
    std::unique_ptr<redline::Mesh> m_unit0[2];
    std::unique_ptr<redline::Mesh> m_steam, m_smokeGrey, m_flash, m_beacon;
    float m_towers = 1.0f;     // how much the cooling towers steam (0..1)
};

} // namespace sandbox::nuclear
