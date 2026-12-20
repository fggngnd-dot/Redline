#pragma once
#include <string>
// Draws loose valuables (LootSystem) and their HUD: what you're looking at
// ("E  Take Ruby", 1.86 ct, about $29,210), what you've got on you, and the
// latest message.

#include "valuables/LootSystem.h"

#include <memory>
#include <redline/Mesh.h>
#include <redline/Overlay.h>
#include <redline/Renderer.h>
#include <vector>

namespace sandbox::valuables {

class LootView {
public:
    explicit LootView(Catalogue& catalogue);
    ~LootView();
    void loadHud();
    void draw(const LootSystem& loot, const glm::vec3& viewPos, std::vector<redline::MeshInstance>& out);
    // `otherPrompt`: another system's prompt is showing (ours steps aside).
    void drawHud(const LootSystem& loot, redline::Renderer& renderer, glm::ivec2 size, bool hidden, bool otherPrompt);
    // Another loot-related prompt drawn the same way when nothing's in reach (the armored
    // trucks' rear doors, heists/ArmoredTrucks.h), its second line, and a message.
    std::string extraPrompt, extraDetail, extraMessage;

    // How far each family is drawn (m): stones and coins vanish soonest.
    static float drawDistance(Family f);

private:
    const redline::Mesh* mesh(int kind);
    Catalogue& m_catalogue;
    std::vector<std::unique_ptr<redline::Mesh>> m_meshes;
    std::vector<uint8_t> m_tried;
    redline::OverlayCanvas m_hud;
    std::vector<redline::OverlayVertex> m_scratch;
};

} // namespace sandbox::valuables
