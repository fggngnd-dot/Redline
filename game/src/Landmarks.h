#pragma once
// Shy Town's landmarks, each a playful parody of a Chicago original (first
// pass: true to scale where a block allows, simplified in the detail).

#include "World.h"

#include <redline/MeshBuilder.h>

namespace sandbox {

// Builds a landmark and the ground it stands on (its whole footprint).
void buildLandmark(redline::MeshBuilder& mb, const World& world, const LandmarkPlacement& site, bool far);

} // namespace sandbox
