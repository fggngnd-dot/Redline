#pragma once
// Traffic lights at Shy Town's busy junctions: a steel pole on the corner
// before each approach, a mast arm out over the lane with a signal head
// hanging from it, and a second head on the pole. The lit lamps (red,
// amber, green) are separate little meshes drawn on top, so the lights
// change with Streets.h's light cycle.

#include "Streets.h"
#include "World.h"

#include <redline/Mesh.h>
#include <vector>

namespace sandbox {

struct TrafficLightPlacement {
    glm::vec3 position{0.0f}; // foot of the pole
    float yaw = 0.0f;         // the way the traffic it faces is travelling (radians, 0 = +Z)
    Signal signal = Signal::Red;
    int lx = 0, lz = 0; // the junction (Streets.h)
    int corner = 0;     // which of its approaches (0..3)
};

// Every traffic light within `radius` of a point, with what it shows at `time`.
void trafficLightsNear(const World& world, glm::vec3 centre, float radius, float time,
                       std::vector<TrafficLightPlacement>& out);

// The pole, arm and dark signal heads (local frame: traffic travels +Z).
redline::MeshData buildTrafficLightPole(const World& world);
// The lit lamps of every head on one pole for one colour (Green, Yellow or Red).
redline::MeshData buildTrafficLightLamps(const World& world, Signal colour);
// What of one pole stops people, cars, bullets and rockets: boxes in its local frame (as buildTrafficLightPole's).
// The pole and its base, the mast arm and the heads; a past year's hanging signal just its strain pole (its span
// wire is left to pass).
void trafficLightColliders(const World& world, std::vector<redline::Bounds>& out);
// Where the lit lamps' glow comes from (local frame, in front of the heads' middle).
glm::vec3 trafficLightGlowPoint(const World& world);
// Each colour's glow (linear, x brightness) for a LocalLight.
glm::vec3 trafficLightGlowColour(Signal colour);

} // namespace sandbox
