#pragma once
// Shy Town's landmarks, each a playful parody of a Chicago original (first
// pass: true to scale where a block allows, simplified in the detail).

#include "World.h"

#include <redline/MeshBuilder.h>

#include <vector>

namespace sandbox {

// Builds a landmark and the ground it stands on (its whole footprint).
void buildLandmark(redline::MeshBuilder& mb, const World& world, const LandmarkPlacement& site, bool far);

// One bank of stepped seating in a ballpark or stadium: a front edge from a
// to b (world X/Z), rising `rows` steps from y0 to y1 as it goes back
// `depth` metres along `back` (a unit vector away from the field). The
// landmark's mesh is built from these, and the crowds (crowds/Venues.h) seat
// their fans on the same steps, so every fan sits on a real seat.
struct SeatingBank {
    glm::vec2 a{0.0f}, b{0.0f}, back{0.0f, 1.0f};
    float depth = 0.0f, y0 = 0.0f, y1 = 0.0f;
    int rows = 0;
    glm::vec3 seatColor{0.5f};
    int deck = 0; // 0 field level, 1 upper deck, 2 bleachers
};
// The seating banks of a landmark (empty for anything that isn't a ballpark
// or stadium), with their full rows (the far, low-detail model draws each as one slope).
std::vector<SeatingBank> landmarkSeating(const LandmarkPlacement& site, float kerbHeight);
// Where the action is (home plate, the middle of the field), at field level.
glm::vec3 landmarkFieldFocus(const LandmarkPlacement& site, float kerbHeight);

} // namespace sandbox
