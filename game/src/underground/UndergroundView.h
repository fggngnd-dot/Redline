#pragma once
// Draws what moves or lights up in the underground sites near the camera: the
// doors (at their swing), the tubes' glow while the generator runs, a lantern's
// flame while it's lit. The rest is in the world's chunks (UndergroundMeshes).

#include "underground/UndergroundSystem.h"

#include <memory>
#include <redline/Mesh.h>
#include <redline/Overlay.h>
#include <redline/Renderer.h>
#include <unordered_map>
#include <vector>

namespace sandbox::underground {

class UndergroundView {
public:
    void draw(const UndergroundSystem& system, const glm::vec3& viewPos, std::vector<redline::MeshInstance>& out);
    void loadHud();
    // The prompt (E: ...), the last thing that happened, and where you are underground.
    void drawHud(const UndergroundSystem& system, redline::Renderer& renderer, glm::ivec2 size, bool hidden);

private:
    const redline::Mesh* doorFor(const Door& d);
    const redline::Mesh* glowFor(const Site& s, LightKind kind);
    std::unordered_map<uint64_t, std::unique_ptr<redline::Mesh>> m_doors; // by kind and size
    std::unordered_map<uint64_t, std::unique_ptr<redline::Mesh>> m_glows; // by site and kind
    redline::OverlayCanvas m_hud;
    bool m_hudReady = false;
    std::vector<redline::OverlayVertex> m_scratch;
};

} // namespace sandbox::underground
