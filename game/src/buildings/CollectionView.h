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
    // A back-lot car (OneOff::backLot) waiting in its yard: under a dust cover until you walk up to it
    // (kUncoverRange) or it moves; then the sheet is off for good.
    void drawBackLots(const World& world, const CollectionSystem& system, const Simulation& sim, const story::StoryState& story,
                      const glm::vec3& playerFeet, std::vector<redline::MeshInstance>& out);

    static constexpr float kUncoverRange = 3.5f;
    void drawHud(const CollectionSystem& system, const story::StoryState& story, const glm::vec3& playerFeet, redline::Renderer& renderer,
                 glm::ivec2 size, bool hidden);

    static constexpr float kCoverRange = 140.0f;

private:
    const redline::Mesh* cover(int model);
    const redline::Mesh* bigCover(int model); // a little roomier: over a real car, mirrors and all
    std::map<int, std::unique_ptr<redline::Mesh>> m_covers, m_bigCovers;
    std::map<std::string, bool> m_uncovered; // back-lot cars whose sheet has come off (by id)
    redline::OverlayCanvas m_hud;
    bool m_hudReady = false;
    std::vector<redline::OverlayVertex> m_scratch;
};

// The sheet over a car: the car's outline (nose, hood, cabin, trunk) draped to the ground.
redline::MeshData coverMesh(const CarDesign& design);
// A dust sheet fitted over a modelled car's body (its vertices, car frame).
redline::MeshData fittedCoverMesh(const redline::MeshData& body);

} // namespace sandbox::buildings
