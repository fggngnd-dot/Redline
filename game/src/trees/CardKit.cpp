#include "trees/CardKit.h"

#include <algorithm>
#include <cmath>
#include <vector>

#include <glm/glm.hpp>

namespace sandbox::trees::cardkit {

using redline::Material;
using redline::MeshBuilder;
using redline::Vertex;

namespace {
constexpr float kTau = 6.2831853f;
} // namespace

Canvas::Canvas() : cover(size_t(kAtlas) * kAtlas, 0.0f), r(cover.size()), g(cover.size()), b(cover.size()), nx(cover.size()), ny(cover.size()) {}

void Canvas::put(int x, int y, float a, glm::vec3 c, glm::vec2 n)
{
    if (x < 0 || y < 0 || x >= kAtlas || y >= kAtlas || a <= 0.0f)
        return;
    const size_t i = size_t(y) * kAtlas + size_t(x);
    r[i] = r[i] * (1.0f - a) + c.r * a;
    g[i] = g[i] * (1.0f - a) + c.g * a;
    b[i] = b[i] * (1.0f - a) + c.b * a;
    nx[i] = nx[i] * (1.0f - a) + n.x * a;
    ny[i] = ny[i] * (1.0f - a) + n.y * a;
    cover[i] = std::max(cover[i], a);
}

Box cellBox(int cell) { const glm::ivec2 o((cell % 4) * kCellW, (cell / 4) * kCellH); return {o + 2, o + glm::ivec2(kCellW, kCellH) - 3}; }

// A stroke from `a` curving through to `b` (bend sideways at its middle),
// `w0` wide at a, `w1` at b, coloured from ca to cb, rounded.
void stroke(Canvas& cv, const Box& box, glm::vec2 a, glm::vec2 b, float bend, float w0, float w1, glm::vec3 ca, glm::vec3 cb)
{
    const glm::vec2 d = b - a;
    const float len = glm::length(d);
    if (len < 0.5f)
        return;
    const glm::vec2 side = glm::vec2(-d.y, d.x) / len;
    const int steps = std::max(6, int(len / 0.7f));
    for (int s = 0; s <= steps; ++s) {
        const float t = float(s) / float(steps);
        const glm::vec2 c = a + d * t + side * (bend * 4.0f * t * (1.0f - t));
        const float w = glm::mix(w0, w1, t) * 0.5f + 0.3f;
        const glm::vec3 col = glm::mix(ca, cb, t);
        const int x0 = std::max(box.lo.x, int(c.x - w - 1)), x1 = std::min(box.hi.x, int(c.x + w + 1));
        const int y0 = std::max(box.lo.y, int(c.y - w - 1)), y1 = std::min(box.hi.y, int(c.y + w + 1));
        for (int y = y0; y <= y1; ++y)
            for (int x = x0; x <= x1; ++x) {
                const glm::vec2 q = glm::vec2(float(x) + 0.5f, float(y) + 0.5f) - c;
                const float dist = glm::length(q);
                const float al = std::clamp(w - dist + 0.5f, 0.0f, 1.0f);
                if (al <= 0.0f)
                    continue;
                const float across = std::clamp(glm::dot(q, side) / std::max(w, 0.5f), -1.0f, 1.0f);
                cv.put(x, y, al, col * (1.0f - 0.15f * std::abs(across)), side * (across * 0.6f));
            }
    }
}

// An oval: a grain, a leaflet, a floret. `along` its long axis.
void oval(Canvas& cv, const Box& box, glm::vec2 c, glm::vec2 along, float length, float width, glm::vec3 colour)
{
    along = glm::normalize(along);
    const glm::vec2 side(-along.y, along.x);
    const float r = std::max(length, width) + 1.0f;
    const int x0 = std::max(box.lo.x, int(c.x - r)), x1 = std::min(box.hi.x, int(c.x + r));
    const int y0 = std::max(box.lo.y, int(c.y - r)), y1 = std::min(box.hi.y, int(c.y + r));
    for (int y = y0; y <= y1; ++y)
        for (int x = x0; x <= x1; ++x) {
            const glm::vec2 q = glm::vec2(float(x) + 0.5f, float(y) + 0.5f) - c;
            const glm::vec2 e(glm::dot(q, along) / std::max(length, 0.5f), glm::dot(q, side) / std::max(width, 0.5f));
            const float r2 = glm::dot(e, e);
            const float al = std::clamp((1.0f - std::sqrt(r2)) * std::min(length, width) + 0.5f, 0.0f, 1.0f);
            if (al > 0.0f)
                cv.put(x, y, al, colour * (1.06f - 0.3f * r2), (along * e.x + side * e.y) * 0.55f);
        }
}

// A stem from the cell's bottom: up `height` px, leaning `lean` px at the top.
glm::vec2 stem(Canvas& cv, const Box& box, float x, float height, float lean, float width, glm::vec3 foot, glm::vec3 top, float bend)
{
    const glm::vec2 a(x, float(box.hi.y) + 3.0f), b(x + lean, float(box.hi.y) - height);
    stroke(cv, box, a, b, bend, width, width * 0.7f, foot, top);
    return b;
}

// A grass-like leaf off a stem at `at`, arching out to one side.
void leaf(Canvas& cv, const Box& box, glm::vec2 at, float side, float length, float width, glm::vec3 base, glm::vec3 tip, Random& rng)
{
    const glm::vec2 out(side * rng.range(0.35f, 0.8f), -rng.range(0.5f, 0.95f));
    const glm::vec2 end = at + glm::normalize(out) * length + glm::vec2(0.0f, length * rng.range(0.1f, 0.45f));
    stroke(cv, box, at, end, -side * length * rng.range(0.05f, 0.15f), width, 0.6f, base, tip);
}

void fillGaps(Canvas& cv)
{
    for (int c = 0; c < 8; ++c) {
        const glm::ivec2 o((c % 4) * kCellW, (c / 4) * kCellH);
        double sr = 0, sg = 0, sb = 0, w = 0;
        for (int y = o.y; y < o.y + kCellH; ++y)
            for (int x = o.x; x < o.x + kCellW; ++x) {
                const size_t i = size_t(y) * kAtlas + size_t(x);
                sr += cv.r[i] * cv.cover[i];
                sg += cv.g[i] * cv.cover[i];
                sb += cv.b[i] * cv.cover[i];
                w += cv.cover[i];
            }
        if (w <= 0.0)
            continue;
        const glm::vec3 avg(float(sr / w), float(sg / w), float(sb / w));
        for (int y = o.y; y < o.y + kCellH; ++y)
            for (int x = o.x; x < o.x + kCellW; ++x) {
                const size_t i = size_t(y) * kAtlas + size_t(x);
                const float a = cv.cover[i];
                if (a < 1.0f) {
                    cv.r[i] += avg.r * (1.0f - a);
                    cv.g[i] += avg.g * (1.0f - a);
                    cv.b[i] += avg.b * (1.0f - a);
                }
            }
    }
}

std::shared_ptr<std::vector<uint8_t>> toBytes(const Canvas& cv, int which)
{
    auto out = std::make_shared<std::vector<uint8_t>>(size_t(kAtlas) * kAtlas * 4);
    auto srgb = [](float l) { return uint8_t(std::lround(std::clamp(std::pow(std::clamp(l, 0.0f, 1.0f), 1.0f / 2.2f), 0.0f, 1.0f) * 255.0f)); };
    auto unorm = [](float v) { return uint8_t(std::lround(std::clamp(v, 0.0f, 1.0f) * 255.0f)); };
    for (size_t i = 0; i < cv.cover.size(); ++i) {
        uint8_t* p = &(*out)[i * 4];
        if (which == 0) {
            p[0] = srgb(cv.r[i]);
            p[1] = srgb(cv.g[i]);
            p[2] = srgb(cv.b[i]);
        } else if (which == 1) {
            const glm::vec3 n = glm::normalize(glm::vec3(cv.nx[i], -cv.ny[i], 1.0f));
            p[0] = unorm(n.x * 0.5f + 0.5f);
            p[1] = unorm(n.y * 0.5f + 0.5f);
            p[2] = unorm(n.z * 0.5f + 0.5f);
        } else { // R = outline (cut out below 0.5), G = roughness
            p[0] = unorm(cv.cover[i] > 0.5f ? 1.0f : cv.cover[i]);
            p[1] = unorm(0.72f);
            p[2] = 0;
        }
        p[3] = 255;
    }
    return out;
}

// Both windings of the last quad's two triangles (thin leaves seen from either side).
void bothSides(MeshBuilder& mb, uint32_t a, uint32_t b, uint32_t c, uint32_t d)
{
    mb.addTriangle(a, b, c);
    mb.addTriangle(a, c, d);
    mb.addTriangle(a, c, b);
    mb.addTriangle(a, d, c);
}

// An upright card of the crop atlas: foot centre `foot`, half-width `right`, `height` tall.
void card(MeshBuilder& mb, int layer, glm::vec3 foot, glm::vec3 right, float height, int cell, glm::vec3 tint, glm::vec3 lean)
{
    if (layer < 0)
        return;
    const float mat = float(Material::Leaves), lay = float(layer);
    const glm::vec2 uv0(float(cell % 4) * 0.25f + 0.002f, float(cell / 4) * 0.5f + 0.002f);
    const glm::vec2 uv1 = uv0 + glm::vec2(0.246f, 0.496f);
    const glm::vec3 face = glm::normalize(glm::cross(right, glm::vec3(0, 1, 0)) + glm::vec3(1e-4f));
    const glm::vec3 nb = glm::normalize(glm::vec3(0, 1, 0) + face * 0.3f), nt = glm::normalize(glm::vec3(0, 1, 0) + face * 0.55f);
    const glm::vec3 up(0.0f, height, 0.0f);
    const uint32_t a = mb.vertex(Vertex{foot - right, nb, tint * 0.72f, mat, {uv0.x, uv1.y}, lay});
    const uint32_t b = mb.vertex(Vertex{foot + right, nb, tint * 0.72f, mat, {uv1.x, uv1.y}, lay});
    const uint32_t c = mb.vertex(Vertex{foot + right + up + lean, nt, tint * 1.12f, mat, {uv1.x, uv0.y}, lay});
    const uint32_t d = mb.vertex(Vertex{foot - right + up + lean, nt, tint * 1.12f, mat, {uv0.x, uv0.y}, lay});
    bothSides(mb, a, b, c, d);
}

// A stalk: an n-sided tapering tube from `a` to `b`.
void tube(MeshBuilder& mb, glm::vec3 a, glm::vec3 b, float r0, float r1, int sides, glm::vec3 c0, glm::vec3 c1, Material mat)
{
    const glm::vec3 axis = glm::normalize(b - a);
    const glm::vec3 u = glm::normalize(glm::cross(axis, std::abs(axis.y) > 0.9f ? glm::vec3(1, 0, 0) : glm::vec3(0, 1, 0)));
    const glm::vec3 v = glm::cross(axis, u);
    const auto first = uint32_t(mb.vertexCount());
    for (int k = 0; k <= sides; ++k) {
        const float ang = kTau * float(k) / float(sides);
        const glm::vec3 n = u * std::cos(ang) + v * std::sin(ang);
        mb.vertex(Vertex{a + n * r0, n, c0, float(mat)});
        mb.vertex(Vertex{b + n * r1, n, c1, float(mat)});
    }
    for (int k = 0; k < sides; ++k) {
        const uint32_t i = first + uint32_t(k * 2);
        mb.addTriangle(i, i + 2, i + 3);
        mb.addTriangle(i, i + 3, i + 1);
    }
}

// A strap leaf: from `base` heading out along `out` (horizontal unit),
// rising at `rise` (radians up from horizontal), arching over and drooping
// by `droop`, `length` long, `width` at its widest. Both sides.
void strapLeaf(MeshBuilder& mb, glm::vec3 base, glm::vec3 out, float rise, float droop, float length, float width, glm::vec3 c0, glm::vec3 c1,
               int segments, float twist)
{
    const glm::vec3 side = glm::normalize(glm::cross(glm::vec3(0, 1, 0), out));
    glm::vec3 p = base;
    std::vector<uint32_t> left, right;
    const float ds = length / float(segments);
    for (int s = 0; s <= segments; ++s) {
        const float t = float(s) / float(segments);
        const float ang = rise - droop * std::pow(t, 1.4f);
        const glm::vec3 dir = out * std::cos(ang) + glm::vec3(0, std::sin(ang), 0);
        // Narrow at the sheath, widest a third along, coming to a point.
        const float w = width * (t < 0.3f ? 0.55f + 1.5f * t : std::max(0.0f, 1.0f - std::pow((t - 0.3f) / 0.7f, 1.6f)));
        const glm::vec3 sd = side * std::cos(twist * t) + glm::vec3(0, std::sin(twist * t), 0);
        const glm::vec3 n = glm::normalize(glm::cross(sd, dir));
        const glm::vec3 col = glm::mix(c0, c1, t);
        left.push_back(mb.vertex(Vertex{p - sd * w, n, col, float(Material::Foliage)}));
        right.push_back(mb.vertex(Vertex{p + sd * w, n, col * 1.05f, float(Material::Foliage)}));
        p += dir * ds;
    }
    for (int s = 0; s < segments; ++s)
        bothSides(mb, left[size_t(s)], right[size_t(s)], right[size_t(s) + 1], left[size_t(s) + 1]);
}

// A thin strip (a stem, a tassel branch, a piece of straw), both sides.
void strip(MeshBuilder& mb, glm::vec3 a, glm::vec3 b, float width, glm::vec3 c0, glm::vec3 c1, Material mat)
{
    const glm::vec3 d = b - a;
    glm::vec3 side = glm::cross(d, glm::vec3(0.31f, 1.0f, 0.17f));
    if (glm::length(side) < 1e-5f)
        side = glm::vec3(1, 0, 0);
    side = glm::normalize(side) * (width * 0.5f);
    const glm::vec3 n = glm::normalize(glm::cross(side, d) + glm::vec3(0, 1e-4f, 0));
    const uint32_t i0 = mb.vertex(Vertex{a - side, n, c0, float(mat)}), i1 = mb.vertex(Vertex{a + side, n, c0, float(mat)});
    const uint32_t i2 = mb.vertex(Vertex{b + side * 0.7f, n, c1, float(mat)}), i3 = mb.vertex(Vertex{b - side * 0.7f, n, c1, float(mat)});
    bothSides(mb, i0, i1, i2, i3);
}

// A flat piece lying on the ground (a husk, a dead leaf, chaff).
void lying(MeshBuilder& mb, glm::vec3 c, float yaw, float length, float width, glm::vec3 colour, float tilt)
{
    const glm::vec3 a(std::cos(yaw), tilt, std::sin(yaw)), s(-std::sin(yaw), 0.0f, std::cos(yaw));
    const glm::vec3 p = c + glm::vec3(0, 0.015f, 0);
    const glm::vec3 n(0, 1, 0);
    const uint32_t i0 = mb.vertex(Vertex{p - a * (length * 0.5f) - s * (width * 0.5f), n, colour * 0.9f, float(Material::Foliage)});
    const uint32_t i1 = mb.vertex(Vertex{p + a * (length * 0.5f) - s * (width * 0.3f), n, colour, float(Material::Foliage)});
    const uint32_t i2 = mb.vertex(Vertex{p + a * (length * 0.5f) + s * (width * 0.3f), n, colour, float(Material::Foliage)});
    const uint32_t i3 = mb.vertex(Vertex{p - a * (length * 0.5f) + s * (width * 0.5f), n, colour * 1.08f, float(Material::Foliage)});
    bothSides(mb, i0, i1, i2, i3);
}


} // namespace sandbox::trees::cardkit
