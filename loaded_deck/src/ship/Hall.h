#pragma once
// The Fathom Club: the Bellwether's casino. The room, its lamps, and where
// everything stands. Ship frame: +x starboard, +y up, +z aft, the deck at 0.
#include "../Kit.h"
#include "Stage.h"

#include <redline/Neon.h>

#include <memory>
#include <vector>

namespace deck {

namespace hall {
inline constexpr float kHalfX = 11.0f, kHalfZ = 20.0f, kCeiling = 4.2f, kCoffer = 5.6f;
inline constexpr glm::vec2 kCofferHalf{6.6f, 9.0f};
inline constexpr float kWindowZ[] = {-15.0f, -9.0f, -3.0f, 3.0f, 9.0f, 15.0f};
inline constexpr float kWindowHalf = 1.35f, kWindowLo = 1.05f, kWindowHi = 2.95f;

enum class Thing { Roulette, Craps, Blackjack, Slot, Pusher, Bar, Cashier, CrewDoor, Gangway, Pool, DeckDoor, CabinDoor, Stud };
struct Spot {
    Thing thing;
    glm::vec3 at{0.0f};
    float yaw = 0.0f;     // its front faces (sin, cos) of this
    glm::vec3 half{0.5f}; // half its size on the floor (own frame)
};
const std::vector<Spot>& spots();
} // namespace hall

// The room as geometry, in pieces (HallShell.cpp).
std::vector<redline::MeshData> buildHallShell(const Kit& kit);
redline::MeshData buildHallPanes();
extern const std::vector<glm::vec3> kHallColumns;

class Hall {
public:
    explicit Hall(const Kit& kit);
    // The room and everything that never moves in it, plus its lamps.
    void draw(const Stage& s, float seconds) const;
    void step(float dt, const glm::vec3& gravity); // the chandeliers swing
    static redline::MeshData solid();              // for walking into

private:
    const Kit& m_kit;
    std::vector<std::unique_ptr<redline::Mesh>> m_room;
    std::unique_ptr<redline::Mesh> m_panes, m_neon;
    std::vector<redline::neon::TubeLight> m_neonLights;
    glm::vec2 m_swing{0.0f}, m_swingRate{0.0f};
};

} // namespace deck
