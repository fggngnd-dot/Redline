#pragma once
// Shy Town's landmarks, each a playful parody of a Chicago original (first
// pass: true to scale where a block allows, simplified in the detail).

#include "World.h"

#include <redline/MeshBuilder.h>

#include <vector>

namespace sandbox {

// A place in a landmark's grounds where people spend a while, facing `face`.
struct ParkSpot {
    enum class Use : uint8_t {
        Seat,   // a bench: `at` is the seat's middle
        Stand,  // a while standing (a fountain's rim, at a food cart's counter)
        Lawn,   // open lawn: a picnic, a game of catch, friends talking
        Vendor, // behind a food cart's counter
    };
    glm::vec2 at{0.0f}, face{0.0f, 1.0f};
    Use use = Use::Seat;
};
// The spots of a landmark's grounds (none for most).
void landmarkSpots(const World& world, const LandmarkPlacement& site, std::vector<ParkSpot>& out);

// Builds a landmark and the ground it stands on (its whole footprint).
void buildLandmark(redline::MeshBuilder& mb, const World& world, const LandmarkPlacement& site, bool far);

} // namespace sandbox
