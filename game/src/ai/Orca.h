#pragma once
// Optimal Reciprocal Collision Avoidance (ORCA), for people on foot.
//
// van den Berg, Guy, Lin and Manocha, "Reciprocal n-Body Collision Avoidance"
// (2011). Each walker looks at the people near it and, for each, works out the
// half-plane of velocities that keeps the two of them from touching for the
// next `horizon` seconds, assuming the other does half the work (a person
// standing still, or busy, does none: they take all of it). Walls they have
// just touched add a half-plane too (no velocity into the wall). The walker
// then takes the allowed velocity closest to the one it wanted: a linear
// program in 2D, solved incrementally; when the constraints can't all be met
// (a crush) the one that is least violated wins.
//
// Pure maths: no world, no people. PedestrianSystem feeds it.

#include <glm/vec2.hpp>
#include <vector>

namespace sandbox::ai {

struct OrcaLine {
    glm::vec2 point{0.0f};
    glm::vec2 direction{1.0f, 0.0f}; // allowed velocities lie to its left
};

struct OrcaNeighbour {
    glm::vec2 position{0.0f};
    glm::vec2 velocity{0.0f};
    float radius = 0.3f;
    float share = 0.5f; // their part of the avoiding: 0.5 a walker, 0 someone who won't move (we do it all)
};

struct OrcaSettings {
    float horizon = 2.0f;      // seconds ahead to stay clear of people
    float radius = 0.3f;       // the walker's own (shoulders + a little)
    float maxSpeed = 2.0f;     // never faster than this
};

// The half-plane for one neighbour (dt: the step, used if they already overlap).
OrcaLine orcaLine(glm::vec2 position, glm::vec2 velocity, const OrcaNeighbour& other, const OrcaSettings& s, float dt);
// No velocity into a wall with this outward normal (unit, on the ground plane).
OrcaLine wallLine(glm::vec2 normal);
// The velocity a walker asks ORCA for: `want` turned a few degrees to their
// usual side (side +1 right, -1 left). Without it two people dead in line (or
// one walking straight at someone standing still) only slow down: the plain
// half-plane is square across the line between them. Real people pick a side.
glm::vec2 orcaPrefer(glm::vec2 want, float side);
// The velocity closest to `preferred` that every line allows (or, if none
// does, the one that breaks the people lines least). The first `walls` lines
// are walls: kept even in a crush.
glm::vec2 orcaSolve(const std::vector<OrcaLine>& lines, size_t walls, glm::vec2 preferred, float maxSpeed);

} // namespace sandbox::ai
