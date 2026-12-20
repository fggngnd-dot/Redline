#pragma once
// Street furniture that cars knock over: parking meters, newspaper boxes,
// bike racks, mailboxes, trash cans, benches, payphones, pallets, hydrants
// and (hit hard enough) lamp posts. Until a car reaches one it's the shared
// instanced model with (for the solid kinds) a box in the chunk's collision.
// A car that drives into its footprint fast enough for that kind snaps it
// off its base: the prop leaves the chunk's collision and the drawn street,
// and becomes a loose Jolt body thrown along with the car. Once it lies
// still it gives up its body (so dozens can lie about without costing the
// physics) and stays drawn where it came to rest. The city puts each one
// back when nobody has been near it for a while.
//
// Not saved: a reload puts the street back as it was.

#include "StreetProps.h"

#include <redline/physics/PhysicsWorld.h>

#include <glm/gtc/quaternion.hpp>
#include <glm/vec3.hpp>

#include <map>
#include <memory>
#include <vector>

namespace sandbox {
class World;
}

namespace sandbox::destruction {

// Something that can knock props over: a car's box in the world.
struct PropKnocker {
    glm::vec3 position{0.0f};          // the car's origin (ground under it)
    glm::quat rotation{1, 0, 0, 0};
    glm::vec3 velocity{0.0f};
    glm::vec3 halfExtents{0.95f, 0.75f, 2.3f}; // x across, y up (from the ground), z along
    float centreZ = 0.0f;              // the box's middle along the car (its own z)
    float mass = 1500.0f;
};

struct KnockedProp {
    StreetProp prop;
    JPH::BodyID body;                  // invalid once it's lying still
    glm::vec3 position{0.0f};          // where the prop's base point is now
    glm::quat rotation{1, 0, 0, 0};
    glm::vec3 centreOffset{0.0f};      // body centre from the base, in the prop's frame
    float still = 0.0f;                // seconds moving slowly
    float unseen = 0.0f;               // seconds with nobody near
    float age = 0.0f;
};

// A prop knocked loose this step (for sounds and the hydrant's water).
struct PropKnockEvent {
    StreetPropKind kind;
    glm::vec3 position{0.0f};
    float speed = 0.0f;
};

class PropKnocks {
public:
    PropKnocks(std::shared_ptr<const World> world, redline::physics::PhysicsWorld& physics);
    ~PropKnocks();

    // The slowest car that snaps each kind off (m/s); <= 0: it never goes.
    static float breakSpeed(StreetPropKind kind);
    static constexpr int kMaxLoose = 40;          // bodies flying at once; past it the oldest settle where they are
    static constexpr float kPutBackAfter = 600.0f; // s with nobody within kOutOfSight
    static constexpr float kOutOfSight = 120.0f;

    // Checks every knocker against the props round it, knocks over what it
    // hits, settles what's come to rest, puts back what's been forgotten.
    void step(float dt, const std::vector<PropKnocker>& knockers, const glm::vec3& viewer);
    // Chunks whose collision must be built again (a solid prop came off, or went back).
    std::vector<glm::ivec2> takeCollisionRebuilds();
    std::vector<PropKnockEvent> takeEvents();
    const std::vector<KnockedProp>& knocked() const { return m_knocked; }
    // Hydrants sheared off: the main pours straight up out of each stub
    // until the city puts the hydrant back (base positions).
    std::vector<glm::vec3> gushers() const;
    void clear(); // everything back on its base (bodies removed; collision rebuilt)
    // Knocks over every knockable prop within `radius` of `point` as if a car
    // going at `velocity` had hit it (dev menu, --knock-props). Returns how many.
    int knockNear(const glm::vec3& point, float radius, const glm::vec3& velocity);

private:
    void knock(const StreetProp& p, const PropKnocker& k);
    void putBack(size_t index);
    const std::vector<StreetProp>& block(int bx, int bz);

    std::shared_ptr<const World> m_world;
    redline::physics::PhysicsWorld& m_physics;
    std::map<std::pair<int, int>, std::vector<StreetProp>> m_blocks;
    std::vector<KnockedProp> m_knocked;
    std::vector<glm::ivec2> m_rebuilds;
    std::vector<PropKnockEvent> m_events;
    uint32_t m_seed = 0x5EED1234u;
};

} // namespace sandbox::destruction
