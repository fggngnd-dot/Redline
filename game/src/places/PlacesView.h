#pragma once
// Draws the hand-built places' moving and changing parts (PlaceSystem):
// furniture and fittings, doors at their current swing, the see-through
// glass, "for sale" signs, the furniture-mode preview, and the HUD (cash,
// prompts, a progress bar for hold actions, messages).

#include "furniture/FurnitureStream.h"
#include "places/PlaceSystem.h"

#include <memory>
#include <redline/Mesh.h>
#include <redline/Overlay.h>
#include <redline/Renderer.h>
#include <vector>

namespace sandbox {

class PlacesView {
public:
    // `furniture`: loadFurnitureModels()'s meshes (taken over).
    PlacesView(const PlaceSystem& places, std::vector<redline::MeshData> furniture);
    ~PlacesView();

    void loadHud();
    // A furniture model's mesh (by FurnitureId), for other systems' furniture.
    const redline::Mesh* furnitureMesh(int id) const
    {
        return id >= 0 && size_t(id) < m_furniture.size() ? m_furniture[size_t(id)].get() : nullptr;
    }
    void draw(const PlaceSystem& places, const glm::vec3& viewPos, std::vector<redline::MeshInstance>& out);
    // The homes' pieces from the hand-built catalogue (after stream.update), and the soft shade under them.
    void drawPieces(const PlaceSystem& places, furniture::FurnitureStream& stream, const glm::vec3& viewPos,
                    std::vector<redline::MeshInstance>& out) const;
    // Their lit lamps and screens.
    void lightPieces(const PlaceSystem& places, const furniture::FurnitureStream& stream, const glm::vec3& viewPos,
                     std::vector<redline::LocalLight>& out) const;
    void shadePieces(const PlaceSystem& places, const furniture::FurnitureStream& stream, const glm::vec3& viewPos,
                     std::vector<redline::GroundOccluder>& out) const;
    // Adds the HUD to renderer.overlay (after the other HUDs have filled it).
    void drawHud(const PlaceSystem& places, redline::Renderer& renderer, glm::ivec2 size, bool hidden);

private:
    struct DoorMeshes {
        std::unique_ptr<redline::Mesh> panel, pane;
    };
    std::vector<std::unique_ptr<redline::Mesh>> m_furniture;
    std::vector<std::unique_ptr<redline::Mesh>> m_glass; // per place
    std::vector<glm::vec3> m_glassAt;
    std::vector<std::vector<DoorMeshes>> m_doors;        // per place, per door
    std::unique_ptr<redline::Mesh> m_saleSign, m_soldSign;
    redline::OverlayCanvas m_hud;
    bool m_hudReady = false;
    std::vector<redline::OverlayVertex> m_scratch;
};

} // namespace sandbox
