#include "Liner.h"

#include "../Geo.h"
#include "../Look.h"
#include "../ship/Hall.h"
#include "../tokyo/Signs.h"

#include <algorithm>
#include <functional>

namespace deck {

namespace {
constexpr float kBow = -94.0f, kStern = 90.0f, kHalf = 11.9f, kKeel = -17.0f, kSide = 11.55f;

float sheer(float t) { return 4.6f * std::pow(std::max(0.0f, 1.0f - t / 0.30f), 2.0f) + 1.3f * std::pow(std::max(0.0f, (t - 0.86f) / 0.14f), 2.0f) - 0.12f; }
// The hull's skin: t 0 bow .. 1 stern, v 0 keel .. 1 rail.
glm::vec3 skin(float t, float v, float side)
{
    const float top = sheer(t), y = glm::mix(kKeel, top, v);
    const float up = glm::clamp((y + 9.0f) / 9.0f, 0.0f, 1.4f), under = glm::clamp((-9.0f - y) / 8.0f, 0.0f, 1.0f);
    const float bowLine = std::pow(std::sin(std::min(t / 0.36f, 1.0f) * kPi * 0.5f), 1.35f), bowDeck = std::pow(std::sin(std::min(t / 0.24f, 1.0f) * kPi * 0.5f), 0.80f);
    const float s0 = std::max(0.0f, (t - 0.76f) / 0.24f), s1 = std::max(0.0f, (t - 0.86f) / 0.14f);
    const float line = bowLine * std::sqrt(std::max(0.0f, 1.0f - std::pow(s0, 1.8f))), deck = bowDeck * std::sqrt(std::max(0.0f, 1.0f - s1 * s1));
    float half = kHalf * glm::mix(line, deck, glm::smoothstep(0.0f, 1.0f, std::min(up, 1.0f)));
    half *= 1.0f - 0.55f * std::pow(under, 3.0f);
    float z = glm::mix(kBow, kStern, t);
    z -= std::max(0.0f, y + 9.0f) * 0.55f * std::pow(std::max(0.0f, 1.0f - t / 0.2f), 2.0f);  // a raked stem
    z += std::max(0.0f, y + 9.0f) * 0.40f * std::pow(s0, 2.0f);                                // and a stern that overhangs
    return {side * half, y, z};
}

struct Yard : Geo {
    // A box between two corners.
    void box2(glm::vec3 lo, glm::vec3 hi, const Skin& s) { block(lo, hi, 0.02f, s); }
    // Four corners on the side of the ship: z from..to, y from..to.
    void side(float x, float sgn, float z0, float z1, float y0, float y1, const Skin& s)
    {
        if (z1 - z0 < 0.005f || y1 - y0 < 0.005f)
            return;
        if (sgn > 0)
            face({x, y0, z1}, {x, y0, z0}, {x, y1, z0}, {x, y1, z1}, s);
        else
            face({-x, y0, z0}, {-x, y0, z1}, {-x, y1, z1}, {-x, y1, z0}, s);
    }
    // An end wall facing fore (-1) or aft (+1).
    void end(float x, float z, float facing, float y0, float y1, const Skin& s)
    {
        if (facing > 0)
            face({-x, y0, z}, {x, y0, z}, {x, y1, z}, {-x, y1, z}, s);
        else
            face({x, y0, z}, {-x, y0, z}, {-x, y1, z}, {x, y1, z}, s);
    }
    void flat(float x, float z0, float z1, float y, const Skin& s) { face({-x, y, z1}, {x, y, z1}, {x, y, z0}, {-x, y, z0}, s); }
    // A house: walls and a deck on top with an edge standing out.
    void house(float x, float z0, float z1, float y0, float y1, const Skin& wall, const Skin& deck)
    {
        for (float k : {1.0f, -1.0f})
            side(x, k, z0, z1, y0, y1, wall);
        end(x, z0, -1, y0, y1, wall);
        end(x, z1, 1, y0, y1, wall);
        slab({{-x - 0.7f, z1 + 0.7f}, {x + 0.7f, z1 + 0.7f}, {x + 0.7f, z0 - 0.7f}, {-x - 0.7f, z0 - 0.7f}}, y1, y1 + 0.16f, deck, wall);
    }
    void railing(float x, float z0, float z1, float y, const Skin& s)
    {
        for (float k : {1.0f, -1.0f}) {
            for (float h : {0.35f, 0.7f, 1.05f})
                bar({{k * x, y + h, z0}, {k * x, y + h, z1}}, h > 1.0f ? 0.035f : 0.018f, s, 5);
            for (float z = z0; z <= z1 + 0.01f; z += 1.8f)
                bar({{k * x, y, z}, {k * x, y + 1.05f, z}}, 0.022f, s, 5);
        }
    }
    // Oval funnel, raked aft.
    void funnel(float z, float y0, float y1, const std::function<Skin(float)>& paint)
    {
        constexpr int n = 40;
        const float steps[] = {0.0f, 0.55f, 0.62f, 0.80f, 0.92f, 1.0f};
        auto at = [&](int i, float v) {
            const float a = kTau * float(i) / n;
            return glm::vec3(std::sin(a) * 2.3f, glm::mix(y0, y1, v), z + std::cos(a) * 3.7f + v * 2.2f);
        };
        for (size_t r = 0; r + 1 < std::size(steps); ++r) {
            const Skin s = paint(steps[r]);
            for (int i = 0; i < n; ++i) {
                uint32_t q[4];
                const float v[4] = {steps[r], steps[r], steps[r + 1], steps[r + 1]};
                const int c[4] = {i, i + 1, i + 1, i};
                for (int k = 0; k < 4; ++k) {
                    const float a = kTau * float(c[k]) / n;
                    q[k] = put(at(c[k], v[k]), glm::normalize(glm::vec3(std::sin(a) / 2.3f, 0.0f, std::cos(a) / 3.7f)), s, {a * 3.0f, v[k] * 9.0f});
                }
                addTriangle(q[0], q[1], q[2]);
                addTriangle(q[0], q[2], q[3]);
                face(glm::vec3(0, glm::mix(y0, y1, 0.96f), z + 2.1f), at(i, 0.96f), at(i + 1, 0.96f), at(i + 1, 0.96f), {glm::vec3(0.01f), redline::Material::Plain, -1});
            }
        }
    }
    // A lifeboat under its canvas, hanging from two davits.
    void boat(float x, float z, float y, const Skin& white, const Skin& canvas, const Skin& steel)
    {
        constexpr int n = 12;
        auto hull = [&](int i, float v) {
            const float u = float(i) / n * 2.0f - 1.0f, w = 1.25f * std::sqrt(std::max(0.0f, 1.0f - u * u * u * u));
            return glm::vec3(w * std::sin(v * kPi * 0.5f), y - 1.25f * std::cos(v * kPi * 0.5f) + 0.25f * u * u, z + u * 4.1f);
        };
        for (float k : {1.0f, -1.0f})
            for (int i = 0; i < n; ++i) {
                for (int j = 0; j < 4; ++j) {
                    glm::vec3 a = hull(i + 1, float(j) / 4), b = hull(i, float(j) / 4), c = hull(i, float(j + 1) / 4), d = hull(i + 1, float(j + 1) / 4);
                    for (glm::vec3* p : {&a, &b, &c, &d})
                        p->x = x + k * p->x;
                    k > 0 ? face(a, b, c, d, white) : face(b, a, d, c, white);
                }
                glm::vec3 a = hull(i + 1, 1), b = hull(i, 1);
                a.x = x + k * a.x, b.x = x + k * b.x;
                const glm::vec3 c{x, b.y + 0.5f, b.z}, d{x, a.y + 0.5f, a.z};
                k > 0 ? face(a, b, c, d, canvas) : face(b, a, d, c, canvas);
            }
        const float in = x > 0 ? -1.0f : 1.0f;
        for (float dz : {-3.0f, 3.0f})
            bar({{x + in * 2.2f, y - 1.6f, z + dz}, {x + in * 2.2f, y + 1.2f, z + dz}, {x + in * 1.5f, y + 2.1f, z + dz}, {x, y + 2.2f, z + dz}, {x, y + 0.6f, z + dz}}, 0.09f, steel, 6);
    }
};
} // namespace

Liner::Liner()
{
    const Look& l = look();
    const Skin black = cloth(l.plaster, {0.034f, 0.038f, 0.048f}), red = cloth(l.plaster, {0.36f, 0.050f, 0.034f}), white = cloth(l.plaster, {0.80f, 0.79f, 0.74f}),
               stripe{{0.85f, 0.83f, 0.76f}, redline::Material::Plain, -1}, teak = cloth(l.parquet, {0.62f, 0.52f, 0.42f}), buff{{0.70f, 0.43f, 0.14f}, redline::Material::Plain, -1},
               navy{{0.02f, 0.05f, 0.09f}, redline::Material::Plain, -1}, canvas{{0.32f, 0.33f, 0.28f}, redline::Material::Plain, -1}, steel = finish::gunmetal();
    Rng rng(1931); // the year she was launched
    Yard g, lit, shade;
    const Skin warm = glow({2.6f, 1.75f, 0.85f}), cabin = glow({1.7f, 1.05f, 0.45f}), dark{{0.015f, 0.02f, 0.025f}, redline::Material::Plain, -1};

    // Hull.
    constexpr int nt = 72;
    const float rows[] = {0.0f, 0.12f, 0.25f, 0.36f, 0.465f, 0.500f, 0.515f, 0.62f, 0.72f, 0.82f, 0.91f, 0.955f, 0.970f, 1.0f};
    for (float k : {1.0f, -1.0f})
        for (int i = 0; i < nt; ++i)
            for (size_t r = 0; r + 1 < std::size(rows); ++r) {
                const float t[4] = {float(i + 1) / nt, float(i) / nt, float(i) / nt, float(i + 1) / nt}, v[4] = {rows[r], rows[r], rows[r + 1], rows[r + 1]};
                const Skin& s = r < 5 ? red : r == 5 || r == 11 ? stripe : black;
                uint32_t q[4];
                for (int c = 0; c < 4; ++c) {
                    const float t0 = std::max(0.0005f, t[c] - 0.004f), t1 = std::min(0.9995f, t[c] + 0.004f), v0 = std::max(0.0f, v[c] - 0.02f), v1 = std::min(1.0f, v[c] + 0.02f);
                    glm::vec3 n = glm::cross(skin(t1, v[c], k) - skin(t0, v[c], k), skin(t[c], v1, k) - skin(t[c], v0, k));
                    n = glm::length(n) > 1e-6f ? glm::normalize(n) : glm::vec3(k, 0, 0);
                    if (n.x * k < 0.0f)
                        n = -n;
                    const glm::vec3 p = skin(t[c], v[c], k);
                    q[c] = g.put(p, n, s, {p.z * 0.4f, p.y * 0.4f});
                }
                if (k > 0) {
                    g.addTriangle(q[0], q[1], q[2]);
                    g.addTriangle(q[0], q[2], q[3]);
                } else {
                    g.addTriangle(q[0], q[2], q[1]);
                    g.addTriangle(q[0], q[3], q[2]);
                }
            }
    // Weather deck, bulwark and rail.
    for (int i = 0; i < nt; ++i) {
        const float t0 = float(i) / nt, t1 = float(i + 1) / nt;
        const glm::vec3 a = skin(t1, 1, -1), b = skin(t1, 1, 1), c = skin(t0, 1, 1), d = skin(t0, 1, -1);
        g.face(a, b, c, d, teak);
        for (float k : {1.0f, -1.0f}) {
            const glm::vec3 p = skin(t0, 1, k), q = skin(t1, 1, k);
            if (std::abs(p.z) < 21.5f || std::abs(q.z) < 21.5f)
                continue; // the hall's promenade stands out over the side here, with its own rail
            for (float h : {0.4f, 0.75f, 1.1f})
                g.bar({p + glm::vec3(0, h, 0), q + glm::vec3(0, h, 0)}, h > 1 ? 0.04f : 0.02f, stripe, 5);
            g.bar({p, p + glm::vec3(0, 1.1f, 0)}, 0.03f, stripe, 5);
        }
    }
    // Portholes, two rows of cabins below.
    for (float k : {1.0f, -1.0f})
        for (int row = 0; row < 2; ++row)
            for (int i = 0; i < 62; ++i) {
                const float y = row ? -5.6f : -2.9f, t = 0.10f + 0.80f * float(i) / 61.0f, v = (y - kKeel) / (sheer(t) - kKeel);
                const glm::vec3 p = skin(t, v, k), along = glm::normalize(skin(t + 0.004f, v, k) - skin(t - 0.004f, v, k)), up = glm::normalize(skin(t, v + 0.02f, k) - skin(t, v - 0.02f, k));
                const glm::vec3 n = glm::normalize(glm::cross(k > 0 ? up : along, k > 0 ? along : up));
                if (k > 0 && p.z > 25.0f && p.z < 43.0f && row == 0)
                    continue; // the ladder hangs here
                const Skin& s = rng.unit() < 0.58f ? cabin : dark;
                std::vector<glm::vec3> ring;
                for (int c = 0; c < 12; ++c) {
                    const float a = kTau * float(c) / 12;
                    ring.push_back(p + n * 0.05f + (up * std::cos(a) + along * std::sin(a)) * 0.24f);
                }
                g.bar(ring, 0.035f, finish::oldBrass(), 5, true);
                for (int c = 0; c < 12; ++c) {
                    const glm::vec3 a = ring[size_t(c)], b = ring[size_t(c + 1) % 12];
                    glm::dot(glm::cross(a - p, b - p), n) > 0 ? lit.face(p + n * 0.04f, a, b, b, s) : lit.face(p + n * 0.04f, b, a, a, s);
                }
            }
    // The hall's deck: a long white house with the room's own windows in it.
    const float z0 = -42.0f, z1 = 46.0f, top = 5.9f;
    for (float k : {1.0f, -1.0f}) {
        float from = z0;
        for (float w : hall::kWindowZ) {
            const float a = w - hall::kWindowHalf - 0.12f, b = w + hall::kWindowHalf + 0.12f, lo = hall::kWindowLo - 0.1f, hi = hall::kWindowHi + 0.1f;
            g.side(kSide, k, from, a, -0.12f, top, white);
            g.side(kSide, k, a, b, -0.12f, lo, white);
            g.side(kSide, k, a, b, hi, top, white);
            for (float e : {a, b})
                g.box2({k > 0 ? kSide - 0.45f : -kSide - 0.05f, lo, e - 0.05f}, {k > 0 ? kSide + 0.05f : -kSide + 0.45f, hi, e + 0.05f}, finish::oldBrass());
            for (float e : {lo, hi})
                g.box2({k > 0 ? kSide - 0.45f : -kSide - 0.05f, e - 0.05f, a}, {k > 0 ? kSide + 0.05f : -kSide + 0.45f, e + 0.05f, b}, finish::oldBrass());
            shade.side(kSide - 0.2f, k, a, b, lo, hi, warm);
            from = b;
        }
        g.side(kSide, k, from, z1, -0.12f, top, white);
        for (float z = z0 + 3.0f; z < z1 - 2.0f; z += 3.4f)
            if (std::abs(z) > 19.0f && !(k > 0 && z > 24.0f && z < 30.0f))
                lit.side(kSide + 0.02f, k, z, z + 1.5f, 1.2f, 2.5f, rng.unit() < 0.7f ? warm : dark);
        g.side(kSide + 0.03f, k, z0, z1, 4.95f, 5.15f, navy);
    }
    g.end(kSide, z0, -1, -0.12f, top, white);
    g.end(kSide, z1, 1, -0.12f, top, white);
    g.slab({{-12.3f, z1 + 1.2f}, {12.3f, z1 + 1.2f}, {12.3f, z0 - 1.0f}, {-12.3f, z0 - 1.0f}}, top, top + 0.18f, teak, white);
    g.railing(12.1f, z0, z1, top + 0.18f, stripe);
    // Promenade and boat decks, the wheelhouse.
    const float d1 = top + 0.18f, d2 = d1 + 2.9f, d3 = d2 + 2.8f;
    g.house(9.6f, -36.0f, 36.0f, d1, d2 - 0.16f, white, teak);
    g.house(7.4f, -33.0f, 27.0f, d2, d3 - 0.16f, white, teak);
    g.railing(10.2f, -36.0f, 36.0f, d2, stripe);
    g.house(6.2f, -34.0f, -25.0f, d3, d3 + 2.7f, white, teak);
    g.box2({-12.6f, d3 - 0.1f, -33.0f}, {12.6f, d3 + 0.05f, -31.0f}, teak); // bridge wings
    g.railing(12.4f, -33.0f, -31.0f, d3, stripe);
    for (float x = -5.4f; x < 5.0f; x += 1.55f)
        lit.face({x + 1.3f, d3 + 1.1f, -34.02f}, {x, d3 + 1.1f, -34.02f}, {x, d3 + 2.0f, -34.02f}, {x + 1.3f, d3 + 2.0f, -34.02f}, glow({0.25f, 0.20f, 0.10f}));
    for (float k : {1.0f, -1.0f}) {
        for (float z = -34.5f; z < 34.0f; z += 2.3f)
            lit.side(9.62f, k, z, z + 1.35f, d1 + 0.85f, d1 + 2.1f, rng.unit() < 0.8f ? warm : dark);
        for (float z = -31.5f; z < 25.0f; z += 3.1f)
            lit.side(7.42f, k, z, z + 0.9f, d2 + 1.0f, d2 + 2.0f, rng.unit() < 0.55f ? cabin : dark);
        for (float z = -18.0f; z < 28.0f; z += 10.6f)
            g.boat(k * 11.3f, z, d2 + 1.9f, white, canvas, steel);
        // A lamp every few paces under the promenade's edge.
        for (float z = -40.0f; z < 46.0f; z += 4.0f)
            lit.box2({k * 11.9f - 0.09f, d1 + 2.55f, z - 0.09f}, {k * 11.9f + 0.09f, d1 + 2.72f, z + 0.09f}, glow({6.0f, 4.2f, 2.2f}));
    }
    for (float z : {-14.0f, 10.0f})
        g.funnel(z, d3 - 0.2f, d3 + 11.5f, [&](float v) { return v >= 0.92f ? navy : v >= 0.80f ? black : v >= 0.55f && v < 0.61f ? stripe : buff; });
    for (int i = 0; i < 9; ++i) { // ventilators
        const float x = i % 2 ? 4.6f : -4.6f, z = -22.0f + float(i) * 5.2f;
        g.bar({{x, d3, z}, {x, d3 + 1.7f, z}, {x, d3 + 2.2f, z - 0.25f}, {x, d3 + 2.3f, z - 0.9f}}, 0.42f, stripe, 14);
    }
    // Masts, and lights dressed overall from stem to stern.
    const glm::vec3 fore{0, 33.0f, -58.0f}, aft{0, 30.0f, 56.0f};
    g.bar({{0, 0.8f, -60.0f}, fore}, 0.32f, buff, 12);
    g.bar({{0, 0.0f, 54.0f}, aft}, 0.30f, buff, 12);
    g.bar({{-5.0f, 24.0f, -58.6f}, {5.0f, 24.0f, -58.6f}}, 0.12f, buff, 8);
    for (float k : {1.0f, -1.0f}) {
        g.bar({fore, {k * 10.5f, 1.0f, -52.0f}}, 0.03f, steel, 5);
        g.bar({aft, {k * 10.5f, 0.6f, 60.0f}}, 0.03f, steel, 5);
        g.bar({{0, 1.4f, -66.0f}, {k * 2.0f, 11.0f, -73.0f}}, 0.18f, buff, 8); // cargo derricks
    }
    const glm::vec3 line[] = {{0, 5.6f, -99.0f}, fore, {0, d3 + 12.5f, -12.0f}, {0, d3 + 12.5f, 12.0f}, aft, {0, 2.6f, 93.0f}};
    for (size_t i = 0; i + 1 < std::size(line); ++i) {
        const float len = glm::length(line[i + 1] - line[i]);
        const int n = int(len / 2.4f);
        std::vector<glm::vec3> wire;
        for (int k = 0; k <= n; ++k) {
            const float t = float(k) / float(n);
            const glm::vec3 p = glm::mix(line[i], line[i + 1], t) - glm::vec3(0, len * 0.12f * t * (1.0f - t), 0);
            wire.push_back(p);
            lit.box2(p - glm::vec3(0.09f, 0.26f, 0.09f), p + glm::vec3(0.09f, -0.06f, 0.09f), glow({9.0f, 6.0f, 2.8f}));
        }
        g.bar(wire, 0.015f, steel, 4);
    }
    // The ladder down to the launch, off a lit door in her side.
    const glm::vec3 foot = kPlatform, head{13.4f, 0.0f, 28.0f};
    lit.side(kSide + 0.03f, 1, 25.6f, 28.4f, 0.0f, 2.3f, warm);
    g.box2({11.5f, -0.14f, 25.4f}, {14.0f, 0.0f, 28.6f}, teak);
    g.box2({foot.x - 0.7f, foot.y - 0.12f, foot.z - 0.8f}, {foot.x + 0.7f, foot.y, foot.z + 1.4f}, teak);
    for (float x : {-0.55f, 0.55f}) {
        const glm::vec3 o{x, 0, 0}, up{0, 1.0f, 0};
        g.bar({head + o, foot + o}, 0.07f, steel, 6);
        g.bar({head + o + up, foot + o + up, foot + o + up + glm::vec3(0, 0, 1.3f)}, 0.03f, finish::brass(), 6);
        for (int k = 0; k <= 8; ++k)
            g.bar({glm::mix(head, foot, float(k) / 8) + o, glm::mix(head, foot, float(k) / 8) + o + up}, 0.02f, steel, 5);
    }
    for (int k = 1; k < 34; ++k) {
        const glm::vec3 p = glm::mix(head, foot, float(k) / 34);
        g.box2(p + glm::vec3(-0.52f, -0.03f, -0.13f), p + glm::vec3(0.52f, 0.01f, 0.13f), teak);
    }
    for (int k = 0; k <= 5; ++k) {
        const glm::vec3 p = glm::mix(head, foot, float(k) / 5) + glm::vec3(0.55f, 1.05f, 0);
        lit.box2(p - glm::vec3(0.07f), p + glm::vec3(0.07f), glow({8.0f, 5.4f, 2.6f}));
    }
    // Her club's name in neon over the door, five times the size of the one inside.
    if (const tokyo::SignEntry* e = tokyo::findSign("fathom_club")) {
        constexpr float big = 4.2f;
        const glm::mat4 place = glm::translate(glm::mat4(1.0f), {12.35f, 8.4f, 27.0f}) * glm::rotate(glm::mat4(1.0f), kPi * 0.5f, glm::vec3(0, 1, 0)) * glm::scale(glm::mat4(1.0f), glm::vec3(big));
        redline::MeshData tubes;
        for (redline::neon::Sign s : tokyo::placeSign(*e, 3, place)) {
            for (auto& t : s.tubes)
                t.radius *= big * 0.7f;
            redline::neon::buildMesh(s, tubes);
            for (const auto& t : redline::neon::tubeLights(s, 3))
                m_nameLights.push_back(t);
        }
        m_name = std::make_unique<redline::Mesh>(tubes);
        redline::MeshBuilder body;
        tokyo::addSignBody(body, *e, place, false);
        if (!body.data().indices.empty())
            m_nameBody = std::make_unique<redline::Mesh>(body.data());
    }
    m_hull = std::make_unique<redline::Mesh>(g.data());
    m_lit = std::make_unique<redline::Mesh>(lit.data());
    m_shades = std::make_unique<redline::Mesh>(shade.data());
}

void Liner::draw(const Stage& s, const glm::vec3& eye, float seconds, bool inside) const
{
    const float far = glm::distance(eye, s.at);
    if (far > 4500.0f)
        return;
    s.put(m_hull.get(), glm::vec3(0.0f));
    s.put(m_lit.get(), glm::vec3(0.0f));
    if (inside)
        return;
    s.put(m_shades.get(), glm::vec3(0.0f));
    const float flicker = 0.97f + 0.03f * std::sin(seconds * 21.0f);
    s.put(m_name.get(), glm::vec3(0.0f), glm::mat3(1.0f), {flicker, 0, 0, 0});
    s.put(m_nameBody.get(), glm::vec3(0.0f));
    if (far > 1500.0f)
        return;
    for (const auto& t : m_nameLights)
        s.strip(t.centre - t.half, t.centre + t.half, t.color * 2.0f, 24.0f);
    // Floods on the funnels, lamps along the sides, one over the ladder.
    for (float z : {-14.0f, 10.0f})
        for (float k : {1.0f, -1.0f})
            s.spot({k * 8.5f, 12.2f, z - 5.0f}, {-k * 0.75f, 0.75f, 0.45f}, glm::vec3(1.0f, 0.82f, 0.58f) * 60.0f, 26.0f, 0.75f, 0.35f);
    for (float k : {1.0f, -1.0f})
        for (float z = -36.0f; z < 48.0f; z += 14.0f)
            s.lamp({k * 14.0f, 6.4f, z}, glm::vec3(1.0f, 0.74f, 0.42f) * 14.0f, 17.0f);
    s.lamp({15.0f, 3.2f, 27.0f}, glm::vec3(1.0f, 0.78f, 0.48f) * 18.0f, 15.0f);
    s.lamp({15.0f, -5.4f, 41.0f}, glm::vec3(1.0f, 0.78f, 0.48f) * 14.0f, 13.0f);
}

} // namespace deck
