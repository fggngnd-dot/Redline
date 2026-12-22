#pragma once
// Draws Sentinel Tower's moving parts (TowerSystem): the lift cars with
// their doors, the landing doors, the see-through glass and the Ledge boxes,
// the furniture, and the lift HUD (prompts, the car's display, the skip bar).

#include "buildings/TowerSystem.h"

#include <functional>
#include <memory>
#include <redline/Mesh.h>
#include <redline/Overlay.h>
#include <redline/Renderer.h>
#include <vector>

namespace sandbox::buildings {

class TowerView {
public:
    // `furniture`: the places' furniture meshes, by FurnitureId (PlacesView::furnitureMesh).
    TowerView(const TowerSystem& tower, std::function<const redline::Mesh*(int)> furniture);
    ~TowerView();

    void loadHud();
    // `lights`: where the rooms' own lamps go (those within reach of the eye), if given; `night`
    // (0 day .. 1 night) fades the day-only lamps out and the night-only ones in.
    void draw(const TowerSystem& tower, const glm::vec3& viewPos, std::vector<redline::MeshInstance>& out,
              std::vector<redline::LocalLight>* lights = nullptr, float night = 0.0f);
    void drawHud(const TowerSystem& tower, redline::Renderer& renderer, glm::ivec2 size, bool hidden);

private:
    std::function<const redline::Mesh*(int)> m_furniture;
    std::unique_ptr<redline::Mesh> m_cabNorth, m_cabSouth; // doors facing -Z / +Z
    std::unique_ptr<redline::Mesh> m_leaf, m_landingLeaf;
    std::unique_ptr<redline::Mesh> m_glass;
    redline::OverlayCanvas m_hud;
    bool m_hudReady = false;
    std::vector<redline::OverlayVertex> m_scratch;
};

} // namespace sandbox::buildings
