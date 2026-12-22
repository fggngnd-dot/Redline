#pragma once
// The pool table on the promenade deck, and the second officer who plays there
// for money. docs/POOL.md says where it stands and how to put it aboard.
#include "../People.h"
#include "Games.h"
#include "PoolMatch.h"

namespace deck {

namespace pool {
inline constexpr float kBed = 0.775f; // the cloth, above the deck she stands on
inline constexpr glm::vec2 kHalf{0.660f, 1.156f}; // the wood's outside
inline constexpr float kRoomX = 1.05f;            // how far either side there's room to stand

// Everything made for it (PoolThings.cpp). Table frame, the deck at y = 0.
struct Things {
    Things();
    std::unique_ptr<redline::Mesh> table;    // wood, slate, cloth, nets, and what stands round it
    std::unique_ptr<redline::Mesh> lamp;     // hangs from its own origin
    std::unique_ptr<redline::Mesh> triangle; // round a rack on the foot spot, at the cloth
    std::unique_ptr<redline::Mesh> cue;      // along +z from the tip at the origin
    std::unique_ptr<redline::Mesh> door;     // out to the deck, both its faces; the ship's frame
    std::unique_ptr<redline::Mesh> bubble, dot, ring, bead[2];
    std::unique_ptr<redline::Mesh> balls[SeaPool::kBalls];
};
inline constexpr float kCue = 1.45f, kLampDrop = 1.42f;
inline constexpr glm::vec3 kLampFrom{0.0f, 3.62f, 0.0f};
inline constexpr glm::vec3 kLevel{0.0f, kBed + 0.0465f, -1.098f}; // the spirit level in the foot rail
// The door through the hall's starboard side: where you stand to open it, and where it lets you out.
inline constexpr glm::vec3 kDoorIn{10.45f, 0.02f, 0.0f}, kDoorOut{12.15f, -0.03f, 0.0f};
} // namespace pool

std::unique_ptr<Table> makePool(const hall::Spot&, const Kit&, const Props&, const People&, uint64_t seed);
// For pictures: plays a game against itself for so many seconds, rolling and
// pitching this far (radians), then hands you the cue.
void showPool(Table& table, float seconds, float lean, float bow);

} // namespace deck
