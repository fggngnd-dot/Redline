#pragma once
// The vehicle showroom: a dev test hall that isn't on the map. Every vehicle in the game stands in it at once,
// row by row by class (CarDesign::vehicleClass), each one real and drivable, with room to drive round them.
// It hangs high over open water in Lake Kaskaw, out of sight: nothing of it is drawn or solid until it's opened
// (the dev menu's "Go to the vehicle showroom"), and closing it takes the hall and its vehicles away again.
// The rows are laid out from the catalogue when it opens, so new vehicles show up in it by themselves and the
// hall grows to fit them (big ones get deeper rows and a higher roof).

#include "CarModels.h"

#include <redline/Mesh.h>
#include <redline/Renderer.h>

#include <Jolt/Jolt.h>
#include <Jolt/Physics/Body/BodyID.h>

#include <memory>
#include <string>
#include <vector>

namespace sandbox {
class Simulation;
}

namespace sandbox::showroom {

// One vehicle's place on the floor.
struct ShowroomSlot {
    bool bike = false; // a bikeCatalogue() model (bicycles, scooters, motorbikes), else carCatalogue()
    int model = 0;
    glm::vec3 position{0.0f}; // on the floor
    float yaw = 0.0f;         // 0 = nose +Z
};
// A row of one class (a class with more than fits across the hall takes several rows).
struct ShowroomRow {
    std::string name; // "Supercars", "Bicycles & motorbikes"
    VehicleClass vehicleClass = VehicleClass::None; // None for the bikes' row
    float z0 = 0.0f, z1 = 0.0f;  // the row's depth (hall frame)
    float x0 = 0.0f, x1 = 0.0f;  // where its first vehicle starts and its last ends (hall frame)
    size_t count = 0;            // its places: slots[first .. first + count) in the layout's order
    glm::vec3 colour{1.0f};      // the floor stripe in front of it
};
// The layout, worked out from the catalogues alone (no world, no renderer: the checks read it too).
struct ShowroomLayout {
    std::vector<ShowroomSlot> slots;
    std::vector<ShowroomRow> rows;
    glm::vec3 size{0.0f}; // inside the walls: width (x), height, depth (z); the hall's corner is at (0, 0, 0)
};
ShowroomLayout layoutShowroom();

class VehicleShowroom {
public:
    VehicleShowroom();
    ~VehicleShowroom();

    bool isOpen() const { return m_open; }
    // Builds the hall where the world has open water, its walls and floor, and every vehicle in its place.
    // Returns how many vehicles stand in it.
    int open(Simulation& sim);
    // Takes the vehicles and the hall away (not the one the player is in: that one stays theirs).
    void close(Simulation& sim);
    // Every vehicle back in its place, as new (any that was driven off, crashed or blown up).
    int reset(Simulation& sim);

    bool contains(const glm::vec3& p) const; // inside the hall (world)
    // Where to stand: by the doors at the front, looking down the rows.
    glm::vec3 entrance() const;
    float entranceYaw() const; // radians, as Player::yaw (0 = +Z)
    // In front of the row of this class (false: no such row). `name` = a row's name.
    bool rowSpot(const std::string& name, glm::vec3& at, float& yaw) const;
    const ShowroomLayout& layout() const { return m_layout; }
    glm::vec3 origin() const { return m_origin; }

    void draw(const glm::vec3& camera, std::vector<redline::MeshInstance>& out, std::vector<redline::LocalLight>& lights,
              std::vector<redline::IndoorVolume>& rooms) const;

private:
    void spawnAll(Simulation& sim);
    void removeAll(Simulation& sim);

    bool m_open = false;
    glm::vec3 m_origin{0.0f}; // the hall's corner (world): floor level
    ShowroomLayout m_layout;
    redline::MeshData m_hallData;                 // built on open (no renderer needed: the checks open it too)
    mutable std::unique_ptr<redline::Mesh> m_hall; // uploaded the first time it's drawn
    std::vector<JPH::BodyID> m_bodies;
    std::vector<uint32_t> m_cars;  // car ids
    std::vector<uint32_t> m_bikes; // bike ids
    std::vector<glm::vec3> m_lamps; // ceiling lamps (world)
};

} // namespace sandbox::showroom
