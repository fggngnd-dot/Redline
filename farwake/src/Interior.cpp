#include "Interior.h"

#include <glm/geometric.hpp>
#include <glm/gtc/matrix_transform.hpp>

namespace farwake {

using glm::vec3;
using redline::Material;

namespace {
constexpr Material kIn = Material::Interior;
const vec3 kSteel{0.62f, 0.64f, 0.67f}, kDark{0.16f, 0.17f, 0.19f};
glm::mat3 quarter(int turns) { return glm::mat3(glm::rotate(glm::mat4(1.0f), float(turns) * 1.5707963f, vec3(0, 1, 0))); }
Block turned(const vec3& at, int turns, const vec3& lo, const vec3& hi)
{
    const glm::mat3 r = quarter(turns);
    const vec3 a = r * lo, b = r * hi;
    return {at + glm::min(a, b), at + glm::max(a, b)};
}
void lamp(redline::MeshBuilder& b, const vec3& lo, const vec3& hi, const vec3& c)
{
    const int t = b.texture;
    b.texture = -1;
    b.box(lo, hi, c, Material::Emissive, false);
    b.texture = t;
}
} // namespace

void Interior::console(const vec3& at, int turns, Use use, const std::string& label, float width)
{
    stations.push_back({use, at + quarter(turns) * vec3(0, 0, 0.75f), label});
    blocks.push_back(turned(at, turns, {-width * 0.5f, 0, -0.35f}, {width * 0.5f, 1.2f, 0.3f}));
    m_later.push_back({[=](redline::MeshBuilder& b, const Look& l) {
        const size_t first = b.vertexCount();
        const float w = width * 0.5f;
        b.texture = l.plate;
        b.box({-w, 0, -0.35f}, {w, 0.82f, 0.18f}, kSteel * 0.8f, kIn);
        b.texture = -1;
        // A sloped desk of screens, and one standing up behind.
        b.quad({-w, 0.82f, 0.3f}, {w, 0.82f, 0.3f}, {w, 1.02f, -0.12f}, {-w, 1.02f, -0.12f}, kDark, kIn);
        b.quad({-w, 0.7f, 0.3f}, {w, 0.7f, 0.3f}, {w, 0.82f, 0.3f}, {-w, 0.82f, 0.3f}, kSteel * 0.6f, kIn);
        const vec3 glow = use == Use::Trader || use == Use::Shipyard ? vec3(1.0f, 0.62f, 0.2f) : (use == Use::Refiner ? vec3(0.4f, 1.0f, 0.5f) : vec3(0.25f, 0.75f, 1.0f));
        const int n = std::max(1, int(width / 0.45f));
        for (int i = 0; i < n; ++i) {
            const float x0 = -w + (float(i) + 0.12f) * width / float(n), x1 = -w + (float(i) + 0.88f) * width / float(n);
            b.quad({x0, 0.875f, 0.2f}, {x1, 0.875f, 0.2f}, {x1, 0.985f, -0.03f}, {x0, 0.985f, -0.03f}, glow * 0.035f, Material::Emissive);
            // Lines, a graph and a dial or two: something different on each.
            const auto spot = [&](float u, float v, float du, float dv, const vec3& c) {
                const auto p = [&](float a, float e) { return vec3(x0 + (x1 - x0) * a, 0.877f + 0.11f * e, 0.2f - 0.23f * e); };
                b.quad(p(u, v), p(u + du, v), p(u + du, v + dv), p(u, v + dv), c, Material::Emissive);
            };
            const vec3 warn(1.0f, 0.55f, 0.15f);
            if (i % 3 == 0)
                for (int k = 0; k < 6; ++k)
                    spot(0.08f, 0.1f + 0.14f * float(k), 0.2f + 0.12f * float((k * 5 + i) % 6), 0.05f, (k == 2 ? warn : glow) * 0.45f);
            else if (i % 3 == 1) {
                for (int k = 0; k < 12; ++k)
                    spot(0.07f + 0.073f * float(k), 0.12f, 0.045f, 0.15f + 0.09f * float((k * k + 3 * i) % 7), (k > 9 ? warn : glow) * 0.4f);
                spot(0.06f, 0.08f, 0.88f, 0.015f, glow * 0.5f);
            } else {
                for (int k = 0; k < 5; ++k)
                    spot(0.1f, 0.15f + 0.17f * float(k), 0.5f, 0.008f, glow * 0.25f);
                for (int k = 0; k < 6; ++k)
                    spot(0.1f + 0.083f * float(k), 0.15f, 0.005f, 0.69f, glow * 0.25f);
                spot(0.31f, 0.44f, 0.05f, 0.08f, warn * 0.7f);
                for (int k = 0; k < 4; ++k)
                    spot(0.68f, 0.2f + 0.18f * float(k), 0.1f + 0.05f * float((k + i) % 4), 0.07f, glow * 0.45f);
            }
        }
        if (use != Use::Pilot) {
            b.box({-w * 0.8f, 1.02f, -0.33f}, {w * 0.8f, 1.62f, -0.27f}, kDark, kIn, false);
            b.quad({-w * 0.75f, 1.07f, -0.265f}, {w * 0.75f, 1.07f, -0.265f}, {w * 0.75f, 1.57f, -0.265f}, {-w * 0.75f, 1.57f, -0.265f}, glow * 0.05f, Material::Emissive);
            for (int i = 0; i < 5; ++i)
                b.quad({-w * 0.68f, 1.14f + 0.08f * float(i), -0.262f}, {-w * 0.68f + w * (0.4f + 0.18f * float((i * 7) % 5)), 1.14f + 0.08f * float(i), -0.262f}, {-w * 0.68f + w * (0.4f + 0.18f * float((i * 7) % 5)), 1.17f + 0.08f * float(i), -0.262f}, {-w * 0.68f, 1.17f + 0.08f * float(i), -0.262f}, glow * 0.5f, Material::Emissive);
        }
        b.transformFrom(first, quarter(turns), at);
    }});
}

void Interior::chair(const vec3& at, int turns)
{
    m_later.push_back({[=](redline::MeshBuilder& b, const Look& l) {
        const size_t first = b.vertexCount();
        b.texture = -1;
        b.cylinder({0, 0, 0}, 0.06f, 0.42f, kDark, kIn, 10);
        b.box({-0.24f, 0, -0.24f}, {0.24f, 0.04f, 0.24f}, kDark, kIn);
        b.texture = l.leather;
        const vec3 hide(0.75f, 0.6f, 0.5f);
        b.box({-0.27f, 0.42f, -0.28f}, {0.27f, 0.54f, 0.26f}, hide, kIn, false);
        b.box({-0.27f, 0.54f, 0.16f}, {0.27f, 1.12f, 0.3f}, hide, kIn, false);
        b.box({-0.16f, 1.12f, 0.17f}, {0.16f, 1.34f, 0.28f}, hide, kIn, false);
        for (float s : {-1.0f, 1.0f})
            b.box({s * 0.32f - 0.045f, 0.62f, -0.2f}, {s * 0.32f + 0.045f, 0.69f, 0.2f}, kDark, kIn, false);
        b.transformFrom(first, quarter(turns), at);
    }});
}

void Interior::bunk(const vec3& at, int turns, const std::string& label)
{
    stations.push_back({Use::Bed, at + quarter(turns) * vec3(0, 0, 0.9f), label});
    blocks.push_back(turned(at, turns, {-1.0f, 0, -0.45f}, {1.0f, 1.0f, 0.4f}));
    m_later.push_back({[=](redline::MeshBuilder& b, const Look& l) {
        const size_t first = b.vertexCount();
        b.texture = l.panel;
        b.box({-1.0f, 0, -0.45f}, {1.0f, 0.4f, 0.4f}, kSteel * 0.7f, kIn);
        b.texture = -1;
        b.box({-0.97f, 0.4f, -0.42f}, {0.97f, 0.55f, 0.37f}, {0.82f, 0.82f, 0.8f}, kIn);
        b.box({-0.35f, 0.55f, -0.42f}, {0.97f, 0.59f, 0.38f}, {0.22f, 0.34f, 0.48f}, kIn);
        b.box({-0.93f, 0.55f, -0.33f}, {-0.55f, 0.66f, 0.28f}, {0.93f, 0.93f, 0.9f}, kIn);
        b.transformFrom(first, quarter(turns), at);
    }});
}

void Interior::crate(const vec3& at, float s, const vec3& color)
{
    blocks.push_back({at - vec3(s * 0.5f, 0, s * 0.5f), at + vec3(s * 0.5f, s, s * 0.5f)});
    m_later.push_back({[=](redline::MeshBuilder& b, const Look& l) {
        const float h = s * 0.5f;
        b.texture = l.panel;
        b.box(at + vec3(-h * 0.96f, 0.02f, -h * 0.96f), at + vec3(h * 0.96f, s * 0.97f, h * 0.96f), color, kIn);
        b.texture = l.plate;
        for (float x : {-1.0f, 1.0f})
            for (float z : {-1.0f, 1.0f})
                b.box(at + vec3(x * h - 0.05f * s, 0, z * h - 0.05f * s), at + vec3(x * h + 0.05f * s, s, z * h + 0.05f * s), kSteel * 0.6f, kIn);
    }});
}

void Interior::shelf(const vec3& at, int turns, const std::string& label)
{
    stations.push_back({Use::Storage, at + quarter(turns) * vec3(0, 0, 0.8f), label});
    blocks.push_back(turned(at, turns, {-0.8f, 0, -0.3f}, {0.8f, 2.0f, 0.3f}));
    m_later.push_back({[=](redline::MeshBuilder& b, const Look& l) {
        const size_t first = b.vertexCount();
        b.texture = l.panel;
        b.box({-0.8f, 0, -0.3f}, {0.8f, 1.95f, 0.25f}, kSteel * 0.75f, kIn);
        b.texture = -1;
        for (int i = 0; i < 4; ++i)
            for (int k = 0; k < 2; ++k) {
                const float x = -0.76f + 0.78f * float(k), y = 0.08f + 0.46f * float(i);
                b.box({x, y, 0.25f}, {x + 0.72f, y + 0.4f, 0.285f}, kSteel * (0.85f + 0.1f * float((i + k) % 2)), kIn, false);
                b.box({x + 0.26f, y + 0.18f, 0.285f}, {x + 0.46f, y + 0.22f, 0.31f}, kDark, kIn, false);
            }
        lamp(b, {-0.72f, 1.9f, 0.255f}, {0.72f, 1.93f, 0.262f}, {0.35f, 0.8f, 1.0f});
        b.transformFrom(first, quarter(turns), at);
    }});
}

void Interior::planter(const vec3& at, const vec3& size, const vec3& leaf)
{
    blocks.push_back({at - vec3(size.x, 0, size.z) * 0.5f, at + vec3(size.x * 0.5f, 0.7f, size.z * 0.5f)});
    m_later.push_back({[=](redline::MeshBuilder& b, const Look& l) {
        const vec3 h(size.x * 0.5f, 0, size.z * 0.5f);
        b.texture = l.concrete;
        b.box(at - h, at + h + vec3(0, 0.5f, 0), {0.7f, 0.7f, 0.68f}, kIn);
        b.texture = -1;
        b.quadXZ(at.x - h.x + 0.08f, at.z - h.z + 0.08f, at.x + h.x - 0.08f, at.z + h.z - 0.08f, at.y + 0.505f, {0.2f, 0.13f, 0.08f}, kIn);
        Rng r(uint64_t(at.x * 100 + at.z * 1000 + 5000));
        const int n = int(size.x * size.z * 34);
        for (int i = 0; i < n; ++i) {
            const vec3 p = at + vec3(r.range(-0.85f, 0.85f) * h.x, 0.5f, r.range(-0.85f, 0.85f) * h.z);
            const float a = r.range(0, 6.28f), t = r.range(0.25f, 0.9f) * std::min(size.y, 1.6f), w = t * 0.16f;
            const vec3 d(std::cos(a), 0, std::sin(a)), tip = p + d * t * 0.45f + vec3(0, t, 0), s(-d.z * w, 0, d.x * w), m = glm::mix(p, tip, 0.55f) + vec3(0, t * 0.08f, 0);
            const vec3 c = leaf * r.range(0.7f, 1.25f);
            b.triangle(p, m + s, m - s, c * 0.7f, kIn);
            b.triangle(p, m - s, m + s, c * 0.7f, kIn);
            b.triangle(m - s, m + s, tip, c, kIn);
            b.triangle(m + s, m - s, tip, c, kIn);
        }
    }});
}

void Interior::engine(const vec3& at, const vec3& size, const std::string& label)
{
    stations.push_back({Use::Engine, at + vec3(0, 0, size.z * 0.5f + 0.7f), label});
    blocks.push_back({at - vec3(size.x, 0, size.z) * 0.5f, at + vec3(size.x * 0.5f, size.y, size.z * 0.5f)});
    m_later.push_back({[=](redline::MeshBuilder& b, const Look& l) {
        const float r = std::min(size.x, size.z) * 0.36f;
        b.texture = l.plate;
        b.box(at - vec3(size.x, 0, size.z) * 0.5f, at + vec3(size.x * 0.5f, 0.28f, size.z * 0.5f), kSteel * 0.6f, kIn);
        b.cylinder(at + vec3(0, 0.28f, 0), r * 0.55f, size.y - 0.4f, kDark, kIn, 20);
        const int rings = std::max(3, int(size.y / 0.42f));
        for (int i = 0; i < rings; ++i) {
            const float y = 0.4f + (size.y - 0.7f) * float(i) / float(rings);
            b.texture = l.plate;
            b.cylinder(at + vec3(0, y, 0), r, 0.16f, kSteel, kIn, 24);
            b.texture = -1;
            b.cylinder(at + vec3(0, y + 0.18f, 0), r * 0.7f, 0.07f, {0.3f, 0.85f, 1.0f}, Material::Emissive, 24);
        }
        b.texture = l.plate;
        for (float s : {-1.0f, 1.0f})
            b.cylinder(at + vec3(s * size.x * 0.4f, 0.28f, 0), 0.09f, size.y - 0.28f, {0.75f, 0.5f, 0.3f}, kIn, 10);
    }});
}

void Interior::lift(const vec3& at, int to, const std::string& label)
{
    stations.push_back({Use::Lift, at, label, to});
    m_later.push_back({[=](redline::MeshBuilder& b, const Look& l) {
        b.texture = l.plate;
        b.cylinder(at, 0.85f, 0.03f, kSteel, kIn, 28);
        b.texture = -1;
        for (int i = 0; i < 12; ++i) {
            const float a = float(i) * 0.5236f;
            const vec3 p = at + vec3(std::cos(a) * 0.76f, 0.03f, std::sin(a) * 0.76f);
            lamp(b, p - vec3(0.05f, 0, 0.05f), p + vec3(0.05f, 0.015f, 0.05f), {1.0f, 0.7f, 0.2f});
        }
    }});
}

void Interior::hatch(const vec3& at, int turns, Use use, const std::string& label)
{
    stations.push_back({use, at + quarter(turns) * vec3(0, 0, 0.8f), label});
    m_later.push_back({[=](redline::MeshBuilder& b, const Look& l) {
        const size_t first = b.vertexCount();
        b.texture = l.panel;
        b.box({-0.62f, 0, 0.0f}, {0.62f, 2.02f, 0.09f}, {0.75f, 0.72f, 0.66f}, kIn, false);
        b.texture = -1;
        for (int i = 0; i < 5; ++i) // hazard bars
            b.box({-0.6f + 0.25f * float(i), 0.95f, 0.09f}, {-0.48f + 0.25f * float(i), 1.1f, 0.1f}, {0.95f, 0.62f, 0.08f}, kIn, false);
        lamp(b, {-0.62f, 2.04f, 0.03f}, {0.62f, 2.09f, 0.08f}, use == Use::Airlock ? vec3(1.0f, 0.3f, 0.2f) : vec3(0.3f, 1.0f, 0.5f));
        b.box({0.7f, 1.0f, 0.0f}, {0.84f, 1.25f, 0.06f}, kDark, kIn, false);
        lamp(b, {0.73f, 1.12f, 0.06f}, {0.81f, 1.2f, 0.065f}, {0.3f, 0.8f, 1.0f});
        b.transformFrom(first, quarter(turns), at);
    }});
}

void Interior::build(const Look& look)
{
    redline::MeshBuilder b;
    // A wall seen from inside its room, less the doorways and windows in it.
    // axis 0: a wall across X (at x = where), 2: across Z. sign: which side of the room.
    auto wall = [&](const Room& r, int axis, bool high) {
        const int run = axis == 0 ? 2 : 0;
        const float where = high ? r.hi[axis] : r.lo[axis];
        struct Hole { float a0, a1, y0, y1; bool window; };
        std::vector<Hole> holes;
        std::vector<float> cuts{r.lo[run], r.hi[run]}, tall{r.lo.y, r.hi.y};
        for (const Doorway& d : doors)
            if (d.lo[axis] <= where + 0.02f && d.hi[axis] >= where - 0.02f && d.hi[run] > r.lo[run] && d.lo[run] < r.hi[run] && d.hi.y > r.lo.y && d.lo.y < r.hi.y) {
                holes.push_back({d.lo[run], d.hi[run], d.lo.y, d.hi.y, d.window});
                for (float c : {d.lo[run], d.hi[run]})
                    if (c > r.lo[run] && c < r.hi[run])
                        cuts.push_back(c);
                for (float c : {d.lo.y, d.hi.y})
                    if (c > r.lo.y && c < r.hi.y)
                        tall.push_back(c);
            }
        // A coloured band runs round at hand height.
        for (float c : {r.lo.y + 0.95f, r.lo.y + 1.07f})
            if (c < r.hi.y - 0.2f)
                tall.push_back(c);
        std::sort(cuts.begin(), cuts.end());
        std::sort(tall.begin(), tall.end());
        for (size_t i = 0; i + 1 < cuts.size(); ++i)
            for (size_t j = 0; j + 1 < tall.size(); ++j) {
                const float a0 = cuts[i], a1 = cuts[i + 1], y0 = tall[j], y1 = tall[j + 1];
                if (a1 - a0 < 1e-4f || y1 - y0 < 1e-4f)
                    continue;
                const float am = (a0 + a1) * 0.5f, ym = (y0 + y1) * 0.5f;
                bool gap = false;
                for (const Hole& h : holes)
                    gap |= am > h.a0 && am < h.a1 && ym > h.y0 && ym < h.y1;
                if (gap)
                    continue;
                auto at = [&](float a, float y) { vec3 p; p[axis] = where; p[run] = a; p.y = y; return p; };
                const bool band = ym > r.lo.y + 0.95f && ym < r.lo.y + 1.07f;
                b.texture = band ? -1 : look.panel;
                const vec3 c = band ? r.trim : r.wall;
                if ((axis == 0) != high) // facing into the room
                    b.quad(at(a1, y0), at(a0, y0), at(a0, y1), at(a1, y1), c, kIn);
                else
                    b.quad(at(a0, y0), at(a1, y0), at(a1, y1), at(a0, y1), c, kIn);
            }
        // Frames round the holes, a little proud of the wall.
        for (const Hole& h : holes) {
            const float in = high ? -0.05f : 0.05f, t = 0.07f;
            auto bar = [&](float a0, float a1, float y0, float y1) {
                vec3 p, q;
                p[axis] = std::min(where, where + in);
                q[axis] = std::max(where, where + in);
                p[run] = a0;
                q[run] = a1;
                p.y = y0;
                q.y = y1;
                b.box(p, q, kSteel * 0.55f, kIn, false);
            };
            b.texture = look.plate;
            bar(h.a0 - t, h.a0, h.y0, h.y1 + t);
            bar(h.a1, h.a1 + t, h.y0, h.y1 + t);
            bar(h.a0, h.a1, h.y1, h.y1 + t);
            if (h.window) {
                bar(h.a0 - t, h.a1 + t, h.y0 - t, h.y0);
                for (float a = h.a0 + 1.6f; a < h.a1 - 0.8f; a += 1.6f)
                    bar(a - 0.03f, a + 0.03f, h.y0, h.y1);
            }
        }
    };
    for (const Room& r : rooms) {
        b.texture = look.floor;
        b.quad({r.lo.x, r.lo.y, r.hi.z}, {r.hi.x, r.lo.y, r.hi.z}, {r.hi.x, r.lo.y, r.lo.z}, {r.lo.x, r.lo.y, r.lo.z}, r.wall * 0.62f, kIn);
        b.texture = look.panel;
        b.quad({r.lo.x, r.hi.y, r.lo.z}, {r.hi.x, r.hi.y, r.lo.z}, {r.hi.x, r.hi.y, r.hi.z}, {r.lo.x, r.hi.y, r.hi.z}, r.wall * 0.8f, kIn);
        for (int axis : {0, 2})
            for (bool high : {false, true})
                wall(r, axis, high);
        // Strip lights and ribs.
        const vec3 size = r.hi - r.lo;
        const int run = size.z >= size.x ? 2 : 0, side = 2 - run;
        const int rows = std::max(1, int(size[side] / 5.0f));
        for (int k = 0; k < rows; ++k)
            for (float a = r.lo[run] + 0.6f; a < r.hi[run] - 0.5f; a += 2.2f) {
                vec3 p, q;
                p[side] = r.lo[side] + size[side] * (float(k) + 0.5f) / float(rows) - 0.09f;
                q[side] = p[side] + 0.18f;
                p[run] = a;
                q[run] = std::min(a + 1.5f, r.hi[run] - 0.2f);
                p.y = r.hi.y - 0.05f;
                q.y = r.hi.y - 0.005f;
                lamp(b, p, q, {1.0f, 0.95f, 0.86f});
            }
        b.texture = look.plate;
        for (float a = r.lo[run] + 2.0f; a < r.hi[run] - 1.0f; a += 3.0f)
            for (float s : {0.0f, 1.0f}) {
                vec3 p, q;
                p[side] = s > 0 ? r.hi[side] - 0.1f : r.lo[side];
                q[side] = p[side] + 0.1f;
                p[run] = a - 0.08f;
                q[run] = a + 0.08f;
                p.y = r.lo.y;
                q.y = r.hi.y;
                bool clear = true;
                for (const Doorway& d : doors)
                    clear &= d.hi[run] < p[run] || d.lo[run] > q[run] || d.lo[side] > q[side] + 0.05f || d.hi[side] < p[side] - 0.05f || d.lo.y > q.y || d.hi.y < p.y;
                if (clear)
                    b.box(p, q, kSteel * 0.5f, kIn);
            }
    }
    // The thickness of the doorways.
    for (const Doorway& d : doors) {
        if (d.window)
            continue;
        const int thin = d.hi.x - d.lo.x < d.hi.z - d.lo.z ? 0 : 2;
        b.texture = look.plate;
        b.quad({d.lo.x, d.lo.y, d.hi.z}, {d.hi.x, d.lo.y, d.hi.z}, {d.hi.x, d.lo.y, d.lo.z}, {d.lo.x, d.lo.y, d.lo.z}, kSteel * 0.6f, kIn);
        b.quad({d.lo.x, d.hi.y, d.lo.z}, {d.hi.x, d.hi.y, d.lo.z}, {d.hi.x, d.hi.y, d.hi.z}, {d.lo.x, d.hi.y, d.hi.z}, kSteel * 0.6f, kIn);
        if (thin == 0) {
            b.quad({d.lo.x, d.lo.y, d.lo.z}, {d.hi.x, d.lo.y, d.lo.z}, {d.hi.x, d.hi.y, d.lo.z}, {d.lo.x, d.hi.y, d.lo.z}, kSteel * 0.7f, kIn);
            b.quad({d.hi.x, d.lo.y, d.hi.z}, {d.lo.x, d.lo.y, d.hi.z}, {d.lo.x, d.hi.y, d.hi.z}, {d.hi.x, d.hi.y, d.hi.z}, kSteel * 0.7f, kIn);
        } else {
            b.quad({d.lo.x, d.lo.y, d.hi.z}, {d.lo.x, d.lo.y, d.lo.z}, {d.lo.x, d.hi.y, d.lo.z}, {d.lo.x, d.hi.y, d.hi.z}, kSteel * 0.7f, kIn);
            b.quad({d.hi.x, d.lo.y, d.lo.z}, {d.hi.x, d.lo.y, d.hi.z}, {d.hi.x, d.hi.y, d.hi.z}, {d.hi.x, d.hi.y, d.lo.z}, kSteel * 0.7f, kIn);
        }
    }
    for (const Later& l : m_later)
        l.draw(b, look);
    mesh = std::make_shared<redline::Mesh>(b.data());
}

bool Interior::open(const vec3& p, float r) const
{
    // Every point round the feet must be over some room's or doorway's floor.
    for (int i = 0; i < 9; ++i) {
        const float a = float(i) * 0.7854f, k = i == 8 ? 0.0f : r;
        const float x = p.x + std::cos(a) * k, z = p.z + std::sin(a) * k;
        bool in = false;
        for (const Room& q : rooms)
            in |= x >= q.lo.x && x <= q.hi.x && z >= q.lo.z && z <= q.hi.z && std::abs(p.y - q.lo.y) < 0.6f;
        for (const Doorway& q : doors)
            in |= !q.window && x >= q.lo.x && x <= q.hi.x && z >= q.lo.z - 0.02f && z <= q.hi.z + 0.02f && std::abs(p.y - q.lo.y) < 0.6f;
        if (!in)
            return false;
    }
    for (const Block& q : blocks) {
        if (q.lo.y > p.y + 1.7f || q.hi.y < p.y + 0.1f)
            continue;
        const float dx = p.x - std::clamp(p.x, q.lo.x, q.hi.x), dz = p.z - std::clamp(p.z, q.lo.z, q.hi.z);
        if (dx * dx + dz * dz < r * r * 0.8f)
            return false;
    }
    return true;
}

glm::vec3 Interior::walk(const vec3& feet, const vec3& step, float radius) const
{
    vec3 p = feet;
    const int n = std::max(1, int(std::ceil(glm::length(step) / 0.08f)));
    const bool stuck = !open(p, radius); // never trap somebody who starts in a wall
    for (int i = 0; i < n; ++i) {
        const vec3 d = step / float(n);
        if (const vec3 q = p + vec3(d.x, 0, 0); stuck || open(q, radius))
            p = q;
        if (const vec3 q = p + vec3(0, 0, d.z); stuck || open(q, radius))
            p = q;
    }
    return p;
}

int Interior::roomAt(const vec3& p) const
{
    for (size_t i = 0; i < rooms.size(); ++i)
        if (p.x >= rooms[i].lo.x && p.x <= rooms[i].hi.x && p.z >= rooms[i].lo.z && p.z <= rooms[i].hi.z && std::abs(p.y - rooms[i].lo.y) < 0.6f)
            return int(i);
    return -1;
}

int Interior::stationNear(const vec3& feet, const vec3& look, float reach) const
{
    int best = -1;
    float score = 1e9f;
    for (size_t i = 0; i < stations.size(); ++i) {
        const vec3 d = stations[i].at - feet;
        const float away = glm::length(d);
        if (away > reach || std::abs(d.y) > 0.8f)
            continue;
        const float s = away - 0.8f * glm::dot(glm::normalize(d + vec3(1e-3f, 0, 0)), look);
        if (s < score) {
            score = s;
            best = int(i);
        }
    }
    return best;
}

} // namespace farwake
