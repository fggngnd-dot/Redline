#pragma once
// Lockjaw Armored Transport's cash trucks on the streets (GemProject G2).
//
// Every armored truck in the world (vehicles/ArmoredTruck.h: vvslov's truck) has a pair of
// swing-clear rear doors and a hold full of cash: ATM cassettes on the shelves, sealed
// pickup bags on the top shelf, canvas bags of quarters on the floor. While the doors are
// shut the cargo is just a list (nothing to simulate in a moving steel box); once they
// swing open it's real loot (valuables/LootSystem.h) lying where it was stowed, on the
// truck's own floor and shelves, in the loot physics: climb in and take it, or watch it
// slide out of the back if the truck pulls away with the doors open.
//
// The doors are locked: the crew carries the keys. A blast at the back (anything that goes
// bang within a few metres: Simulation's explosions) blows them open, swinging, bent for
// good, and throws what was stacked by them out onto the road.
//
// The fleet: a couple of Lockjaw trucks run between the banks near the player (the map's
// bank branches), stopping at each for the crew's call, then moving on.

#include "valuables/LootSystem.h"
#include "vehicles/ArmoredTruck.h"

#include <glm/gtc/quaternion.hpp>
#include <glm/vec3.hpp>

#include <cstdint>
#include <string>
#include <vector>

namespace sandbox {
class Simulation;
struct Car;
class World;
} // namespace sandbox

namespace sandbox::heists {

struct ArmoredInput {
    bool onFoot = false;
    glm::vec3 feet{0.0f};
    glm::vec3 viewDir{0.0f, 0.0f, -1.0f};
    bool use = false;            // E pressed (and nothing else wanted it)
};

struct ArmoredBlast {
    glm::vec3 position{0.0f};
    float radius = 0.0f, strength = 0.0f;
};

// What's in a hold.
struct CargoPiece {
    int kind = -1;               // catalogue kind
    glm::vec3 local{0.0f};       // car frame, resting
    glm::quat rotation{1.0f, 0.0f, 0.0f, 0.0f};
    uint32_t loot = 0;           // its LootSystem id while it's real (0: stowed)
};

struct ArmoredTruckState {
    uint32_t key = 0;            // the traffic agent's id, or the car's (when nobody drives it)
    const Car* car = nullptr;    // while it's a physics car
    int fleet = 214;             // the number on its doors and roof
    float angle[2] = {0.0f, 0.0f};   // each door's swing (0 shut .. armored::kOpenAngle)
    float target[2] = {0.0f, 0.0f};
    float speed[2] = {0.0f, 0.0f};   // rad/s (a blown door flies, a hand-swung one doesn't)
    bool locked = true;
    bool blown = false;          // bent open for good
    vehicles::ArmoredDoors shape = vehicles::ArmoredDoors::Shut; // what the physics body has now
    std::vector<CargoPiece> cargo;
    long long cargoValue = 0;
    float seen = 0.0f;           // seconds since it was last a car or an agent
};

class ArmoredTrucks {
public:
    explicit ArmoredTrucks(valuables::Catalogue& catalogue);

    // The truck's catalogue model (-1: none).
    int model() const { return m_model; }

    // Puts a parked truck down (for the checks, the dev menu and --armored-truck): engine off,
    // a full hold. Returns the car.
    Car* spawnParked(Simulation& sim, const glm::vec3& position, float yaw, bool unlocked = false);

    // Where a truck would double-park nearest `near`: the near lane of the closest street face,
    // facing the way that lane drives. False if there's no street within ~80 m.
    static bool kerbSpot(const World& world, glm::vec2 near, glm::vec3& at, float& yaw);

    // Every frame (game time). `blasts`: what went off since the last call.
    void update(float dt, Simulation& sim, valuables::LootSystem& loot, const ArmoredInput& in,
                const std::vector<ArmoredBlast>& blasts);

    // Opens (or shuts) a truck's rear doors as a person would (unlocked or not: the crew,
    // the checks). False if it's moving.
    bool setDoors(ArmoredTruckState& t, bool open, valuables::LootSystem& loot);
    // The blast's effect on its own (the checks).
    void blowDoors(ArmoredTruckState& t, valuables::LootSystem& loot, const glm::vec3& from, float strength);

    const std::vector<ArmoredTruckState>& trucks() const { return m_trucks; }
    std::vector<ArmoredTruckState>& trucks() { return m_trucks; }
    ArmoredTruckState* stateFor(const Car* car);

    // The rear-door prompt (empty: none), and a line under it.
    const std::string& prompt() const { return m_prompt; }
    const std::string& detail() const { return m_detail; }
    // Something to tell the player once (doors locked, blown...), and its age.
    const std::string& message() const { return m_message; }

    // The fleet (runs between banks): off in the checks and at the start of a mission.
    bool fleet = true;
    int fleetSize = 2;

private:
    void fillCargo(ArmoredTruckState& t, uint32_t seed);
    void materialise(ArmoredTruckState& t, valuables::LootSystem& loot, const glm::vec3& blastFrom = glm::vec3(0.0f),
                     float blast = 0.0f);
    void stow(ArmoredTruckState& t, valuables::LootSystem& loot);
    void runFleet(float dt, Simulation& sim);

    valuables::Catalogue& m_catalogue;
    int m_model = -1;
    std::vector<ArmoredTruckState> m_trucks;
    std::string m_prompt, m_detail, m_message;
    float m_messageAge = 1e9f;
    // The fleet's runs: which agent, the banks it has to call at, and the stop it's at.
    struct Run {
        uint32_t agent = 0;
        std::vector<glm::vec2> stops;
        size_t next = 0;
        float waited = 0.0f;
        bool leaving = false;
    };
    std::vector<Run> m_runs;
    float m_fleetClock = 0.0f;
    uint32_t m_rng = 0x10c4a7u;
};

} // namespace sandbox::heists
