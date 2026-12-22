#include "Sculpt.h"

#include <glm/geometric.hpp>

#include <map>

namespace farwake {

namespace {
glm::vec3 sideOf(const glm::vec3& d)
{
    return glm::normalize(glm::cross(d, std::abs(d.y) < 0.9f ? glm::vec3(0, 1, 0) : glm::vec3(1, 0, 0)));
}
Paint blend(const Paint& a, const Paint& b, float t)
{
    Paint p = t < 0.5f ? a : b;
    p.color = glm::mix(a.color, b.color, t);
    p.glow = lerp(a.glow, b.glow, t);
    return p;
}
} // namespace

uint32_t Sculpt::vertex(const glm::vec3& p, const glm::vec3& n, const Paint& c)
{
    const float code = float(c.pattern) + std::clamp(c.patternScale, 0.02f, 0.95f);
    m_data.vertices.push_back({p, n, glm::clamp(c.color, glm::vec3(0), glm::vec3(1)), float(material), {c.glow, code}, layer});
    return uint32_t(m_data.vertices.size() - 1);
}

void Sculpt::tube(const std::vector<glm::vec3>& path, const std::vector<float>& radius, const Paint& from, const Paint& to, int sides, bool caps)
{
    const int n = int(path.size());
    glm::vec3 side(0);
    const uint32_t first = uint32_t(size());
    for (int i = 0; i < n; ++i) {
        const glm::vec3 d = glm::normalize(path[size_t(std::min(i + 1, n - 1))] - path[size_t(std::max(i - 1, 0))]);
        if (i == 0)
            side = sideOf(d);
        side = glm::normalize(side - d * glm::dot(side, d)); // carried along, so it never twists
        const glm::vec3 other = glm::cross(d, side);
        const Paint c = blend(from, to, float(i) / float(std::max(n - 1, 1)));
        for (int k = 0; k < sides; ++k) {
            const float a = float(k) / float(sides) * 6.2831853f;
            const glm::vec3 out = side * std::cos(a) + other * std::sin(a);
            vertex(path[size_t(i)] + out * radius[size_t(i)], out, c);
        }
    }
    auto id = [&](int i, int k) { return first + uint32_t(i * sides + k % sides); };
    for (int i = 0; i + 1 < n; ++i)
        for (int k = 0; k < sides; ++k) {
            triangle(id(i, k), id(i, k + 1), id(i + 1, k + 1));
            triangle(id(i, k), id(i + 1, k + 1), id(i + 1, k));
        }
    if (caps) {
        const glm::vec3 d0 = glm::normalize(path[0] - path[1]), d1 = glm::normalize(path[size_t(n - 1)] - path[size_t(n - 2)]);
        const uint32_t a = vertex(path[0] + d0 * radius[0] * 0.4f, d0, from), b = vertex(path.back() + d1 * radius.back() * 0.4f, d1, to);
        for (int k = 0; k < sides; ++k) {
            triangle(a, id(0, k + 1), id(0, k));
            triangle(b, id(n - 1, k), id(n - 1, k + 1));
        }
    }
}

void Sculpt::blob(const glm::vec3& at, const glm::vec3& radii, const Paint& top, const Paint& bottom, int sides, int rings, float bumps, uint32_t seed)
{
    const uint32_t first = uint32_t(size());
    for (int j = 0; j <= rings; ++j) {
        const float v = float(j) / float(rings) * 3.14159265f;
        for (int k = 0; k <= sides; ++k) {
            const float a = float(k % sides) / float(sides) * 6.2831853f;
            const glm::vec3 d(std::sin(v) * std::cos(a), -std::cos(v), std::sin(v) * std::sin(a));
            const float r = 1.0f + bumps * noise3(seed, d.x * 2.3, d.y * 2.3, d.z * 2.3) * 1.4f;
            vertex(at + d * radii * r, glm::normalize(d / radii), blend(bottom, top, smooth(-0.9f, 0.7f, d.y)));
        }
    }
    const uint32_t w = uint32_t(sides + 1);
    for (int j = 0; j < rings; ++j)
        for (int k = 0; k < sides; ++k) {
            const uint32_t a = first + uint32_t(j) * w + uint32_t(k);
            if (j > 0) {
                triangle(a, a + w + 1, a + 1);
            }
            if (j + 1 < rings) {
                triangle(a, a + w, a + w + 1);
            } else {
                // the last ring closes on the pole
            }
        }
}

void Sculpt::cap(const glm::vec3& at, float radius, float height, const Paint& top, const Paint& under, int sides, float wobble, uint32_t seed)
{
    // Rings from the crown out to the rim, then back in underneath.
    const std::vector<glm::vec2> line = {{0.0f, 1.0f}, {0.3f, 0.95f}, {0.6f, 0.76f}, {0.85f, 0.42f}, {1.0f, 0.02f}, {0.97f, -0.1f}, {0.6f, 0.1f}, {0.08f, 0.22f}};
    const uint32_t first = uint32_t(size());
    for (size_t i = 0; i < line.size(); ++i)
        for (int k = 0; k <= sides; ++k) {
            const float a = float(k % sides) / float(sides) * 6.2831853f;
            const float r = radius * line[i].x * (1.0f + wobble * noise3(seed, std::cos(a) * 1.6, std::sin(a) * 1.6, 0.3) * 1.5f);
            const glm::vec2 before = line[i ? i - 1 : 0], after = line[std::min(i + 1, line.size() - 1)];
            const glm::vec2 along = (after - before) * glm::vec2(radius, height);
            const glm::vec3 n = glm::normalize(glm::vec3(std::cos(a) * -along.y, along.x, std::sin(a) * -along.y) + glm::vec3(0, i == 0 ? 1.0f : 0.0f, 0));
            vertex(at + glm::vec3(std::cos(a) * r, line[i].y * height, std::sin(a) * r), n, i < 5 ? top : under);
        }
    const uint32_t w = uint32_t(sides + 1);
    for (uint32_t i = 0; i + 1 < uint32_t(line.size()); ++i)
        for (uint32_t k = 0; k < uint32_t(sides); ++k) {
            const uint32_t a = first + i * w + k;
            triangle(a, a + 1, a + w + 1);
            triangle(a, a + w + 1, a + w);
        }
}

void Sculpt::leaf(const glm::vec3& base, const glm::vec3& dirIn, const glm::vec3& up, float length, float width, float droop, const Paint& stem, const Paint& tip, int parts)
{
    glm::vec3 dir = glm::normalize(dirIn);
    const glm::vec3 side = glm::normalize(glm::cross(dir, up) + glm::vec3(1e-4f, 0, 0));
    glm::vec3 at = base;
    std::vector<uint32_t> fl, fr, bl, br;
    for (int i = 0; i <= parts; ++i) {
        const float t = float(i) / float(parts);
        const float w = width * 0.5f * std::sin(std::min(t * 1.25f + 0.12f, 1.0f) * 1.5708f) * (1.0f - std::pow(t, 3.0f)) + 0.002f;
        const glm::vec3 n = glm::normalize(glm::cross(side, dir));
        const Paint c = blend(stem, tip, t);
        // Bent along the middle, so light catches the halves differently.
        fl.push_back(vertex(at - side * w, glm::normalize(n + side * 0.25f), c));
        fr.push_back(vertex(at + side * w, glm::normalize(n - side * 0.25f), c));
        bl.push_back(vertex(at - side * w, glm::normalize(-n + side * 0.25f), c));
        br.push_back(vertex(at + side * w, glm::normalize(-n - side * 0.25f), c));
        at += dir * (length / float(parts));
        dir = glm::normalize(dir - glm::vec3(0, droop / float(parts) * 2.0f, 0));
    }
    for (size_t i = 0; i + 1 < fl.size(); ++i) {
        triangle(fl[i], fr[i], fr[i + 1]);
        triangle(fl[i], fr[i + 1], fl[i + 1]);
        triangle(br[i], bl[i], bl[i + 1]);
        triangle(br[i], bl[i + 1], br[i + 1]);
    }
}

void Sculpt::crystal(const glm::vec3& base, const glm::vec3& dirIn, float length, float radius, const Paint& foot, const Paint& point)
{
    const glm::vec3 d = glm::normalize(dirIn), s = sideOf(d), o = glm::cross(d, s);
    const glm::vec3 shoulder = base + d * length * 0.78f, tip = base + d * length;
    for (int k = 0; k < 6; ++k) {
        const float a0 = float(k) * 1.0471976f, a1 = a0 + 1.0471976f;
        const glm::vec3 r0 = s * std::cos(a0) + o * std::sin(a0), r1 = s * std::cos(a1) + o * std::sin(a1);
        const glm::vec3 n = glm::normalize(r0 + r1);
        const uint32_t a = vertex(base + r0 * radius * 0.8f, n, foot), b = vertex(base + r1 * radius * 0.8f, n, foot);
        const uint32_t c = vertex(shoulder + r1 * radius, n, point), e = vertex(shoulder + r0 * radius, n, point);
        triangle(a, b, c);
        triangle(a, c, e);
        const glm::vec3 m = glm::normalize(n + d * (radius / (length * 0.22f)));
        const uint32_t f = vertex(shoulder + r0 * radius, m, point), g = vertex(shoulder + r1 * radius, m, point), t = vertex(tip, m, point);
        triangle(f, g, t);
    }
}

void Sculpt::boulder(const glm::vec3& at, const glm::vec3& radii, const glm::vec3& color, uint32_t seed, int detail)
{
    // A ball, sliced flat by a dozen random planes, then roughened.
    Rng r(seed);
    std::vector<glm::vec4> cuts;
    for (int i = 0; i < 14; ++i) {
        const float z = r.range(-1, 1), a = r.range(0, 6.2831853f), q = std::sqrt(1 - z * z);
        cuts.push_back({q * std::cos(a), z, q * std::sin(a), r.range(0.62f, 0.92f)});
    }
    auto shape = [&](const glm::vec3& d) {
        float t = 1.0f;
        for (const glm::vec4& c : cuts)
            if (const float k = glm::dot(d, glm::vec3(c)); k > 0.05f)
                t = std::min(t, c.w / k);
        t *= 1.0f + 0.05f * noise3(seed, d.x * 5.0, d.y * 5.0, d.z * 5.0);
        return d * t * radii;
    };
    std::vector<glm::vec3> p;
    std::vector<uint32_t> tri;
    const int n = 3 << detail;
    std::map<std::tuple<int, int, int>, uint32_t> seen;
    auto corner = [&](int face, int i, int j) {
        glm::ivec3 c;
        const int k = face & 1 ? 0 : n;
        if (face / 2 == 0)
            c = {k, face & 1 ? j : i, face & 1 ? i : j};
        else if (face / 2 == 1)
            c = {face & 1 ? i : j, k, face & 1 ? j : i};
        else
            c = {face & 1 ? j : i, face & 1 ? i : j, k};
        const auto [it, fresh] = seen.try_emplace({c.x, c.y, c.z}, uint32_t(p.size()));
        if (fresh)
            p.push_back(shape(glm::normalize(glm::vec3(c) * (2.0f / float(n)) - 1.0f)));
        return it->second;
    };
    for (int f = 0; f < 6; ++f)
        for (int i = 0; i < n; ++i)
            for (int j = 0; j < n; ++j) {
                const uint32_t a = corner(f, i, j), b = corner(f, i + 1, j), c = corner(f, i + 1, j + 1), d = corner(f, i, j + 1);
                tri.insert(tri.end(), {a, b, c, a, c, d});
            }
    std::vector<glm::vec3> normal(p.size(), glm::vec3(0));
    for (size_t i = 0; i < tri.size(); i += 3) {
        const glm::vec3 k = glm::cross(p[tri[i + 1]] - p[tri[i]], p[tri[i + 2]] - p[tri[i]]);
        for (size_t e = 0; e < 3; ++e)
            normal[tri[i + e]] += k;
    }
    const uint32_t first = uint32_t(size());
    for (size_t i = 0; i < p.size(); ++i) {
        const float shade = 0.9f + 0.18f * noise3(seed + 3, p[i].x * 0.9, p[i].y * 0.9, p[i].z * 0.9);
        m_data.vertices.push_back({at + p[i], glm::normalize(normal[i]), color * shade, float(material), {1.0f, 0.0f}, layer});
    }
    for (const uint32_t i : tri)
        m_data.indices.push_back(first + i);
}

redline::MeshData Sculpt::finish()
{
    m_data.bounds = {};
    for (const redline::Vertex& v : m_data.vertices)
        m_data.bounds.include(v.position);
    return std::move(m_data);
}

} // namespace farwake
