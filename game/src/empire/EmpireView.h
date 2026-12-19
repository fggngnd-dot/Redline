#pragma once
// Draws the property empire: yard signs out front of listings (and "sold"
// for a couple of days after Teo buys), the prompt at a property's door,
// the latest message, and the dirty stash and bank under the cash on the HUD.

#include "empire/Empire.h"

#include <redline/Mesh.h>
#include <redline/Overlay.h>
#include <redline/Renderer.h>
#include <vector>

namespace sandbox::empire {

class EmpireView {
public:
    void loadHud();
    // `forSale` / `sold`: the yard sign meshes (PlacesView::saleSignMesh).
    void draw(const Empire& empire, const glm::vec3& viewPos, const redline::Mesh* forSale, const redline::Mesh* sold,
              std::vector<redline::MeshInstance>& out);
    // Adds the HUD to renderer.overlay. `cashBottom`: where the main HUD's cash ends (pixels from the top).
    void drawHud(const Empire& empire, redline::Renderer& renderer, glm::ivec2 size, bool hidden);

private:
    redline::OverlayCanvas m_hud;
    bool m_ready = false;
    std::vector<redline::OverlayVertex> m_scratch;
    std::vector<Empire::Sign> m_signs;
};

} // namespace sandbox::empire
