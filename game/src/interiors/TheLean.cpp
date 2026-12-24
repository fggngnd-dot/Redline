#include "interiors/TheLean.h"

#include "World.h"
#include "buildings/ClassicTowers.h"

#include <Jolt/Jolt.h>
#include <Jolt/Physics/Body/BodyID.h>
#include <Jolt/Physics/Collision/Shape/BoxShape.h>
#include <algorithm>
#include <cmath>
#include <glm/gtc/quaternion.hpp>
#include <redline/MeshBuilder.h>
#include <redline/physics/PhysicsWorld.h>

namespace sandbox::interiors {

namespace {
constexpr float kPi = 3.14159265f;
constexpr float kMaxAngle = 30.0f * kPi / 180.0f;
constexpr float kOutTime = 5.0f, kHoldTime = 8.0f, kInTime = 5.0f;
float smooth(float t) { t = std::clamp(t, 0.0f, 1.0f); return t * t * (3.0f - 2.0f * t); }
} // namespace

TheLean::TheLean(const World& world)
{
    const LandmarkPlacement* site = buildings::classicPlacement(world, LandmarkId::HandcuffTower);
    if (!site)
        return;
    const auto& spec = buildings::classicSpec(LandmarkId::HandcuffTower);
    if (spec.storeys.size() < 3)
        return;
    const buildings::Storey& s = spec.storeys[2];
    const glm::vec2 c = (site->min + site->max) * 0.5f;
    const float k = world.settings().kerbHeight;
    m_height = s.y1 - s.y0 - 0.12f;
    m_width = (s.openSpan.y - s.openSpan.x) / 3.0f - 0.04f;
    m_out = {1.0f, 0.0f, 0.0f}; // the east face
    for (int i = 0; i < 3; ++i) {
        const float z = s.openSpan.x + (float(i) + 0.5f) * (s.openSpan.y - s.openSpan.x) / 3.0f;
        Unit u;
        u.pivot = {c.x + s.hi0.x, k + s.y0, c.y + z};
        m_units.push_back(u);
    }
}

TheLean::~TheLean() { dropBodies(); }

void TheLean::setPhysics(redline::physics::PhysicsWorld* physics)
{
    dropBodies();
    m_physics = physics;
    makeBodies();
}

glm::mat3 TheLean::basisAt(float a) const
{
    const glm::vec3 Y{0.0f, 1.0f, 0.0f};
    const glm::vec3 along = glm::cross(Y, m_out);
    const glm::vec3 up = Y * std::cos(a) + m_out * std::sin(a);
    const glm::vec3 out = -Y * std::sin(a) + m_out * std::cos(a);
    return glm::mat3(along, up, out);
}

void TheLean::makeBodies()
{
    if (!m_physics)
        return;
    const glm::mat3 B = basisAt(m_angle);
    for (Unit& u : m_units) {
        const JPH::Shape* box = new JPH::BoxShape(JPH::Vec3(m_width * 0.5f, m_height * 0.5f, 0.06f), 0.01f);
        const glm::vec3 centre = u.pivot + B * glm::vec3(0.0f, m_height * 0.5f, -0.06f);
        u.body = m_physics->addKinematic(box, centre, glm::quat_cast(B)).GetIndexAndSequenceNumber();
    }
}

void TheLean::dropBodies()
{
    if (!m_physics)
        return;
    for (Unit& u : m_units)
        if (u.body != 0xFFFFFFFFu) {
            m_physics->removeAndDestroy(JPH::BodyID(u.body));
            u.body = 0xFFFFFFFFu;
        }
}

void TheLean::start()
{
    if (m_phase == Phase::Idle) {
        m_phase = Phase::Out;
        m_t = 0.0f;
    }
}

void TheLean::step(float dt)
{
    if (m_units.empty())
        return;
    m_t += dt;
    switch (m_phase) {
    case Phase::Idle: m_angle = 0.0f; break;
    case Phase::Out:
        m_angle = kMaxAngle * smooth(m_t / kOutTime);
        if (m_t >= kOutTime) { m_phase = Phase::Hold; m_t = 0.0f; }
        break;
    case Phase::Hold:
        m_angle = kMaxAngle;
        if (m_t >= kHoldTime) { m_phase = Phase::In; m_t = 0.0f; }
        break;
    case Phase::In:
        m_angle = kMaxAngle * (1.0f - smooth(m_t / kInTime));
        if (m_t >= kInTime) { m_phase = Phase::Idle; m_t = 0.0f; m_angle = 0.0f; }
        break;
    }
    if (!m_physics)
        return;
    const glm::mat3 B = basisAt(m_angle);
    const glm::quat q = glm::quat_cast(B);
    for (const Unit& u : m_units)
        if (u.body != 0xFFFFFFFFu)
            m_physics->moveKinematic(JPH::BodyID(u.body), u.pivot + B * glm::vec3(0.0f, m_height * 0.5f, -0.06f), q, dt);
}

void TheLean::update(const glm::vec3& feet, bool interact)
{
    m_prompt.clear();
    if (m_units.empty())
        return;
    bool near = false;
    for (const Unit& u : m_units) {
        const glm::vec3 d = feet - u.pivot;
        if (std::abs(d.y) < 1.0f && glm::dot(d, m_out) > -2.2f && glm::dot(d, m_out) < 0.3f &&
            std::abs(glm::dot(d, glm::cross(glm::vec3(0, 1, 0), m_out))) < m_width * 0.5f + 0.3f)
            near = true;
    }
    if (!near)
        return;
    switch (m_phase) {
    case Phase::Idle:
        m_prompt = "E  Lean out over the city   (Handcuff 94: the Lean)";
        if (interact)
            start();
        break;
    case Phase::Out: m_prompt = "Tipping out..."; break;
    case Phase::Hold: m_prompt = "1,030 feet over the Mile. Don't look down."; break;
    case Phase::In: m_prompt = "Coming back in."; break;
    }
}

std::vector<TheLean::Pose> TheLean::poses() const
{
    std::vector<Pose> out;
    const glm::mat3 B = basisAt(m_angle);
    for (const Unit& u : m_units)
        out.push_back({B, u.pivot});
    return out;
}

// The unit, upright: x across (centred), y up from its sill, z out (its outer face at 0).
redline::MeshData TheLean::frameMesh(float w, float h)
{
    redline::MeshBuilder mb;
    const glm::vec3 steel{0.08f, 0.085f, 0.09f}, bright{0.75f, 0.75f, 0.76f};
    const float t = 0.09f;
    mb.box({-w * 0.5f, 0.0f, -0.14f}, {w * 0.5f, t, 0.0f}, steel, redline::Material::Metal, false);
    mb.box({-w * 0.5f, h - t, -0.14f}, {w * 0.5f, h, 0.0f}, steel, redline::Material::Metal, false);
    mb.box({-w * 0.5f, 0.0f, -0.14f}, {-w * 0.5f + t, h, 0.0f}, steel, redline::Material::Metal, false);
    mb.box({w * 0.5f - t, 0.0f, -0.14f}, {w * 0.5f, h, 0.0f}, steel, redline::Material::Metal, false);
    // The handles you hold while it tips: two brushed bars at chest height.
    for (float x : {-w * 0.3f, w * 0.3f}) {
        mb.box({x - 0.25f, 1.15f, -0.32f}, {x + 0.25f, 1.19f, -0.28f}, bright, redline::Material::Metal, false);
        mb.box({x - 0.25f, 1.15f, -0.32f}, {x - 0.21f, 1.19f, -0.1f}, bright, redline::Material::Metal, false);
        mb.box({x + 0.21f, 1.15f, -0.32f}, {x + 0.25f, 1.19f, -0.1f}, bright, redline::Material::Metal, false);
    }
    return mb.data();
}

redline::MeshData TheLean::glassMesh(float w, float h)
{
    redline::MeshBuilder mb;
    const glm::vec3 tint{0.36f, 0.38f, 0.4f};
    const glm::vec3 a{-w * 0.5f, 0.05f, -0.07f}, b{w * 0.5f, 0.05f, -0.07f}, c{w * 0.5f, h - 0.05f, -0.07f}, d{-w * 0.5f, h - 0.05f, -0.07f};
    mb.quad(a, b, c, d, tint, redline::Material::Glass);
    mb.quad(b, a, d, c, tint, redline::Material::Glass);
    return mb.data();
}

} // namespace sandbox::interiors
