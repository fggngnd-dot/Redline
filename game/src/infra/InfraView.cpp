#include "infra/InfraView.h"

#include "Surfaces.h"

#include <redline/MeshBuilder.h>

#include <algorithm>
#include <cmath>
#include <glm/gtc/quaternion.hpp>

namespace sandbox::infra {

using redline::Material;
using redline::MeshBuilder;
using redline::MeshData;

namespace {

// Bascule steel: an old dark green-grey, the kind that's been repainted for a century.
const glm::vec3 kLeafSteel{0.17f, 0.24f, 0.21f};
const glm::vec3 kGrate{0.33f, 0.33f, 0.32f};
const glm::vec3 kConcrete{0.7f, 0.69f, 0.66f};

// One leaf in its own frame: trunnion at the origin, +X to the tip, +Y up,
// +Z across. The road surface is kTrunnionDrop above the axle.
MeshData leafMesh(float L, float hw, bool far)
{
    const Surfaces& sf = surfaces();
    MeshBuilder mb;
    const float road = BridgeSystem::kTrunnionDrop;
    const float kerb = hw - 1.9f; // roadway edge; the walkways outside it
    if (far) {
        mb.texture = sf.metal;
        mb.box({0, road - 1.0f, -hw}, {L, road, hw}, kGrate, Material::Metal, false);
        for (float s : {-1.0f, 1.0f})
            mb.box({0, road - 2.6f, s * kerb - 0.2f}, {L * 0.8f, road - 1.0f, s * kerb + 0.2f}, kLeafSteel, Material::Plain, false);
        mb.box({-6.0f, -3.0f, -hw + 0.8f}, {0.0f, 0.3f, hw - 0.8f}, kConcrete, Material::Concrete, false);
        mb.texture = -1;
        return mb.data();
    }
    // The roadway: open steel grating (it hums under tyres), laid in panels on stringers.
    mb.texture = sf.metal;
    for (float x = 0.0f; x < L - 0.01f; x += 2.0f) {
        const float x1 = std::min(L, x + 1.98f);
        mb.box({x, road - 0.12f, -kerb}, {x1, road, kerb}, kGrate, Material::Metal, false);
    }
    // Stringers under the grate, floor beams across every 2.5 m.
    for (float z = -kerb + 0.8f; z < kerb; z += 1.6f)
        mb.box({0.0f, road - 0.55f, z - 0.08f}, {L, road - 0.12f, z + 0.08f}, kLeafSteel, Material::Plain, false);
    for (float x = 1.0f; x < L - 0.5f; x += 2.5f)
        mb.box({x - 0.12f, road - 1.1f, -hw + 0.4f}, {x + 0.12f, road - 0.55f, hw - 0.4f}, kLeafSteel, Material::Plain, false);
    // Two main plate girders, deep at the trunnion and tapering toward the tip,
    // with stiffeners every 1.25 m and a flange top and bottom.
    const int segs = 12;
    for (float s : {-1.0f, 1.0f}) {
        const float z = s * kerb;
        for (int k = 0; k < segs; ++k) {
            const float x0 = L * float(k) / segs, x1 = L * float(k + 1) / segs;
            const float t = (x0 + x1) * 0.5f / L;
            const float depth = glm::mix(3.6f, 1.2f, t);
            mb.box({x0, road - 0.2f - depth, z - 0.03f}, {x1, road + 0.25f, z + 0.03f}, kLeafSteel, Material::Plain, false);
            mb.box({x0, road - 0.2f - depth - 0.05f, z - 0.3f}, {x1, road - 0.2f - depth + 0.05f, z + 0.3f}, kLeafSteel,
                   Material::Plain, false);
        }
        mb.box({0.0f, road + 0.2f, z - 0.3f}, {L, road + 0.3f, z + 0.3f}, kLeafSteel, Material::Plain, false);
        for (float x = 0.6f; x < L - 0.3f; x += 1.25f) {
            const float depth = glm::mix(3.6f, 1.2f, x / L);
            mb.box({x - 0.04f, road - 0.2f - depth, z - 0.16f}, {x + 0.04f, road + 0.2f, z + 0.16f}, kLeafSteel,
                   Material::Plain, false);
        }
        // Rivet strips along the top of the web (just a darker line at this size).
        mb.box({0.0f, road + 0.05f, z - 0.035f}, {L, road + 0.12f, z + 0.035f}, kLeafSteel * 0.7f, Material::Plain, false);
    }
    // Walkways: a concrete-filled plate either side, a kerb, and the railing.
    for (float s : {-1.0f, 1.0f}) {
        const float zi = s * (kerb + 0.3f), zo = s * hw;
        mb.texture = sf.concrete;
        mb.box({0.0f, road - 0.2f, std::min(zi, zo)}, {L, road + 0.15f, std::max(zi, zo)}, kConcrete, Material::Concrete, false);
        mb.texture = sf.metal;
        // Railing: posts every 1.6 m, a top rail, two mid rails and a toe plate.
        const float zr = s * (hw - 0.08f);
        for (float x = 0.3f; x < L; x += 1.6f)
            mb.box({x - 0.04f, road + 0.15f, zr - 0.04f}, {x + 0.04f, road + 1.25f, zr + 0.04f}, kLeafSteel, Material::Plain, false);
        for (float y : {0.45f, 0.8f, 1.2f})
            mb.box({0.0f, road + y, zr - 0.03f}, {L, road + y + 0.05f, zr + 0.03f}, kLeafSteel, Material::Plain, false);
        mb.box({0.0f, road + 0.15f, zr - 0.015f}, {L, road + 0.3f, zr + 0.015f}, kLeafSteel, Material::Plain, false);
        // Bolted-on street lamps at the leaf's third points.
        for (float x : {L * 0.33f, L * 0.75f}) {
            mb.box({x - 0.07f, road + 0.15f, zr - 0.07f}, {x + 0.07f, road + 5.0f, zr + 0.07f}, kLeafSteel, Material::Plain, false);
            mb.box({x - 0.07f, road + 4.9f, zr - s * 1.2f - 0.07f}, {x + 0.07f, road + 5.0f, zr + 0.07f}, kLeafSteel,
                   Material::Plain, false);
            mb.box({x - 0.25f, road + 4.75f, zr - s * 1.2f - 0.18f}, {x + 0.25f, road + 4.9f, zr - s * 1.2f + 0.18f},
                   glm::vec3(1.0f, 0.86f, 0.6f), Material::Emissive, false);
        }
    }
    // Kerb faces between roadway and walkway.
    for (float s : {-1.0f, 1.0f})
        mb.box({0.0f, road - 0.12f, s * kerb - 0.15f}, {L, road + 0.15f, s * kerb + 0.15f}, kConcrete, Material::Concrete, false);
    mb.texture = -1;
    // Painted lane lines straight on the grate: double yellow at the tip end
    // (the centre line), white lane dashes.
    for (float x = 0.5f; x < L - 1.0f; x += 6.0f)
        for (float z : {-2.5f, 2.5f})
            mb.box({x, road + 0.005f, z - 0.06f}, {x + 3.0f, road + 0.012f, z + 0.06f}, glm::vec3(0.92f), Material::Plain);
    for (float z : {-0.12f, 0.12f})
        mb.box({0.0f, road + 0.005f, z - 0.05f}, {L, road + 0.012f, z + 0.05f}, glm::vec3(0.95f, 0.75f, 0.1f), Material::Plain);
    // The tip: a heavy end floor beam and the centre lock jaws.
    mb.box({L - 0.35f, road - 1.4f, -kerb}, {L, road - 0.12f, kerb}, kLeafSteel, Material::Plain, false);
    for (float s : {-1.0f, 1.0f})
        mb.box({L - 0.1f, road - 1.0f, s * kerb - 0.35f}, {L + 0.02f, road - 0.6f, s * kerb + 0.35f}, glm::vec3(0.5f),
               Material::Metal, false);
    // Behind the trunnion: the counterweight, a concrete block on a steel
    // frame that swings down into the pit as the leaf rises, and the axle.
    mb.texture = sf.concrete;
    mb.box({-6.2f, -3.2f, -kerb + 0.3f}, {-1.0f, 0.2f, kerb - 0.3f}, kConcrete * 0.85f, Material::Concrete, false);
    mb.texture = sf.metal;
    for (float s : {-1.0f, 1.0f}) {
        mb.box({-6.4f, -0.4f, s * kerb - 0.25f}, {0.6f, road + 0.25f, s * kerb + 0.25f}, kLeafSteel, Material::Plain, false);
        // The trunnion axle and its hub.
        mb.box({-0.45f, -0.45f, s * kerb - 0.7f}, {0.45f, 0.45f, s * kerb + 0.7f}, glm::vec3(0.4f), Material::Metal, false);
    }
    // The rack the pinions drive (a curved quadrant, approximated in steps).
    for (int k = 0; k < 8; ++k) {
        const float a = -0.2f - 0.18f * float(k);
        const glm::vec2 p{-3.0f * std::cos(a), 3.0f * std::sin(a)};
        for (float s : {-1.0f, 1.0f})
            mb.box({p.x - 0.2f, p.y - 0.2f, s * (kerb - 0.6f) - 0.08f}, {p.x + 0.2f, p.y + 0.2f, s * (kerb - 0.6f) + 0.08f},
                   glm::vec3(0.45f), Material::Metal, false);
    }
    mb.texture = -1;
    return mb.data();
}

// A gate arm in its own frame: pivot at the origin, the arm along +X.
MeshData gateArmMesh(float length)
{
    MeshBuilder mb;
    const int stripes = std::max(2, int(length / 0.6f));
    for (int k = 0; k < stripes; ++k) {
        const float x0 = length * float(k) / stripes, x1 = length * float(k + 1) / stripes;
        const glm::vec3 col = (k % 2 == 0) ? glm::vec3(0.85f, 0.08f, 0.06f) : glm::vec3(0.92f);
        mb.box({x0, -0.06f, -0.04f}, {x1, 0.06f, 0.04f}, col, Material::Plain, false);
    }
    // Three lamp housings along the arm (dark; the lit lamp is drawn on top).
    for (float x : {0.2f, 0.55f, 0.95f})
        mb.box({x * length - 0.08f, 0.06f, -0.06f}, {x * length + 0.08f, 0.2f, 0.06f}, glm::vec3(0.1f), Material::Plain, false);
    // The counterweight stub behind the pivot.
    mb.box({-0.7f, -0.12f, -0.1f}, {-0.1f, 0.12f, 0.1f}, glm::vec3(0.2f), Material::Metal, false);
    return mb.data();
}

MeshData gatePostMesh()
{
    MeshBuilder mb;
    // A steel cabinet on a concrete pad, with the motor box on top.
    mb.box({-0.35f, -1.0f, -0.35f}, {0.35f, -0.85f, 0.35f}, kConcrete, Material::Concrete);
    mb.box({-0.22f, -0.85f, -0.22f}, {0.22f, 0.1f, 0.22f}, glm::vec3(0.85f, 0.75f, 0.2f), Material::Plain);
    mb.box({-0.18f, 0.1f, -0.18f}, {0.18f, 0.25f, 0.18f}, glm::vec3(0.2f), Material::Metal);
    // A signal mast up the back of it.
    mb.box({-0.06f, 0.25f, -0.06f}, {0.06f, 3.4f, 0.06f}, glm::vec3(0.2f), Material::Metal);
    return mb.data();
}

// A three-light head, facing +Z (toward the traffic it controls).
MeshData signalHeadMesh()
{
    MeshBuilder mb;
    mb.box({-0.2f, -0.55f, -0.15f}, {0.2f, 0.55f, 0.15f}, glm::vec3(0.12f, 0.12f, 0.1f), Material::Plain);
    for (float y : {-0.34f, 0.0f, 0.34f}) {
        mb.box({-0.15f, y + 0.12f, 0.15f}, {0.15f, y + 0.15f, 0.35f}, glm::vec3(0.1f), Material::Plain); // visor
        mb.box({-0.12f, y - 0.12f, 0.15f}, {0.12f, y + 0.12f, 0.17f}, glm::vec3(0.05f), Material::Plain);
    }
    return mb.data();
}

MeshData lampMesh(const glm::vec3& colour, float r)
{
    MeshBuilder mb;
    mb.box({-r, -r, -0.01f}, {r, r, 0.01f}, colour, Material::Emissive, false);
    return mb.data();
}

glm::mat3 frame(const glm::vec3& x, const glm::vec3& y)
{
    const glm::vec3 X = glm::normalize(x);
    const glm::vec3 Y = glm::normalize(y - X * glm::dot(y, X));
    return glm::mat3(X, Y, glm::cross(X, Y));
}

} // namespace

InfraView::InfraView()
{
    m_gateArm = std::make_unique<redline::Mesh>(gateArmMesh(4.6f));
    m_gatePost = std::make_unique<redline::Mesh>(gatePostMesh());
    m_signalHead = std::make_unique<redline::Mesh>(signalHeadMesh());
    m_lampRed = std::make_unique<redline::Mesh>(lampMesh({1.0f, 0.1f, 0.04f}, 0.12f));
    m_lampYellow = std::make_unique<redline::Mesh>(lampMesh({1.0f, 0.62f, 0.05f}, 0.12f));
    m_lampGreen = std::make_unique<redline::Mesh>(lampMesh({0.1f, 1.0f, 0.45f}, 0.12f));
    m_armLampOn = std::make_unique<redline::Mesh>(lampMesh({1.0f, 0.12f, 0.05f}, 0.07f));
}

InfraView::~InfraView() = default;

const InfraView::LeafMeshes& InfraView::leafFor(float length, float halfWidth)
{
    const int key = int(std::lround(length * 10.0f)) * 1000 + int(std::lround(halfWidth * 10.0f));
    auto it = m_leaves.find(key);
    if (it != m_leaves.end())
        return it->second;
    LeafMeshes m;
    m.near = std::make_unique<redline::Mesh>(leafMesh(length, halfWidth, false));
    m.far = std::make_unique<redline::Mesh>(leafMesh(length, halfWidth, true));
    return m_leaves.emplace(key, std::move(m)).first->second;
}

void InfraView::draw(const BridgeSystem& bridges, const glm::vec3& viewPos, float time, std::vector<redline::MeshInstance>& out)
{
    const glm::vec2 eye{viewPos.x, viewPos.z};
    const bool flashOn = std::fmod(time, 1.0f) < 0.5f;
    for (int i = 0; i < bridges.count(); ++i) {
        const MovableBridge& b = bridges.spec(i);
        const float d = glm::length(b.centre() - eye);
        if (d > kFarRange)
            continue;
        const LeafMeshes& m = leafFor(bridges.leafLength(i), b.halfWidth);
        const redline::Mesh* mesh = d < kDetailRange ? m.near.get() : m.far.get();
        for (int side = 0; side < 2; ++side) {
            const LeafPose p = bridges.leaf(i, side);
            out.push_back({mesh, glm::mat3_cast(p.rotation), p.trunnion});
        }
        if (d > kGateRange)
            continue;
        const BridgeState& s = bridges.state(i);
        for (int g = 0; g < 4; ++g) {
            glm::vec3 pivot, along, across;
            bridges.gatePivot(i, g, pivot, along, across);
            out.push_back({m_gatePost.get(), glm::mat3(1.0f), pivot});
            // The arm: straight up when raised, level across the lane when down.
            const float t = (1.0f - bridges.gateDown(i, g)) * 1.5707963f;
            const glm::vec3 up{0, 1, 0};
            const glm::vec3 armX = along * std::cos(t) + up * std::sin(t);
            const glm::vec3 armY = -along * std::sin(t) + up * std::cos(t);
            const glm::mat3 R = frame(armX, armY);
            if (!s.gateBroken[g]) {
                out.push_back({m_gateArm.get(), R, pivot});
                // The arm's lamps flash with the bell, alternating.
                if (s.bell)
                    for (int k = 0; k < 3; ++k) {
                        if (((k % 2) == 0) != flashOn)
                            continue;
                        const float x = (k == 0 ? 0.2f : k == 1 ? 0.55f : 0.95f) * 4.6f;
                        out.push_back({m_armLampOn.get(), frame(glm::cross(up, -across), up), pivot + R * glm::vec3(x, 0.13f, 0.0f) - across * 0.07f});
                    }
            } else {
                // A snapped stub.
                out.push_back({m_gateArm.get(), frame(along, up) * glm::mat3(0.25f), pivot});
            }
            // Only the entry gates carry a signal head, facing the traffic coming on.
            if (g % 2 != 0)
                continue;
            const glm::vec3 head = pivot + glm::vec3(0.0f, 3.1f, 0.0f);
            const glm::vec3 facing = -across; // toward the oncoming traffic
            const glm::mat3 H = frame(glm::cross(up, facing), up);
            out.push_back({m_signalHead.get(), H, head});
            const redline::Mesh* lamp = nullptr;
            float y = 0.0f;
            switch (s.light) {
            case Signal::Green: lamp = m_lampGreen.get(); y = -0.34f; break;
            case Signal::Yellow: lamp = m_lampYellow.get(); y = 0.0f; break;
            case Signal::Red: lamp = m_lampRed.get(); y = 0.34f; break;
            default: break;
            }
            if (lamp)
                out.push_back({lamp, H, head + H * glm::vec3(0.0f, y, 0.18f)});
        }
    }
}

} // namespace sandbox::infra
