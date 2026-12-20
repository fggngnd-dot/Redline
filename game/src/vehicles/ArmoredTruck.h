#pragma once
// The Lockjaw armored truck (GemProject G2): vvslov's own cash truck from his Unity
// GemProject, rebuilt in Blender by tools/trucks/build_armored_truck.py with a cab, a cash
// hold and an invented operator's livery (Lockjaw Armored Transport, fleet 214), and
// committed as assets/cars/internationale-strongbox/internationale-strongbox.carpack.
//
// This file knows the truck's shape: where its rear doors hang and how they swing, where
// the hold's floor and shelves are, and the solid boxes that make its body hollow (so a
// person can climb into the hold and loose cargo can slide about in it). The game system
// that runs the trucks (doors, cargo, runs between banks) is heists/ArmoredTrucks.h.

#include "CarModels.h"

#include <redline/Mesh.h>

#include <glm/gtc/quaternion.hpp>
#include <glm/mat4x4.hpp>
#include <glm/vec3.hpp>
#include <string>
#include <utility>
#include <vector>

namespace sandbox::vehicles {

// The truck's measurements, car frame (+x left, +y up, +z forward, origin on the ground
// under the middle of its length), as the Blender build lays them out.
namespace armored {
constexpr float kDoorWidth = 1.36f, kDoorBottom = 0.86f, kDoorTop = 3.14f;
constexpr float kHingeX = 1.36f, kHingeZ = -3.37f; // where each leaf's outer edge sits shut (door_l at +x)
// The hinge pins stand off the body (swing-clear hinges) so a door folds right round flat
// against the side: 270 degrees.
constexpr float kPinX = 1.50f, kPinZ = -3.44f;
constexpr float kOpenAngle = 4.712389f; // 270 degrees
// The hold: inside faces of the walls, the tread-plate floor, the roof's lining.
constexpr float kHoldHalfX = 1.37f, kHoldFloor = 0.885f, kHoldRoof = 3.16f;
constexpr float kHoldRear = -3.36f, kHoldFront = 0.53f;
// Shelving down the left (+x) wall, three shelves (tops), from x kShelfIn to the wall.
constexpr float kShelfIn = 0.98f, kShelfZ0 = -2.88f, kShelfZ1 = -0.28f;
constexpr float kShelfTops[3] = {1.292f, 1.832f, 2.372f};
// The wheel wells stand up into the hold on both sides.
constexpr float kWellX = 1.0f, kWellTop = 1.25f, kWellZ0 = -2.63f, kWellZ1 = -1.23f;
// The coin vault (floor safe) in the front right corner.
constexpr float kSafeX = -0.95f, kSafeZ = -0.08f;
} // namespace armored

// The leaves of the rear doors, each in its hinge's frame (the hinge edge at x = 0, the leaf
// reaching toward the middle; door_l's toward -x, door_r's toward +x).
struct ArmoredParts {
    bool loaded = false;
    redline::MeshData door[2], doorGlass[2], doorFar[2];
};
const ArmoredParts& armoredParts();

// The leaf's place on the truck (car frame) for a swing `angle` (0 shut .. kOpenAngle folded
// back against the side). side 0 = door_l (+x hinge), 1 = door_r.
glm::mat4 armoredDoorFrame(int side, float angle);

// The solid boxes (centre, half size) that make the body: cab and chassis are the hull, the
// hold is slabs (floor, walls, roof, front wall, shelves, wheel wells, safe), and the rear
// doors either close the back (shut) or lie along the sides (open). In between (swinging)
// they're left out.
enum class ArmoredDoors { Shut, Open, Swinging };
std::vector<std::pair<glm::vec3, glm::vec3>> armoredBodyBoxes(ArmoredDoors doors);

// Called by buildCarModel for Livery::Armored: the pack's body, glass and wheels replace the
// lofted ones, and the physics gets the hollow body. False if the pack is missing (the
// lofted stand-in stays, solid).
bool applyArmoredTruck(const CarDesign& design, CarModelData& model);

// The hold, in car frame: is a point inside it (above the floor, inside the walls)?
bool insideArmoredHold(const glm::vec3& local, float margin = 0.0f);

} // namespace sandbox::vehicles
