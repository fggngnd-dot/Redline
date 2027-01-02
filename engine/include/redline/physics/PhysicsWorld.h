#pragma once
// Redline's physics: a thin layer over Jolt Physics (https://github.com/jrouwe/JoltPhysics).
//
// Jolt does the heavy lifting (rigid bodies, collision, constraints, the
// character controller, ragdolls, and later vehicles). This file sets it up
// the way the engine wants it and adds a few helpers. Game code is free to
// use Jolt directly through system() and bodies().
//
// Nothing here knows about rendering, so a future online server can run the
// exact same simulation without a window or a graphics card.

#include <Jolt/Jolt.h>

#include <Jolt/Core/JobSystemThreadPool.h>
#include <Jolt/Core/TempAllocator.h>
#include <Jolt/Physics/Body/BodyInterface.h>
#include <Jolt/Physics/Collision/Shape/Shape.h>
#include <Jolt/Physics/PhysicsSystem.h>

#include <glm/gtc/quaternion.hpp>
#include <glm/mat3x3.hpp>
#include <glm/vec3.hpp>
#include <functional>
#include <memory>
#include <unordered_map>
#include <vector>

namespace redline::physics {

// What kind of thing a body is. Decides what collides with what.
namespace Layers {
constexpr JPH::ObjectLayer Static = 0;    // the world: ground, buildings, interiors (never moves)
constexpr JPH::ObjectLayer Moving = 1;    // props and anything else that moves
constexpr JPH::ObjectLayer Ragdoll = 2;   // body parts of a ragdoll
constexpr JPH::ObjectLayer Character = 3; // the solid stand-in for a walking character (pushes props)
// Felt only by walking characters (their CharacterVirtual): a close-fitting shape round something whose own
// collision shape is looser than what's drawn (a car's bodywork: see game/src/vehicles/CarFences.h). Nothing
// else hits it: no cars, props, ragdolls, bullets or ray casts.
constexpr JPH::ObjectLayer PeopleOnly = 4;
constexpr JPH::ObjectLayer Count = 5;
} // namespace Layers

// glm <-> Jolt conversions.
inline JPH::Vec3 toJolt(const glm::vec3& v) { return JPH::Vec3(v.x, v.y, v.z); }
inline JPH::Quat toJolt(const glm::quat& q) { return JPH::Quat(q.x, q.y, q.z, q.w); }
inline glm::vec3 toGlm(JPH::Vec3Arg v) { return {v.GetX(), v.GetY(), v.GetZ()}; }
inline glm::quat toGlm(JPH::QuatArg q) { return glm::quat(q.GetW(), q.GetX(), q.GetY(), q.GetZ()); }

// Sets Jolt up (memory, type registry). Safe to call any number of times;
// PhysicsWorld and HumanoidRig call it for you.
void initializePhysics();

struct PhysicsSettings {
    unsigned maxBodies = 32768;
    unsigned maxBodyPairs = 32768;
    unsigned maxContactConstraints = 16384;
    int workerThreads = 0; // 0 = pick from the CPU core count
    glm::vec3 gravity{0.0f, -9.81f, 0.0f};
};

// Two things that hit each other hard this step (see PhysicsWorld::takeImpacts).
struct Impact {
    JPH::BodyID a, b;           // b may be the static world
    glm::vec3 point{0.0f};      // where (world)
    glm::vec3 normal{0.0f};     // from a toward b
    float speed = 0.0f;         // how fast they were closing (m/s)
    glm::vec3 relativeVelocity{0.0f}; // a's velocity minus b's at the contact, just before the hit
    glm::vec3 velocityA{0.0f}, velocityB{0.0f}; // each body's own velocity just before the hit (what loose parts carry on with)
    float massA = 0.0f, massB = 0.0f; // kg (0 = static or unknown)
};

// A car's floor running onto a ledge (the top edge of a kerb, a median, a step) this step: see
// PhysicsWorld::setSoftUnderside. Jolt doesn't push back on it; the car does (Vehicle).
struct Scrape {
    JPH::BodyID body;          // the car
    glm::vec3 point{0.0f};     // where the floor meets the edge (world)
    glm::vec3 push{0.0f};      // which way the edge pushes the car (unit, world)
    float depth = 0.0f;        // how far the floor is into it (m)
};

struct RayHit {
    bool hit = false;
    float fraction = 1.0f; // 0 at `from`, 1 at `to`
    glm::vec3 point{0.0f};
    glm::vec3 normal{0.0f, 1.0f, 0.0f};
    JPH::BodyID body;
};

// One physics simulation: all bodies, constraints and the threads that step them.
class PhysicsWorld {
public:
    explicit PhysicsWorld(const PhysicsSettings& settings = {});
    ~PhysicsWorld();
    PhysicsWorld(const PhysicsWorld&) = delete;
    PhysicsWorld& operator=(const PhysicsWorld&) = delete;

    // Advances the simulation. Use a fixed dt (e.g. 1/60 s) for stable results.
    void step(float dt);
    // Every world's step() so far, together: how many and how long (wall clock). For timing the physics in checks.
    static int stepsTaken();
    static double stepSeconds();

