#pragma once
// Things that join one vehicle to another, or ride inside one.
//
// FifthWheel: a semi-trailer's kingpin locked into the tractor's fifth wheel.
// A real fifth wheel is a greased plate on a rocker: the trailer swings freely
// left and right (that's how a rig turns, and how it jackknifes), rocks
// fore and aft about 15 degrees (ramps and dips), and has only a few degrees of
// side-to-side lash before the plate takes the load. So once a loaded trailer
// starts to roll in a corner, it drags the tractor over with it: the classic
// rollover of a rig taken too fast round a ramp.
//
// TankSlosh: the liquid in a part-filled tank, as the textbook pendulum model
// (one sloshing mass on a spring and a damper, the rest moving with the tank).
// A tanker's load surges across in a turn and comes back a beat later, which is
// what tips tankers at lower speeds than dry vans.

#include "redline/physics/PhysicsWorld.h"
#include "redline/physics/Vehicle.h"

#include <Jolt/Physics/Collision/GroupFilterTable.h>
#include <Jolt/Physics/Constraints/SixDOFConstraint.h>

#include <glm/gtc/quaternion.hpp>
#include <glm/vec3.hpp>

namespace redline::physics {

// A rig's collision group: sub-groups 0, 1, 2... the tractor and what it pulls in line, this one for whoever walks
// about inside any of them (vehicles/WalkIn.cpp).
constexpr JPH::CollisionGroup::SubGroupID kRiderSubGroup = 7;

class FifthWheel {
public:
    // Couples `trailer` to `tractor` at the world point `kingpin` (both bodies
    // already where they should be). Angles in degrees: how far the trailer may
    // pitch against the tractor (the plate's rocker) and roll (the lash).
    // Both vehicles must outlive it.
    // pin: where the trailer's kingpin is just now, if not at `kingpin` (a trailer standing a little high on its
    // legs): the joint draws it onto the plate as the legs wind up, instead of holding the gap for good.
    FifthWheel(PhysicsWorld& world, Vehicle& tractor, Vehicle& trailer, const glm::vec3& kingpin,
               float pitchDegrees = 15.0f, float rollDegrees = 3.0f, const glm::vec3* pin = nullptr);
    ~FifthWheel();
    FifthWheel(const FifthWheel&) = delete;
    FifthWheel& operator=(const FifthWheel&) = delete;

    // The trailer's heading against the tractor's, radians (+ = trailer swung
    // toward the tractor's left). Past about 60 degrees the rig is jackknifed.
    float articulation() const;
    // How far the trailer leans against the tractor about its length, radians.
    float relativeRoll() const;
    JPH::BodyID tractor() const { return m_tractor; }
    JPH::BodyID trailer() const { return m_trailer; }

private:
    PhysicsWorld& m_world;
    Vehicle& m_tractorVehicle;
    Vehicle& m_trailerVehicle;
    JPH::BodyID m_tractor, m_trailer;
    JPH::Ref<JPH::SixDOFConstraint> m_joint;
    JPH::Ref<JPH::GroupFilterTable> m_filter; // the tractor's deck and the trailer's nose don't collide
};

// A tractor backing under a trailer: the plate runs in under the trailer's nose before the jaws close,
// so for that while the two bodies (and the tractor's tyres) don't find each other. `pass` false puts
// them back as any two cars (unless a FifthWheel holds them by then: it has its own group).
void letPassUnder(PhysicsWorld& world, Vehicle& tractor, Vehicle& trailer, bool pass);

class TankSlosh {
public:
    // `liquidMass`: the load (kg). `fill`: 0..1 of the tank's depth. `width`:
    // inside width of the tank (m). `centre`: the tank's middle in the body's frame.
    TankSlosh(float liquidMass, float fill, float width, const glm::vec3& centre);
    // Each physics step, before the step: moves the sloshing mass and puts its
    // push on the body (the body's mass already includes the whole load).
    void update(PhysicsWorld& world, JPH::BodyID body, float dt);
    float offset() const { return m_x; }          // m, + toward the body's left (+X)
    float sloshingMass() const { return m_mass; } // kg
    float frequency() const { return m_omega / 6.2831853f; } // Hz

private:
    float m_mass = 0.0f;     // the part that sloshes
    float m_omega = 1.0f;    // rad/s
    float m_zeta = 0.05f;
    float m_limit = 0.5f;    // most the sloshing mass can shift (the tank wall)
    glm::vec3 m_centre{0.0f};
    float m_x = 0.0f, m_v = 0.0f;
    glm::vec3 m_lastVelocity{0.0f};
    bool m_primed = false;
};

} // namespace redline::physics
