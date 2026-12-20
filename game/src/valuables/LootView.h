#pragma once
#include <string>
// Draws loose valuables (LootSystem) and their HUD: what you're looking at
// ("E  Take Ruby", 1.86 ct, about $29,210), what you've got on you, and the
// latest message.

#include "valuables/LootSystem.h"
#include "valuables/VehicleStash.h"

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
    // `otherPrompt`: another system's prompt is showing (ours steps aside). `stash`: the
    // car trunks (its prompt, the open trunk's list); null for none.
    void drawHud(const LootSystem& loot, redline::Renderer& renderer, glm::ivec2 size, bool hidden, bool otherPrompt,
                 const VehicleStash* stash = nullptr);

    // The stash bags Teo carries, hanging off him: one slung across his back on a strap
    // from the right shoulder, one in a hand (the left while a long gun has the right).
    // Each swings as a damped pendulum from where it hangs (real gravity, the body's own
    // motion drives it), and sags or bulges with what's in it.
    struct CarryPose {
        bool show = false;                    // on foot (in a car, they ride on the seat)
        glm::vec3 chest{0.0f};                // the chest bone's joint (world)
        glm::quat chestRotation{1, 0, 0, 0};  // its rotation (model axes: +Z forward, +X left)
        glm::vec3 handR{0.0f}, handL{0.0f};   // the palms (world)
        float yaw = 0.0f;                     // which way he faces (radians, +Z at 0)
        bool rightHandBusy = false;           // a long gun in the right hand
    };
    void drawCarried(const LootSystem& loot, const CarryPose& pose, float dt, std::vector<redline::MeshInstance>& out);
    // A duffel's scale for how full it is (empty: it sags flat).
    static glm::mat3 bagShape(float fill);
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
    struct Swing {
        bool live = false;
        glm::vec3 bob{0.0f}, last{0.0f}; // the bag's centre now and a step ago (Verlet)
    };
    Swing m_swing[LootSystem::kMaxBags];
    redline::OverlayCanvas m_hud;
    std::vector<redline::OverlayVertex> m_scratch;
};

} // namespace sandbox::valuables
