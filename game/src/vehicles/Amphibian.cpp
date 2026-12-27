#include "vehicles/Amphibian.h"

#include "redline/physics/PhysicsWorld.h"
#include "redline/physics/Vehicle.h"

#include <Jolt/Physics/Body/BodyInterface.h>

#include <glm/geometric.hpp>
#include <glm/gtc/constants.hpp>
#include <glm/mat3x3.hpp>

#include <algorithm>
#include <cmath>

namespace sandbox::vehicles {

namespace {

AmphibianDesign duckling()
{
    // The 1943 Duckling (a light amphibious jeep): a welded steel hull 4.7 m long and 1.6 m wide, its keel 30 cm
    // off the road, the bow sweeping up 45 cm to the surf shield. About 9 kW to a three-blade propeller in a tunnel
    // under the stern, the rudder behind it: about 9 km/h in still water, as the real ones.
    AmphibianDesign d;
    water::HullShape& h = d.hull;
    h.length = 4.70f;
    h.beam = 1.62f;
    h.chineBeam = 1.50f;
    h.deadrise = 6.0f;
    h.bowDeadrise = 25.0f;
    h.depth = 0.75f;
    h.sheerRise = 0.10f;
    h.stemRise = 0.45f;
    h.parallel = 0.55f;
    h.bowFullness = 0.65f;
    h.transomBeam = 0.85f;
    h.flare = 1.0f;
    d.keel = {0.0f, 0.30f, -0.05f};
    d.propeller = {0.0f, 0.40f, -1.75f}; // (in its tunnel, just over the keel)
    d.rudder = {0.0f, 0.40f, -2.03f};
    d.staticThrust = 2100.0f;
    d.power = 9000.0f;
    d.finArea = 0.10f;
    return d;
}

} // namespace

const AmphibianDesign* amphibianFor(const std::string& slug)
{
    static const AmphibianDesign kDuckling = duckling();
    if (slug == "corvane-duckling")
        return &kDuckling;
    return nullptr;
}

void stepAmphibian(redline::physics::PhysicsWorld& physics, redline::physics::Vehicle& vehicle, float mass,
                   const AmphibianDesign& d, AmphibianState& s, water::WaterSampler& sea, float throttle, float steer,
                   float dt)
{
    using redline::physics::toGlm;
    using redline::physics::toJolt;
    if (!s.built) {
        s.hull = water::buildHull(d.hull);
        s.built = true;
    }
    JPH::BodyInterface& bi = physics.bodies();
    const JPH::BodyID body = vehicle.body();
    const auto& vs = vehicle.state();
    const glm::mat3 R = glm::mat3_cast(vs.rotation);
    water::HullPose pose;
    pose.rotation = vs.rotation;
    pose.position = vs.position + R * d.keel;
    pose.velocity = toGlm(bi.GetLinearVelocity(body));
    pose.angularVelocity = toGlm(bi.GetAngularVelocity(body));
    pose.centreOfMass = toGlm(bi.GetCenterOfMassPosition(body));
    // (The car's own tyres and air drag are the car's: only the water here. A dry hull costs nothing.)
    const glm::vec3 lowest = pose.position;
    if (lowest.y > sea.height({lowest.x, lowest.z}) + 0.05f) {
        s.displaced = 0.0f;
        s.thrust = 0.0f;
        s.afloat = false;
        s.memory.wetArea.clear();
        return;
    }
    water::HydroTuning tuning;
    const water::HydroForces w = water::hullForces(s.hull, pose, sea, tuning, s.memory, dt);
    glm::vec3 force = w.force, torque = w.torque;
    auto push = [&](const glm::vec3& f, const glm::vec3& at) {
        force += f;
        torque += glm::cross(at - pose.centreOfMass, f);
    };
    // The propeller: it pushes while it's under water (as a boat's: thrust falls off with the speed it advances at).
    const glm::vec3 prop = vs.position + R * d.propeller;
    const float propDepth = sea.height({prop.x, prop.z}) - prop.y;
    const float bite = std::clamp((propDepth + 0.05f) / 0.3f, 0.0f, 1.0f);
    const glm::vec3 ahead = R * glm::vec3(0, 0, 1);
    const glm::vec3 vProp = pose.velocity + glm::cross(pose.angularVelocity, prop - pose.centreOfMass) - sea.velocity({prop.x, prop.z});
    const float advance = glm::dot(vProp, ahead);
    float thrust = throttle >= 0.0f ? std::min(d.staticThrust, 0.55f * d.power / std::max(advance, 0.5f)) * throttle
                                    : d.staticThrust * 0.5f * throttle;
    thrust *= bite;
    push(ahead * thrust, prop);
    // The rudder in the propeller's wash: a small wing that grips sideways (it bites at a standstill while the
    // propeller turns), stalling past about 17 degrees.
    {
        const float a = -glm::radians(d.rudderDegrees) * std::clamp(steer, -1.0f, 1.0f); // (+ steer = left: nose to +X)
        const glm::vec3 at = vs.position + R * d.rudder;
        glm::vec3 vFin = pose.velocity + glm::cross(pose.angularVelocity, at - pose.centreOfMass) - sea.velocity({at.x, at.z});
        const float u = std::max(glm::dot(vFin, ahead), 0.0f);
        if (thrust > 0.0f) {
            const float wash = std::sqrt(u * u + 2.0f * thrust / (water::kWaterDensity * 0.12f));
            vFin += ahead * (wash - u);
        }
        const glm::vec3 side = R * glm::vec3(std::cos(a), 0.0f, -std::sin(a));
        const float vn = glm::dot(vFin, side);
        const float va = std::abs(glm::dot(vFin, R * glm::vec3(std::sin(a), 0.0f, std::cos(a))));
        const float alpha = std::clamp(vn, -0.3f * va, 0.3f * va);
        const float f = 0.5f * water::kWaterDensity * d.finArea * (glm::two_pi<float>() * va * alpha + 1.2f * std::abs(vn) * vn);
        push(-side * f * bite, at);
    }
    bi.AddForce(body, toJolt(force));
    bi.AddTorque(body, toJolt(torque));
    s.displaced = w.displaced;
    s.thrust = thrust;
    s.afloat = w.displaced * water::kWaterDensity > 0.6f * mass;
}

} // namespace sandbox::vehicles
