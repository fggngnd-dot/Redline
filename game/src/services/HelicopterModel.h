#pragma once
// Air One's model, built in code like the cars: a light single-engine
// turbine in the Shy Town P.D. colours (or the Guard's olive). +Z is forward, the origin 1.5 m above
// the bottom of the skids, under the mast.

#include <redline/Mesh.h>

#include <glm/vec3.hpp>

namespace sandbox::heli {

redline::MeshData body(bool army = false); // army: the National Guard's olive gunship, with pods and door guns
// A TV station's news helicopter (city/NewsCrews.cpp): its paint over a trim colour, a big
// gyro-stabilised camera ball under the nose instead of the searchlight, no checkers.
redline::MeshData newsBody(const glm::vec3& paint, const glm::vec3& trim, const glm::vec3& stripe);
inline constexpr glm::vec3 kNewsCamera{0.0f, -1.18f, 2.05f}; // the middle of the camera ball
redline::MeshData mainRotor(unsigned blades = 7u); // turns about +Y at kHub (blades: which of its three are still on)
redline::MeshData rotorBlade();                  // one torn off, root at the origin, along +X
redline::MeshData tailRotor();                   // turns about +X at kTail
redline::MeshData lamp(const glm::vec3& colour); // a small glowing lens (radius 1)
inline constexpr glm::vec3 kHub{0.0f, 1.78f, 0.0f};
inline constexpr glm::vec3 kTail{-0.3f, 0.62f, -6.85f};
inline constexpr glm::vec3 kSearchlight{0.0f, -1.02f, 1.72f};

} // namespace sandbox::heli
