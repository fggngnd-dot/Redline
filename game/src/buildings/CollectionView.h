#pragma once
// Draws The Collection's dust covers (a car-shaped sheet in each bay whose
// car you haven't found yet) and the plaque card: stand by a bay and its
// car's name, maker, year and story show at the bottom of the screen.

#include "buildings/Collection.h"

#include <map>
#include <memory>
#include <redline/Mesh.h>
#include <redline/Overlay.h>
#include <redline/Renderer.h>
#include <string>
#include <vector>

namespace sandbox::buildings {

class CollectionView {
public:
    CollectionView();
    ~CollectionView();

    void loadHud();
    void draw(const World& world, const story::StoryState& story, const glm::vec3& viewPos, std::vector<redline::MeshInstance>& out);
    void drawHud(const CollectionSystem& system, const story::StoryState& story, const glm::vec3& playerFeet, redline::Renderer& renderer,
                 glm::ivec2 size, bool hidden);

    static constexpr float kCoverRange = 140.0f;

private:
    const redline::Mesh* cover(int model);
    std::map<int, std::unique_ptr<redline::Mesh>> m_covers;
    redline::OverlayCanvas m_hud;
    bool m_hudReady = false;
    std::vector<redline::OverlayVertex> m_scratch;
};

// The sheet over a car: the car's outline (nose, hood, cabin, trunk) draped to the ground.
redline::MeshData coverMesh(const CarDesign& design);

} // namespace sandbox::buildings
