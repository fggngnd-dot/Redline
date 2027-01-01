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
    bool bike = false; // a bikeCatalogue() model (bicycles, scooters, motorbikes)
    bool boat = false; // a water::boatCatalogue() model: on show only, standing on a cradle (no water in here)
    int model = 0;     // else a carCatalogue() model
    glm::vec3 position{0.0f}; // on the floor (a boat: its hull frame's origin, up on the cradle)
    float yaw = 0.0f;         // 0 = nose +Z
    std::string name;         // on its plaque, as the dev menu lists it ("Halden Brawler")
    std::string detail;       // the plaque's second line: its class or style
    float plaqueX = 0.0f, plaqueZ = 0.0f; // where the plaque stands, in the aisle in front of it (hall frame)
    float plaqueWidth = 1.0f;
    glm::vec3 plaqueColour{1.0f};         // its row's colour, on a strip along the plate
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
    // A boat's footprint across (x) and along (z) on the floor, and its hull frame's lowest and highest point.
    struct BoatSize {
        float width = 0.0f, length = 0.0f, keel = 0.0f, top = 0.0f;
        glm::vec2 centre{0.0f}; // the footprint's middle in the hull frame (x, z)
        // Where the cradle meets the hull, at its two stations (aft, fore; hull frame heights): under the keel
        // (or a catamaran's bridge deck), and under the bilges at the pads, `arm` out to each side.
        float keelAt[2] = {0.0f, 0.0f}, bilgeAt[2] = {0.0f, 0.0f};
        float arm = 0.0f;
        float stationZ[2] = {0.0f, 0.0f}; // the stations along the hull frame's z
    };
    std::vector<BoatSize> boatSizes; // per boatCatalogue() model
    glm::vec3 size{0.0f}; // inside the walls: width (x), height, depth (z); the hall's corner is at (0, 0, 0)
};
ShowroomLayout layoutShowroom();

class VehicleShowroom {
public:
    VehicleShowroom();
    ~VehicleShowroom();

    bool isOpen() const { return m_open; }
    // Builds the hall where the world has open water, its walls and floor, and the boats on their cradles.
    // Returns how many vehicles have a place in it (boats included). The cars and bikes come with update():
    // only the ones whose places are near the player stand there for real, and they arrive a couple a frame,
    // their packs read ahead on a worker (all 180 at once hitched 9.4 s and filled an 8 GB card, 12-25).
    int open(Simulation& sim);
    // Once a frame while open: brings in the vehicles whose places are within kNear of `focus` (the player),
    // at most kPerFrame of them, and takes away the ones further than kFar (never the player's own).
    void update(Simulation& sim, const glm::vec3& focus);
    // Everything within `radius` of `focus` in its place now, packs read on this thread (a still, the checks).
    void fill(Simulation& sim, const glm::vec3& focus, float radius);
    static constexpr float kNear = 75.0f, kFar = 100.0f; // m, from the player to a place
    static constexpr int kPerFrame = 2;
    int standing() const; // how many real cars and bikes stand in it now
    // Takes the vehicles and the hall away (not the one the player is in: that one stays theirs).
    void close(Simulation& sim);
    // Every vehicle back in its place, as new (any that was driven off, crashed or blown up): they come back with
    // update() (or fill()). Returns how many places there are.
    int reset(Simulation& sim);

    bool contains(const glm::vec3& p) const; // inside the hall (world)
    // Where to stand: by the doors at the front, looking down the rows.
    glm::vec3 entrance() const;
    float entranceYaw() const; // radians, as Player::yaw (0 = +Z)
    // In front of the row of this class (false: no such row). `name` = a row's name.
    bool rowSpot(const std::string& name, glm::vec3& at, float& yaw) const;
    const ShowroomLayout& layout() const { return m_layout; }
    // The boats on show (world): hull frame origin and turn, per boatCatalogue() model, for the game to draw.
    struct BoatOnShow {
        int model;
        glm::vec3 position;
        float yaw;
    };
    std::vector<BoatOnShow> boatsOnShow() const;
    static constexpr float kCradle = 1.1f; // a boat's keel stands this high off the floor on its cradle
    glm::vec3 origin() const { return m_origin; }

    void draw(const glm::vec3& camera, std::vector<redline::MeshInstance>& out, std::vector<redline::LocalLight>& lights,
              std::vector<redline::IndoorVolume>& rooms) const;

private:
    bool spawnSlot(Simulation& sim, size_t slot);
    void removeSlot(Simulation& sim, size_t slot);
    void removeAll(Simulation& sim);
    float slotDistance(size_t slot, const glm::vec3& focus) const;

    bool m_open = false;
    glm::vec3 m_origin{0.0f}; // the hall's corner (world): floor level
    ShowroomLayout m_layout;
    redline::MeshData m_hallData;                 // built on open (no renderer needed: the checks open it too)
    mutable std::unique_ptr<redline::Mesh> m_hall; // uploaded the first time it's drawn
    std::vector<JPH::BodyID> m_bodies;
    std::vector<uint32_t> m_ids;   // per slot: the car or bike standing there now (0: none)
    int m_boats = 0;               // boats on their cradles (drawn by the game from layout().slots)
    std::vector<glm::vec3> m_lamps; // ceiling lamps (world)
};

} // namespace sandbox::showroom
