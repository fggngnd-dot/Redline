#pragma once
// Where everything stands on the two sites, in each site's own metres:
// +x in from the road, +y up, +z along it. Solid shapes and drawing both read this.
#include "../Core.h"

#include <glm/gtc/quaternion.hpp>

#include <vector>

namespace deck::tokyo::plan {

// Shiba. The gate is at the origin.
inline const glm::vec3 kShibaAt{-992.9f, 0.15f, 1380.8f};
inline constexpr float kShibaYaw = -0.130f;
inline constexpr glm::vec2 kShibaLo{-0.5f, -16.5f}, kShibaHi{30.0f, 13.5f};
// The frame: two bays each way, four floors, and two lanes of ramp up its front.
inline constexpr glm::vec3 kFrame{14.0f, 0.0f, 1.0f};
inline constexpr float kBayX = 5.5f, kBayZ = 5.0f, kStorey = 3.6f, kPlank = 0.06f;
inline constexpr int kFloors = 4;
inline constexpr float kDeckY = kStorey + kPlank;
inline constexpr float kRampFrom = 15.5f, kRampTo = 23.5f, kLaneA = 0.40f, kLaneB = -0.80f, kLane = 1.10f;
inline constexpr glm::vec3 kCatcher{15.4f, kDeckY, 8.6f}, kHeater{24.0f, kDeckY, 8.6f}, kForge{24.35f, kDeckY, 9.75f}, kGunAt{19.5f, kDeckY + 0.9f, 1.4f},
    kWeldAt{24.6f, 2 * kStorey + 0.5f, 1.3f}, kTinAt{24.4f, 4 * kStorey + kPlank, 10.3f};
inline constexpr float kReach = 0.62f, kMouth = 0.15f;
// The row of piles, the rig behind it, and the man with the book.
inline constexpr float kRowX = 8.0f, kRowZ = -8.0f, kRowStep = 2.6f;
inline constexpr glm::vec3 kBookAt{6.2f, 0.0f, -4.6f}, kBookFrom{6.4f, 0.0f, -2.9f};
inline constexpr float kPileLong = 7.4f;
// Two floodlight towers, and what they are turned on.
inline constexpr glm::vec3 kFloodA{1.6f, 0.0f, -13.5f}, kFloodB{12.6f, 0.0f, 12.4f}, kLitAt{14.0f, 1.0f, -4.0f};
inline constexpr float kFloodUp = 7.45f;
inline constexpr float kLifting = 14.0f, kOpen = 16.0f, kMoving = 6.0f;

// The road gang's yard on Gaslight Street.
inline const glm::vec3 kYardAt{244.5f, 0.15f, -332.3f};
inline constexpr float kYardYaw = 2.434f;
inline constexpr glm::vec2 kYardLo{0.0f, -8.0f}, kYardHi{11.0f, 8.0f};
inline constexpr glm::vec3 kLorryAt{4.3f, -0.10f, -4.0f}, kLoadAt{3.5f, 0.0f, 1.0f}, kGanger{1.3f, 0.0f, 5.4f}, kYardFrom{-0.9f, 0.0f, 4.2f}, kHeap{7.8f, 0.0f, 3.4f};
inline constexpr float kLorryYaw = -kPi * 0.5f; // nose to the road
inline constexpr int kLorryFare = 140, kSmallFare = 70, kMostLoads = 4, kMostShifts = 3;

struct Solid { glm::vec3 at, half; glm::mat3 turn{1.0f}; };
struct Board { glm::vec3 lo, hi; };        // a stretch of planking, its top at hi.y
std::vector<Board> decks();
struct Ramp { glm::vec3 from, to; };       // the middle of its foot and its head
std::vector<Ramp> ramps();
glm::mat3 slope(const Ramp& r);            // +x up it, +y off it
std::vector<Solid> shibaSolids(), yardSolids();

} // namespace deck::tokyo::plan
