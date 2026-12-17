#include "Props.h"

#include <redline/MeshBuilder.h>

#include <Jolt/Physics/Collision/Shape/BoxShape.h>
#include <Jolt/Physics/Collision/Shape/ConvexHullShape.h>
#include <Jolt/Physics/Collision/Shape/CylinderShape.h>
#include <Jolt/Physics/Collision/Shape/SphereShape.h>

#include <array>
#include <cmath>
#include <mutex>

namespace sandbox {

using redline::LoftRing;
using redline::Material;
using redline::MeshBuilder;

namespace {

const PropInfo kInfo[] = {
    {"wooden crate", 18.0f, 0.7f, 0.05f, 0.60f},
    {"oil drum", 22.0f, 0.5f, 0.15f, 0.88f},
    {"traffic cone", 3.2f, 0.8f, 0.10f, 0.71f},
    {"basketball", 0.62f, 0.7f, 0.80f, 0.24f},
    {"trash can", 12.0f, 0.6f, 0.10f, 0.95f},
    {"cardboard box", 2.0f, 0.7f, 0.05f, 0.36f},
};

constexpr float kPi = 3.14159265f;

// A flat band of colour on a lathe shape: two rings at the same height.
void band(std::vector<LoftRing>& rings, float y, float r, glm::vec3 below, glm::vec3 above)
{
    rings.push_back({{0, y, 0}, r, r, below});
    rings.push_back({{0, y, 0}, r, r, above});
}

} // namespace

const PropInfo& propInfo(PropKind kind) { return kInfo[int(kind)]; }

const JPH::Shape* propShape(PropKind kind)
{
    static std::once_flag once;
    static std::array<JPH::RefConst<JPH::Shape>, size_t(PropKind::Count)> shapes;
    std::call_once(once, [] {
        shapes[size_t(PropKind::Crate)] = new JPH::BoxShape(JPH::Vec3(0.3f, 0.3f, 0.3f), 0.02f);
        shapes[size_t(PropKind::Barrel)] = new JPH::CylinderShape(0.44f, 0.29f, 0.02f);
        JPH::Array<JPH::Vec3> cone;
        for (int i = 0; i < 4; ++i) { // square rubber base
            const float x = (i & 1) ? 0.19f : -0.19f, z = (i & 2) ? 0.19f : -0.19f;
            cone.push_back(JPH::Vec3(x, -0.355f, z));
            cone.push_back(JPH::Vec3(x, -0.325f, z));
        }
        for (int i = 0; i < 12; ++i) { // the tip
            const float a = 2.0f * kPi * float(i) / 12.0f;
            cone.push_back(JPH::Vec3(0.03f * std::cos(a), 0.355f, 0.03f * std::sin(a)));
        }
        shapes[size_t(PropKind::TrafficCone)] = JPH::ConvexHullShapeSettings(cone, 0.01f).Create().Get();
        shapes[size_t(PropKind::Basketball)] = new JPH::SphereShape(0.12f);
        shapes[size_t(PropKind::TrashCan)] = new JPH::CylinderShape(0.475f, 0.28f, 0.02f);
        shapes[size_t(PropKind::CardboardBox)] = new JPH::BoxShape(JPH::Vec3(0.25f, 0.18f, 0.18f), 0.01f);
    });
    return shapes[size_t(kind)].GetPtr();
}

redline::MeshData propMesh(PropKind kind)
{
    MeshBuilder mb;
    const glm::vec3 X(1, 0, 0), Z(0, 0, -1);
    switch (kind) {
    case PropKind::Crate: {
        const glm::vec3 wood(0.60f, 0.43f, 0.26f), frame(0.46f, 0.31f, 0.18f);
        mb.box(glm::vec3(-0.28f), glm::vec3(0.28f), wood, Material::Plain, false);
        // Battens along all twelve edges.
        const float o = 0.3f, t = 0.055f;
        for (int axis = 0; axis < 3; ++axis)
            for (int i = 0; i < 4; ++i) {
                glm::vec3 lo, hi;
                const float a = (i & 1) ? o - t : -o, b = (i & 2) ? o - t : -o;
                if (axis == 0) { lo = {-o, a, b}; hi = {o, a + t, b + t}; }
                if (axis == 1) { lo = {a, -o, b}; hi = {a + t, o, b + t}; }
                if (axis == 2) { lo = {a, b, -o}; hi = {a + t, b + t, o}; }
                mb.box(lo, hi, frame, Material::Plain, false);
            }
        // A diagonal brace on two faces, and plank gaps.
        for (float s : {-1.0f, 1.0f}) {
            const float z = s * 0.285f;
            for (float y : {-0.1f, 0.1f})
                mb.box({-0.25f, y - 0.004f, z - 0.004f}, {0.25f, y + 0.004f, z + 0.004f}, frame * 0.7f, Material::Plain, false);
        }
        break;
    }
    case PropKind::Barrel: {
        const glm::vec3 paint(0.62f, 0.12f, 0.09f), top(0.45f, 0.09f, 0.07f);
        std::vector<LoftRing> r;
        r.push_back({{0, -0.44f, 0}, 0.27f, 0.27f, paint});
        r.push_back({{0, -0.43f, 0}, 0.29f, 0.29f, paint});
        for (float y : {-0.15f, 0.15f}) { // the two rolling hoops
            r.push_back({{0, y - 0.03f, 0}, 0.29f, 0.29f, paint});
            r.push_back({{0, y, 0}, 0.30f, 0.30f, paint});
            r.push_back({{0, y + 0.03f, 0}, 0.29f, 0.29f, paint});
        }
        r.push_back({{0, 0.43f, 0}, 0.29f, 0.29f, paint});
        r.push_back({{0, 0.44f, 0}, 0.28f, 0.28f, top});
        r.push_back({{0, 0.425f, 0}, 0.265f, 0.265f, top});
        r.push_back({{0, 0.425f, 0}, 0.001f, 0.001f, top});
        mb.loft(r, X, Z, 32, Material::Plain, true, false);
        mb.cylinder({0.13f, 0.425f, 0.05f}, 0.03f, 0.02f, {0.3f, 0.3f, 0.32f}, Material::Plain, 10); // bung
        break;
    }
    case PropKind::TrafficCone: {
        const glm::vec3 orange(1.0f, 0.36f, 0.05f), white(0.92f, 0.92f, 0.9f), rubber(0.08f, 0.08f, 0.08f);
        mb.box({-0.19f, -0.355f, -0.19f}, {0.19f, -0.325f, 0.19f}, rubber, Material::Plain, false);
        std::vector<LoftRing> r;
        auto radiusAt = [](float y) { return 0.16f + (0.028f - 0.16f) * (y + 0.325f) / 0.68f; };
        r.push_back({{0, -0.325f, 0}, 0.16f, 0.16f, orange});
        band(r, 0.0f, radiusAt(0.0f), orange, white);
        band(r, 0.11f, radiusAt(0.11f), white, orange);
        r.push_back({{0, 0.355f, 0}, 0.028f, 0.028f, orange});
        mb.loft(r, X, Z, 28, Material::Plain, false, true);
        break;
    }
    case PropKind::Basketball: {
        const glm::vec3 leather(0.80f, 0.36f, 0.11f), seam(0.08f, 0.06f, 0.05f);
        std::vector<LoftRing> r;
        for (int i = 0; i <= 16; ++i) {
            const float phi = kPi * float(i) / 16.0f;
            const float y = -0.12f * std::cos(phi), rr = 0.12f * std::sin(phi);
            if (i == 8) { // seam around the middle
                r.push_back({{0, y - 0.004f, 0}, rr, rr, leather});
                r.push_back({{0, y - 0.004f, 0}, rr, rr, seam});
                r.push_back({{0, y + 0.004f, 0}, rr, rr, seam});
                r.push_back({{0, y + 0.004f, 0}, rr, rr, leather});
            } else {
                r.push_back({{0, y, 0}, rr, rr, leather});
            }
        }
        mb.loft(r, X, Z, 24, Material::Plain, false, false);
        break;
    }
    case PropKind::TrashCan: {
        const glm::vec3 green(0.16f, 0.27f, 0.19f), dark(0.10f, 0.17f, 0.12f);
        std::vector<LoftRing> r;
        r.push_back({{0, -0.475f, 0}, 0.25f, 0.25f, dark});
        r.push_back({{0, -0.45f, 0}, 0.27f, 0.27f, green});
        r.push_back({{0, 0.36f, 0}, 0.28f, 0.28f, green});
        band(r, 0.36f, 0.28f, green, dark);
        r.push_back({{0, 0.37f, 0}, 0.295f, 0.295f, dark}); // lid rim
        r.push_back({{0, 0.42f, 0}, 0.295f, 0.295f, dark});
        r.push_back({{0, 0.46f, 0}, 0.22f, 0.22f, dark}); // domed lid
        r.push_back({{0, 0.475f, 0}, 0.08f, 0.08f, dark});
        mb.loft(r, X, Z, 32, Material::Plain, true, true);
        break;
    }
    case PropKind::CardboardBox: {
        const glm::vec3 card(0.68f, 0.52f, 0.33f), tape(0.80f, 0.68f, 0.45f);
        mb.box({-0.25f, -0.18f, -0.18f}, {0.25f, 0.18f, 0.18f}, card, Material::Plain, false);
        mb.box({-0.255f, 0.175f, -0.04f}, {0.255f, 0.183f, 0.04f}, tape, Material::Plain, false);
        mb.box({-0.255f, -0.1f, -0.183f}, {0.255f, 0.183f, -0.178f}, tape * 0.97f, Material::Plain, false);
        break;
    }
    default: break;
    }
    return std::move(mb.data());
}

} // namespace sandbox
