#pragma once
// Shy Town's lakefront before the fire: the timber piers at the river's mouth
// (a lighthouse at the end of the north one), wharves along the shore, and the
// lake schooners of the 1860s and 70s, moored at them, at anchor off the
// harbour and a few under sail along the shore. Our own designs after period
// engravings and photographs of the Chicago harbour (the two-masted
// fore-and-aft schooner of the Great Lakes trade, about 40 m on deck).
// Built here in code.

#include "World.h"

#include <redline/Mesh.h>
#include <redline/Renderer.h>

#include <Jolt/Jolt.h>
#include <Jolt/Physics/Body/BodyID.h>

#include <memory>
#include <vector>

namespace redline::physics {
class PhysicsWorld;
}

namespace sandbox {

// Does this world's lakefront get the old harbour (Shy Town before 1885)?
bool periodHarbour(const World& world);

struct HarbourPier {
    glm::vec2 from{0.0f}, to{0.0f}; // from the shore out into the lake
    float halfWidth = 4.0f;
    bool light = false;             // a lighthouse at its end
};
struct HarbourShip {
    glm::vec2 position{0.0f};
    float yaw = 0.0f;        // the way the bow points (0 = +Z)
    bool underSail = false;  // moving along the shore: `position` is where it is at time 0
    glm::vec2 heading{0.0f}; // under sail: its course (unit)
    uint64_t seed = 0;
};
// A lumber pile in a yard on the river bank (Shy Town was the lumber market of the lakes), or a shed.
struct HarbourYardThing {
    glm::vec2 position{0.0f};
    float yaw = 0.0f;
    glm::vec3 halfSize{0.0f}; // across, high, along
    bool shed = false;
    uint64_t seed = 0;
};
// A building on the river bank: a warehouse, a grain elevator, a freight car on a siding.
enum class HarbourBuildingKind : uint8_t { Warehouse, Elevator, FreightCar };
struct HarbourBuilding {
    HarbourBuildingKind kind = HarbourBuildingKind::Warehouse;
    glm::vec2 position{0.0f};
    float yaw = 0.0f;         // its long way (local z)
    glm::vec3 halfSize{0.0f}; // across, high, along
    uint64_t seed = 0;
};
struct Harbour {
    glm::vec2 mouth{0.0f}, out{0.0f}; // the river's mouth, and the way out into the lake
    std::vector<HarbourPier> piers;
    std::vector<HarbourShip> ships;
    std::vector<HarbourYardThing> yards;
    std::vector<glm::vec4> yardGround; // each yard's trodden ground (x0, z0, x1, z1)
    std::vector<HarbourBuilding> buildings;
    std::vector<std::pair<glm::vec2, glm::vec2>> sidings; // railway track along the warehouses (from, to)
    bool valid() const { return !piers.empty(); }
};

// Where it all goes (empty if the world has no river mouth on the lake).
Harbour planHarbour(const World& world);
// Where a ship under sail is `seconds` into the game (and the way it faces).
glm::vec2 shipAt(const HarbourShip& ship, double seconds, float* yaw);

class PeriodHarbour {
public:
    void load(); // the ships' meshes (needs the renderer)
    // A new world: plan and build its piers (and their bodies), or take them away.
    void setWorld(const World& world, redline::physics::PhysicsWorld& physics);
    void draw(glm::vec3 focus, double seconds, std::vector<redline::MeshInstance>& out) const;
    const Harbour& harbour() const { return m_harbour; }

private:
    const World* m_world = nullptr;
    Harbour m_harbour;
    std::unique_ptr<redline::Mesh> m_piers;
    std::vector<std::unique_ptr<redline::Mesh>> m_ships; // [0..2] furled, [3] under sail
    std::vector<JPH::BodyID> m_bodies;
};

} // namespace sandbox
