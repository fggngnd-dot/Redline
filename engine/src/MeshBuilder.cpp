#include "redline/MeshBuilder.h"
#include <cmath>
#include <glm/geometric.hpp>
#include <glm/mat3x3.hpp>

namespace redline {

glm::vec2 MeshBuilder::planarUV(const glm::vec3& p, const glm::vec3& n)
{
    const glm::vec3 a = glm::abs(n);
    if (a.y >= a.x && a.y >= a.z)
        return {p.x, n.y >= 0.0f ? -p.z : p.z}; // floors and ceilings: seen from above, X right, -Z up
    // Walls: u runs to the right as you face the wall, v runs down (image rows), in metres.
    if (a.x >= a.z)
        return {n.x >= 0.0f ? -p.z : p.z, -p.y};
    return {n.z >= 0.0f ? p.x : -p.x, -p.y};
}

uint32_t MeshBuilder::vertex(const Vertex& v)
{
    m_data.vertices.push_back(v);
    m_data.bounds.include(v.position);
    return uint32_t(m_data.vertices.size() - 1);
}

void MeshBuilder::append(const MeshData& data, const glm::mat3& rotation, const glm::vec3& offset)
{
    const auto base = uint32_t(m_data.vertices.size());
    for (const Vertex& v : data.vertices) {
        Vertex w = v;
        w.position = rotation * (v.position + data.origin) + offset;
        w.normal = rotation * v.normal;
        m_data.vertices.push_back(w);
        m_data.bounds.include(w.position);
    }
    for (uint32_t i : data.indices)
        m_data.indices.push_back(base + i);
}

void MeshBuilder::quad(const glm::vec3& a, const glm::vec3& b, const glm::vec3& c, const glm::vec3& d,
                       const glm::vec3& color, Material material)
{
    const glm::vec3 n = glm::normalize(glm::cross(b - a, c - a));
    const auto base = uint32_t(m_data.vertices.size());
    const float mat = float(material);
    for (const glm::vec3& p : {a, b, c, d}) {
        m_data.vertices.push_back({p, n, color, mat, planarUV(p, n) + textureOffset, float(texture)});
        m_data.bounds.include(p);
    }
    m_data.indices.insert(m_data.indices.end(), {base, base + 1, base + 2, base, base + 2, base + 3});
}

void MeshBuilder::triangle(const glm::vec3& a, const glm::vec3& b, const glm::vec3& c, const glm::vec3& color,
                           Material material)
{
    const glm::vec3 n = glm::normalize(glm::cross(b - a, c - a));
    const auto base = uint32_t(m_data.vertices.size());
    const float mat = float(material);
    for (const glm::vec3& p : {a, b, c}) {
        m_data.vertices.push_back({p, n, color, mat, planarUV(p, n) + textureOffset, float(texture)});
        m_data.bounds.include(p);
    }
    m_data.indices.insert(m_data.indices.end(), {base, base + 1, base + 2});
}

void MeshBuilder::quadXZ(float x0, float z0, float x1, float z1, float y, const glm::vec3& color, Material material)
{
    // Counter-clockwise seen from above (+Y), so the normal points up.
    quad({x0, y, z1}, {x1, y, z1}, {x1, y, z0}, {x0, y, z0}, color, material);
}

void MeshBuilder::box(const glm::vec3& lo, const glm::vec3& hi, const glm::vec3& color, Material material,
                      bool skipBottom)
{
    const glm::vec3 p000{lo.x, lo.y, lo.z}, p100{hi.x, lo.y, lo.z}, p010{lo.x, hi.y, lo.z}, p110{hi.x, hi.y, lo.z};
    const glm::vec3 p001{lo.x, lo.y, hi.z}, p101{hi.x, lo.y, hi.z}, p011{lo.x, hi.y, hi.z}, p111{hi.x, hi.y, hi.z};

    quad(p001, p101, p111, p011, color, material); // +Z
    quad(p100, p000, p010, p110, color, material); // -Z
    quad(p101, p100, p110, p111, color, material); // +X
    quad(p000, p001, p011, p010, color, material); // -X
    quad(p011, p111, p110, p010, color, material); // +Y (top)
    if (!skipBottom)
        quad(p000, p100, p101, p001, color, material); // -Y
}

void MeshBuilder::loft(const std::vector<LoftRing>& rings, const glm::vec3& sideA, const glm::vec3& sideB,
                       int segments, Material material, bool capStart, bool capEnd)
{
    if (rings.size() < 2 || segments < 3)
        return;
    const float mat = float(material);
    const auto base = uint32_t(m_data.vertices.size());
    const int perRing = segments + 1; // the seam vertex is repeated so colours and normals stay continuous
    constexpr float kTau = 6.28318530718f;

    for (const LoftRing& r : rings)
        for (int i = 0; i <= segments; ++i) {
            const float t = kTau * float(i) / float(segments);
            const glm::vec3 p = r.center + std::cos(t) * r.ra * sideA + std::sin(t) * r.rb * sideB;
            m_data.vertices.push_back({p, glm::vec3(0.0f), r.color, mat, glm::vec2(0.0f), -1.0f});
            m_data.bounds.include(p);
        }

    // Wind each quad so it faces away from the loft's axis, and add its
    // normal to its corners (smooth shading).
    std::vector<glm::vec3> normals(rings.size() * size_t(perRing), glm::vec3(0.0f));
    for (size_t r = 0; r + 1 < rings.size(); ++r)
        for (int i = 0; i < segments; ++i) {
            const uint32_t a = uint32_t(r * perRing + i), b = a + 1, c = a + uint32_t(perRing) + 1,
                           d = a + uint32_t(perRing);
            const glm::vec3& pa = m_data.vertices[base + a].position;
            const glm::vec3& pb = m_data.vertices[base + b].position;
            const glm::vec3& pc = m_data.vertices[base + c].position;
            const glm::vec3& pd = m_data.vertices[base + d].position;
            glm::vec3 n = glm::cross(pb - pa, pd - pa) + glm::cross(pd - pc, pb - pc);
            const glm::vec3 axisMid = (rings[r].center + rings[r + 1].center) * 0.5f;
            const glm::vec3 out = (pa + pb + pc + pd) * 0.25f - axisMid;
            const bool flip = glm::dot(n, out) < 0.0f;
            if (flip)
                n = -n;
            for (uint32_t k : {a, b, c, d})
                normals[k] += n;
            if (!flip)
                m_data.indices.insert(m_data.indices.end(), {base + a, base + b, base + c, base + a, base + c, base + d});
            else
                m_data.indices.insert(m_data.indices.end(), {base + a, base + c, base + b, base + a, base + d, base + c});
        }
    // The seam's two copies share one normal.
    for (size_t r = 0; r < rings.size(); ++r) {
        glm::vec3& first = normals[r * perRing];
        glm::vec3& last = normals[r * perRing + size_t(segments)];
        first = last = first + last;
    }
    for (size_t k = 0; k < normals.size(); ++k) {
        const float len = glm::length(normals[k]);
        m_data.vertices[base + k].normal = len > 1e-12f ? normals[k] / len : glm::vec3(0.0f, 1.0f, 0.0f);
    }
    // Texture coordinates wrap around the tube (metres around, metres along).
    {
        float along = 0.0f;
        for (size_t r = 0; r < rings.size(); ++r) {
            if (r > 0)
                along += glm::length(rings[r].center - rings[r - 1].center);
            const float around = kTau * 0.5f * (rings[r].ra + rings[r].rb);
            for (int i = 0; i <= segments; ++i) {
                Vertex& v = m_data.vertices[base + r * perRing + size_t(i)];
                v.uv = glm::vec2(around * float(i) / float(segments), -along) + textureOffset;
                v.layer = float(texture);
            }
        }
    }

    // End caps: flat fans.
    auto cap = [&](size_t ringIndex, const glm::vec3& outward) {
        const LoftRing& r = rings[ringIndex];
        const glm::vec3 n = glm::normalize(outward);
        const auto c0 = uint32_t(m_data.vertices.size());
        m_data.vertices.push_back({r.center, n, r.color, mat, planarUV(r.center, n), float(texture)});
        for (int i = 0; i < segments; ++i) {
            const float t = kTau * float(i) / float(segments);
            const glm::vec3 p = r.center + std::cos(t) * r.ra * sideA + std::sin(t) * r.rb * sideB;
            m_data.vertices.push_back({p, n, r.color, mat, planarUV(p, n), float(texture)});
        }
        for (int i = 0; i < segments; ++i) {
            const uint32_t a = c0 + 1 + uint32_t(i), b = c0 + 1 + uint32_t((i + 1) % segments);
            const glm::vec3 fn = glm::cross(m_data.vertices[a].position - r.center, m_data.vertices[b].position - r.center);
            if (glm::dot(fn, n) >= 0.0f)
                m_data.indices.insert(m_data.indices.end(), {c0, a, b});
            else
                m_data.indices.insert(m_data.indices.end(), {c0, b, a});
        }
    };
    if (capStart && (rings.front().ra > 1e-5f || rings.front().rb > 1e-5f))
        cap(0, rings.front().center - rings[1].center);
    if (capEnd && (rings.back().ra > 1e-5f || rings.back().rb > 1e-5f))
        cap(rings.size() - 1, rings.back().center - rings[rings.size() - 2].center);
}

void MeshBuilder::ellipsoid(const glm::vec3& center, const glm::vec3& radii, const glm::vec3& color,
                            Material material, int segments, int rings)
{
    std::vector<LoftRing> profile;
    for (int i = 0; i <= rings; ++i) {
        const float phi = 3.14159265f * float(i) / float(rings); // 0 at the bottom pole
        const float s = std::sin(phi);
        profile.push_back({center + glm::vec3(0.0f, -radii.y * std::cos(phi), 0.0f), radii.x * s, radii.z * s, color});
    }
    loft(profile, {1, 0, 0}, {0, 0, -1}, segments, material, false, false);
}

void MeshBuilder::cylinder(const glm::vec3& base, float radius, float height, const glm::vec3& color,
                           Material material, int segments, bool capBottom, bool capTop)
{
    loft({{base, radius, radius, color}, {base + glm::vec3(0, height, 0), radius, radius, color}}, {1, 0, 0}, {0, 0, -1},
         segments, material, capBottom, capTop);
}

void MeshBuilder::transformFrom(size_t firstVertex, const glm::mat3& rotation, const glm::vec3& offset)
{
    for (size_t i = firstVertex; i < m_data.vertices.size(); ++i) {
        Vertex& v = m_data.vertices[i];
        v.position = rotation * v.position + offset;
        v.normal = rotation * v.normal;
    }
    // Bounds may now be stale for these vertices: rebuild them.
    m_data.bounds = Bounds{};
    for (const Vertex& v : m_data.vertices)
        m_data.bounds.include(v.position);
}

} // namespace redline
