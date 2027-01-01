#pragma once
// A close-fitting shape round each car's drawn bodywork, felt only by people walking (Layers::PeopleOnly).
//
// A car's own collision shape (CarModelData::physics.hullPoints) is what it crashes, rolls and is pushed with,
// and it sits a little inside the drawn body: 5-9 cm inside most noses, up to 0.2 m inside some sides, and so
// low on the quads and the trike that a walker steps right over them. Walkers stopped at it, with their legs
// striding on into the paint (vvslov's 12-25 showroom playtest). This leaves that shape, and so handling,
// crashes and getting in and out, exactly as they are, and adds a second one for walkers only: the outline of
// the drawn body (and its wheels) from just above the ground to 0.75 m above the lowest point of the body,
// standing upright round the car. Only cars near the player that are standing still or crawling have one, so
// it costs a few distance checks a step and a handful of bodies at most.

#include <redline/physics/PhysicsWorld.h>

#include <Jolt/Jolt.h>
#include <Jolt/Physics/Body/BodyID.h>
#include <Jolt/Physics/Collision/Shape/Shape.h>

#include <glm/glm.hpp>

#include <memory>
#include <unordered_map>
#include <vector>

namespace sandbox {

struct Car;
struct CarModelData;

class CarFences {
public:
    explicit CarFences(redline::physics::PhysicsWorld& physics);
    ~CarFences();

    static constexpr float kRange = 12.0f;      // m from the walker to the car: closer ones get a fence
    static constexpr float kMaxSpeed = 1.5f;    // m/s: a car going faster is met by its own shape alone
    static constexpr float kHeight = 0.75f;     // above the body's lowest point
    // Once a step, before the walkers move: fences round the still cars within kRange of `walker` (the
    // player's feet), following each car; none round `skip` (the player's own car) or round a car the walker
    // stands inside the outline of (just got out of it, or teleported into it: it waits until they're clear).
    void step(const std::vector<std::unique_ptr<Car>>& cars, const std::vector<CarModelData>& models, const glm::vec3& walker,
              const Car* skip, float dt);
    void clear();
    size_t count() const { return m_fences.size(); }
    // The fence round this car (invalid: none just now). A walker stepping into a walk-in vehicle's doorway passes it.
    JPH::BodyID fenceOf(uint32_t car) const
    {
        const auto it = m_fences.find(car);
        return it == m_fences.end() ? JPH::BodyID() : it->second;
    }

    // A model's outline (car frame, x and z, counter-clockwise) and the fence's bottom and top (car frame y).
    // Empty while the model's meshes aren't in memory (a supercar's lazy pack).
    struct Outline {
        std::vector<glm::vec2> points;
        float bottom = 0.0f, top = 0.0f;
        int packVersion = -1;
        JPH::RefConst<JPH::Shape> shape;
    };
    const Outline& outline(int model, const CarModelData& md);

private:
    redline::physics::PhysicsWorld& m_physics;
    std::unordered_map<int, Outline> m_outlines;   // per model
    std::unordered_map<uint32_t, JPH::BodyID> m_fences; // per car id
};

} // namespace sandbox
