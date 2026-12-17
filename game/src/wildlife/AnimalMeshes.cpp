#include "AnimalMeshes.h"

#include "World.h"

#include <redline/Log.h>
#include <redline/MeshBuilder.h>

#include <algorithm>
#include <cmath>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>

namespace sandbox::wildlife {

using redline::LoftRing;
using redline::Material;
using redline::MeshBuilder;

namespace {

constexpr float kPi = 3.14159265f;

// A bird's body (facing +Z), and one wing reaching out along +X from its shoulder.
void birdBody(MeshBuilder& mb, BirdKind kind)
{
    switch (kind) {
    case BirdKind::Crow: {
        const glm::vec3 black(0.05f, 0.05f, 0.06f);
        mb.loft({{{0, 0, -0.2f}, 0.01f, 0.01f, black}, {{0, 0.0f, -0.12f}, 0.06f, 0.05f, black}, {{0, 0.01f, 0.02f}, 0.075f, 0.075f, black},
                 {{0, 0.02f, 0.13f}, 0.05f, 0.05f, black}, {{0, 0.03f, 0.19f}, 0.045f, 0.045f, black}, {{0, 0.025f, 0.23f}, 0.02f, 0.02f, black}},
                {1, 0, 0}, {0, 1, 0}, 10, Material::Plain);
        mb.loft({{{0, 0.02f, 0.23f}, 0.018f, 0.015f, black}, {{0, 0.01f, 0.29f}, 0.002f, 0.002f, black}}, {1, 0, 0}, {0, 1, 0}, 6, Material::Plain);
        // A fanned tail.
        mb.triangle({0, 0.0f, -0.14f}, {0.07f, 0.0f, -0.3f}, {-0.07f, 0.0f, -0.3f}, black, Material::Plain);
        mb.triangle({0, 0.0f, -0.14f}, {-0.07f, 0.0f, -0.3f}, {0.07f, 0.0f, -0.3f}, black, Material::Plain);
        break;
    }
    case BirdKind::Goose: {
        const glm::vec3 body(0.42f, 0.36f, 0.3f), black(0.05f, 0.05f, 0.05f), belly(0.8f, 0.77f, 0.7f);
        mb.loft({{{0, 0, -0.32f}, 0.02f, 0.02f, black}, {{0, 0.0f, -0.22f}, 0.1f, 0.09f, body}, {{0, 0.0f, 0.0f}, 0.14f, 0.13f, body},
                 {{0, 0.02f, 0.18f}, 0.11f, 0.11f, belly}, {{0, 0.05f, 0.26f}, 0.05f, 0.05f, black}},
                {1, 0, 0}, {0, 1, 0}, 12, Material::Plain);
        // The long black neck.
        mb.loft({{{0, 0.04f, 0.24f}, 0.045f, 0.045f, black}, {{0, 0.06f, 0.4f}, 0.035f, 0.035f, black}, {{0, 0.07f, 0.52f}, 0.035f, 0.035f, black}},
                {1, 0, 0}, {0, 1, 0}, 8, Material::Plain);
        mb.ellipsoid({0, 0.075f, 0.56f}, {0.04f, 0.04f, 0.06f}, black, Material::Plain, 8, 6);
        mb.ellipsoid({0.02f, 0.065f, 0.55f}, {0.025f, 0.03f, 0.035f}, glm::vec3(0.95f), Material::Plain, 6, 4); // white chinstrap
        mb.ellipsoid({-0.02f, 0.065f, 0.55f}, {0.025f, 0.03f, 0.035f}, glm::vec3(0.95f), Material::Plain, 6, 4);
        mb.loft({{{0, 0.07f, 0.6f}, 0.02f, 0.015f, black}, {{0, 0.065f, 0.66f}, 0.008f, 0.006f, black}}, {1, 0, 0}, {0, 1, 0}, 6, Material::Plain);
        break;
    }
    case BirdKind::Hawk: {
        const glm::vec3 brown(0.36f, 0.24f, 0.15f), pale(0.85f, 0.8f, 0.7f), rufous(0.7f, 0.3f, 0.15f);
        mb.loft({{{0, 0, -0.24f}, 0.01f, 0.01f, brown}, {{0, 0.0f, -0.14f}, 0.07f, 0.06f, brown}, {{0, 0.0f, 0.03f}, 0.09f, 0.09f, pale},
                 {{0, 0.02f, 0.15f}, 0.06f, 0.06f, brown}, {{0, 0.03f, 0.21f}, 0.05f, 0.05f, brown}},
                {1, 0, 0}, {0, 1, 0}, 10, Material::Plain);
        mb.loft({{{0, 0.025f, 0.24f}, 0.02f, 0.02f, glm::vec3(0.8f, 0.7f, 0.2f)}, {{0, 0.0f, 0.28f}, 0.003f, 0.003f, glm::vec3(0.1f)}},
                {1, 0, 0}, {0, 1, 0}, 6, Material::Plain);
        mb.triangle({0, 0.0f, -0.16f}, {0.09f, 0.0f, -0.34f}, {-0.09f, 0.0f, -0.34f}, rufous, Material::Plain);
        mb.triangle({0, 0.0f, -0.16f}, {-0.09f, 0.0f, -0.34f}, {0.09f, 0.0f, -0.34f}, rufous, Material::Plain);
        break;
    }
    default: break;
    }
}

void birdWing(MeshBuilder& mb, BirdKind kind)
{
    float span = 0.42f, chord = 0.16f;
    glm::vec3 c(0.05f, 0.05f, 0.06f), tip = c;
    if (kind == BirdKind::Goose) {
        span = 0.78f;
        chord = 0.27f;
        c = {0.4f, 0.35f, 0.3f};
        tip = {0.12f, 0.1f, 0.09f};
    } else if (kind == BirdKind::Hawk) {
        span = 0.62f;
        chord = 0.25f;
        c = {0.38f, 0.26f, 0.16f};
        tip = {0.18f, 0.12f, 0.08f};
    }
    // Leading edge straight out, trailing edge tapering to the fingered tip.
    const glm::vec3 a(0, 0, chord * 0.4f), b(span * 0.55f, 0.01f, chord * 0.42f), t(span, 0.0f, -chord * 0.05f), d(span * 0.55f, 0.0f, -chord * 0.58f),
        e(0, 0, -chord * 0.6f);
    for (int side = 0; side < 2; ++side) {
        auto tri = [&](glm::vec3 p, glm::vec3 q, glm::vec3 r, glm::vec3 col) {
            if (side == 0)
                mb.triangle(p, q, r, col, Material::Plain);
            else
                mb.triangle(p, r, q, col * 0.85f, Material::Plain);
        };
        tri(a, b, e, c);
        tri(b, d, e, c);
        tri(b, t, d, tip);
    }
}

redline::MeshData mirrored(const redline::MeshData& m)
{
    redline::MeshData out = m;
    for (redline::Vertex& v : out.vertices) {
        v.position.x = -v.position.x;
        v.normal.x = -v.normal.x;
    }
    for (size_t i = 0; i + 2 < out.indices.size(); i += 3)
        std::swap(out.indices[i + 1], out.indices[i + 2]);
    out.bounds = redline::Bounds{};
    for (const redline::Vertex& v : out.vertices)
        out.bounds.include(v.position);
    return out;
}

} // namespace

AnimalMeshes::AnimalMeshes()
{
    for (int k = 0; k < int(BirdKind::Count); ++k) {
        MeshBuilder body, wing;
        birdBody(body, BirdKind(k));
        birdWing(wing, BirdKind(k));
        m_birdParts.push_back(std::make_unique<redline::Mesh>(body.data()));
        m_birdParts.push_back(std::make_unique<redline::Mesh>(wing.data()));
        m_birdParts.push_back(std::make_unique<redline::Mesh>(mirrored(wing.data())));
    }
}

AnimalMeshes::~AnimalMeshes() = default;

size_t AnimalMeshes::triangles(int build) const
{
    return build >= 0 && size_t(build) < m_bodies.size() ? m_bodies[size_t(build)].full.bindPose.indices.size() / 3 : 0;
}

void AnimalMeshes::ensureBodies(const WildlifeSystem& w)
{
    while (int(m_bodies.size()) < w.buildCount()) {
        const AnimalBuild& b = w.build(int(m_bodies.size()));
        Body body;
        body.full = buildAnimalMesh(b.skeleton, true);
        body.light = buildAnimalMesh(b.skeleton, false);
        char msg[160];
        std::snprintf(msg, sizeof msg, "Animal body: %s%s, %zu triangles (%zu far)", b.skeleton.info().name,
                      b.legendary >= 0 ? " (legendary)" : b.look.male ? " (male)" : "", body.full.bindPose.indices.size() / 3,
                      body.light.bindPose.indices.size() / 3);
        redline::log::info(msg);
        m_bodies.push_back(std::move(body));
    }
}

void AnimalMeshes::draw(const WildlifeSystem& w, float blend, const glm::vec3& viewPos, const redline::Frustum& view,
                        std::vector<redline::MeshInstance>& out)
{
    ensureBodies(w);
    for (auto& kv : m_slots)
        kv.second.seen = false;
    struct Item {
        const Animal* a;
        float dist;
    };
    std::vector<Item> items;
    for (const auto& ap : w.animals()) {
        const Animal& a = *ap;
        const glm::vec3 c = a.bones[Chest].position;
        const float d = glm::length(c - viewPos);
        if (d > drawDistance)
            continue;
        const float r = w.build(a.build).skeleton.length() + w.build(a.build).skeleton.height();
        redline::Bounds b;
        b.include(c - glm::vec3(r));
        b.include(c + glm::vec3(r));
        if (!view.intersects(b))
            continue;
        items.push_back({&a, d});
    }
    std::sort(items.begin(), items.end(), [](const Item& a, const Item& b) { return a.dist < b.dist; });
    m_bones.resize(AnimalBoneCount);
    int detailedUsed = 0;
    for (const Item& it : items) {
        const Animal& a = *it.a;
        const bool detailed = (it.dist < nearDistance && detailedUsed < nearBodies) || a.legendary >= 0;
        detailedUsed += detailed ? 1 : 0;
        const Body& body = m_bodies[size_t(a.build)];
        const redline::SkinnedMeshData& skin = detailed ? body.full : body.light;
        Slot& slot = m_slots[a.id];
        slot.seen = true;
        const bool still = a.state == AnimalState::Dead && !a.ragdoll;
        if (!slot.mesh || slot.detailed != detailed || slot.skinned != a.skinned) {
            slot.mesh = std::make_unique<redline::Mesh>(skin.bindPose, redline::MeshUsage::Dynamic);
            slot.detailed = detailed;
            slot.still = false;
            slot.skinned = a.skinned;
        }
        auto at = [&](int b) {
            const BoneTransform& p = a.previous[size_t(b)];
            const BoneTransform& c = a.bones[size_t(b)];
            return BoneTransform{glm::mix(p.position, c.position, blend), glm::slerp(p.rotation, c.rotation, blend)};
        };
        const glm::vec3 anchor = at(Chest).position;
        if (!(still && slot.still)) {
            for (int b = 0; b < AnimalBoneCount; ++b) {
                const BoneTransform t = at(b);
                m_bones[size_t(b)] = glm::translate(glm::mat4(1.0f), t.position - anchor) * glm::mat4_cast(t.rotation);
            }
            redline::Bounds bounds;
            redline::skinVertices(skin, m_bones, m_vertices, bounds);
            if (a.skinned) // the pelt's been taken: what's left is meat
                for (redline::Vertex& v : m_vertices)
                    if (v.color.r + v.color.g + v.color.b > 0.25f || v.color.r > 0.1f)
                        v.color = glm::mix(v.color, glm::vec3(0.42f, 0.08f, 0.07f), 0.85f);
            slot.mesh->updateVertices(m_vertices, bounds);
            slot.still = still;
        }
        out.push_back({slot.mesh.get(), glm::mat3(1.0f), anchor});
    }
    for (auto it = m_slots.begin(); it != m_slots.end();)
        it = it->second.seen ? std::next(it) : m_slots.erase(it);

    // Birds.
    for (const Bird& b : w.birds()) {
        const glm::vec3 pos = glm::mix(b.previousPosition, b.position, blend);
        if (glm::length(pos - viewPos) > 500.0f)
            continue;
        const int k = int(b.kind) * 3;
        float yaw = b.yaw;
        const glm::quat body = glm::angleAxis(yaw, glm::vec3(0, 1, 0)) * glm::angleAxis(b.landed ? 0.0f : -b.bank, glm::vec3(0, 0, 1)) *
                               (b.dead && b.landed ? glm::angleAxis(1.5f, glm::vec3(0, 0, 1)) : glm::quat(1, 0, 0, 0));
        out.push_back({m_birdParts[size_t(k)].get(), glm::mat3_cast(body), pos});
        float flapAngle = b.flapRate > 0.0f ? std::sin(b.flap * 2.0f * kPi) * 0.85f : 0.12f;
        glm::quat folded(1, 0, 0, 0);
        if (b.landed || b.dead) {
            flapAngle = -0.2f;
            folded = glm::angleAxis(1.35f, glm::vec3(0, 1, 0));
        }
        const float shoulder = b.kind == BirdKind::Goose ? 0.11f : 0.06f;
        for (int side = 0; side < 2; ++side) {
            const float s = side == 0 ? 1.0f : -1.0f;
            const glm::quat wing = body * glm::angleAxis(-flapAngle * s, glm::vec3(0, 0, 1)) *
                                   (side == 0 ? glm::inverse(folded) : folded);
            out.push_back({m_birdParts[size_t(k + 1 + side)].get(), glm::mat3_cast(wing), pos + body * glm::vec3(s * shoulder, 0.03f, 0.04f)});
        }
    }
}

void AnimalMeshes::drawTracks(const WildlifeSystem& w, const World& world, const glm::vec3& around, bool highlight,
                              std::vector<redline::MeshInstance>& out)
{
    const float now = w.time();
    if (now - m_tracksBuiltAt > 0.5f || highlight != m_tracksHighlight || glm::distance(around, m_tracksAround) > 8.0f) {
        m_tracksBuiltAt = now;
        m_tracksHighlight = highlight;
        m_tracksAround = around;
        MeshBuilder mb;
        const float range = highlight ? 70.0f : 35.0f;
        for (const TrackPrint& t : w.tracks()) {
            const glm::vec2 d = t.position - glm::vec2(around.x, around.z);
            if (glm::dot(d, d) > range * range)
                continue;
            const float age = now - t.time;
            const float fresh = std::clamp(1.0f - age / 240.0f, 0.0f, 1.0f);
            const glm::vec2 f(std::sin(t.yaw), std::cos(t.yaw)), s(f.y, -f.x);
            const float y = world.groundHeight(t.position) + 0.035f;
            glm::vec3 col;
            Material mat = Material::Plain;
            if (t.blood) {
                col = highlight ? glm::vec3(1.0f, 0.12f, 0.08f) * (0.4f + 0.6f * fresh) : glm::vec3(0.32f, 0.03f, 0.02f);
                if (highlight)
                    mat = Material::Emissive;
            } else {
                col = highlight ? glm::mix(glm::vec3(0.5f, 0.45f, 0.35f), glm::vec3(1.0f, 0.82f, 0.35f), fresh) : glm::vec3(0.17f, 0.13f, 0.1f);
                if (highlight)
                    mat = Material::Emissive;
            }
            auto quad = [&](glm::vec2 c, float len, float wid) {
                const glm::vec2 a = f * (len * 0.5f), b = s * (wid * 0.5f);
                const glm::vec3 p0(c.x - a.x - b.x, y, c.y - a.y - b.y), p1(c.x - a.x + b.x, y, c.y - a.y + b.y),
                    p2(c.x + a.x + b.x, y, c.y + a.y + b.y), p3(c.x + a.x - b.x, y, c.y + a.y - b.y);
                mb.quad(p0, p1, p2, p3, col, mat);
                mb.quad(p0, p3, p2, p1, col, mat);
            };
            if (t.blood) {
                quad(t.position, t.size, t.size * 0.8f);
                continue;
            }
            const SpeciesInfo& sp = species(t.species);
            if (!sp.canid && sp.stocky < 0.5f && !sp.longEars) {
                // A cloven hoof: two halves.
                quad(t.position + s * (t.size * 0.17f), t.size, t.size * 0.3f);
                quad(t.position - s * (t.size * 0.17f), t.size, t.size * 0.3f);
            } else {
                // A pad and toes.
                quad(t.position - f * (t.size * 0.12f), t.size * 0.5f, t.size * 0.55f);
                for (int i = 0; i < 4; ++i) {
                    const float off = (float(i) - 1.5f) * t.size * 0.18f;
                    quad(t.position + f * (t.size * (0.25f + (i == 1 || i == 2 ? 0.07f : 0.0f))) + s * off, t.size * 0.2f, t.size * 0.15f);
                }
            }
        }
        m_tracks = mb.data().empty() ? nullptr : std::make_unique<redline::Mesh>(mb.data());
    }
    if (m_tracks)
        out.push_back({m_tracks.get(), glm::mat3(1.0f), glm::vec3(0.0f)});
}

} // namespace sandbox::wildlife
