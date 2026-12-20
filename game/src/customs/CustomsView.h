#pragma once
// Draws Redline Customs (shops S3): each garage's shell and its lights (power
// on), the roll-up door curtains at their height, the lift arms under the
// car, and the shop's HUD (the prompt at the door, the menu, the job's bar).

#include "customs/Customs.h"

#include <glm/vec2.hpp>
#include <memory>
#include <redline/Mesh.h>
#include <redline/Overlay.h>
#include <redline/Renderer.h>
#include <vector>

namespace sandbox {
class Simulation;
}

namespace sandbox::customs {

class CustomsView {
public:
    CustomsView();
    ~CustomsView();
    void draw(const Simulation& sim, const RedlineCustoms& shop, const glm::vec3& viewPos, std::vector<redline::MeshInstance>& out,
              std::vector<redline::LocalLight>* lights);
    // The shops near `viewPos` with their lights on (Renderer::indoorVolumes, world boxes).
    void litRooms(const Simulation& sim, const RedlineCustoms& shop, const glm::vec3& viewPos, float reach,
                  std::vector<redline::IndoorVolume>& out, size_t max) const;
    void loadHud();
    void drawHud(const RedlineCustoms& shop, const PlaceSystem& places, redline::Renderer& renderer, glm::ivec2 size, bool hidden);
    void clear() { m_sites.clear(); }

private:
    struct SiteMeshes {
        std::unique_ptr<redline::Mesh> shell, lights;
    };
    std::vector<SiteMeshes> m_sites;
    std::unique_ptr<redline::Mesh> m_curtain, m_arms;
    redline::OverlayCanvas m_hud;
    bool m_ready = false;
};

} // namespace sandbox::customs
