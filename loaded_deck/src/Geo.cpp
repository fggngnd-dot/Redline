#include "Geo.h"

#include <algorithm>

namespace deck {
using redline::Material;

uint32_t Geo::put(const glm::vec3& p, const glm::vec3& n, const Skin& s, glm::vec2 uv)
{
    redline::Vertex v{};
    v.position = p;
    v.normal = n;
    v.color = s.color;
    v.material = float(s.material);
    v.uv = s.material == Material::Metal ? glm::vec2(s.roughness, 0.0f) : uv;
    v.layer = s.material == Material::Metal ? -1.0f : float(s.layer);
    return vertex(v);
}

void Geo::face(const glm::vec3& a, const glm::vec3& b, const glm::vec3& c, const glm::vec3& d, const Skin& s)
{
    const glm::vec3 n = glm::normalize(glm::cross(c - a, d - b));
    const uint32_t i = put(a, n, s, planarUV(a, n));
    put(b, n, s, planarUV(b, n));
    put(c, n, s, planarUV(c, n));
    put(d, n, s, planarUV(d, n));
    addTriangle(i, i + 1, i + 2);
    addTriangle(i, i + 2, i + 3);
}

void Geo::picture(const glm::vec3& a, const glm::vec3& b, const glm::vec3& c, const glm::vec3& d, const Skin& s, const glm::vec4& uv)
{
    const glm::vec3 n = glm::normalize(glm::cross(c - a, d - b));
    const uint32_t i = put(a, n, s, {uv.x, uv.w});
    put(b, n, s, {uv.z, uv.w});
    put(c, n, s, {uv.z, uv.y});
    put(d, n, s, {uv.x, uv.y});
    addTriangle(i, i + 1, i + 2);
    addTriangle(i, i + 2, i + 3);
}

void Geo::block(const glm::vec3& lo, const glm::vec3& hi, float bevel, const Skin& s)
{
    const glm::vec3 c = (lo + hi) * 0.5f, h = (hi - lo) * 0.5f;
    const float b = std::min(bevel, std::min({h.x, h.y, h.z}) * 0.95f);
    auto orient = [&](glm::vec3 p0, glm::vec3 p1, glm::vec3 p2, glm::vec3 p3, const glm::vec3& out) {
        if (glm::dot(glm::cross(p2 - p0, p3 - p1), out) < 0.0f)
            std::swap(p1, p3);
        face(c + p0, c + p1, c + p2, c + p3, s);
    };
    for (int axis = 0; axis < 3; ++axis) {
        const int u = (axis + 1) % 3, v = (axis + 2) % 3;
        for (float side : {-1.0f, 1.0f}) {
            glm::vec3 p[4], out(0.0f);
            out[axis] = side;
            static constexpr float su[] = {-1, 1, 1, -1}, sv[] = {-1, -1, 1, 1};
            for (int k = 0; k < 4; ++k) {
                p[k][axis] = side * h[axis];
                p[k][u] = su[k] * (h[u] - b);
                p[k][v] = sv[k] * (h[v] - b);
            }
            orient(p[0], p[1], p[2], p[3], out);
        }
        // The four edges running along this axis.
        for (float a : {-1.0f, 1.0f})
            for (float e : {-1.0f, 1.0f}) {
                glm::vec3 p[4], out(0.0f);
                out[u] = a;
                out[v] = e;
                for (int k = 0; k < 4; ++k) {
                    const bool first = k == 0 || k == 3;
                    p[k][axis] = (k < 2 ? -1.0f : 1.0f) * (h[axis] - b);
                    p[k][u] = a * (first ? h[u] : h[u] - b);
                    p[k][v] = e * (first ? h[v] - b : h[v]);
                }
                orient(p[0], p[1], p[2], p[3], out);
            }
    }
    for (int k = 0; k < 8; ++k) { // the corners
        const glm::vec3 q{k & 1 ? 1.0f : -1.0f, k & 2 ? 1.0f : -1.0f, k & 4 ? 1.0f : -1.0f};
        const glm::vec3 x = q * glm::vec3(h.x, h.y - b, h.z - b), y = q * glm::vec3(h.x - b, h.y, h.z - b), z = q * glm::vec3(h.x - b, h.y - b, h.z);
        const glm::vec3 n = glm::normalize(q);
        const bool flip = glm::dot(glm::cross(y - x, z - x), n) < 0.0f;
        const uint32_t i = put(c + x, n, s, planarUV(c + x, n));
        put(c + (flip ? z : y), n, s, planarUV(c + y, n));
        put(c + (flip ? y : z), n, s, planarUV(c + z, n));
        addTriangle(i, i + 1, i + 2);
    }
}

void Geo::turned(const glm::vec3& base, const std::vector<glm::vec2>& profile, const Skin& s, int segments, bool sharp)
{
    if (profile.size() < 2)
        return;
    auto normalOf = [&](size_t k) { // of the segment k -> k + 1, in (radius, height)
        const glm::vec2 d = profile[k + 1] - profile[k];
        const float l = std::max(glm::length(d), 1e-6f);
        return glm::vec2(d.y, -d.x) / l;
    };
    float along = 0.0f;
    for (size_t k = 0; k + 1 < profile.size(); ++k) {
        const glm::vec2 own = normalOf(k);
        glm::vec2 n0 = own, n1 = own;
        // Smooth across a joint unless it's a real corner.
        if (!sharp && k > 0 && glm::dot(normalOf(k - 1), own) > 0.6f)
            n0 = glm::normalize(normalOf(k - 1) + own);
        if (!sharp && k + 2 < profile.size() && glm::dot(normalOf(k + 1), own) > 0.6f)
            n1 = glm::normalize(normalOf(k + 1) + own);
        const float next = along + glm::length(profile[k + 1] - profile[k]);
        const float r = std::max(profile[k].x, profile[k + 1].x);
        const auto first = uint32_t(vertexCount());
        for (int i = 0; i <= segments; ++i) {
            const float a = float(i) / float(segments) * kTau, c = std::cos(a), z = std::sin(a);
            put(base + glm::vec3(profile[k].x * c, profile[k].y, profile[k].x * z), {n0.x * c, n0.y, n0.x * z}, s, {-a * r, -along});
            put(base + glm::vec3(profile[k + 1].x * c, profile[k + 1].y, profile[k + 1].x * z), {n1.x * c, n1.y, n1.x * z}, s, {-a * r, -next});
        }
        for (int i = 0; i < segments; ++i) {
            const uint32_t q = first + uint32_t(i) * 2;
            addTriangle(q, q + 1, q + 3);
            addTriangle(q, q + 3, q + 2);
        }
        along = next;
    }
}

void Geo::bar(const std::vector<glm::vec3>& pts, float radius, const Skin& s, int segments, bool closed)
{
    const int n = int(pts.size());
    if (n < 2)
        return;
    const int rings = closed ? n + 1 : n;
    const auto first = uint32_t(vertexCount());
    glm::vec3 side(0.0f);
    float along = 0.0f;
    for (int i = 0; i < rings; ++i) {
        const glm::vec3& p = pts[size_t(i % n)];
        const glm::vec3& before = pts[size_t(closed ? (i + n - 1) % n : std::max(i - 1, 0))];
        const glm::vec3& after = pts[size_t(closed ? (i + 1) % n : std::min(i + 1, n - 1))];
        const glm::vec3 t = glm::normalize(after - before);
        if (i == 0)
            side = std::abs(t.y) < 0.9f ? glm::normalize(glm::cross(t, glm::vec3(0, 1, 0))) : glm::normalize(glm::cross(t, glm::vec3(1, 0, 0)));
        else
            side = glm::normalize(side - t * glm::dot(side, t)); // carried along without twisting
        const glm::vec3 up = glm::cross(side, t);
        if (i > 0)
            along += glm::length(p - pts[size_t(i - 1)]);
        // Wider across a bend, so the bar keeps its thickness.
        const float bend = i > 0 && i < rings - 1 ? 1.0f / std::max(0.6f, glm::dot(t, glm::normalize(after - p + t * 1e-5f))) : 1.0f;
        for (int k = 0; k <= segments; ++k) {
            const float a = float(k) / float(segments) * kTau;
            const glm::vec3 d = side * std::cos(a) + up * std::sin(a);
            put(p + d * radius * bend, d, s, {a * radius, along});
        }
    }
    const auto w = uint32_t(segments + 1);
    for (int i = 0; i + 1 < rings; ++i)
        for (uint32_t k = 0; k < uint32_t(segments); ++k) {
            const uint32_t q = first + uint32_t(i) * w + k;
            addTriangle(q, q + w, q + w + 1);
            addTriangle(q, q + w + 1, q + 1);
        }
    if (closed)
        return;
    for (int e = 0; e < 2; ++e) { // flat ends
        const glm::vec3 p = e ? pts.back() : pts.front();
        const glm::vec3 t = glm::normalize(e ? pts.back() - pts[size_t(n - 2)] : pts[0] - pts[1]);
        const uint32_t ring = first + (e ? uint32_t(rings - 1) * w : 0), mid = put(p, t, s, {0, 0});
        const auto start = uint32_t(vertexCount());
        for (int k = 0; k <= segments; ++k)
            put(data().vertices[ring + uint32_t(k)].position, t, s, {0, 0});
        for (uint32_t k = 0; k < uint32_t(segments); ++k)
            e ? addTriangle(mid, start + k + 1, start + k) : addTriangle(mid, start + k, start + k + 1);
    }
}

void Geo::rod(const glm::vec3& base, float radius, float height, const Skin& s, int segments)
{
    turned(base, {{0.0f, 0.0f}, {radius, 0.0f}, {radius, height}, {0.0f, height}}, s, segments, true);
}

void Geo::disc(const glm::vec3& c, float radius, const Skin& s, int segments, glm::vec2 uvMid, float uvRadius, bool down)
{
    const glm::vec3 n(0.0f, down ? -1.0f : 1.0f, 0.0f);
    const float k = uvRadius > 0.0f ? uvRadius : radius;
    const uint32_t mid = put(c, n, s, uvMid);
    for (int i = 0; i <= segments; ++i) {
        const float a = float(i) / float(segments) * kTau;
        put(c + radius * glm::vec3(std::cos(a), 0.0f, std::sin(a)), n, s, uvMid + k * glm::vec2(std::cos(a), std::sin(a)));
    }
    for (uint32_t i = 1; i <= uint32_t(segments); ++i)
        down ? addTriangle(mid, mid + i, mid + i + 1) : addTriangle(mid, mid + i + 1, mid + i);
}

void Geo::slab(const std::vector<glm::vec2>& o, float y0, float y1, const Skin& top, const Skin& side)
{
    const size_t n = o.size();
    glm::vec2 mid(0.0f);
    for (const glm::vec2& p : o)
        mid += p / float(n);
    for (int e = 0; e < 2; ++e) { // top, then underside
        const float y = e ? y0 : y1;
        const glm::vec3 up(0.0f, e ? -1.0f : 1.0f, 0.0f);
        const Skin& s = e ? side : top;
        const uint32_t c = put({mid.x, y, mid.y}, up, s, {mid.x, mid.y});
        for (const glm::vec2& p : o)
            put({p.x, y, p.y}, up, s, {p.x, p.y});
        for (size_t i = 0; i < n; ++i) {
            const uint32_t a = c + 1 + uint32_t(i), b = c + 1 + uint32_t((i + 1) % n);
            e ? addTriangle(c, b, a) : addTriangle(c, a, b);
        }
    }
    float along = 0.0f;
    for (size_t i = 0; i < n; ++i) {
        const glm::vec2 a = o[i], b = o[(i + 1) % n], d = b - a;
        const float l = glm::length(d);
        if (l < 1e-6f)
            continue;
        auto cornerNormal = [&](size_t k) { // smooth round curves, sharp at corners
            const glm::vec2 e0 = glm::normalize(o[k] - o[(k + n - 1) % n]), e1 = glm::normalize(o[(k + 1) % n] - o[k]), own = d / l;
            const glm::vec2 e2 = glm::dot(e0, e1) > 0.8f ? glm::normalize(e0 + e1) : own;
            return glm::vec3(-e2.y, 0.0f, e2.x);
        };
        const glm::vec3 na = cornerNormal(i), nb = cornerNormal((i + 1) % n);
        const uint32_t q = put({a.x, y0, a.y}, na, side, {along, -y0});
        put({b.x, y0, b.y}, nb, side, {along + l, -y0});
        put({b.x, y1, b.y}, nb, side, {along + l, -y1});
        put({a.x, y1, a.y}, na, side, {along, -y1});
        addTriangle(q, q + 1, q + 2);
        addTriangle(q, q + 2, q + 3);
        along += l;
    }
}

void Geo::cushion(const glm::vec3& c, const glm::vec3& half, const Skin& s, float roundness)
{
    // A superellipsoid: squarer than an egg, softer than a box.
    constexpr int U = 28, V = 14;
    const float e = 2.0f / roundness;
    auto pw = [](float v, float p) { return (v < 0.0f ? -1.0f : 1.0f) * std::pow(std::abs(v), p); };
    const auto first = uint32_t(vertexCount());
    for (int j = 0; j <= V; ++j)
        for (int i = 0; i <= U; ++i) {
            const float a = float(i) / U * kTau, b = (float(j) / V - 0.5f) * kPi;
            const float ca = std::cos(a), sa = std::sin(a), cb = std::cos(b), sb = std::sin(b);
            const glm::vec3 p{pw(cb, e) * pw(ca, e), pw(sb, e), pw(cb, e) * pw(sa, e)};
            const glm::vec3 n = glm::normalize(glm::vec3(pw(cb, 2 - e) * pw(ca, 2 - e), pw(sb, 2 - e), pw(cb, 2 - e) * pw(sa, 2 - e)) / half + glm::vec3(0, 1e-6f, 0));
            put(c + p * half, n, s, planarUV(p * half, n));
        }
    for (uint32_t j = 0; j < V; ++j)
        for (uint32_t i = 0; i < U; ++i) {
            const uint32_t q = first + j * (U + 1) + i;
            addTriangle(q, q + U + 1, q + U + 2);
            addTriangle(q, q + U + 2, q + 1);
        }
}

std::vector<glm::vec2> roundedOutline(glm::vec2 half, float radius, int perCorner)
{
    std::vector<glm::vec2> o;
    const glm::vec2 in = half - radius;
    static constexpr float sx[] = {1, -1, -1, 1}, sz[] = {-1, -1, 1, 1};
    for (int k = 0; k < 4; ++k)
        for (int i = 0; i <= perCorner; ++i) {
            const float a = -(float(k) + float(i) / float(perCorner)) * kPi * 0.5f; // anticlockwise from above
            o.push_back(glm::vec2(sx[k], sz[k]) * in + radius * glm::vec2(std::cos(a), std::sin(a)));
        }
    return o;
}

} // namespace deck
