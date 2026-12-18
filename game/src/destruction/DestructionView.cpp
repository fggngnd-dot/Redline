#include "destruction/DestructionView.h"

#include "Random.h"

#include <redline/MeshBuilder.h>

#include <algorithm>
#include <cmath>
#include <glm/geometric.hpp>
#include <glm/gtc/quaternion.hpp>
#include <set>

namespace sandbox::destruction {

using redline::Material;
using redline::MeshBuilder;
using redline::MeshData;
using redline::MeshInstance;
using redline::Vertex;

DestructionView::DestructionView()
{
    for (size_t m = 0; m < size_t(StructMat::Count); ++m) {
        MeshBuilder mb;
        mb.ellipsoid({0.0f, 0.0f, 0.0f}, {0.5f, 0.4f, 0.5f}, materialInfo(StructMat(m)).dust, Material::Plain, 12, 8);
        m_dust[m] = std::make_unique<redline::Mesh>(mb.data());
    }
}

DestructionView::~DestructionView() = default;

MeshData DestructionView::chunkMesh(const Structure& s, const std::vector<int>& chunks, const std::vector<glm::vec3>& offsets,
                                    const glm::quat& rotation)
{
    MeshData out;
    const glm::mat3 rot = glm::mat3_cast(rotation);
    for (size_t k = 0; k < chunks.size(); ++k) {
        const Chunk& c = s.chunks()[size_t(chunks[k])];
        const Element& el = s.spec().elements[size_t(c.element)];
        const glm::vec3 offset = k < offsets.size() ? offsets[k] : glm::vec3(0.0f);
        for (const Face& f : c.cell.faces) {
            const bool cut = isCut(f.tag) || f.tag >= int(el.skins.size());
            const Skin& skin = cut ? el.core : el.skins[size_t(f.tag)];
            // Broken faces: the material's core colour under the skin's tint, a little darker.
            const glm::vec3 tint = cut ? skin.tint * materialInfo(c.mat).core * 1.25f : skin.tint;
            const glm::vec3 n = rot * f.n;
            const auto base = uint32_t(out.vertices.size());
            for (const glm::vec3& p : f.points) {
                Vertex v;
                v.position = rot * (p - c.centroid) + offset;
                v.normal = n;
                v.color = tint;
                v.material = float(int(skin.material));
                v.uv = MeshBuilder::planarUV(p, f.n);
                v.layer = float(skin.texture);
                out.vertices.push_back(v);
                out.bounds.include(v.position);
            }
            for (uint32_t i = 1; i + 1 < uint32_t(f.points.size()); ++i)
                out.indices.insert(out.indices.end(), {base, base + i, base + i + 1});
        }
    }
    return out;
}

void DestructionView::puff(const glm::vec3& at, const glm::vec3& velocity, float size, float growth, float life, float opacity,
                           StructMat mat)
{
    if (m_puffs.size() >= kMaxPuffs) {
        // The oldest goes (it's the faintest).
        auto oldest = std::max_element(m_puffs.begin(), m_puffs.end(),
                                       [](const Puff& a, const Puff& b) { return a.age / a.life < b.age / b.life; });
        *oldest = m_puffs.back();
        m_puffs.pop_back();
    }
    Puff p;
    p.position = at;
    p.velocity = velocity;
    p.size = size;
    p.growth = growth;
    p.life = life;
    p.opacity = opacity;
    p.colour = int(mat);
    m_puffs.push_back(p);
}

void DestructionView::addEvents(const std::vector<DestructionEvent>& events)
{
    for (const DestructionEvent& e : events) {
        Random r(hashOf(m_seed++, 77));
        auto jitter = [&](float a) { return glm::vec3(r.range(-a, a), r.range(0.0f, a), r.range(-a, a)); };
        switch (e.kind) {
        case DestructionEvent::Kind::Wake: break;
        case DestructionEvent::Kind::Creak:
            puff(e.position, glm::vec3(0.0f, -0.4f, 0.0f), 0.35f, 0.25f, 3.0f, 0.25f, e.mat);
            break;
        case DestructionEvent::Kind::Snap:
            puff(e.position, jitter(0.6f), 0.6f, 0.5f, 4.0f, 0.4f, e.mat);
            break;
        case DestructionEvent::Kind::Smash:
            for (int i = 0; i < 2; ++i)
                puff(e.position + jitter(0.3f), jitter(1.5f), 0.8f, 0.9f, 5.0f, 0.5f, e.mat);
            break;
        case DestructionEvent::Kind::Land: {
            const int n = std::clamp(int(e.size / 600.0f), 1, 6);
            for (int i = 0; i < n; ++i) {
                const glm::vec3 out = glm::vec3(r.range(-1.0f, 1.0f), 0.0f, r.range(-1.0f, 1.0f));
                puff(e.position + out * 0.6f, out * r.range(1.0f, 3.0f) + glm::vec3(0, 0.4f, 0), 1.0f + 0.25f * float(n),
                     1.2f, 9.0f, 0.55f, e.mat);
            }
            break;
        }
        case DestructionEvent::Kind::Collapse: {
            // The collapse cloud: a ring that rolls out low along the street and hangs.
            const int n = 28;
            for (int i = 0; i < n; ++i) {
                const float a = float(i) / float(n) * 6.2831853f + r.range(-0.1f, 0.1f);
                const glm::vec3 dir{std::cos(a), 0.0f, std::sin(a)};
                puff(e.position + dir * e.size * 0.35f + glm::vec3(0.0f, 1.0f, 0.0f), dir * r.range(3.0f, 6.5f) + glm::vec3(0, 0.3f, 0),
                     3.0f, 1.6f, 22.0f, 0.65f, e.mat);
            }
            for (int i = 0; i < 8; ++i)
                puff(e.position + jitter(e.size * 0.3f) + glm::vec3(0.0f, 2.0f, 0.0f), glm::vec3(0.0f, r.range(0.8f, 2.0f), 0.0f),
                     4.0f, 1.2f, 26.0f, 0.6f, e.mat);
            break;
        }
        }
    }
}

void DestructionView::clear()
{
    m_puffs.clear();
    m_built.clear();
    m_pieceMeshes.clear();
}

void DestructionView::update(float dt, const glm::vec3& wind)
{
    for (size_t i = 0; i < m_puffs.size();) {
        Puff& p = m_puffs[i];
        p.age += dt;
        if (p.age >= p.life) {
            p = m_puffs.back();
            m_puffs.pop_back();
            continue;
        }
        // Dust is heavy: it slows quickly, drifts with the wind, sinks a little.
        p.velocity *= std::exp(-1.1f * dt);
        p.velocity += (wind * 0.35f - p.velocity * 0.0f) * dt + glm::vec3(0.0f, -0.05f, 0.0f) * dt;
        p.position += p.velocity * dt;
        p.position.y = std::max(p.position.y, p.size * 0.3f - 0.5f);
        p.size += p.growth * dt * std::exp(-p.age * 0.15f);
        ++i;
    }
}

void DestructionView::draw(const DestructionSystem& system, float blend, const glm::vec3& viewPos,
                           std::vector<MeshInstance>& out)
{
    // What stands and what has come to rest.
    std::set<const Structure*> seen;
    for (const LiveStructure& s : system.structures()) {
        const Structure* key = s.structure.get();
        seen.insert(key);
        Built& b = m_built[key];
        if (b.version != s.version || (!b.standing && !b.rubble)) {
            b.version = s.version;
            const StructureSpec& sp = key->spec();
            b.origin = {sp.lo.x, sp.baseY, sp.lo.y};
            std::vector<int> standing;
            std::vector<glm::vec3> offsets;
            for (size_t i = 0; i < key->chunks().size(); ++i)
                if (key->chunks()[i].attached) {
                    standing.push_back(int(i));
                    offsets.push_back(key->chunks()[i].centroid - b.origin);
                }
            MeshData d = chunkMesh(*key, standing, offsets, glm::quat(1, 0, 0, 0));
            b.standing = d.vertices.empty() ? nullptr : std::make_unique<redline::Mesh>(d);
            MeshData rd;
            for (const Settled& st : s.rubble) {
                MeshData one = chunkMesh(*key, {st.chunk}, {st.position - b.origin}, st.rotation);
                const auto base = uint32_t(rd.vertices.size());
                rd.vertices.insert(rd.vertices.end(), one.vertices.begin(), one.vertices.end());
                for (uint32_t idx : one.indices)
                    rd.indices.push_back(base + idx);
                rd.bounds.include(one.bounds.min);
                rd.bounds.include(one.bounds.max);
            }
            b.rubble = rd.vertices.empty() ? nullptr : std::make_unique<redline::Mesh>(rd);
        }
        if (b.standing)
            out.push_back({b.standing.get(), glm::mat3(1.0f), b.origin});
        if (b.rubble)
            out.push_back({b.rubble.get(), glm::mat3(1.0f), b.origin});
    }
    for (auto it = m_built.begin(); it != m_built.end();)
        it = seen.count(it->first) ? std::next(it) : m_built.erase(it);

    // Falling pieces.
    std::set<uint32_t> bodies;
    for (const Piece& p : system.pieces()) {
        const uint32_t id = p.body.GetIndexAndSequenceNumber();
        bodies.insert(id);
        auto& mesh = m_pieceMeshes[id];
        if (!mesh) {
            const Structure& st = *system.structures()[size_t(p.structure)].structure;
            mesh = std::make_unique<redline::Mesh>(chunkMesh(st, p.chunks, p.offsets, glm::quat(1, 0, 0, 0)));
        }
        const glm::vec3 pos = glm::mix(p.previous, p.current, blend);
        const glm::quat rot = glm::slerp(p.previousRot, p.currentRot, blend);
        out.push_back({mesh.get(), glm::mat3_cast(rot), pos});
    }
    for (auto it = m_pieceMeshes.begin(); it != m_pieceMeshes.end();)
        it = bodies.count(it->first) ? std::next(it) : m_pieceMeshes.erase(it);

    // Dust: fades in fast, out slowly; thinner when you're inside it (so it never blinds).
    for (const Puff& p : m_puffs) {
        const float t = p.age / p.life;
        float a = p.opacity * std::min(1.0f, p.age * 4.0f) * (1.0f - t) * (1.0f - t);
        const float d = glm::length(viewPos - p.position);
        if (d < p.size * 0.8f)
            a *= std::max(0.15f, d / (p.size * 0.8f));
        if (a < 0.01f)
            continue;
        out.push_back({m_dust[size_t(p.colour)].get(), glm::mat3(p.size * 1.6f), p.position, glm::vec4(a, 0, 0, 288)});
    }
}

} // namespace sandbox::destruction