    JPH::PhysicsSystem& system() { return *m_system; }
    const JPH::PhysicsSystem& system() const { return *m_system; }
    JPH::BodyInterface& bodies() { return m_system->GetBodyInterface(); }
    JPH::TempAllocator& tempAllocator() { return *m_tempAllocator; }
    size_t bodyCount() const;       // every body in the world
    size_t activeBodyCount() const; // awake (moving) rigid bodies
    glm::vec3 gravity() const { return toGlm(m_system->GetGravity()); }

    // Helpers for the common cases. Bodies made here are added to the world.
    JPH::BodyID addStatic(const JPH::Shape* shape, const glm::vec3& position,
                          const glm::quat& rotation = glm::quat(1, 0, 0, 0));
    // mass <= 0 uses the shape's volume with a density of 1000 kg/m³.
    JPH::BodyID addDynamic(const JPH::Shape* shape, const glm::vec3& position, const glm::quat& rotation, float mass,
                           float friction = 0.6f, float restitution = 0.1f, JPH::ObjectLayer layer = Layers::Moving);
    // A body moved by the game, not by forces (a lift car, a sliding door):
    // pushes dynamic bodies and carries characters standing on it. Move it
    // with moveKinematic() each step so it has a velocity to carry them with.
    JPH::BodyID addKinematic(const JPH::Shape* shape, const glm::vec3& position,
                             const glm::quat& rotation = glm::quat(1, 0, 0, 0), JPH::ObjectLayer layer = Layers::Moving);
    // Sets the velocity that takes the body to `position` over the next `dt`.
    void moveKinematic(JPH::BodyID id, const glm::vec3& position, const glm::quat& rotation, float dt);
    void removeAndDestroy(JPH::BodyID id);

    // Casts a ray from `from` to `to` against the world only (Layers::Static)
    // or against everything solid (props too).
    RayHit castRay(const glm::vec3& from, const glm::vec3& to, bool staticOnly = true) const;
    // The same, against everything solid but the bodies in `ignore` (a rider's own bike).
    RayHit castRayIgnoring(const glm::vec3& from, const glm::vec3& to, const std::vector<JPH::BodyID>& ignore) const;
    // Casts a bullet's path: hits the world, props, cars and ragdolls (not
    // a walking character's capsule), skipping the bodies in `ignore` (e.g.
    // the shooter's own ragdoll).
    RayHit castBullet(const glm::vec3& from, const glm::vec3& to, const std::vector<JPH::BodyID>& ignore = {}) const;
    // Sweeps a sphere from `from` to `to` against the static world. Returns
    // how far it got (0..1) before touching something. Used to keep the
    // camera out of walls. `staticOnly` false: cars, wrecks and props count too.
    float sphereCast(const glm::vec3& from, const glm::vec3& to, float radius, bool staticOnly = true) const;

    // Collisions since the last call where something heavier than
    // `impactMinMass` (a car or a quad) hit anything at more than impactMinSpeed.
    // Cleared by the call. For crash damage and crash sounds.
    std::vector<Impact> takeImpacts();
    float impactMinMass = 200.0f;  // kg (a sport quad with its rider is ~270)
    float impactMinSpeed = 1.5f;   // m/s

    // Optional: may two bodies touch at `point`? Asked from Jolt's worker
    // threads for every new contact while the world steps, so it must be
    // quick and only read state that doesn't change during step(). Unset =
    // everything touches. (Falling building debris uses it to pass through
    // the neighbours' trim overhanging its lot.)
    std::function<bool(const JPH::Body& a, const JPH::Body& b, const glm::vec3& point)> allowContact;

    // A car's underside (`floorY`: the lowest point of its body, in its own frame). A rigid
    // floor meeting a ledge at speed is a ski ramp: the convex hull's chamfered edge turns
    // the car's speed into a climb at whatever rate it takes, and a 18 cm kerb at 180 km/h
    // threw a car 8 m up (vvslov's playtest, 12-24). A real floor and bumper lip crush and
    // scrape instead, and only the tyres climb. So while the floor slides over a ledge (low on
    // the car, not pushing it down, the car moving along rather than falling onto it, not deep in) Jolt
    // lets it through and records a Scrape; the car pushes back with a force its floor could
    // take (Vehicle::applyScrapes). Call between steps only.
    void setSoftUnderside(JPH::BodyID body, float floorY);
    void clearSoftUnderside(JPH::BodyID body);
    // The ledges `body` slid over during the last step.
    void scrapesOf(JPH::BodyID body, std::vector<Scrape>& out) const;

    // Call after adding a lot of static bodies at once (e.g. at load time).
    void optimizeBroadPhase() { m_system->OptimizeBroadPhase(); }

private:
    struct Filters;
    class ImpactListener;
    std::unique_ptr<ImpactListener> m_impacts;
    std::unordered_map<uint32_t, float> m_undersides; // body id -> its floor height (setSoftUnderside)
    std::unique_ptr<Filters> m_filters;
    std::unique_ptr<JPH::TempAllocatorImpl> m_tempAllocator;
    std::unique_ptr<JPH::JobSystemThreadPool> m_jobs;
    std::unique_ptr<JPH::PhysicsSystem> m_system;
};

} // namespace redline::physics
