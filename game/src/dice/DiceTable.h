#pragma once
// Shared by the dice system's own files: the places round the pit, and small helpers.

#include "Random.h"

#include <algorithm>
#include <cmath>
#include <glm/geometric.hpp>
#include <glm/vec2.hpp>
#include <glm/vec3.hpp>

#include <cstddef>
#include <string>

namespace sandbox::dice {

// Round the pit, in pit space (x along the wall, z out from it). 0 shoots; 1..4
// squat round the sides in the order the dice go; 5 and 6 lean in behind; the
// last sits on the stoop.
inline constexpr int kShooterSpot = 0, kPlayerSpot = 4, kStoopSpot = 7;
inline constexpr glm::vec2 kSpots[] = {{0.0f, 1.72f},  {-0.98f, 1.40f}, {-1.28f, 0.62f}, {1.28f, 0.62f},
                                       {0.98f, 1.40f}, {-0.78f, 2.36f}, {0.82f, 2.38f},  {2.16f, 0.68f}};
inline const glm::vec3 kMiddle{0.0f, 0.0f, 0.55f}; // what they watch
inline const glm::vec3 kHand{0.06f, 0.34f, 1.06f}; // the shooter's hand as it opens
inline constexpr int kLadder[] = {10, 20, 40, 60, 100, 200, 300, 500, 1000}; // dollars

inline glm::vec3 spotAt(int spot) { return {kSpots[spot].x, 0.0f, kSpots[spot].y}; }
inline glm::vec3 faceFrom(int spot) { return spot == kStoopSpot ? glm::vec3(1.4f, 0.0f, 3.2f) : kMiddle; }

template <size_t N>
const char* pick(const char* const (&lines)[N], Random& rng)
{
    return lines[rng.next() % uint32_t(N)];
}

inline int tens(float x) { return std::max(0, int(x / 10.0f + 1e-3f) * 10); }
inline std::string money(int n) { return "$" + std::to_string(n); }
inline float flatDistance(const glm::vec3& a, const glm::vec3& b) { return glm::length(glm::vec2(a.x - b.x, a.z - b.z)); }
inline void toward(float& x, float want, float step) { x += std::clamp(want - x, -step, step); }

} // namespace sandbox::dice
