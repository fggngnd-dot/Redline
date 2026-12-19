#include "destruction/HeroView.h"

#include <redline/MeshBuilder.h>

#include <glm/gtc/quaternion.hpp>

namespace sandbox::destruction {

using redline::Material;

namespace {

void addPiece(redline::MeshData& out, const HeroPiece& p, const glm::quat& rot, const glm::vec3& at)
{
    const HeroSkin skin = heroSkin(p.mat, p.colour);
    const glm::vec3 broken = materialInfo(p.mat).core;
    for (const Face& f : p.faces) {
        if (f.points.size() < 3)
            continue;
        // The big outer and inner faces keep the skin; the narrow edges are broken material.
        const bool edge = f.area() < 0.35f * p.radius() * p.radius();
        const glm::vec3 c = edge ? glm::mix(skin.tint, broken * 1.2f, 0.5f) : skin.tint;
        const glm::vec3 n = rot * f.n;
        const auto base = uint32_t(out.vertices.size());
        for (const glm::vec3& q : f.points) {
            redline::Vertex v;
            v.position = at + rot * q;
            v.normal = n;
            v.color = c;
            v.material = float(int(skin.material));
            // Texture coordinates from the piece's own frame: the skin rides with it as it falls.
            v.uv = redline::MeshBuilder::planarUV(q, f.n);
            v.layer = float(skin.texture);
            out.vertices.push_back(v);
            out.bounds.include(v.position);
        }
        for (uint32_t i = 1; i + 1 < uint32_t(f.points.size()); ++i)
            out.indices.insert(out.indices.end(), {base, base + i, base + i + 1});
    }
}

} // namespace

redline::MeshData HeroView::pieceMesh(const HeroPiece& p)
{
    redline::MeshData out;
    addPiece(out, p, glm::quat(1, 0, 0, 0), glm::vec3(0.0f));
    return out;
}

redline::MeshData HeroView::ruinMesh(const HeroBake& bake)
{
    redline::MeshData out;
    for (size_t i = 0; i < bake.pieces.size(); ++i) {
        const HeroKey k = bake.sample(i, bake.duration());
        if (k.position.y > -10.0f)
            addPiece(out, bake.pieces[i], k.rotation, k.position);
    }
    return out;
}

void HeroView::clear()
{
    for (auto& m : m_intact)
        m.reset();
    for (auto& v : m_pieces)
        v.clear();
    for (auto& m : m_ruin)
        m.reset();
}

void HeroView::draw(const HeroSystem& system, const glm::vec3& viewPos, std::vector<redline::MeshInstance>& out)
{
    for (const HeroSite& s : system.sites()) {
        const float far = heroHeight(s.kind) * 25.0f + 600.0f;
        if (glm::distance(glm::vec2(viewPos.x, viewPos.z), glm::vec2(s.base.x, s.base.z)) > far)
            continue;
        const size_t k = size_t(s.kind);
        const glm::mat3 R = glm::mat3_cast(s.rotation());
        switch (s.state) {
        case HeroSite::State::Standing:
            if (!s.cityBaked) {
                if (!m_intact[k]) {
                    redline::MeshBuilder mb;
                    buildHeroIntact(mb, s.kind);
                    m_intact[k] = std::make_unique<redline::Mesh>(mb.data());
                }
                out.push_back({m_intact[k].get(), R, s.base});
            }
            break;
        case HeroSite::State::Falling: {
            const HeroBake* b = system.bake(s.kind);
            if (!b)
                break;
            if (m_pieces[k].empty())
                for (const HeroPiece& p : b->pieces)
                    m_pieces[k].push_back(std::make_unique<redline::Mesh>(pieceMesh(p)));
            for (size_t i = 0; i < b->pieces.size(); ++i) {
                const HeroKey key = b->sample(i, s.t);
                if (key.position.y < -10.0f)
                    continue;
                out.push_back({m_pieces[k][i].get(), glm::mat3_cast(s.rotation() * key.rotation), s.toWorld(key.position)});
            }
            break;
        }
        case HeroSite::State::Down: {
            const HeroBake* b = system.bake(s.kind);
            if (!b)
                break;
            if (!m_ruin[k])
                m_ruin[k] = std::make_unique<redline::Mesh>(ruinMesh(*b));
            out.push_back({m_ruin[k].get(), R, s.base});
            break;
        }
        case HeroSite::State::Cleared: break;
        }
    }
}

} // namespace sandbox::destruction
