#pragma once
// Draws the walk-in gas station kiosks (shops/Kiosk): the shell, the
// storefront glass (see-through, pane by pane: whole, gone or boarded), the
// lights when the power's on, the Blender kit's furniture inside, and the
// pair of doors that swing out as someone comes up to them. Burnt kiosks
// get the gutted shell and charred furniture. Also says where the shops'
// rooms are, so whoever's inside is lit by the ceiling lights, not the sun.

#include "shops/Kiosk.h"

#include <memory>
#include <redline/Mesh.h>
#include <redline/Renderer.h>
#include <string>
#include <unordered_map>
#include <vector>

namespace sandbox {
class Simulation;
}

namespace sandbox::shops {

class KioskView {
public:
    KioskView();
    ~KioskView();
    // Loads the Blender kit (falls back to boxes if it's missing).
    bool loadKit(const std::string& path);
    // `people`: anyone on foot nearby (the player, the clerk...), for the doors.
    void draw(const Simulation& sim, const Kiosks& kiosks, const glm::vec3& viewPos, const std::vector<glm::vec3>& people, float dt,
              std::vector<redline::MeshInstance>& out, std::vector<redline::LocalLight>* lights);
    // The kiosks near `viewPos` with their lights on (for Renderer::indoorVolumes, world boxes).
    void litRooms(const Simulation& sim, const Kiosks& kiosks, const glm::vec3& viewPos, float reach,
                  std::vector<redline::IndoorVolume>& out, size_t max) const;
    void clear() { m_sites.clear(); }
    // How far the doors of one kiosk stand open (0 shut .. 1 wide), for tests and the clerk.
    float doorOpen(size_t site) const { return site < m_sites.size() ? m_sites[site].door : 0.0f; }
    bool kitLoaded() const { return m_kitLoaded; }

private:
    struct Piece {
        std::unique_ptr<redline::Mesh> body, glass, burnt;
    };
    struct SiteMeshes {
        std::unique_ptr<redline::Mesh> shell, burnt, lights;
        float door = 0.0f;
    };
    const Piece* piece(const std::string& node) const;
    std::unordered_map<std::string, Piece> m_kit;
    std::vector<SiteMeshes> m_sites;
    std::unique_ptr<redline::Mesh> m_pane, m_board;
    bool m_kitLoaded = false;
};

} // namespace sandbox::shops
