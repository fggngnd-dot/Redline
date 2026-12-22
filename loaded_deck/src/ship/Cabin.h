#pragma once
// The Captain's day cabin, through a door in the hall's fore wall: where he keeps his charts,
// his chronometer and a round table for seven. Ship frame, like the hall.
#include "../Kit.h"
#include "Stage.h"

#include <memory>

namespace deck {

namespace cabin {
inline constexpr glm::vec3 kLo{-10.9f, 0.0f, -26.9f}, kHi{-4.5f, 2.5f, -21.1f};
inline constexpr glm::vec3 kTable{-7.7f, 0.0f, -24.05f};
inline constexpr float kDoorX = -8.2f;
inline constexpr glm::vec3 kHallDoor{kDoorX, 0.0f, -19.95f}, kCabinDoor{kDoorX, 0.0f, -21.15f}; // each side of the bulkhead
inline constexpr glm::vec3 kIn{kDoorX, 0.02f, -21.75f}, kOut{kDoorX, 0.02f, -19.2f};            // where you stand, through it
inline bool holds(const glm::vec3& p) { return p.z < -20.5f; }
// When he plays: ten until four.
inline constexpr float kFrom = 22.0f, kTo = 28.0f;
inline bool open(float hour) { return hour >= kFrom && hour < kTo; }
inline constexpr float kFelt = 0.762f, kTableR = 0.86f;
} // namespace cabin

class Cabin {
public:
    explicit Cabin(const Kit& kit);
    void step(float dt, const glm::vec3& gravity); // the lamp swings
    void draw(const Stage& s, float seconds) const;
    void drawDoor(const Stage& s) const; // the hall's side of it
    static redline::MeshData solid();

private:
    const Kit& m_kit;
    std::unique_ptr<redline::Mesh> m_room, m_things, m_lit, m_glass, m_lamp, m_lampLit, m_door;
    glm::vec2 m_swing{0.0f}, m_rate{0.0f};
};

} // namespace deck
