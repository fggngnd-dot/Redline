#pragma once
// Marina Towers ("the Corncobs"): two round towers on the north bank of the
// Kessick River, inspired by Chicago's corncob towers but Shy Town's own
// (vvslov 12-19: no apartments; the towers are all parking for the city's
// one-off cars, a walkway joins them in the middle, and a huge penthouse
// sits on top).
//
//   * Each cob is one continuous drivable spiral: a helix 3.2 m a turn, from
//     the street to the top, its outer edge scalloped into sixteen petals,
//     each petal a parking bay. You drive in from the street between the two
//     towers; the west cob turns anticlockwise (seen from above), the east
//     one clockwise, so both entrances face that street.
//   * West cob: 42 turns (about 135 m), an open roof deck.
//     East cob: 46 turns (about 150 m), crowned by The Husk, a two-storey
//     glass penthouse with gold fins.
//   * A glass skybridge joins the two cobs halfway up, over the street.
//   * A lift in each cob's core (TowerSystem) stops every other turn, at the
//     top level and on the roof / in the penthouse.
//
// The Collection (a unique car in each bay with its plaque) comes next (B2b).
// Untested on Windows until vvslov plays it.

#include "buildings/WheeliesTower.h"

namespace sandbox::buildings {

constexpr float kCobPitch = 3.2f;     // metres climbed per turn of the spiral
constexpr int kCobTurns[2] = {42, 46}; // west, east
constexpr int kCobBays = 16;          // petals (parking bays) per turn
constexpr int kBridgeTurn = 20;       // the skybridge's turn on both cobs

const LandmarkPlacement* marinaPlacement(const World& world);
const TowerLayout& marinaLayout(const World& world);

// Height (above the street) of cob `cob`'s spiral at a world-frame angle
// (radians, 0 = +X/east, pi/2 = +Z/south) on turn `turn`.
float cobHeight(int cob, float angle, int turn);
// Centre of a cob in the site's frame (local X/Z metres).
glm::vec2 cobCentre(int cob);
// The world position of parking bay `bay` (0..15) on `turn` of a cob: the
// middle of the bay on the floor, and the yaw a car parked there faces (nose out).
glm::vec3 cobBay(const World& world, int cob, int turn, int bay, float* yaw = nullptr);

void buildMarinaPity(redline::MeshBuilder& mb, const World& world, const LandmarkPlacement& site, bool far);
void buildMarinaInteriors(redline::MeshBuilder& mb, const World& world, const LandmarkPlacement& site);
redline::MeshData marinaGlass(const World& world);
void marinaColliders(const World& world, std::vector<redline::Bounds>& out);

} // namespace sandbox::buildings
