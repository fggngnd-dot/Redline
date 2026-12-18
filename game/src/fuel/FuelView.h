#pragma once
// Draws the gas stations (forecourt, kiosk, canopy, pumps, the propane cage
// and bulk tank) and everything that happens to them: pool fires on the
// concrete, relief-valve jets, fireballs, cylinders and pieces of tank flying,
// burnt-out pumps, the canopy fallen in, black smoke and the glow.

#include "fuel/FuelSystem.h"

#include <memory>
#include <redline/Mesh.h>
#include <redline/Renderer.h>
#include <vector>

namespace sandbox {
class Simulation;
}

namespace sandbox::fuel {

class FuelView {
public:
    FuelView();
    ~FuelView();
    void draw(const Simulation& sim, const glm::vec3& viewPos, float time, std::vector<redline::MeshInstance>& out,
              std::vector<redline::LocalLight>* lights);
    void clear() { m_sites.clear(); }

    static constexpr size_t kMaxLights = 6;

private:
    struct SiteMeshes {
        std::unique_ptr<redline::Mesh> base, slab, lights, canopy, canopyBurnt;
        std::unique_ptr<redline::Mesh> pump, pumpBurnt;
    };
    std::vector<SiteMeshes> m_sites;
    std::unique_ptr<redline::Mesh> m_cylinder, m_fragment;
    std::unique_ptr<redline::Mesh> m_flame, m_flameCore, m_smoke, m_smokeGrey, m_fireball, m_fireballCore, m_vapour;
};

} // namespace sandbox::fuel
