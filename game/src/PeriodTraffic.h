#pragma once
// Life on old Shy Town's streets, where today's traffic would be wrong: the
// streetcars on the car lines (horse cars in 1871), the motor cars and trucks
// of the 1920s, delivery wagons and carriages behind their horses, and the
// cars parked at the kerbs in 1926. Our own designs after period photographs
// (Chicago Surface Lines' red cars, the Model T-era tourer and sedan, the
// box wagon and the buggy), built here in code.
//
// Nothing is simulated far away: each one keeps a timetable along its street,
// so where it is is a function of the game clock, the same for every street
// and every frame. Every street runs like a policeman's crossing: the
// streets along X move for half the cycle while those along Z wait at
// mid-block, then the other way, one block a turn. Near Teo each has a
// kinematic body, so a car hits it and he can't walk through it.

#include "World.h"

#include <redline/Mesh.h>
#include <redline/Renderer.h>

#include <Jolt/Jolt.h>
#include <Jolt/Physics/Body/BodyID.h>

#include <memory>
#include <unordered_map>
#include <vector>

namespace redline::physics {
class PhysicsWorld;
}

namespace sandbox {

// Mounted: a policeman of the mounted squad (Chicago's from 1906) walking his horse along the street.
enum class PeriodKind : uint8_t { Streetcar, HorseCar, Tourer, Sedan, Truck, Wagon, Carriage, Mounted, Count };

struct PeriodMover {
    PeriodKind kind = PeriodKind::Wagon;
    glm::vec3 position{0.0f}; // on the road, under its middle (a horse's team ahead of that: see periodHalfExtents)
    float yaw = 0.0f;         // the way it faces (0 = +Z)
    float speed = 0.0f;       // m/s
    float travelled = 0.0f;   // metres along its street (wheels and hooves go round by it)
    uint64_t id = 0;
    uint32_t paint = 0;
    bool parked = false;
};

// Does this world's street life come from here (Shy Town in a year before today's traffic, 1 to 1949)?
bool periodStreetLife(const World& world);

// Everything moving or parked on the streets within `radius` of `centre`, `seconds` into the game (Simulation::time).
void periodMovers(const World& world, glm::vec2 centre, float radius, double seconds, std::vector<PeriodMover>& out);

// May someone on foot cross a road running along X (or along Z) now? While its traffic stands: the period
// streets go by the crossing's cycle, not today's lights, so the walkers gather at the corner and go together.
bool periodWalk(const World& world, bool crossingRoadAlongX, double seconds);

// Half its size, horse included: a box centred over position + (0, half.y, 0) + forward * offset.
glm::vec3 periodHalfExtents(PeriodKind kind, float* forwardOffset = nullptr);

// Where a 1920s traffic officer stands: the middle of each downtown crossing on a car line (Shy Town, 1915-1949).
std::vector<glm::vec2> trafficPosts(const World& world, glm::vec2 centre, float radius);

class PeriodTraffic {
public:
    void load(); // the meshes (needs the renderer)
    // Before each physics step: bodies for those near `focus`.
    void step(const World& world, redline::physics::PhysicsWorld& physics, glm::vec3 focus, double seconds, float dt);
    // Takes every body out (a new world, or leaving the past).
    void clear(redline::physics::PhysicsWorld& physics);
    void draw(const World& world, glm::vec3 focus, double seconds, bool lights, std::vector<redline::MeshInstance>& out) const;
    size_t bodies() const { return m_bodies.size(); }

    static constexpr float kDrawRadius = 420.0f, kBodyRadius = 70.0f;

private:
    struct Meshes;
    std::shared_ptr<Meshes> m_meshes;
    const World* m_world = nullptr;
    std::unordered_map<uint64_t, JPH::BodyID> m_bodies;
    std::vector<PeriodMover> m_scratch;
};

} // namespace sandbox
