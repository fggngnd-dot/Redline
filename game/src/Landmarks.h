#pragma once
// Shy Town's landmarks, each a playful parody of a Chicago original (first
// pass: true to scale where a block allows, simplified in the detail).

#include "World.h"

#include <redline/MeshBuilder.h>

#include <vector>

namespace sandbox {

// A place in a landmark's grounds where someone sits (a bench: `at` is the seat's middle) or
// stands a while (at a fountain's rim), facing `face`.
struct ParkSpot {
    glm::vec2 at{0.0f}, face{0.0f, 1.0f};
    bool seat = true;
};
// The spots of a landmark's grounds (none for most).
void landmarkSpots(const World& world, const LandmarkPlacement& site, std::vector<ParkSpot>& out);

// Builds a landmark and the ground it stands on (its whole footprint).
void buildLandmark(redline::MeshBuilder& mb, const World& world, const LandmarkPlacement& site, bool far);

} // namespace sandbox
