#pragma once
// Redline Customs' garage building (shops S3): a block-and-steel shop at the
// back of its plot with an office on one side (glass front, a parts counter)
// and two or three service bays behind roll-up doors, each with a two-post
// lift. Concrete apron out front with bay lines, a pole sign at the street.
//
// Local frame like a gas station's forecourt: x along the street, the street
// at +z (the doors face it), origin at the plot's middle on the kerb.
//
// Dimensions are real shop ones: 12 x 14 ft roll-up doors (3.66 x 4.27 m),
// bays about 6.5 m wide and 14 m deep, 6 m to the roof deck, two-post lift
// columns 3.7 m tall about 3.4 m apart with arms that reach under the car's
// pinch welds and lift it to 1.8 m.

#include "World.h"

#include <glm/mat3x3.hpp>
#include <glm/vec3.hpp>
#include <redline/Mesh.h>
#include <vector>

namespace sandbox::customs {

struct GarageBay {
    float x0 = 0.0f, x1 = 0.0f; // inside, wall to wall (or to the next bay's line)
    float doorX = 0.0f;         // the door's middle
    glm::vec3 car{0.0f};        // where a car stands on the lift (its middle, on the floor), facing -z (nose in)
    glm::vec3 apron{0.0f};      // where it waits outside the door, nose to the door
};

struct GarageLayout {
    glm::vec2 half{15.0f, 15.0f};
    glm::vec3 shellMin{0.0f}, shellMax{0.0f}; // the building's outside
    float officeX1 = 0.0f;                    // office from shellMin.x to here (inside)
    std::vector<GarageBay> bays;
    glm::vec3 counter{0.0f};                  // on foot at the parts counter (inside the office)
    glm::vec3 officeDoor{0.0f};
    glm::vec3 sign{0.0f};                     // the pole sign's foot (street corner of the plot)
    static constexpr float kHeight = 6.0f;    // roof deck
    static constexpr float kDoorW = 3.66f, kDoorH = 4.27f;
    static constexpr float kLiftRise = 1.8f;  // how high a lift takes a car
};

GarageLayout garageLayout(const ModShopSite& site);

glm::mat3 garageRotation(const ModShopSite& site);
glm::vec3 garageToWorld(const World& world, const ModShopSite& site, const glm::vec3& local);
glm::vec3 worldToGarage(const World& world, const ModShopSite& site, const glm::vec3& p);
bool onGarageLot(const World& world, const ModShopSite& site, const glm::vec3& p, float margin = 0.0f);

// Collision (local; turn with garageRotation, move to garageToWorld({0,0,0})): walls with
// the door openings, the office front, the lift columns, the benches and chests.
void garageColliders(const ModShopSite& site, std::vector<redline::Bounds>& out);

enum class GaragePart {
    Shell,  // slab and apron, walls, office, bays, roof, the sign
    Lights, // the shop's LED strips, the office panels, the sign's face (power on)
    Count
};
redline::MeshData buildGarage(const ModShopSite& site, const GarageLayout& g, GaragePart part);
// One roll-up door curtain, 1 m tall slab of slats across kDoorW (scale y), its bottom bar at y = 0.
redline::MeshData buildDoorCurtain();
// One two-post lift's moving part: the carriages and four arms (local to the lift's middle, at floor level).
redline::MeshData buildLiftArms();

} // namespace sandbox::customs
