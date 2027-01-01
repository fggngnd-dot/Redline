#pragma once
// Moves a walking character through the physics world: walls stop it,
// kerbs and stairs are stepped up, slopes are walked, and props get pushed.
// Built on Jolt's CharacterVirtual.

#include "redline/physics/PhysicsWorld.h"

#include <Jolt/Physics/Character/CharacterVirtual.h>

#include <glm/vec3.hpp>
#include <memory>
#include <vector>

namespace redline::physics {

struct CharacterSettings {
    float height = 1.78f;        // metres, head to toe
    float radius = 0.28f;
    float mass = 75.0f;          // kg (how hard it pushes props)
    float maxSlopeDegrees = 50.0f;
    float stepHeight = 0.45f;    // tallest step it walks up without jumping
    float pushStrength = 600.0f; // newtons
};

class CharacterController : private JPH::CharacterContactListener {
public:
    CharacterController(PhysicsWorld& world, const CharacterSettings& settings, const glm::vec3& feet);
    ~CharacterController() override;
    CharacterController(const CharacterController&) = delete;
    CharacterController& operator=(const CharacterController&) = delete;

    // Moves for one step. `velocity` is what the character wants to do this
    // step (including gravity); call velocity() afterwards for what happened.
    void update(float dt, const glm::vec3& velocity);

    glm::vec3 position() const;  // the feet
    glm::vec3 velocity() const;
    glm::vec3 groundVelocity() const; // what it stands on is moving at
    JPH::BodyID groundBody() const;   // what it stands on (invalid in the air)
    bool onGround() const;
    bool onSteepGround() const;
    void teleport(const glm::vec3& feet);
    // Already moving (stepping onto a moving deck): the speed it carries.
    void setVelocity(const glm::vec3& v);
    // While ragdolled, the controller waits out of the way (and out of the
    // way of props), then comes back with teleport().
    void park(const glm::vec3& near);

    // The strongest blow from something heavy and fast this step (kg * m/s), and where it came from.
    float lastHitMomentum() const { return m_hitMomentum; }
    glm::vec3 lastHitDirection() const { return m_hitDirection; }

    const CharacterSettings& settings() const { return m_settings; }
    // Moves the feet to `feet` keeping the velocity (carried along by what it stands in: an aircraft's cabin
    // set onto the aircraft each step).
    void shift(const glm::vec3& feet);
    // Bodies it walks through (an aircraft's outer hull while inside its cabin). Empty: none.
    void setIgnored(std::vector<JPH::BodyID> bodies) { m_ignored = std::move(bodies); }
    const std::vector<JPH::BodyID>& ignored() const { return m_ignored; }
    // Makes the capsule this tall (head to toe, from the feet up; settings().height is the standing height).
    // false, and no change, when the taller shape would not fit where it stands (no room above the head).
    bool setHeight(float height);
    float height() const { return m_height; }
    // The thinner rigid copy that bodies bump into (invalid if there's none).
    JPH::BodyID innerBody() const;
    // Narrows (or widens back) the capsule: a person turns their shoulders to pass down an aircraft's aisle.
    // Widening waits (returns false) while the wider capsule would sink into something.
    bool setRadius(float radius);
    float radius() const { return m_radius; }

private:
    void OnContactAdded(const JPH::CharacterVirtual* character, const JPH::CharacterContact& contact,
                        JPH::CharacterContactSettings& io) override;

    PhysicsWorld& m_world;
    CharacterSettings m_settings;
    JPH::Ref<JPH::CharacterVirtual> m_character;
    float m_hitMomentum = 0.0f;
    float m_height = 0.0f;
    glm::vec3 m_hitDirection{0.0f};
    std::vector<JPH::BodyID> m_ignored;
    float m_radius = 0.0f;
};

} // namespace redline::physics
