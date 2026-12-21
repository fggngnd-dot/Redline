#pragma once
// A wall of neon signs to show off the neon tech (--neon-demo, dev menu WORLD >
// "Neon wall here"): a theatre marquee with a chasing border, a cocktail bar,
// a motel with a failing "NO", liquor, a diner, a pawn shop with a dead letter.
// The real signs on Shy Town's buildings come from the buildings code.
#include "redline/Neon.h"

namespace sandbox {

// Builds the wall `distance` metres ahead of `feet` (facing back toward it) for
// a player facing `yaw` (forward = (sin yaw, 0, cos yaw)). Registered under
// chunk key kNeonDemoKey, so a second call replaces the first.
constexpr int64_t kNeonDemoKey = -1000;
void buildNeonDemo(redline::neon::SignSet& signs, const glm::vec3& feet, float yaw, float distance = 13.0f);

} // namespace sandbox
