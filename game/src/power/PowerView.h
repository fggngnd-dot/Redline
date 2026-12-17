#pragma once
// What you see of the power grid: each substation's yard (built the first
// time you come near it), its lights while it has power, the gate shut or
// cut open, transformers whole or burnt out, fire, smoke and sparks.

#include <array>
#include <memory>
#include <redline/Mesh.h>
#include <redline/Renderer.h>
#include <vector>

namespace sandbox {
class Simulation;
}

namespace sandbox::power {

class PowerView {
public:
    PowerView();
    ~PowerView();
    void draw(const Simulation& sim, const glm::vec3& viewPos, float time, std::vector<redline::MeshInstance>& out);

private:
    struct YardMeshes {
        std::unique_ptr<redline::Mesh> base, lights, gateClosed, gateOpen;
    };
    std::vector<YardMeshes> m_yards;
    std::array<std::unique_ptr<redline::Mesh>, 3> m_transformer, m_burnt; // one per unit number
    std::unique_ptr<redline::Mesh> m_flame, m_flameCore, m_smoke, m_spark;
};

} // namespace sandbox::power
