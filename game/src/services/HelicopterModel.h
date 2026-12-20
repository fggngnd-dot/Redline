#pragma once
// Air One's model, built in code like the cars: a light single-engine
// turbine in the Shy Town P.D. colours (or the Guard's olive). +Z is forward, the origin 1.5 m above
// the bottom of the skids, under the mast.

#include <redline/Mesh.h>

#include <glm/vec3.hpp>

namespace sandbox::heli {

// army: the National Guard's olive gunship, with pods and door guns. news: KSHY-7's Sky 7, white over a red belly and tail.
redline::MeshData body(bool army = false, bool news = false);
redline::MeshData mainRotor();                   // turns about +Y at kHub
redline::MeshData tailRotor();                   // turns about +X at kTail
redline::MeshData lamp(const glm::vec3& colour); // a small glowing lens (radius 1)
inline constexpr glm::vec3 kHub{0.0f, 1.78f, 0.0f};
inline constexpr glm::vec3 kTail{-0.3f, 0.62f, -6.85f};
inline constexpr glm::vec3 kSearchlight{0.0f, -1.02f, 1.72f};

} // namespace sandbox::heli
