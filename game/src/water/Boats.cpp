#include "water/Boats.h"

#include "water/WaterSystem.h"

#include <Jolt/Physics/Body/BodyCreationSettings.h>
#include <Jolt/Physics/Collision/Shape/ConvexHullShape.h>
#include <Jolt/Physics/Collision/Shape/OffsetCenterOfMassShape.h>

#include <glm/geometric.hpp>
#include <glm/gtc/constants.hpp>
#include <glm/mat3x3.hpp>

#include <algorithm>
#include <cmath>

namespace sandbox::water {

using redline::physics::toGlm;
using redline::physics::toJolt;

const std::vector<BoatDesign>& boatCatalogue()
{
    static const std::vector<BoatDesign> list = [] {
        std::vector<BoatDesign> v;
        {
            // Big Shoulders 25: a 25-foot deep-V centre console with a single 300 hp
            // outboard. Built like the lake's hard-working fishing and family boats:
            // dry, stiff, happy at 40 mph across a two-foot chop and still safe when
            // Lake Kaskaw kicks up. Numbers after real 25-26 ft centre consoles
            // (7.6 m, 2.6 m beam, 21 degree transom deadrise, ~2.7 t loaded).
            BoatDesign d;
            d.name = "Big Shoulders 25";
            d.maker = "Stockyard Marine";
            d.style = "centre console";
            d.hull.length = 7.6f;
            d.hull.beam = 2.6f;
            d.hull.chineBeam = 2.2f;
            d.hull.deadrise = 21.0f;
            d.hull.bowDeadrise = 52.0f;
            d.hull.depth = 1.45f;
            d.hull.sheerRise = 0.35f;
            d.hull.stemRise = 0.8f;
            d.hull.parallel = 0.42f;
            d.hull.bowFullness = 0.5f;
            d.hull.transomBeam = 0.94f;
            d.hull.flare = 1.0f;
            d.mass = 2700.0f;
            d.centreOfMass = {0.0f, 0.7f, -1.5f};
            d.reverseShare = 0.3f;
            d.power = 224000.0f;
            d.staticThrust = 9500.0f;
            d.propeller = {0.0f, -0.12f, -4.3f};
            d.helmSeat = {0.0f, 1.28f, -0.55f};
            d.deckY = 0.62f;
            v.push_back(d);
        }
        return v;
    }();
    return list;
}

const HullModel& boatHull(int model)
{
    static const std::vector<HullModel> hulls = [] {
        std::vector<HullModel> h;
        for (const BoatDesign& d : boatCatalogue())
            h.push_back(buildHull(d.hull));
        return h;
    }();
    return hulls[size_t(model)];
}

BoatSystem::BoatSystem(redline::physics::PhysicsWorld& physics) : m_physics(physics)
{
    for (size_t m = 0; m < boatCatalogue().size(); ++m) {
        const HullModel& hull = boatHull(int(m));
        JPH::Array<JPH::Vec3> pts;
        for (const glm::vec3& p : hull.collisionPoints)
            pts.push_back(toJolt(p));
        JPH::ConvexHullShapeSettings hs(pts, 0.03f);
        JPH::Shape::ShapeResult r = hs.Create();
        JPH::RefConst<JPH::Shape> shape = r.Get();
        // Put the weight where the boat carries it (the engine and fuel aft, low).
        const glm::vec3 shapeCom = toGlm(shape->GetCenterOfMass());
        JPH::OffsetCenterOfMassShapeSettings off(toJolt(boatCatalogue()[m].centreOfMass - shapeCom), shape);
        m_shapes.push_back(off.Create().Get());
    }
}

BoatSystem::~BoatSystem() { clear(); }

void BoatSystem::clear()
{
    for (auto& b : m_boats)
        m_physics.removeAndDestroy(b->body);
    m_boats.clear();
}

Boat* BoatSystem::spawn(int model, const glm::vec3& position, float yaw)
{
    const BoatDesign& d = boatCatalogue()[size_t(model)];
    auto b = std::make_unique<Boat>();
    b->id = m_nextId++;
    b->model = model;
    const glm::quat rot = glm::angleAxis(yaw, glm::vec3(0, 1, 0));
    JPH::BodyCreationSettings s(m_shapes[size_t(model)].GetPtr(), toJolt(position), toJolt(rot), JPH::EMotionType::Dynamic,
                                redline::physics::Layers::Moving);
    s.mFriction = 0.35f;
    s.mRestitution = 0.05f;
    s.mLinearDamping = 0.0f;  // the water does the damping
    s.mAngularDamping = 0.0f;
    s.mAllowSleeping = false; // the waves never stop
    s.mMotionQuality = JPH::EMotionQuality::LinearCast;
    s.mOverrideMassProperties = JPH::EOverrideMassProperties::CalculateInertia;
    s.mMassPropertiesOverride.mMass = d.mass;
    s.mUserData = uint64_t(d.mass * 1000.0f);
    b->body = m_physics.bodies().CreateAndAddBody(s, JPH::EActivation::Activate);
    b->previous = b->current = {position, rot};
    b->hydro.wetArea.assign(boatHull(model).triangles.size(), 0.0f);
    m_boats.push_back(std::move(b));
    return m_boats.back().get();
}

Boat* BoatSystem::spawnMoored(int model, const glm::vec3& position, float yaw)
{
    Boat* b = spawn(model, position, yaw);
    const BoatDesign& d = boatCatalogue()[size_t(model)];
    const glm::quat rot = glm::angleAxis(yaw, glm::vec3(0, 1, 0));
    b->moored = true;
    b->mooringBow = position + rot * glm::vec3(0.0f, 0.0f, d.hull.length * 0.4f);
    b->mooringStern = position + rot * glm::vec3(0.0f, 0.0f, -d.hull.length * 0.42f);
    return b;
}

void BoatSystem::remove(Boat* boat)
{
    for (size_t i = 0; i < m_boats.size(); ++i)
        if (m_boats[i].get() == boat) {
            m_physics.removeAndDestroy(boat->body);
            m_boats.erase(m_boats.begin() + long(i));
            return;
        }
}

void BoatSystem::leave(Boat& b)
{
    b.driven = false;
    b.controls = {};
    if (!b.moored) {
        b.anchored = true;
        const BoatDesign& d = design(b);
        b.mooringBow = b.current.position + b.current.rotation * glm::vec3(0.0f, 0.0f, d.hull.length * 0.45f);
    }
}

void BoatSystem::take(Boat& b)
{
    b.driven = true;
    b.moored = false;
    b.anchored = false;
}

namespace {

float approach(float x, float target, float rate)
{
    return x < target ? std::min(x + rate, target) : std::max(x - rate, target);
}

} // namespace

namespace {

// Everything acting on the boat but gravity, for one pose: the water, the
// engine and lower unit, the wind, any lines. The helm stays as set this step.
struct Loads {
    glm::vec3 force{0.0f}, torque{0.0f};
};

Loads boatLoads(Boat& b, const BoatDesign& d, const HullModel& hull, const HullPose& pose, SeaSampler& sea, glm::vec2 wind,
                float h, bool record)
{
    const glm::mat3 R = glm::mat3_cast(pose.rotation);
    const HydroForces water = hullForces(hull, pose, sea, d.tuning, b.hydro, h);
    if (record)
        b.last = water;
    else
        b.last.slam = std::max(b.last.slam, water.slam);
    Loads out{water.force, water.torque};
    auto push = [&](const glm::vec3& f, const glm::vec3& at) {
        out.force += f;
        out.torque += glm::cross(at - pose.centreOfMass, f);
    };

    // --- The propeller: pushes only while it bites water ---
    const glm::vec3 prop = pose.position + R * d.propeller;
    const float propDepth = sea.height({prop.x, prop.z}) - prop.y;
    const float bite = std::clamp((propDepth + 0.05f) / 0.3f, 0.0f, 1.0f);
    const glm::vec3 flow = sea.velocity({prop.x, prop.z});
    const glm::vec3 vProp = pose.velocity + glm::cross(pose.angularVelocity, prop - pose.centreOfMass) - flow;
    const glm::vec3 thrustDir = R * glm::vec3(std::sin(b.steer), 0.0f, std::cos(b.steer));
    const float advance = glm::dot(vProp, thrustDir);
    float thrust = 0.0f;
    if (b.engine >= 0.0f)
        thrust = std::min(d.staticThrust, d.propEfficiency * d.power / std::max(advance, 0.5f)) * b.engine;
    else
        thrust = d.staticThrust * d.reverseShare * b.engine;
    thrust *= bite;
    push(thrustDir * thrust, prop);
    if (record) {
        b.propDepth = propDepth;
        b.thrustNow = thrust;
        // Revs: the load holds them down; out of the water the engine races.
        b.rpm = 700.0f + (d.maxRpm - 700.0f) * std::min(std::abs(b.engine) * (1.0f + 0.3f * (1.0f - bite)), 1.0f);
    }

    // --- The lower unit: a small wing that grips sideways (and steers with the engine), and its drag ---
    {
        const glm::vec3 side = R * glm::vec3(std::cos(b.steer), 0.0f, -std::sin(b.steer));
        const float vn = glm::dot(vProp, side);
        const float va = std::abs(advance);
        const float alpha = std::clamp(vn, -0.3f * va, 0.3f * va); // stalls past ~17 degrees
        const float f = 0.5f * kWaterDensity * d.finArea * (glm::two_pi<float>() * va * alpha + 1.2f * std::abs(vn) * vn);
        push(-side * f * bite, prop);
        const glm::vec3 along = R * glm::vec3(0, 0, 1);
        const float u = glm::dot(vProp, along);
        const float wet = std::clamp((propDepth + 0.3f) / 0.4f, 0.0f, 1.0f);
        push(-along * (0.5f * kWaterDensity * d.appendageDrag * std::abs(u) * u * wet), prop);
    }

    // --- The wind on the topsides ---
    {
        const glm::vec3 air = glm::vec3(wind.x, 0.0f, wind.y) - pose.velocity;
        const glm::vec3 local = glm::transpose(R) * air;
        const glm::vec3 f(0.5f * kAirDensity * 1.0f * d.windageSide * std::abs(local.x) * local.x, 0.0f,
                          0.5f * kAirDensity * 0.7f * d.windageFront * std::abs(local.z) * local.z);
        push(R * f, pose.position + R * glm::vec3(0.0f, d.windageHeight, d.windageForward));
    }

    // --- Left alone: tied to the dock, or riding to an anchor ---
    if (!b.driven && (b.moored || b.anchored)) {
        auto line = [&](const glm::vec3& local, const glm::vec3& to, float slack, float share) {
            const glm::vec3 at = pose.position + R * local;
            glm::vec3 off = to - at;
            off.y = 0.0f;
            const float len = glm::length(off);
            if (len <= slack || len < 1e-4f)
                return;
            const glm::vec3 dir = off / len;
            const glm::vec3 v = pose.velocity + glm::cross(pose.angularVelocity, at - pose.centreOfMass);
            const float k = d.mass * 1.2f * share, c = d.mass * 1.4f * share;
            const float pull = std::max(k * (len - slack) - c * glm::dot(v, dir), 0.0f);
            push(dir * std::min(pull, d.mass * 6.0f), at);
        };
        if (b.moored) {
            line({0.0f, d.hull.depth, d.hull.length * 0.4f}, b.mooringBow, 0.15f, 0.5f);
            line({0.0f, d.hull.depth, -d.hull.length * 0.42f}, b.mooringStern, 0.15f, 0.5f);
        } else {
            line({0.0f, d.hull.depth, d.hull.length * 0.45f}, b.mooringBow, 6.0f, 0.6f); // scope of rode
        }
    }
    return out;
}

} // namespace

void BoatSystem::beforePhysics(WaterSystem& water, glm::vec2 wind, float dt, glm::vec3 focus, bool useFocus)
{
    JPH::BodyInterface& bi = m_physics.bodies();
    SeaSampler sea(water);
    const glm::vec3 gravity = m_physics.gravity();
    for (auto& bp : m_boats) {
        Boat& b = *bp;
        const BoatDesign& d = design(b);
        const HullModel& hull = boatHull(b.model);

        // Tied up or anchored far from the player: hold it still and skip the water's sums.
        const glm::vec2 off(b.current.position.x - focus.x, b.current.position.z - focus.z);
        const bool sleep = useFocus && !b.driven && (b.moored || b.anchored) && glm::dot(off, off) > kAwakeRange * kAwakeRange;
        if (sleep != b.asleep) {
            b.asleep = sleep;
            bi.SetGravityFactor(b.body, sleep ? 0.0f : 1.0f);
            bi.SetLinearAndAngularVelocity(b.body, JPH::Vec3::sZero(), JPH::Vec3::sZero());
        }
        if (sleep)
            continue;

        // --- The helm: throttle lever, engine spool, the outboard swinging ---
        if (!b.driven)
            b.controls = {};
        b.throttle = approach(b.throttle, std::clamp(b.controls.throttle, -1.0f, 1.0f), d.throttleRate * dt);
        b.engine += (b.throttle - b.engine) * (1.0f - std::exp(-dt / std::max(d.spoolTime, 0.05f)));
        // At speed the water's load on the lower unit limits how far the helm will swing it.
        const float fast = std::clamp((glm::length(b.velocity) - 6.0f) / 14.0f, 0.0f, 1.0f);
        const float lock = d.maxSteer * (1.0f - (1.0f - d.lockAtSpeed) * fast);
        b.steer = approach(b.steer, std::clamp(b.controls.steer, -1.0f, 1.0f) * lock, d.steerRate * dt);

        HullPose pose;
        pose.position = toGlm(bi.GetPosition(b.body));
        pose.rotation = glm::normalize(toGlm(bi.GetRotation(b.body)));
        pose.velocity = toGlm(bi.GetLinearVelocity(b.body));
        pose.angularVelocity = toGlm(bi.GetAngularVelocity(b.body));
        pose.centreOfMass = toGlm(bi.GetCenterOfMassPosition(b.body));
        const glm::vec3 comLocal = glm::inverse(pose.rotation) * (pose.centreOfMass - pose.position);
        const JPH::Mat44 invI = bi.GetInverseInertia(b.body);
        glm::mat3 invInertiaWorld;
        for (int c = 0; c < 3; ++c)
            for (int r = 0; r < 3; ++r)
                invInertiaWorld[c][r] = invI(uint32_t(r), uint32_t(c));
        const glm::mat3 R0 = glm::mat3_cast(pose.rotation);
        const glm::mat3 invInertiaLocal = glm::transpose(R0) * invInertiaWorld * R0;

        // The water's forces are stiff (a planing bottom at 20 m/s): ride a ghost
        // copy of the boat through the step in small substeps, then hand Jolt the
        // average force and torque that carry the real body to the same speeds.
        // Jolt still does every collision (docks, the shore, other boats).
        const glm::vec3 v0 = pose.velocity, w0 = pose.angularVelocity;
        const float h = dt / float(kSubsteps);
        b.last.slam = 0.0f;
        // Chines and strakes shed vortices as the hull rolls: damping about the keel line.
        const float rollInertia = 1.0f / std::max(invInertiaLocal[2][2], 1e-9f);
        const float rollCritical = 2.0f * std::sqrt(d.mass * 9.81f * 0.3f * d.hull.beam * rollInertia);
        for (int k = 0; k < kSubsteps; ++k) {
            Loads l = boatLoads(b, d, hull, pose, sea, wind, h, k == 0);
            {
                const glm::vec3 keel = pose.rotation * glm::vec3(0, 0, 1);
                const float rollRate = glm::dot(pose.angularVelocity, keel);
                const float wet = std::min(b.last.wetArea / 6.0f, 1.0f);
                l.torque -= keel * (d.rollDamping * rollCritical * wet * rollRate);
            }
            const glm::mat3 Rk = glm::mat3_cast(pose.rotation);
            const glm::mat3 invIk = Rk * invInertiaLocal * glm::transpose(Rk);
            pose.velocity += (l.force / d.mass + gravity) * h;
            pose.angularVelocity += invIk * l.torque * h;
            pose.centreOfMass += pose.velocity * h;
            const glm::quat spin(0.0f, pose.angularVelocity.x, pose.angularVelocity.y, pose.angularVelocity.z);
            pose.rotation = glm::normalize(pose.rotation + (spin * pose.rotation) * (0.5f * h));
            pose.position = pose.centreOfMass - pose.rotation * comLocal;
        }
        const glm::vec3 force = d.mass * ((pose.velocity - v0) / dt - gravity);
        const glm::vec3 torque = glm::inverse(invInertiaWorld) * ((pose.angularVelocity - w0) / dt);
        bi.AddForce(b.body, toJolt(force));
        bi.AddTorque(b.body, toJolt(torque));
    }
}

void BoatSystem::afterPhysics(float dt)
{
    const JPH::BodyInterface& bi = m_physics.bodies();
    for (auto& bp : m_boats) {
        Boat& b = *bp;
        b.previous = b.current;
        b.current.position = toGlm(bi.GetPosition(b.body));
        b.current.rotation = glm::normalize(toGlm(bi.GetRotation(b.body)));
        b.velocity = toGlm(bi.GetLinearVelocity(b.body));
        b.angularVelocity = toGlm(bi.GetAngularVelocity(b.body));
        const float kick = b.last.slam / (design(b).mass * 9.81f);
        b.slamShake = std::max(b.slamShake * std::exp(-dt * 6.0f), kick);
    }
}

Boat* BoatSystem::nearest(const glm::vec3& point, float reach)
{
    Boat* best = nullptr;
    float bestD = reach;
    for (auto& b : m_boats) {
        const BoatDesign& d = design(*b);
        const glm::vec3 local = glm::inverse(b->current.rotation) * (point - b->current.position);
        const glm::vec3 lo(-d.hull.beam * 0.5f, -0.5f, -d.hull.length * 0.5f), hi(d.hull.beam * 0.5f, d.hull.depth + 1.0f, d.hull.length * 0.5f);
        const glm::vec3 c = glm::clamp(local, lo, hi);
        const float dist = glm::length(local - c);
        if (dist < bestD) {
            bestD = dist;
            best = b.get();
        }
    }
    return best;
}

Boat* BoatSystem::find(JPH::BodyID body)
{
    for (auto& b : m_boats)
        if (b->body == body)
            return b.get();
    return nullptr;
}

glm::vec3 BoatSystem::helmPosition(const Boat& b) const { return b.current.position + b.current.rotation * design(b).helmSeat; }

float BoatSystem::speed(const Boat& b) const { return glm::length(glm::vec2(b.velocity.x, b.velocity.z)); }

float BoatSystem::trim(const Boat& b) const
{
    const glm::vec3 f = b.current.rotation * glm::vec3(0, 0, 1);
    return glm::degrees(std::asin(std::clamp(f.y, -1.0f, 1.0f)));
}

float BoatSystem::heel(const Boat& b) const
{
    const glm::vec3 right = b.current.rotation * glm::vec3(-1, 0, 0);
    return -glm::degrees(std::asin(std::clamp(right.y, -1.0f, 1.0f)));
}

} // namespace sandbox::water
